#include "modbus.h"
#include <assert.h>
#include <stdio.h>

static void finish(uint8_t *p, int len) {
    uint16_t crc=mb_crc(p,len-2);
    p[len-2]=crc;
    p[len-1]=crc>>8;
}

int main(void) {
    uint8_t r[256]={1,3,0,0,0,10};
    assert(mb_crc(r,6)==0xcdc5);
    assert(mb_response_size(r,6)==25);
    uint8_t a[256]={1,3,20};
    finish(a,25);
    assert(mb_valid(r,a,25,25));
    a[3]^=1;
    assert(!mb_valid(r,a,25,25));
    a[1]=0x83; a[2]=2;
    finish(a,5);
    assert(mb_valid(r,a,5,25));
    a[0]=2; finish(a,5);
    assert(!mb_valid(r,a,5,25));
    r[5]=126;
    assert(!mb_response_size(r,6));
    r[5]=125;
    assert(mb_response_size(r,6)==255);
    r[0]=0;
    assert(!mb_response_size(r,6));
    r[0]=1;
    r[1]=1;
    assert(mb_response_size(r,6)==21);
    r[1]=16; r[5]=2; r[6]=4;
    assert(mb_response_size(r,11)==8);
    assert(!mb_response_size(r,10));
    r[1]=15; r[6]=1;
    assert(mb_response_size(r,8)==8);
    r[1]=5;
    assert(!mb_response_size(r,6));
    r[1]=6;
    assert(mb_response_size(r,6)==8);
    finish(r,8);
    assert(mb_valid(r,r,8,8));
    for (int fc=1;fc<=16;fc++) {
        r[1]=fc;
        assert(mb_policy(r,1,247,false)==0);
        assert(mb_policy(r,1,1,true)==(fc<=4 ? 0 : 1));
        assert(mb_policy(r,2,247,false)==10);
    }
    r[0]=247;
    assert(mb_policy(r,1,246,false)==10);
    assert(mb_policy(r,1,247,false)==0);
    puts("Modbus tests passed");
}
