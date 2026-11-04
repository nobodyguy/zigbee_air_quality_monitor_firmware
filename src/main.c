/*
 * Copyright (c) 2024 Jan Gnip
 * Copyright (c) 2022 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/task_wdt/task_wdt.h>
#include <zephyr/logging/log.h>
#include <zephyr/dfu/mcuboot.h>
#include <ram_pwrdn.h>
#include <zb_nrf_platform.h>
#include <zboss_api.h>
#include <zboss_api_addons.h>
#include <zephyr/kernel.h>
#include <zigbee/zigbee_app_utils.h>
#include <zigbee/zigbee_error_handler.h>
#include <dk_buttons_and_leds.h>

/* Set while a shell command is accessing the sensor directly.
 * check_air_quality skips I2C when this is non-zero to prevent
 * concurrent bus access from the ZBOSS and shell threads.
 */
static atomic_t sensor_busy = ATOMIC_INIT(0);

#ifdef CONFIG_USB_DEVICE_STACK
#include <zephyr/usb/usb_device.h>
#endif /* CONFIG_USB_DEVICE_STACK */

#include <zephyr/shell/shell.h>

#include "zb_range_extender.h"
#include "air_quality_monitor.h"
#include "co2_indicator.h"
#include "rgb_led.h"

/* Sensor fault tracking, only accessed from the ZBOSS thread */
static struct co2_fault_tracker co2_fault;

/* Manufacturer name (32 bytes). */
#define ZIGBEE_MANUF_NAME "DIY"

/* Model number assigned by manufacturer (32-bytes long string). */
#define ZIGBEE_MODEL_ID "AirQualityMonitor_v1.0"

/* First 8 bytes specify the date of manufacturer of the device
 * in ISO 8601 format (YYYYMMDD). The rest (8 bytes) are manufacturer specific.
 */
#define ZIGBEE_DATE_CODE "20240722"

/* Air quality check period */
#define AIR_QUALITY_CHECK_PERIOD_MSEC (1000 * CONFIG_AIR_MONITOR_CHECK_PERIOD_SECONDS)

/* Delay for first air quality check */
#define AIR_QUALITY_CHECK_INITIAL_DELAY_MSEC (1000 * CONFIG_FIRST_AIR_MONITOR_CHECK_DELAY_SECONDS)

/* The device reboots if the ZBOSS thread doesn't feed its watchdog channel
 * for this long. The channel is fed from a ZBOSS app alarm, so it also covers
 * a sensor read hanging inside check_air_quality.
 */
#define ZBOSS_WDT_TIMEOUT_MSEC 60000

/* How often the ZBOSS thread feeds its watchdog channel */
#define ZBOSS_WDT_FEED_PERIOD_MSEC 10000

/* Time of LED on state while blinking for identify mode */
#define IDENTIFY_LED_BLINK_TIME_MSEC 500

/* User LED */
#define STATUS_LED DK_LED2

/* LED used for device identification */
#define IDENTIFY_LED DK_LED1

/* Button used to force SCD4X calibration */
#define USER_BUTTON DK_BTN2_MSK

/* Button used to start network steering */
#define PAIRING_BUTTON DK_BTN1_MSK

/* Button to start Factory Reset */
#define FACTORY_RESET_BUTTON PAIRING_BUTTON

/* Same as FACTORY_RESET_PROBE_TIME */
#define LONG_PRESS_TIMEOUT K_SECONDS(3)
struct k_timer long_press_timer;

BUILD_ASSERT(DT_NODE_HAS_COMPAT(DT_CHOSEN(zephyr_console), zephyr_cdc_acm_uart),
	     "Console device is not ACM CDC UART device");
LOG_MODULE_REGISTER(app, CONFIG_ZIGBEE_AIR_QUALITY_MONITOR_LOG_LEVEL);

/* Stores all cluster-related attributes */
static struct zb_device_ctx dev_ctx;

/* Task watchdog channel fed by the ZBOSS thread */
static int zboss_wdt_channel = -1;

/* Attributes setup */
ZB_ZCL_DECLARE_BASIC_ATTRIB_LIST_EXT(basic_attr_list, &dev_ctx.basic_attr.zcl_version,
				     &dev_ctx.basic_attr.app_version,
				     &dev_ctx.basic_attr.stack_version,
				     &dev_ctx.basic_attr.hw_version, dev_ctx.basic_attr.mf_name,
				     dev_ctx.basic_attr.model_id, dev_ctx.basic_attr.date_code,
				     &dev_ctx.basic_attr.power_source,
				     dev_ctx.basic_attr.location_id, &dev_ctx.basic_attr.ph_env,
				     dev_ctx.basic_attr.sw_ver);

