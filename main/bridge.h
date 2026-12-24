#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include "settings.h"
typedef struct {
    settings_t cfg;
    int id;
    unsigned direct_ip;
    atomic_uint rx, tx, errors, peer, ready, rejected, timeouts;
} bridge_t;
extern atomic_uint lan_ip;
int rtu_exchange(bridge_t *b, uint8_t *packet, int len, uint8_t *reply);
void start_bridge(bridge_t *b);
