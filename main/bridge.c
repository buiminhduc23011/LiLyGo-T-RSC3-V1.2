#include "bridge.h"
#include "modbus.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "esp_log.h"
#include <errno.h>

atomic_uint lan_ip;
#define WAIT(ms) vTaskDelay(pdMS_TO_TICKS(ms))

static bool send_all(int fd, const uint8_t *buf, int n) {
    while (n) {
        int k = send(fd, buf, n, 0);
        if (k <= 0) return false;
        buf += k;
        n -= k;
    }
    return true;
}

static bool write_bus(bridge_t *b, uint8_t *buf, int n) {
    int k = uart_write_bytes(b->id, buf, n);
    if (k != n || uart_wait_tx_done(b->id, pdMS_TO_TICKS(5500)) != ESP_OK) {
        b->errors++;
        return false;
    }
    b->tx += n;
    return true;
}

static bool transact(bridge_t *b, int fd, uint8_t *packet, int len) {
    uint8_t *req = packet + 6;
    uint8_t reply[262];
    uint8_t *rtu = reply + 6;
    memcpy(reply, packet, 6);
    int expected = mb_response_size(req, len);
    int n = 0;
    if (expected) {
        uint16_t crc = mb_crc(req, len);
        req[len] = crc;
        req[len+1] = crc >> 8;
        // Keep a quiet interval between RTU transactions, including 1200 baud.
        WAIT(10 + 44000 / b->cfg.baud);
        uart_flush_input(b->id);
        if (!write_bus(b, req, len+2)) return false;
        int64_t deadline = esp_timer_get_time() + 1000000 + 12000000LL * expected / b->cfg.baud;
        while (n < expected && esp_timer_get_time() < deadline) {
            int k = uart_read_bytes(b->id, rtu+n, (n<2 ? 2 : expected)-n, pdMS_TO_TICKS(50));
            if (k < 0) break;
            n += k;
            b->rx += k;
            if (n >= 2 && (rtu[1] & 128)) expected = 5;
        }
    }
    if (!expected || !mb_valid(req, rtu, n, expected)) {
        b->errors++;
        rtu[0] = req[0];
        rtu[1] = req[1] | 128;
        rtu[2] = expected ? 11 : (req[1] >= 1 && req[1] <= 6) || req[1]==15 || req[1]==16 ? 3 : 1;
        n = 3;
    } else n -= 2;
    reply[4] = 0;
    reply[5] = n;
    return send_all(fd, reply, 6+n);
}

static void serve(bridge_t *b, int fd, unsigned ip) {
    uint8_t buf[512];
    int have = 0, need = 6;
    int64_t last = esp_timer_get_time();
    uart_flush_input(b->id);
    while (lan_ip == ip && esp_timer_get_time() - last < 120000000) {
        int n = recv(fd, buf+have, b->cfg.mode == 1 ? sizeof(buf) : need-have, MSG_DONTWAIT);
        if (!n || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) return;
        if (n > 0) {
            last = esp_timer_get_time();
            if (b->cfg.mode == 1) {
                if (!write_bus(b, buf, n)) return;
            } else {
                have += n;
                if (have == 6) {
                    int len = 256 * buf[4] + buf[5];
                    if (buf[2] || buf[3] || len < 2 || len > 254) {
                        b->errors++;
                        return;
                    }
                    need = len + 6;
                } else if (have == need) {
                    if (!transact(b, fd, buf, need-6)) return;
                    have = 0;
                    need = 6;
                }
            }
        }
        if (b->cfg.mode == 1) {
            int k = uart_read_bytes(b->id, buf, sizeof(buf), n > 0 ? 0 : 1);
            if (k > 0) {
                b->rx += k;
                if (!send_all(fd, buf, k)) return;
                last = esp_timer_get_time();
            }
        } else if (n < 0) WAIT(10);
    }
}

static void listener(void *arg) {
    bridge_t *b = arg;
    while (true) {
        WAIT(500);
        unsigned ip = lan_ip;
        if (!ip) continue;
        struct sockaddr_in addr = {.sin_family=AF_INET, .sin_port=htons(b->cfg.port), .sin_addr.s_addr=ip};
        int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s < 0) continue;
        int yes = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) || listen(s, 1)) {
            b->errors++;
            close(s);
            continue;
        }
        fcntl(s, F_SETFL, O_NONBLOCK);
        b->ready = 1;
        while (ip == lan_ip) {
            int fd = accept(s, NULL, NULL);
            if (fd < 0) { WAIT(50); continue; }
            struct timeval tv = {.tv_sec=2};
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
            b->active = 1;
            serve(b, fd, ip);
            b->active = 0;
            close(fd);
        }
        b->ready = 0;
        close(s);
    }
}

void start_bridge(bridge_t *b) {
    if (!b->cfg.mode) return;
    uart_config_t cfg = {
        .baud_rate=b->cfg.baud, .data_bits=UART_DATA_8_BITS,
        .parity=b->cfg.parity == 1 ? UART_PARITY_EVEN : b->cfg.parity == 2 ? UART_PARITY_ODD : UART_PARITY_DISABLE,
        .stop_bits=b->cfg.stop == 2 ? UART_STOP_BITS_2 : UART_STOP_BITS_1,
        .source_clk=UART_SCLK_DEFAULT
    };
    int id = b->id;
    ESP_ERROR_CHECK(uart_driver_install(id, 4096, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(id, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(id, id ? 10 : 0, id ? 3 : 1, id ? 5 : -1, -1));
    if (id) ESP_ERROR_CHECK(uart_set_mode(id, UART_MODE_RS485_HALF_DUPLEX));
    if (xTaskCreate(listener, id ? "rs485" : "rs232", 5120, b, 6, NULL) != pdPASS) abort();
}
