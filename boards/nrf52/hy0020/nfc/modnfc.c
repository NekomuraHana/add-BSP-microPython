// HY0020 experimental shared-memory Type 2 Tag, using the pinned Nordic nrfx driver.
// ArduinoCore-primo NFC/Type 2 HAL was consulted for the layering and lifecycle.
// No Arduino sources or legacy precompiled NFC library are included.
#include "py/runtime.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "nrfx_nfct.h"
#include "nrf_ficr.h"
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
static bool writable;
static volatile bool access_pending;
static volatile uint32_t last_access_ms;
static volatile bool data_changed;
static t2t_compat_t compat;
// Temporary bring-up trace. No allocation, printing or additional IRQs in
// the RF path. Ring records are read only after nfc.stop().
#define NFC_TRACE_COUNT 64
#define NFC_TRACE_SIZE 16
static uint8_t trace_records[NFC_TRACE_COUNT][NFC_TRACE_SIZE];
static uint32_t trace_next;
static uint32_t trace_count;
static bool trace_enabled;
static bool trace_session_rx;

enum {
    TRACE_FIELD_ON = 1, TRACE_FIELD_OFF, TRACE_SELECTED, TRACE_RX,
    TRACE_RESULT, TRACE_TX_RETURN, TRACE_TX_END, TRACE_ERROR, TRACE_ARM,
};

static inline void trace_u32(uint8_t *p, uint32_t n) {
    p[0] = n;
    p[1] = n >> 8;
    p[2] = n >> 16;
    p[3] = n >> 24;
}

static void trace_event(uint8_t event, uint32_t value, size_t len,
    uint8_t first, uint8_t second) {
    if (!trace_enabled) {
        return;
    }
    // Idle polling can produce hundreds of FIELD/SELECT/ARM events and
    // overwrite a short transaction. Keep the first idle cycle, then only
    // log protocol traffic, errors, failed RX rearm and session boundaries
    // following traffic. RX/RESULT/TX are always retained.
    bool boundary = event == TRACE_FIELD_ON || event == TRACE_FIELD_OFF
        || event == TRACE_SELECTED;
    bool idle = boundary || (event == TRACE_ARM && value == NRFX_SUCCESS);
    if (event == TRACE_RX || event == TRACE_ERROR) {
        trace_session_rx = true;
    }
    bool keep = !idle || trace_count < 4 || trace_session_rx || compat.pending;
    if (boundary) {
        trace_session_rx = false;
    }
    if (!keep) {
        return;
    }
    uint8_t *rec = trace_records[trace_next];
    trace_next = (trace_next + 1) % NFC_TRACE_COUNT;
    if (trace_count < NFC_TRACE_COUNT) {
        trace_count++;
    }
    rec[0] = event;
    rec[1] = (selected ? 1 : 0) | (compat.pending ? 2 : 0) | (field ? 4 : 0);
    rec[2] = len;
    rec[3] = first;
    rec[4] = second;
    rec[5] = rec[6] = rec[7] = 0;
    trace_u32(rec + 8, value);
    trace_u32(rec + 12, NRF_RTC1->COUNTER);
}

static bool clock_requested;
static bool custom_uid;
static uint8_t configured_uid[T2T_UID_SIZE];
static const nrfx_timer_t timer4 = NRFX_TIMER_INSTANCE(4);

bool hy0020_nfc_active(void) {
    return active;
}

// RTC1 has higher IRQ priority than NFCT; its overflow hook may preempt it.
// Timestamp is stored before publishing pending, so expiration cannot erase a
// newly published access. Python protects checks and copies with PRIMASK.
static void note_access(uint32_t now) {
    last_access_ms = now;
    access_pending = true;
}

void hy0020_nfc_rtc_overflow(uint32_t now) {
    if (access_pending && !t2t_busy_at(true, last_access_ms, now)) {
        access_pending = false;
    }
    // A0's pending state is also expired by the same rare hook.
    if (compat.pending && (uint32_t)(now - compat.started_ms) >= T2T_IDLE_MS) {
        compat.pending = false;
    }
}

static bool busy_locked(void) {
    if (!t2t_busy_at(access_pending, last_access_ms, mp_hal_ticks_ms())) {
        access_pending = false;
        compat.pending = false;
    }
    return access_pending;
}

// Keep the default full-byte frame format outside short ACK/NAK TX.
// Use the HAL directly: the pinned nrfx HALY TX-config setter writes RXD.
static inline void standard_tx_frame(void) {
    nrf_nfct_tx_frame_config_set(NRF_NFCT, NRF_NFCT_TX_FRAME_CONFIG_SOF |
        NRF_NFCT_TX_FRAME_CONFIG_PARITY | NRF_NFCT_TX_FRAME_CONFIG_CRC16 |
        NRF_NFCT_TX_FRAME_CONFIG_DISCARD_START);
}

