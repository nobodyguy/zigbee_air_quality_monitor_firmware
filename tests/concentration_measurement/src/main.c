/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Tests for the Concentration Measurement cluster attribute value check.
 * The check function is static, it is captured from the handler that
 * zb_zcl_concentration_init_server() registers with (fake) ZBOSS.
 */

#include <math.h>
#include <zephyr/ztest.h>

#include "zboss_fake.h"
#include "air_quality_monitor.h"
#include "zcl/zb_zcl_concentration_measurement.h"

#define EP AIR_QUALITY_MONITOR_ENDPOINT_NB
#define CLUSTER ZB_ZCL_CLUSTER_ID_CONCENTRATION_MEASUREMENT
#define ATTR_VALUE ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_ID
#define ATTR_MIN ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MIN_VALUE_ID
#define ATTR_MAX ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MAX_VALUE_ID
#define ATTR_TOLERANCE ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_TOLERANCE_ID

#define PPM(x) ((float)((x) * ZCL_CO2_MEASUREMENT_MEASURED_VALUE_MULTIPLIER))

static zb_zcl_cluster_check_value_t check_value;

/* Storage of the MinMeasuredValue and MaxMeasuredValue attributes */
static float min_attr;
static float max_attr;

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	zboss_fake_reset();
	zb_zcl_concentration_init_server();

	const struct zboss_fake_cluster_handlers *h =
		zboss_fake_find_handlers(CLUSTER, ZB_ZCL_CLUSTER_SERVER_ROLE);

	zassert_not_null(h, "server handlers not registered");
	check_value = h->check_value;
	zassert_not_null(check_value, "server check function not registered");

	/* Limits as configured by the application */
	min_attr = AIR_QUALITY_MONITOR_ATTR_CO2_MIN;
	max_attr = AIR_QUALITY_MONITOR_ATTR_CO2_MAX;
	zboss_fake_add_attr(EP, CLUSTER, ZB_ZCL_CLUSTER_SERVER_ROLE, ATTR_MIN, &min_attr);
	zboss_fake_add_attr(EP, CLUSTER, ZB_ZCL_CLUSTER_SERVER_ROLE, ATTR_MAX, &max_attr);
}

ZTEST_SUITE(concentration_measurement, NULL, NULL, before, NULL, NULL);

/* Run the check for a single precision attribute value */
static zb_ret_t check(zb_uint16_t attr_id, float value)
{
	zb_uint8_t buf[sizeof(value)];

	memcpy(buf, &value, sizeof(value));
	return check_value(attr_id, EP, buf);
}

ZTEST(concentration_measurement, test_init_registers_handlers)
{
	zb_zcl_concentration_init_client();

	const struct zboss_fake_cluster_handlers *server =
		zboss_fake_find_handlers(CLUSTER, ZB_ZCL_CLUSTER_SERVER_ROLE);
	const struct zboss_fake_cluster_handlers *client =
		zboss_fake_find_handlers(CLUSTER, ZB_ZCL_CLUSTER_CLIENT_ROLE);

	zassert_equal(CLUSTER, 0x040D, "ZCL CO2 Concentration Measurement cluster ID");
	zassert_not_null(server);
	zassert_not_null(server->check_value);
	zassert_is_null(server->write_attr_hook);
	zassert_is_null(server->cluster_handler);

	zassert_not_null(client);
	zassert_is_null(client->check_value);
	zassert_is_null(client->write_attr_hook);
	zassert_is_null(client->cluster_handler);
}

ZTEST(concentration_measurement, test_unknown_value_is_nan)
{
	zassert_true(isnan(ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_UNKNOWN));
	zassert_true(isnan(ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MIN_VALUE_UNDEFINED));
	zassert_true(isnan(ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MAX_VALUE_UNDEFINED));
	zassert_true(isnan(ZB_ZCL_CONCENTRATION_MEASUREMENT_VALUE_DEFAULT_VALUE));
}

ZTEST(concentration_measurement, test_measured_value_unknown_accepted)
{
	zassert_equal(check(ATTR_VALUE, ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_VALUE_UNKNOWN),
		      RET_OK);
}

ZTEST(concentration_measurement, test_measured_value_in_range)
{
	min_attr = PPM(400);
	max_attr = PPM(5000);

	zassert_equal(check(ATTR_VALUE, PPM(800)), RET_OK);
	zassert_equal(check(ATTR_VALUE, min_attr), RET_OK, "min is inclusive");
	zassert_equal(check(ATTR_VALUE, max_attr), RET_OK, "max is inclusive");
}

ZTEST(concentration_measurement, test_measured_value_out_of_range)
{
	min_attr = PPM(400);
	max_attr = PPM(5000);

	zassert_equal(check(ATTR_VALUE, PPM(399)), RET_ERROR);
	zassert_equal(check(ATTR_VALUE, PPM(5001)), RET_ERROR);
	zassert_equal(check(ATTR_VALUE, -PPM(1)), RET_ERROR);
}

