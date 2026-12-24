#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_chip_info.h"
#include "esp_clk_tree.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "plc.h"
#include "http_output.h"
#include "firmware.h"
#include "esp_app_desc.h"
#include "indicator.h"
#include "secrets.h"

#define TAG "RSC3"
#define NOW (esp_timer_get_time()/1000)
static config_t config = {.plc=PLC_DEFAULTS,.ch={PORT_DEFAULTS(4001),PORT_DEFAULTS(4002)}};
static uint32_t scan_revision;
static config_t next; // Reuse boot scratch space in the serialized save handler.
static bridge_t buses[2];
static nvs_handle_t storage;
static const char hotspot[] = "DBI.Gateway";
static char hostname[32];
static atomic_bool retry, restarting, ap_on, scanning, firmware_ready;
static esp_netif_t *sta;
static unsigned direct_ip;
static RTC_NOINIT_ATTR uint32_t provision;
extern const char logo[] asm("_binary_logo_svg_start");
extern const char page[] asm("_binary_index_html_start");

static void events(void *ctx, esp_event_base_t base, int32_t id, void *data) {
    if (config.network.mode == NET_DIRECT) return;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        lan_ip = 0;
        retry = true;
        ESP_LOGW(TAG,"STA disconnected, reason %d", ((wifi_event_sta_disconnected_t*)data)->reason);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        lan_ip = 0;
        esp_wifi_disconnect();
        retry = true;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = data;
        lan_ip = ev->ip_info.ip.addr;
        retry = false;
        ESP_LOGI(TAG,"LAN http://" IPSTR "/", IP2STR(&ev->ip_info.ip));
    }
}

static void wifi_start(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    sta = esp_netif_create_default_wifi_sta();
    esp_netif_t *ap_if = esp_netif_create_default_wifi_ap();
    const network_t *n = &config.network;
    if (n->mode == NET_STATIC) {
        esp_netif_ip_info_t ip = {0};
        ip.ip.addr = inet_addr(n->address);
        ip.netmask.addr = inet_addr(n->mask);
        if (n->gateway[0]) ip.gw.addr = inet_addr(n->gateway);
        ESP_ERROR_CHECK(esp_netif_dhcpc_stop(sta));
        ESP_ERROR_CHECK(esp_netif_set_ip_info(sta,&ip));
        const char *servers[] = {n->dns,n->backup};
        for (int i=0;i<2;i++) {
            if (!servers[i][0]) continue;
            esp_netif_dns_info_t dns = {0};
            dns.ip.type = ESP_IPADDR_TYPE_V4;
            dns.ip.u_addr.ip4.addr = inet_addr(servers[i]);
            ESP_ERROR_CHECK(esp_netif_set_dns_info(sta,i ? ESP_NETIF_DNS_BACKUP : ESP_NETIF_DNS_MAIN,&dns));
        }
    }
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, events, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, events, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, events, NULL));
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    snprintf(hostname, sizeof(hostname), "RSC3-%02X%02X%02X", mac[3],mac[4],mac[5]);
    esp_netif_set_hostname(sta, hostname);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    wifi_config_t ap = {.ap={.password=AP_PASS, .authmode=WIFI_AUTH_WPA2_PSK, .max_connection=3, .channel=6}};
    strcpy((char *)ap.ap.ssid, hotspot);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&ap));
    ap_on = n->mode==NET_DIRECT || n->keep_ap || !config.ssid[0] || provision == 0x52534333;
    provision = 0;
    if (config.ssid[0] && n->mode!=NET_DIRECT) {
        wifi_config_t net = {0};
        memcpy(net.sta.ssid, config.ssid, sizeof(net.sta.ssid));
        strcpy((char *)net.sta.password, config.password);
        net.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        net.sta.pmf_cfg.capable = true;
        net.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&net));
        if (!ap_on) ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    if (n->mode==NET_DIRECT) {
        esp_netif_ip_info_t ip;
        ESP_ERROR_CHECK(esp_netif_get_ip_info(ap_if,&ip));
        direct_ip=ip.ip.addr;
    } else if (config.ssid[0]) retry = true;
    if (ap_on) ESP_LOGI(TAG,"Setup %s http://192.168.4.1/",hotspot);
}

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

static bool parse(cJSON *root, config_t *next) {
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
    } else if (strcmp(config.ssid,ssid)) return false;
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
        if (!valid_port(s)) return false;
    }
    return next->ch[0].port != next->ch[1].port &&
        plc_parse(cJSON_GetObjectItemCaseSensitive(root,"plc"),next);
}

