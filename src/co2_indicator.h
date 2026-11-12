/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef CO2_INDICATOR_H
#define CO2_INDICATOR_H

#include <stdbool.h>
#include <stdint.h>

/* Consecutive failed CO2 readings before a sensor fault is indicated */
#define CO2_FAULT_THRESHOLD 3

/* Below this CO2 concentration the air quality is good */
#define CO2_PPM_ELEVATED_MIN 1000.0
/* Above this CO2 concentration the air quality is poor */
#define CO2_PPM_HIGH_ABOVE 1600.0

enum co2_level {
	CO2_LEVEL_GOOD,     /* < 1000 ppm */
	CO2_LEVEL_ELEVATED, /* 1000 - 1600 ppm */
	CO2_LEVEL_HIGH,     /* > 1600 ppm */
};

enum co2_fault_event {
	CO2_FAULT_EVENT_NONE,
	/* CO2_FAULT_THRESHOLD consecutive readings failed, reported once */
	CO2_FAULT_EVENT_FAULT,
	/* First valid reading after a reported fault */
	CO2_FAULT_EVENT_RECOVERED,
};

/* Tracks consecutive failed CO2 readings. Zero-initialize before first use. */
struct co2_fault_tracker {
	uint8_t fail_count;
	/* At least one valid reading was seen since boot */
	bool valid_seen;
};

/**
 * @brief Map a CO2 concentration to an air quality level.
 */
enum co2_level co2_level_from_ppm(double ppm);

/**
 * @brief Whether a CO2 reading holds a usable concentration.
 *
 * The SCD4x reports 0 ppm until its first measurement cycle completes, and
 * occasionally for a single disturbed measurement, so a successful read of
 * 0 ppm is not a usable value.
 *
 * @param read_ok  The sensor was read and the attribute updated successfully.
 * @param ppm      CO2 concentration from the reading, ignored if !read_ok.
 */
bool co2_reading_valid(bool read_ok, double ppm);

/**
 * @brief Account one CO2 reading.
 *
 * A valid reading resets the failure count. A failed read, or 0 ppm after a
 * valid reading was already seen, counts as a failure. 0 ppm before the first
 * valid reading means the sensor is still warming up after boot and is
 * neither a failure nor a recovery.
 *
 * @return CO2_FAULT_EVENT_FAULT once when the failure count reaches
 *         CO2_FAULT_THRESHOLD, CO2_FAULT_EVENT_RECOVERED on the first valid
 *         reading after that, CO2_FAULT_EVENT_NONE otherwise.
 */
enum co2_fault_event co2_fault_tracker_update(struct co2_fault_tracker *tracker, bool read_ok,
					      double ppm);

#endif /* CO2_INDICATOR_H */
