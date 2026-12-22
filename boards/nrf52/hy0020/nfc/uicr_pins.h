// nRF52832 UICR pin configuration algorithm, independent of the NVMC driver.
#ifndef HY0020_UICR_PINS_H
#define HY0020_UICR_PINS_H
#include <stdbool.h>
#include <stdint.h>

#define HY0020_NFCPINS_OFFSET 0x20cu
#define HY0020_NFCPINS_MASK 1u
// Retain every documented word: NRFFW[15], NRFHW[12], CUSTOMER[32],
// PSELRESET[2], APPROTECT, NFCPINS. Never program reserved addresses.
#define HY0020_UICR_WORDS 63u

typedef struct {
    uint32_t (*read)(unsigned offset);
    void (*write)(unsigned offset, uint32_t value);
    void (*erase)(void);
} hy0020_uicr_io_t;

static inline unsigned hy0020_uicr_offset(unsigned index) {
    return index < 59u ? 0x14u + 4u * index : 0x200u + 4u * (index - 59u);
}

static inline bool hy0020_uicr_nfc_enabled(uint32_t word) {
    return (word & HY0020_NFCPINS_MASK) != 0;
}

// Caller owns exclusive NVMC access. Verify all documented words after erase.
static inline bool hy0020_uicr_change(const hy0020_uicr_io_t *io, bool nfc) {
    uint32_t old = io->read(HY0020_NFCPINS_OFFSET);
    if (hy0020_uicr_nfc_enabled(old) == nfc) {
        return true;
    }
    if (!nfc) {
        const uint32_t target = old & ~HY0020_NFCPINS_MASK;
        io->write(HY0020_NFCPINS_OFFSET, target);
        return io->read(HY0020_NFCPINS_OFFSET) == target;
    }

    uint32_t saved[HY0020_UICR_WORDS];
    for (unsigned i = 0; i < HY0020_UICR_WORDS; ++i) {
        saved[i] = io->read(hy0020_uicr_offset(i));
    }
    saved[HY0020_UICR_WORDS - 1u] |= HY0020_NFCPINS_MASK;
    io->erase();
    for (unsigned i = 0; i < HY0020_UICR_WORDS; ++i) {
        if (saved[i] != UINT32_MAX) {
            io->write(hy0020_uicr_offset(i), saved[i]);
        }
    }
    for (unsigned i = 0; i < HY0020_UICR_WORDS; ++i) {
        if (io->read(hy0020_uicr_offset(i)) != saved[i]) {
            return false;
        }
    }
    return true;
}
#endif