ZTEST(concentration_measurement, test_undefined_limits_dont_constrain)
{
	min_attr = ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MIN_VALUE_UNDEFINED;
	max_attr = PPM(5000);
	zassert_equal(check(ATTR_VALUE, -PPM(100)), RET_OK, "undefined min");
	zassert_equal(check(ATTR_VALUE, PPM(5001)), RET_ERROR, "max still applies");

	min_attr = PPM(400);
	max_attr = ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MAX_VALUE_UNDEFINED;
	zassert_equal(check(ATTR_VALUE, 0.5f), RET_OK, "undefined max");
	zassert_equal(check(ATTR_VALUE, PPM(399)), RET_ERROR, "min still applies");
}

ZTEST(concentration_measurement, test_missing_limit_attributes_dont_constrain)
{
	/* Descriptors without storage, then no descriptors at all */
	zboss_fake_reset();
	zboss_fake_add_attr(EP, CLUSTER, ZB_ZCL_CLUSTER_SERVER_ROLE, ATTR_MIN, NULL);
	zboss_fake_add_attr(EP, CLUSTER, ZB_ZCL_CLUSTER_SERVER_ROLE, ATTR_MAX, NULL);
	zassert_equal(check(ATTR_VALUE, PPM(800)), RET_OK);

	zboss_fake_reset();
	zassert_equal(check(ATTR_VALUE, PPM(800)), RET_OK);
}

ZTEST(concentration_measurement, test_unaligned_value)
{
	/* ZBOSS may pass a pointer into a packet buffer at any offset */
	float value = PPM(800);
	float too_high = PPM(50000);
	zb_uint8_t buf[2 * sizeof(float) + 1];

	memcpy(&buf[1], &value, sizeof(value));
	zassert_equal(check_value(ATTR_VALUE, EP, &buf[1]), RET_OK);

	memcpy(&buf[1], &too_high, sizeof(too_high));
	zassert_equal(check_value(ATTR_VALUE, EP, &buf[1]), RET_ERROR);
}

ZTEST(concentration_measurement, test_min_value_range)
{
	zassert_equal(check(ATTR_MIN, 0.0f), RET_OK);
	zassert_equal(check(ATTR_MIN, PPM(400)), RET_OK);
	zassert_equal(check(ATTR_MIN, 1.0f), RET_OK);
	zassert_equal(check(ATTR_MIN, ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MIN_VALUE_UNDEFINED),
		      RET_OK);
	zassert_equal(check(ATTR_MIN, -0.1f), RET_ERROR);
	zassert_equal(check(ATTR_MIN, 1.1f), RET_ERROR);
}

ZTEST(concentration_measurement, test_max_value_range)
{
	zassert_equal(check(ATTR_MAX, 0.0f), RET_ERROR, "lower bound is exclusive");
	zassert_equal(check(ATTR_MAX, PPM(1)), RET_OK);
	zassert_equal(check(ATTR_MAX, 1.0f), RET_OK);
	zassert_equal(check(ATTR_MAX, ZB_ZCL_ATTR_CONCENTRATION_MEASUREMENT_MAX_VALUE_UNDEFINED),
		      RET_OK);
	zassert_equal(check(ATTR_MAX, -0.1f), RET_ERROR);
	zassert_equal(check(ATTR_MAX, 1.1f), RET_ERROR);
}

ZTEST(concentration_measurement, test_other_attributes_unchecked)
{
	zassert_equal(check(ATTR_TOLERANCE, AIR_QUALITY_MONITOR_ATTR_CO2_TOLERANCE), RET_OK);
	zassert_equal(check(0x1234, -5.0f), RET_OK);
}

ZTEST(concentration_measurement, test_application_limits_are_valid)
{
	zassert_equal(check(ATTR_MIN, AIR_QUALITY_MONITOR_ATTR_CO2_MIN), RET_OK);
	zassert_equal(check(ATTR_MAX, AIR_QUALITY_MONITOR_ATTR_CO2_MAX), RET_OK);
	zassert_true(AIR_QUALITY_MONITOR_ATTR_CO2_MIN < AIR_QUALITY_MONITOR_ATTR_CO2_MAX);
	zassert_within(AIR_QUALITY_MONITOR_ATTR_CO2_TOLERANCE, 0.0001f, 1e-9f, "100 ppm");
}

ZTEST(concentration_measurement, test_full_sensor_range_accepted)
{
	/* Same conversion as air_quality_monitor_update_co2(): double ppm
	 * scaled by the multiplier, then stored as float.
	 */
	double sensor_max_ppm = 40000.0;
	double sensor_min_ppm = 1.0;
	float at_max = sensor_max_ppm * ZCL_CO2_MEASUREMENT_MEASURED_VALUE_MULTIPLIER;
	float at_min = sensor_min_ppm * ZCL_CO2_MEASUREMENT_MEASURED_VALUE_MULTIPLIER;

	zassert_equal(check(ATTR_VALUE, at_max), RET_OK, "SCD4x full scale must be accepted");
	zassert_equal(check(ATTR_VALUE, at_min), RET_OK);
	zassert_equal(check(ATTR_VALUE, PPM(40001)), RET_ERROR);
}
