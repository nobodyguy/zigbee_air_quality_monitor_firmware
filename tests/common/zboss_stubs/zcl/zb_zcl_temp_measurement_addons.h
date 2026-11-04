/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Stand-in for the ZBOSS Temperature Measurement addon, see zboss_api.h */

#ifndef ZB_ZCL_TEMP_MEASUREMENT_ADDONS_STUB_H
#define ZB_ZCL_TEMP_MEASUREMENT_ADDONS_STUB_H

#include "zboss_api.h"

typedef struct {
	zb_int16_t measure_value;
	zb_int16_t min_measure_value;
	zb_int16_t max_measure_value;
	zb_uint16_t tolerance;
} zb_zcl_temp_measurement_attrs_t;

#endif /* ZB_ZCL_TEMP_MEASUREMENT_ADDONS_STUB_H */
