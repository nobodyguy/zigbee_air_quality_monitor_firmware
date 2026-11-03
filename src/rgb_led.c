/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>

#include "rgb_led.h"

LOG_MODULE_REGISTER(rgb_led, CONFIG_ZIGBEE_AIR_QUALITY_MONITOR_LOG_LEVEL);

#define STRIP_NODE DT_ALIAS(led_strip)
#define STRIP_NUM_PIXELS DT_PROP(DT_ALIAS(led_strip), chain_length)

#define RGB(_r, _g, _b) { .r = (_r), .g = (_g), .b = (_b) }

enum rgb_led_color {
	COLOR_RED,
	COLOR_GREEN,
	COLOR_ORANGE,
	COLOR_OFF,
	COLOR_FAULT,
	COLOR_NONE, /* no measurement received yet */
};

static const struct led_rgb colors[] = {
	[COLOR_RED] = RGB(0x20, 0x00, 0x00),
	[COLOR_GREEN] = RGB(0x00, 0x20, 0x00),
	[COLOR_ORANGE] = RGB(0x20, 0x10, 0x00),
	[COLOR_OFF] = RGB(0x00, 0x00, 0x00),
	[COLOR_FAULT] = RGB(0x14, 0x00, 0x20), /* purple: sensor fault */
};

static const struct device *const strip = DEVICE_DT_GET(STRIP_NODE);

/* Called from both the button handler and the ZBOSS thread. */
static K_MUTEX_DEFINE(rgb_led_lock);

/* Last color requested by an air quality measurement. Kept while the LED
 * is switched off so it can be restored immediately when switched back on.
 */
static enum rgb_led_color measured_color = COLOR_NONE;
/* Color last written successfully to the strip, COLOR_NONE if unknown. */
static enum rgb_led_color shown_color = COLOR_NONE;
static bool active;
static bool ready;

/* Bring the strip in line with the requested state. Must be called with
 * rgb_led_lock held. A failed write leaves shown_color unknown, so the
 * next call retries it.
 */
static void sync_strip(void)
{
	enum rgb_led_color target = active ? measured_color : COLOR_OFF;

	if (!ready || target == COLOR_NONE || target == shown_color) {
		return;
	}

	struct led_rgb pixel = colors[target];
	int rc = led_strip_update_rgb(strip, &pixel, STRIP_NUM_PIXELS);

	if (rc) {
		LOG_ERR("couldn't update strip: %d", rc);
		shown_color = COLOR_NONE;
	} else {
		shown_color = target;
	}
}

void rgb_led_init(void)
{
	k_mutex_lock(&rgb_led_lock, K_FOREVER);
	ready = device_is_ready(strip);
	if (ready) {
		LOG_DBG("Found LED strip device %s", strip->name);
		/* The WS2812 keeps its last color across a soft reset, so
		 * always write the current state explicitly at boot.
		 */
		sync_strip();
	} else {
		LOG_ERR("LED strip device %s is not ready", strip->name);
	}
	k_mutex_unlock(&rgb_led_lock);
}

static void set_measured_color(enum rgb_led_color color)
{
	k_mutex_lock(&rgb_led_lock, K_FOREVER);
	measured_color = color;
	sync_strip();
	k_mutex_unlock(&rgb_led_lock);
}

void rgb_led_toggle_state(void)
{
	k_mutex_lock(&rgb_led_lock, K_FOREVER);
	active = !active;
	sync_strip();
	k_mutex_unlock(&rgb_led_lock);
}

void rgb_led_red(void)
{
	set_measured_color(COLOR_RED);
}

void rgb_led_green(void)
{
	set_measured_color(COLOR_GREEN);
}

void rgb_led_orange(void)
{
	set_measured_color(COLOR_ORANGE);
}

void rgb_led_fault(void)
{
	set_measured_color(COLOR_FAULT);
}
