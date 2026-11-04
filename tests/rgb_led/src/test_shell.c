/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Tests for the 'led' shell commands in rgb_led_shell.c, run through the
 * dummy shell backend. Built with CONFIG_TEST_LED_SHELL=y.
 */

#include <string.h>
#include <zephyr/shell/shell.h>
#include <zephyr/shell/shell_dummy.h>
#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>

#include "fake_led_strip.h"
#include "rgb_led.h"

static const struct shell *sh;

static void *setup(void)
{
	sh = shell_backend_dummy_get_ptr();
	WAIT_FOR(shell_ready(sh), 20000, k_msleep(1));
	zassert_true(shell_ready(sh), "timed out waiting for dummy shell backend");

	rgb_led_init();
	return NULL;
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	rgb_led_preview_end();
	fake_led_strip_reset();
	shell_backend_dummy_clear_output(sh);
}

ZTEST_SUITE(rgb_led_shell, NULL, setup, before, NULL, NULL);

/* Output of the last run(). The dummy backend resets its buffer when the
 * output is read, so it is captured once per command.
 */
static char output[CONFIG_SHELL_BACKEND_DUMMY_BUF_SIZE + 1];

static int run(const char *cmd)
{
	size_t size;

	shell_backend_dummy_clear_output(sh);
	int rc = shell_execute_cmd(sh, cmd);

	strncpy(output, shell_backend_dummy_get_output(sh, &size), sizeof(output) - 1);
	return rc;
}

static void assert_output_contains(const char *text)
{
	zassert_not_null(strstr(output, text), "'%s' not in output: %s", text, output);
}

static void assert_pixel(uint8_t r, uint8_t g, uint8_t b)
{
	const struct led_rgb *p = &fake_led_strip.last_pixel;

	zassert_true(p->r == r && p->g == g && p->b == b,
		     "expected (%02x,%02x,%02x), strip shows (%02x,%02x,%02x)", r, g, b, p->r,
		     p->g, p->b);
}

ZTEST(rgb_led_shell, test_color_purple)
{
	zassert_ok(run("led color purple"));
	assert_pixel(0x14, 0x00, 0x20);
	assert_output_contains("Showing purple");
}

ZTEST(rgb_led_shell, test_every_palette_color)
{
	const char *name;

	for (size_t i = 0; (name = rgb_led_palette_name(i, NULL)) != NULL; i++) {
		char cmd[32];

		snprintk(cmd, sizeof(cmd), "led color %s", name);
		zassert_ok(run(cmd), "'%s' failed", cmd);
	}
}

ZTEST(rgb_led_shell, test_color_unknown)
{
	zassert_not_equal(run("led color blue"), 0);
	zassert_equal(fake_led_strip.update_count, 0);
}

ZTEST(rgb_led_shell, test_color_without_name)
{
	zassert_not_equal(run("led color"), 0);
	zassert_equal(fake_led_strip.update_count, 0);
}

ZTEST(rgb_led_shell, test_rgb_decimal_and_hex)
{
	zassert_ok(run("led rgb 20 0 32"));
	assert_pixel(20, 0, 32);

	zassert_ok(run("led rgb 0xff 0x10 255"));
	assert_pixel(0xff, 0x10, 0xff);
	assert_output_contains("r=255 g=16 b=255");
}

ZTEST(rgb_led_shell, test_rgb_invalid_components)
{
	zassert_not_equal(run("led rgb 256 0 0"), 0);
	assert_output_contains("Invalid color component '256'");
	zassert_not_equal(run("led rgb 1 x 0"), 0);
	zassert_not_equal(run("led rgb -1 0 0"), 0);
	zassert_not_equal(run("led rgb 1 2"), 0, "three components required");
	zassert_equal(fake_led_strip.update_count, 0);
}

ZTEST(rgb_led_shell, test_auto_ends_preview)
{
	/* The indication is off after init, so auto switches the LED off */
	zassert_ok(run("led color red"));
	zassert_ok(run("led auto"));
	zassert_equal(fake_led_strip.update_count, 2);
	assert_pixel(0x00, 0x00, 0x00);
	assert_output_contains("air quality indication");
}

ZTEST(rgb_led_shell, test_help_lists_palette)
{
	/* The shell returns a non-zero code after printing help */
	(void)run("led color -h");
	assert_output_contains("purple");
	assert_output_contains("CO2 sensor fault");
}
