/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Tests for the CO2 level classification and sensor fault tracking that
 * drive the RGB LED indication in check_air_quality().
 */

#include <zephyr/ztest.h>

#include "co2_indicator.h"

static struct co2_fault_tracker tracker;

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	tracker = (struct co2_fault_tracker){ 0 };
}

ZTEST_SUITE(co2_indicator, NULL, NULL, before, NULL, NULL);

/* Feed one failed sensor read */
static enum co2_fault_event fail(void)
{
	return co2_fault_tracker_update(&tracker, false, 0.0);
}

/* Feed one successful read */
static enum co2_fault_event read(double ppm)
{
	return co2_fault_tracker_update(&tracker, true, ppm);
}

ZTEST(co2_indicator, test_level_boundaries)
{
	zassert_equal(co2_level_from_ppm(400.0), CO2_LEVEL_GOOD);
	zassert_equal(co2_level_from_ppm(999.9), CO2_LEVEL_GOOD);
	zassert_equal(co2_level_from_ppm(1000.0), CO2_LEVEL_ELEVATED);
	zassert_equal(co2_level_from_ppm(1600.0), CO2_LEVEL_ELEVATED);
	zassert_equal(co2_level_from_ppm(1600.1), CO2_LEVEL_HIGH);
	zassert_equal(co2_level_from_ppm(40000.0), CO2_LEVEL_HIGH);
}

ZTEST(co2_indicator, test_reading_valid)
{
	zassert_true(co2_reading_valid(true, 400.0));
	zassert_true(co2_reading_valid(true, 0.5));
	zassert_false(co2_reading_valid(true, 0.0), "0 ppm means the sensor isn't ready");
	zassert_false(co2_reading_valid(true, -1.0));
	zassert_false(co2_reading_valid(false, 400.0), "value of a failed read is ignored");
}

ZTEST(co2_indicator, test_warmup_zero_readings_are_ignored)
{
	for (int i = 0; i < 10 * CO2_FAULT_THRESHOLD; i++) {
		zassert_equal(read(0.0), CO2_FAULT_EVENT_NONE);
	}

	zassert_equal(tracker.fail_count, 0, "warm-up readings must not count as failures");
	zassert_false(tracker.valid_seen);
}

ZTEST(co2_indicator, test_read_errors_count_before_first_valid_reading)
{
	zassert_equal(fail(), CO2_FAULT_EVENT_NONE);
	zassert_equal(fail(), CO2_FAULT_EVENT_NONE);
	zassert_equal(fail(), CO2_FAULT_EVENT_FAULT,
		      "a sensor that never answers must be reported as faulty");
}

ZTEST(co2_indicator, test_fault_reported_once_at_threshold)
{
	zassert_equal(read(800.0), CO2_FAULT_EVENT_NONE);

	for (int i = 1; i < CO2_FAULT_THRESHOLD; i++) {
		zassert_equal(fail(), CO2_FAULT_EVENT_NONE, "failure %d", i);
	}
	zassert_equal(fail(), CO2_FAULT_EVENT_FAULT);

	/* Further failures keep the fault but don't report it again */
	zassert_equal(fail(), CO2_FAULT_EVENT_NONE);
	zassert_equal(fail(), CO2_FAULT_EVENT_NONE);
	zassert_equal(tracker.fail_count, CO2_FAULT_THRESHOLD, "count must saturate");
}

ZTEST(co2_indicator, test_valid_reading_resets_count)
{
	for (int i = 1; i < CO2_FAULT_THRESHOLD; i++) {
		fail();
	}

	zassert_equal(read(800.0), CO2_FAULT_EVENT_NONE, "no fault was reported, no recovery");
	zassert_equal(tracker.fail_count, 0);

	/* The count starts over, a full streak is needed again */
	for (int i = 1; i < CO2_FAULT_THRESHOLD; i++) {
		zassert_equal(fail(), CO2_FAULT_EVENT_NONE);
	}
	zassert_equal(fail(), CO2_FAULT_EVENT_FAULT);
}

ZTEST(co2_indicator, test_recovery_after_fault)
{
	for (int i = 0; i < CO2_FAULT_THRESHOLD; i++) {
		fail();
	}

	zassert_equal(read(1200.0), CO2_FAULT_EVENT_RECOVERED);
	zassert_equal(tracker.fail_count, 0);
	zassert_equal(read(1200.0), CO2_FAULT_EVENT_NONE, "recovery is reported once");
}

ZTEST(co2_indicator, test_zero_after_valid_reading_is_failure)
{
	zassert_equal(read(800.0), CO2_FAULT_EVENT_NONE);

	for (int i = 1; i < CO2_FAULT_THRESHOLD; i++) {
		zassert_equal(read(0.0), CO2_FAULT_EVENT_NONE);
	}
	zassert_equal(read(0.0), CO2_FAULT_EVENT_FAULT,
		      "0 ppm after the sensor was running means it stopped measuring");
}

ZTEST(co2_indicator, test_mixed_failures_count_together)
{
	zassert_equal(read(800.0), CO2_FAULT_EVENT_NONE);
	zassert_equal(fail(), CO2_FAULT_EVENT_NONE);
	zassert_equal(read(0.0), CO2_FAULT_EVENT_NONE);
	zassert_equal(fail(), CO2_FAULT_EVENT_FAULT);
}
