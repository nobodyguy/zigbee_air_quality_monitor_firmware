/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Fake SCD4x device for the sensirion,scd40 devicetree node. Implements the
 * sensor API and the scd4x_* functions of Zephyr's SCD4x driver.
 */

#ifndef FAKE_SCD4X_H
#define FAKE_SCD4X_H

#include <stddef.h>
#include <stdint.h>
#include <zephyr/drivers/sensor.h>

enum fake_scd4x_call {
	FAKE_SCD4X_ATTR_SET,
	FAKE_SCD4X_FORCED_RECALIBRATION,
	FAKE_SCD4X_SELF_TEST,
	FAKE_SCD4X_FACTORY_RESET,
	FAKE_SCD4X_CALL_COUNT,
};

#define FAKE_SCD4X_MAX_CALLS 16

/* Arguments of one sensor_attr_set() call */
struct fake_scd4x_attr {
	enum sensor_channel chan;
	enum sensor_attribute attr;
	struct sensor_value val;
};

struct fake_scd4x_state {
	/* Returned by sensor_sample_fetch() */
	int fetch_rc;

	/* Channel values and sensor_channel_get() results */
	struct sensor_value temp;
	struct sensor_value humidity;
	struct sensor_value co2;
	int temp_rc;
	int humidity_rc;
	int co2_rc;

	/* Returned by sensor_attr_set() and the scd4x_* functions, by call type */
	int rc[FAKE_SCD4X_CALL_COUNT];

	/* sensor_attr_set() and scd4x_* calls in order */
	enum fake_scd4x_call calls[FAKE_SCD4X_MAX_CALLS];
	size_t calls_count;

	/* Arguments of the sensor_attr_set() calls, in order */
	struct fake_scd4x_attr attrs[FAKE_SCD4X_MAX_CALLS];
	size_t attrs_count;

	/* Target of the last scd4x_forced_recalibration() call */
	uint16_t frc_target;

	/* If set, every call gives `entered` and then waits for `release`,
	 * so a test can hold a maintenance command in progress.
	 */
	struct k_sem *entered;
	struct k_sem *release;
};

extern struct fake_scd4x_state fake_scd4x;

void fake_scd4x_reset(void);

#endif /* FAKE_SCD4X_H */
