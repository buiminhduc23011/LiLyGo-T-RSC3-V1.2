#pragma once
#include "driver/rmt_tx.h"
#include "driver/gpio.h"

static rmt_channel_handle_t strip;
static rmt_encoder_handle_t encoder;

static void indicator_init(void) {
    rmt_tx_channel_config_t config = {
        .gpio_num=4, .clk_src=RMT_CLK_SRC_DEFAULT, .resolution_hz=10000000,
        .mem_block_symbols=48, .trans_queue_depth=1
    };
    rmt_bytes_encoder_config_t bytes = {
        .bit0={.level0=1,.duration0=3,.level1=0,.duration1=9},
        .bit1={.level0=1,.duration0=8,.level1=0,.duration1=4},
        .flags.msb_first=1
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&config, &strip));
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&bytes, &encoder));
    ESP_ERROR_CHECK(rmt_enable(strip));
    gpio_config_t pins = {.pin_bit_mask=1ULL<<2, .mode=GPIO_MODE_INPUT, .pull_up_en=1};
    ESP_ERROR_CHECK(gpio_config(&pins));
    gpio_set_direction(5, GPIO_MODE_OUTPUT);
    gpio_set_level(5, 0);
}

static void light(uint8_t red, uint8_t green, uint8_t blue) {
    uint8_t data[] = {green,red,blue};
    rmt_transmit_config_t cfg = {0};
    ESP_ERROR_CHECK(rmt_transmit(strip, encoder, data, sizeof(data), &cfg));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(strip, -1));
}
