// HY0020 experimental read-only Type 2 Tag, using the pinned Nordic nrfx driver.
// ArduinoCore-primo NFC/Type 2 HAL was consulted for the layering and lifecycle.
// No Arduino sources or legacy precompiled NFC library are included.
#include "py/runtime.h"
#include "py/mperrno.h"
#include "mphalport.h"
#include "nrfx_nfct.h"
#include "nrfx_timer.h"
#include "nrf_soc.h"
#include "ble_drv.h"
#include "t2t.h"

static uint8_t tag[T2T_SIZE];
static uint8_t rx[32] __attribute__((aligned(4)));
static uint8_t tx[16] __attribute__((aligned(4)));
static volatile bool active;
static volatile bool field;
static volatile bool selected;
static bool payload_set;
static bool clock_requested;
static const nrfx_timer_t timer4 = NRFX_TIMER_INSTANCE(4);

bool hy0020_nfc_active(void) {
    return active;
}

static void arm_rx(void) {
    const nrfx_nfct_data_desc_t desc = { .p_data = rx, .data_size = sizeof(rx) };
    (void)nrfx_nfct_rx(&desc);
}

static void on_nfc(const nrfx_nfct_evt_t *event) {
    if (!active) {
        return;
    }
    switch (event->evt_id) {
        case NRFX_NFCT_EVT_FIELD_DETECTED:
            field = true;
            selected = false;
            nrfx_nfct_state_force(NRFX_NFCT_STATE_ACTIVATED);
            break;
        case NRFX_NFCT_EVT_FIELD_LOST:
            field = false;
            selected = false;
            nrfx_nfct_autocolres_enable();
            nrfx_nfct_state_force(NRFX_NFCT_STATE_SENSING);
            break;
        case NRFX_NFCT_EVT_SELECTED:
            selected = true;
            arm_rx();
            break;
        case NRFX_NFCT_EVT_RX_FRAMEEND: {
            if (!selected) {
                break;
            }
            if (event->params.rx_frameend.rx_status) {
                arm_rx();
                break;
            }
            const nrfx_nfct_data_desc_t *data = &event->params.rx_frameend.rx_data;
            if (data->data_size == 2 && rx[0] == 0x50 && rx[1] == 0) {
                selected = false;
                nrfx_nfct_init_substate_force(NRFX_NFCT_ACTIVE_STATE_SLEEP);
                break;
            }
            if (data->data_size == 2 && rx[0] == 0x30 && t2t_read(tag, rx[1], tx)) {
                const nrfx_nfct_data_desc_t response = { .p_data = tx, .data_size = sizeof(tx) };
                if (nrfx_nfct_tx(&response, NRF_NFCT_FRAME_DELAY_MODE_WINDOWGRID) != NRFX_SUCCESS) {
                    arm_rx();
                }
            } else {
                // Invalid page, write, or unsupported command: 4-bit NAK.
                tx[0] = 0;
                const nrfx_nfct_data_desc_t response = { .p_data = tx, .data_size = 4 };
                if (nrfx_nfct_bits_tx(&response, NRF_NFCT_FRAME_DELAY_MODE_WINDOWGRID) != NRFX_SUCCESS) {
                    arm_rx();
                }
            }
            break;
        }
        case NRFX_NFCT_EVT_TX_FRAMEEND:
        case NRFX_NFCT_EVT_ERROR:
            if (selected) {
                arm_rx();
            }
            break;
        default:
            break;
    }
}

void hy0020_nfc_stop(void) {
    if (active) {
        active = false;
        nrfx_nfct_uninit();
        // nRF52832 anomaly 116: reset peripheral to release its HFCLK
        // request even if stop occurs before a field-lost event.
        volatile uint32_t *power = (volatile uint32_t *)0x40005ffc;
        *power = 0;
        (void)*power;
        *power = 1;
    }
    field = false;
    selected = false;
    if (clock_requested) {
        (void)sd_clock_hfclk_release();
        clock_requested = false;
    }
}

static mp_obj_t nfc_init(void) {
    if (active) {
        mp_raise_OSError(MP_EBUSY);
    }
    t2t_set_ndef(tag, NULL, 0);
    payload_set = true;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_init_obj, nfc_init);

