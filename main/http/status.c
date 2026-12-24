#include "status.h"
#include "firmware.h"
#include "http_output.h"
#include "hardware/hardware.h"
#include "plc/plc.h"
#include "esp_chip_info.h"
#include "esp_clk_tree.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"

// Sample independently of the browser and number of sessions.
static atomic_int cpu_tenths = -1;

void sample_cpu(void) {
    static int64_t previous;
    static uint64_t last_idle;
    int64_t now=esp_timer_get_time();
    if (previous && now-previous<3000000) return;
    uint64_t idle=0;
    for (int core=0;core<configNUMBER_OF_CORES;core++) idle+=ulTaskGetIdleRunTimeCounterForCore(core);
    if (previous) {
        uint64_t elapsed=(now-previous)*configNUMBER_OF_CORES;
        uint64_t rest=idle-last_idle;
        uint64_t busy=rest>=elapsed ? 0 : elapsed-rest;
        cpu_tenths=(int)((busy*1000+elapsed/2)/elapsed);
    }
    previous=now;
    last_idle=idle;
}

esp_err_t send_status(httpd_req_t *r, const gateway_status_t *state) {
    const config_t *config=state->config;
    cJSON *root=cJSON_CreateObject();
    hardware_status(root);
    esp_ip4_addr_t eth={.addr=state->ethernet_ip},wifi={.addr=state->wifi_ip};
    esp_ip4_addr_t ip=eth.addr ? eth : wifi;
    char str[16];
    snprintf(str,sizeof(str),IPSTR,IP2STR(&eth));
    cJSON_AddStringToObject(root,"ethernetIp",eth.addr ? str : "");
    snprintf(str,sizeof(str),IPSTR,IP2STR(&wifi));
    cJSON_AddStringToObject(root,"wifiIp",wifi.addr ? str : "");
    snprintf(str,sizeof(str),IPSTR,IP2STR(&ip));
    cJSON_AddStringToObject(root,"ip",ip.addr ? str : "");
    cJSON_AddNumberToObject(root,"heap",esp_get_free_heap_size());
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    cJSON_AddStringToObject(root,"cpuModel",BOARD_CPU);
    cJSON_AddNumberToObject(root,"cpuCores",chip.cores);
    uint32_t hz;
    if (esp_clk_tree_src_get_freq_hz(SOC_MOD_CLK_CPU,ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED,&hz)==ESP_OK)
        cJSON_AddNumberToObject(root,"cpuMHz",hz/1000000);
    int load=cpu_tenths;
    if (load>=0) cJSON_AddNumberToObject(root,"cpuLoad",load/10.0);
    else cJSON_AddNullToObject(root,"cpuLoad");
    cJSON_AddNumberToObject(root,"scanRevision",state->scan_revision);
    cJSON_AddItemToObject(root,"firmware",firmware_status());
    cJSON_AddItemToObject(root,"httpOutput",http_output_status());
    cJSON_AddItemToObject(root,"reading",plc_status());
    cJSON_AddStringToObject(root,"ssid",config->ssid);
    cJSON_AddStringToObject(root,"hostname",state->hostname);
    cJSON_AddStringToObject(root,"device",state->hotspot);
    cJSON_AddBoolToObject(root,"ap",state->ap_on);
    const network_t *n=&config->network;
    cJSON *net=cJSON_AddObjectToObject(root,"network");
    cJSON_AddNumberToObject(net,"mode",n->mode);
    cJSON_AddNumberToObject(net,"keepAp",n->keep_ap);
    cJSON_AddStringToObject(net,"address",n->address);
    cJSON_AddStringToObject(net,"mask",n->mask);
    cJSON_AddStringToObject(net,"gateway",n->gateway);
    cJSON_AddStringToObject(net,"dns",n->dns);
    cJSON_AddStringToObject(net,"backup",n->backup);
    esp_netif_ip_info_t actual;
    if (ip.addr && esp_netif_get_ip_info(eth.addr ? wired_netif : state->sta,&actual)==ESP_OK) {
        snprintf(str,sizeof(str),IPSTR,IP2STR(&actual.netmask));
        cJSON_AddStringToObject(root,"mask",str);
        snprintf(str,sizeof(str),IPSTR,IP2STR(&actual.gw));
        cJSON_AddStringToObject(root,"gateway",str);
    }
    wifi_ap_record_t info;
    if (wifi.addr && esp_wifi_sta_get_ap_info(&info)==ESP_OK) {
        cJSON_AddNumberToObject(root,"rssi",info.rssi);
        cJSON_AddNumberToObject(root,"channel",info.primary);
    }
    uint8_t mac[6];
    if (esp_wifi_get_mac(WIFI_IF_STA,mac)==ESP_OK) {
        char addr[18];
        snprintf(addr,sizeof(addr),MACSTR,MAC2STR(mac));
        cJSON_AddStringToObject(root,"mac",addr);
    }
    cJSON_AddNumberToObject(root,"uptime",esp_timer_get_time()/1000000);
    cJSON *ports=cJSON_AddArrayToObject(root,"ports");
    for (int i=0;i<2;i++) {
        const bridge_t *b=&state->buses[i];
        cJSON *p=cJSON_CreateObject();
        cJSON_AddItemToArray(ports,p);
        cJSON_AddNumberToObject(p,"mode",b->cfg.mode);
        cJSON_AddNumberToObject(p,"port",b->cfg.port);
        cJSON_AddNumberToObject(p,"baud",b->cfg.baud);
        cJSON_AddNumberToObject(p,"parity",b->cfg.parity);
        cJSON_AddNumberToObject(p,"stop",b->cfg.stop);
        cJSON_AddNumberToObject(p,"rx",b->rx);
        cJSON_AddNumberToObject(p,"tx",b->tx);
        cJSON_AddNumberToObject(p,"errors",b->errors);
        cJSON_AddNumberToObject(p,"bits",b->cfg.bits);
        cJSON_AddNumberToObject(p,"idle",b->cfg.idle);
        cJSON_AddNumberToObject(p,"response",b->cfg.response);
        cJSON_AddNumberToObject(p,"readonly",b->cfg.readonly);
        cJSON_AddNumberToObject(p,"first",b->cfg.first);
        cJSON_AddNumberToObject(p,"last",b->cfg.last);
        cJSON_AddNumberToObject(p,"timeouts",b->timeouts);
        cJSON_AddNumberToObject(p,"rejected",b->rejected);
        esp_ip4_addr_t peer={.addr=b->peer};
        snprintf(str,sizeof(str),IPSTR,IP2STR(&peer));
        cJSON_AddStringToObject(p,"peer",peer.addr ? str : "");
        cJSON_AddBoolToObject(p,"active",peer.addr != 0);
        cJSON_AddBoolToObject(p,"ready",b->ready);
    }
    // Serialize rows in bounded chunks instead of building a 1280-node JSON tree.
    cJSON_AddItemToObject(root,"plc",plc_settings(&config->plc));
    char *base=cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!base) return httpd_resp_send_500(r);
    size_t len=strlen(base);
    if (len<3 || strcmp(base+len-2,"}}")) {
        free(base);
        return httpd_resp_send_500(r);
    }
    httpd_resp_set_type(r,"application/json");
    esp_err_t rc=httpd_resp_send_chunk(r,base,len-2);
    free(base);
    if (rc!=ESP_OK) return rc;
    char chunk[1450]=",\"points\":[";
    int used=strlen(chunk);
    for (int i=0;i<config->plc.count;i++) {
        const point_t *p=config->plc.points+i;
        if (sizeof(chunk)-used<260) {
            if (httpd_resp_send_chunk(r,chunk,used)!=ESP_OK) return ESP_FAIL;
            used=0;
        }
        // Keys are validated as ASCII identifiers before storage.
        int written=snprintf(chunk+used,sizeof(chunk)-used,
            "%s{\"key\":\"%s\",\"owner\":%u,\"fc\":%u,\"offset\":%u,\"type\":%u,"
            "\"order\":%u,\"scale\":%.9g,\"bias\":%.9g,\"size\":%u}",
            i?",":"",p->key,p->owner,p->fc,p->offset,p->type,p->order,p->scale,p->bias,p->size);
        if (written<0 || written>=sizeof(chunk)-used) return ESP_FAIL;
        used+=written;
    }
    if (httpd_resp_send_chunk(r,chunk,used)!=ESP_OK ||
        httpd_resp_sendstr_chunk(r,"]}}")!=ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(r,NULL,0);
}
