/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>

#include "fake_led_strip.h"

struct fake_led_strip_state fake_led_strip;

void fake_led_strip_reset(void)
{
	memset(&fake_led_strip, 0, sizeof(fake_led_strip));
}

static int fake_update_rgb(const struct device *dev, struct led_rgb *pixels, size_t num_pixels)
{
	ARG_UNUSED(dev);

	fake_led_strip.update_count++;
	fake_led_strip.last_pixel = pixels[0];
	fake_led_strip.last_num_pixels = num_pixels;

	return fake_led_strip.update_rc;
}

static int fake_update_channels(const struct device *dev, uint8_t *channels, size_t num_channels)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(channels);
	ARG_UNUSED(num_channels);

	return -ENOTSUP;
}

static const struct led_strip_driver_api fake_led_strip_api = {
	.update_rgb = fake_update_rgb,
	.update_channels = fake_update_channels,
};

static int fake_led_strip_init(const struct device *dev)
{
	ARG_UNUSED(dev);

	return IS_ENABLED(CONFIG_TEST_LED_STRIP_INIT_FAIL) ? -EIO : 0;
}

DEVICE_DT_DEFINE(DT_NODELABEL(test_led_strip), fake_led_strip_init, NULL, NULL, NULL, POST_KERNEL,
		 CONFIG_KERNEL_INIT_PRIORITY_DEVICE, &fake_led_strip_api);
