// SPDX-License-Identifier: MPL-2.0

#include "spot_time.h"

#include <time.h>

int64_t
spot_time_from_date(int year, int month, int day)
{
	/* Counting the year from March puts the leap day last, so month lengths follow one formula. */
	int64_t shifted_year = month > 2 ? year : year - 1;
	int64_t shifted_month = month > 2 ? month - 3 : month + 9;
	int64_t day_of_year = (153 * shifted_month + 2) / 5 + day - 1;
	int64_t days = shifted_year * 365 + shifted_year / 4 - shifted_year / 100 + shifted_year / 400 + day_of_year;
	int64_t days_until_1970 = 719468;
	return (days - days_until_1970) * 86400;
}

static bool
parse_number(const char *text, size_t digits, int minimum, int maximum, int *out)
{
	int value = 0;
	for (size_t i = 0; i < digits; i++)
	{
		if (text[i] < '0' || text[i] > '9')
		{
			return false;
		}
		value = value * 10 + (text[i] - '0');
	}
	*out = value;
	return value >= minimum && value <= maximum;
}

bool
spot_time_parse(const char *text, size_t length, int64_t *out_utc)
{
	int year, month, day, hour, minute, second;
	if (length < 20 || text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' || text[16] != ':' ||
		!parse_number(text, 4, 1970, 9999, &year) || !parse_number(text + 5, 2, 1, 12, &month) ||
		!parse_number(text + 8, 2, 1, 31, &day) || !parse_number(text + 11, 2, 0, 23, &hour) ||
		!parse_number(text + 14, 2, 0, 59, &minute) || !parse_number(text + 17, 2, 0, 59, &second))
	{
		return false;
	}

	size_t zone = 19;
	if (text[zone] == '.')
	{
		zone++;
		while (zone < length && text[zone] >= '0' && text[zone] <= '9')
		{
			zone++;
		}
	}

	int64_t offset = 0;
	if (length == zone + 6 && (text[zone] == '+' || text[zone] == '-') && text[zone + 3] == ':')
	{
		int offset_hour, offset_minute;
		if (!parse_number(text + zone + 1, 2, 0, 14, &offset_hour) ||
			!parse_number(text + zone + 4, 2, 0, 59, &offset_minute))
		{
			return false;
		}
		offset = (offset_hour * 60 + offset_minute) * INT64_C(60);
		offset = text[zone] == '-' ? -offset : offset;
	}
	else if (length != zone + 1 || text[zone] != 'Z')
	{
		return false;
	}

	*out_utc = spot_time_from_date(year, month, day) + (hour * 60 + minute) * INT64_C(60) + second - offset;
	return true;
}

static bool
local_moment(const struct tm *today, int day_offset, int minute_of_day, int64_t *out_utc)
{
	struct tm local = {.tm_year = today->tm_year,
					   .tm_mon = today->tm_mon,
					   .tm_mday = today->tm_mday + day_offset,
					   .tm_hour = minute_of_day / 60,
					   .tm_min = minute_of_day % 60,
					   .tm_isdst = -1};
	time_t moment = mktime(&local);
	*out_utc = (int64_t)moment;
	return moment != (time_t)-1;
}

bool
spot_time_daily_window(int start_minute, int end_minute, int64_t now_utc, int64_t *out_start, int64_t *out_end)
{
	time_t now = (time_t)now_utc;
	struct tm today;
	if (!localtime_r(&now, &today))
	{
		return false;
	}
	int days_spanned = end_minute <= start_minute ? 1 : 0;
	for (int day = -1; day <= 1; day++)
	{
		if (!local_moment(&today, day, start_minute, out_start) ||
			!local_moment(&today, day + days_spanned, end_minute, out_end))
		{
			return false;
		}
		if (*out_end > now_utc)
		{
			return true;
		}
	}
	return false;
}