static void arm_rx(void) {
    standard_tx_frame();
    const nrfx_nfct_data_desc_t desc = { .p_data = rx, .data_size = sizeof(rx) };
    uint32_t rc = nrfx_nfct_rx(&desc);
    trace_event(TRACE_ARM, rc, 0, 0, 0);
}

static void on_nfc(const nrfx_nfct_evt_t *event) {
    if (!active) {
        return;
    }
    switch (event->evt_id) {
        case NRFX_NFCT_EVT_FIELD_DETECTED:
            trace_event(TRACE_FIELD_ON, 0, 0, 0, 0);
            field = true;
            selected = false;
            compat.pending = false;
            standard_tx_frame();
            nrfx_nfct_state_force(NRFX_NFCT_STATE_ACTIVATED);
            break;
        case NRFX_NFCT_EVT_FIELD_LOST:
            trace_event(TRACE_FIELD_OFF, 0, 0, 0, 0);
            field = false;
            selected = false;
            compat.pending = false;
            standard_tx_frame();
            nrfx_nfct_autocolres_enable();
            nrfx_nfct_state_force(NRFX_NFCT_STATE_SENSING);
            break;
        case NRFX_NFCT_EVT_SELECTED:
            trace_event(TRACE_SELECTED, 0, 0, 0, 0);
            selected = true;
            compat.pending = false;
            note_access(mp_hal_ticks_ms());
            arm_rx();
            break;
        case NRFX_NFCT_EVT_RX_FRAMEEND: {
            const nrfx_nfct_data_desc_t *data = &event->params.rx_frameend.rx_data;
            trace_event(TRACE_RX, event->params.rx_frameend.rx_status,
                data->data_size, data->data_size ? rx[0] : 0, data->data_size > 1 ? rx[1] : 0);
            if (!selected) {
                break;
            }
            if (event->params.rx_frameend.rx_status) {
                compat.pending = false;
                arm_rx();
                break;
            }
            uint32_t now = mp_hal_ticks_ms();
            note_access(now);
            if (data->data_size == 2 && rx[0] == 0x50 && rx[1] == 0) {
                selected = false;
                compat.pending = false;
                nrfx_nfct_init_substate_force(NRFX_NFCT_ACTIVE_STATE_SLEEP);
                break;
            }
            bool changed;
            // Protect the A0 state against the higher priority RTC overflow hook.
            uint32_t mask = __get_PRIMASK();
            __disable_irq();
            t2t_result_t result = t2t_command(tag, writable, &compat, rx, data->data_size, now, tx, &changed);
            if (changed) {
                data_changed = true;
            }
            __set_PRIMASK(mask);
            trace_event(TRACE_RESULT, result, data->data_size, changed, 0);
            if (result == T2T_READ) {
                standard_tx_frame();
                const nrfx_nfct_data_desc_t response = { .p_data = tx, .data_size = sizeof(tx) };
                uint32_t rc = nrfx_nfct_tx(&response, NRF_NFCT_FRAME_DELAY_MODE_WINDOWGRID);
                trace_event(TRACE_TX_RETURN, rc, 16, tx[0], tx[1]);
                if (rc != NRFX_SUCCESS) {
                    arm_rx();
                }
            } else {
                // A short frame needs SOF only: no parity, no CRC, discard
                // the unused high bits (LSB-first). bits_tx sets length only.
                nrf_nfct_tx_frame_config_set(NRF_NFCT, NRF_NFCT_TX_FRAME_CONFIG_SOF);
                tx[0] = (uint8_t)result;
                const nrfx_nfct_data_desc_t response = { .p_data = tx, .data_size = 4 };
                uint32_t rc = nrfx_nfct_bits_tx(&response, NRF_NFCT_FRAME_DELAY_MODE_WINDOWGRID);
                trace_event(TRACE_TX_RETURN, rc, 4, tx[0], 0);
                if (rc != NRFX_SUCCESS) {
                    compat.pending = false;
                    arm_rx();
                }
            }
            break;
        }
        case NRFX_NFCT_EVT_ERROR:
            trace_event(TRACE_ERROR, 0, 0, 0, 0);
            compat.pending = false;
            if (selected) {
                arm_rx();
            }
            break;
        case NRFX_NFCT_EVT_TX_FRAMEEND:
            trace_event(TRACE_TX_END, 0, 0, 0, 0);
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
    compat.pending = false;
    access_pending = false;
    if (clock_requested) {
        (void)sd_clock_hfclk_release();
        clock_requested = false;
    }
}

void hy0020_nfc_reset(void) {
    hy0020_nfc_stop();
    memset(tag, 0, sizeof(tag));
    payload_set = false;
    custom_uid = false;
    writable = false;
    data_changed = false;
    trace_enabled = false;
    trace_count = trace_next = 0;
    trace_session_rx = false;
}

static void require_nfc_pins(void) {
    if ((NRF_UICR->NFCPINS & 1u) == 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("NFC pins disabled; call machine.nfc_pins(True)"));
    }
}

