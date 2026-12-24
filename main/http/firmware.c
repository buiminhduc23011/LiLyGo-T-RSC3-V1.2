#include "firmware.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "esp_log.h"
#include <string.h>

#ifndef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "Enable bootloader app rollback and use partitions.csv for DBI.Gateway OTA"
#endif

cJSON *firmware_status(void) {
    const esp_app_desc_t *app=esp_app_get_description();
    const esp_partition_t *running=esp_ota_get_running_partition();
    const esp_partition_t *target=esp_ota_get_next_update_partition(NULL);
    cJSON *obj=cJSON_CreateObject();
    cJSON_AddNumberToObject(obj,"chipId",CONFIG_IDF_FIRMWARE_CHIP_ID);
    cJSON_AddStringToObject(obj,"version",app->version);
    cJSON_AddStringToObject(obj,"project",app->project_name);
    cJSON_AddStringToObject(obj,"slot",running->label);
    cJSON_AddNumberToObject(obj,"maxSize",target?target->size:0);
    return obj;
}

bool firmware_confirm(bool healthy) {
    esp_ota_img_states_t state;
    const esp_partition_t *running=esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(running,&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY) {
        if (healthy && esp_ota_mark_app_valid_cancel_rollback()==ESP_OK) return true;
        ESP_LOGE("OTA","Boot checks failed, rolling back");
        esp_ota_mark_app_invalid_rollback_and_reboot();
        return false;
    }
    return healthy;
}

// Exactly three decimal components. Compare numerically (1.10.0 > 1.9.0).
static bool parse_version(const char *s,unsigned v[3]) {
    for (int i=0;i<3;i++) {
        unsigned n=0;
        if (*s<'0'||*s>'9'||(*s=='0' && s[1]>='0' && s[1]<='9')) return false;
        while (*s>='0' && *s<='9') {
            n=10*n+(*s++-'0');
            if (n>65535) return false;
        }
        if (*s++!=(i==2?'\0':'.')) return false;
        v[i]=n;
    }
    return true;
}

static const char *check_header(const char *buffer) {
    esp_image_header_t header;
    esp_app_desc_t incoming;
    memcpy(&header,buffer,sizeof(header));
    memcpy(&incoming,buffer+sizeof(header)+sizeof(esp_image_segment_header_t),sizeof(incoming));
    const esp_app_desc_t *current=esp_app_get_description();
    if (header.magic!=ESP_IMAGE_HEADER_MAGIC || header.chip_id!=CONFIG_IDF_FIRMWARE_CHIP_ID ||
        header.hash_appended!=1 || incoming.magic_word!=ESP_APP_DESC_MAGIC_WORD ||
        strncmp(incoming.project_name,current->project_name,sizeof(incoming.project_name)))
        return "wrong_image";
    unsigned a[3],b[3];
    if (!memchr(incoming.version,0,sizeof(incoming.version)) ||
        !parse_version(incoming.version,a) || !parse_version(current->version,b)) return "bad_version";
    for (int i=0;i<3;i++) if (a[i]!=b[i]) return a[i]>b[i] ? NULL : "not_newer";
    return "not_newer";
}

// HTTP handlers are serialized. Reuse the settings buffer and erase only as we write.
const char *firmware_install(httpd_req_t *req,char *buffer,size_t capacity) {
    const esp_partition_t *target=esp_ota_get_next_update_partition(NULL);
    if (!target || target==esp_ota_get_running_partition()) return "no_slot";
    if (req->content_len<4096 || req->content_len>target->size || capacity<4096) return "bad_size";
    esp_ota_handle_t handle=0;
    size_t total=0;
    while (total<req->content_len) {
        size_t count=req->content_len-total;
        if (count>4096) count=4096;
        for (size_t pos=0;pos<count;) {
            int n=httpd_req_recv(req,buffer+pos,count-pos);
            if (n<=0) {
                if (total) esp_ota_abort(handle);
                return "interrupted";
            }
            pos+=n;
        }
        if (!total) {
            const char *error=check_header(buffer);
            if (error) return error;
            if (esp_ota_begin(target,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK) return "begin";
        }
        if (esp_ota_write(handle,buffer,count)!=ESP_OK) {
            esp_ota_abort(handle);
            return "write";
        }
        total+=count;
    }
    if (esp_ota_end(handle)!=ESP_OK) return "verify";
    // Exclude trailing data or stale bytes left over from a previous, larger image.
    esp_partition_pos_t pos={.offset=target->address,.size=target->size};
    esp_image_metadata_t meta={0};
    if (esp_image_get_metadata(&pos,&meta)!=ESP_OK || meta.image_len!=total) return "verify";
    return esp_ota_set_boot_partition(target)==ESP_OK ? NULL : "boot";
}
