#pragma once
#include <stdbool.h>
#include <string.h>
#include "network.h"
#include "points.h"
#include <stddef.h>

typedef struct {
    int mode, port, baud, parity, stop;
} legacy_port_t;

typedef struct {
    int mode, port, baud, parity, stop;
    int bits, idle, response, readonly, first, last;
} settings_t;

typedef struct {
    char ssid[33], password[64];
    settings_t ch[2];
    network_t network;
    plc_t plc;
} config_t;

typedef struct {
    char ssid[33], password[64];
    legacy_port_t ch[2];
} legacy_config_t;

#define PORT_DEFAULTS(port_number) {0,port_number,9600,0,1,8,120,1000,0,1,247}

static inline bool valid_port(const settings_t *s) {
    switch (s->baud) {
        case 1200: case 2400: case 4800: case 9600: case 19200:
        case 38400: case 57600: case 115200: break;
        default: return false;
    }
    return s->mode >= 0 && s->mode <= 3 && s->port >= 1 && s->port <= 65535 &&
        s->port != 80 && s->parity >= 0 && s->parity <= 2 &&
        (s->stop == 1 || s->stop == 2) &&
        (s->bits == 8 || (s->bits == 7 && s->mode < 2)) &&
        s->idle >= 10 && s->idle <= 3600 && s->response >= 100 && s->response <= 5000 &&
        (s->readonly == 0 || s->readonly == 1) &&
        s->first >= 1 && s->first <= s->last && s->last <= 247;
}

// Decode the original NVS layout without writing flash until the next save.
static inline bool decode_config(config_t *out, const void *blob, size_t size) {
    // Called only during boot. Keep the expanded configuration off the main task stack.
    static config_t next;
    static const config_t defaults={.plc=PLC_DEFAULTS,.ch={PORT_DEFAULTS(4001),PORT_DEFAULTS(4002)}};
    next=defaults;
    if (size == sizeof(next)) {
        memcpy(&next, blob, size);
    } else if (size == offsetof(config_t,plc.points)+16*sizeof(point_t)) {
        memcpy(&next,blob,size);
        if (next.plc.count>16) return false;
        for (int i=0;i<16;i++) next.plc.points[i].size=0;
    } else if (size == offsetof(config_t,plc)) {
        memcpy(&next,blob,size);
    } else if (size == sizeof(legacy_config_t)) {
        legacy_config_t old;
        memcpy(&old, blob, size);
        memcpy(next.ssid, old.ssid, sizeof(next.ssid));
        memcpy(next.password, old.password, sizeof(next.password));
        for (int i=0;i<2;i++) {
            legacy_port_t p = old.ch[i];
            next.ch[i].mode = p.mode;
            next.ch[i].port = p.port;
            next.ch[i].baud = p.baud;
            next.ch[i].parity = p.parity;
            next.ch[i].stop = p.stop;
        }
    } else return false;
    if (!valid_network(&next.network,next.ssid[0]!=0) || next.ssid[32] || next.password[63] || !valid_port(next.ch) ||
        !valid_port(next.ch+1) || next.ch[0].port == next.ch[1].port) return false;
    *out = next;
    return true;
}
