#include "hardware.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

const serial_hw_t serial_hw[2]={
    {BOARD_RS232_UART,BOARD_RS232_TX,BOARD_RS232_RX,BOARD_RS232_DE},
    {BOARD_RS485_UART,BOARD_RS485_TX,BOARD_RS485_RX,BOARD_RS485_DE}
};
esp_netif_t *wired_netif;
static bool eth_started;

#if BOARD_ETH
#ifndef CONFIG_ETH_SPI_ETHERNET_W5500
#error "Enable CONFIG_ETH_SPI_ETHERNET_W5500 or build with python setup.py --build <board.yaml>"
#endif
#include "driver/spi_master.h"
#include "esp_eth.h"
#include "esp_eth_netif_glue.h"
#include "esp_mac.h"

static bool start_w5500(void) {
    spi_bus_config_t pins={.mosi_io_num=BOARD_ETH_MOSI,.miso_io_num=BOARD_ETH_MISO,
        .sclk_io_num=BOARD_ETH_SCLK,.quadwp_io_num=-1,.quadhd_io_num=-1};
    if (spi_bus_initialize(SPI2_HOST,&pins,SPI_DMA_CH_AUTO)!=ESP_OK) return false;
    spi_device_interface_config_t spi={.clock_speed_hz=10000000,.spics_io_num=BOARD_ETH_CS,.queue_size=16};
    eth_w5500_config_t chip=ETH_W5500_DEFAULT_CONFIG(SPI2_HOST,&spi);
    chip.int_gpio_num=-1;
    chip.poll_period_ms=10;
    eth_mac_config_t mc=ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t pc=ETH_PHY_DEFAULT_CONFIG();
    pc.reset_gpio_num=BOARD_ETH_RESET;
    esp_eth_mac_t *mac=esp_eth_mac_new_w5500(&chip,&mc);
    esp_eth_phy_t *phy=esp_eth_phy_new_w5500(&pc);
    if (!mac || !phy) return false;
    esp_eth_config_t cfg=ETH_DEFAULT_CONFIG(mac,phy);
    esp_eth_handle_t driver=NULL;
    uint8_t address[6];
    if (esp_eth_driver_install(&cfg,&driver)!=ESP_OK ||
        esp_read_mac(address,ESP_MAC_ETH)!=ESP_OK ||
        esp_eth_ioctl(driver,ETH_CMD_S_MAC_ADDR,address)!=ESP_OK) return false;
    esp_netif_config_t net=ESP_NETIF_DEFAULT_ETH();
    wired_netif=esp_netif_new(&net);
    esp_eth_netif_glue_handle_t glue=esp_eth_new_netif_glue(driver);
    return wired_netif && glue && esp_netif_attach(wired_netif,glue)==ESP_OK &&
        esp_eth_start(driver)==ESP_OK;
}
#endif

void ethernet_start(void) {
#if BOARD_ETH
    eth_started=start_w5500();
    if (!eth_started) ESP_LOGE("board","W5500 unavailable, keeping Wi-Fi");
#endif
}

#define CHANNEL_COUNT (BOARD_INPUTS+BOARD_OUTPUTS)
static const struct { int pin, low; } wiring[]=BOARD_CHANNELS;
typedef struct {
    char name[25];
    uint8_t enabled, invert, pin, output, low;
} channel_t;
static channel_t channels[16];
static bool levels[16];
static nvs_handle_t store;
static unsigned revision;

