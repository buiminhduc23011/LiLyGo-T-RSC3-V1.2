#pragma once
#include "points.h"
#include <inttypes.h>
#include <stdio.h>

#define TEXT_CAPACITY 501

// Reject truncated sequences, overlong encodings, surrogate halves and non-Unicode values.
static inline bool valid_utf8(const uint8_t *s,int n) {
    for (int i=0;i<n;) {
        uint8_t first=s[i++];
        if (first<0x80) continue;
        if (first<0xc2 || first>0xf4) return false;
        int k=first<0xe0?1:first<0xf0?2:3;
        if (i+k>n || (first==0xe0 && s[i]<0xa0) || (first==0xed && s[i]>=0xa0) ||
            (first==0xf0 && s[i]<0x90) || (first==0xf4 && s[i]>=0x90)) return false;
        while (k--) if ((s[i++]&0xc0)!=0x80) return false;
    }
    return true;
}

static inline bool utf16_text(const uint8_t *bytes,int n,char *out) {
    for (int i=0;i<n;i+=2) {
        uint32_t ch=(bytes[i]<<8)|bytes[i+1];
        if (!ch) break;
        if (ch>=0xd800 && ch<=0xdfff) {
            if (ch>=0xdc00 || i+3>=n) return false;
            i+=2;
            unsigned low=(bytes[i]<<8)|bytes[i+1];
            if (low<0xdc00 || low>0xdfff) return false;
            ch=0x10000+((ch-0xd800)<<10)+low-0xdc00;
        }
        if (ch<128) *out++=ch;
        else {
            if (ch<2048) *out++=0xc0|(ch>>6);
            else {
                if (ch<=0xffff) *out++=0xe0|(ch>>12);
                else {
                    *out++=0xf0|(ch>>18);
                    *out++=0x80|((ch>>12)&63);
                }
                *out++=0x80|((ch>>6)&63);
            }
            *out++=0x80|(ch&63);
        }
    }
    *out=0;
    return true;
}

static inline bool decode_text(const point_t *p,const uint8_t *src,char out[TEXT_CAPACITY]) {
    if (p->type==PT_U64 || p->type==PT_I64) {
        uint64_t raw=raw_bits(p,src);
        if (p->type==PT_U64) snprintf(out,TEXT_CAPACITY,"%" PRIu64,raw);
        else snprintf(out,TEXT_CAPACITY,"%" PRId64,(int64_t)raw);
        return true;
    }
    int len=p->size;
    if (!len || word_count(p)>125 || p->order>1) return false;
    uint8_t bytes[250];
    for (int i=0;i<2*word_count(p);i++) bytes[i]=src[i^p->order];
    if (p->type==PT_HEX) {
        const char digits[]="0123456789ABCDEF";
        for (int i=0;i<len;i++) {
            out[2*i]=digits[bytes[i]>>4];
            out[2*i+1]=digits[bytes[i]&15];
        }
        out[2*len]=0;
        return true;
    }
    if (p->type==PT_UTF16) return !(len&1) && utf16_text(bytes,len,out);
    const uint8_t *start=bytes;
    if (p->type==PT_S7) {
        if (bytes[1]>bytes[0] || bytes[1]>len) return false;
        len=bytes[1];
        start+=2;
    }
    int used=0;
    while (used<len && start[used]) {
        if (p->type==PT_ASCII && start[used]>=128) return false;
        used++;
    }
    if (!valid_utf8(start,used)) return false;
    memcpy(out,start,used);
    out[used]=0;
    return true;
}
