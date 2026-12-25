# AE-HY0020-DIP MicroPython BSP (initial bring-up)

This directory contains the first bring-up BSP for the Akizuki **AE-HY0020-DIP**
(product 131342), using the FDK HY0020 / nRF52832.

The goal of this revision is deliberately small: produce a firmware image that
can be installed through the Adafruit nRF52 bootloader, provide a UART REPL when
requested at reset, and otherwise release the only hardware UART for normal
MicroPython applications.

## Firmware releases

Pushing a version tag matching `HY0020-V*` triggers the HY0020 build and
publishes a GitHub Release after both firmware builds and checksum checks
succeed. For example, `HY0020-V0.7.1` (choose the actual release version
before tagging). ISP1807 uses its own separate tag prefix.

Release assets:

- `fdk-hy0020-micropython-dfu.zip`: serial DFU for the installed Adafruit bootloader.
- `fdk-hy0020-micropython-swd.hex`: standalone SWD/J-Link image with S132 and MicroPython.
- `SHA256SUMS.txt`: checksums; verify from the download directory with `sha256sum -c SHA256SUMS.txt`.

Keep the DFU ZIP intact. For SWD installation, back up any existing files
and follow the standalone programming/erase instructions below.
Normal pull requests build and package the release assets for verification
but do not publish a release.

## BSP version and firmware variant

Use the standard MicroPython APIs for board/interpreter information:
`os.uname()` and `sys.implementation`. The small frozen `board_info`
module exposes only HY0020 BSP-specific configuration:

```python
import board_info

print(board_info.BSP_VERSION)
print(board_info.FIRMWARE_VARIANT)
print(board_info.REPL_SELECT_PIN)
print(board_info.REPL_TX_PIN, board_info.REPL_RX_PIN)
```

| Field | Adafruit DFU build | Standalone SWD build |
| --- | --- | --- |
| `BSP_VERSION` | `(0, 7, 1)` | `(0, 7, 1)` |
| `FIRMWARE_VARIANT` | `"adafruit-dfu"` | `"standalone-swd"` |
| `REPL_SELECT_PIN` | `"P0_12"` | `"P0_20"` |
| `REPL_TX_PIN` | `"P0_18"` | `"P0_18"` |
| `REPL_RX_PIN` | `"P0_16"` | `"P0_16"` |

The software-maintained `BSP_VERSION` is separate from the MicroPython
interpreter version. `FIRMWARE_VARIANT` is selected at build time by the
frozen manifest; it is not guessed from filesystem size or UICR.

## LightRTC (BSP v0.3.0)

The frozen `light_rtc` module provides a software Unix clock using RTC1
via time.ticks_ms()/ticks_diff(). It requires an initial Unix timestamp
from the application; it does not retain time across reset.

```python
from light_rtc import LightRTC

rtc = LightRTC(1700000000, timer_id=4)  # example UTC timestamp
try:
    print(rtc.time())     # seconds
    print(rtc.time_ms())  # milliseconds
finally:
    rtc.deinit()          # release Timer4
```

Omit timer_id for manual mode, calling update() or a getter within half
the tick period. In automatic mode an exclusively reserved Timer (1..4,
subject to board reservations) schedules VM updates every 10 seconds by
default; update_period_ms may be 1..16000 (24-bit hardware counter).
The Timer sets update cadence, not clock accuracy. Full scheduler queues
are retried on the next period; long VM stalls can still lose elapsed
time. Do not call methods from hardware IRQ or multiple VM contexts.
deinit() releases the Timer and leaves the clock usable in manual mode.
Use set_time(unix_seconds) for external time correction.
See tests/common/light_rtc_example.py and light_rtc_test.py.

## SPI microSD (FAT32, BSP v0.4.0)

