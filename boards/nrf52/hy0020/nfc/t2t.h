// Minimal read-only NFC Forum Type 2 Tag memory image.
#ifndef HY0020_T2T_H
#define HY0020_T2T_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define T2T_DATA_SIZE 144
#define T2T_SIZE (16 + T2T_DATA_SIZE)
#define T2T_NDEF_MAX (T2T_DATA_SIZE - 3)

static inline void t2t_header(uint8_t *mem, const uint8_t uid[7]) {
    memcpy(mem, uid, 3);
    mem[3] = 0x88 ^ uid[0] ^ uid[1] ^ uid[2];
    memcpy(mem + 4, uid + 3, 4);
    mem[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
    mem[9] = 0x48;
    mem[10] = 0xff;
    mem[11] = 0xff;
    mem[12] = 0xe1;
    mem[13] = 0x10;
    mem[14] = T2T_DATA_SIZE / 8;
    mem[15] = 0x0f; // read freely, no writes
}

static inline bool t2t_set_ndef(uint8_t *mem, const uint8_t *data, size_t len) {
    if (len > T2T_NDEF_MAX) {
        return false;
    }
    memset(mem + 16, 0, T2T_DATA_SIZE);
    mem[16] = 0x03;
    mem[17] = (uint8_t)len;
    if (len) {
        memcpy(mem + 18, data, len);
    }
    mem[18 + len] = 0xfe;
    return true;
}

static inline bool t2t_read(const uint8_t *mem, uint8_t page, uint8_t out[16]) {
    if (page >= T2T_SIZE / 4) {
        return false;
    }
    for (size_t i = 0; i < 16; ++i) {
        out[i] = mem[(page * 4 + i) % T2T_SIZE];
    }
    return true;
}
#endif
