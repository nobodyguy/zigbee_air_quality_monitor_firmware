/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Shell commands for trying RGB LED colors:
 *
 *   led color <name>          show a color of the air quality palette
 *   led rgb <red> <green> <blue>
 *                             show any color, components 0-255
 *   led auto                  show the air quality indication again
 */

#include <errno.h>
#include <stdlib.h>
#include <zephyr/shell/shell.h>

#include "rgb_led.h"

static int cmd_led_color(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	/* argv[0] is the color name, the matched dynamic subcommand */
	int err = rgb_led_preview_palette(argv[0]);

	if (err) {
		shell_error(sh, "Failed to show %s (err %d)", argv[0], err);
		return err;
	}

	shell_print(sh, "Showing %s, 'led auto' returns to the air quality indication", argv[0]);
	return 0;
}

/* Palette colors as subcommands of 'led color', for help and completion */
static void palette_get(size_t idx, struct shell_static_entry *entry)
{
	const char *help = NULL;

	entry->syntax = rgb_led_palette_name(idx, &help);
	entry->help = help;
	entry->subcmd = NULL;
	entry->handler = cmd_led_color;
	entry->args.mandatory = 1;
	entry->args.optional = 0;
}

SHELL_DYNAMIC_CMD_CREATE(led_palette, palette_get);

static int parse_component(const struct shell *sh, const char *arg, uint8_t *out)
{
	char *end;
	unsigned long value = strtoul(arg, &end, 0);

	if (*arg == '\0' || *end != '\0' || value > UINT8_MAX) {
		shell_error(sh, "Invalid color component '%s', expected 0-255", arg);
		return -EINVAL;
	}

	*out = (uint8_t)value;
	return 0;
}

static int cmd_led_rgb(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	struct led_rgb color = { 0 };

	if (parse_component(sh, argv[1], &color.r) || parse_component(sh, argv[2], &color.g) ||
	    parse_component(sh, argv[3], &color.b)) {
		return -EINVAL;
	}

	int err = rgb_led_preview(color);

	if (err) {
		shell_error(sh, "Failed to show the color (err %d)", err);
		return err;
	}

	shell_print(sh, "Showing r=%u g=%u b=%u, 'led auto' returns to the air quality indication",
		    color.r, color.g, color.b);
	return 0;
}

static int cmd_led_auto(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	rgb_led_preview_end();
	shell_print(sh, "LED shows the air quality indication");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(led_cmds,
	SHELL_CMD(color, &led_palette,
		"Show a color of the air quality palette: led color <name>.\n"
		"Air quality isn't shown until 'led auto'.",
		NULL),
	SHELL_CMD_ARG(rgb, NULL,
		"Show any color: led rgb <red> <green> <blue>, each 0-255 (or 0x hex).\n"
		"The palette uses at most 32 (0x20) per component.\n"
		"Air quality isn't shown until 'led auto'.",
		cmd_led_rgb, 4, 0),
	SHELL_CMD(auto, NULL,
		"Show the air quality indication again, as switched by the button.",
		cmd_led_auto),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(led, &led_cmds, "RGB LED color preview commands.", NULL);
