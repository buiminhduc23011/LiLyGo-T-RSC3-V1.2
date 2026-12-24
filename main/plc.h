#pragma once
#include "bridge.h"
#include "cJSON.h"

bool plc_parse(cJSON *obj, config_t *next);
bool plc_valid(const config_t *cfg);
void plc_start(const plc_t *cfg,bridge_t *buses);
cJSON *plc_settings(const plc_t *cfg);
cJSON *plc_status(void);
cJSON *plc_feed(void);
