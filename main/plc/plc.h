#pragma once
#include "serial/bridge.h"
#include "cJSON.h"

bool plc_parse_scan(cJSON *obj, config_t *next);
bool plc_parse(cJSON *obj, config_t *next);
bool plc_valid(const config_t *cfg);
bool plc_apply(plc_t *active,const plc_t *next);
void plc_start(const plc_t *cfg,bridge_t *buses);
cJSON *plc_settings(const plc_t *cfg);
cJSON *plc_status(void);
cJSON *plc_api_data(void);
cJSON *plc_feed(void);
