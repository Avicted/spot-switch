// SPDX-License-Identifier: MPL-2.0

#include "fetch.h"

#include <curl/curl.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
	char *data;
	size_t capacity;
	size_t length;
} response_t;

static size_t
append_response(char *data, size_t size, size_t count, void *user)
{
	response_t *response = user;
	size_t added = size * count;
	if (added > response->capacity - response->length)
	{
		return CURL_WRITEFUNC_ERROR;
	}
	memcpy(response->data + response->length, data, added);
	response->length += added;
	return added;
}

fetch_result_t
fetch_https(const char *url, char *out, size_t capacity, size_t *out_length)
{
	CURL *curl = curl_easy_init();
	if (!curl)
	{
		fprintf(stderr, "spot-switch: cannot start libcurl\n");
		return FETCH_FAILED;
	}
	response_t response = {.data = out, .capacity = capacity};
	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "spot-switch/" SPOT_SWITCH_VERSION);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_response);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

	CURLcode code = curl_easy_perform(curl);
	long status = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(curl);

	*out_length = response.length;
	if (code != CURLE_OK)
	{
		fprintf(stderr, "spot-switch: %s: %s\n", url, curl_easy_strerror(code));
		return FETCH_FAILED;
	}
	if (status == 404)
	{
		return FETCH_NOT_FOUND;
	}
	if (status != 200)
	{
		fprintf(stderr, "spot-switch: %s: HTTP status %ld\n", url, status);
		return FETCH_FAILED;
	}
	return FETCH_OK;
}
