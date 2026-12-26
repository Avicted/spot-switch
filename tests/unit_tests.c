// SPDX-License-Identifier: MPL-2.0

#include "spot_plan.h"
#include "spot_provider.h"
#include "spot_time.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define VA_TEST_IMPLEMENTATION
#include "va_test.h"

#define SLOT(n)		  ((int64_t)(n) * SPOT_SLOT_SECONDS)
#define LENGTH(array) (sizeof(array) / sizeof((array)[0]))

static size_t
fill_slots(spot_slot_t *slots, const int32_t *prices, size_t count)
{
	for (size_t i = 0; i < count; i++)
	{
		slots[i] = (spot_slot_t){.start_utc = SLOT(i), .price = prices[i]};
	}
	return count;
}

static void
expect_pattern(va_test_t *t, spot_rule_kind_t kind, size_t wanted, const int32_t *prices, const char *expected)
{
	spot_slot_t slots[16];
	size_t count = fill_slots(slots, prices, strlen(expected));
	spot_rule_t rule = {.kind = kind, .wanted_slots = wanted, .window_end_utc = SLOT(count)};
	char actual[17] = {0};
	for (size_t i = 0; i < count; i++)
	{
		actual[i] = spot_decide(slots, count, &rule, SLOT(i) + 899).state == SPOT_ON ? '1' : '0';
	}
	VA_TEST_STR_EQ(t, actual, expected);
}

static void
test_cheapest(va_test_t *t)
{
	const int32_t prices[] = {500, 100, 900, -50, 100, 100};
	expect_pattern(t, SPOT_RULE_CHEAPEST, 1, prices, "000100");
	expect_pattern(t, SPOT_RULE_CHEAPEST, 3, prices, "010110");
	expect_pattern(t, SPOT_RULE_CHEAPEST, 6, prices, "111111");
	expect_pattern(t, SPOT_RULE_CHEAPEST, 99, prices, "111111");
}

static void
test_run(va_test_t *t)
{
	const int32_t prices[] = {500, 100, 900, -50, 100, 850};
	expect_pattern(t, SPOT_RULE_RUN, 2, prices, "000110");
	expect_pattern(t, SPOT_RULE_RUN, 3, prices, "000111");
	const int32_t equal[] = {7, 7, 7, 7};
	expect_pattern(t, SPOT_RULE_RUN, 2, equal, "1100");
}

static void
test_below(va_test_t *t)
{
	const int32_t prices[] = {500, 499, -10, 500};
	spot_slot_t slots[4];
	fill_slots(slots, prices, 4);
	spot_rule_t rule = {.kind = SPOT_RULE_BELOW, .price_limit = 500};
	VA_TEST_INT_EQ(t, spot_decide(slots, 4, &rule, SLOT(0)).state, SPOT_OFF);
	spot_answer_t answer = spot_decide(slots, 4, &rule, SLOT(1));
	VA_TEST_INT_EQ(t, answer.state, SPOT_ON);
	VA_TEST_INT_EQ(t, answer.next_change_utc, SLOT(3));
	VA_TEST_FALSE(t, spot_decide(slots, 4, &rule, SLOT(3)).next_change_known);
	VA_TEST_INT_EQ(t, spot_decide(slots, 4, &rule, SLOT(4)).state, SPOT_UNKNOWN);
}

static void
test_missing_prices_and_outside_window(va_test_t *t)
{
	const int32_t prices[] = {3, 2, 1, 4};
	spot_slot_t slots[4];
	fill_slots(slots, prices, 4);
	spot_rule_t rule = {.wanted_slots = 1, .window_start_utc = SLOT(1), .window_end_utc = SLOT(4)};

	spot_answer_t before = spot_decide(slots, 4, &rule, SLOT(0));
	VA_TEST_INT_EQ(t, before.state, SPOT_OFF);
	VA_TEST_INT_EQ(t, before.next_change_utc, SLOT(2));
	VA_TEST_INT_EQ(t, spot_decide(slots, 4, &rule, SLOT(2)).next_change_utc, SLOT(3));
	VA_TEST_FALSE(t, spot_decide(slots, 4, &rule, SLOT(4)).next_change_known);

	VA_TEST_INT_EQ(t, spot_decide(slots, 3, &rule, SLOT(1)).state, SPOT_UNKNOWN);
	VA_TEST_INT_EQ(t, spot_decide(slots, 3, &rule, SLOT(0)).state, SPOT_OFF);
	slots[2] = slots[3];
	VA_TEST_INT_EQ(t, spot_decide(slots, 3, &rule, SLOT(1)).state, SPOT_UNKNOWN);
}

