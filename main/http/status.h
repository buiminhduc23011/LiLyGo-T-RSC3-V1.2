#pragma once
#include "esp_http_server.h"
#include "esp_netif.h"
#include "serial/bridge.h"

typedef struct {
    const config_t *config;
    const bridge_t *buses;
    const char *hostname, *hotspot;
    esp_netif_t *sta;
    uint32_t wifi_ip, ethernet_ip, scan_revision;
    bool ap_on;
} gateway_status_t;

void sample_cpu(void);
esp_err_t send_status(httpd_req_t *r, const gateway_status_t *state);
