// SPDX-License-Identifier: MPL-2.0

#ifndef PROVIDER_INTERNAL_H
#define PROVIDER_INTERNAL_H

#include "spot_provider.h"

size_t
provider_fi_urls(const char *area, int64_t now_utc, spot_url_t out[SPOT_PROVIDER_URLS_MAX]);
bool
provider_fi_parse(const char *json, size_t length, spot_slot_t *out, size_t capacity, size_t *out_count);

size_t
provider_se_urls(const char *area, int64_t now_utc, spot_url_t out[SPOT_PROVIDER_URLS_MAX]);
bool
provider_se_parse(const char *json, size_t length, spot_slot_t *out, size_t capacity, size_t *out_count);

typedef struct
{
	const char *price_key;
	const char *start_key;
	double price_scale; /* from the unit of the response to that of spot_slot_t */
} price_json_format_t;

/* Reads every object that has the two keys, at any depth. */
bool
price_json_parse(const char *json, size_t length, const price_json_format_t *format, spot_slot_t *out, size_t capacity,
				 size_t *out_count);

#endif
