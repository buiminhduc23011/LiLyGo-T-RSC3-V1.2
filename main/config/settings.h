#pragma once
#include <stdbool.h>
#include <string.h>
#include "network.h"
#include "plc/points.h"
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

static inline bool same_endpoint(const device_t *a,const device_t *b) {
    return transport(a->source)==transport(b->source) && (serial_index(a->source)>=0 ||
        (a->port==b->port && !strcmp(a->host,b->host)));
}

static inline bool valid_devices(const config_t *config) {
    const plc_t *c=&config->plc;
    if ((unsigned)c->device_count>DEVICE_LIMIT || (unsigned)c->count>TAG_LIMIT ||
        (c->enabled && !c->count)) return false;
    bool used[DEVICE_LIMIT]={0};
    for (int i=0;i<c->count;i++) {
        if (c->points[i].owner>=c->device_count) return false;
        const point_t *p=c->points+i;
        int src=c->devices[p->owner].source;
        int end=p->offset+word_count(p);
        if (src==DELTA_TCP || src==DELTA_RS485) {
            if (!((p->fc==3 && end<=5000) || (p->fc==1 && end<=1536))) return false;
        } else if (src>=H3U_TCP && src<=XC_RS485) {
            if (!((p->fc==3 && end<=8000) || (p->fc==1 && end<=4000) ||
                  (p->fc==2 && end<=128))) return false;
        } else if (src==OMRON_FINS) {
            if (!((p->fc==3 && end<=32768) || (p->fc==4 && end<=6144))) return false;
        } else if (src>=MITSUBISHI_MC && (p->fc!=3 || (src==SIEMENS_S7 && end>32768))) return false;
        used[p->owner]=true;
    }
    for (int i=0;i<c->device_count;i++) {
        const device_t *d=c->devices+i;
        if (!used[i] || !d->name[0] || d->name[16] || d->host[15] ||
            d->name[strspn(d->name,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")] ||
            d->unit<1 || d->unit>247 || d->source<MB_TCP || d->source>SIEMENS_S7) return false;
        if ((d->source==OMRON_FINS || d->source==MITSUBISHI_MC) && d->unit!=1) return false;
        if (serial_index(d->source)<0) {
            uint32_t ip;
            if (!d->port || !ipv4(d->host,&ip) || !unicast_ip(ip)) return false;
        } else if (c->enabled) {
            const settings_t *bus=config->ch+serial_index(d->source);
            if (bus->mode!=3 || d->unit<bus->first || d->unit>bus->last) return false;
        }
        for (int j=0;j<i;j++) {
            const device_t *other=c->devices+j;
            if (!strcmp(d->name,other->name) ||
                (same_endpoint(d,other) && d->unit==other->unit)) return false;
        }
    }
    return true;
}

// Decode the original NVS layout without writing flash until the next save.
static inline bool decode_config(config_t *out, const void *blob, size_t size) {
    // Called only during boot. Keep the expanded configuration off the main task stack.
    static config_t next;
    static const config_t defaults={.plc=PLC_DEFAULTS,.ch={PORT_DEFAULTS(4001),PORT_DEFAULTS(4002)}};
    next=defaults;
    if (size == sizeof(next)) {
        memcpy(&next, blob, size);
    } else if (size == 6020 || size == 1540 || size == offsetof(config_t,plc)) {
        // Single-source releases share the network and serial prefix only.
        memcpy(&next,blob,offsetof(config_t,plc));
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
