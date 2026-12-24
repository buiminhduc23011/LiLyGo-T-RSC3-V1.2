#include "plc.h"
#include "hardware/hardware.h"
#include "http/http_output.h"
#include "scan.h"
#include "text_value.h"
#include "mqtt_client.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <ctype.h>
#include <stdio.h>
#include <errno.h>

static const plc_t *cfg;
static bridge_t *ports;
static esp_mqtt_client_handle_t client;
static atomic_bool connected;
static atomic_uint published, failures;
// One worker owns staging. The HTTP task copies the last complete scan under a mutex.
static sample_t latest, staging;
static SemaphoreHandle_t lock, scan_lock;
static TaskHandle_t worker;
static atomic_bool changing;
static bool reset_bus;

static bool cancelled(void) { return changing; }

static bool identifier(const char *s) {
    if (!*s) return false;
    for (;*s;s++) if (!isalnum((unsigned char)*s) && !strchr("_.-",*s)) return false;
    return true;
}

static bool point_ok(const point_t *p) {
    return !p->key[24] && identifier(p->key) && p->owner<DEVICE_LIMIT &&
        p->fc>=1 && p->fc<=4 && p->type<=PT_HEX && p->order<=3 &&
        (p->fc>=3 || (!p->type && !p->order)) &&
        ((p->type<PT_ASCII && word_count(p)>1) || p->order<2) &&
        (p->type!=PT_BIT || p->size<=15) &&
        (p->type<PT_ASCII || (p->size && word_count(p)<=125)) &&
        (p->type!=PT_UTF16 || !(p->size&1)) &&
        (!text_value(p) || (p->scale==1 && p->bias==0)) &&
        p->offset<=65536-word_count(p) && isfinite(p->scale) && isfinite(p->bias);
}

bool plc_valid(const config_t *config) {
    const plc_t *c=&config->plc;
    if ((unsigned)c->enabled>1 || (unsigned)c->device_count>DEVICE_LIMIT || c->count<0 || c->count>TAG_LIMIT ||
        c->interval<250 || c->interval>3600000 ||
        c->timeout<100 || c->timeout>5000 || c->broker_port<1 || c->broker_port>65535 ||
        c->opc_port<1 || c->opc_port>65535 || (unsigned)c->format>2 || (unsigned)c->mqtt>1 || (unsigned)c->socketio>1 ||
        (unsigned)c->opc>1 || (unsigned)c->retain>1 || (unsigned)c->qos>1) return false;
#define BAD(k) c->k[sizeof(c->k)-1]
    if (BAD(device)||BAD(group)||BAD(broker)||BAD(user)||BAD(password)||BAD(topic)||
        BAD(event)||BAD(socket_url)||BAD(token)) return false;
#undef BAD
    if (!identifier(c->device)||!identifier(c->group)||!strcmp(c->group,"device")||
        !strcmp(c->group,"cycle")||!strcmp(c->group,"uptime_ms")) return false;
    if (!valid_devices(config)) return false;
    if (c->mqtt && (!identifier(c->broker)||!c->topic[0]||strpbrk(c->topic,"+#\r\n"))) return false;
    if ((c->socketio||c->opc) && (strlen(c->token)<16 || !identifier(c->token))) return false;
    if (c->socketio && (!identifier(c->event) ||
        (strncmp(c->socket_url,"http://",7) && strncmp(c->socket_url,"https://",8)))) return false;
    int total=0;
    for (int i=0;i<c->count;i++) {
        const point_t *p=c->points+i;
        if (!point_ok(p)) return false;
        total+=word_count(p);
        if (total>REGISTER_BUDGET) return false;
        for (int j=0;j<i;j++)
            if (p->owner==c->points[j].owner && !strcmp(p->key,c->points[j].key)) return false;
    }
    return true;
}

static bool integer(cJSON *obj,const char *key,int max,int *out) {
    cJSON *v=cJSON_GetObjectItemCaseSensitive(obj,key);
    if (!cJSON_IsNumber(v)||v->valuedouble!=v->valueint||v->valueint<0||v->valueint>max) return false;
    *out=v->valueint;
    return true;
}