static esp_err_t send_json(httpd_req_t *r, cJSON *root) {
    char *out=cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!out) return httpd_resp_send_500(r);
    httpd_resp_set_type(r,"application/json");
    esp_err_t result=httpd_resp_sendstr(r,out);
    free(out);
    return result;
}

// Limit heap use and avoid returning arbitrary SSID bytes as malformed JSON.
static esp_err_t scan_networks(httpd_req_t *r) {
    uint16_t count=16;
    wifi_ap_record_t *records=calloc(count,sizeof(*records));
    if (!records) return httpd_resp_send_500(r);
    scanning=true;
    esp_err_t err=esp_wifi_scan_start(NULL,true);
    if (err==ESP_OK) {
        err=esp_wifi_scan_get_ap_records(&count,records);
        if (err!=ESP_OK) esp_wifi_clear_ap_list();
    }
    scanning=false;
    if (err!=ESP_OK) {
        free(records);
        httpd_resp_set_status(r,"503 Service Unavailable");
        return httpd_resp_sendstr(r,"Scan busy");
    }
    cJSON *list=cJSON_CreateArray();
    for (int i=0;i<count;i++) {
        wifi_ap_record_t *ap=&records[i];
        if (!ap->ssid[0]) continue;
        cJSON *item=cJSON_CreateObject();
        if (!item) break;
        cJSON_AddItemToArray(list,item);
        char hex[65]={0};
        for (int j=0;j<32 && ap->ssid[j];j++) snprintf(hex+2*j,3,"%02x",ap->ssid[j]);
        cJSON_AddStringToObject(item,"hex",hex);
        cJSON_AddNumberToObject(item,"rssi",ap->rssi);
        cJSON_AddNumberToObject(item,"channel",ap->primary);
        cJSON_AddBoolToObject(item,"supported",ap->authmode==WIFI_AUTH_WPA2_PSK ||
            ap->authmode==WIFI_AUTH_WPA_WPA2_PSK || ap->authmode==WIFI_AUTH_WPA3_PSK ||
            ap->authmode==WIFI_AUTH_WPA2_WPA3_PSK);
    }
    free(records);
    return send_json(r,list);
}

// ESP32-C3 has one core. Sample independently of the browser and number of sessions.
static atomic_int cpu_tenths = -1;

static void sample_cpu(void) {
    static int64_t previous;
    static uint64_t last_idle;
    int64_t now=esp_timer_get_time();
    if (previous && now-previous<3000000) return;
    uint64_t idle=ulTaskGetIdleRunTimeCounter();
    if (previous) {
        uint64_t elapsed=now-previous;
        uint64_t rest=idle-last_idle;
        uint64_t busy=rest>=elapsed ? 0 : elapsed-rest;
        cpu_tenths=(int)((busy*1000+elapsed/2)/elapsed);
    }
    previous=now;
    last_idle=idle;
}

