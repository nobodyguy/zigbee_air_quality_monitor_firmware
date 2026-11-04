/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Stand-in for the ZBOSS Basic cluster addon, see zboss_api.h */

#ifndef ZB_ZCL_BASIC_ADDONS_STUB_H
#define ZB_ZCL_BASIC_ADDONS_STUB_H

#include "zboss_api.h"

typedef struct {
	zb_uint8_t zcl_version;
	zb_uint8_t app_version;
	zb_uint8_t stack_version;
	zb_uint8_t hw_version;
	zb_char_t mf_name[33];
	zb_char_t model_id[33];
	zb_char_t date_code[17];
	zb_uint8_t power_source;
	zb_char_t location_id[17];
	zb_uint8_t ph_env;
	zb_char_t sw_ver[17];
} zb_zcl_basic_attrs_ext_t;

#endif /* ZB_ZCL_BASIC_ADDONS_STUB_H */
