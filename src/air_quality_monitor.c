/*
 * Copyright (c) 2024 Jan Gnip
 * Copyright (c) 2022 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/scd4x.h>

#include "air_quality_monitor.h"

LOG_MODULE_DECLARE(app, CONFIG_ZIGBEE_AIR_QUALITY_MONITOR_LOG_LEVEL);

#if !DT_HAS_COMPAT_STATUS_OKAY(sensirion_scd40)
#error "No sensirion,scd40 compatible node found in the device tree"
#endif

static const struct device *scd = DEVICE_DT_GET(DT_COMPAT_GET_ANY_STATUS_OKAY(sensirion_scd40));

/* Serializes SCD4x access between the ZBOSS thread (periodic reads), the
 * system workqueue (calibration button) and the shell (maintenance
 * commands). The driver has no locking, and each of its commands is a
 * sequence of I2C transfers with sleeps in between, so commands from two
 * threads would interleave on the bus.
 */
static K_MUTEX_DEFINE(scd_lock);

/* Time from starting periodic measurement until the first sample is ready.
 * The SCD4x delivers a sample every 5 s in normal periodic mode, which this
 * board uses (low power periodic mode would need 30 s).
 */
#define SCD4X_FIRST_SAMPLE_MSEC 5500

/* Periodic measurement state, protected by scd_lock.
 *
 * The driver has no start and stop functions. Each of its maintenance
 * commands and attribute writes stops periodic measurement, runs and starts
 * measurement again, unless it fails half way. While measurement is
 * stopped, or restarted and its first sample isn't ready yet, a sample fetch
 * succeeds without reading anything, the channels keep their last values
 * (all zeros before the first sample after boot).
 */
static bool measuring;
static int64_t first_sample_at;

static int set_attr_locked(enum sensor_attribute_scd4x attr, int32_t value, const char *name)
{
	struct sensor_value val = { .val1 = value };
	int err = sensor_attr_set(scd, SENSOR_CHAN_ALL, (enum sensor_attribute)attr, &val);

	if (err) {
		LOG_ERR("Failed to set SCD4X %s: %d", name, err);
	}

	return err;
}

/* Write the settings from Kconfig, which also (re)starts periodic
 * measurement. Takes ~0.5 s per setting, for stopping the measurement.
 */
static int apply_settings_locked(void)
{
	int err = set_attr_locked(SENSOR_ATTR_SCD4X_TEMPERATURE_OFFSET,
				  CONFIG_AIR_MONITOR_SCD4X_TEMPERATURE_OFFSET, "temperature offset");

	if (!err) {
		err = set_attr_locked(SENSOR_ATTR_SCD4X_SENSOR_ALTITUDE,
				      CONFIG_AIR_MONITOR_SCD4X_ALTITUDE, "altitude");
	}
	if (!err) {
		err = set_attr_locked(SENSOR_ATTR_SCD4X_AUTOMATIC_CALIB_ENABLE,
				      IS_ENABLED(CONFIG_AIR_MONITOR_SCD4X_AUTO_CALIBRATION),
				      "automatic self calibration");
	}

	if (err) {
		/* Stopped half way, most likely */
		measuring = false;
	} else {
		measuring = true;
		first_sample_at = k_uptime_get() + SCD4X_FIRST_SAMPLE_MSEC;
	}

	return err;
}

/* After a maintenance command: the driver restarted measurement if the
 * command succeeded. Otherwise restart it here, the settings are written
 * again for that.
 */
static int command_done_locked(int err)
{
	if (!err) {
		measuring = true;
		first_sample_at = k_uptime_get() + SCD4X_FIRST_SAMPLE_MSEC;
		return 0;
	}

	int restart_err = apply_settings_locked();

	if (restart_err) {
		LOG_ERR("Failed to restart periodic measurement: %d", restart_err);
	}

	return err;
}

