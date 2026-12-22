// HY0020 standalone-only machine.nfc_pins(): persistent UICR configuration.
#include "py/runtime.h"
#include "py/mperrno.h"
#include "nrf.h"
#include "nrf_sdm.h"
#include "uicr_pins.h"

extern bool hy0020_nfc_active(void);

static void nvmc_wait(void) {
    while (NRF_NVMC->READY == NVMC_READY_READY_Busy) {
    }
}

static void nvmc_config(uint32_t mode) {
    nvmc_wait();
    NRF_NVMC->CONFIG = mode;
    nvmc_wait();
}

static uint32_t uicr_read(unsigned offset) {
    return *(volatile const uint32_t *)(NRF_UICR_BASE + offset);
}

static void uicr_write(unsigned offset, uint32_t value) {
    nvmc_config(NVMC_CONFIG_WEN_Wen);
    *(volatile uint32_t *)(NRF_UICR_BASE + offset) = value;
    nvmc_wait();
    nvmc_config(NVMC_CONFIG_WEN_Ren);
}

static void uicr_erase(void) {
    nvmc_config(NVMC_CONFIG_WEN_Een);
    NRF_NVMC->ERASEUICR = 1;
    nvmc_wait();
    nvmc_config(NVMC_CONFIG_WEN_Ren);
}

static const hy0020_uicr_io_t uicr_io = {
    .read = uicr_read,
    .write = uicr_write,
    .erase = uicr_erase,
};

static mp_obj_t machine_nfc_pins(size_t n_args, const mp_obj_t *args) {
    const bool current = hy0020_uicr_nfc_enabled(NRF_UICR->NFCPINS);
    if (n_args == 0 || args[0] == mp_const_none) {
        return mp_obj_new_bool(current);
    }
    if (args[0] != mp_const_true && args[0] != mp_const_false) {
        mp_raise_TypeError(MP_ERROR_TEXT("expected bool or None"));
    }
    const bool requested = args[0] == mp_const_true;
    if (requested == current) {
        return mp_const_none;
    }

    // Never erase while NFC, an interrupt handler, or a watchdog is active.
    // Users must detach antenna before selecting GPIO.
    if (hy0020_nfc_active() || __get_IPSR() != 0 || __get_PRIMASK() != 0 ||
        NRF_WDT->RUNSTATUS != 0) {
        mp_raise_OSError(MP_EBUSY);
    }
    // S132 owns NVMC when enabled. Disable it before direct register access;
    // the imminent MCU reset also terminates any BLE activity.
    uint8_t enabled = 0;
    if (sd_softdevice_is_enabled(&enabled) != NRF_SUCCESS ||
        (enabled && sd_softdevice_disable() != NRF_SUCCESS)) {
        mp_raise_OSError(MP_EIO);
    }
    // Keep IRQ callbacks out of the erase/restore transaction.
    __disable_irq();
    const bool ok = hy0020_uicr_change(&uicr_io, requested);
    if (!ok) {
        __enable_irq();
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("UICR verify failed; SWD recovery required"));
    }
    // Latch the new pin mode with a hardware reset, not a VM soft reboot.
    NVIC_SystemReset();
}
MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(machine_nfc_pins_obj, 0, 1, machine_nfc_pins);
