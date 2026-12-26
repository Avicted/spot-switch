// SPDX-License-Identifier: MPL-2.0

#include "provider_internal.h"
#include "spot_time.h"

#include <stdlib.h>
#include <string.h>

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#define TOKENS_MAX 4096

static bool
token_equals(const char *json, const jsmntok_t *token, const char *text)
{
	size_t length = (size_t)(token->end - token->start);
	return token->type == JSMN_STRING && strlen(text) == length && memcmp(json + token->start, text, length) == 0;
}

static bool
parse_price(const char *json, const jsmntok_t *token, double scale, int32_t *out)
{
	char text[32];
	size_t length = (size_t)(token->end - token->start);
	if (token->type != JSMN_PRIMITIVE || length >= sizeof(text))
	{
		return false;
	}
	memcpy(text, json + token->start, length);
	text[length] = '\0';

	char *end;
	double scaled = strtod(text, &end) * scale;
	if (end == text || *end != '\0' || !(scaled > -1e9 && scaled < 1e9))
	{
		return false;
	}
	*out = (int32_t)(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
	return true;
}

bool
price_json_parse(const char *json, size_t length, const price_json_format_t *format, spot_slot_t *out, size_t capacity,
				 size_t *out_count)
{
	jsmntok_t tokens[TOKENS_MAX];
	jsmn_parser parser;
	jsmn_init(&parser);
	int token_count = jsmn_parse(&parser, json, length, tokens, TOKENS_MAX);

	*out_count = 0;
	for (int i = 0; i < token_count; i++)
	{
		if (tokens[i].type != JSMN_OBJECT)
		{
			continue;
		}
		const jsmntok_t *price = NULL;
		const jsmntok_t *start = NULL;
		int last = i + 2 * tokens[i].size;
		for (int key = i + 1; key < last && key + 1 < token_count; key += 2)
		{
			const jsmntok_t *value = &tokens[key + 1];
			if (value->type == JSMN_OBJECT || value->type == JSMN_ARRAY)
			{
				break;
			}
			if (token_equals(json, &tokens[key], format->price_key))
			{
				price = value;
			}
			else if (token_equals(json, &tokens[key], format->start_key))
			{
				start = value;
			}
		}
		if (!price && !start)
		{
			continue;
		}

		spot_slot_t slot;
		if (!price || !start || *out_count == capacity || start->type != JSMN_STRING ||
			!parse_price(json, price, format->price_scale, &slot.price) ||
			!spot_time_parse(json + start->start, (size_t)(start->end - start->start), &slot.start_utc) ||
			slot.start_utc % SPOT_SLOT_SECONDS != 0)
		{
			return false;
		}
		out[(*out_count)++] = slot;
	}
	return *out_count > 0;
}