static esp_err_t status(httpd_req_t *r) {
    cJSON *root=cJSON_CreateObject();
    esp_ip4_addr_t ip={.addr=lan_ip};
    char str[16];
    snprintf(str,sizeof(str),IPSTR,IP2STR(&ip));
    cJSON_AddStringToObject(root,"ip",ip.addr ? str : "");
    cJSON_AddNumberToObject(root,"heap",esp_get_free_heap_size());
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    cJSON_AddStringToObject(root,"cpuModel","ESP32-C3");
    cJSON_AddNumberToObject(root,"cpuCores",chip.cores);
    uint32_t hz;
    if (esp_clk_tree_src_get_freq_hz(SOC_MOD_CLK_CPU,ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED,&hz)==ESP_OK)
        cJSON_AddNumberToObject(root,"cpuMHz",hz/1000000);
    int load=cpu_tenths;
    if (load>=0) cJSON_AddNumberToObject(root,"cpuLoad",load/10.0);
    else cJSON_AddNullToObject(root,"cpuLoad");
    cJSON_AddNumberToObject(root,"scanRevision",scan_revision);
    cJSON_AddItemToObject(root,"firmware",firmware_status());
    cJSON_AddItemToObject(root,"httpOutput",http_output_status());
    cJSON_AddItemToObject(root,"reading",plc_status());
    cJSON_AddStringToObject(root,"ssid",config.ssid);
    cJSON_AddStringToObject(root,"hostname",hostname);
    cJSON_AddStringToObject(root,"device",hotspot);
    cJSON_AddBoolToObject(root,"ap",ap_on);
    network_t *n=&config.network;
    cJSON *net=cJSON_AddObjectToObject(root,"network");
    cJSON_AddNumberToObject(net,"mode",n->mode);
    cJSON_AddNumberToObject(net,"keepAp",n->keep_ap);
    cJSON_AddStringToObject(net,"address",n->address);
    cJSON_AddStringToObject(net,"mask",n->mask);
    cJSON_AddStringToObject(net,"gateway",n->gateway);
    cJSON_AddStringToObject(net,"dns",n->dns);
    cJSON_AddStringToObject(net,"backup",n->backup);
    esp_netif_ip_info_t actual;
    if (ip.addr && esp_netif_get_ip_info(sta,&actual)==ESP_OK) {
        snprintf(str,sizeof(str),IPSTR,IP2STR(&actual.netmask));
        cJSON_AddStringToObject(root,"mask",str);
        snprintf(str,sizeof(str),IPSTR,IP2STR(&actual.gw));
        cJSON_AddStringToObject(root,"gateway",str);
    }
    wifi_ap_record_t info;
    if (ip.addr && esp_wifi_sta_get_ap_info(&info)==ESP_OK) {
        cJSON_AddNumberToObject(root,"rssi",info.rssi);
        cJSON_AddNumberToObject(root,"channel",info.primary);
    }
    uint8_t mac[6];
    if (esp_wifi_get_mac(WIFI_IF_STA,mac)==ESP_OK) {
        char addr[18];
        snprintf(addr,sizeof(addr),MACSTR,MAC2STR(mac));
        cJSON_AddStringToObject(root,"mac",addr);
    }
    cJSON_AddNumberToObject(root,"uptime",NOW/1000);
    cJSON *ports=cJSON_AddArrayToObject(root,"ports");
    for (int i=0;i<2;i++) {
        bridge_t *b=&buses[i];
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
    cJSON_AddItemToObject(root,"plc",plc_settings(&config.plc));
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
    for (int i=0;i<config.plc.count;i++) {
        const point_t *p=config.plc.points+i;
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

extern const char login_page[] asm("_binary_login_html_start");
bool authenticated(httpd_req_t *req);
esp_err_t session_request(httpd_req_t *req);

static esp_err_t web(httpd_req_t *r) {
    char auth[96];
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    httpd_resp_set_hdr(r,"X-Frame-Options","DENY");
    if (!strcmp(r->uri,"/logo.svg")) {
        httpd_resp_set_type(r,"image/svg+xml");
        return httpd_resp_sendstr(r,logo);
    }
    if (!strcmp(r->uri,"/api/data")) {
        if (httpd_req_get_hdr_value_str(r,"X-API-Key",auth,sizeof(auth))!=ESP_OK ||
            !http_api_allowed(auth))
            return httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"API disabled or invalid key");
        cJSON *data=plc_api_data();
        if (data) return send_json(r,data);
        httpd_resp_set_status(r,"503 Service Unavailable");
        httpd_resp_set_type(r,"application/json");
        return httpd_resp_sendstr(r,"{\"error\":\"No completed scan\"}");
    }
    if (!strcmp(r->uri,"/feed")) {
        if (!config.plc.enabled || !config.plc.token[0] ||
            httpd_req_get_hdr_value_str(r,"X-DBI-Feed",auth,sizeof(auth))!=ESP_OK ||
            strcmp(config.plc.token,auth))
            return httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"Feed disabled or invalid token");
        return send_json(r,plc_feed());
    }
    bool signed_in=authenticated(r);
    if (!strcmp(r->uri,"/")) {
        if (firmware_ready && !restarting)
            httpd_resp_set_hdr(r,"X-Gateway-Version",esp_app_get_description()->version);
        httpd_resp_set_type(r,"text/html; charset=utf-8");
        return httpd_resp_sendstr(r,signed_in ? page : login_page);
    }
    if (!signed_in) {
        httpd_resp_set_status(r,"401 Unauthorized");
        httpd_resp_sendstr(r,"Login required");
        return r->method==HTTP_POST ? ESP_FAIL : ESP_OK;
    }
    if (r->method == HTTP_GET) return status(r);
    static char body[18432]; // Serialized by the HTTP server task.
    if (restarting || !r->content_len ||
        httpd_req_get_hdr_value_str(r,"X-RSC3",auth,sizeof(auth))!=ESP_OK || strcmp(auth,"1"))
        return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid request");
    if (!strcmp(r->uri,"/firmware")) {
        if (!firmware_ready || httpd_req_get_hdr_value_str(r,"Content-Type",auth,sizeof(auth))!=ESP_OK ||
            strcmp(auth,"application/octet-stream")) {
            httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"not_ready");
            return ESP_FAIL;
        }
        const char *error=firmware_install(r,body,sizeof(body));
        if (error) {
            httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,error);
            return ESP_FAIL;
        }
        restarting=true;
        return httpd_resp_sendstr(r,"REBOOT");
    }
    if (r->content_len>=sizeof(body))
        return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Request too large");
    int n=0;
    while (n<r->content_len) {
        int got=httpd_req_recv(r,body+n,r->content_len-n);
        if (got<=0) return ESP_FAIL;
        n+=got;
    }
    if (!strcmp(r->uri,"/scan")) return scan_networks(r);
    body[n]=0;
    cJSON *root=cJSON_ParseWithOpts(body,NULL,true);
    if (!strcmp(r->uri,"/http-output")) {
        bool saved=http_output_save(root,storage);
        cJSON_Delete(root);
        if (!saved) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Cannot apply HTTP settings");
        return send_json(r,http_output_status());
    }
    next=config;
    bool scan_only=!strcmp(r->uri,"/modbus");
    bool valid=scan_only ?
        cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root,"revision"))==scan_revision &&
        plc_parse_scan(root,&next) : parse(root,&next);
    cJSON_Delete(root);
    if (!valid) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid settings");
    if (scan_only && !memcmp(&config.plc,&next.plc,sizeof(plc_t)))
        return httpd_resp_sendstr(r,"UNCHANGED");
    if (nvs_set_blob(storage,"config",&next,sizeof(next))!=ESP_OK || nvs_commit(storage)!=ESP_OK)
        return httpd_resp_send_500(r);
    if (scan_only) {
        if (!plc_apply(&config.plc,&next.plc)) {
            // Keep the previous map on reboot if a busy transaction prevented the swap.
            if (nvs_set_blob(storage,"config",&config,sizeof(config))!=ESP_OK || nvs_commit(storage)!=ESP_OK)
                ESP_LOGE(TAG,"Could not restore scanner settings");
            return httpd_resp_send_500(r);
        }
        scan_revision++;
        return httpd_resp_sendstr(r,"APPLIED");
    }
    // The scanner can also swap the JSON identity, group and format in place.
    if (!memcmp(&config,&next,offsetof(config_t,plc)) &&
        !memcmp((const char *)&config.plc+offsetof(plc_t,mqtt),
                (const char *)&next.plc+offsetof(plc_t,mqtt),offsetof(plc_t,format)-offsetof(plc_t,mqtt)) &&
        !memcmp((const char *)&config.plc+offsetof(plc_t,broker),
                (const char *)&next.plc+offsetof(plc_t,broker),offsetof(plc_t,points)-offsetof(plc_t,broker)) &&
        (!config.plc.mqtt || config.plc.enabled==next.plc.enabled) &&
        plc_apply(&config.plc,&next.plc)) {
        scan_revision++;
        return httpd_resp_sendstr(r,"APPLIED");
    }
    if (ap_on || memcmp(&config.network,&next.network,sizeof(config.network)) || strcmp(next.ssid,config.ssid) || strcmp(next.password,config.password))
        provision=0x52534333;
    restarting=true;
    return httpd_resp_sendstr(r,"OK");
}

