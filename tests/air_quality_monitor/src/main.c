/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Tests for the sensor to ZCL attribute conversion and the SCD4x maintenance
 * commands in air_quality_monitor.c, against a fake SCD4x and fake ZBOSS.
 */

#include <string.h>
#include <zephyr/drivers/sensor/scd4x.h>
#include <zephyr/logging/log.h>
#include <zephyr/ztest.h>

#include "air_quality_monitor.h"
#include "fake_scd4x.h"
#include "zboss_fake.h"

/* air_quality_monitor.c only declares the module, main.c registers it */
LOG_MODULE_REGISTER(app, CONFIG_ZIGBEE_AIR_QUALITY_MONITOR_LOG_LEVEL);

/* Long enough for the first sample after a measurement restart */
#define FIRST_SAMPLE_WAIT K_MSEC(5500)

/* Writing the settings: temperature offset, altitude, automatic calibration */
#define SETTINGS_CALLS FAKE_SCD4X_ATTR_SET, FAKE_SCD4X_ATTR_SET, FAKE_SCD4X_ATTR_SET

static void forget_calls(void)
{
	fake_scd4x.calls_count = 0;
	fake_scd4x.attrs_count = 0;
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	zboss_fake_reset();
	fake_scd4x_reset();
	/* Reset the periodic measurement state left by the previous test.
	 * Init writes the settings, which restarts measurement: wait for its
	 * first sample.
	 */
	air_quality_monitor_init();
	k_sleep(FIRST_SAMPLE_WAIT);
	forget_calls();
}

static void *setup(void)
{
	return NULL;
}

ZTEST_SUITE(air_quality_monitor, NULL, setup, before, NULL, NULL);

static struct sensor_value sv(int32_t val1, int32_t val2)
{
	return (struct sensor_value){ .val1 = val1, .val2 = val2 };
}

/* Check the single recorded attribute write, return its value bytes */
static const zb_uint8_t *assert_one_write(zb_uint16_t cluster_id, zb_uint16_t attr_id)
{
	zassert_equal(zboss_fake.set_attr_count, 1, "expected exactly one attribute write");

	const struct zboss_fake_set_attr *rec = &zboss_fake.set_attr[0];

	zassert_equal(rec->ep, AIR_QUALITY_MONITOR_ENDPOINT_NB);
	zassert_equal(rec->cluster_id, cluster_id);
	zassert_equal(rec->cluster_role, ZB_ZCL_CLUSTER_SERVER_ROLE);
	zassert_equal(rec->attr_id, attr_id);
	zassert_false(rec->check_access, "local update must not check write access");

	return rec->value;
}

static int16_t written_int16(zb_uint16_t cluster_id, zb_uint16_t attr_id)
{
	int16_t v;

	memcpy(&v, assert_one_write(cluster_id, attr_id), sizeof(v));
	return v;
}

static float written_float(zb_uint16_t cluster_id, zb_uint16_t attr_id)
{
	float v;

	memcpy(&v, assert_one_write(cluster_id, attr_id), sizeof(v));
	return v;
}

static void assert_calls(const enum fake_scd4x_call *expected, size_t count)
{
	zassert_equal(fake_scd4x.calls_count, count, "SCD4x call count");
	for (size_t i = 0; i < count; i++) {
		zassert_equal(fake_scd4x.calls[i], expected[i], "SCD4x call %zu", i);
	}
}

static void assert_attr(size_t i, enum sensor_attribute_scd4x attr, int32_t value)
{
	zassert_true(i < fake_scd4x.attrs_count, "missing attribute write %zu", i);

	const struct fake_scd4x_attr *a = &fake_scd4x.attrs[i];

	zassert_equal(a->chan, SENSOR_CHAN_ALL, "attribute write %zu channel", i);
	zassert_equal((int)a->attr, (int)attr, "attribute write %zu attribute", i);
	zassert_equal(a->val.val1, value, "attribute write %zu value", i);
	zassert_equal(a->val.val2, 0, "attribute write %zu fraction", i);
}