static bool string(cJSON *obj,const char *key,char *dest,size_t size,bool secret) {
    const char *s=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,key));
    if (!s||strlen(s)>=size) return false;
    if (secret && !*s) return true;
    memset(dest,0,size);
    strcpy(dest,s);
    return true;
}

#define NUMBERS(X) X(format) X(enabled) X(interval) X(timeout) X(mqtt) X(broker_port) X(qos) X(retain) X(socketio) X(opc) X(opc_port)
#define STRINGS(X) X(device) X(group) X(broker) X(topic) X(user) X(socket_url) X(event)
#define POINT(X) X(owner) X(fc) X(type) X(order) X(offset)

static bool parse_point(cJSON *v,point_t *p) {
    if (!string(v,"key",p->key,sizeof(p->key),false)) return false;
    int x;
#define READ_FIELD(k) if (!integer(v,#k,sizeof(p->k)==1 ? 255 : 65535,&x)) return false; p->k=x;
    POINT(READ_FIELD)
    if (cJSON_GetObjectItemCaseSensitive(v,"size")) { READ_FIELD(size) }
#undef READ_FIELD
    p->scale=cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(v,"scale"));
    p->bias=cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(v,"bias"));
    return point_ok(p);
}

// The UI sends each row as an encoded JSON array, avoiding a large tree of
// hundreds of cJSON property allocations while parsing a full configuration.
static bool compact_point(const char *row,point_t *p) {
    cJSON *v=cJSON_ParseWithOpts(row,NULL,true);
    static const char *keys[]={"key","owner","fc","offset","type","order","scale","bias","size"};
    bool ok=cJSON_IsArray(v) && cJSON_GetArraySize(v)==9;
    if (ok) {
        cJSON *obj=cJSON_CreateObject();
        for (int i=0;i<9;i++) cJSON_AddItemToObjectCS(obj,keys[i],cJSON_DetachItemFromArray(v,0));
        ok=parse_point(obj,p);
        cJSON_Delete(obj);
    }
    cJSON_Delete(v);
    return ok;
}

bool plc_parse(cJSON *obj, config_t *next) {
    plc_t *c=&next->plc;
    if (!obj) return plc_valid(next);
    char old_broker[sizeof(c->broker)], old_user[sizeof(c->user)];
    strcpy(old_broker,c->broker);
    strcpy(old_user,c->user);
    int old_port=c->broker_port;
#define NUM(k) if (!integer(obj,#k,3600000,&c->k)) return false;
    NUMBERS(NUM)
#undef NUM
#define STR(k) if (!string(obj,#k,c->k,sizeof(c->k),false)) return false;
    STRINGS(STR)
#undef STR
    if (strcmp(old_broker,c->broker)||old_port!=c->broker_port||strcmp(old_user,c->user)||
        cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(obj,"clearPassword")))
        memset(c->password,0,sizeof(c->password));
    if (!string(obj,"password",c->password,sizeof(c->password),true) ||
        !string(obj,"token",c->token,sizeof(c->token),true)) return false;
    if (!c->socketio&&!c->opc) memset(c->token,0,sizeof(c->token));
    return plc_parse_scan(obj,next);
}