// Verify that the login page is public and the status API is protected.
static bool check_http(bool login) {
    int fd=socket(AF_INET,SOCK_STREAM,0);
    if (fd<0) return false;
    struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(80),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    struct timeval timeout={.tv_sec=2};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    const char *request=login ?
        "GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n" :
        "GET /status HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n";
    char data[1200];
    int used=0;
    bool ok=false;
    if (!connect(fd,(struct sockaddr *)&local,sizeof(local)) &&
        send(fd,request,strlen(request),0)==strlen(request)) {
        while (used<sizeof(data)-1) {
            int k=recv(fd,data+used,sizeof(data)-used-1,0);
            if (k<=0) break;
            used+=k;
            data[used]=0;
            ok=login ? (strstr(data,"200 OK") && strstr(data,"DBI.Gateway")) :
                       (strstr(data,"401 Unauthorized") && strstr(data,"Login required"));
            if (ok) break;
        }
    }
    close(fd);
    return ok;
}

static void web_start(void) {
    httpd_handle_t server;
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();
    cfg.stack_size=12288;
    cfg.lru_purge_enable=true;
    cfg.max_open_sockets=5;
    cfg.max_uri_handlers=12;
    ESP_ERROR_CHECK(httpd_start(&server,&cfg));
    httpd_uri_t endpoints[]={
        {.uri="/",.method=HTTP_GET,.handler=web},
        {.uri="/logo.svg",.method=HTTP_GET,.handler=web},
        {.uri="/api/data",.method=HTTP_GET,.handler=web},
        {.uri="/http-output",.method=HTTP_POST,.handler=web},
        {.uri="/feed",.method=HTTP_GET,.handler=web},
        {.uri="/status",.method=HTTP_GET,.handler=web},
        {.uri="/login",.method=HTTP_POST,.handler=session_request},
        {.uri="/logout",.method=HTTP_POST,.handler=session_request},
        {.uri="/scan",.method=HTTP_POST,.handler=web},
        {.uri="/firmware",.method=HTTP_POST,.handler=web},
        {.uri="/modbus",.method=HTTP_POST,.handler=web},
        {.uri="/save",.method=HTTP_POST,.handler=web}
    };
    for (size_t i=0;i<sizeof(endpoints)/sizeof(endpoints[0]);i++) ESP_ERROR_CHECK(httpd_register_uri_handler(server,&endpoints[i]));
    ESP_LOGI(TAG,"HTTP ready, HTML %u bytes, SVG %u bytes",(unsigned)strlen(page),(unsigned)strlen(logo));
    bool locked=check_http(false), login_ok=check_http(true);
    firmware_ready=firmware_confirm(locked && login_ok);
    ESP_LOGI(TAG,"HTTP self-test: status protected %s, login page %s",
             locked ? "OK":"FAIL",login_ok ? "OK":"FAIL");
}

