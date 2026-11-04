/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* RGB LED with a strip device that failed to initialize. Built with
 * CONFIG_TEST_LED_STRIP_INIT_FAIL=y.
 */

#include <zephyr/ztest.h>

#include "fake_led_strip.h"

/* Included to reach (and reset) the module's static state */
#include "rgb_led.c"

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	measured_color = COLOR_NONE;
	shown_color = COLOR_NONE;
	active = false;
	ready = false;
	preview_active = false;

	fake_led_strip_reset();
	rgb_led_init();
}

ZTEST_SUITE(rgb_led_not_ready, NULL, NULL, before, NULL, NULL);

ZTEST(rgb_led_not_ready, test_device_reported_not_ready)
{
	zassert_false(device_is_ready(strip));
}

ZTEST(rgb_led_not_ready, test_strip_never_written)
{
	zassert_equal(fake_led_strip.update_count, 0, "init must not touch an unready strip");

	rgb_led_toggle_state();
	rgb_led_green();
	rgb_led_orange();
	rgb_led_red();
	rgb_led_fault();
	rgb_led_toggle_state();

	zassert_equal(fake_led_strip.update_count, 0);
}

ZTEST(rgb_led_not_ready, test_preview_reports_not_ready)
{
	zassert_equal(rgb_led_preview((struct led_rgb){ .r = 0x20 }), -ENODEV);
	zassert_equal(rgb_led_preview_palette("purple"), -ENODEV);
	rgb_led_preview_end();

	zassert_equal(fake_led_strip.update_count, 0);
}