static bool valid_name(const char *name) {
    return name && *name && strlen(name)<=24 &&
        strspn(name,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")==strlen(name);
}

void hardware_init(nvs_handle_t storage) {
    store=storage;
    memset(levels,0,sizeof(levels));
    // Keep the transceiver in receive mode even if the UART is disabled.
    if (BOARD_RS485_DE>=0) {
        ESP_ERROR_CHECK(gpio_set_level(BOARD_RS485_DE,0));
        ESP_ERROR_CHECK(gpio_set_direction(BOARD_RS485_DE,GPIO_MODE_OUTPUT));
    }
    channel_t saved[16];
    size_t size=sizeof(saved);
    bool loaded=nvs_get_blob(store,"digital",saved,&size)==ESP_OK && size==sizeof(saved);
    for (int i=0;i<CHANNEL_COUNT;i++) {
        channel_t *c=&channels[i];
        c->pin=wiring[i].pin;
        c->low=wiring[i].low;
        c->output=i>=BOARD_INPUTS;
        c->enabled=!c->output;
        snprintf(c->name,sizeof(c->name),"%s%d",c->output?"DO":"DI",1+i-(c->output?BOARD_INPUTS:0));
        if (loaded && saved[i].pin==c->pin && saved[i].output==c->output && saved[i].low==c->low &&
            !saved[i].name[24] && valid_name(saved[i].name) && saved[i].enabled<=1 && saved[i].invert<=1)
            *c=saved[i];
        if (c->output) ESP_ERROR_CHECK(gpio_set_level(c->pin,c->low));
        gpio_config_t cfg={.pin_bit_mask=1ULL<<c->pin,.mode=c->output?GPIO_MODE_OUTPUT:GPIO_MODE_INPUT};
        ESP_ERROR_CHECK(gpio_config(&cfg));
    }
}

// All access after initialization is serialized by the authenticated HTTP server.
bool hardware_apply(cJSON *request) {
    if (!cJSON_IsObject(request) || !CHANNEL_COUNT ||
        cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(request,"revision"))!=revision) return false;
    cJSON *list=cJSON_GetObjectItemCaseSensitive(request,"channels");
    if (!list) {
        cJSON *index=cJSON_GetObjectItemCaseSensitive(request,"index");
        cJSON *state=cJSON_GetObjectItemCaseSensitive(request,"state");
        if (!cJSON_IsNumber(index) || index->valuedouble!=index->valueint || !cJSON_IsBool(state)) return false;
        int i=index->valueint;
        if (i<BOARD_INPUTS || i>=CHANNEL_COUNT || !channels[i].enabled) return false;
        bool on=cJSON_IsTrue(state);
        if (gpio_set_level(channels[i].pin,on^channels[i].low)!=ESP_OK) return false;
        levels[i]=on;
    } else {
        if (!cJSON_IsArray(list) || cJSON_GetArraySize(list)!=CHANNEL_COUNT) return false;
        channel_t next[16];
        memcpy(next,channels,sizeof(next));
        for (int i=0;i<CHANNEL_COUNT;i++) {
            cJSON *row=cJSON_GetArrayItem(list,i);
            const char *name=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row,"name"));
            cJSON *en=cJSON_GetObjectItemCaseSensitive(row,"enabled");
            cJSON *inv=cJSON_GetObjectItemCaseSensitive(row,"invert");
            if (!valid_name(name) || !cJSON_IsBool(en) || !cJSON_IsBool(inv) ||
                (next[i].output && cJSON_IsTrue(inv))) return false;
            for (int j=0;j<i;j++) if (!strcmp(name,next[j].name)) return false;
            strcpy(next[i].name,name);
            next[i].enabled=cJSON_IsTrue(en);
            next[i].invert=cJSON_IsTrue(inv);
        }
        if (nvs_set_blob(store,"digital",next,sizeof(next))!=ESP_OK || nvs_commit(store)!=ESP_OK) return false;
        for (int i=BOARD_INPUTS;i<CHANNEL_COUNT;i++) if (!next[i].enabled) {
            ESP_ERROR_CHECK(gpio_set_level(next[i].pin,next[i].low));
            levels[i]=false;
        }
        memcpy(channels,next,sizeof(next));
    }
    revision++;
    return true;
}

void hardware_status(cJSON *root) {
    cJSON *hw=cJSON_AddObjectToObject(root,"hardware");
    cJSON_AddStringToObject(hw,"name",BOARD_NAME);
    cJSON_AddBoolToObject(hw,"ethernet",BOARD_ETH);
    cJSON_AddBoolToObject(hw,"started",eth_started);
    cJSON_AddNumberToObject(hw,"revision",revision);
    cJSON_AddNumberToObject(hw,"key",BOARD_KEY);
    cJSON *ports=cJSON_AddArrayToObject(hw,"serial");
    for (int i=0;i<2;i++) {
        const serial_hw_t *h=serial_hw+i;
        if (h->uart<0) { cJSON_AddItemToArray(ports,cJSON_CreateNull()); continue; }
        cJSON *p=cJSON_CreateObject();
        cJSON_AddItemToArray(ports,p);
        cJSON_AddNumberToObject(p,"uart",h->uart);
        cJSON_AddNumberToObject(p,"tx",h->tx);
        cJSON_AddNumberToObject(p,"rx",h->rx);
        cJSON_AddNumberToObject(p,"de",h->de);
    }
    cJSON *list=cJSON_AddArrayToObject(hw,"channels");
    for (int i=0;i<CHANNEL_COUNT;i++) {
        const channel_t *c=channels+i;
        cJSON *row=cJSON_CreateObject();
        cJSON_AddItemToArray(list,row);
        cJSON_AddStringToObject(row,"name",c->name);
        cJSON_AddNumberToObject(row,"pin",c->pin);
        cJSON_AddBoolToObject(row,"output",c->output);
        cJSON_AddBoolToObject(row,"enabled",c->enabled);
        cJSON_AddBoolToObject(row,"invert",c->invert);
        cJSON_AddBoolToObject(row,"low",c->low);
        if (!c->enabled) cJSON_AddNullToObject(row,"state");
        else cJSON_AddBoolToObject(row,"state",c->output ? levels[i] : gpio_get_level(c->pin)^c->low^c->invert);
    }
}
