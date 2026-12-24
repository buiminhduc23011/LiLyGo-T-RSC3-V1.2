#pragma once
#include <stdint.h>
#include <stdbool.h>
// Zero permits forwarding. Other values are Modbus exception codes.
int mb_policy(const uint8_t *request, int first, int last, bool read_only);
uint16_t mb_crc(const uint8_t *p, int n);
int mb_response_size(const uint8_t *request, int size);
bool mb_valid(const uint8_t *request, const uint8_t *reply, int size, int expected);
