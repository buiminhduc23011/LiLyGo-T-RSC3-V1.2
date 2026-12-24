#pragma once
#include "board_config.h"
#include "esp_netif.h"
#include "nvs.h"
#include "cJSON.h"

typedef struct { int uart, tx, rx, de; } serial_hw_t;
extern const serial_hw_t serial_hw[2];
extern esp_netif_t *wired_netif;
void hardware_init(nvs_handle_t storage);
void ethernet_start(void);
void hardware_status(cJSON *root);
bool hardware_apply(cJSON *request);
