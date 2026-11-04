/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef RGB_LED_H
#define RGB_LED_H

#include <stddef.h>
#include <zephyr/drivers/led_strip.h>

void rgb_led_init(void);
void rgb_led_toggle_state(void);

void rgb_led_green(void);
void rgb_led_orange(void);
void rgb_led_red(void);
/* Sensor fault indication, replaced by the next valid measurement. */
void rgb_led_fault(void);

/* Color preview, for trying colors from the shell. While a preview is
 * shown, measurements and the on/off toggle are tracked but not shown;
 * rgb_led_preview_end() shows their current state again.
 */

/**
 * @brief Show any color until rgb_led_preview_end().
 *
 * @return 0 on success, -ENODEV if the strip isn't ready, or the strip
 *         driver's error.
 */
int rgb_led_preview(struct led_rgb color);

/**
 * @brief Show a color of the air quality palette by name, see
 *        rgb_led_palette_name().
 *
 * @return As rgb_led_preview(), or -EINVAL for an unknown name.
 */
int rgb_led_preview_palette(const char *name);

/**
 * @brief Name of a palette color.
 *
 * @param idx   Palette index, starting at 0.
 * @param help  If not NULL, set to a short description of the color.
 *
 * @return The name, NULL if idx is past the end of the palette.
 */
const char *rgb_led_palette_name(size_t idx, const char **help);

/** @brief End a preview and show the air quality indication again. */
void rgb_led_preview_end(void);

#endif /* RGB_LED_H */
