#pragma once
#include "board_config.h"
#include "soc/soc_caps.h"
#include "driver/rmt_tx.h"
#include "driver/gpio.h"

static rmt_channel_handle_t strip;
static rmt_encoder_handle_t encoder;

static void indicator_init(void) {
    if (BOARD_KEY>=0) {
        gpio_set_direction(BOARD_KEY,GPIO_MODE_INPUT);
        gpio_pullup_en(BOARD_KEY);
    }
    if (BOARD_RGB<0) return;
    rmt_tx_channel_config_t config = {
        .gpio_num=BOARD_RGB, .clk_src=RMT_CLK_SRC_DEFAULT, .resolution_hz=10000000,
        .mem_block_symbols=SOC_RMT_MEM_WORDS_PER_CHANNEL, .trans_queue_depth=1
    };
    rmt_bytes_encoder_config_t bytes = {
        .bit0={.level0=1,.duration0=3,.level1=0,.duration1=9},
        .bit1={.level0=1,.duration0=8,.level1=0,.duration1=4},
        .flags.msb_first=1
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&config, &strip));
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&bytes, &encoder));
    ESP_ERROR_CHECK(rmt_enable(strip));
}

static void light(uint8_t red, uint8_t green, uint8_t blue) {
    if (!strip) return;
    uint8_t data[] = {green,red,blue};
    rmt_transmit_config_t cfg = {0};
    ESP_ERROR_CHECK(rmt_transmit(strip, encoder, data, sizeof(data), &cfg));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(strip, -1));
}
