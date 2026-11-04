/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <sensor/scd4x/scd4x.h>

#include "fake_scd4x.h"

struct fake_scd4x_state fake_scd4x;

void fake_scd4x_reset(void)
{
	memset(&fake_scd4x, 0, sizeof(fake_scd4x));
}

static int fake_sample_fetch(const struct device *dev, enum sensor_channel chan)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(chan);

	return fake_scd4x.fetch_rc;
}

static int fake_channel_get(const struct device *dev, enum sensor_channel chan,
			    struct sensor_value *val)
{
	ARG_UNUSED(dev);

	const struct sensor_value *src;
	int rc;

	switch (chan) {
	case SENSOR_CHAN_AMBIENT_TEMP:
		src = &fake_scd4x.temp;
		rc = fake_scd4x.temp_rc;
		break;
	case SENSOR_CHAN_HUMIDITY:
		src = &fake_scd4x.humidity;
		rc = fake_scd4x.humidity_rc;
		break;
	case SENSOR_CHAN_CO2:
		src = &fake_scd4x.co2;
		rc = fake_scd4x.co2_rc;
		break;
	default:
		return -ENOTSUP;
	}

	/* Like a real driver, leave the output untouched on failure */
	if (rc == 0) {
		*val = *src;
	}

	return rc;
}

static const struct sensor_driver_api fake_scd4x_api = {
	.sample_fetch = fake_sample_fetch,
	.channel_get = fake_channel_get,
};

static int fake_scd4x_init(const struct device *dev)
{
	ARG_UNUSED(dev);

	return 0;
}

DEVICE_DT_DEFINE(DT_INST(0, sensirion_scd4x), fake_scd4x_init, NULL, NULL, NULL, POST_KERNEL,
		 CONFIG_KERNEL_INIT_PRIORITY_DEVICE, &fake_scd4x_api);

static int record(enum fake_scd4x_call call)
{
	if (fake_scd4x.calls_count < FAKE_SCD4X_MAX_CALLS) {
		fake_scd4x.calls[fake_scd4x.calls_count++] = call;
	}

	if (fake_scd4x.entered) {
		k_sem_give(fake_scd4x.entered);
	}
	if (fake_scd4x.release) {
		k_sem_take(fake_scd4x.release, K_FOREVER);
	}

	return fake_scd4x.rc[call];
}

int sensirion_scd4x_start_periodic_measurement(const struct device *dev)
{
	ARG_UNUSED(dev);
	return record(FAKE_SCD4X_START_PERIODIC);
}

int sensirion_scd4x_stop_periodic_measurement(const struct device *dev)
{
	ARG_UNUSED(dev);
	return record(FAKE_SCD4X_STOP_PERIODIC);
}

int sensirion_scd4x_calibrate(const struct device *dev)
{
	ARG_UNUSED(dev);
	return record(FAKE_SCD4X_CALIBRATE);
}

int sensirion_scd4x_factory_reset(const struct device *dev)
{
	ARG_UNUSED(dev);
	return record(FAKE_SCD4X_FACTORY_RESET);
}

int sensirion_scd4x_self_test(const struct device *dev)
{
	ARG_UNUSED(dev);
	return record(FAKE_SCD4X_SELF_TEST);
}