static void
test_merge(va_test_t *t)
{
	spot_slot_t slots[3];
	size_t count = 0;
	const int order[] = {2, 1, 3, 2, 4, 0};
	for (size_t i = 0; i < LENGTH(order); i++)
	{
		count = spot_slots_merge(slots, count, 3, (spot_slot_t){SLOT(order[i]), (int32_t)i});
	}
	VA_TEST_INT_EQ(t, count, 3);
	VA_TEST_INT_EQ(t, slots[0].start_utc, SLOT(2));
	VA_TEST_INT_EQ(t, slots[0].price, 3);
	VA_TEST_INT_EQ(t, slots[2].start_utc, SLOT(4));
}

static void
test_time_parse(va_test_t *t)
{
	const char *same_moment[] = {"2026-12-25T23:15:00Z", "2026-12-25T23:15:00.000Z", "2026-12-26T00:15:00+01:00",
								 "2026-12-25T18:15:00-05:00"};
	for (size_t i = 0; i < LENGTH(same_moment); i++)
	{
		int64_t utc = 0;
		VA_TEST_TRUE(t, spot_time_parse(same_moment[i], strlen(same_moment[i]), &utc));
		VA_TEST_INT_EQ(t, utc, 1798240500);
	}
	const char *invalid[] = {"", "2026-12-25", "2026-12-25T23:15:00", "2026-13-25T23:15:00Z",
							 "2026-12-25T23:15:00+0100"};
	for (size_t i = 0; i < LENGTH(invalid); i++)
	{
		int64_t utc;
		VA_TEST_FALSE(t, spot_time_parse(invalid[i], strlen(invalid[i]), &utc));
	}
	VA_TEST_INT_EQ(t, spot_time_from_date(1970, 1, 1), 0);
	VA_TEST_INT_EQ(t, spot_time_from_date(2028, 3, 1) - spot_time_from_date(2028, 2, 28), 2 * 86400);
}

static void
expect_window(va_test_t *t, int from_hour, int to_hour, const char *now, const char *start, int hours)
{
	int64_t now_utc, expected_start, actual_start, actual_end;
	VA_TEST_TRUE(t, spot_time_parse(now, strlen(now), &now_utc));
	VA_TEST_TRUE(t, spot_time_parse(start, strlen(start), &expected_start));
	VA_TEST_TRUE(t, spot_time_daily_window(from_hour * 60, to_hour * 60, now_utc, &actual_start, &actual_end));
	VA_TEST_INT_EQ(t, actual_start, expected_start);
	VA_TEST_INT_EQ(t, actual_end - actual_start, hours * 3600);
}

static void
test_daily_window(va_test_t *t)
{
	setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
	tzset();
	expect_window(t, 22, 7, "2026-12-26T12:00:00+02:00", "2026-12-26T22:00:00+02:00", 9);
	expect_window(t, 22, 7, "2026-12-26T23:00:00+02:00", "2026-12-26T22:00:00+02:00", 9);
	expect_window(t, 22, 7, "2026-12-27T06:59:59+02:00", "2026-12-26T22:00:00+02:00", 9);
	expect_window(t, 22, 7, "2026-12-27T07:00:00+02:00", "2026-12-27T22:00:00+02:00", 9);
	expect_window(t, 8, 16, "2026-12-26T17:00:00+02:00", "2026-12-27T08:00:00+02:00", 8);
	expect_window(t, 0, 0, "2027-03-28T12:00:00+03:00", "2027-03-28T00:00:00+02:00", 23);
	expect_window(t, 0, 0, "2027-10-31T12:00:00+02:00", "2027-10-31T00:00:00+03:00", 25);
}

