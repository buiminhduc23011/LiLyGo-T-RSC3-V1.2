#include "http_output.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct {
    int push, method, auth, period, timeout, api;
    char url[257], secret[257], key[65];
} output_t;

// Separate NVS key keeps existing Modbus configurations binary-compatible.
static output_t config={.timeout=3000};
static SemaphoreHandle_t lock;
static TaskHandle_t task;
static char *pending;
static unsigned revision=1, sent, failed, skipped;
static int code;
static int64_t next_send;
static bool busy;

static bool printable(const char *s) {
    for (;*s;s++) if (*s<33 || *s>126) return false;
    return true;
}

static bool valid(const output_t *o) {
    if ((unsigned)o->push>1 || (unsigned)o->method>2 || (unsigned)o->auth>2 ||
        (unsigned)o->period>3600000 || o->timeout<250 || o->timeout>30000 ||
        (unsigned)o->api>1 || o->url[256] || o->secret[256] || o->key[64] ||
        !printable(o->key) || !printable(o->secret) || !printable(o->url)) return false;
    if (o->api && strlen(o->key)<16) return false;
    if (o->push && o->auth && !o->secret[0]) return false;
    if (!o->url[0]) return !o->push;
    const char *host=!strncmp(o->url,"http://",7)?o->url+7:
                     !strncmp(o->url,"https://",8)?o->url+8:NULL;
    return host && strcspn(host,"/:?") && !strpbrk(host,"@#\\");
}

// Only the response headers are needed. Never follow a redirect with credentials.
static int transmit(const output_t *o,const char *body) {
    static const esp_http_client_method_t methods[]={HTTP_METHOD_POST,HTTP_METHOD_PUT,HTTP_METHOD_PATCH};
    const bool tls=!strncmp(o->url,"https://",8);
    if (tls) {
#if defined(CONFIG_MBEDTLS_HAVE_TIME_DATE) && defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE)
        static bool syncing;
        if (!syncing) {
            esp_sntp_config_t clock=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            syncing=esp_netif_sntp_init(&clock)==ESP_OK;
        }
        if (time(NULL)<1704067200) return -2;
#else
        return -3;
#endif
    }
    esp_http_client_config_t settings={
        .url=o->url,.method=methods[o->method],.timeout_ms=o->timeout,
        .disable_auto_redirect=true,.buffer_size_tx=1024,
#ifdef CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
        .crt_bundle_attach=tls?esp_crt_bundle_attach:NULL,
#endif
    };
    esp_http_client_handle_t c=esp_http_client_init(&settings);
    if (!c) return -1;
    int result=-1,len=strlen(body);
    char bearer[264];
    if (esp_http_client_set_header(c,"Content-Type","application/json")!=ESP_OK) goto done;
    if (o->auth==1) {
        snprintf(bearer,sizeof(bearer),"Bearer %s",o->secret);
        if (esp_http_client_set_header(c,"Authorization",bearer)!=ESP_OK) goto done;
    }
    if (o->auth==2 && esp_http_client_set_header(c,"X-API-Key",o->secret)!=ESP_OK) goto done;
    if (esp_http_client_open(c,len)==ESP_OK &&
        esp_http_client_write(c,body,len)==len && esp_http_client_fetch_headers(c)>=0)
        result=esp_http_client_get_status_code(c);
done:
    esp_http_client_cleanup(c);
    return result>0?result:-1;
}

static void sender(void *arg) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        xSemaphoreTake(lock,portMAX_DELAY);
        output_t job=config;
        unsigned version=revision;
        char *body=pending;
        pending=NULL;
        xSemaphoreGive(lock);
        if (!body) continue;
        int result=transmit(&job,body);
        free(body);
        xSemaphoreTake(lock,portMAX_DELAY);
        if (version==revision) {
            code=result;
            if (code>=200 && code<300) sent++;
            else failed++;
        }
        busy=false;
        xSemaphoreGive(lock);
    }
}

