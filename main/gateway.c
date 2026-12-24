#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "config/parse.h"
#include "http/status.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "plc/plc.h"
#include "http/http_output.h"
#include "http/firmware.h"
#include "http/auth.h"
#include "esp_app_desc.h"
#include "hardware/indicator.h"
#include "hardware/hardware.h"
#if BOARD_ETH
#include "esp_eth.h"
#endif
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
static atomic_uint wifi_ip, ethernet_ip;

static void update_link(void) {
    unsigned wired=ethernet_ip;
    lan_ip=wired ? wired : wifi_ip;
}
static RTC_NOINIT_ATTR uint32_t provision;
extern const char logo[] asm("_binary_logo_svg_start");
extern const char page[] asm("_binary_index_html_start");

static void events(void *ctx, esp_event_base_t base, int32_t id, void *data) {
#if BOARD_ETH
    if (base==IP_EVENT && id==IP_EVENT_ETH_GOT_IP) {
        ethernet_ip=((ip_event_got_ip_t *)data)->ip_info.ip.addr;
        update_link();
        return;
    }
    if ((base==IP_EVENT && id==IP_EVENT_ETH_LOST_IP) ||
        (base==ETH_EVENT && id==ETHERNET_EVENT_DISCONNECTED)) {
        ethernet_ip=0;
        update_link();
        return;
    }
#endif
    if (config.network.mode == NET_DIRECT) return;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_ip=0;
        update_link();
        retry = true;
        ESP_LOGW(TAG,"STA disconnected, reason %d", ((wifi_event_sta_disconnected_t*)data)->reason);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        wifi_ip=0;
        update_link();
        esp_wifi_disconnect();
        retry = true;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = data;
        wifi_ip=ev->ip_info.ip.addr;
        update_link();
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

extern const char login_page[] asm("_binary_login_html_start");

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
    if (r->method == HTTP_GET) {
        const gateway_status_t state={
            .config=&config, .buses=buses, .hostname=hostname, .hotspot=hotspot,
            .sta=sta, .wifi_ip=wifi_ip, .ethernet_ip=ethernet_ip,
            .scan_revision=scan_revision, .ap_on=ap_on
        };
        return send_status(r,&state);
    }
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
    if (!strcmp(r->uri,"/io")) {
        bool ok=hardware_apply(root);
        cJSON_Delete(root);
        if (!ok) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid or stale I/O request");
        cJSON *reply=cJSON_CreateObject();
        hardware_status(reply);
        return send_json(r,reply);
    }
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
        plc_parse_scan(root,&next) : parse_settings(root,&next);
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
    cfg.max_uri_handlers=13;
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
        {.uri="/io",.method=HTTP_POST,.handler=web},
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
    // Keep network and PLC data when a board revision no longer exposes an RTU bus.
    for (int i=0;i<2;i++) if (serial_hw[i].uart<0) {
        config.ch[i].mode=0;
        for (int j=0;j<config.plc.device_count;j++)
            if (serial_index(config.plc.devices[j].source)==i) config.plc.enabled=0;
    }
    ESP_LOGI(TAG,"Network mode %d, configured %d, port modes %d/%d",
             config.network.mode,config.ssid[0]!=0,config.ch[0].mode,config.ch[1].mode);
    hardware_init(storage);
    wifi_start();
#if BOARD_ETH
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_ETH_GOT_IP,events,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_ETH_LOST_IP,events,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT,ETHERNET_EVENT_DISCONNECTED,events,NULL));
    ethernet_start();
#endif
    for (int i=0;i<2;i++) {
        buses[i].slot=i;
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
        held=BOARD_KEY<0 || gpio_get_level(BOARD_KEY) ? 0 : held+1;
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
        if (wifi_ip || (ethernet_ip && config.network.mode!=NET_DIRECT)) {
            disconnected=now;
            if (!connected) connected=now;
            if (!config.network.keep_ap && ap_on && now-connected>=90000 && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK) ap_on=false;
        } else {
            connected=0;
            if (!ap_on && now-disconnected>=20000 && esp_wifi_set_mode(WIFI_MODE_APSTA)==ESP_OK) {
                ap_on=true;
                ESP_LOGI(TAG,"Fallback %s http://192.168.4.1/",hotspot);
            }
        }
        if (!wifi_ip && retry && !scanning && now>=attempt) {
            retry=false;
            if (esp_wifi_connect()!=ESP_OK) retry=true;
            attempt=now+6000;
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
