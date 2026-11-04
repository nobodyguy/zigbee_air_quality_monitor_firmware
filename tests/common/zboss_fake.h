/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Recording fakes for the ZBOSS functions declared in zboss_stubs/zboss_api.h */

#ifndef ZBOSS_FAKE_H
#define ZBOSS_FAKE_H

#include <stddef.h>
#include <zboss_api.h>

#define ZBOSS_FAKE_MAX_RECORDS 8

/* One zb_zcl_add_cluster_handlers() call */
struct zboss_fake_cluster_handlers {
	zb_uint16_t cluster_id;
	zb_uint8_t cluster_role;
	zb_zcl_cluster_check_value_t check_value;
	zb_zcl_cluster_write_attr_hook_t write_attr_hook;
	zb_zcl_cluster_handler_t cluster_handler;
};

/* One zb_zcl_set_attr_val() call, value holds a copy of the first
 * value_size bytes (as many as the caller's attribute type needs).
 */
struct zboss_fake_set_attr {
	zb_uint8_t ep;
	zb_uint16_t cluster_id;
	zb_uint8_t cluster_role;
	zb_uint16_t attr_id;
	zb_uint8_t value[8];
	zb_bool_t check_access;
};

struct zboss_fake_state {
	struct zboss_fake_cluster_handlers handlers[ZBOSS_FAKE_MAX_RECORDS];
	size_t handlers_count;

	struct zboss_fake_set_attr set_attr[ZBOSS_FAKE_MAX_RECORDS];
	size_t set_attr_count;
	/* Returned by zb_zcl_set_attr_val() */
	zb_zcl_status_t set_attr_status;
};

extern struct zboss_fake_state zboss_fake;

/* Forget all recorded calls and registered attributes */
void zboss_fake_reset(void);

/* Make zb_zcl_get_attr_desc_a() return a descriptor pointing at data for the
 * given attribute. data may be NULL to model a descriptor without storage.
 */
void zboss_fake_add_attr(zb_uint8_t ep, zb_uint16_t cluster_id, zb_uint8_t cluster_role,
			 zb_uint16_t attr_id, void *data);

/* Last zb_zcl_add_cluster_handlers() registration for the cluster and role,
 * NULL if there was none.
 */
const struct zboss_fake_cluster_handlers *zboss_fake_find_handlers(zb_uint16_t cluster_id,
								   zb_uint8_t cluster_role);

#endif /* ZBOSS_FAKE_H */
