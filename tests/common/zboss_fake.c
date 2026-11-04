/*
 * Copyright (c) 2024 Jan Gnip
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/sys/__assert.h>

#include "zboss_fake.h"

struct fake_attr {
	zb_uint8_t ep;
	zb_uint16_t cluster_id;
	zb_uint8_t cluster_role;
	zb_zcl_attr_t desc;
};

struct zboss_fake_state zboss_fake;

static struct fake_attr attrs[ZBOSS_FAKE_MAX_RECORDS];
static size_t attrs_count;

void zboss_fake_reset(void)
{
	memset(&zboss_fake, 0, sizeof(zboss_fake));
	memset(attrs, 0, sizeof(attrs));
	attrs_count = 0;
}

void zboss_fake_add_attr(zb_uint8_t ep, zb_uint16_t cluster_id, zb_uint8_t cluster_role,
			 zb_uint16_t attr_id, void *data)
{
	__ASSERT(attrs_count < ZBOSS_FAKE_MAX_RECORDS, "too many fake attributes");

	attrs[attrs_count++] = (struct fake_attr){
		.ep = ep,
		.cluster_id = cluster_id,
		.cluster_role = cluster_role,
		.desc = { .id = attr_id, .data_p = data },
	};
}

const struct zboss_fake_cluster_handlers *zboss_fake_find_handlers(zb_uint16_t cluster_id,
								   zb_uint8_t cluster_role)
{
	for (size_t i = zboss_fake.handlers_count; i > 0; i--) {
		const struct zboss_fake_cluster_handlers *h = &zboss_fake.handlers[i - 1];

		if (h->cluster_id == cluster_id && h->cluster_role == cluster_role) {
			return h;
		}
	}

	return NULL;
}

zb_ret_t zb_zcl_add_cluster_handlers(zb_uint16_t cluster_id, zb_uint8_t cluster_role,
				     zb_zcl_cluster_check_value_t cluster_check_value,
				     zb_zcl_cluster_write_attr_hook_t cluster_write_attr_hook,
				     zb_zcl_cluster_handler_t cluster_handler)
{
	__ASSERT(zboss_fake.handlers_count < ZBOSS_FAKE_MAX_RECORDS, "too many registrations");

	zboss_fake.handlers[zboss_fake.handlers_count++] = (struct zboss_fake_cluster_handlers){
		.cluster_id = cluster_id,
		.cluster_role = cluster_role,
		.check_value = cluster_check_value,
		.write_attr_hook = cluster_write_attr_hook,
		.cluster_handler = cluster_handler,
	};

	return RET_OK;
}

zb_zcl_attr_t *zb_zcl_get_attr_desc_a(zb_uint8_t ep, zb_uint16_t cluster_id,
				      zb_uint8_t cluster_role, zb_uint16_t attr_id)
{
	for (size_t i = 0; i < attrs_count; i++) {
		struct fake_attr *a = &attrs[i];

		if (a->ep == ep && a->cluster_id == cluster_id && a->cluster_role == cluster_role &&
		    a->desc.id == attr_id) {
			return &a->desc;
		}
	}

	return NULL;
}

zb_zcl_status_t zb_zcl_set_attr_val(zb_uint8_t ep, zb_uint16_t cluster_id, zb_uint8_t cluster_role,
				    zb_uint16_t attr_id, zb_uint8_t *value, zb_bool_t check_access)
{
	__ASSERT(zboss_fake.set_attr_count < ZBOSS_FAKE_MAX_RECORDS, "too many attribute writes");

	struct zboss_fake_set_attr *rec = &zboss_fake.set_attr[zboss_fake.set_attr_count++];

	rec->ep = ep;
	rec->cluster_id = cluster_id;
	rec->cluster_role = cluster_role;
	rec->attr_id = attr_id;
	rec->check_access = check_access;
	/* All attributes written by the application are at most 4 bytes */
	memcpy(rec->value, value, 4);

	return zboss_fake.set_attr_status;
}
