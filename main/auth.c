#include <string.h>
#include <stdio.h>
#include "esp_http_server.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "cJSON.h"
#include "secrets.h"

// All handlers run on the same HTTP server task.
typedef struct {
    char token[33];
    int64_t expires;
} session_t;
static session_t sessions[4];
static unsigned failures;
static int64_t blocked_until;

static session_t *current(httpd_req_t *req) {
    char cookies[512];
    if (httpd_req_get_hdr_value_str(req,"Cookie",cookies,sizeof(cookies)) != ESP_OK) return NULL;
    char *save=NULL;
    for (char *p=strtok_r(cookies,";",&save);p;p=strtok_r(NULL,";",&save)) {
        while (*p==' ') p++;
        if (strncmp(p,"dbi_sid=",8) || strlen(p+8)!=32) continue;
        for (int i=0;i<4;i++)
            if (sessions[i].expires>esp_timer_get_time() && !strcmp(sessions[i].token,p+8))
                return &sessions[i];
    }
    return NULL;
}

bool authenticated(httpd_req_t *req) {
    return current(req)!=NULL;
}

esp_err_t session_request(httpd_req_t *req) {
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    char marker[4];
    if (httpd_req_get_hdr_value_str(req,"X-RSC3",marker,sizeof(marker))!=ESP_OK || strcmp(marker,"1"))
        return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Forbidden");
    session_t *slot=current(req);
    if (!strcmp(req->uri,"/logout")) {
        if (slot) memset(slot,0,sizeof(*slot));
        httpd_resp_set_hdr(req,"Set-Cookie","dbi_sid=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
        return httpd_resp_sendstr(req,"OK");
    }
    char body[384];
    if (!req->content_len || req->content_len>=sizeof(body))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid request");
    size_t n=0;
    while (n<req->content_len) {
        int got=httpd_req_recv(req,body+n,req->content_len-n);
        if (got<=0) return ESP_FAIL;
        n+=got;
    }
    body[n]=0;
    int64_t now=esp_timer_get_time();
    if (now<blocked_until) {
        httpd_resp_set_status(req,"429 Too Many Requests");
        return httpd_resp_sendstr(req,"Wait");
    }
    cJSON *root=cJSON_ParseWithOpts(body,NULL,true);
    const char *user=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root,"username"));
    const char *pass=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root,"password"));
    bool ok=user && pass && !strcmp(user,"admin") && !strcmp(pass,ADMIN_PASS);
    cJSON_Delete(root);
    if (!ok) {
        if (++failures>=5) {
            blocked_until=now+30000000;
            failures=0;
        }
        httpd_resp_set_status(req,"401 Unauthorized");
        return httpd_resp_sendstr(req,"Invalid credentials");
    }
    failures=0;
    if (!slot) {
        slot=&sessions[0];
        for (int i=1;i<4;i++)
            if (sessions[i].expires<slot->expires) slot=&sessions[i];
    }
    uint8_t random[16];
    esp_fill_random(random,sizeof(random));
    for (int i=0;i<16;i++) snprintf(slot->token+2*i,3,"%02x",random[i]);
    slot->expires=now+3600000000LL;
    char cookie[128];
    snprintf(cookie,sizeof(cookie),"dbi_sid=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=3600",slot->token);
    httpd_resp_set_hdr(req,"Set-Cookie",cookie);
    return httpd_resp_sendstr(req,"OK");
}