Both HY0020 firmware variants include FAT VFS and frozen `sdcard.py` from
micropython-lib, pinned to commit
[7563a4d](https://github.com/micropython/micropython-lib/tree/7563a4dbada186fa434e5001cdd14590c3ad4f09/micropython/drivers/storage/sdcard).
The driver license is in LICENSE.sdcard. Internal flash remains LittleFS2;
no partition boundaries or startup mount logic are changed. SD initialization
and mounting are application-controlled, not part of boot.

Use a 3.3 V SPI-compatible card interface and an existing FAT32-formatted
test card (8–32 GB recommended). Example SPI1 wiring follows the existing
sensor test: SCK=P0.05, MOSI=P0.04, MISO=P0.02, CS=P0.03. Adapt to actual wiring.
Use an external pull-up on CS and suitable card signal pull-ups and supply
decoupling. Do not use a 5 V logic interface directly.

```python
from machine import Pin, SPI
from sdcard import SDCard
import time
import vfs

cs = Pin("P0_03", Pin.OUT, value=1)
spi = SPI(1, baudrate=125000, polarity=0, phase=0,
          sck=Pin("P0_05"), mosi=Pin("P0_04"), miso=Pin("P0_02"))
mounted = False
try:
    time.sleep_ms(50)
    sd = SDCard(spi, cs, baudrate=1000000)
    vfs.mount(vfs.VfsFat(sd), "/sd")
    mounted = True
    with open("/sd/example.txt", "a") as f:
        f.write("HY0020 SD test\n")
        f.flush()
finally:
    try:
        if mounted:
            vfs.umount("/sd")
    finally:
        cs.value(1)
        spi.deinit()
```

For a runnable application example, see `tests/common/sdcard_spi_example.py`.
It appends three sample log records, flushes them, streams the file contents,
and unmounts the card before releasing SPI. Adjust the GPIO constants for
actual wiring. The timestamps are monotonic ticks, not Unix time.

Never format an existing card automatically when mounting fails. Close files
and unmount before removing the card. Test with `tests/common/sdcard_spi_test.py`
and compare firmware size and heap against main. Frozen bytecode saves writable
filesystem space and import/compilation RAM, but uses application flash; it
does not guarantee faster SPI or file writes. The upstream driver currently
has unbounded write-busy polling and does not raise on every rejected write
token; fault recovery and bounded writes need separate validation/hardening
before unattended use. JSON support is not changed by this storage feature.

## UART pin assignments and boot modes

Both firmware variants use the pads outside the DIP20 footprint for the
**MicroPython UART REPL**: TX=P0.18, RX=P0.16 (115200 bps).
These are the MCU's TX/RX directions; cross them when connecting a USB-UART
adapter. Bootloader-enabled DFU **still uses TX=P0.06, RX=P0.08** independently.

| Function | Adafruit UART DFU firmware | Standalone SWD firmware |
| --- | --- | --- |
| MicroPython REPL TX / RX | P0.18 / P0.16 | P0.18 / P0.16 |
| Reset-time REPL selector | P0.12 (LOW) | P0.20 (LOW) |
| Selector HIGH / floating | Run main.py | Run main.py |
| Bootloader serial DFU | P0.06 / P0.08, P0.20 LOW at boot | Unavailable |
| P0.12 | REPL selector | Ordinary GPIO |
| P0.20 | Adafruit DFU selector | REPL selector |

The selection pin is pulled up and sampled once during the MicroPython startup:
hold it LOW while resetting to enter UART REPL and skip `main.py`. Hold it
HIGH (or leave it floating) to run `main.py` without attaching REPL to
UART0. Because the Adafruit bootloader runs before MicroPython, the DFU build
cannot guarantee selection precisely at the external reset edge; see Issue #18.

Both modes run frozen `_boot.py` and filesystem `boot.py` before UART handoff.
`boot.py` can use UART0 with any supported pins/baud. Upon its return,
the firmware waits up to 50 ms for ongoing UART transmission and then
uninitializes UART0; remaining bytes may be lost if the deadline expires.
When REPL is selected UART0 is subsequently attached using P0.18/P0.16.
Otherwise UART0 is available for `main.py`, including on other pins.

**Important:** A hanging `boot.py` can still prevent entering REPL, so the
mode selector alone does not guarantee recovery from broken boot code.
A Ctrl+D soft reset does not re-sample the hardware selector; power-cycle or
hardware-reset to choose a different mode.

Example of user-mode UART0 configuration (independent of the default REPL pins):

```python
from machine import Pin, UART

uart = UART(0, 115200, tx=Pin("P0_06"), rx=Pin("P0_08"))
```

## User-mode uncaught exception log

When the reset-time selector chooses **application mode**, an exception that
escapes `main.py` is saved to `/error.log` with its MicroPython traceback.
Only the **most recent uncaught exception** is retained: the next error opens
the file with mode `"w"` and replaces the previous contents.

- Exceptions caught by user code (`try/except`) are not recorded.
- `print()` output is not written to the log.
- REPL-mode exceptions keep their normal interactive behavior and do not
  automatically write `error.log`.
- `boot.py` and startup failures are outside this first implementation.
- A normal run does **not** remove a previous error log; delete it manually
  after collecting diagnostics if needed.
- File errors (full/unmounted/read-only filesystem) are ignored to avoid
  cascading exceptions. Logging is best effort, not a guaranteed crash dump.
- `SystemExit` is treated as a normal exit; `KeyboardInterrupt` is excluded
  by the logger as well.

To verify, install a `main.py` containing:

```python
print("Application startup")
raise ValueError("HY0020 test exception")
```

Select application mode and reset the board. Then enter REPL mode with the
hardware selector, and inspect the saved traceback:

```python
with open("/error.log") as f:
    print(f.read())
```

A second distinct uncaught exception should replace the first log.
A handled exception should not alter it. Do not expect ordinary `print()`
output to appear in the file. The logger is deliberately limited to the
HY0020 startup path, not a global interception of all callbacks/interrupts.

## SPI/I2C soft reset cleanup

On a MicroPython Ctrl+D soft reboot, `spi_init0()` and `i2c_init0()`
release previously initialized nrfx driver instances (including their PRS
resource claims). This prevents a missing Python `deinit()` call from
leaving `OSError: 16` across soft resets. It does not auto-release hardware
when a Python script ends without a soft reset.

On HY0020, verify using SPI0 **and** I2C0 (not the non-conflicting SPI1
sensor example below). See `tests/README.md` for the Ctrl+D test sequence.

## SPI sensor smoke test

The reusable test `tests/nrf_spi_lsm6ds3.py` checks an **LSM6DS3**
accelerometer/gyroscope on SPI1 using a WHO_AM_I read (`0x69`), sensor
configuration writes, and a 12-byte burst read of gyro/acceleration samples.
It defaults to the following HY0020 wiring:

| LSM6DS3 | HY0020 |
| --- | --- |
| SA0 / SDO (MISO) | P0.02 |
| CS (active low) | P0.03 |
| SDA / SDI (MOSI) | P0.04 |
| SCL / SPC (SCK) | P0.05 |

Also connect 3.3 V and GND. Change the pin constants at the top of the
shared test for a different board. The test configures SPI mode 3 at 1 MHz,
reports the measured acceleration/gyro values, and deinitializes SPI at exit.
The HY0020 sensor test passed on hardware using SPI1; SPI0/I2C0
resource-sharing problems are tracked separately in Issue #19.

The shared nRF SPI/I2C patch under review in Issue #19 adds
`OSError(EBUSY)` for competing SPI0/TWI0 initialization, an explicit
`I2C.deinit()`, and a bounded SPI transfer wait. To validate the fix, wire
SPI0 MOSI to MISO, configure I2C0 pull-ups, and run
`tests/common/nrf_spi_i2c_shared.py`. The **new** alternating-bus test is
pending HY0020 hardware verification; the previous SPI1 sensor result does
not establish SPI0/TWI0 correctness.

**Remaining UART handoff hardware check:** put a UART0 transmission in
`boot.py`, verify that it completes, and verify REPL mode can reconnect
using TX=P0.18/RX=P0.16 while normal mode's `main.py` can reconfigure
UART0 with different pins and baud. A successful build does not replace this
real-device check.

## VS Code / MicroPico

When using the **MicroPico** VS Code extension with HY0020's UART REPL
(TX=P0.18, RX=P0.16),
`Run Current File on Board` may fail when MicroPico performs a soft reset
before execution. The extension may log
`[RunCommand] Failed to execute script on Pico.` and reconnect the serial
port. This was reproduced even with an empty `boot.py`.

As a workaround, set the following in VS Code **settings.json** (workspace or user settings):

```json
{
    "micropico.noSoftResetOnRun": true
}
```

With this setting, the repeated run failures stopped in the HY0020 hardware
test. This is a **workaround**, not a confirmed MicroPico root-cause fix.
Manual UART terminal tests successfully reached friendly REPL after soft
reset and executed code using raw REPL, so the observed failure is not
evidence of a general MicroPython REPL failure. Note that disabling the
automatic reset means Python state may persist between runs; use a deliberate
reset when a clean VM is required.

## Flash layout

The current layout reserves 64 KiB for writable MicroPython LFS2 by reducing
application space below the standard Adafruit nRF52832 application boundary.
This requires DFU compatibility testing before deployment to devices with
valuable user files:

| Region | Range |
| --- | --- |
| S132 6.1.1 | 0x00000 - 0x25FFF |
| MicroPython application | 0x26000 - 0x63FFF (248 KiB) |
| MicroPython LFS | 0x64000 - 0x73FFF (64 KiB) |
| Adafruit bootloader / params / settings | 0x74000 - 0x7FFFF |

No VfsROM partition is reserved. The former filesystem started at 0x6D000;
the new one starts at 0x64000. Updating from the interim 60 KiB
layout also changes the filesystem start (0x65000 to 0x64000); back up scripts
before that update as well. **Back up files on the old firmware before
updating.** An existing filesystem may need reformatting after this layout
change; do not assume user data survives the change. Furthermore, the new FS
lies partly inside the Adafruit bootloader's normal application region
(0x64000-0x6CFFF). **Preservation of this area across serial DFU has not been
verified**; the new layout should not be treated as production-safe until
DFU updates with existing files have been tested on hardware.

After flashing a test device, check `os.statvfs("/")` for 16 blocks of 4096
bytes (64 KiB total), verify file read/write and reboot persistence, then
perform a serial DFU update while recording whether user files survive.

## Standalone SWD build (experimental)

The optional `HY0020_NO_BOOTLOADER=1` build removes the 0x74000-0x7FFFF
Adafruit bootloader reservation. The standalone firmware sets the REPL selector to P0.20 while the
bootloader-enabled firmware retains P0.12. Both use REPL TX=P0.18/RX=P0.16.

| Region | Standalone SWD range |
| --- | --- |
| S132 6.1.1 | 0x00000 - 0x25FFF |
| MicroPython application | 0x26000 - 0x67FFF (264 KiB reserved) |
| LFS2 | 0x68000 - 0x7FFFF (96 KiB) |
| Adafruit bootloader | Not installed |

The existing serial DFU build still uses the original 64 KiB LFS2 layout
at 0x64000-0x73FFF. The standalone layout moves the filesystem start;
**back up any files before changing images**. The first flash may need to
format LFS2. The merged `hy0020-s132-micropython-swd.hex` contains the
SoftDevice and application, but deliberately does not write the FS region.
It does not preserve an old filesystem layout. A full-chip erase, when
performed by the SWD programmer, also destroys all user files and any
previous bootloader.

CI builds both variants and publishes `fdk-hy0020-micropython-swd` alongside
the existing DFU artifacts. Manual build after staging the BSP and applying
the repository's MicroPython patches:

```sh
make -C micropython/ports/nrf BOARD=HY0020 SD=s132 \
  HY0020_NO_BOOTLOADER=1 BUILD=build-HY0020-s132-standalone
```

Use an SWD probe (such as J-Link) to program the merged HEX. Serial
Adafruit DFU cannot install the standalone firmware. After programming,
**power-cycle** the module and verify with J-Link Commander
`mem32 0x1000120C 1` (expected `FFFFFFFE`). Flash erases/recover
operations can erase the UICR setting. The standalone firmware exposes
`machine.nfc_pins()` to change the persistent mode; see the NFC section below.
Do not connect an NFC antenna while using the GPIO configuration;
NFC overvoltage protection is disabled.

Hardware checks before merge: cold boot, P0.12 LOW/HIGH modes on DFU
firmware and P0.20 LOW/HIGH modes on standalone firmware, UART0 handoff,
P0.09/P0.10 GPIO I2C scan after cold boot,
`os.statvfs("/")` (24 x 4096-byte blocks), file write/read and reset
persistence, BLE/S132 initialization, and bootloader-free SWD reflashing.
CI validation is not a substitute for these physical board tests.

## Serial DFU artifact

CI builds `firmware-dfu.zip` with SoftDevice requirement `0x00B7` (S132
6.1.1).  With a USB-UART bridge connected to P0.06/P0.08, enter DFU using the
board's normal Adafruit/Akizuki procedure and upload with `adafruit-nrfutil`.

Example:

```sh
adafruit-nrfutil dfu serial -pkg firmware-dfu.zip -p COMx -b 115200 --singlebank
```

## Pin notes

The initial exposed-pin aliases are:

`P0_02 P0_03 P0_04 P0_05 P0_06 P0_07 P0_08 P0_09 P0_10 P0_12 P0_16 P0_18 P0_20 P0_28 P0_30`

P0.09/P0.10 are also NFC pins on nRF52832. The merged standalone SWD HEX
configures UICR.NFCPINS for GPIO (NFC disabled). P0.20 is owned by the
Adafruit bootloader as the DFU selector only in the bootloader-enabled build.

## Out of scope of the REPL pin relocation

This change does not modify unhandled-exception logging, `print()` routing,
or application-mode execution beyond the existing UART handoff. Those
management-mode design questions remain tracked in Issue #25. NFC is tracked
in Issue #24.

## Raw BLE advertising data (BSP v0.5.0)

`ScanEntry.getRawScanData()` returns an immutable `bytes` snapshot of the
received advertising payload (including AD length and type bytes), without
parsing or reconstructing it. Empty payloads return `b""`.
The existing `getScanData()` remains unchanged. This is the SoftDevice
report payload, not the complete radio PDU, header or CRC.

```python
from ubluepy import Scanner
for entry in Scanner().scan(250):
    print(entry.addr(), entry.rssi(), entry.getRawScanData())
```

Manual verification: `tests/common/ble_raw_scan_data.py`.

## HEX conversion (BSP v0.6.0)

The BSP enables `MICROPY_PY_BUILTINS_BYTES_HEX` individually, keeping the nRF52832 BASIC_FEATURES level.
The built-in and binascii HEX APIs share the same C conversion engines
(`mp_obj_bytes_hex` and `mp_obj_bytes_fromhex`); the wrappers differ in
return type for encoding (str versus bytes).

For ordinary hexadecimal conversion, prefer the built-in APIs:

```python
data = b"\x02\x01\x06"
print(data.hex())                 # 020106
print(bytes.fromhex("020106"))   # original bytes
```

Do not import `binascii` solely for ordinary HEX conversion. Import it when
other functionality such as Base64 is needed. The HEX compatibility APIs
remain available for existing code or when a bytes-form HEX result is
specifically required. Avoiding import is a usage recommendation, not
removal of the compiled C module or a quantified SRAM saving.

Manual verification: `tests/common/hex_conversion_test.py`.

## Native JSON support (BSP v0.6.0)

The HY0020 BSP enables `MICROPY_PY_JSON` individually while retaining
BASIC_FEATURES. Use the built-in C-backed `json` module rather than adding
a Python JSON implementation. For example, a BLE log record can be encoded
as one compact JSON line:

```python
import json

record = {"rssi": -65, "data": b"\x02\x01\x06".hex()}
line = json.dumps(record, separators=(",", ":"))
print(line)
```

Use `json.loads()` to decode a string, or `json.dump()` / `json.load()`
for compatible streams. JSON does not directly represent arbitrary raw bytes;
convert them to a HEX string or another explicit representation first.
The module is not automatically imported or used at boot.

Manual verification: `tests/common/json_test.py`.

### NFC on the unified standalone SWD firmware (BSP v0.7.0, issue #24)

The standalone SWD artifact `fdk-hy0020-micropython-swd` includes the
native NFC module and `machine.nfc_pins()`. There is no separate NFC SWD
firmware. The merged SWD HEX deliberately provisions GPIO (NFC disabled)
on P0.09/P0.10. The serial DFU firmware exposes an error-only `nfc` module:
`import nfc` succeeds but `nfc.init()` and other NFC operations raise
`NotImplementedError`. It does not link the NFCT driver or expose the pin-setting
API; the previously tested bootloader configuration keeps NFCPINS in GPIO mode.

```python
import machine
print(machine.nfc_pins())       # bool, true means NFC
print(machine.nfc_pins(None))   # identical getter
machine.nfc_pins(True)          # enable NFC and reset MCU if changed
# After the MCU reboots, query again; setting the same value returns None.
```

`machine.nfc_pins(False)` selects GPIO and resets the MCU if changed.
Disconnect the NFC antenna **before** selecting GPIO, and stop any active
NFC session first. Close and flush open files before requesting a reset.
Keep stable power and SWD recovery available. Settings persist across
resets and power cycles; flashing the combined HEX provisions GPIO again.

The setter changes only bit 0 of NFCPINS. NFC-to-GPIO writes the word
without erasing. GPIO-to-NFC erases UICR, after taking a RAM snapshot of
all documented UICR words (NRFFW, NRFHW, CUSTOMER, PSELRESET, APPROTECT,
NFCPINS), restores the non-erased values with only the target bit changed,
then verifies the documented words. It does not erase application flash
or the filesystem, and never programs reserved UICR addresses. A power
loss during erase/restore can lose UICR settings; back up via SWD before
testing. A verification failure raises an error without resetting.
Changes are rejected in interrupt context, with an active watchdog or
active NFC session; an enabled SoftDevice is stopped before NVMC access
and the MCU resets after a successful write. No-op calls do not disable
the SoftDevice or reset the MCU.

Manual hardware checks:
- On initial GPIO image, query returns False, same-value setter does not reset,
  and both `nfc.init()` and `nfc.start()` raise ValueError. Run the normal GPIO/I2C test.
- With the antenna disconnected, enable NFC; verify reboot, query True,
  and the same-value setter is a no-op. Power-cycle and confirm persistence.
- Connect a tuned antenna and run `tests/hy0020/nfc_smoke.py` to test NFC,
  NDEF and TIMER4. Stop NFC and disconnect antenna before GPIO selection.
- Select GPIO; verify reboot, query False and GPIO/I2C operation. Compare
  the documented UICR registers via SWD before and after mode changes.

The native `nfc` module serves a page-addressed NFC Forum Type 2 memory image
(144 bytes data area, max 141 bytes raw NDEF). It uses MicroPython's pinned
Nordic nrfx NFCT driver, not the legacy Arduino binary. Reference:
https://github.com/arduino/ArduinoCore-primo/tree/cd54ab663d93e60e5a53d2d05f13f16e3cc147e7/libraries/NFC
(Arduino wrapper LGPL-2.1-or-later; consulted only, no code copied).
Nordic nrfx supplies the nRF52832 errata workarounds, including TIMER4.

```python
import nfc
nfc.init()
print(nfc.get_uid().hex())      # 7-byte factory NFCID1 by default
# nfc.set_uid(bytes.fromhex('5F112233445566'))  # optional test UID
nfc.set_ndef(b'\xd1\x01\x09T\x02enHY0020')
nfc.start()
# Read with an NFC reader; nfc.field_present() indicates RF field state.
nfc.stop()
```

The UID API uses exactly 7 bytes (the Type 2 double-size NFCID1 profile).
`nfc.get_uid()` returns bytes in on-air order; `nfc.set_uid(uid)` takes a
bytes-like object, and `nfc.set_uid(None)` restores the factory UID. The
fourth byte (index 3) cannot be 0x88 (cascade tag / nRF52832 anomaly 181).
Changes are RAM-only, allowed while stopped, retained across stop/start,
and cleared by `nfc.init()` or MCU reset. The same UID is programmed into
the anti-collision hardware and Type 2 memory header, including both BCCs.
No additional UID length or tag protocols are implied.

Run `tests/hy0020/nfc_init_guard.py` on DFU and GPIO SWD, and
`tests/hy0020/nfc_smoke.py` with and without CUSTOM_UID; compare its printed
UID to the reader's UID and verify NDEF comes through unchanged.

Timer4 is available outside an NFC session; deinitialise an existing Timer(4)
before starting NFC. While active, Timer(4) and existing handles reject access.
Stop releases the hardware reservation. NFC is stopped before a MicroPython
soft reset. The HF crystal is requested through S132 for the entire NFC
session; this first implementation prioritises reliable activation over
power consumption. Starting NFC enables S132 if it is not already running.
No full MIFARE/NTAG compatibility, ISO-DEP, Python IRQ callbacks or production readiness is claimed. Run `tests/hy0020/nfc_smoke.py` on hardware to verify arbitration,
field detection and read the text with a reader.

### Optional RF writes and shared memory (BSP v0.7.1)

`nfc.init()` remains read-only over RF. Use `nfc.init(writable=True)` to
enable Type 2 WRITE (A2, 4 bytes) and COMPATIBILITY_WRITE (A0, two frames:
page address then 16 bytes, of which only the first four are stored).
For reader interoperability, A0 also accepts a valid four-byte second frame
as an extension; all other second-frame lengths are rejected.
Both update only pages 4–39 (144 bytes); pages 0–3 are protected.
The CC and static lock bytes advertise the chosen access mode. No irreversible
lock commands, FAST_READ or chip-specific extensions are implemented.

```python
import nfc
import time
nfc.init(writable=True)
nfc.start()
# Reader writes raw pages, or a standard NDEF-writing app writes NDEF.
while True:
    if not nfc.busy() and nfc.data_changed(True):
        try:
            print(nfc.read(4, 36).hex())
        except OSError:
            # Another RF command may have arrived; retry after idle.
            while nfc.busy():
                time.sleep_ms(10)
            print(nfc.read(4, 36).hex())
    time.sleep_ms(10)
```

- `nfc.read(page[, count])`: contiguous, non-wrapping snapshot (4 bytes/page),
  includes the header; `nfc.write(page, data)`: nonempty multiple of four,
  user pages only. Local Python writes are allowed even in RF read-only mode.
- `nfc.busy()`: true for 100 ms after NFC selection or a received valid
  command; local read/write recheck and raise OSError(EBUSY) if busy.
  Call from normal Python context, not a hard IRQ. RF can resume immediately
  after a snapshot; this is not a transaction-level guarantee.
- `nfc.data_changed([clear])`: sticky notification of a successful RF page
  write; optional True returns and clears the flag atomically. It does not
  assert a complete multi-page transaction or valid NDEF. Local writes do
  not set the flag. Use polling/retry or stop NFC for a stable transaction.
- `set_ndef()` remains a stopped-only convenience API. Raw data is never
  verified as NDEF by the RF write path.
- RAM survives field loss and stop/start; init, soft reboot or MCU reset
  clears it. No automatic flash writes.
- Existing RTC1 overflow IRQ clears expired arbitration state; no new
  timer or periodic IRQ. TIMER4 remains dedicated to NFCT errata.
- A0 pending state clears on error, HALT, field loss, reselection, stop or
  100 ms timeout. An incomplete A0 does not write any data.

Hardware validation: run `tests/hy0020/nfc_write_smoke.py` on SWD with NFC
pins enabled, using a reader capable of native A2/A0 frames. Test both ACK
phases (including a four-byte A0 second frame), protected/out-of-range pages,
invalid lengths, lost field between
A0 frames, local access after 100 ms, raw readback and smartphone NDEF.
