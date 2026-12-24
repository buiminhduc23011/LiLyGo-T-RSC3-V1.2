#include "modbus.h"
#include <string.h>

int mb_policy(const uint8_t *request, int first, int last, bool read_only) {
    if (request[0] < first || request[0] > last) return 0x0a;
    if (read_only && (request[1] < 1 || request[1] > 4)) return 0x01;
    return 0;
}

uint16_t mb_crc(const uint8_t *p, int n) {
    uint16_t crc = 0xffff;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
    }
    return crc;
}

// Input starts at unit ID and excludes CRC. Return RTU length including CRC.
int mb_response_size(const uint8_t *r, int n) {
    if (n < 6 || !r[0] || r[0] > 247) return 0;
    int q = 256 * r[4] + r[5];
    int addr = 256 * r[2] + r[3];
    if (r[1] != 5 && r[1] != 6 && (!q || addr + q > 65536)) return 0;
    switch (r[1]) {
        case 1: case 2: return n == 6 && q <= 2000 ? 5 + (q+7)/8 : 0;
        case 3: case 4: return n == 6 && q <= 125 ? 5 + 2*q : 0;
        case 5: return n == 6 && (q == 0 || q == 0xff00) ? 8 : 0;
        case 6: return n == 6 ? 8 : 0;
        case 15: case 16: {
            int bytes = r[1] == 15 ? (q+7)/8 : 2*q;
            return bytes <= 246 && n == bytes + 7 && r[6] == bytes ? 8 : 0;
        }
        default: return 0;
    }
}

bool mb_valid(const uint8_t *r, const uint8_t *a, int n, int expected) {
    if (n < 5 || a[0] != r[0] || mb_crc(a, n)) return false;
    if (a[1] == (r[1] | 128)) return n == 5;
    if (a[1] != r[1] || n != expected) return false;
    return r[1] <= 4 ? a[2] == n-5 : !memcmp(a, r, 6);
}