/* Declare attribute list for Identify cluster (client). */
ZB_ZCL_DECLARE_IDENTIFY_CLIENT_ATTRIB_LIST(identify_client_attr_list);

/* Declare attribute list for Identify cluster (server). */
ZB_ZCL_DECLARE_IDENTIFY_SERVER_ATTRIB_LIST(identify_server_attr_list,
					   &dev_ctx.identify_attr.identify_time);

ZB_ZCL_DECLARE_TEMP_MEASUREMENT_ATTRIB_LIST(temperature_measurement_attr_list,
					    &dev_ctx.temp_attrs.measure_value,
					    &dev_ctx.temp_attrs.min_measure_value,
					    &dev_ctx.temp_attrs.max_measure_value,
					    &dev_ctx.temp_attrs.tolerance);

ZB_ZCL_DECLARE_REL_HUMIDITY_MEASUREMENT_ATTRIB_LIST(humidity_measurement_attr_list,
						    &dev_ctx.humidity_attrs.measure_value,
						    &dev_ctx.humidity_attrs.min_measure_value,
						    &dev_ctx.humidity_attrs.max_measure_value,
						    &dev_ctx.humidity_attrs.tolerance);

ZB_ZCL_DECLARE_CONCENTRATION_MEASUREMENT_ATTRIB_LIST(concentration_measurement_attr_list,
						     &dev_ctx.concentration_attrs.measure_value,
						     &dev_ctx.concentration_attrs.min_measure_value,
						     &dev_ctx.concentration_attrs.max_measure_value,
						     &dev_ctx.concentration_attrs.tolerance);

/* Clusters setup */
ZB_HA_DECLARE_AIR_QUALITY_MONITOR_CLUSTER_LIST(air_quality_monitor_cluster_list, basic_attr_list,
					       identify_client_attr_list, identify_server_attr_list,
					       temperature_measurement_attr_list,
					       humidity_measurement_attr_list,
					       concentration_measurement_attr_list);

/* Endpoint setup (single) */
ZB_HA_DECLARE_AIR_QUALITY_MONITOR_EP(air_quality_monitor_ep, AIR_QUALITY_MONITOR_ENDPOINT_NB,
				     air_quality_monitor_cluster_list);

/* Device context */
ZBOSS_DECLARE_DEVICE_CTX_1_EP(air_quality_monitor_ctx, air_quality_monitor_ep);

/**@brief Mark the running firmware image as good.
 *
 * After a DFU, MCUboot boots the new image in test mode. Unless the image
 * confirms itself, MCUboot reverts to the previous image on the next reset.
 * Called once the Zigbee stack has started, which proves the new image
 * initializes correctly.
 */
static void confirm_running_image(void)
{
#if defined(CONFIG_BOOTLOADER_MCUBOOT)
	if (boot_is_img_confirmed()) {
		return;
	}

	int err = boot_write_img_confirmed();

	if (err) {
		LOG_ERR("Failed to confirm firmware image (err: %d)", err);
	} else {
		LOG_INF("New firmware image confirmed");
	}
#endif
}

/**@brief Called from the task watchdog timer (ISR context) when the ZBOSS
 * thread stops feeding its channel.
 *
 * Deliberately doesn't reboot. The task watchdog stops feeding the hardware
 * watchdog, which resets the SoC within TASK_WDT_MIN_TIMEOUT +
 * TASK_WDT_HW_FALLBACK_DELAY. The next boot then sees a watchdog reset cause
 * instead of a generic software reset.
 */
static void zboss_wdt_expired(int channel_id, void *user_data)
{
	ARG_UNUSED(channel_id);
	ARG_UNUSED(user_data);

	LOG_ERR("ZBOSS watchdog expired, waiting for hardware watchdog reset");
}

/**@brief Feed the ZBOSS watchdog channel and reschedule itself.
 *
 * Runs as a ZBOSS app alarm, so feeding stops when the ZBOSS thread hangs.
 *
 * @param  bufid  Unused parameter, required by ZBOSS scheduler API.
 */
