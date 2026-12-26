// SPDX-License-Identifier: MPL-2.0

#include "provider_internal.h"
#include "spot_time.h"

#include <stdio.h>
#include <time.h>

#define HOUR INT64_C(3600)
#define DAY	 INT64_C(86400)

/* The EU changes its clocks at 01:00 UTC on the last Sunday of March and October. */
static int64_t
clock_change(int year, int month)
{
	int64_t last_day = spot_time_from_date(year, month, 31) / DAY;
	int64_t weekday = (last_day + 4) % 7; /* 1970-01-01 was a Thursday; Sunday is 0 */
	return (last_day - weekday) * DAY + HOUR;
}

static int64_t
to_swedish_time(int64_t utc)
{
	time_t moment = (time_t)utc;
	struct tm date;
	gmtime_r(&moment, &date);
	int year = date.tm_year + 1900;
	bool is_summer = utc >= clock_change(year, 3) && utc < clock_change(year, 10);
	return utc + (is_summer ? 2 : 1) * HOUR;
}

size_t
provider_se_urls(const char *area, int64_t now_utc, spot_url_t out[SPOT_PROVIDER_URLS_MAX])
{
	int64_t swedish_now = to_swedish_time(now_utc);
	size_t count = 0;
	for (int day = -1; day <= 1; day++)
	{
		time_t moment = (time_t)(swedish_now + day * DAY);
		struct tm date;
		gmtime_r(&moment, &date);
		char year_month_day[32];
		strftime(year_month_day, sizeof(year_month_day), "%Y/%m-%d", &date);
		snprintf(out[count].text, sizeof(out[count].text), "https://www.elprisetjustnu.se/api/v1/prices/%s_%s.json",
				 year_month_day, area);
		count++;
	}
	return count;
}

bool
provider_se_parse(const char *json, size_t length, spot_slot_t *out, size_t capacity, size_t *out_count)
{
	const price_json_format_t kronor_per_kwh = {
		.price_key = "SEK_per_kWh", .start_key = "time_start", .price_scale = 1e5};
	return price_json_parse(json, length, &kronor_per_kwh, out, capacity, out_count);
}
