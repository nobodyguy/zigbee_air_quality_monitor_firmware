/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Fake LED strip device for the vnd,led-strip devicetree node */

#ifndef FAKE_LED_STRIP_H
#define FAKE_LED_STRIP_H

#include <stddef.h>
#include <zephyr/drivers/led_strip.h>

struct fake_led_strip_state {
	/* Number of led_strip_update_rgb() calls */
	size_t update_count;
	/* Arguments of the last call */
	struct led_rgb last_pixel;
	size_t last_num_pixels;
	/* Returned by led_strip_update_rgb() */
	int update_rc;
};

extern struct fake_led_strip_state fake_led_strip;

void fake_led_strip_reset(void);

#endif /* FAKE_LED_STRIP_H */