// Read the factory NFCID1 in on-air byte order without initialising NFCT.
// Match the pinned nrfx driver's double-size NFCID1 and anomaly 181 handling.
static void nfc_uid_get(uint8_t uid[T2T_UID_SIZE]) {
    if (custom_uid) {
        memcpy(uid, configured_uid, T2T_UID_SIZE);
        return;
    }
    uint32_t h0 = nrf_ficr_nfc_tagheader_get(NRF_FICR, 0);
    uint32_t h1 = nrf_ficr_nfc_tagheader_get(NRF_FICR, 1);
    t2t_factory_uid(h0, h1, uid);
}

static void prepare_tag(void) {
    uint8_t uid[T2T_UID_SIZE];
    nfc_uid_get(uid);
    t2t_header(tag, uid, writable);
    if (!payload_set) {
        t2t_set_ndef(tag, NULL, 0);
        payload_set = true;
    }
}

static mp_obj_t nfc_init(size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum { ARG_writable };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_writable, MP_ARG_BOOL, {.u_bool = false} },
    };
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args, pos_args, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);
    require_nfc_pins();
    if (active) {
        mp_raise_OSError(MP_EBUSY);
    }
    t2t_set_ndef(tag, NULL, 0);
    payload_set = true;
    custom_uid = false;
    writable = args[ARG_writable].u_bool;
    access_pending = false;
    compat.pending = false;
    data_changed = false;
    prepare_tag();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_KW(nfc_init_obj, 0, nfc_init);

static mp_obj_t nfc_get_uid(void) {
    uint8_t uid[T2T_UID_SIZE];
    nfc_uid_get(uid);
    return mp_obj_new_bytes(uid, sizeof(uid));
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_get_uid_obj, nfc_get_uid);