static bool ensure_sender(void) {
    return task || xTaskCreate(sender,"http_out",8192,NULL,4,&task)==pdPASS;
}

void http_output_init(nvs_handle_t storage) {
    lock=xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(lock ? ESP_OK : ESP_ERR_NO_MEM);
    output_t stored;
    size_t len=sizeof(stored);
    if (nvs_get_blob(storage,"http_out",&stored,&len)==ESP_OK && len==sizeof(stored) && valid(&stored))
        config=stored;
    if (config.push && !ensure_sender()) code=-4;
}

// Only the serialized HTTP server writes config. The scanner and sender read under lock.
bool http_output_save(cJSON *json,nvs_handle_t storage) {
    output_t next=config;
    if (!cJSON_IsObject(json)) return false;
#define READ(k) do { cJSON *v=cJSON_GetObjectItemCaseSensitive(json,#k); \
    if (!cJSON_IsNumber(v) || v->valuedouble!=v->valueint) return false; \
    next.k=v->valueint; } while (0)
    READ(push); READ(method); READ(auth); READ(period); READ(timeout); READ(api);
#undef READ
    const char *url=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json,"url"));
    const char *secret=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json,"secret"));
    const char *key=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json,"key"));
    if (!url || !secret || !key || strlen(url)>256 || strlen(secret)>256 || strlen(key)>64) return false;
    if (strcmp(config.url,url) || config.auth!=next.auth || !next.auth || *secret)
        memset(next.secret,0,sizeof(next.secret));
    if (*key || !next.api) memset(next.key,0,sizeof(next.key));
    memset(next.url,0,sizeof(next.url));
    strcpy(next.url,url);
    if (next.auth && *secret) strcpy(next.secret,secret);
    if (next.api && *key) strcpy(next.key,key);
    if (!valid(&next) || (next.push && !ensure_sender())) return false;
    if (nvs_set_blob(storage,"http_out",&next,sizeof(next))!=ESP_OK || nvs_commit(storage)!=ESP_OK)
        return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    if (pending) { free(pending); pending=NULL; busy=false; }
    config=next;
    revision++;
    sent=failed=skipped=0;
    code=0;
    next_send=0;
    xSemaphoreGive(lock);
    return true;
}

bool http_api_allowed(const char *key) {
    return config.api && config.key[0] && !strcmp(config.key,key);
}

cJSON *http_output_status(void) {
    cJSON *obj=cJSON_CreateObject();
#define ADD(k) cJSON_AddNumberToObject(obj,#k,config.k)
    ADD(push); ADD(method); ADD(auth); ADD(period); ADD(timeout); ADD(api);
#undef ADD
    cJSON_AddStringToObject(obj,"url",config.url);
    cJSON_AddBoolToObject(obj,"hasSecret",config.secret[0]!=0);
    cJSON_AddBoolToObject(obj,"hasKey",config.key[0]!=0);
    xSemaphoreTake(lock,portMAX_DELAY);
    cJSON_AddNumberToObject(obj,"sent",sent);
    cJSON_AddNumberToObject(obj,"failed",failed);
    cJSON_AddNumberToObject(obj,"skipped",skipped);
    cJSON_AddNumberToObject(obj,"code",code);
    cJSON_AddBoolToObject(obj,"busy",busy);
    xSemaphoreGive(lock);
    return obj;
}

unsigned http_output_due(void) {
    unsigned version=0;
    xSemaphoreTake(lock,portMAX_DELAY);
    if (config.push && task && esp_timer_get_time()>=next_send) {
        if (busy) skipped++;
        else version=revision;
    }
    xSemaphoreGive(lock);
    return version;
}

void http_output_send(unsigned version,char *body) {
    xSemaphoreTake(lock,portMAX_DELAY);
    if (revision==version) {
        if (body) {
            pending=body;
            body=NULL;
            busy=true;
            next_send=esp_timer_get_time()+config.period*1000LL;
            xTaskNotifyGive(task);
        } else {
            code=-4;
            failed++;
        }
    }
    xSemaphoreGive(lock);
    free(body);
}
