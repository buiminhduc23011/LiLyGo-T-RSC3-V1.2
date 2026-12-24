#pragma once
#include "esp_http_server.h"
#include "cJSON.h"

cJSON *firmware_status(void);
bool firmware_confirm(bool healthy);
const char *firmware_install(httpd_req_t *req, char *buffer, size_t capacity);
