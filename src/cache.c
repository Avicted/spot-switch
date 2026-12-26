// SPDX-License-Identifier: MPL-2.0

#include "cache.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_CAPACITY 4096
#define FILE_CAPACITY 65536

static bool
make_directory(const char *path)
{
	return mkdir(path, 0700) == 0 || errno == EEXIST;
}

static bool
cache_directory(char out[PATH_CAPACITY])
{
	const char *base = getenv("XDG_CACHE_HOME");
	const char *suffix = "";
	if (!base || base[0] != '/')
	{
		base = getenv("HOME");
		suffix = "/.cache";
	}
	if (!base || base[0] != '/')
	{
		return false;
	}
	int length = snprintf(out, PATH_CAPACITY, "%s%s", base, suffix);
	if (length < 0 || length >= PATH_CAPACITY || !make_directory(out))
	{
		return false;
	}
	length = snprintf(out, PATH_CAPACITY, "%s%s/spot-switch", base, suffix);
	return length > 0 && length < PATH_CAPACITY && make_directory(out);
}

static bool
cache_path(const char *area, char out[PATH_CAPACITY])
{
	char directory[PATH_CAPACITY];
	if (!cache_directory(directory))
	{
		return false;
	}
	int length = snprintf(out, PATH_CAPACITY, "%s/%s.txt", directory, area);
	return length > 0 && length < PATH_CAPACITY;
}

static bool
parse_cache(const char *text, cache_t *out)
{
	static const char header[] = "next-fetch ";
	if (strncmp(text, header, sizeof(header) - 1) != 0)
	{
		return false;
	}
	text += sizeof(header) - 1;
	char *end;
	out->next_fetch_utc = strtoll(text, &end, 10);
	if (end == text || *end != '\n')
	{
		return false;
	}
	text = end + 1;
	while (*text)
	{
		int64_t start_utc = strtoll(text, &end, 10);
		if (end == text || *end != ' ')
		{
			return false;
		}
		text = end + 1;
		long price = strtol(text, &end, 10);
		if (end == text || *end != '\n' || price < INT32_MIN || price > INT32_MAX || start_utc % SPOT_SLOT_SECONDS != 0)
		{
			return false;
		}
		text = end + 1;
		out->count = spot_slots_merge(out->slots, out->count, CACHE_SLOTS_MAX,
									  (spot_slot_t){.start_utc = start_utc, .price = (int32_t)price});
	}
	return true;
}

void
cache_load(const char *area, cache_t *out)
{
	*out = (cache_t){0};
	char path[PATH_CAPACITY];
	FILE *file = cache_path(area, path) ? fopen(path, "r") : NULL;
	if (!file)
	{
		return;
	}
	char text[FILE_CAPACITY];
	size_t length = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	text[length] = '\0';
	if (!parse_cache(text, out))
	{
		*out = (cache_t){0};
	}
}

bool
cache_save(const char *area, const cache_t *cache)
{
	char path[PATH_CAPACITY];
	char temporary[PATH_CAPACITY + 32];
	if (!cache_path(area, path))
	{
		return false;
	}
	snprintf(temporary, sizeof(temporary), "%s.%ld", path, (long)getpid());
	FILE *file = fopen(temporary, "w");
	if (!file)
	{
		return false;
	}
	fprintf(file, "next-fetch %" PRId64 "\n", cache->next_fetch_utc);
	for (size_t i = 0; i < cache->count; i++)
	{
		fprintf(file, "%" PRId64 " %" PRId32 "\n", cache->slots[i].start_utc, cache->slots[i].price);
	}
	bool is_written = !ferror(file);
	is_written = fclose(file) == 0 && is_written;
	if (!is_written || rename(temporary, path) != 0)
	{
		unlink(temporary);
		return false;
	}
	return true;
}
