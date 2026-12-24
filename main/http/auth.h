#pragma once
#include "esp_http_server.h"

bool authenticated(httpd_req_t *req);
esp_err_t session_request(httpd_req_t *req);
