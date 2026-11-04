/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "co2_indicator.h"

enum co2_level co2_level_from_ppm(double ppm)
{
	if (ppm < CO2_PPM_ELEVATED_MIN) {
		return CO2_LEVEL_GOOD;
	}
	if (ppm > CO2_PPM_HIGH_ABOVE) {
		return CO2_LEVEL_HIGH;
	}
	return CO2_LEVEL_ELEVATED;
}

bool co2_reading_valid(bool read_ok, double ppm)
{
	return read_ok && ppm > 0.0;
}

enum co2_fault_event co2_fault_tracker_update(struct co2_fault_tracker *tracker, bool read_ok,
					      double ppm)
{
	if (co2_reading_valid(read_ok, ppm)) {
		bool was_faulty = tracker->fail_count >= CO2_FAULT_THRESHOLD;

		tracker->valid_seen = true;
		tracker->fail_count = 0;
		return was_faulty ? CO2_FAULT_EVENT_RECOVERED : CO2_FAULT_EVENT_NONE;
	}

	if (read_ok && !tracker->valid_seen) {
		/* Sensor still warming up after boot */
		return CO2_FAULT_EVENT_NONE;
	}

	if (tracker->fail_count < CO2_FAULT_THRESHOLD) {
		tracker->fail_count++;
		if (tracker->fail_count == CO2_FAULT_THRESHOLD) {
			return CO2_FAULT_EVENT_FAULT;
		}
	}

	return CO2_FAULT_EVENT_NONE;
}
