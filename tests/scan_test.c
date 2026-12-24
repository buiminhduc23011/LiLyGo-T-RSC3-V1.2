#include "scan.h"
#include <assert.h>
#include <stdio.h>

static int opens, closes;
static bool timeout;

static int connect_fake(const device_t *d) {
    opens++;
    return !strcmp(d->host,"192.168.1.9") ? -1 : d->port;
}

static void close_fake(int fd) {
    assert(fd==502);
    closes++;
}

static int reply(const uint8_t *req,uint8_t *res,int bus) {
    int qty=req[11];
    assert(req[7]==3 && (qty==1 || qty==2));
    memcpy(res,req,8);
    res[5]=3+2*qty;
    res[8]=2*qty;
    for (int i=0;i<qty;i++) {
        res[9+2*i]=bus;
        res[10+2*i]=req[6]+req[9]+i;
    }
    return 9+2*qty;
}

static int tcp_fake(int fd,const uint8_t *req,uint8_t *res,int n) {
    assert(fd==502 && n==11);
    if (timeout && req[6]==1) return 0;
    return reply(req,res,0);
}

static int rtu_fake(int index,uint8_t *req,uint8_t *res) {
    return reply(req,res,index+1);
}

static bool cancelled(void) { return true; }

int main(void) {
    plc_t c={.device_count=6,.count=7,.devices={
        {"dead","192.168.1.9",MB_TCP,1,502},
        {"tank","192.168.1.8",MB_TCP,1,502},
        {"pump","192.168.1.8",MB_TCP,2,502},
        {"meter","",MB_RS485,1,0},
        {"meter2","",MB_RS485,2,0},
        {"scale","",MB_RS232,1,0}
    }};
    const int owner[]={0,1,2,3,3,4,5};
    for (int i=0;i<c.count;i++)
        c.points[i]=(point_t){.owner=owner[i],.fc=3,.offset=i,.scale=1};
    scanner_t bus={.online=true,.fd=-1,.open=connect_fake,.disconnect=close_fake,
                   .tcp=tcp_fake,.rtu=rtu_fake};
    static sample_t s;
    scan_once(&bus,&c,&s);
    assert(opens==2 && !closes && s.requests==5 && !s.good[0]);
    const int expected[]={0,2,4,516,517,519,263};
    for (int i=1;i<c.count;i++) {
        double v;
        assert(s.good[i] && decode_point(c.points+i,s.raw+s.position[i],&v) && v==expected[i]);
    }
    timeout=true;
    scan_once(&bus,&c,&s);
    assert(!s.good[1] && s.good[2] && s.good[6] && closes==2);
    bus.online=false;
    scan_once(&bus,&c,&s);
    assert(closes==3 && s.requests==3 && !s.good[2] && s.good[3] && s.good[6]);
    bus.cancelled=cancelled;
    scan_once(&bus,&c,&s);
    assert(!s.requests && !s.good[3] && !s.good[6]);
    puts("Mixed TCP/RTU scans, grouping and failure isolation passed");
}