void app_main(void) {
    indicator_init();
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("rsc3",NVS_READWRITE,&storage));
    size_t size=sizeof(config);
    uint8_t *stored=(uint8_t *)&next;
    if (nvs_get_blob(storage,"config",stored,&size)==ESP_OK &&
        (!decode_config(&config,stored,size) || !plc_valid(&config))) {
        ESP_LOGW(TAG,"Invalid stored configuration, using defaults");
        static const config_t defaults={.plc=PLC_DEFAULTS,.ch={PORT_DEFAULTS(4001),PORT_DEFAULTS(4002)}};
        config=defaults;
    }
    ESP_LOGI(TAG,"Network mode %d, configured %d, port modes %d/%d",
             config.network.mode,config.ssid[0]!=0,config.ch[0].mode,config.ch[1].mode);
    wifi_start();
    for (int i=0;i<2;i++) {
        buses[i].id=i;
        buses[i].direct_ip=direct_ip;
        buses[i].cfg=config.ch[i];
        start_bridge(&buses[i]);
    }
    http_output_init(storage);
    plc_start(&config.plc,buses);
    sample_cpu();
    web_start();
    int64_t disconnected=NOW, connected=0, attempt=0;
    unsigned held=0, last=0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(50));
        if (restarting) {
            vTaskDelay(pdMS_TO_TICKS(900));
            esp_restart();
        }
        sample_cpu();
        int64_t now=NOW;
        held=gpio_get_level(2) ? 0 : held+1;
        if (held>=120) {
            static config_t reset;
            reset=config;
            memset(&reset.network,0,sizeof(reset.network));
            memset(reset.ssid,0,sizeof(reset.ssid));
            memset(reset.password,0,sizeof(reset.password));
            ESP_ERROR_CHECK(nvs_set_blob(storage,"config",&reset,sizeof(reset)));
            ESP_ERROR_CHECK(nvs_commit(storage));
            esp_restart();
        }
        if (lan_ip) {
            disconnected=now;
            if (!connected) connected=now;
            if (!config.network.keep_ap && ap_on && now-connected>=90000 && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK) ap_on=false;
        } else {
            connected=0;
            if (!ap_on && now-disconnected>=20000 && esp_wifi_set_mode(WIFI_MODE_APSTA)==ESP_OK) {
                ap_on=true;
                ESP_LOGI(TAG,"Fallback %s http://192.168.4.1/",hotspot);
            }
            if (retry && !scanning && now>=attempt) {
                retry=false;
                if (esp_wifi_connect()!=ESP_OK) retry=true;
                attempt=now+6000;
            }
        }
        unsigned count=buses[0].rx+buses[1].rx+buses[0].tx+buses[1].tx;
        int phase=now/50%60;
        if (held>10) light(55,0,0);
        else if (count!=last) light(35,0,50);
        else if (lan_ip) light(0,20,4);
        else if (ap_on) light(0,4,6+abs(phase-30));
        else light(phase%12<6 ? 30 : 0,7,0);
        last=count;
    }
}
