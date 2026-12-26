// SPDX-License-Identifier: MPL-2.0

#ifndef SPOT_PROVIDER_H
#define SPOT_PROVIDER_H

#include "spot_plan.h"

#define SPOT_PROVIDER_URLS_MAX 4

typedef struct
{
	char text[128];
} spot_url_t;

/* A price source for one area. It never does network calls itself. To add a market, write one file with these two
 * functions and add its areas to the table in provider.c. */
typedef struct
{
	const char *area;
	const char *unit; /* of price / SPOT_PRICE_PER_CENT */
	bool vat_included;

	/* The requests that cover yesterday, today and, once published, tomorrow. Returns how many. */
	size_t (*urls)(const char *area, int64_t now_utc, spot_url_t out[SPOT_PROVIDER_URLS_MAX]);

	/* Reads one response. The slots come in the order of the response. False if it is malformed. */
	bool (*parse)(const char *json, size_t length, spot_slot_t *out, size_t capacity, size_t *out_count);
} spot_provider_t;

const spot_provider_t *
spot_provider_find(const char *area);

#endif
