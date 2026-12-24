#pragma once
#include "settings.h"

typedef struct {
    uint8_t raw[REGISTER_BUDGET*2];
    uint16_t position[TAG_LIMIT];
    bool good[TAG_LIMIT];
    uint32_t cycle, requests;
    int64_t completed;
} sample_t;

typedef struct {
    int fd;
    uint16_t tx;
    bool online;
    bool (*cancelled)(void);
    const device_t *peer;
    int (*open)(const device_t *);
    void (*disconnect)(int);
    int (*tcp)(int,const uint8_t *,uint8_t *,int);
    int (*rtu)(int,uint8_t *,uint8_t *);
} scanner_t;

// Keep the validated configuration stable for the duration of a scan.
static inline void scan_once(scanner_t *bus,const plc_t *cfg,sample_t *s) {
    int fd=bus->fd;
    if (!bus->online && fd>=0) { bus->disconnect(fd); fd=-1; }
    bool failed[DEVICE_LIMIT]={0};
    memset(s->good,0,sizeof(s->good));
    s->requests=0;
    int used=0;
    bool single=false;
    int retry_until=0;
    for (int i=0;i<cfg->count;) {
        if (bus->cancelled && bus->cancelled()) break;
        const point_t *p=cfg->points+i;
        int quantity=word_count(p),end=i+1;
        if (i>=retry_until) single=false;
        if (!single) end=block_end(cfg->points,cfg->count,i,&quantity);
        uint8_t req[14],res[262];
        const device_t *d=cfg->devices+p->owner;
        make_request(p,d->unit,++bus->tx,req);
        req[10]=quantity>>8;
        req[11]=quantity;
        int bytes=p->fc<3 ? (quantity+7)/8 : 2*quantity;
        int n=0;
        if (d->source==MB_TCP) {
            if (!bus->online || failed[p->owner]) { i=end; continue; }
            // Share one socket across Unit IDs on the same TCP gateway.
            if (fd>=0 && !same_endpoint(bus->peer,d)) { bus->disconnect(fd); fd=-1; }
            if (fd<0) {
                bus->peer=d;
                fd=bus->open(d);
                if (fd<0) {
                    for (int j=0;j<cfg->device_count;j++)
                        if (same_endpoint(d,cfg->devices+j)) failed[j]=true;
                    i=end;
                    continue;
                }
            }
            s->requests++;
            n=bus->tcp(fd,req,res,9+bytes);
            if (!n) {
                bus->disconnect(fd);
                fd=-1;
                failed[p->owner]=true;
            }
        } else {
            s->requests++;
            n=bus->rtu(d->source-MB_RS232,req,res);
        }
        bool ok=valid_block(req,res,n,bytes);
        // Isolate illegal addresses or a PLC's smaller block limit.
        if (!ok && end>i+1 && n==9 && !memcmp(req,res,4) && res[6]==d->unit &&
            res[7]==(p->fc|128) && (res[8]==2 || res[8]==3)) {
            retry_until=end;
            single=true;
            continue;
        }
        for (int j=i;j<end;j++) {
            const point_t *q=cfg->points+j;
            int delta=q->offset-p->offset;
            int len=2*word_count(q);
            s->position[j]=used;
            if (ok) {
                if (q->fc<3) s->raw[used]=(res[9+delta/8]>>(delta%8))&1;
                else memcpy(s->raw+used,res+9+2*delta,len);
                s->good[j]=true;
            }
            used+=len;
        }
        i=end;
    }
    s->cycle++;
    bus->fd=fd;
}
