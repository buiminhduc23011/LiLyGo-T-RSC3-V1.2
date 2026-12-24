#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { NET_DHCP, NET_STATIC, NET_DIRECT };
typedef struct {
    int mode, keep_ap;
    char address[16], mask[16], gateway[16], dns[16], backup[16];
} network_t;

// Strict dotted decimal in host order. Reject octal and shorthand.
static inline bool ipv4(const char *s, uint32_t *out) {
    uint32_t value=0;
    for (int i=0;i<4;i++) {
        if (*s<'0' || *s>'9') return false;
        if (*s=='0' && s[1]>='0' && s[1]<='9') return false;
        unsigned byte=0;
        while (*s>='0' && *s<='9') {
            byte=byte*10+(*s++-'0');
            if (byte>255) return false;
        }
        value=(value<<8)|byte;
        if (*s++ != (i==3 ? 0 : '.')) return false;
    }
    *out=value;
    return true;
}

static inline bool unicast_ip(uint32_t ip) {
    return (ip>>24)>0 && (ip>>24)!=127 && (ip>>24)<224;
}

static inline bool valid_network(const network_t *n, bool has_ssid) {
    if (n->mode<NET_DHCP || n->mode>NET_DIRECT || n->keep_ap<0 || n->keep_ap>1 ||
        n->address[15] || n->mask[15] || n->gateway[15] || n->dns[15] || n->backup[15]) return false;
    if (n->mode!=NET_STATIC) return true;
    uint32_t ip,mask,gw,dns;
    if (!has_ssid || !ipv4(n->address,&ip) || !unicast_ip(ip) || !ipv4(n->mask,&mask)) return false;
    uint32_t host=~mask;
    if (!mask || host<3 || (host & (host+1)) || !(ip&host) || (ip&host)==host) return false;
    // Keep the recovery AP reachable even during AP+STA provisioning.
    if ((ip&mask)==(0xc0a80401u&mask) || (ip>>8)==0xc0a804u) return false;
    if (n->gateway[0] && (!ipv4(n->gateway,&gw) || !unicast_ip(gw) || ip==gw ||
        (ip&mask)!=(gw&mask) || !(gw&host) || (gw&host)==host)) return false;
    if (n->dns[0] && (!ipv4(n->dns,&dns) || !unicast_ip(dns))) return false;
    if (n->backup[0] && (!n->dns[0] || !ipv4(n->backup,&dns) || !unicast_ip(dns))) return false;
    return true;
}
