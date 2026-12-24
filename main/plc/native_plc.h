#pragma once
#include "points.h"

// One session per connected TCP socket. The exchange callback reads one complete frame.
#define PLC_FRAME_MAX 280
typedef struct {
    uint8_t client, server;
    int (*frame)(int fd,int source,const uint8_t *request,int length,uint8_t *reply);
} plc_session_t;

static inline int plc_be16(const uint8_t *p) { return p[0]*256+p[1]; }

static inline int frame_length(int src,const uint8_t *r) {
    if (src==SIEMENS_S7) return r[0]==3 && !r[1] ? plc_be16(r+2) : 0;
    if (src==OMRON_FINS)
        return !memcmp(r,"FINS",4) && !r[4] && !r[5] ? 8+plc_be16(r+6) : 0;
    return r[0]==0xd0 && !r[1] ? 9+r[7]+256*r[8] : 0;
}

static inline bool fins_header(const uint8_t *r,int command) {
    return !plc_be16(r+8) && plc_be16(r+10)==command && !plc_be16(r+12) && !plc_be16(r+14);
}

static inline bool s7_ack(const uint8_t *r,int ref,int params,int data) {
    return r[4]==2 && r[5]==0xf0 && r[6]==0x80 && r[7]==0x32 && r[8]==3 &&
        plc_be16(r+11)==ref && plc_be16(r+13)==params && plc_be16(r+15)==data && !plc_be16(r+17);
}

static inline bool start_session(plc_session_t *s,int fd,int src) {
    uint8_t r[PLC_FRAME_MAX];
    if (src==OMRON_FINS) {
        const uint8_t hello[20]={'F','I','N','S',0,0,0,12};
        if (s->frame(fd,src,hello,sizeof hello,r)!=24 || !fins_header(r,1)) return false;
        s->client=r[19];
        s->server=r[23];
        return s->client && s->server;
    }
    if (src==SIEMENS_S7) {
        // ISO-on-TCP, rack 0 slot 1, negotiate a 240-byte S7 PDU.
        const uint8_t connect[]={3,0,0,22,17,0xe0,0,0,0,1,0,0xc1,2,1,0,0xc2,2,1,1,0xc0,1,10};
        const uint8_t setup[]={3,0,0,25,2,0xf0,0x80,0x32,1,0,0,0,0,0,8,0,0,0xf0,0,0,1,0,1,0,240};
        if (s->frame(fd,src,connect,sizeof connect,r)<11 || r[5]!=0xd0 || plc_be16(r+6)!=1) return false;
        return s->frame(fd,src,setup,sizeof setup,r)==27 && s7_ack(r,0,8,0) &&
               r[19]==0xf0 && plc_be16(r+25)>=240;
    }
    return true;
}

// Return 1 on success, -1 on a PLC error, 0 on transport or framing failure.
static inline int native_read(plc_session_t *s,int fd,const device_t *d,const point_t *p,
                              int count,uint16_t *tx,uint32_t *requests,uint8_t *out) {
    uint8_t r[PLC_FRAME_MAX];
    int src=d->source,a=p->offset,bytes=2*count;
    (*requests)++;
    if (src==MITSUBISHI_MC) {
        const uint8_t q[]={0x50,0,0,255,255,3,0,12,0,16,0,1,4,0,0,a,a>>8,0,0xa8,count,0};
        int n=s->frame(fd,src,q,sizeof q,r);
        if (n<11 || memcmp(q+2,r+2,5)) return 0;
        if (r[9] || r[10]) return -1;
        if (n!=11+bytes) return 0;
        for (int i=0;i<bytes;i++) out[i]=r[11+(i^1)];
    } else if (src==OMRON_FINS) {
        const uint8_t q[]={'F','I','N','S',0,0,0,26,0,0,0,2,0,0,0,0,
            0x80,0,2,0,s->server,0,0,s->client,0,*tx,1,1,p->fc==3?0x82:0xb0,a>>8,a,0,0,count};
        int n=s->frame(fd,src,q,sizeof q,r);
        if (n<30 || !fins_header(r,2) || (r[16]&0xc0)!=0xc0 || r[20]!=s->client ||
            r[23]!=s->server || r[25]!=q[25] || plc_be16(r+26)!=0x101) return 0;
        if (plc_be16(r+28)) return -1;
        if (n!=30+bytes) return 0;
        memcpy(out,r+30,bytes);
    } else {
        for (int pos=0;pos<bytes;) {
            int size=bytes-pos>220 ? 220 : bytes-pos;
            int bit=(a*2+pos)*8;
            const uint8_t q[]={3,0,0,31,2,0xf0,0x80,0x32,1,0,0,*tx>>8,*tx,0,14,0,0,
                4,1,0x12,10,0x10,2,0,size,0,d->unit,0x84,bit>>16,bit>>8,bit};
            int n=s->frame(fd,src,q,sizeof q,r);
            if (n<25 || !s7_ack(r,*tx,2,n-21) || r[19]!=4 || r[20]!=1) return 0;
            if (r[21]!=255) return -1;
            if (n!=25+size || r[22]!=4 || plc_be16(r+23)!=size*8) return 0;
            memcpy(out+pos,r+25,size);
            pos+=size;
            if (pos<bytes) { (*tx)++; (*requests)++; }
        }
    }
    return 1;
}
