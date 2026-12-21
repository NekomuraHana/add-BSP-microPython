#include <assert.h>
#include "../../boards/nrf52/hy0020/nfc/t2t.h"
int main(void) {
    uint8_t mem[T2T_SIZE] = {0};
    uint8_t uid[7] = {4, 1, 2, 3, 4, 5, 6};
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
    assert(!t2t_read(mem, 40, response));
    assert(!t2t_read(mem, 255, response));
    assert(t2t_set_ndef(mem, NULL, 0));
    assert(mem[17] == 0 && mem[18] == 0xfe && mem[19] == 0);
    return 0;
}
