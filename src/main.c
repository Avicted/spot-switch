// SPDX-License-Identifier: MPL-2.0

#include "cache.h"
#include "fetch.h"
#include "spot_provider.h"
#include "spot_time.h"

#include <getopt.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SECONDS_BETWEEN_FETCHES 900
#define SECONDS_BEFORE_RETRY	60
#define RESPONSE_CAPACITY		(256 * 1024)
#define RESPONSE_SLOTS_MAX		512
#define MINUTES_PER_SLOT		(SPOT_SLOT_SECONDS / 60)
#define MINUTES_PER_DAY			(24 * 60)

enum
{
	EXIT_ANSWERED = 0,
	EXIT_ERROR = 1,
	EXIT_USAGE = 2,
	EXIT_UNKNOWN = 3
};

typedef struct
{
	const spot_provider_t *provider;
	spot_rule_t rule;
	int64_t now_utc;
	bool is_offline;
	bool is_price_only;
} request_t;

static const char usage[] =
	"Usage: spot-switch --area AREA [options]\n"
	"       spot-switch RULE --area AREA [options]\n"
	"Prints as JSON the price now and, with a rule, whether an appliance should be on.\n"
	"\n"
	"Rules:\n"
	"  cheapest --hours N [--from HH:MM --to HH:MM]  on in the cheapest N hours of the window\n"
	"  run      --hours N [--from HH:MM --to HH:MM]  on in the cheapest unbroken N hours of the window\n"
	"  below    --price P                            on while the price is below P cents (or öre) per kWh\n"
	"\n"
	"Options:\n"
	"  --area AREA   FI, SE1, SE2, SE3 or SE4\n"
	"  --at TIME     answer for another moment, such as 2026-12-26T18:00:00Z\n"
	"  --offline     use only the cached prices\n"
	"  --help, --version\n"
	"\n"
	"Examples:\n"
	"  spot-switch --area FI\n"
	"  spot-switch cheapest --area FI --hours 3 --from 22:00 --to 07:00\n"
	"  spot-switch run --area SE3 --hours 2\n"
	"  spot-switch below --area FI --price 5\n"
	"\n"
	"The window repeats daily in local time, in steps of 15 minutes. The default is 00:00 to 00:00.\n"
	"Exit status: 0 answered, 1 error, 2 wrong usage, 3 unknown because prices are missing.\n";

static int
usage_error(const char *message)
{
	fprintf(stderr, "spot-switch: %s\nTry 'spot-switch --help'.\n", message);
	return EXIT_USAGE;
}

static bool
parse_decimal(const char *text, double minimum, double maximum, double *out)
{
	char *end;
	*out = strtod(text, &end);
	return end != text && *end == '\0' && *out >= minimum && *out <= maximum;
}

static bool
parse_time_of_day(const char *text, int *out_minute)
{
	int hour, minute, length = 0;
	if (sscanf(text, "%2d:%2d%n", &hour, &minute, &length) != 2 || text[length] != '\0' || hour < 0 || hour > 23 ||
		minute < 0 || minute > 59 || minute % MINUTES_PER_SLOT != 0)
	{
		return false;
	}
	*out_minute = hour * 60 + minute;
	return true;
}

