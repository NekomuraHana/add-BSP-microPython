// Minimal page-addressed NFC Forum Type 2 Tag memory image.
#ifndef HY0020_T2T_H
#define HY0020_T2T_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define T2T_UID_SIZE 7
#define T2T_DATA_SIZE 144
#define T2T_SIZE (16 + T2T_DATA_SIZE)
#define T2T_PAGE_SIZE 4
#define T2T_FIRST_USER_PAGE 4
#define T2T_PAGE_COUNT (T2T_SIZE / T2T_PAGE_SIZE)
#define T2T_IDLE_MS 100u
#define T2T_NDEF_MAX (T2T_DATA_SIZE - 3)

// Double-size NFCID1: byte index 3 must not be the Cascade Tag (0x88).
static inline bool t2t_uid_valid(const uint8_t *uid, size_t len) {
    return len == T2T_UID_SIZE && uid[3] != 0x88;
}

// Factory NFCID1 from nRF52832 NFC.TAGHEADER0/1, in on-air order.
// Nordic anomaly 181: change an invalid factory UID byte 3 from 0x88 to 0x99.
static inline void t2t_factory_uid(uint32_t h0, uint32_t h1, uint8_t uid[T2T_UID_SIZE]) {
    for (size_t i = 0; i < 3; ++i) {
        uid[i] = (uint8_t)(h0 >> (8u * i));
    }
    for (size_t i = 0; i < 4; ++i) {
        uid[3 + i] = (uint8_t)(h1 >> (8u * i));
    }
    if (uid[3] == 0x88) {
        uid[3] |= 0x11;
    }
}

static inline void t2t_header(uint8_t *mem, const uint8_t uid[T2T_UID_SIZE], bool writable) {
    memcpy(mem, uid, 3);
    mem[3] = 0x88 ^ uid[0] ^ uid[1] ^ uid[2];
    memcpy(mem + 4, uid + 3, 4);
    mem[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
    mem[9] = 0x48;
    mem[10] = writable ? 0 : 0xff;
    mem[11] = writable ? 0 : 0xff;
    mem[12] = 0xe1;
    mem[13] = 0x10;
    mem[14] = T2T_DATA_SIZE / 8;
    mem[15] = writable ? 0x00 : 0x0f; // RF access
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

// Direct page access, unlike RF READ (which returns four wrapping pages).
static inline bool t2t_range_valid(size_t page, size_t count, bool write) {
    return page < T2T_PAGE_COUNT && count > 0 && count <= T2T_PAGE_COUNT - page
        && (!write || page >= T2T_FIRST_USER_PAGE);
}

static inline bool t2t_write(uint8_t *mem, size_t page, const uint8_t *data, size_t len) {
    if (len % T2T_PAGE_SIZE || !t2t_range_valid(page, len / T2T_PAGE_SIZE, true)) {
        return false;
    }
    memcpy(mem + page * T2T_PAGE_SIZE, data, len);
    return true;
}

typedef struct {
    volatile bool pending;
    uint8_t page;
    uint32_t started_ms;
} t2t_compat_t;

typedef enum {
    T2T_NAK = 0,
    T2T_ACK = 0xA,
    T2T_READ = 0x30,
} t2t_result_t;

// Called on valid received frames except HALT. A0 requires an address frame
// followed by 16 bytes (or 4 for reader compatibility); only bytes 0..3
// update the selected page.
static inline t2t_result_t t2t_command(uint8_t *mem, bool writable, t2t_compat_t *compat,
    const uint8_t *rx, size_t len, uint32_t now, uint8_t out[16], bool *changed) {
    *changed = false;
    if (compat->pending && (uint32_t)(now - compat->started_ms) >= T2T_IDLE_MS) {
        compat->pending = false;
    }
    if (compat->pending) {
        compat->pending = false;
        if ((len != 16 && len != T2T_PAGE_SIZE) || !writable) {
            return T2T_NAK;
        }
        *changed = t2t_write(mem, compat->page, rx, 4);
        return *changed ? T2T_ACK : T2T_NAK;
    }
    if (len == 2 && rx[0] == 0x30 && t2t_read(mem, rx[1], out)) {
        return T2T_READ;
    }
    if (writable && len == 6 && rx[0] == 0xa2) {
        *changed = t2t_write(mem, rx[1], rx + 2, 4);
        return *changed ? T2T_ACK : T2T_NAK;
    }
    if (writable && len == 2 && rx[0] == 0xa0 && t2t_range_valid(rx[1], 1, true)) {
        compat->page = rx[1];
        compat->started_ms = now;
        compat->pending = true;
        return T2T_ACK;
    }
    return T2T_NAK;
}

// Expire on demand or at RTC overflow, long before a 32-bit ms wrap.
static inline bool t2t_busy_at(bool pending, uint32_t last, uint32_t now) {
    return pending && (uint32_t)(now - last) < T2T_IDLE_MS;
}
#endif
