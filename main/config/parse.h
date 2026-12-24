#pragma once
#include "settings.h"
#include "cJSON.h"

// Start with a copy of the current configuration to retain unchanged secrets.
bool parse_settings(cJSON *root, config_t *next);
