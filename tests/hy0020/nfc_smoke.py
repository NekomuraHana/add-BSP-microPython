# Run on standalone SWD firmware after enabling NFC pins and connecting a tuned antenna.
import nfc
from machine import Timer, nfc_pins
import time

# Set to a 7-byte test UID to verify the on-air ID with an NFC reader.
CUSTOM_UID = None  # e.g. b'\x5f\x11\x22\x33\x44\x55\x66'

def must_fail(fn):
    try:
        fn()
    except (ValueError, OSError):
        return
    raise AssertionError("resource conflict was not rejected")

assert nfc_pins(), "Enable NFC via machine.nfc_pins(True) before connecting the antenna"
assert nfc_pins(None) is True
assert nfc_pins(True) is None  # Same setting must not reset.

# NFC Forum Text record for "HY0020".
nfc.init()
factory_uid = nfc.get_uid()
assert len(factory_uid) == 7
must_fail(lambda: nfc.set_uid(b'1234'))
must_fail(lambda: nfc.set_uid(b'\x5f\x11\x22\x88\x44\x55\x66'))
assert nfc.get_uid() == factory_uid
if CUSTOM_UID is not None:
    nfc.set_uid(CUSTOM_UID)
    assert nfc.get_uid() == CUSTOM_UID
print('UID:', nfc.get_uid().hex())
nfc.set_ndef(b'\xd1\x01\x09T\x02enHY0020')
t = Timer(4)
must_fail(nfc.start)
t.deinit()
nfc.start()
try:
    must_fail(lambda: nfc.set_uid(None))
    assert nfc.get_uid() == (CUSTOM_UID if CUSTOM_UID is not None else factory_uid)
    must_fail(lambda: Timer(4))
    must_fail(t.start)
    must_fail(t.deinit)
    print("Read-only NFC tag available for 20 seconds")
    for _ in range(40):
        print("field:", nfc.field_present())
        time.sleep_ms(500)
finally:
    nfc.stop()
t = Timer(4)
t.start()
t.stop()
t.deinit()
print("PASS: TIMER4 released")
nfc.set_uid(None)
assert nfc.get_uid() == factory_uid
print('PASS: factory UID restored')
