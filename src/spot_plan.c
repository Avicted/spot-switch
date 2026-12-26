// SPDX-License-Identifier: MPL-2.0

#include "spot_plan.h"

#include <string.h>

static size_t
first_slot_from(const spot_slot_t *slots, size_t count, int64_t start_utc)
{
	size_t index = 0;
	while (index < count && slots[index].start_utc < start_utc)
	{
		index++;
	}
	return index;
}

size_t
spot_slots_merge(spot_slot_t *slots, size_t count, size_t capacity, spot_slot_t added)
{
	size_t position = first_slot_from(slots, count, added.start_utc);
	if (position < count && slots[position].start_utc == added.start_utc)
	{
		slots[position] = added;
		return count;
	}
	if (count == capacity)
	{
		if (position == 0)
		{
			return count;
		}
		position--;
		memmove(slots, slots + 1, position * sizeof(*slots));
		slots[position] = added;
		return count;
	}
	memmove(slots + position + 1, slots + position, (count - position) * sizeof(*slots));
	slots[position] = added;
	return count + 1;
}

const spot_slot_t *
spot_slots_find(const spot_slot_t *slots, size_t count, int64_t moment_utc)
{
	size_t index = first_slot_from(slots, count, moment_utc - SPOT_SLOT_SECONDS + 1);
	return index < count && slots[index].start_utc <= moment_utc ? &slots[index] : NULL;
}

bool
spot_window_is_covered(const spot_slot_t *slots, size_t count, int64_t start_utc, int64_t end_utc)
{
	size_t index = first_slot_from(slots, count, start_utc);
	for (int64_t expected = start_utc; expected < end_utc; expected += SPOT_SLOT_SECONDS, index++)
	{
		if (index >= count || slots[index].start_utc != expected)
		{
			return false;
		}
	}
	return true;
}

static void
select_cheapest(const spot_slot_t *window, size_t count, size_t wanted, bool *selected)
{
	for (size_t round = 0; round < wanted; round++)
	{
		size_t best = count;
		for (size_t i = 0; i < count; i++)
		{
			if (!selected[i] && (best == count || window[i].price < window[best].price))
			{
				best = i;
			}
		}
		selected[best] = true;
	}
}

static void
select_run(const spot_slot_t *window, size_t count, size_t wanted, bool *selected)
{
	int64_t sum = 0;
	for (size_t i = 0; i < wanted; i++)
	{
		sum += window[i].price;
	}
	int64_t best_sum = sum;
	size_t best_start = 0;
	for (size_t start = 1; start + wanted <= count; start++)
	{
		sum += (int64_t)window[start + wanted - 1].price - window[start - 1].price;
		if (sum < best_sum)
		{
			best_sum = sum;
			best_start = start;
		}
	}
	for (size_t i = 0; i < wanted; i++)
	{
		selected[best_start + i] = true;
	}
}

static spot_answer_t
decide_below(const spot_slot_t *slots, size_t count, int32_t price_limit, int64_t now_utc)
{
	const spot_slot_t *current = spot_slots_find(slots, count, now_utc);
	if (!current)
	{
		return (spot_answer_t){.state = SPOT_UNKNOWN};
	}
	bool is_on = current->price < price_limit;
	spot_answer_t answer = {.state = is_on ? SPOT_ON : SPOT_OFF};
	const spot_slot_t *end = slots + count;
	for (const spot_slot_t *next = current + 1; next < end && next->start_utc == next[-1].start_utc + SPOT_SLOT_SECONDS;
		 next++)
	{
		if ((next->price < price_limit) != is_on)
		{
			answer.next_change_known = true;
			answer.next_change_utc = next->start_utc;
			break;
		}
	}
	return answer;
}

static spot_answer_t
decide_in_window(const spot_slot_t *slots, size_t count, const spot_rule_t *rule, int64_t now_utc)
{
	bool is_inside = now_utc >= rule->window_start_utc && now_utc < rule->window_end_utc;
	spot_answer_t answer = {.state = is_inside ? SPOT_UNKNOWN : SPOT_OFF};

	int64_t window_seconds = rule->window_end_utc - rule->window_start_utc;
	if (window_seconds <= 0 || window_seconds > (int64_t)SPOT_WINDOW_SLOTS_MAX * SPOT_SLOT_SECONDS ||
		window_seconds % SPOT_SLOT_SECONDS != 0 ||
		!spot_window_is_covered(slots, count, rule->window_start_utc, rule->window_end_utc))
	{
		return answer;
	}

	const spot_slot_t *window = slots + first_slot_from(slots, count, rule->window_start_utc);
	size_t window_count = (size_t)(window_seconds / SPOT_SLOT_SECONDS);
	size_t wanted = rule->wanted_slots < window_count ? rule->wanted_slots : window_count;
	bool selected[SPOT_WINDOW_SLOTS_MAX] = {false};
	if (rule->kind == SPOT_RULE_RUN)
	{
		select_run(window, window_count, wanted, selected);
	}
	else
	{
		select_cheapest(window, window_count, wanted, selected);
	}

	size_t next = 0;
	if (is_inside)
	{
		size_t current = (size_t)((now_utc - rule->window_start_utc) / SPOT_SLOT_SECONDS);
		answer.state = selected[current] ? SPOT_ON : SPOT_OFF;
		next = current + 1;
	}
	else if (now_utc >= rule->window_end_utc)
	{
		return answer;
	}

	bool is_on = answer.state == SPOT_ON;
	while (next < window_count && selected[next] == is_on)
	{
		next++;
	}
	if (next < window_count || is_on)
	{
		answer.next_change_known = true;
		answer.next_change_utc = rule->window_start_utc + (int64_t)next * SPOT_SLOT_SECONDS;
	}
	return answer;
}

spot_answer_t
spot_decide(const spot_slot_t *slots, size_t count, const spot_rule_t *rule, int64_t now_utc)
{
	if (rule->kind == SPOT_RULE_BELOW)
	{
		return decide_below(slots, count, rule->price_limit, now_utc);
	}
	return decide_in_window(slots, count, rule, now_utc);
}
