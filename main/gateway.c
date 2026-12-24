#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "bridge.h"
#include "indicator.h"
#include "secrets.h"

#define TAG "RSC3"
#define NOW (esp_timer_get_time()/1000)
typedef struct {
    char ssid[33], password[64];
    settings_t ch[2];
} config_t;

static config_t config = {.ch={{0,4001,9600,0,1},{0,4002,9600,0,1}}};
static bridge_t buses[2];
static nvs_handle_t storage;
static const char hotspot[] = "DBI.Gateway";
static char hostname[32];
static atomic_bool retry, restarting, ap_on;
static RTC_NOINIT_ATTR uint32_t provision;
extern const char logo[] asm("_binary_logo_svg_start");
extern const char page[] asm("_binary_index_html_start");

static void events(void *ctx, esp_event_base_t base, int32_t id, void *data) {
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
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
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
    ap_on = !config.ssid[0] || provision == 0x52534333;
    provision = 0;
    if (config.ssid[0]) {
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
    if (config.ssid[0]) retry = true;
    if (ap_on) ESP_LOGI(TAG,"Setup %s http://192.168.4.1/",hotspot);
}

static bool number(cJSON *obj, const char *name, int *out, int low, int high) {
    cJSON *v = cJSON_GetObjectItemCaseSensitive(obj,name);
    if (!cJSON_IsNumber(v) || v->valuedouble != v->valueint || v->valueint < low || v->valueint > high) return false;
    *out = v->valueint;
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
    cJSON *ports = cJSON_GetObjectItemCaseSensitive(root,"ports");
    if (!cJSON_IsArray(ports) || cJSON_GetArraySize(ports)!=2) return false;
    for (int i=0;i<2;i++) {
        settings_t *s=&next->ch[i];
        cJSON *p=cJSON_GetArrayItem(ports,i);
        if (!number(p,"mode",&s->mode,0,2) || !number(p,"port",&s->port,1,65535) ||
            s->port==80 || !number(p,"baud",&s->baud,1200,115200) ||
            !number(p,"parity",&s->parity,0,2) || !number(p,"stop",&s->stop,1,2)) return false;
        switch (s->baud) {
            case 1200: case 2400: case 4800: case 9600: case 19200:
            case 38400: case 57600: case 115200: break;
            default: return false;
        }
    }
    return next->ch[0].port != next->ch[1].port;
}

static esp_err_t status(httpd_req_t *r) {
    cJSON *root=cJSON_CreateObject();
    esp_ip4_addr_t ip={.addr=lan_ip};
    char str[16];
    snprintf(str,sizeof(str),IPSTR,IP2STR(&ip));
    cJSON_AddStringToObject(root,"ip",ip.addr ? str : "");
    cJSON_AddStringToObject(root,"ssid",config.ssid);
    cJSON_AddStringToObject(root,"device",hotspot);
    cJSON_AddBoolToObject(root,"ap",ap_on);
    wifi_ap_record_t info;
    if (ip.addr && esp_wifi_sta_get_ap_info(&info)==ESP_OK) cJSON_AddNumberToObject(root,"rssi",info.rssi);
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
        cJSON_AddBoolToObject(p,"active",b->active);
        cJSON_AddBoolToObject(p,"ready",b->ready);
    }
    char *out=cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!out) return httpd_resp_send_500(r);
    httpd_resp_set_type(r,"application/json");
    esp_err_t result=httpd_resp_sendstr(r,out);
    free(out);
    return result;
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
    bool signed_in=authenticated(r);
    if (!strcmp(r->uri,"/")) {
        httpd_resp_set_type(r,"text/html; charset=utf-8");
        return httpd_resp_sendstr(r,signed_in ? page : login_page);
    }
    if (!signed_in) {
        httpd_resp_set_status(r,"401 Unauthorized");
        httpd_resp_sendstr(r,"Login required");
        return r->method==HTTP_POST ? ESP_FAIL : ESP_OK;
    }
    if (r->method == HTTP_GET) return status(r);
    char body[1024];
    if (restarting || !r->content_len || r->content_len>=sizeof(body) ||
        httpd_req_get_hdr_value_str(r,"X-RSC3",auth,sizeof(auth))!=ESP_OK || strcmp(auth,"1"))
        return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid request");
    int n=0;
    while (n<r->content_len) {
        int got=httpd_req_recv(r,body+n,r->content_len-n);
        if (got<=0) return ESP_FAIL;
        n+=got;
    }
    body[n]=0;
    cJSON *root=cJSON_ParseWithOpts(body,NULL,true);
    config_t next=config;
    bool valid=parse(root,&next);
    cJSON_Delete(root);
    if (!valid) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid settings");
    if (nvs_set_blob(storage,"config",&next,sizeof(next))!=ESP_OK || nvs_commit(storage)!=ESP_OK)
        return httpd_resp_send_500(r);
    if (ap_on || strcmp(next.ssid,config.ssid) || strcmp(next.password,config.password))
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
    cfg.stack_size=8192;
    cfg.lru_purge_enable=true;
    cfg.max_open_sockets=5;
    ESP_ERROR_CHECK(httpd_start(&server,&cfg));
    httpd_uri_t endpoints[]={
        {.uri="/",.method=HTTP_GET,.handler=web},
        {.uri="/logo.svg",.method=HTTP_GET,.handler=web},
        {.uri="/status",.method=HTTP_GET,.handler=web},
        {.uri="/login",.method=HTTP_POST,.handler=session_request},
        {.uri="/logout",.method=HTTP_POST,.handler=session_request},
        {.uri="/save",.method=HTTP_POST,.handler=web}
    };
    for (size_t i=0;i<sizeof(endpoints)/sizeof(endpoints[0]);i++) ESP_ERROR_CHECK(httpd_register_uri_handler(server,&endpoints[i]));
    ESP_LOGI(TAG,"HTTP ready, HTML %u bytes, SVG %u bytes",(unsigned)strlen(page),(unsigned)strlen(logo));
    if (!config.ssid[0]) {
        bool locked=check_http(false), status_ok=check_http(true);
        ESP_LOGI(TAG,"HTTP self-test: status protected %s, login page %s",
                 locked ? "OK":"FAIL",status_ok ? "OK":"FAIL");
    }
}

