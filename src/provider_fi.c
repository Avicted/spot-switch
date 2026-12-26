// SPDX-License-Identifier: MPL-2.0

#include "provider_internal.h"

#include <stdio.h>

size_t
provider_fi_urls(const char *area, int64_t now_utc, spot_url_t out[SPOT_PROVIDER_URLS_MAX])
{
	(void)area;
	(void)now_utc;
	snprintf(out[0].text, sizeof(out[0].text), "https://api.porssisahko.net/v2/latest-prices.json");
	return 1;
}

bool
provider_fi_parse(const char *json, size_t length, spot_slot_t *out, size_t capacity, size_t *out_count)
{
	const price_json_format_t cents_per_kwh = {.price_key = "price", .start_key = "startDate", .price_scale = 1e3};
	return price_json_parse(json, length, &cents_per_kwh, out, capacity, out_count);
}
