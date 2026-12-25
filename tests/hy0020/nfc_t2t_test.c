#include <assert.h>
#include "../../boards/nrf52/hy0020/nfc/t2t.h"
int main(void) {
    uint8_t mem[T2T_SIZE] = {0};
    uint8_t uid[7] = {4, 1, 2, 3, 4, 5, 6};
    assert(t2t_uid_valid(uid, sizeof(uid)));
    assert(!t2t_uid_valid(uid, 4));
    assert(!t2t_uid_valid(uid, 8));
    uid[3] = 0x88;
    assert(!t2t_uid_valid(uid, sizeof(uid)));
    uid[3] = 3;
    uint8_t factory[T2T_UID_SIZE];
    t2t_factory_uid(0x0034125f, 0xbc9a7856, factory);
    const uint8_t expected_factory[] = {0x5f, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    assert(memcmp(factory, expected_factory, T2T_UID_SIZE) == 0);
    t2t_factory_uid(0x0034125f, 0xbc9a7888, factory);
    assert(factory[3] == 0x99);
    uint8_t payload[T2T_NDEF_MAX];
    memset(payload, 0x55, sizeof(payload));
    t2t_header(mem, uid, false);
    assert(mem[3] == (0x88 ^ 4 ^ 1 ^ 2));
    assert(mem[8] == (3 ^ 4 ^ 5 ^ 6));
    assert(mem[12] == 0xe1 && mem[14] == 18 && mem[15] == 0x0f);
    assert(t2t_set_ndef(mem, payload, sizeof(payload)));
    assert(mem[16] == 3 && mem[17] == sizeof(payload) && mem[T2T_SIZE-1] == 0xfe);
    assert(!t2t_set_ndef(mem, payload, sizeof(payload)+1));
    uint8_t response[16];
    assert(t2t_read(mem, 39, response));
    assert(response[3] == 0xfe && response[4] == uid[0]);
    const uint8_t custom[] = {0x5f, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    t2t_header(mem, custom, false);
    assert(t2t_read(mem, 0, response));
    assert(memcmp(response, custom, 3) == 0);
    assert(memcmp(response + 4, custom + 3, 4) == 0);
    assert(response[3] == (0x88 ^ 0x5f ^ 0x11 ^ 0x22));
    assert(response[8] == (0x33 ^ 0x44 ^ 0x55 ^ 0x66));
    assert(mem[16] == 3 && mem[18] == 0x55); // header update leaves NDEF intact
    assert(!t2t_read(mem, 40, response));
    assert(!t2t_read(mem, 255, response));
    assert(t2t_set_ndef(mem, NULL, 0));
    assert(mem[17] == 0 && mem[18] == 0xfe && mem[19] == 0);
    t2t_header(mem, custom, true);
    assert(mem[10] == 0 && mem[11] == 0 && mem[15] == 0);
    t2t_compat_t compat = {0};
    bool changed;
    const uint8_t a2[] = {0xa2, 4, 0xde, 0xad, 0xbe, 0xef};
    assert(t2t_command(mem, false, &compat, a2, sizeof(a2), 0, response, &changed) == T2T_NAK && !changed);
    assert(t2t_command(mem, true, &compat, a2, sizeof(a2), 1, response, &changed) == T2T_ACK && changed);
    assert(memcmp(mem + 16, a2 + 2, 4) == 0);
    const uint8_t a0[] = {0xa0, 39};
    uint8_t frame[16] = {1, 2, 3, 4, 5, 6, 7, 8};
    assert(t2t_command(mem, true, &compat, a0, 2, 10, response, &changed) == T2T_ACK && !changed);
    assert(compat.pending && mem[156] == 0);
    assert(t2t_command(mem, true, &compat, frame, 16, 11, response, &changed) == T2T_ACK && changed);
    assert(!compat.pending && memcmp(mem + 156, frame, 4) == 0);
    assert(memcmp(mem, custom, 3) == 0);
    assert(t2t_command(mem, true, &compat, a0, 2, 20, response, &changed) == T2T_ACK);
    assert(t2t_command(mem, true, &compat, frame, 15, 21, response, &changed) == T2T_NAK && !changed);
    assert(!compat.pending);
    // Accept a four-byte second frame as a reader compatibility extension.
    const uint8_t short_a0[] = {0xa0, 4};
    const uint8_t short_frame[] = {0x11, 0x22, 0x33, 0x44};
    uint8_t expected_mem[T2T_SIZE];
    memcpy(expected_mem, mem, sizeof(mem));
    assert(t2t_command(mem, true, &compat, short_a0, 2, 30, response, &changed) == T2T_ACK && !changed);
    assert(compat.pending && memcmp(mem, expected_mem, sizeof(mem)) == 0);
    assert(t2t_command(mem, true, &compat, short_frame, sizeof(short_frame), 31, response, &changed) == T2T_ACK && changed);
    memcpy(expected_mem + 16, short_frame, sizeof(short_frame));
    assert(!compat.pending && memcmp(mem, expected_mem, sizeof(mem)) == 0);
    // All other lengths must leave memory unchanged and clear pending.
    const uint8_t malformed[17] = {0};
    for (size_t len = 0; len <= sizeof(malformed); ++len) {
        if (len == 4 || len == 16) {
            continue;
        }
        assert(t2t_command(mem, true, &compat, short_a0, 2, 40, response, &changed) == T2T_ACK && !changed);
        assert(t2t_command(mem, true, &compat, malformed, len, 41, response, &changed) == T2T_NAK && !changed);
        assert(!compat.pending && memcmp(mem, expected_mem, sizeof(mem)) == 0);
    }
    assert(t2t_command(mem, true, &compat, short_a0, 2, 50, response, &changed) == T2T_ACK && !changed);
    assert(t2t_command(mem, false, &compat, short_frame, sizeof(short_frame), 51, response, &changed) == T2T_NAK && !changed);
    assert(!compat.pending && memcmp(mem, expected_mem, sizeof(mem)) == 0);
    assert(t2t_command(mem, true, &compat, short_a0, 2, 60, response, &changed) == T2T_ACK && !changed);
    assert(t2t_command(mem, true, &compat, short_frame, sizeof(short_frame), 160, response, &changed) == T2T_NAK && !changed);
    assert(!compat.pending && memcmp(mem, expected_mem, sizeof(mem)) == 0);
    assert(t2t_command(mem, true, &compat, a0, 2, 100, response, &changed) == T2T_ACK);
    assert(t2t_command(mem, true, &compat, frame, 16, 200, response, &changed) == T2T_NAK && !changed);
    assert(t2t_command(mem, true, &compat, a0, 2, UINT32_MAX - 10, response, &changed) == T2T_ACK);
    assert(t2t_command(mem, true, &compat, frame, 16, 5, response, &changed) == T2T_ACK && changed);
    const uint8_t invalid_a0[] = {0xa0, 3};
    const uint8_t invalid_a2[] = {0xa2, 40, 1, 2, 3, 4};
    assert(t2t_command(mem, true, &compat, invalid_a0, 2, 0, response, &changed) == T2T_NAK);
    assert(t2t_command(mem, true, &compat, invalid_a2, 6, 0, response, &changed) == T2T_NAK);
    assert(!t2t_write(mem, 3, frame, 4));
    assert(!t2t_write(mem, 39, frame, 8));
    assert(!t2t_write(mem, 4, frame, 3));
    assert(!t2t_busy_at(false, 0, 0));
    assert(t2t_busy_at(true, 100, 199));
    assert(!t2t_busy_at(true, 100, 200));
    assert(t2t_busy_at(true, UINT32_MAX - 49, 49));
    assert(!t2t_busy_at(true, UINT32_MAX - 49, 50));
    // RTC overflow housekeeping clears stale pending before a full ms wrap.
    bool pending = t2t_busy_at(true, 100, 512000);
    assert(!t2t_busy_at(pending, 100, 101));
    assert(t2t_busy_at(true, 511950, 512000));
    return 0;
}
