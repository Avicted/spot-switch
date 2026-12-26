// SPDX-License-Identifier: MPL-2.0

#ifndef CACHE_H
#define CACHE_H

#include "spot_plan.h"

#define CACHE_SLOTS_MAX 768 /* about a week */

typedef struct
{
	int64_t next_fetch_utc;
	size_t count;
	spot_slot_t slots[CACHE_SLOTS_MAX];
} cache_t;

/* An absent or damaged file gives an empty cache. */
void
cache_load(const char *area, cache_t *out);

bool
cache_save(const char *area, const cache_t *cache);

#endif