/* Returns EXIT_ANSWERED when the request is complete. */
static int
parse_request(int argc, char **argv, request_t *out)
{
	static const struct option options[] = {
		{"area", required_argument, NULL, 'a'},	 {"hours", required_argument, NULL, 'h'},
		{"from", required_argument, NULL, 'f'},	 {"to", required_argument, NULL, 't'},
		{"price", required_argument, NULL, 'p'}, {"at", required_argument, NULL, 'n'},
		{"offline", no_argument, NULL, 'o'},	 {0},
	};
	double hours = 0;
	double cents = 0;
	bool has_price = false;
	bool has_window = false;
	int from_minute = 0;
	int to_minute = 0;

	*out = (request_t){.now_utc = (int64_t)time(NULL)};
	int option;
	while ((option = getopt_long(argc, argv, "", options, NULL)) != -1)
	{
		switch (option)
		{
		case 'a':
			out->provider = spot_provider_find(optarg);
			if (!out->provider)
			{
				return usage_error("--area must be FI, SE1, SE2, SE3 or SE4");
			}
			break;
		case 'h':
			if (!parse_decimal(optarg, 0.25, 24, &hours) || fmod(hours, 0.25) != 0)
			{
				return usage_error("--hours must be 0.25 to 24, in steps of 0.25");
			}
			break;
		case 'f':
		case 't':
			has_window = true;
			if (!parse_time_of_day(optarg, option == 'f' ? &from_minute : &to_minute))
			{
				return usage_error("--from and --to must be HH:MM, in steps of 15 minutes");
			}
			break;
		case 'p':
			has_price = true;
			if (!parse_decimal(optarg, -100000, 100000, &cents))
			{
				return usage_error("--price must be a number of cents or öre per kWh");
			}
			break;
		case 'n':
			if (!spot_time_parse(optarg, strlen(optarg), &out->now_utc))
			{
				return usage_error("--at must look like 2026-12-26T18:00:00Z");
			}
			break;
		case 'o':
			out->is_offline = true;
			break;
		default:
			return usage_error("unknown or incomplete option");
		}
	}
	if (!out->provider)
	{
		return usage_error("--area is required, for example: spot-switch --area FI");
	}
	if (optind == argc)
	{
		if (has_price || hours > 0 || has_window)
		{
			return usage_error("--price, --hours, --from and --to need a rule: cheapest, run or below");
		}
		out->is_price_only = true;
		return EXIT_ANSWERED;
	}
	if (optind != argc - 1)
	{
		return usage_error("give one rule only: cheapest, run or below");
	}
	const char *rule_name = argv[optind];

	if (strcmp(rule_name, "below") == 0)
	{
		if (!has_price || hours > 0 || has_window)
		{
			return usage_error("below takes --price, and no --hours, --from or --to");
		}
		out->rule.kind = SPOT_RULE_BELOW;
		out->rule.price_limit = (int32_t)lround(cents * SPOT_PRICE_PER_CENT);
		return EXIT_ANSWERED;
	}

	bool is_run = strcmp(rule_name, "run") == 0;
	if (!is_run && strcmp(rule_name, "cheapest") != 0)
	{
		return usage_error("the rule must be cheapest, run or below");
	}
	if (hours <= 0 || has_price)
	{
		return usage_error("cheapest and run take --hours, and no --price");
	}
	int window_minutes = (to_minute - from_minute + MINUTES_PER_DAY) % MINUTES_PER_DAY;
	if (window_minutes != 0 && hours * 60 > window_minutes)
	{
		return usage_error("--hours is longer than the window");
	}
	out->rule.kind = is_run ? SPOT_RULE_RUN : SPOT_RULE_CHEAPEST;
	out->rule.wanted_slots = (size_t)(hours * 3600 / SPOT_SLOT_SECONDS);
	if (!spot_time_daily_window(from_minute, to_minute, out->now_utc, &out->rule.window_start_utc,
								&out->rule.window_end_utc))
	{
		fprintf(stderr, "spot-switch: cannot work out the window in local time\n");
		return EXIT_ERROR;
	}
	return EXIT_ANSWERED;
}

static bool
has_needed_prices(const cache_t *cache, const request_t *request)
{
	if (request->is_price_only || request->rule.kind == SPOT_RULE_BELOW)
	{
		return spot_slots_find(cache->slots, cache->count, request->now_utc) != NULL;
	}
	return spot_window_is_covered(cache->slots, cache->count, request->rule.window_start_utc,
								  request->rule.window_end_utc);
}

