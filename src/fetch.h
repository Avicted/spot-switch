// SPDX-License-Identifier: MPL-2.0

#ifndef FETCH_H
#define FETCH_H

#include <stddef.h>

typedef enum
{
	FETCH_OK,
	FETCH_NOT_FOUND,
	FETCH_FAILED
} fetch_result_t;

/* Gets an https URL. Prints the reason to stderr when it fails. */
fetch_result_t
fetch_https(const char *url, char *out, size_t capacity, size_t *out_length);

#endif
