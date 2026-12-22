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
    t2t_header(mem, uid);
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
    t2t_header(mem, custom);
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
    return 0;
}