static size_t
read_fixture(const char *path, char *out, size_t capacity)
{
	FILE *file = fopen(path, "rb");
	size_t length = file ? fread(out, 1, capacity, file) : 0;
	if (file)
	{
		fclose(file);
	}
	return length;
}

static void
expect_fixture(va_test_t *t, const char *area, const char *path, size_t expected_count, int64_t first_utc,
			   int32_t first_price)
{
	static char json[65536];
	spot_slot_t slots[256];
	size_t count = 0;
	size_t length = read_fixture(path, json, sizeof(json));
	const spot_provider_t *provider = spot_provider_find(area);
	VA_TEST_NOT_NULL(t, provider);
	VA_TEST_TRUE(t, provider->parse(json, length, slots, LENGTH(slots), &count));
	VA_TEST_INT_EQ(t, count, expected_count);
	VA_TEST_INT_EQ(t, slots[0].start_utc, first_utc);
	VA_TEST_INT_EQ(t, slots[0].price, first_price);
	VA_TEST_FALSE(t, provider->parse(json, length / 2, slots, LENGTH(slots), &count));
	VA_TEST_FALSE(t, provider->parse(json, length, slots, 10, &count));
}

static void
test_example_responses(va_test_t *t)
{
	expect_fixture(t, "FI", "tests/data/fi.json", 192, 1768603500, 4705);
	expect_fixture(t, "SE3", "tests/data/se3.json", 96, 1768431600, -19999);
	VA_TEST_NULL(t, spot_provider_find("NO1"));
}

static void
test_malformed_responses(va_test_t *t)
{
	const char *responses[] = {
		"",
		"[]",
		"{}",
		"null",
		"<html>",
		"[{\"price\":1}]",
		"[{\"price\":null,\"startDate\":\"2026-12-26T22:45:00.000Z\"}]",
		"[{\"price\":1,\"startDate\":\"2026-12-26T22:46:00.000Z\"}]",
		"[{\"price\":1e99,\"startDate\":\"2026-12-26T22:45:00.000Z\"}]",
	};
	for (size_t i = 0; i < LENGTH(responses); i++)
	{
		spot_slot_t slots[4];
		size_t count;
		VA_TEST_FALSE(t, spot_provider_find("FI")->parse(responses[i], strlen(responses[i]), slots, 4, &count));
	}
}

static void
expect_swedish_day(va_test_t *t, const char *now, const char *expected_today)
{
	int64_t now_utc;
	spot_url_t urls[SPOT_PROVIDER_URLS_MAX];
	VA_TEST_TRUE(t, spot_time_parse(now, strlen(now), &now_utc));
	VA_TEST_INT_EQ(t, spot_provider_find("SE4")->urls("SE4", now_utc, urls), 3);
	VA_TEST_STR_EQ(t, urls[1].text, expected_today);
}

static void
test_swedish_urls(va_test_t *t)
{
	expect_swedish_day(t, "2026-12-31T22:59:59Z", "https://www.elprisetjustnu.se/api/v1/prices/2026/12-31_SE4.json");
	expect_swedish_day(t, "2026-12-31T23:00:00Z", "https://www.elprisetjustnu.se/api/v1/prices/2027/01-01_SE4.json");
	expect_swedish_day(t, "2027-06-30T22:00:00Z", "https://www.elprisetjustnu.se/api/v1/prices/2027/07-01_SE4.json");
	expect_swedish_day(t, "2027-10-31T22:30:00Z", "https://www.elprisetjustnu.se/api/v1/prices/2027/10-31_SE4.json");
}

int
main(void)
{
	const va_test_case_t cases[] = {
		VA_TEST_CASE(test_cheapest),
		VA_TEST_CASE(test_run),
		VA_TEST_CASE(test_below),
		VA_TEST_CASE(test_missing_prices_and_outside_window),
		VA_TEST_CASE(test_merge),
		VA_TEST_CASE(test_time_parse),
		VA_TEST_CASE(test_daily_window),
		VA_TEST_CASE(test_example_responses),
		VA_TEST_CASE(test_malformed_responses),
		VA_TEST_CASE(test_swedish_urls),
	};
	return VA_TEST_RUN(cases);
}
