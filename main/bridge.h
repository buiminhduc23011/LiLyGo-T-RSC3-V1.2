#pragma once
#include <stdint.h>
#include <stdatomic.h>
typedef struct {
    int mode, port, baud, parity, stop;
} settings_t;
typedef struct {
    settings_t cfg;
    int id;
    atomic_uint rx, tx, errors, active, ready;
} bridge_t;
extern atomic_uint lan_ip;
void start_bridge(bridge_t *b);
