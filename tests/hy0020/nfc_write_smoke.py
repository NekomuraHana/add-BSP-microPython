# Run on standalone SWD with machine.nfc_pins() == True.
import nfc
import time
from machine import Timer

# HY0020 does not expose the errno module; MicroPython MP_EBUSY is 16.
EBUSY = 16

nfc.init(writable=True)
assert not nfc.busy()
assert nfc.read(4) == b"\x03\x00\xfe\x00"
nfc.write(4, b"\xde\xad\xbe\xef")
assert nfc.read(4) == b"\xde\xad\xbe\xef"
assert not nfc.data_changed()
for page, data in ((3, b"abcd"), (39, b"abcdefgh"), (4, b"x")):
    try:
        nfc.write(page, data)
    except ValueError:
        pass
    else:
        raise AssertionError("invalid write accepted")

nfc.start()
print("30s: reader A2/A0 page 4..39; check raw readback and ACK/NAK")
start = time.ticks_ms()
seen_busy = False
seen_rf_write = False
try:
    while time.ticks_diff(time.ticks_ms(), start) < 30000:
        if nfc.busy():
            seen_busy = True
            try:
                nfc.read(4)
            except OSError as exc:
                assert exc.args[0] == EBUSY
        elif nfc.data_changed():
            try:
                snapshot = nfc.read(4, 36)
            except OSError as exc:
                assert exc.args[0] == EBUSY
            else:
                # Clear before the next iteration; this is just a smoke test.
                nfc.data_changed(True)
                seen_rf_write = True
                print("RF write:", snapshot.hex())
        time.sleep_ms(10)
finally:
    nfc.stop()
print("busy observed:", seen_busy, "RF write observed:", seen_rf_write)
snapshot = nfc.read(4, 36)
nfc.start()
nfc.stop()
assert nfc.read(4, 36) == snapshot
timer = Timer(4, period=1000)
timer.deinit()
nfc.init()
assert nfc.read(4) == b"\x03\x00\xfe\x00"
print("PASS: local access, stop/start retention and TIMER4 released")
assert seen_busy and seen_rf_write, "reader test not observed"