void air_quality_monitor_init(void)
{
	if (!device_is_ready(scd)) {
		LOG_ERR("Failed to initialize SCD4X device");
	}

	/* The driver starts periodic measurement in its init, but the sensor
	 * keeps its settings in RAM only. A failure here is retried by the
	 * next air quality check.
	 */
	k_mutex_lock(&scd_lock, K_FOREVER);
	if (apply_settings_locked() == 0) {
		LOG_INF("SCD4X temperature offset %d °C, altitude %d m, automatic calibration %s",
			CONFIG_AIR_MONITOR_SCD4X_TEMPERATURE_OFFSET,
			CONFIG_AIR_MONITOR_SCD4X_ALTITUDE,
			IS_ENABLED(CONFIG_AIR_MONITOR_SCD4X_AUTO_CALIBRATION) ? "on" : "off");
	}
	k_mutex_unlock(&scd_lock);
}

int air_quality_monitor_check_air_quality(void)
{
	/* Called from the ZBOSS thread, which must not wait for a
	 * maintenance command (the self test takes ~10 s). Skip instead.
	 */
	if (k_mutex_lock(&scd_lock, K_NO_WAIT)) {
		return -EBUSY;
	}

	if (!measuring) {
		/* Measurement couldn't be (re)started at boot or after a
		 * maintenance command. Retry here, a failure counts as a
		 * failed reading. Blocks for up to ~1.5 s, this only happens
		 * after something went wrong.
		 */
		int err = apply_settings_locked();

		k_mutex_unlock(&scd_lock);
		return err ? err : -EAGAIN;
	}

	if (k_uptime_get() < first_sample_at) {
		k_mutex_unlock(&scd_lock);
		return -EAGAIN;
	}

	int err = sensor_sample_fetch(scd);

	k_mutex_unlock(&scd_lock);

	if (err) {
		LOG_ERR("Failed to fetch sample from SCD4X device");
	}

	return err;
}

int air_quality_monitor_update_temperature(void)
{
	int err = 0;

	double measured_temperature = 0.0;
	int16_t temperature_attribute = 0;

	struct sensor_value sensor_value;
	err = sensor_channel_get(scd, SENSOR_CHAN_AMBIENT_TEMP, &sensor_value);
	measured_temperature = sensor_value_to_double(&sensor_value);
	if (err) {
		LOG_ERR("Failed to get sensor temperature: %d", err);
	} else {
		/* Convert measured value to attribute value, as specified in ZCL */
		temperature_attribute =
			(int16_t)(measured_temperature *
				  ZCL_TEMPERATURE_MEASUREMENT_MEASURED_VALUE_MULTIPLIER);
		LOG_INF("Temperature: %6.2f °C", measured_temperature);

		/* Set ZCL attribute */
		zb_zcl_status_t status = zb_zcl_set_attr_val(
			AIR_QUALITY_MONITOR_ENDPOINT_NB, ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
			ZB_ZCL_CLUSTER_SERVER_ROLE, ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID,
			(zb_uint8_t *)&temperature_attribute, ZB_FALSE);
		if (status) {
			LOG_ERR("Failed to set ZCL attribute: %d", status);
			err = status;
		}
	}

	return err;
}

int air_quality_monitor_update_humidity(void)
{
	int err = 0;

	double measured_humidity = 0.0;
	int16_t humidity_attribute = 0;

	struct sensor_value sensor_value;
	err = sensor_channel_get(scd, SENSOR_CHAN_HUMIDITY, &sensor_value);
	measured_humidity = sensor_value_to_double(&sensor_value);
	if (err) {
		LOG_ERR("Failed to get sensor humidity: %d", err);
	} else {
		/* Convert measured value to attribute value, as specified in ZCL */
		humidity_attribute = (int16_t)(measured_humidity *
					       ZCL_HUMIDITY_MEASUREMENT_MEASURED_VALUE_MULTIPLIER);
		LOG_INF("Humidity:    %6.2f %%", measured_humidity);

		zb_zcl_status_t status = zb_zcl_set_attr_val(
			AIR_QUALITY_MONITOR_ENDPOINT_NB, ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
			ZB_ZCL_CLUSTER_SERVER_ROLE, ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID,
			(zb_uint8_t *)&humidity_attribute, ZB_FALSE);
		if (status) {
			LOG_ERR("Failed to set ZCL attribute: %d", status);
			err = status;
		}
	}

	return err;
}