static void zboss_wdt_feed(zb_bufid_t bufid)
{
	ZVUNUSED(bufid);

	if (zboss_wdt_channel >= 0) {
		task_wdt_feed(zboss_wdt_channel);
	}

	zb_ret_t zb_err = ZB_SCHEDULE_APP_ALARM(
		zboss_wdt_feed, 0, ZB_MILLISECONDS_TO_BEACON_INTERVAL(ZBOSS_WDT_FEED_PERIOD_MSEC));
	if (zb_err) {
		LOG_ERR("Failed to schedule watchdog feed alarm: %d", zb_err);
	}
}

/**@brief Log a watchdog reset cause and start the task watchdog.
 *
 * Must run first in main(): a soft reset (e.g. after a USB DFU) doesn't stop
 * an already running nRF hardware watchdog, so feeding has to resume quickly.
 */
static void watchdog_init(void)
{
	uint32_t reset_cause;

	if (hwinfo_get_reset_cause(&reset_cause) == 0) {
		if (reset_cause & RESET_WATCHDOG) {
			LOG_WRN("Previous reset caused by watchdog");
		}
		hwinfo_clear_reset_cause();
	}

#if DT_NODE_HAS_STATUS(DT_NODELABEL(wdt0), okay)
	const struct device *hw_wdt = DEVICE_DT_GET(DT_NODELABEL(wdt0));

	if (!device_is_ready(hw_wdt)) {
		LOG_ERR("Hardware watchdog not ready, using task watchdog only");
		hw_wdt = NULL;
	}
#else
	const struct device *hw_wdt = NULL;
#endif

	int err = task_wdt_init(hw_wdt);

	if (err) {
		LOG_ERR("Failed to init task watchdog (err: %d)", err);
		return;
	}

	zboss_wdt_channel = task_wdt_add(ZBOSS_WDT_TIMEOUT_MSEC, zboss_wdt_expired, NULL);
	if (zboss_wdt_channel < 0) {
		LOG_ERR("Failed to add ZBOSS watchdog channel (err: %d)", zboss_wdt_channel);
	}
}

static void mandatory_clusters_attr_init(void)
{
	/* Basic cluster attributes */
	dev_ctx.basic_attr.zcl_version = ZB_ZCL_VERSION;
	dev_ctx.basic_attr.power_source = ZB_ZCL_BASIC_POWER_SOURCE_DC_SOURCE;
	dev_ctx.basic_attr.app_version = 0x01;
	dev_ctx.basic_attr.stack_version = 0x03;
	dev_ctx.basic_attr.hw_version = 0x01;

	/* Use ZB_ZCL_SET_STRING_VAL to set strings, because the first byte
	 * should contain string length without trailing zero.
	 *
	 * For example "test" string will be encoded as:
	 *   [(0x4), 't', 'e', 's', 't']
	 */
	ZB_ZCL_SET_STRING_VAL(dev_ctx.basic_attr.mf_name, ZIGBEE_MANUF_NAME,
			      ZB_ZCL_STRING_CONST_SIZE(ZIGBEE_MANUF_NAME));

	ZB_ZCL_SET_STRING_VAL(dev_ctx.basic_attr.model_id, ZIGBEE_MODEL_ID,
			      ZB_ZCL_STRING_CONST_SIZE(ZIGBEE_MODEL_ID));

	ZB_ZCL_SET_STRING_VAL(dev_ctx.basic_attr.date_code, ZIGBEE_DATE_CODE,
			      ZB_ZCL_STRING_CONST_SIZE(ZIGBEE_DATE_CODE));

	/* Identify cluster attributes */
	dev_ctx.identify_attr.identify_time = ZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE;
}