/* The settings from Kconfig, written from the first-th attribute write on */
static void assert_settings(size_t first)
{
	zassert_equal(fake_scd4x.attrs_count, first + 3, "settings writes");
	assert_attr(first, SENSOR_ATTR_SCD4X_TEMPERATURE_OFFSET,
		    CONFIG_AIR_MONITOR_SCD4X_TEMPERATURE_OFFSET);
	assert_attr(first + 1, SENSOR_ATTR_SCD4X_SENSOR_ALTITUDE, CONFIG_AIR_MONITOR_SCD4X_ALTITUDE);
	assert_attr(first + 2, SENSOR_ATTR_SCD4X_AUTOMATIC_CALIB_ENABLE,
		    IS_ENABLED(CONFIG_AIR_MONITOR_SCD4X_AUTO_CALIBRATION));
}

ZTEST(air_quality_monitor, test_check_air_quality_returns_fetch_result)
{
	zassert_equal(air_quality_monitor_check_air_quality(), 0);

	fake_scd4x.fetch_rc = -EIO;
	zassert_equal(air_quality_monitor_check_air_quality(), -EIO);
}

ZTEST(air_quality_monitor, test_temperature_scaled_by_100)
{
	fake_scd4x.temp = sv(23, 250000);
	zassert_equal(air_quality_monitor_update_temperature(), 0);
	zassert_equal(written_int16(ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
				    ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID),
		      2325);
}

ZTEST(air_quality_monitor, test_negative_temperature)
{
	fake_scd4x.temp = sv(-5, -750000);
	zassert_equal(air_quality_monitor_update_temperature(), 0);
	zassert_equal(written_int16(ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
				    ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID),
		      -575);
}

ZTEST(air_quality_monitor, test_temperature_read_error)
{
	fake_scd4x.temp_rc = -EIO;
	zassert_equal(air_quality_monitor_update_temperature(), -EIO);
	zassert_equal(zboss_fake.set_attr_count, 0, "nothing must be written on error");
}

ZTEST(air_quality_monitor, test_humidity_scaled_by_100)
{
	fake_scd4x.humidity = sv(45, 500000);
	zassert_equal(air_quality_monitor_update_humidity(), 0);
	zassert_equal(written_int16(ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
				    ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID),
		      4550);
}

ZTEST(air_quality_monitor, test_humidity_read_error)
{
	fake_scd4x.humidity_rc = -EIO;
	zassert_equal(air_quality_monitor_update_humidity(), -EIO);
	zassert_equal(zboss_fake.set_attr_count, 0);
}

ZTEST(air_quality_monitor, test_co2_written_as_fraction)
{
	double co2 = -1.0;

	fake_scd4x.co2 = sv(800, 0);
	zassert_equal(air_quality_monitor_update_co2(&co2), 0);
	zassert_equal(co2, 800.0, "ppm value returned to the caller");

	float v = written_float(ZB_ZCL_CLUSTER_ID_CONCENTRATION_MEASUREMENT,
				ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_ID);

	zassert_within(v, 800e-6f, 1e-10f, "800 ppm must be written as 0.0008, got %e",
		       (double)v);
}

ZTEST(air_quality_monitor, test_co2_full_scale_within_attribute_max)
{
	double co2;

	fake_scd4x.co2 = sv(40000, 0);
	zassert_equal(air_quality_monitor_update_co2(&co2), 0);

	float v = written_float(ZB_ZCL_CLUSTER_ID_CONCENTRATION_MEASUREMENT,
				ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_ID);

	zassert_true(v <= AIR_QUALITY_MONITOR_ATTR_CO2_MAX,
		     "SCD4x full scale exceeds MaxMeasuredValue");
}

ZTEST(air_quality_monitor, test_co2_zero_skipped)
{
	double co2 = -1.0;

	fake_scd4x.co2 = sv(0, 0);
	zassert_equal(air_quality_monitor_update_co2(&co2), 0, "warm-up is not an error");
	zassert_equal(co2, 0.0);
	zassert_equal(zboss_fake.set_attr_count, 0, "0 ppm must not be written");
}

ZTEST(air_quality_monitor, test_co2_read_error)
{
	double co2;

	fake_scd4x.co2_rc = -EIO;
	zassert_equal(air_quality_monitor_update_co2(&co2), -EIO);
	zassert_equal(zboss_fake.set_attr_count, 0);
}

ZTEST(air_quality_monitor, test_attribute_write_error_propagated)
{
	double co2;

	zboss_fake.set_attr_status = ZB_ZCL_STATUS_INVALID_VALUE;
	fake_scd4x.temp = sv(21, 0);
	fake_scd4x.humidity = sv(40, 0);
	fake_scd4x.co2 = sv(600, 0);

	zassert_equal(air_quality_monitor_update_temperature(), ZB_ZCL_STATUS_INVALID_VALUE);
	zassert_equal(air_quality_monitor_update_humidity(), ZB_ZCL_STATUS_INVALID_VALUE);
	zassert_equal(air_quality_monitor_update_co2(&co2), ZB_ZCL_STATUS_INVALID_VALUE);
}

