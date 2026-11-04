/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Tests for the RGB LED air quality indication state machine */

#include <zephyr/ztest.h>

#include "fake_led_strip.h"

/* Included to reach (and reset) the module's static state */
#include "rgb_led.c"

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	/* Power-on state of the module */
	measured_color = COLOR_NONE;
	shown_color = COLOR_NONE;
	active = false;
	ready = false;
	preview_active = false;

	fake_led_strip_reset();
	rgb_led_init();
}

ZTEST_SUITE(rgb_led, NULL, NULL, before, NULL, NULL);

static void assert_pixel(uint8_t r, uint8_t g, uint8_t b)
{
	const struct led_rgb *p = &fake_led_strip.last_pixel;

	zassert_true(p->r == r && p->g == g && p->b == b,
		     "expected (%02x,%02x,%02x), strip shows (%02x,%02x,%02x)", r, g, b, p->r,
		     p->g, p->b);
}

static void assert_off(void)
{
	assert_pixel(0x00, 0x00, 0x00);
}

ZTEST(rgb_led, test_init_clears_strip)
{
	/* The WS2812 keeps its color across a soft reset */
	zassert_equal(fake_led_strip.update_count, 1, "init must write the strip once");
	zassert_equal(fake_led_strip.last_num_pixels, 1, "chain-length from devicetree");
	assert_off();
}

ZTEST(rgb_led, test_measurement_while_off_not_shown)
{
	rgb_led_red();
	rgb_led_green();

	zassert_equal(fake_led_strip.update_count, 1, "only the init write");
	assert_off();
}

ZTEST(rgb_led, test_toggle_on_restores_last_measurement)
{
	rgb_led_red();
	rgb_led_toggle_state();

	zassert_equal(fake_led_strip.update_count, 2);
	assert_pixel(0x20, 0x00, 0x00);
}

ZTEST(rgb_led, test_toggle_on_without_measurement)
{
	rgb_led_toggle_state();
	zassert_equal(fake_led_strip.update_count, 1, "no color known yet, nothing to show");

	rgb_led_green();
	zassert_equal(fake_led_strip.update_count, 2, "first measurement is shown right away");
	assert_pixel(0x00, 0x20, 0x00);
}

ZTEST(rgb_led, test_colors)
{
	rgb_led_toggle_state();

	rgb_led_green();
	assert_pixel(0x00, 0x20, 0x00);
	rgb_led_orange();
	assert_pixel(0x20, 0x10, 0x00);
	rgb_led_red();
	assert_pixel(0x20, 0x00, 0x00);
	rgb_led_fault();
	assert_pixel(0x14, 0x00, 0x20);

	zassert_equal(fake_led_strip.update_count, 5, "init + one write per color change");
}

ZTEST(rgb_led, test_same_color_written_once)
{
	rgb_led_toggle_state();
	rgb_led_orange();
	rgb_led_orange();
	rgb_led_orange();

	zassert_equal(fake_led_strip.update_count, 2);
}

ZTEST(rgb_led, test_toggle_off_and_on)
{
	rgb_led_toggle_state();
	rgb_led_orange();

	rgb_led_toggle_state();
	zassert_equal(fake_led_strip.update_count, 3);
	assert_off();

	rgb_led_toggle_state();
	zassert_equal(fake_led_strip.update_count, 4);
	assert_pixel(0x20, 0x10, 0x00);
}

ZTEST(rgb_led, test_measurement_while_off_shown_on_toggle)
{
	rgb_led_toggle_state();
	rgb_led_green();
	rgb_led_toggle_state();

	/* Air quality changes while the indication is off */
	rgb_led_red();
	rgb_led_fault();
	zassert_equal(fake_led_strip.update_count, 3, "no writes while off");

	rgb_led_toggle_state();
	assert_pixel(0x14, 0x00, 0x20);
}