static void measurements_clusters_attr_init(void)
{
	/* Temperature */
	dev_ctx.temp_attrs.measure_value = ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_UNKNOWN;
	dev_ctx.temp_attrs.min_measure_value = ZB_ZCL_TEMP_MEASUREMENT_MIN_VALUE_DEFAULT_VALUE;
	dev_ctx.temp_attrs.max_measure_value = ZB_ZCL_TEMP_MEASUREMENT_MAX_VALUE_DEFAULT_VALUE;
	dev_ctx.temp_attrs.tolerance = ZB_ZCL_ATTR_TEMP_MEASUREMENT_TOLERANCE_MAX_VALUE;

	/* Humidity */
	dev_ctx.humidity_attrs.measure_value = ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_UNKNOWN;
	dev_ctx.humidity_attrs.min_measure_value =
		ZB_ZCL_REL_HUMIDITY_MEASUREMENT_MIN_VALUE_DEFAULT_VALUE;
	dev_ctx.humidity_attrs.max_measure_value =
		ZB_ZCL_REL_HUMIDITY_MEASUREMENT_MAX_VALUE_DEFAULT_VALUE;
	dev_ctx.humidity_attrs.tolerance = ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_TOLERANCE_MAX_VALUE;

	/* CO2 */
	dev_ctx.concentration_attrs.measure_value =
		ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_UNKNOWN;
	dev_ctx.concentration_attrs.min_measure_value = AIR_QUALITY_MONITOR_ATTR_CO2_MIN;
	dev_ctx.concentration_attrs.max_measure_value = AIR_QUALITY_MONITOR_ATTR_CO2_MAX;
	dev_ctx.concentration_attrs.tolerance = AIR_QUALITY_MONITOR_ATTR_CO2_TOLERANCE;
}

/**@brief Function to toggle the identify LED
 *
 * @param  param  Unused. Not a ZBOSS buffer, must not be freed.
 */
static void toggle_identify_led(zb_uint8_t param)
{
	static int blink_status;

	ZVUNUSED(param);

	dk_set_led(IDENTIFY_LED, (++blink_status) % 2);
	ZB_SCHEDULE_APP_ALARM(toggle_identify_led, 0, ZB_MILLISECONDS_TO_BEACON_INTERVAL(100));
}

/**@brief Function to handle identify notification events on the first endpoint.
 *
 * ZBOSS calls it with ZB_TRUE when identification starts and ZB_FALSE when it
 * stops (zcl_identify_commands.c). The argument is a flag, not a buffer.
 *
 * @param  identify_on  Non-zero when identification starts.
 */
static void identify_cb(zb_uint8_t identify_on)
{
	zb_ret_t zb_err_code;

	if (identify_on) {
		/* Schedule a self-scheduling function that will toggle the LED */
		ZB_SCHEDULE_APP_CALLBACK(toggle_identify_led, 0);
	} else {
		/* Cancel the toggling function alarm and turn off LED */
		zb_err_code = ZB_SCHEDULE_APP_ALARM_CANCEL(toggle_identify_led, ZB_ALARM_ANY_PARAM);
		ZVUNUSED(zb_err_code);

		dk_set_led(IDENTIFY_LED, 0);
	}
}

/**@brief Starts identifying the device.
 *
 * @param  bufid  Unused parameter, required by ZBOSS scheduler API.
 */
static void start_identifying(zb_bufid_t bufid)
{
	ZVUNUSED(bufid);

	if (ZB_JOINED()) {
		/* Check if endpoint is in identifying mode,
		 * if not put desired endpoint in identifying mode.
		 */
		if (dev_ctx.identify_attr.identify_time ==
		    ZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE) {
			zb_ret_t zb_err_code =
				zb_bdb_finding_binding_target(AIR_QUALITY_MONITOR_ENDPOINT_NB);

			if (zb_err_code == RET_OK) {
				LOG_INF("Enter identify mode");
			} else if (zb_err_code == RET_INVALID_STATE) {
				LOG_WRN("RET_INVALID_STATE - Cannot enter identify mode");
			} else {
				ZB_ERROR_CHECK(zb_err_code);
			}
		} else {
			LOG_INF("Cancel identify mode");
			zb_bdb_finding_binding_target_cancel();
		}
	} else {
		LOG_WRN("Device not in a network - cannot enter identify mode");
	}
}

