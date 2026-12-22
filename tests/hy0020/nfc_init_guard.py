# Run on DFU or default GPIO SWD image; no NFC pin writes or RF operation.
import board_info
import machine
import nfc

assert board_info.BSP_VERSION == (0, 7, 0)
if board_info.FIRMWARE_VARIANT == "adafruit-dfu":
    try:
        nfc.init()
    except NotImplementedError as e:
        print("PASS: DFU NFC disabled:", e)
    else:
        raise AssertionError("DFU NFC init unexpectedly succeeded")
else:
    if machine.nfc_pins():
        print("NFC pin mode enabled; init must succeed")
        nfc.init()
        print("PASS: NFC init")
    else:
        for fn in (nfc.init, nfc.start):
            try:
                fn()
            except ValueError as e:
                print("PASS: GPIO NFC disabled:", e)
            else:
                raise AssertionError("GPIO NFC call unexpectedly succeeded")
