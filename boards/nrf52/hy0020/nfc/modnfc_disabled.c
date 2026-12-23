// HY0020 serial DFU: explicit API failure without linking or enabling NFCT.
#include "py/runtime.h"

static mp_obj_t nfc_unsupported(void) {
    mp_raise_NotImplementedError(MP_ERROR_TEXT("NFC unavailable with bootloader; use standalone SWD"));
}
static MP_DEFINE_CONST_FUN_OBJ_0(nfc_unsupported_obj, nfc_unsupported);

static mp_obj_t nfc_unsupported_arg(mp_obj_t value) {
    (void)value;
    return nfc_unsupported();
}
static MP_DEFINE_CONST_FUN_OBJ_1(nfc_unsupported_arg_obj, nfc_unsupported_arg);

static mp_obj_t nfc_unsupported_kw(size_t n_args, const mp_obj_t *args, mp_map_t *kwargs) {
    (void)n_args;
    (void)args;
    (void)kwargs;
    return nfc_unsupported();
}
static MP_DEFINE_CONST_FUN_OBJ_KW(nfc_unsupported_kw_obj, 0, nfc_unsupported_kw);

static const mp_rom_map_elem_t nfc_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_nfc) },
    { MP_ROM_QSTR(MP_QSTR_init), MP_ROM_PTR(&nfc_unsupported_kw_obj) },
    { MP_ROM_QSTR(MP_QSTR_get_uid), MP_ROM_PTR(&nfc_unsupported_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_uid), MP_ROM_PTR(&nfc_unsupported_arg_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_ndef), MP_ROM_PTR(&nfc_unsupported_arg_obj) },
    { MP_ROM_QSTR(MP_QSTR_start), MP_ROM_PTR(&nfc_unsupported_obj) },
    { MP_ROM_QSTR(MP_QSTR_stop), MP_ROM_PTR(&nfc_unsupported_obj) },
    { MP_ROM_QSTR(MP_QSTR_read), MP_ROM_PTR(&nfc_unsupported_kw_obj) },
    { MP_ROM_QSTR(MP_QSTR_write), MP_ROM_PTR(&nfc_unsupported_kw_obj) },
    { MP_ROM_QSTR(MP_QSTR_data_changed), MP_ROM_PTR(&nfc_unsupported_kw_obj) },
    { MP_ROM_QSTR(MP_QSTR_debug_trace), MP_ROM_PTR(&nfc_unsupported_kw_obj) },
    { MP_ROM_QSTR(MP_QSTR_busy), MP_ROM_PTR(&nfc_unsupported_obj) },
    { MP_ROM_QSTR(MP_QSTR_field_present), MP_ROM_PTR(&nfc_unsupported_obj) },
};
static MP_DEFINE_CONST_DICT(nfc_globals, nfc_globals_table);
const mp_obj_module_t nfc_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&nfc_globals,
};
MP_REGISTER_MODULE(MP_QSTR_nfc, nfc_module);