// The Modbus endpoint may only change scanner settings and the register map.
bool plc_parse_scan(cJSON *obj,config_t *next) {
    plc_t *c=&next->plc;
    if (!integer(obj,"enabled",1,&c->enabled) ||
        !integer(obj,"interval",3600000,&c->interval) ||
        !integer(obj,"timeout",5000,&c->timeout)) return false;
    cJSON *devices=cJSON_GetObjectItemCaseSensitive(obj,"devices");
    if (!cJSON_IsArray(devices)||(c->device_count=cJSON_GetArraySize(devices))>DEVICE_LIMIT) return false;
    memset(c->devices,0,sizeof(c->devices));
    for (int j=0;j<c->device_count;j++) {
        cJSON *item=cJSON_GetArrayItem(devices,j);
        device_t *d=c->devices+j;
        int source,unit,port;
        if (!string(item,"name",d->name,sizeof(d->name),false) ||
            !string(item,"host",d->host,sizeof(d->host),false) ||
            !integer(item,"source",SIEMENS_S7,&source) || !integer(item,"unit",247,&unit) ||
            !integer(item,"port",65535,&port)) return false;
        int slot=serial_index(source);
        if (slot>=0 && serial_hw[slot].uart<0) return false;
        d->source=source;
        d->unit=unit;
        d->port=port;
    }
    cJSON *list=cJSON_GetObjectItemCaseSensitive(obj,"points");
    if (!cJSON_IsArray(list)||(c->count=cJSON_GetArraySize(list))>TAG_LIMIT) return false;
    memset(c->points,0,sizeof(c->points));
    int i=0;
    cJSON *v;
    cJSON_ArrayForEach(v,list) {
        point_t *p=c->points+i++;
        if (!(cJSON_IsString(v)?compact_point(v->valuestring,p):parse_point(v,p))) return false;
    }
    return plc_valid(next);
}

cJSON *plc_settings(const plc_t *c) {
    cJSON *obj=cJSON_CreateObject();
#define NUM(k) cJSON_AddNumberToObject(obj,#k,c->k);
    NUMBERS(NUM)
#undef NUM
#define STR(k) cJSON_AddStringToObject(obj,#k,c->k);
    STRINGS(STR)
#undef STR
    cJSON_AddBoolToObject(obj,"hasPassword",c->password[0]!=0);
    cJSON_AddBoolToObject(obj,"hasToken",c->token[0]!=0);
    cJSON_AddNumberToObject(obj,"capacity",TAG_LIMIT);
    cJSON *devices=cJSON_AddArrayToObject(obj,"devices");
    for (int i=0;i<c->device_count;i++) {
        const device_t *d=c->devices+i;
        cJSON *item=cJSON_CreateObject();
        cJSON_AddItemToArray(devices,item);
        cJSON_AddStringToObject(item,"name",d->name);
        cJSON_AddStringToObject(item,"host",d->host);
        cJSON_AddNumberToObject(item,"port",d->port);
        cJSON_AddNumberToObject(item,"source",d->source);
        cJSON_AddNumberToObject(item,"unit",d->unit);
    }
    return obj;
}

static cJSON *message(const sample_t *s,bool output) {
    cJSON *root=cJSON_CreateObject();
    if (!output || !cfg->format) {
        cJSON_AddStringToObject(root,"device",cfg->device);
        cJSON_AddNumberToObject(root,"cycle",s->cycle);
        cJSON_AddNumberToObject(root,"uptime_ms",s->completed);
    }
    cJSON *data=output && cfg->format==2 ? root : cJSON_AddObjectToObject(root,cfg->group);
    for (int i=0;i<cfg->count;i++) {
        const point_t *p=cfg->points+i;
        char key[42];
        snprintf(key,sizeof(key),"%s.%s",cfg->devices[p->owner].name,p->key);
        const uint8_t *raw=s->raw+s->position[i];
        char text[TEXT_CAPACITY];
        double number;
        if (s->good[i] && text_value(p) && decode_text(p,raw,text))
            cJSON_AddStringToObject(data,key,text);
        else if (s->good[i] && decode_point(p,raw,&number))
            cJSON_AddNumberToObject(data,key,number);
        else cJSON_AddNullToObject(data,key);
    }
    return root;
}

static const sample_t *snapshot(void) {
    static sample_t copy;
    if (lock) {
        xSemaphoreTake(lock,portMAX_DELAY);
        copy=latest;
        xSemaphoreGive(lock);
    }
    return &copy;
}

cJSON *plc_api_data(void) {
    const sample_t *s=snapshot();
    return cfg->enabled && s->cycle ? message(s,true) : NULL;
}