int air_quality_monitor_update_co2(double* co2)
{
	int err = 0;

	double measured_co2 = 0.0;
	float co2_attribute = 0.0;

	struct sensor_value sensor_value;
	err = sensor_channel_get(scd, SENSOR_CHAN_CO2, &sensor_value);
	measured_co2 = sensor_value_to_double(&sensor_value);
	*co2 = measured_co2;
	if (err) {
		LOG_ERR("Failed to get sensor co2: %d", err);
	} else if (measured_co2 == 0.0) {
		/* The SCD4x reports CO2 = 0 when it has no valid CO2 value:
		 * before its first measurement completes, and occasionally
		 * mid-run with valid temperature and humidity (a disturbed
		 * measurement, e.g. by supply noise). Skip the attribute update,
		 * the next measurement brings a valid value.
		 */
		LOG_WRN("Invalid CO2 reading (0 ppm), skipping");
	} else {
		/* Convert measured value to attribute value, as specified in ZCL */
		co2_attribute = measured_co2 * ZCL_CO2_MEASUREMENT_MEASURED_VALUE_MULTIPLIER;
		LOG_INF("CO2:         %6.0f ppm", measured_co2);

		zb_zcl_status_t status =
			zb_zcl_set_attr_val(AIR_QUALITY_MONITOR_ENDPOINT_NB,
					    ZB_ZCL_CLUSTER_ID_CONCENTRATION_MEASUREMENT,
					    ZB_ZCL_CLUSTER_SERVER_ROLE,
					    ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_ID,
					    (zb_uint8_t *)&co2_attribute, ZB_FALSE);
		if (status) {
			LOG_ERR("Failed to set ZCL attribute: %d", status);
			err = status;
		}
	}

	return err;
}

static int calibrate_locked(void)
{
	uint16_t correction;
	int err = scd4x_forced_recalibration(scd, CONFIG_AIR_MONITOR_SCD4X_CALIBRATION_PPM,
					     &correction);

	if (err) {
		LOG_ERR("Forced recalibration failed: %d", err);
	} else {
		LOG_INF("Forced recalibration to %d ppm done, correction %d ppm",
			CONFIG_AIR_MONITOR_SCD4X_CALIBRATION_PPM, (int16_t)correction);
	}

	return command_done_locked(err);
}

int air_quality_monitor_calibrate(void)
{
	k_mutex_lock(&scd_lock, K_FOREVER);
	int err = calibrate_locked();
	k_mutex_unlock(&scd_lock);

	return err;
}

static int factory_reset_locked(void)
{
	int err = scd4x_factory_reset(scd);

	if (err) {
		LOG_ERR("Factory reset failed: %d", err);
		return command_done_locked(err);
	}

	LOG_INF("SCD4X factory reset complete");

	/* The settings are back to their defaults, write them again */
	return apply_settings_locked();
}

int air_quality_monitor_factory_reset(void)
{
	k_mutex_lock(&scd_lock, K_FOREVER);
	int err = factory_reset_locked();
	k_mutex_unlock(&scd_lock);

	return err;
}

static int self_test_locked(void)
{
	LOG_INF("SCD4X self test started, this takes ~10 seconds...");

	int err = scd4x_self_test(scd);

	if (err) {
		LOG_ERR("SCD4X self test FAILED: %d", err);
	} else {
		LOG_INF("SCD4X self test PASSED");
	}

	return command_done_locked(err);
}

int air_quality_monitor_self_test(void)
{
	k_mutex_lock(&scd_lock, K_FOREVER);
	int err = self_test_locked();
	k_mutex_unlock(&scd_lock);

	return err;
}
