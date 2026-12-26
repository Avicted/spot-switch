// SPDX-License-Identifier: MPL-2.0

#ifndef SPOT_TIME_H
#define SPOT_TIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Seconds since 1970 at 00:00 UTC on a Gregorian date. */
int64_t
spot_time_from_date(int year, int month, int day);

/* Parses 2026-12-26T00:15:00, an optional fraction, and Z or an offset such as +01:00. */
bool
spot_time_parse(const char *text, size_t length, int64_t *out_utc);

/* The daily window that contains now, or else the next one. Minutes are local time in the system time zone.
 * Equal start and end mean a whole day. */
bool
spot_time_daily_window(int start_minute, int end_minute, int64_t now_utc, int64_t *out_start, int64_t *out_end);

#endif