K_THREAD_STACK_DEFINE(maintenance_stack, 2048);
static struct k_thread maintenance_thread;

static void calibrate_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	air_quality_monitor_calibrate();
}

/* Start a calibration in another thread and hold it inside its first SCD4x
 * command, with the sensor lock taken. Returns the semaphore that lets it
 * continue.
 */
static void start_held_calibration(struct k_sem *entered, struct k_sem *release)
{
	k_sem_init(entered, 0, 1);
	k_sem_init(release, 0, 1);
	fake_scd4x.entered = entered;
	fake_scd4x.release = release;

	k_thread_create(&maintenance_thread, maintenance_stack,
			K_THREAD_STACK_SIZEOF(maintenance_stack), calibrate_entry, NULL, NULL,
			NULL, K_PRIO_PREEMPT(1), 0, K_NO_WAIT);
	zassert_ok(k_sem_take(entered, K_SECONDS(1)), "calibration didn't start");
}

static void finish_held_calibration(struct k_sem *release)
{
	fake_scd4x.entered = NULL;
	fake_scd4x.release = NULL;
	k_sem_give(release);
	zassert_ok(k_thread_join(&maintenance_thread, K_SECONDS(1)), "calibration didn't end");
}

ZTEST(air_quality_monitor, test_check_skipped_while_maintenance_runs)
{
	struct k_sem entered, release;

	start_held_calibration(&entered, &release);

	/* The periodic read runs on the ZBOSS thread: it must not wait for
	 * the sensor or touch the bus, just report that it is busy.
	 */
	zassert_equal(air_quality_monitor_check_air_quality(), -EBUSY);

	finish_held_calibration(&release);
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN,
		      "measurement was just restarted");
	k_sleep(FIRST_SAMPLE_WAIT);
	zassert_equal(air_quality_monitor_check_air_quality(), 0);
}

ZTEST(air_quality_monitor, test_check_waits_for_first_sample_after_restart)
{
	zassert_equal(air_quality_monitor_calibrate(), 0);

	/* A fetch now would return the values from before the restart. Make
	 * it fail so a fetch would show up in the result.
	 */
	fake_scd4x.fetch_rc = -EIO;
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN);
	k_sleep(K_MSEC(2000));
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN);

	k_sleep(FIRST_SAMPLE_WAIT);
	zassert_equal(air_quality_monitor_check_air_quality(), -EIO, "sample must be fetched");
}

ZTEST(air_quality_monitor, test_init_writes_settings)
{
	static const enum fake_scd4x_call expected[] = { SETTINGS_CALLS };

	fake_scd4x_reset();
	air_quality_monitor_init();
	assert_calls(expected, ARRAY_SIZE(expected));
	assert_settings(0);

	/* Writing the settings restarted measurement */
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN);
}

ZTEST(air_quality_monitor, test_check_retries_failed_init)
{
	fake_scd4x_reset();
	fake_scd4x.rc[FAKE_SCD4X_ATTR_SET] = -EIO;
	air_quality_monitor_init();
	zassert_equal(fake_scd4x.calls_count, 1, "must stop at the first failed write");

	/* Measurement may be stopped: no fetch, which would return stale
	 * values, but another try. A failure counts as a failed reading.
	 */
	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), -EIO);
	zassert_equal(fake_scd4x.calls_count, 1);

	fake_scd4x.rc[FAKE_SCD4X_ATTR_SET] = 0;
	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN, "restarted");
	assert_settings(0);

	k_sleep(FIRST_SAMPLE_WAIT);
	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), 0);
	zassert_equal(fake_scd4x.calls_count, 0, "no more restarts");
}

ZTEST(air_quality_monitor, test_check_retries_failed_restart)
{
	fake_scd4x.rc[FAKE_SCD4X_FORCED_RECALIBRATION] = -EIO;
	fake_scd4x.rc[FAKE_SCD4X_ATTR_SET] = -EIO;
	zassert_equal(air_quality_monitor_calibrate(), -EIO);

	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), -EIO);
	zassert_equal(fake_scd4x.calls_count, 1);
	zassert_equal(fake_scd4x.calls[0], FAKE_SCD4X_ATTR_SET);

	fake_scd4x.rc[FAKE_SCD4X_ATTR_SET] = 0;
	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN, "restarted");
	assert_settings(0);

	k_sleep(FIRST_SAMPLE_WAIT);
	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), 0);
	zassert_equal(fake_scd4x.calls_count, 0, "no more restarts");
}