static mp_obj_t nfc_set_ndef(mp_obj_t value) {
    if (active) {
        mp_raise_OSError(MP_EBUSY);
    }
    mp_buffer_info_t buf;
    mp_get_buffer_raise(value, &buf, MP_BUFFER_READ);
    if (!t2t_set_ndef(tag, buf.buf, buf.len)) {
        mp_raise_ValueError(MP_ERROR_TEXT("NDEF too long (max 141 bytes)"));
    }
    payload_set = true;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(nfc_set_ndef_obj, nfc_set_ndef);

static mp_obj_t nfc_start(void) {
    if (active) {
        return mp_const_none;
    }
    // An existing machine.Timer(4) must be explicitly deinitialised first.
    if (nrfx_timer_init_check(&timer4)) {
        mp_raise_OSError(MP_EBUSY);
    }
    if ((NRF_UICR->NFCPINS & 1u) == 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("NFC pins disabled; call machine.nfc_pins(True)"));
    }
    // Keep the crystal running during this experimental session. Request it
    // via S132, never via direct CLOCK writes while the SoftDevice owns it.
    if (!ble_drv_stack_enabled() && ble_drv_stack_enable() != NRF_SUCCESS) {
        mp_raise_OSError(MP_EIO);
    }
    if (sd_clock_hfclk_request() != NRF_SUCCESS) {
        mp_raise_OSError(MP_EIO);
    }
    clock_requested = true;
    uint32_t running = 0;
    for (unsigned i = 0; i < 200 && !running; i++) {
        if (sd_clock_hfclk_is_running(&running) != NRF_SUCCESS) {
            hy0020_nfc_stop();
            mp_raise_OSError(MP_EIO);
        }
        if (!running) {
            mp_hal_delay_us(100);
        }
    }
    if (!running) {
        hy0020_nfc_stop();
        mp_raise_OSError(MP_ETIMEDOUT);
    }
    const nrfx_nfct_config_t config = {
        .rxtx_int_mask = NRFX_NFCT_EVT_RX_FRAMEEND | NRFX_NFCT_EVT_TX_FRAMEEND | NRF_NFCT_INT_RXERROR_MASK,
        .cb = on_nfc,
        .irq_priority = 6,
    };
    if (nrfx_nfct_init(&config) != NRFX_SUCCESS) {
        if (nrfx_nfct_init_check()) {
            nrfx_nfct_uninit();
        }
        hy0020_nfc_stop();
        mp_raise_OSError(MP_EIO);
    }
    active = true;
    uint8_t uid[7];
    const nrfx_nfct_param_t id = {
        .id = NRFX_NFCT_PARAM_ID_NFCID1,
        .data.nfcid1 = { .p_id = uid, .id_size = sizeof(uid) },
    };
    const nrfx_nfct_param_t protocol = {
        .id = NRFX_NFCT_PARAM_ID_SEL_RES,
        .data.sel_res_protocol = NRF_NFCT_SELRES_PROTOCOL_T2T,
    };
    if (nrfx_nfct_nfcid1_default_bytes_get(uid, sizeof(uid)) != NRFX_SUCCESS ||
        nrfx_nfct_parameter_set(&id) != NRFX_SUCCESS ||
        nrfx_nfct_parameter_set(&protocol) != NRFX_SUCCESS) {
        hy0020_nfc_stop();
        mp_raise_OSError(MP_EIO);
    }
    t2t_header(tag, uid);
    if (!payload_set) {
        t2t_set_ndef(tag, NULL, 0);
    }
    nrfx_nfct_autocolres_enable();
    nrfx_nfct_enable();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_start_obj, nfc_start);

static mp_obj_t nfc_stop(void) {
    hy0020_nfc_stop();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_stop_obj, nfc_stop);

static mp_obj_t nfc_field_present(void) {
    return mp_obj_new_bool(field);
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_field_present_obj, nfc_field_present);

static const mp_rom_map_elem_t nfc_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_nfc) },
    { MP_ROM_QSTR(MP_QSTR_init), MP_ROM_PTR(&nfc_init_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_ndef), MP_ROM_PTR(&nfc_set_ndef_obj) },
    { MP_ROM_QSTR(MP_QSTR_start), MP_ROM_PTR(&nfc_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_stop), MP_ROM_PTR(&nfc_stop_obj) },
    { MP_ROM_QSTR(MP_QSTR_field_present), MP_ROM_PTR(&nfc_field_present_obj) },
};
static MP_DEFINE_CONST_DICT(nfc_globals, nfc_globals_table);
const mp_obj_module_t nfc_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&nfc_globals,
};
MP_REGISTER_MODULE(MP_QSTR_nfc, nfc_module);