static void check_air_quality(zb_bufid_t bufid)
{
	ZVUNUSED(bufid);

	if (atomic_get(&sensor_busy)) {
		/* A shell command is using the sensor — skip this cycle */
		LOG_DBG("Sensor busy, skipping air quality check");
		goto reschedule;
	}

	int err = air_quality_monitor_check_air_quality();
	bool co2_read_ok = false;
	double co2 = 0.0;

	if (err) {
		LOG_ERR("Failed to check air quality: %d", err);
	} else {
		err = air_quality_monitor_update_temperature();
		if (err) {
			LOG_ERR("Failed to update temperature: %d", err);
		}

		err = air_quality_monitor_update_humidity();
		if (err) {
			LOG_ERR("Failed to update humidity: %d", err);
		}

		err = air_quality_monitor_update_co2(&co2);
		if (err) {
			LOG_ERR("Failed to update co2: %d", err);
		} else {
			co2_read_ok = true;
		}
	}

	if (co2_reading_valid(co2_read_ok, co2)) {
		switch (co2_level_from_ppm(co2)) {
		case CO2_LEVEL_GOOD:
			rgb_led_green();
			break;
		case CO2_LEVEL_ELEVATED:
			rgb_led_orange();
			break;
		case CO2_LEVEL_HIGH:
			rgb_led_red();
			break;
		}
	}

	switch (co2_fault_tracker_update(&co2_fault, co2_read_ok, co2)) {
	case CO2_FAULT_EVENT_FAULT:
		LOG_WRN("%d consecutive CO2 readings failed, indicating sensor fault",
			CO2_FAULT_THRESHOLD);
		rgb_led_fault();
		break;
	case CO2_FAULT_EVENT_RECOVERED:
		LOG_INF("CO2 sensor recovered");
		break;
	case CO2_FAULT_EVENT_NONE:
		break;
	}

reschedule:
	zb_ret_t zb_err = ZB_SCHEDULE_APP_ALARM(
		check_air_quality, 0,
		ZB_MILLISECONDS_TO_BEACON_INTERVAL(AIR_QUALITY_CHECK_PERIOD_MSEC));
	if (zb_err) {
		LOG_ERR("Failed to schedule app alarm: %d", zb_err);
	}
}

/**@brief Callback for button events.
 *
 * @param[in]   button_state  Bitmask containing buttons state.
 * @param[in]   has_changed   Bitmask containing buttons
 *                            that have changed their state.
 */
static void button_changed(uint32_t button_state, uint32_t has_changed)
{
	if (PAIRING_BUTTON & has_changed) {
		if (PAIRING_BUTTON & button_state) {
			/* Button changed its state to pressed */
		} else {
			/* Button changed its state to released */
			if (was_factory_reset_done()) {
				/* The long press was for Factory Reset */
				LOG_DBG("After Factory Reset - ignore button release");
			} else {
				/* Button released before Factory Reset */
				if (ZB_JOINED()) {
					/* Start identification mode */
					ZB_SCHEDULE_APP_CALLBACK(start_identifying, 0);
				} else {
					/* Restart joining if the stack gave up and
					 * waits for user input. Not joined includes
					 * rejoining after losing the parent, so the
					 * stored network must be kept.
					 */
					dk_set_led_on(IDENTIFY_LED);
					LOG_DBG("Network steering was started");
					user_input_indicate();
				}
			}
		}
	}

	if (USER_BUTTON & has_changed) {
		if (USER_BUTTON & button_state) {
			/* Button changed its state to pressed */
			k_timer_start(&long_press_timer, LONG_PRESS_TIMEOUT, K_NO_WAIT);
		} else {
			/* Button changed its state to released */
			if (k_timer_status_get(&long_press_timer) > 0) {
				/* Timer expired before button was released, indicates long press */
				dk_set_led_on(STATUS_LED);
				zb_ret_t zb_err = ZB_SCHEDULE_APP_ALARM_CANCEL(check_air_quality,
									       ZB_ALARM_ANY_PARAM);
				if (zb_err) {
					LOG_ERR("Failed to cancel scheduled app alarm: %d", zb_err);
				}

				LOG_INF("Calibrating CO2 sensor");
				air_quality_monitor_calibrate();
				dk_set_led_off(STATUS_LED);

				zb_err = ZB_SCHEDULE_APP_ALARM(
					check_air_quality, 0,
					ZB_MILLISECONDS_TO_BEACON_INTERVAL(
						AIR_QUALITY_CHECK_PERIOD_MSEC));
				if (zb_err) {
					LOG_ERR("Failed to schedule app alarm: %d", zb_err);
				}
			} else {
				/* Short button press */
				k_timer_stop(&long_press_timer);
				LOG_INF("Toggling RGB LED state");
				rgb_led_toggle_state();
			}
		}
	}

	check_factory_reset_button(button_state, has_changed);
}

static int cmd_scd4x_self_test(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	atomic_set(&sensor_busy, 1);

	shell_print(sh, "Starting SCD4X self test (~10 seconds)...");

	int err = air_quality_monitor_self_test();

	if (err) {
		shell_error(sh, "SCD4X self test FAILED (err %d)", err);
	} else {
		shell_print(sh, "SCD4X self test PASSED");
	}

	atomic_set(&sensor_busy, 0);

	return err;
}