static void
fetch_prices(cache_t *cache, const request_t *request)
{
	static char response[RESPONSE_CAPACITY];
	spot_slot_t slots[RESPONSE_SLOTS_MAX];
	spot_url_t urls[SPOT_PROVIDER_URLS_MAX];
	size_t url_count = request->provider->urls(request->provider->area, request->now_utc, urls);
	bool has_failed = false;

	for (size_t i = 0; i < url_count; i++)
	{
		size_t length = 0;
		size_t slot_count = 0;
		fetch_result_t result = fetch_https(urls[i].text, response, sizeof(response), &length);
		if (result == FETCH_OK && !request->provider->parse(response, length, slots, RESPONSE_SLOTS_MAX, &slot_count))
		{
			fprintf(stderr, "spot-switch: %s: unexpected response\n", urls[i].text);
			result = FETCH_FAILED;
			slot_count = 0;
		}
		has_failed = has_failed || result == FETCH_FAILED;
		for (size_t slot = 0; slot < slot_count; slot++)
		{
			cache->count = spot_slots_merge(cache->slots, cache->count, CACHE_SLOTS_MAX, slots[slot]);
		}
	}
	cache->next_fetch_utc = (int64_t)time(NULL) + (has_failed ? SECONDS_BEFORE_RETRY : SECONDS_BETWEEN_FETCHES);
}

static void
load_prices(cache_t *cache, const request_t *request)
{
	cache_load(request->provider->area, cache);
	int64_t seconds_to_wait = cache->next_fetch_utc - (int64_t)time(NULL);
	/* A longer wait than we ever set means that the system clock was wrong when the cache was written. */
	bool must_wait = seconds_to_wait > 0 && seconds_to_wait <= SECONDS_BETWEEN_FETCHES;
	if (request->is_offline || must_wait || has_needed_prices(cache, request))
	{
		return;
	}
	fetch_prices(cache, request);
	if (!cache_save(request->provider->area, cache))
	{
		fprintf(stderr, "spot-switch: cannot write the price cache; set XDG_CACHE_HOME to a writable directory\n");
	}
}

static void
print_price(const request_t *request, const spot_slot_t *current)
{
	printf("\"area\":\"%s\",\"price\":", request->provider->area);
	if (current)
	{
		printf("%.3f", (double)current->price / SPOT_PRICE_PER_CENT);
	}
	else
	{
		printf("null");
	}
	printf(",\"unit\":\"%s\",\"vat_included\":%s", request->provider->unit,
		   request->provider->vat_included ? "true" : "false");
}

static void
print_answer(const request_t *request, const spot_slot_t *current, const spot_answer_t *answer)
{
	static const char *const state_names[] = {[SPOT_OFF] = "off", [SPOT_ON] = "on", [SPOT_UNKNOWN] = "unknown"};
	printf("{\"state\":\"%s\",", state_names[answer->state]);
	print_price(request, current);
	printf(",\"next_change\":");
	if (answer->next_change_known)
	{
		time_t moment = (time_t)answer->next_change_utc;
		struct tm date;
		char text[32];
		gmtime_r(&moment, &date);
		strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &date);
		printf("\"%s\"}\n", text);
	}
	else
	{
		printf("null}\n");
	}
}

int
main(int argc, char **argv)
{
	if (argc == 2 && strcmp(argv[1], "--help") == 0)
	{
		fputs(usage, stdout);
		return EXIT_ANSWERED;
	}
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
	{
		puts("spot-switch " SPOT_SWITCH_VERSION);
		return EXIT_ANSWERED;
	}

	request_t request;
	int status = parse_request(argc, argv, &request);
	if (status != EXIT_ANSWERED)
	{
		return status;
	}

	static cache_t cache;
	load_prices(&cache, &request);
	const spot_slot_t *current = spot_slots_find(cache.slots, cache.count, request.now_utc);
	bool is_unknown = !current;
	if (request.is_price_only)
	{
		printf("{");
		print_price(&request, current);
		printf("}\n");
	}
	else
	{
		spot_answer_t answer = spot_decide(cache.slots, cache.count, &request.rule, request.now_utc);
		is_unknown = answer.state == SPOT_UNKNOWN;
		print_answer(&request, current, &answer);
	}
	if (fflush(stdout) != 0)
	{
		return EXIT_ERROR;
	}
	return is_unknown ? EXIT_UNKNOWN : EXIT_ANSWERED;
}
