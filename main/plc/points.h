#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#define TAG_LIMIT 128
#define REGISTER_BUDGET 2048
enum { PT_U16, PT_I16, PT_U32, PT_I32, PT_F32, PT_F64, PT_U64, PT_I64,
       PT_BIT, PT_U8, PT_I8, PT_BCD16, PT_BCD32, PT_ASCII, PT_UTF8, PT_UTF16, PT_S7, PT_HEX };

typedef struct {
    char key[25];
    uint8_t owner, fc, type, order, size;
    uint16_t offset;
    float scale, bias;
} point_t;

#define DEVICE_LIMIT 16
enum { MB_TCP=1, MB_RS232, MB_RS485, DELTA_TCP, DELTA_RS485, H3U_TCP, H3U_RS485,
       XC_TCP, XC_RS485, SAMKOON_TCP, SAMKOON_RS485,
       OMRON_FINS, MITSUBISHI_MC, SIEMENS_S7 };

static inline int serial_index(int source) {
    if (source==MB_RS232) return 0;
    if (source==MB_RS485 || source==DELTA_RS485 || source==H3U_RS485 ||
        source==XC_RS485 || source==SAMKOON_RS485) return 1;
    return -1;
}

static inline int transport(int source) {
    if (source>=DELTA_TCP && source<OMRON_FINS)
        return serial_index(source)<0 ? MB_TCP : MB_RS485;
    return source;
}
typedef struct {
    char name[17], host[16];
    uint8_t source, unit;
    uint16_t port;
} device_t;

typedef struct {
    int enabled, interval, timeout, count, device_count;
    device_t devices[DEVICE_LIMIT];
    char device[25], group[25];
    int mqtt, broker_port, qos, retain, format;
    char broker[65], topic[97], user[49], password[65];
    int socketio, opc, opc_port;
    char socket_url[129], event[33], token[65];
    point_t points[TAG_LIMIT];
} plc_t;

#define PLC_DEFAULTS {.interval=2000,.timeout=1000,.device="PLC01",.group="data", \
    .broker_port=1883,.topic="dbi/PLC01",.event="telemetry",.opc_port=4840}

static inline int word_count(const point_t *p) {
    if (p->fc<3) return 1;
    if (p->type>=PT_ASCII) return (p->size+1)/2+(p->type==PT_S7);
    if (p->type>=PT_F64 && p->type<=PT_I64) return 4;
    if (p->type==PT_BCD32 || (p->type>=PT_U32 && p->type<=PT_F32)) return 2;
    return 1;
}

static inline bool text_value(const point_t *p) {
    return p->type==PT_U64 || p->type==PT_I64 || p->type>=PT_ASCII;
}

static inline uint64_t raw_bits(const point_t *p,const uint8_t *data) {
    uint64_t raw=0;
    int size=2*word_count(p);
    if (p->fc<3) return data[0]&1;
    for (int i=0;i<size;i++) {
        int index=i^(p->order&1)^((p->order&2)?size-2:0);
        raw=(raw<<8)|data[index];
    }
    return raw;
}

static inline bool decode_point(const point_t *p,const uint8_t *data,double *value) {
    if (text_value(p)) return false;
    uint64_t raw=raw_bits(p,data);
    double v=raw;
    if (p->fc>=3) {
        switch (p->type) {
            case PT_I16: v=(int16_t)raw; break;
            case PT_I32: v=(int32_t)raw; break;
            case PT_F32: {
                float f;
                uint32_t bits=raw;
                memcpy(&f,&bits,sizeof(f));
                v=f;
                break;
            }
            case PT_F64: memcpy(&v,&raw,sizeof(v)); break;
            case PT_BIT: v=(raw>>p->size)&1; break;
            case PT_U8: v=(uint8_t)raw; break;
            case PT_I8: v=(int8_t)raw; break;
            case PT_BCD16: case PT_BCD32:
                v=0;
                for (int shift=28;shift>=0;shift-=4) {
                    int digit=(raw>>shift)&15;
                    if (digit>9) return false;
                    v=v*10+digit;
                }
                break;
        }
    }
    *value=v*p->scale+p->bias;
    return isfinite(*value);
}

static inline int block_end(const point_t *points,int count,int start,int *quantity) {
    const point_t *p=points+start;
    int end=p->offset+word_count(p),j=start+1;
    for (;j<count;j++) {
        const point_t *next=points+j;
        if (next->owner!=p->owner || next->fc!=p->fc ||
            next->offset<p->offset || next->offset>end) break;
        int bound=next->offset+word_count(next);
        if (bound-p->offset>(p->fc<3 ? 2000 : 125)) break;
        if (bound>end) end=bound;
    }
    *quantity=end-p->offset;
    return j;
}

static inline bool valid_block(const uint8_t *req,const uint8_t *res,int n,int bytes) {
    return n==9+bytes && !memcmp(req,res,4) && !res[4] && res[5]==bytes+3 &&
        res[6]==req[6] && res[7]==req[7] && res[8]==bytes;
}

static inline void make_request(const point_t *p,uint8_t unit,uint16_t tx,uint8_t out[12]) {
    const uint8_t req[]={tx>>8,tx,0,0,0,6,unit,p->fc,p->offset>>8,p->offset,0,word_count(p)};
    memcpy(out,req,sizeof(req));
}

static inline bool read_response(const point_t *p,const uint8_t req[12],const uint8_t *res,int n,double *value) {
    int bytes=p->fc<3 ? 1 : 2*word_count(p);
    return valid_block(req,res,n,bytes) && decode_point(p,res+9,value);
}
