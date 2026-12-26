// SPDX-License-Identifier: MPL-2.0

#include "provider_internal.h"

#include <string.h>

#define SWEDEN(name) {name, "öre/kWh", false, provider_se_urls, provider_se_parse}

static const spot_provider_t providers[] = {
	{"FI", "c/kWh", true, provider_fi_urls, provider_fi_parse},
	SWEDEN("SE1"),
	SWEDEN("SE2"),
	SWEDEN("SE3"),
	SWEDEN("SE4"),
};

const spot_provider_t *
spot_provider_find(const char *area)
{
	for (size_t i = 0; i < sizeof(providers) / sizeof(providers[0]); i++)
	{
		if (strcmp(providers[i].area, area) == 0)
		{
			return &providers[i];
		}
	}
	return NULL;
}
