#include "parse.h"
#include "hardware/hardware.h"
#include "plc/plc.h"

static bool number(cJSON *obj, const char *name, int *out, bool optional) {
    cJSON *v = cJSON_GetObjectItemCaseSensitive(obj,name);
    if (!v && optional) return true;
    if (!cJSON_IsNumber(v) || v->valuedouble != v->valueint) return false;
    *out = v->valueint;
    return true;
}

static bool read_ip(cJSON *obj, const char *key, char out[16]) {
    const char *s=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,key));
    if (!s || strlen(s)>15) return false;
    strcpy(out,s);
    return true;
}

bool parse_settings(cJSON *root, config_t *next) {
    if (!cJSON_IsObject(root)) return false;
    char *ssid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root,"ssid"));
    char *pass = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root,"password"));
    if (!ssid || !pass || strlen(ssid)>32 || strlen(pass)>63) return false;
    if (!ssid[0]) {
        memset(next->password,0,sizeof(next->password));
    } else if (pass[0]) {
        if (strlen(pass)<8) return false;
        memset(next->password,0,sizeof(next->password));
        strcpy(next->password,pass);
    } else if (strcmp(next->ssid,ssid)) return false;
    strcpy(next->ssid,ssid);
    cJSON *net=cJSON_GetObjectItemCaseSensitive(root,"network");
    network_t *n=&next->network;
    if (net) {
        memset(n,0,sizeof(*n));
        if (!number(net,"mode",&n->mode,false) || !number(net,"keepAp",&n->keep_ap,false)) return false;
        if (n->mode==NET_STATIC && (!read_ip(net,"address",n->address) ||
            !read_ip(net,"mask",n->mask) || !read_ip(net,"gateway",n->gateway) ||
            !read_ip(net,"dns",n->dns) || !read_ip(net,"backup",n->backup))) return false;
    } else if (!ssid[0]) memset(n,0,sizeof(*n));
    if (!valid_network(n,ssid[0]!=0)) return false;
    cJSON *ports = cJSON_GetObjectItemCaseSensitive(root,"ports");
    if (!cJSON_IsArray(ports) || cJSON_GetArraySize(ports)!=2) return false;
    for (int i=0;i<2;i++) {
        settings_t *s=&next->ch[i];
        cJSON *p=cJSON_GetArrayItem(ports,i);
        if (!number(p,"mode",&s->mode,false)) return false;
        if (!number(p,"port",&s->port,false)) return false;
        if (!number(p,"baud",&s->baud,false)) return false;
        if (!number(p,"parity",&s->parity,false)) return false;
        if (!number(p,"stop",&s->stop,false)) return false;
        if (!number(p,"bits",&s->bits,true)) return false;
        if (!number(p,"idle",&s->idle,true)) return false;
        if (!number(p,"response",&s->response,true)) return false;
        if (!number(p,"readonly",&s->readonly,true)) return false;
        if (!number(p,"first",&s->first,true)) return false;
        if (!number(p,"last",&s->last,true)) return false;
        if (!valid_port(s) || (serial_hw[i].uart<0 && s->mode)) return false;
    }
    // Keep both legacy NVS slots, but never reserve the absent port's TCP number.
    if (next->ch[0].port==next->ch[1].port) {
        int absent=serial_hw[0].uart<0 ? 0 : serial_hw[1].uart<0 ? 1 : -1;
        if (absent<0) return false;
        next->ch[absent].port=next->ch[0].port==4001 ? 4002 : 4001;
    }
    return plc_parse(cJSON_GetObjectItemCaseSensitive(root,"plc"),next);
}