ZTEST(rgb_led, test_failed_write_retried)
{
	rgb_led_toggle_state();

	fake_led_strip.update_rc = -EIO;
	rgb_led_green();
	zassert_equal(fake_led_strip.update_count, 2);

	/* Same color again: the failed write must be retried, not skipped */
	fake_led_strip.update_rc = 0;
	rgb_led_green();
	zassert_equal(fake_led_strip.update_count, 3);
	assert_pixel(0x00, 0x20, 0x00);

	/* Written successfully now, no further writes */
	rgb_led_green();
	zassert_equal(fake_led_strip.update_count, 3);
}

ZTEST(rgb_led, test_failed_off_write_retried)
{
	rgb_led_toggle_state();
	rgb_led_red();

	fake_led_strip.update_rc = -EIO;
	rgb_led_toggle_state();
	zassert_equal(fake_led_strip.update_count, 3);

	fake_led_strip.update_rc = 0;
	rgb_led_red();
	zassert_equal(fake_led_strip.update_count, 4, "OFF must be retried on the next call");
	assert_off();
}

ZTEST(rgb_led, test_preview_palette_color)
{
	rgb_led_toggle_state();
	rgb_led_green();

	zassert_ok(rgb_led_preview_palette("purple"));
	assert_pixel(0x14, 0x00, 0x20);
	zassert_equal(fake_led_strip.update_count, 3);

	/* Measurements and toggling are tracked but not shown */
	rgb_led_red();
	rgb_led_toggle_state();
	rgb_led_toggle_state();
	zassert_equal(fake_led_strip.update_count, 3, "no writes during a preview");
	assert_pixel(0x14, 0x00, 0x20);

	rgb_led_preview_end();
	zassert_equal(fake_led_strip.update_count, 4);
	assert_pixel(0x20, 0x00, 0x00);
}

ZTEST(rgb_led, test_preview_any_color_then_off)
{
	/* Indication switched off */
	rgb_led_green();

	zassert_ok(rgb_led_preview((struct led_rgb){ .r = 0x01, .g = 0x80, .b = 0xff }));
	assert_pixel(0x01, 0x80, 0xff);

	rgb_led_preview_end();
	assert_off();
}

ZTEST(rgb_led, test_preview_end_without_measurement)
{
	rgb_led_toggle_state();

	zassert_ok(rgb_led_preview_palette("red"));
	rgb_led_preview_end();

	/* Nothing measured yet: the preview color must not stay on */
	assert_off();
}

ZTEST(rgb_led, test_preview_same_as_shown_color_restored)
{
	rgb_led_toggle_state();
	rgb_led_orange();

	zassert_ok(rgb_led_preview_palette("green"));
	rgb_led_preview_end();

	zassert_equal(fake_led_strip.update_count, 4, "orange is written again");
	assert_pixel(0x20, 0x10, 0x00);
}

ZTEST(rgb_led, test_preview_failed_write_reported)
{
	fake_led_strip.update_rc = -EIO;
	zassert_equal(rgb_led_preview_palette("green"), -EIO);

	fake_led_strip.update_rc = 0;
	rgb_led_preview_end();
	assert_off();
}

ZTEST(rgb_led, test_preview_unknown_name)
{
	zassert_equal(rgb_led_preview_palette("blue"), -EINVAL);
	zassert_equal(fake_led_strip.update_count, 1, "only the init write");
}

ZTEST(rgb_led, test_preview_end_without_preview)
{
	rgb_led_preview_end();
	zassert_equal(fake_led_strip.update_count, 1, "only the init write");
}

ZTEST(rgb_led, test_palette_names)
{
	static const char *const expected[] = { "green", "orange", "red", "purple", "off" };
	const char *help;
	size_t i;

	for (i = 0; rgb_led_palette_name(i, &help) != NULL; i++) {
		zassert_true(i < ARRAY_SIZE(expected), "unexpected palette entry");
		zassert_equal(strcmp(rgb_led_palette_name(i, NULL), expected[i]), 0,
			      "palette entry %zu", i);
		zassert_not_null(help);
		zassert_ok(rgb_led_preview_palette(expected[i]));
	}
	zassert_equal(i, ARRAY_SIZE(expected));
	assert_off();
}
