/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Fake SCD4x device for the sensirion,scd4x devicetree node. Implements the
 * sensor API and the sensirion_scd4x_* driver functions.
 */

#ifndef FAKE_SCD4X_H
#define FAKE_SCD4X_H

#include <stddef.h>
#include <zephyr/drivers/sensor.h>

enum fake_scd4x_call {
	FAKE_SCD4X_START_PERIODIC,
	FAKE_SCD4X_STOP_PERIODIC,
	FAKE_SCD4X_CALIBRATE,
	FAKE_SCD4X_FACTORY_RESET,
	FAKE_SCD4X_SELF_TEST,
	FAKE_SCD4X_CALL_COUNT,
};

#define FAKE_SCD4X_MAX_CALLS 8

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

	/* Returned by the sensirion_scd4x_* functions, by call type */
	int rc[FAKE_SCD4X_CALL_COUNT];

	/* sensirion_scd4x_* calls in order */
	enum fake_scd4x_call calls[FAKE_SCD4X_MAX_CALLS];
	size_t calls_count;

	/* If set, every sensirion_scd4x_* call gives `entered` and then waits
	 * for `release`, so a test can hold a maintenance command in progress.
	 */
	struct k_sem *entered;
	struct k_sem *release;
};

extern struct fake_scd4x_state fake_scd4x;

void fake_scd4x_reset(void);

#endif /* FAKE_SCD4X_H */