void app_main(void) {
    indicator_init();
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("rsc3",NVS_READWRITE,&storage));
    size_t size=sizeof(config);
    config_t stored;
    if (nvs_get_blob(storage,"config",&stored,&size)==ESP_OK && size==sizeof(config)) config=stored;
    wifi_start();
    for (int i=0;i<2;i++) {
        buses[i].id=i;
        buses[i].cfg=config.ch[i];
        start_bridge(&buses[i]);
    }
    web_start();
    int64_t disconnected=NOW, connected=0, attempt=0;
    unsigned held=0, last=0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(50));
        if (restarting) {
            vTaskDelay(pdMS_TO_TICKS(900));
            esp_restart();
        }
        int64_t now=NOW;
        held=gpio_get_level(2) ? 0 : held+1;
        if (held>=120) {
            config_t reset=config;
            memset(reset.ssid,0,sizeof(reset.ssid));
            memset(reset.password,0,sizeof(reset.password));
            ESP_ERROR_CHECK(nvs_set_blob(storage,"config",&reset,sizeof(reset)));
            ESP_ERROR_CHECK(nvs_commit(storage));
            esp_restart();
        }
        if (lan_ip) {
            disconnected=now;
            if (!connected) connected=now;
            if (ap_on && now-connected>=90000 && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK) ap_on=false;
        } else {
            connected=0;
            if (!ap_on && now-disconnected>=20000 && esp_wifi_set_mode(WIFI_MODE_APSTA)==ESP_OK) {
                ap_on=true;
                ESP_LOGI(TAG,"Fallback %s http://192.168.4.1/",hotspot);
            }
            if (retry && now>=attempt) {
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
