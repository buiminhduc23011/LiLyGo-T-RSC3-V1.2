#include "plc.h"
#include "text_value.h"
#include "mqtt_client.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <ctype.h>
#include <errno.h>

static const plc_t *cfg;
static bridge_t *ports;
static esp_mqtt_client_handle_t client;
static atomic_bool connected;
static atomic_uint published, failures;
// One worker owns staging. The HTTP task copies the last complete scan under a mutex.
typedef struct {
    uint8_t raw[REGISTER_BUDGET*2];
    uint16_t position[TAG_LIMIT];
    bool good[TAG_LIMIT];
    uint32_t cycle, requests;
    int64_t completed;
} sample_t;
static sample_t latest, staging;
static SemaphoreHandle_t lock;

static bool identifier(const char *s) {
    if (!*s) return false;
    for (;*s;s++) if (!isalnum((unsigned char)*s) && !strchr("_.-",*s)) return false;
    return true;
}

static bool point_ok(const point_t *p) {
    return !p->key[24] && identifier(p->key) && p->unit>=1 && p->unit<=247 &&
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
    if (c->source<0 || c->source>3 || c->count<0 || c->count>TAG_LIMIT ||
        c->port<1 || c->port>65535 || c->interval<250 || c->interval>3600000 ||
        c->timeout<100 || c->timeout>5000 || c->broker_port<1 || c->broker_port>65535 ||
        c->opc_port<1 || c->opc_port>65535 || (unsigned)c->format>2 || (unsigned)c->mqtt>1 || (unsigned)c->socketio>1 ||
        (unsigned)c->opc>1 || (unsigned)c->retain>1 || (unsigned)c->qos>1) return false;
#define BAD(k) c->k[sizeof(c->k)-1]
    if (BAD(device)||BAD(group)||BAD(host)||BAD(broker)||BAD(user)||BAD(password)||BAD(topic)||
        BAD(event)||BAD(socket_url)||BAD(token)) return false;
#undef BAD
    if (!identifier(c->device)||!identifier(c->group)||!strcmp(c->group,"device")||
        !strcmp(c->group,"cycle")||!strcmp(c->group,"uptime_ms")) return false;
    if (c->source && !c->count) return false;
    uint32_t ip;
    if (c->source==1 && (!ipv4(c->host,&ip)||!unicast_ip(ip))) return false;
    for (int i=0;i<2;i++) if ((config->ch[i].mode==3)!=(c->source==i+2)) return false;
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
        if (c->source>=2) {
            const settings_t *s=config->ch+c->source-2;
            if (p->unit<s->first || p->unit>s->last) return false;
        }
        for (int j=0;j<i;j++) if (!strcmp(p->key,c->points[j].key)) return false;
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

#define NUMBERS(X) X(format) X(source) X(port) X(interval) X(timeout) X(mqtt) X(broker_port) X(qos) X(retain) X(socketio) X(opc) X(opc_port)
#define STRINGS(X) X(host) X(device) X(group) X(broker) X(topic) X(user) X(socket_url) X(event)
#define POINT(X) X(unit) X(fc) X(type) X(order) X(offset)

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
    static const char *keys[]={"key","unit","fc","offset","type","order","scale","bias","size"};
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
        const uint8_t *raw=s->raw+s->position[i];
        char text[TEXT_CAPACITY];
        double number;
        if (s->good[i] && text_value(p) && decode_text(p,raw,text))
            cJSON_AddStringToObject(data,p->key,text);
        else if (s->good[i] && decode_point(p,raw,&number))
            cJSON_AddNumberToObject(data,p->key,number);
        else cJSON_AddNullToObject(data,p->key);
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
    for (int i=0;i<cfg->count;i++) if (text_value(cfg->points+i))
        cJSON_AddItemToArray(strings,cJSON_CreateString(cfg->points[i].key));
    cJSON_AddStringToObject(root,"group",cfg->group);
    cJSON_AddNumberToObject(root,"interval",cfg->interval);
    cJSON_AddNumberToObject(root,"format",cfg->format);
    cJSON_AddStringToObject(root,"url",cfg->socketio?cfg->socket_url:"");
    cJSON_AddStringToObject(root,"event",cfg->event);
    cJSON_AddNumberToObject(root,"port",cfg->opc?cfg->opc_port:0);
    return root;
}