cJSON *plc_status(void) {
    const sample_t *s=snapshot();
    cJSON *obj=cJSON_CreateObject();
    cJSON_AddItemToObject(obj,"message",message(s,false));
    cJSON_AddNumberToObject(obj,"requests",s->requests);
    cJSON_AddBoolToObject(obj,"connected",connected);
    cJSON_AddNumberToObject(obj,"published",published);
    cJSON_AddNumberToObject(obj,"failures",failures);
    return obj;
}

cJSON *plc_feed(void) {
    const sample_t *s=snapshot();
    cJSON *root=cJSON_CreateObject();
    cJSON_AddItemToObject(root,"message",message(s,false));
    cJSON *strings=cJSON_AddArrayToObject(root,"strings");
    for (int i=0;i<cfg->count;i++) if (text_value(cfg->points+i)) {
        const point_t *p=cfg->points+i;
        char key[42];
        snprintf(key,sizeof(key),"%s.%s",cfg->devices[p->owner].name,p->key);
        cJSON_AddItemToArray(strings,cJSON_CreateString(key));
    }
    cJSON_AddStringToObject(root,"group",cfg->group);
    cJSON_AddNumberToObject(root,"interval",cfg->interval);
    cJSON_AddNumberToObject(root,"format",cfg->format);
    cJSON_AddStringToObject(root,"url",cfg->socketio?cfg->socket_url:"");
    cJSON_AddStringToObject(root,"event",cfg->event);
    cJSON_AddNumberToObject(root,"port",cfg->opc?cfg->opc_port:0);
    return root;
}

static int open_plc(const device_t *d) {
    int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0) return -1;
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(d->port),.sin_addr.s_addr=inet_addr(d->host)};
    struct timeval timeout={.tv_sec=cfg->timeout/1000,.tv_usec=(cfg->timeout%1000)*1000};
    if (fcntl(fd,F_SETFL,O_NONBLOCK)<0) goto bad;
    if (connect(fd,(struct sockaddr *)&addr,sizeof(addr))) {
        if (errno!=EINPROGRESS) goto bad;
        fd_set set;
        FD_ZERO(&set);
        FD_SET(fd,&set);
        if (select(fd+1,NULL,&set,NULL,&timeout)<=0) goto bad;
        int err=0;
        socklen_t size=sizeof(err);
        if (getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&size)||err) goto bad;
    }
    return fd;
bad:
    close(fd);
    return -1;
}

static int exchange_frame(int fd,int src,const uint8_t *req,int len,uint8_t *res) {
    if (send(fd,req,len,0)!=len) return 0;
    int header=src==SIEMENS_S7 ? 4 : src==OMRON_FINS ? 8 : src==MITSUBISHI_MC ? 9 : 6;
    int n=header;
    int64_t deadline=esp_timer_get_time()+cfg->timeout*1000LL;
    int got=0;
    while (got<n) {
        int64_t left=deadline-esp_timer_get_time();
        if (left<=0) return false;
        struct timeval tv={.tv_sec=left/1000000,.tv_usec=left%1000000};
        fd_set set;
        FD_ZERO(&set);
        FD_SET(fd,&set);
        if (select(fd+1,&set,NULL,NULL,&tv)<=0) return false;
        int k=recv(fd,res+got,n-got,0);
        if (k<=0) return false;
        got+=k;
        if (got==header) {
            n=src==MB_TCP ? 6+plc_be16(res+4) : frame_length(src,res);
            if (n<=header || n>(src==MB_TCP ? 260 : PLC_FRAME_MAX)) return 0;
        }
    }
    return got;
}

static int exchange_tcp(int fd,const uint8_t *req,uint8_t *res,int expected) {
    int n=exchange_frame(fd,MB_TCP,req,12,res);
    return n==9 || n==expected ? n : 0;
}

static void mqtt_event(void *arg,esp_event_base_t base,int32_t id,void *data) {
    if (id==MQTT_EVENT_CONNECTED) connected=true;
    if (id==MQTT_EVENT_DISCONNECTED) connected=false;
    if (id==MQTT_EVENT_PUBLISHED) published++;
}

static void disconnect_plc(int fd) {
    close(fd);
}

static int exchange_serial(int index,uint8_t *req,uint8_t *res) {
    return rtu_exchange(&ports[index],req,6,res);
}

