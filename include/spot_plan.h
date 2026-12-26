// SPDX-License-Identifier: MPL-2.0

#ifndef SPOT_PLAN_H
#define SPOT_PLAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SPOT_SLOT_SECONDS	  900
#define SPOT_WINDOW_SLOTS_MAX 100 /* 25 hours: the day when daylight saving ends */
#define SPOT_PRICE_PER_CENT	  1000

typedef struct
{
	int64_t start_utc;
	int32_t price; /* 1/100000 EUR or SEK per kWh, so 1000 is one cent or one öre */
} spot_slot_t;

typedef enum
{
	SPOT_RULE_CHEAPEST, /* the cheapest slots of the window, adjacent or not */
	SPOT_RULE_RUN,		/* the cheapest unbroken run in the window */
	SPOT_RULE_BELOW		/* whenever the price is below the limit; the window is not used */
} spot_rule_kind_t;

typedef struct
{
	spot_rule_kind_t kind;
	size_t wanted_slots;
	int32_t price_limit;
	int64_t window_start_utc;
	int64_t window_end_utc;
} spot_rule_t;

typedef enum
{
	SPOT_OFF,
	SPOT_ON,
	SPOT_UNKNOWN
} spot_state_t;

typedef struct
{
	spot_state_t state;
	bool next_change_known;
	int64_t next_change_utc;
} spot_answer_t;

/* Slots passed to every function are sorted by time without duplicates; spot_slots_merge keeps them so. */

/* Adds a slot or replaces its price. When the array is full, the oldest slot is dropped. Returns the new count. */
size_t
spot_slots_merge(spot_slot_t *slots, size_t count, size_t capacity, spot_slot_t added);

/* The slot that contains the moment, or NULL. */
const spot_slot_t *
spot_slots_find(const spot_slot_t *slots, size_t count, int64_t moment_utc);

bool
spot_window_is_covered(const spot_slot_t *slots, size_t count, int64_t start_utc, int64_t end_utc);

spot_answer_t
spot_decide(const spot_slot_t *slots, size_t count, const spot_rule_t *rule, int64_t now_utc);

#endif