static int open_plc(void) {
    int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (fd<0) return -1;
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(cfg->port),.sin_addr.s_addr=inet_addr(cfg->host)};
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

static int exchange_tcp(int fd,const uint8_t *req,uint8_t *res,int n) {
    if (send(fd,req,12,0)!=12) return false;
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
        if (got>=6) {
            if (res[4]) return 0;
            if (res[5]==3) n=9;
            else if (res[5]!=n-6) return 0;
        }
    }
    return got;
}

static void mqtt_event(void *arg,esp_event_base_t base,int32_t id,void *data) {
    if (id==MQTT_EVENT_CONNECTED) connected=true;
    if (id==MQTT_EVENT_DISCONNECTED) connected=false;
    if (id==MQTT_EVENT_PUBLISHED) published++;
}

static void run(void *arg) {
    sample_t *s=&staging;
    uint16_t tx=0;
    bool started=false;
    int fd=-1;
    for (;;) {
        int64_t begin=esp_timer_get_time()/1000;
        if (!lan_ip && !ports[0].direct_ip && cfg->source==1) {
            if (fd>=0) { close(fd); fd=-1; }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        if (client && !started && (lan_ip || ports[0].direct_ip))
            started=esp_mqtt_client_start(client)==ESP_OK;
        if (cfg->source==1 && fd<0) fd=open_plc();
        memset(s->good,0,sizeof(s->good));
        s->requests=0;
        int used=0;
        bool single=false;
        int retry_until=0;
        for (int i=0;i<cfg->count;) {
            const point_t *p=cfg->points+i;
            int quantity=word_count(p),end=i+1;
            if (i>=retry_until) single=false;
            if (!single) end=block_end(cfg->points,cfg->count,i,&quantity);
            uint8_t req[14],res[262];
            make_request(p,++tx,req);
            req[10]=quantity>>8;
            req[11]=quantity;
            int bytes=p->fc<3 ? (quantity+7)/8 : 2*quantity;
            int n;
            if (cfg->source==1 && fd<0) break;
            s->requests++;
            if (cfg->source==1) {
                n=exchange_tcp(fd,req,res,9+bytes);
                if (!n) {
                    close(fd);
                    fd=-1;
                    break;
                }
            } else n=rtu_exchange(&ports[cfg->source-2],req,6,res);
            bool ok=valid_block(req,res,n,bytes);
            // Isolate illegal addresses or a PLC's smaller block limit.
            if (!ok && end>i+1 && n==9 && res[7]==(p->fc|128) && (res[8]==2 || res[8]==3)) {
                retry_until=end;
                single=true;
                continue;
            }
            for (int j=i;j<end;j++) {
                const point_t *q=cfg->points+j;
                int delta=q->offset-p->offset;
                int len=2*word_count(q);
                s->position[j]=used;
                if (ok) {
                    if (q->fc<3) s->raw[used]=(res[9+delta/8]>>(delta%8))&1;
                    else memcpy(s->raw+used,res+9+2*delta,len);
                    s->good[j]=true;
                }
                used+=len;
            }
            i=end;
        }
        s->cycle++;
        s->completed=esp_timer_get_time()/1000;
        xSemaphoreTake(lock,portMAX_DELAY);
        latest=*s;
        xSemaphoreGive(lock);
        if (client && connected) {
            cJSON *obj=message(s,true);
            char *body=cJSON_PrintUnformatted(obj);
            cJSON_Delete(obj);
            if (!body || esp_mqtt_client_enqueue(client,cfg->topic,body,0,cfg->qos,cfg->retain,true)<0)
                failures++;
            else if (!cfg->qos) published++;
            free(body);
        }
        int64_t delay=cfg->interval-(esp_timer_get_time()/1000-begin);
        vTaskDelay(pdMS_TO_TICKS(delay>20?delay:20));
    }
}

void plc_start(const plc_t *c,bridge_t *buses) {
    cfg=c;
    ports=buses;
    if (!c->source) return;
    lock=xSemaphoreCreateMutex();
    if (!lock) { failures++; return; }
    if (c->mqtt) {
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
    if (xTaskCreate(run,"plc",6144,NULL,5,NULL)!=pdPASS) failures++;
}