static mp_obj_t nfc_set_uid(mp_obj_t value) {
    if (active) {
        mp_raise_OSError(MP_EBUSY);
    }
    if (value == mp_const_none) {
        custom_uid = false;
        return mp_const_none;
    }
    mp_buffer_info_t buf;
    mp_get_buffer_raise(value, &buf, MP_BUFFER_READ);
    if (!t2t_uid_valid(buf.buf, buf.len)) {
        mp_raise_ValueError(MP_ERROR_TEXT("UID must be 7 bytes; byte 4 cannot be 0x88"));
    }
    memcpy(configured_uid, buf.buf, T2T_UID_SIZE);
    custom_uid = true;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(nfc_set_uid_obj, nfc_set_uid);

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
    require_nfc_pins();
    uint8_t uid[T2T_UID_SIZE];
    nfc_uid_get(uid);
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
    const nrfx_nfct_param_t id = {
        .id = NRFX_NFCT_PARAM_ID_NFCID1,
        .data.nfcid1 = { .p_id = uid, .id_size = sizeof(uid) },
    };
    const nrfx_nfct_param_t protocol = {
        .id = NRFX_NFCT_PARAM_ID_SEL_RES,
        .data.sel_res_protocol = NRF_NFCT_SELRES_PROTOCOL_T2T,
    };
    if (nrfx_nfct_parameter_set(&id) != NRFX_SUCCESS ||
        nrfx_nfct_parameter_set(&protocol) != NRFX_SUCCESS) {
        hy0020_nfc_stop();
        mp_raise_OSError(MP_EIO);
    }
    prepare_tag();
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

static mp_obj_t nfc_busy(void) {
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool busy = busy_locked();
    __set_PRIMASK(mask);
    return mp_obj_new_bool(busy);
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_busy_obj, nfc_busy);

// When stopped, prepare the image/header lazily (including a changed UID).
// While active it is already prepared and must not be reinitialised.
static mp_obj_t nfc_read(size_t n_args, const mp_obj_t *args) {
    require_nfc_pins();
    mp_int_t page = mp_obj_get_int(args[0]);
    mp_int_t count = n_args == 2 ? mp_obj_get_int(args[1]) : 1;
    if (!t2t_range_valid(page, count, false)) {
        mp_raise_ValueError(MP_ERROR_TEXT("Invalid page range"));
    }
    if (!active) {
        prepare_tag();
    }
    uint8_t snapshot[T2T_SIZE];
    size_t len = count * T2T_PAGE_SIZE;
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool busy = busy_locked();
    if (!busy) {
        memcpy(snapshot, tag + page * T2T_PAGE_SIZE, len);
    }
    __set_PRIMASK(mask);
    if (busy) {
        mp_raise_OSError(MP_EBUSY);
    }
    return mp_obj_new_bytes(snapshot, len);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(nfc_read_obj, 1, 2, nfc_read);

static mp_obj_t nfc_write(mp_obj_t page_obj, mp_obj_t value) {
    require_nfc_pins();
    mp_int_t page = mp_obj_get_int(page_obj);
    mp_buffer_info_t buf;
    mp_get_buffer_raise(value, &buf, MP_BUFFER_READ);
    if (buf.len % T2T_PAGE_SIZE || !t2t_range_valid(page, buf.len / T2T_PAGE_SIZE, true)) {
        mp_raise_ValueError(MP_ERROR_TEXT("Invalid user page range or data length"));
    }
    if (!active) {
        prepare_tag();
    }
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool busy = busy_locked();
    if (!busy) {
        t2t_write(tag, page, buf.buf, buf.len);
    }
    __set_PRIMASK(mask);
    if (busy) {
        mp_raise_OSError(MP_EBUSY);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(nfc_write_obj, nfc_write);

// Sticky RF-write notification. Optional True clears the flag atomically.
static mp_obj_t nfc_data_changed(size_t n_args, const mp_obj_t *args) {
    bool clear = n_args && mp_obj_is_true(args[0]);
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool changed = data_changed;
    if (clear) {
        data_changed = false;
    }
    __set_PRIMASK(mask);
    return mp_obj_new_bool(changed);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(nfc_data_changed_obj, 0, 1, nfc_data_changed);

// debug_trace(True) clears/enables capture, debug_trace() returns ordered
// binary records and disables capture. Both are stopped-only.
static mp_obj_t nfc_debug_trace(size_t n_args, const mp_obj_t *args) {
    if (active) {
        mp_raise_OSError(MP_EBUSY);
    }
    if (n_args) {
        trace_enabled = mp_obj_is_true(args[0]);
        if (trace_enabled) {
            trace_count = trace_next = 0;
            trace_session_rx = false;
        }
        return mp_const_none;
    }
    trace_enabled = false;
    uint8_t snapshot[NFC_TRACE_COUNT * NFC_TRACE_SIZE];
    uint32_t first = (trace_next + NFC_TRACE_COUNT - trace_count) % NFC_TRACE_COUNT;
    for (uint32_t i = 0; i < trace_count; ++i) {
        memcpy(snapshot + i * NFC_TRACE_SIZE,
            trace_records[(first + i) % NFC_TRACE_COUNT], NFC_TRACE_SIZE);
    }
    return mp_obj_new_bytes(snapshot, trace_count * NFC_TRACE_SIZE);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(nfc_debug_trace_obj, 0, 1, nfc_debug_trace);

static const mp_rom_map_elem_t nfc_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_nfc) },
    { MP_ROM_QSTR(MP_QSTR_init), MP_ROM_PTR(&nfc_init_obj) },
    { MP_ROM_QSTR(MP_QSTR_get_uid), MP_ROM_PTR(&nfc_get_uid_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_uid), MP_ROM_PTR(&nfc_set_uid_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_ndef), MP_ROM_PTR(&nfc_set_ndef_obj) },
    { MP_ROM_QSTR(MP_QSTR_start), MP_ROM_PTR(&nfc_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_stop), MP_ROM_PTR(&nfc_stop_obj) },
    { MP_ROM_QSTR(MP_QSTR_debug_trace), MP_ROM_PTR(&nfc_debug_trace_obj) },
    { MP_ROM_QSTR(MP_QSTR_busy), MP_ROM_PTR(&nfc_busy_obj) },
    { MP_ROM_QSTR(MP_QSTR_read), MP_ROM_PTR(&nfc_read_obj) },
    { MP_ROM_QSTR(MP_QSTR_write), MP_ROM_PTR(&nfc_write_obj) },
    { MP_ROM_QSTR(MP_QSTR_data_changed), MP_ROM_PTR(&nfc_data_changed_obj) },
    { MP_ROM_QSTR(MP_QSTR_field_present), MP_ROM_PTR(&nfc_field_present_obj) },
};
static MP_DEFINE_CONST_DICT(nfc_globals, nfc_globals_table);
const mp_obj_module_t nfc_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&nfc_globals,
};
MP_REGISTER_MODULE(MP_QSTR_nfc, nfc_module);
