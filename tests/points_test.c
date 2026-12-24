#include "text_value.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    point_t p={.fc=3,.owner=7,.offset=258,.scale=1,.type=4};
    uint8_t request[12];
    make_request(&p,7,0x1234,request);
    const uint8_t expected[]={0x12,0x34,0,0,0,6,7,3,1,2,0,2};
    assert(!memcmp(request,expected,12));
    uint8_t reply[]={0x12,0x34,0,0,0,7,7,3,4,0x41,0x48,0,0};
    double v=0;
    assert(read_response(&p,request,reply,13,&v)&&v==12.5);
    assert(!read_response(&p,request,reply,12,&v));
    reply[1]++;
    assert(!read_response(&p,request,reply,13,&v));
    const uint8_t orders[][4]={{0x41,0x48,0,0},{0x48,0x41,0,0},{0,0,0x41,0x48},{0,0,0x48,0x41}};
    for (int i=0;i<4;i++) {
        p.order=i;
        assert(decode_point(&p,orders[i],&v)&&v==12.5);
    }
    p.order=0;
    uint8_t nan_data[]={0x7f,0xc0,0,0};
    assert(!decode_point(&p,nan_data,&v));
    uint8_t negative[]={0xff,0xff,0xff,0xfe};
    p.type=3;
    assert(decode_point(&p,negative,&v)&&v==-2);
    p.type=2;
    assert(decode_point(&p,negative,&v)&&v==4294967294.0);
    p.type=1;p.bias=1;p.scale=0.5;
    assert(decode_point(&p,negative+2,&v)&&v==0);
    p.type=0;p.fc=2;p.bias=0;p.scale=1;
    assert(decode_point(&p,negative,&v)&&v==1);
    assert(decode_point(&p,negative+3,&v)&&v==0);
    point_t tags[TAG_LIMIT];
    memset(tags,0,sizeof(tags));
    for (int i=0;i<TAG_LIMIT;i++) {
        tags[i].fc=3;
        tags[i].offset=i;
    }
    int qty;
    assert(block_end(tags,128,0,&qty)==125 && qty==125);
    assert(block_end(tags,128,125,&qty)==128 && qty==3);
    tags[1].owner=1;
    assert(block_end(tags,128,0,&qty)==1);
    tags[1].owner=0;
    tags[1].offset=0;
    tags[1].type=PT_F64;
    assert(block_end(tags,5,0,&qty)==5 && qty==5);
    char text[TEXT_CAPACITY];
    p.fc=3;p.type=PT_UTF8;p.size=5;
    uint8_t sample[]={0x41,0xc3,0xa9,0x42,0x43,0x44};
    assert(decode_text(&p,sample,text)&&!strcmp(text,"A\xc3\xa9" "BC"));
    p.size=2;
    assert(!decode_text(&p,sample,text));
    p.type=PT_ASCII;p.order=1;p.size=3;
    assert(decode_text(&p,(uint8_t*)"BADC",text)&&!strcmp(text,"ABC"));
    p.order=0;p.type=PT_UTF16;p.size=6;
    uint8_t unicode[]={0,65,0xd8,0x3d,0xde,0x00};
    assert(decode_text(&p,unicode,text)&&!strcmp(text,"A\xf0\x9f\x98\x80"));
    p.type=PT_S7;p.size=4;
    uint8_t s7[]={4,3,65,66,67,68};
    assert(decode_text(&p,s7,text)&&!strcmp(text,"ABC"));
    s7[1]=5;
    assert(!decode_text(&p,s7,text));
    p.type=PT_HEX;p.size=250;
    uint8_t bytes[250]={0};
    assert(decode_text(&p,bytes,text)&&strlen(text)==500);
    p.type=PT_U64;
    memset(bytes,255,8);
    assert(decode_text(&p,bytes,text)&&!strcmp(text,"18446744073709551615"));
    p.type=PT_I64;
    assert(decode_text(&p,bytes,text)&&!strcmp(text,"-1"));
    p.type=PT_F64;
    uint8_t dbl[]={0x40,0x29,0,0,0,0,0,0};
    assert(decode_point(&p,dbl,&v)&&v==12.5);
    p.type=PT_BIT;p.size=15;
    assert(decode_point(&p,bytes,&v)&&v==1);
    p.type=PT_BCD32;
    uint8_t bcd[]={0x12,0x34,0x56,0x78};
    assert(decode_point(&p,bcd,&v)&&v==12345678);
    assert(!decode_point(&p,bytes,&v));
    p.type=PT_I8;
    assert(decode_point(&p,bytes,&v)&&v==-1);
    puts("PLC framing, byte orders, types and scaling passed");
}