ZTEST(air_quality_monitor, test_calibrate_success)
{
	static const enum fake_scd4x_call expected[] = { FAKE_SCD4X_FORCED_RECALIBRATION };

	zassert_equal(air_quality_monitor_calibrate(), 0);
	assert_calls(expected, ARRAY_SIZE(expected));
	zassert_equal(fake_scd4x.frc_target, CONFIG_AIR_MONITOR_SCD4X_CALIBRATION_PPM);

	/* The driver restarted measurement */
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN);
}

ZTEST(air_quality_monitor, test_calibrate_failure_restarts_measurement)
{
	static const enum fake_scd4x_call expected[] = {
		FAKE_SCD4X_FORCED_RECALIBRATION,
		SETTINGS_CALLS,
	};

	fake_scd4x.rc[FAKE_SCD4X_FORCED_RECALIBRATION] = -EIO;
	zassert_equal(air_quality_monitor_calibrate(), -EIO);
	assert_calls(expected, ARRAY_SIZE(expected));
	assert_settings(0);
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN, "restarted");
}

ZTEST(air_quality_monitor, test_factory_reset_writes_settings_again)
{
	static const enum fake_scd4x_call expected[] = {
		FAKE_SCD4X_FACTORY_RESET,
		SETTINGS_CALLS,
	};

	zassert_equal(air_quality_monitor_factory_reset(), 0);
	assert_calls(expected, ARRAY_SIZE(expected));
	assert_settings(0);
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN, "restarted");
}

ZTEST(air_quality_monitor, test_factory_reset_failure_restarts_measurement)
{
	static const enum fake_scd4x_call expected[] = {
		FAKE_SCD4X_FACTORY_RESET,
		SETTINGS_CALLS,
	};

	fake_scd4x.rc[FAKE_SCD4X_FACTORY_RESET] = -EIO;
	zassert_equal(air_quality_monitor_factory_reset(), -EIO);
	assert_calls(expected, ARRAY_SIZE(expected));
}

ZTEST(air_quality_monitor, test_factory_reset_settings_failure)
{
	static const enum fake_scd4x_call expected[] = {
		FAKE_SCD4X_FACTORY_RESET,
		FAKE_SCD4X_ATTR_SET,
	};

	fake_scd4x.rc[FAKE_SCD4X_ATTR_SET] = -EIO;
	zassert_equal(air_quality_monitor_factory_reset(), -EIO,
		      "failed settings write must be reported");
	assert_calls(expected, ARRAY_SIZE(expected));

	/* Retried by the next check */
	forget_calls();
	zassert_equal(air_quality_monitor_check_air_quality(), -EIO);
	zassert_equal(fake_scd4x.calls_count, 1);
}

ZTEST(air_quality_monitor, test_sensor_self_check_success)
{
	static const enum fake_scd4x_call expected[] = { FAKE_SCD4X_SELF_TEST };

	zassert_equal(air_quality_monitor_self_test(), 0);
	assert_calls(expected, ARRAY_SIZE(expected));
	zassert_equal(air_quality_monitor_check_air_quality(), -EAGAIN, "restarted");
}

ZTEST(air_quality_monitor, test_sensor_self_check_failure_restarts_measurement)
{
	static const enum fake_scd4x_call expected[] = {
		FAKE_SCD4X_SELF_TEST,
		SETTINGS_CALLS,
	};

	fake_scd4x.rc[FAKE_SCD4X_SELF_TEST] = -EIO;
	zassert_equal(air_quality_monitor_self_test(), -EIO);
	assert_calls(expected, ARRAY_SIZE(expected));
	assert_settings(0);
}

ZTEST(air_quality_monitor, test_sensor_self_check_failure_reported_over_restart)
{
	fake_scd4x.rc[FAKE_SCD4X_SELF_TEST] = -ENODEV;
	fake_scd4x.rc[FAKE_SCD4X_ATTR_SET] = -EIO;
	zassert_equal(air_quality_monitor_self_test(), -ENODEV,
		      "the command's error, not the restart's");
}
