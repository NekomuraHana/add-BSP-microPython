#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../boards/nrf52/hy0020/nfc/uicr_pins.h"

static uint32_t words[0x210 / 4];
static unsigned writes, erases;
static bool corrupt;
static uint32_t read_word(unsigned offset) {
    assert(offset % 4 == 0 && offset < sizeof(words));
    return words[offset / 4];
}
static void write_word(unsigned offset, uint32_t value) {
    assert((offset >= 0x14 && offset <= 0xfc) ||
        (offset >= 0x200 && offset <= 0x20c));
    words[offset / 4] &= value;
    ++writes;
}
static void erase(void) {
    memset(words, 0xff, sizeof(words));
    ++erases;
    if (corrupt) {
        // Simulate a stuck bit in a word that should remain erased.
        words[0x80 / 4] = 0;
    }
}

int main(void) {
    const hy0020_uicr_io_t io = {read_word, write_word, erase};
    memset(words, 0xff, sizeof(words));
    for (unsigned i = 0; i < HY0020_UICR_WORDS; ++i) {
        words[hy0020_uicr_offset(i) / 4] = 0xfff00000u | (i << 1) | 1u;
    }
    uint32_t expected[sizeof(words) / sizeof(words[0])];
    memcpy(expected, words, sizeof(words));

    assert(hy0020_uicr_change(&io, true));
    assert(writes == 0 && erases == 0);
    assert(hy0020_uicr_change(&io, false));
    assert(writes == 1 && erases == 0);
    expected[HY0020_NFCPINS_OFFSET / 4] &= ~1u;
    assert(memcmp(expected, words, sizeof(words)) == 0);
    assert(hy0020_uicr_change(&io, false));
    assert(writes == 1 && erases == 0);
    assert(hy0020_uicr_change(&io, true));
    expected[HY0020_NFCPINS_OFFSET / 4] |= 1u;
    assert(erases == 1 && memcmp(expected, words, sizeof(words)) == 0);
    assert(hy0020_uicr_change(&io, false));
    words[0x80 / 4] = UINT32_MAX;
    corrupt = true;
    assert(!hy0020_uicr_change(&io, true));
    puts("PASS: UICR pin mode, preservation, no-op and verify failure");
}