static int cmd_scd4x_factory_reset(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	atomic_set(&sensor_busy, 1);

	shell_print(sh, "Performing SCD4X factory reset...");

	int err = air_quality_monitor_factory_reset();

	if (err) {
		shell_error(sh, "SCD4X factory reset FAILED (err %d)", err);
	} else {
		shell_print(sh, "SCD4X factory reset complete");
	}

	atomic_set(&sensor_busy, 0);

	return err;
}

SHELL_STATIC_SUBCMD_SET_CREATE(scd4x_cmds,
	SHELL_CMD_ARG(self_test, NULL,
		"Run the SCD4X built-in self test (~10 seconds).",
		cmd_scd4x_self_test, 1, 0),
	SHELL_CMD_ARG(factory_reset, NULL,
		"Erase all SCD4X user settings and restore factory defaults.",
		cmd_scd4x_factory_reset, 1, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(scd4x, &scd4x_cmds, "SCD4X sensor commands.", NULL);

/**@brief Function for initializing LEDs and Buttons. */
static void gpio_init(void)
{
	int err;

	err = dk_buttons_init(button_changed);
	if (err) {
		LOG_ERR("Cannot init buttons (err: %d)", err);
	}

	err = dk_leds_init();
	if (err) {
		LOG_ERR("Cannot init LEDs (err: %d)", err);
	}
}

void zboss_signal_handler(zb_bufid_t bufid)
{
	zb_zdo_app_signal_hdr_t *signal_header = NULL;
	zb_zdo_app_signal_type_t signal = zb_get_app_signal(bufid, &signal_header);
	zb_ret_t err = RET_OK;

	//zigbee_led_status_update(bufid, STATUS_LED);
	/* Detect ZBOSS startup */
	switch (signal) {
	case ZB_ZDO_SIGNAL_SKIP_STARTUP:
		/* ZBOSS framework has started - the firmware image is healthy */
		confirm_running_image();

		/* Schedule first air quality check */
		err = ZB_SCHEDULE_APP_ALARM(
			check_air_quality, 0,
			ZB_MILLISECONDS_TO_BEACON_INTERVAL(AIR_QUALITY_CHECK_INITIAL_DELAY_MSEC));
		if (err) {
			LOG_ERR("Failed to schedule app alarm: %d", err);
		}

		/* Start feeding the ZBOSS watchdog channel from the ZBOSS thread */
		zboss_wdt_feed(0);
		break;
	case ZB_BDB_SIGNAL_STEERING:
	case ZB_BDB_SIGNAL_DEVICE_REBOOT:
		dk_set_led_off(IDENTIFY_LED);
		break;
	default:
		break;
	}

	/* Let default signal handler process the signal*/
	ZB_ERROR_CHECK(zigbee_default_signal_handler(bufid));

	/*
	 * All callbacks should either reuse or free passed buffers.
	 * If bufid == 0, the buffer is invalid (not passed).
	 */
	if (bufid) {
		zb_buf_free(bufid);
	}
}

void main_usb_init()
{
	if (usb_enable(NULL) != 0) {
		LOG_ERR("Failed to enable USB");
	}
}

void main(void)
{
	watchdog_init();

#if defined(CONFIG_USB_DEVICE_STACK)
	main_usb_init();
#endif

	gpio_init();
	register_factory_reset_button(FACTORY_RESET_BUTTON);

	rgb_led_init();
	air_quality_monitor_init();

	/* Register device context (endpoint) */
	ZB_AF_REGISTER_DEVICE_CTX(&air_quality_monitor_ctx);

	/* Init Basic and Identify attributes */
	mandatory_clusters_attr_init();

	/* Init measurements-related attributes */
	measurements_clusters_attr_init();

	/* Register callback to identify notifications */
	ZB_AF_SET_IDENTIFY_NOTIFICATION_HANDLER(AIR_QUALITY_MONITOR_ENDPOINT_NB, identify_cb);

	/* Enable Sleepy End Device behavior */
	zb_set_rx_on_when_idle(ZB_FALSE);
	if (IS_ENABLED(CONFIG_RAM_POWER_DOWN_LIBRARY)) {
		power_down_unused_ram();
	}

	//zb_bdb_set_legacy_device_support(-1);

	/* Start Zigbee stack */
	zigbee_enable();
}
