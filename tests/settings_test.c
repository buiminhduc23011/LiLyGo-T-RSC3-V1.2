#include "settings.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    legacy_config_t old={"Plant","password",{{1,4001,19200,1,2},{2,502,9600,0,1}}};
    config_t c;
    assert(sizeof(old)==140);
    assert(sizeof(point_t)==40 && offsetof(point_t,offset)==30);
    config_t v1={.ch={PORT_DEFAULTS(4001),PORT_DEFAULTS(4002)},.plc=PLC_DEFAULTS};
    v1.plc.count=16;
    v1.plc.points[15].offset=65500;
    v1.plc.points[15].size=255;
    assert(decode_config(&c,&v1,offsetof(config_t,plc.points)+16*40));
    assert(c.plc.count==16 && c.plc.points[15].offset==65500 && !c.plc.points[15].size);
    assert(offsetof(config_t,plc)==276);
    config_t prior={.ch={PORT_DEFAULTS(4001),PORT_DEFAULTS(4002)}};
    prior.network.mode=NET_DIRECT;
    assert(decode_config(&c,&prior,276));
    assert(c.network.mode==NET_DIRECT && !c.plc.source && c.plc.port==502);
    c.ch[1].mode=3;
    assert(valid_port(&c.ch[1]));
    c.ch[1].bits=7;
    assert(!valid_port(&c.ch[1]));
    assert(decode_config(&c,&old,sizeof(old)));
    assert(!strcmp(c.ssid,"Plant") && !strcmp(c.password,"password"));
    assert(c.ch[0].parity==1 && c.ch[0].stop==2 && c.ch[0].baud==19200);
    assert(c.ch[1].mode==2 && c.ch[1].port==502 && c.ch[1].last==247);
    assert(c.network.mode==NET_DHCP && c.ch[0].idle==120 && c.ch[1].response==1000);
    assert(!decode_config(&c,&old,sizeof(old)-1));
    c.ch[0].bits=7;
    assert(valid_port(&c.ch[0]));
    c.ch[1].bits=7;
    assert(!valid_port(&c.ch[1]));
    c.ch[1].bits=8;
    c.ch[0].idle=9;
    assert(!valid_port(&c.ch[0]));
    c.ch[0].idle=3600;
    c.ch[1].response=5001;
    assert(!valid_port(&c.ch[1]));
    c.ch[1].response=100;
    c.ch[1].first=2;
    c.ch[1].last=1;
    assert(!valid_port(&c.ch[1]));
    c.ch[1].last=30;
    network_t n={NET_STATIC,1,"192.168.1.201","255.255.255.0","192.168.1.1","1.1.1.1","8.8.8.8"};
    assert(valid_network(&n,true));
    assert(!valid_network(&n,false));
    c.network=n;
    config_t copy;
    assert(decode_config(&copy,&c,sizeof(c)));
    assert(copy.ch[0].idle==3600 && !strcmp(copy.network.backup,"8.8.8.8"));
    c.ch[0].port=502;
    assert(!decode_config(&copy,&c,sizeof(c)));
    const char *bad[]={"","192.168.1.0","192.168.1.255","192.168.1.1","192.168.4.5","1.2.3",
        "127.0.0.1","224.0.0.1","1.2.3.04","10.0.0.256","1.2.3.4.","192.168.1.012"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++) {
        network_t tmp=n;
        strcpy(tmp.address,bad[i]);
        assert(!valid_network(&tmp,true));
    }
    strcpy(n.gateway,"192.168.2.1");
    assert(!valid_network(&n,true));
    n.gateway[0]=0;
    n.dns[0]=0;
    assert(!valid_network(&n,true));
    n.backup[0]=0;
    assert(valid_network(&n,true));
    strcpy(n.mask,"255.0.255.0");
    assert(!valid_network(&n,true));
    strcpy(n.mask,"255.255.0.0");
    assert(!valid_network(&n,true));
    strcpy(n.mask,"255.255.255.252");
    assert(valid_network(&n,true));
    n.mode=NET_DIRECT;
    assert(valid_network(&n,false));
    puts("Settings, IPv4 and legacy migration tests passed");
}
