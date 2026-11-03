/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef RGB_LED_H
#define RGB_LED_H

void rgb_led_init(void);
void rgb_led_toggle_state(void);

void rgb_led_green(void);
void rgb_led_orange(void);
void rgb_led_red(void);
/* Sensor fault indication, replaced by the next valid measurement. */
void rgb_led_fault(void);

#endif /* RGB_LED_H */