static void run(void *arg) {
    sample_t *s=&staging;
    bool started=false;
    scanner_t bus={.fd=-1,.cancelled=cancelled,.open=open_plc,.disconnect=disconnect_plc,.tcp=exchange_tcp,.session={.frame=exchange_frame},.rtu=exchange_serial};
    for (;;) {
        xSemaphoreTake(scan_lock,portMAX_DELAY);
        if (reset_bus) {
            if (bus.fd>=0) bus.disconnect(bus.fd);
            bus.fd=-1;
            bus.peer=NULL;
            reset_bus=false;
        }
        if (!cfg->enabled) {
            xSemaphoreGive(scan_lock);
            ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
            continue;
        }
        int64_t begin=esp_timer_get_time()/1000;
        bus.online=lan_ip || ports[0].direct_ip;
        if (client && !started && bus.online)
            started=esp_mqtt_client_start(client)==ESP_OK;
        scan_once(&bus,cfg,s);
        if (changing) {
            xSemaphoreGive(scan_lock);
            ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
            continue;
        }
        s->completed=esp_timer_get_time()/1000;
        xSemaphoreTake(lock,portMAX_DELAY);
        latest=*s;
        xSemaphoreGive(lock);
        unsigned version=http_output_due();
        bool publish=client && connected;
        if (publish || version) {
            cJSON *obj=message(s,true);
            char *body=cJSON_PrintUnformatted(obj);
            cJSON_Delete(obj);
            if (publish) {
                if (!body || esp_mqtt_client_enqueue(client,cfg->topic,body,0,cfg->qos,cfg->retain,true)<0)
                    failures++;
                else if (!cfg->qos) published++;
            }
            if (version) http_output_send(version,body);
            else free(body);
        }
        int64_t delay=cfg->interval-(esp_timer_get_time()/1000-begin);
        xSemaphoreGive(scan_lock);
        ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(delay>20?delay:20));
    }
}

static void start_worker(const plc_t *c) {
    if (!lock) lock=xSemaphoreCreateMutex();
    if (!scan_lock) scan_lock=xSemaphoreCreateMutex();
    if (!lock || !scan_lock) { failures++; return; }
    if (c->mqtt && !client) {
        esp_mqtt_client_config_t settings={
            .broker.address.hostname=c->broker,
            .broker.address.port=c->broker_port,
            .broker.address.transport=MQTT_TRANSPORT_OVER_TCP,
            .credentials.username=c->user[0]?c->user:NULL,
            .credentials.authentication.password=c->password[0]?c->password:NULL,
            .outbox.limit=32768,
            .buffer.size=2048,
        };
        client=esp_mqtt_client_init(&settings);
        if (client) esp_mqtt_client_register_event(client,MQTT_EVENT_ANY,mqtt_event,NULL);
        else failures++;
    }
    if (xTaskCreate(run,"plc",6144,NULL,5,&worker)!=pdPASS) failures++;
}

void plc_start(const plc_t *c,bridge_t *buses) {
    cfg=c;
    ports=buses;
    if (c->enabled) start_worker(c);
}

// Only the HTTP task changes configuration. Never swap a map mid-transaction.
bool plc_apply(plc_t *active,const plc_t *next) {
    if (!worker) {
        if (active->enabled) return false;
        if (next->enabled) {
            // Start suspended on the old, disabled map before committing the swap.
            start_worker(active);
            if (!worker) return false;
        } else {
            *active=*next;
            return true;
        }
    }
    changing=true;
    if (xSemaphoreTake(scan_lock,pdMS_TO_TICKS(6000))!=pdTRUE) {
        changing=false;
        xTaskNotifyGive(worker);
        return false;
    }
    *active=*next;
    reset_bus=true;
    xSemaphoreTake(lock,portMAX_DELAY);
    memset(&latest,0,sizeof(latest));
    xSemaphoreGive(lock);
    changing=false;
    xTaskNotifyGive(worker);
    xSemaphoreGive(scan_lock);
    return true;
}
