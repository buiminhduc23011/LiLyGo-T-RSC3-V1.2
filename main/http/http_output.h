#pragma once
#include "cJSON.h"
#include "nvs.h"
#include <stdbool.h>

void http_output_init(nvs_handle_t storage);
bool http_output_save(cJSON *json, nvs_handle_t storage);
cJSON *http_output_status(void);
bool http_api_allowed(const char *key);
unsigned http_output_due(void);
// Takes ownership of the JSON buffer, even if the output was just disabled.
void http_output_send(unsigned revision, char *body);
