/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Minimal stand-in for the ZBOSS API, covering only what the application
 * sources under test use. Types, signatures and constant values mirror
 * lib/zboss/include of the Zigbee R23 add-on (ncs-zigbee v1.4.0). The real
 * ZBOSS library isn't
 * available on native_posix, the functions are provided by zboss_fake.c.
 */

#ifndef ZBOSS_API_STUB_H
#define ZBOSS_API_STUB_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef uint8_t zb_uint8_t;
typedef int8_t zb_int8_t;
typedef uint16_t zb_uint16_t;
typedef int16_t zb_int16_t;
typedef uint32_t zb_uint32_t;
typedef int32_t zb_int32_t;
typedef char zb_char_t;
typedef bool zb_bool_t;
typedef zb_uint8_t zb_bufid_t;

#define ZB_FALSE false
#define ZB_TRUE true

typedef zb_int32_t zb_ret_t;
#define RET_OK 0
#define RET_ERROR (-1)

typedef zb_uint8_t zb_zcl_status_t;
#define ZB_ZCL_STATUS_SUCCESS 0x00U
#define ZB_ZCL_STATUS_INVALID_VALUE 0x87U

#define ZB_MEMCPY(dst, src, size) memcpy((dst), (src), (size))
#define ZVUNUSED(v) ((void)(v))

/* Tracing is compiled out */
#define TRACE_MSG(...) do { } while (0)
#define TRACE_ZCL1 0
#define FMT__0 0
#define FMT__H 0

#define ZB_ZCL_CLUSTER_SERVER_ROLE 0x01U
#define ZB_ZCL_CLUSTER_CLIENT_ROLE 0x02U

#define ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT 0x0402U
#define ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT 0x0405U

#define ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID 0x0000
#define ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID 0x0000

typedef struct zb_zcl_attr_s {
	zb_uint16_t id;
	zb_uint8_t type;
	zb_uint8_t access;
	zb_uint16_t manuf_code;
	void *data_p;
} zb_zcl_attr_t;

#define ZB_ZCL_NON_MANUFACTURER_SPECIFIC 0xFFFFU

typedef zb_bool_t (*zb_zcl_cluster_handler_t)(zb_uint8_t param);
typedef zb_ret_t (*zb_zcl_cluster_check_value_t)(zb_uint16_t attr_id, zb_uint8_t endpoint,
						 zb_uint8_t *value);
typedef void (*zb_zcl_cluster_write_attr_hook_t)(zb_uint8_t endpoint, zb_uint16_t attr_id,
						 zb_uint8_t *new_value, zb_uint16_t manuf_code);

typedef struct zb_zcl_identify_attrs_s {
	zb_uint16_t identify_time;
} zb_zcl_identify_attrs_t;

zb_ret_t zb_zcl_add_cluster_handlers(zb_uint16_t cluster_id, zb_uint8_t cluster_role,
				     zb_zcl_cluster_check_value_t cluster_check_value,
				     zb_zcl_cluster_write_attr_hook_t cluster_write_attr_hook,
				     zb_zcl_cluster_handler_t cluster_handler);

zb_zcl_attr_t *zb_zcl_get_attr_desc_a(zb_uint8_t ep, zb_uint16_t cluster_id,
				      zb_uint8_t cluster_role, zb_uint16_t attr_id);

zb_zcl_status_t zb_zcl_set_attr_val(zb_uint8_t ep, zb_uint16_t cluster_id, zb_uint8_t cluster_role,
				    zb_uint16_t attr_id, zb_uint8_t *value, zb_bool_t check_access);

#endif /* ZBOSS_API_STUB_H */
