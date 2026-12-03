# Switch Science ISP1807 Breakout BSP

MicroPython BSP for the Switch Science ISP1807 development/breakout board using
the Insight SiP ISP1807-LR (nRF52840) module.

The initial hardware target is the USB Type-C board (SSCI-064545). The older
Micro-B board uses the same ISP1807 breakout design and should share the same
MCU-side mappings.

## Console

The MicroPython REPL is configured for the board's native USB connector using
USB CDC.

USB identity follows the official Switch Science Arduino board definition:

- VID: `0x2786`
- PID: `0x920D`
- Manufacturer: `Switch Science, Inc.`
- Product: `SSCI ISP1807 Breakout`
- CDC interface: `MicroPython REPL`

Note that VID/PID alone should not be used to distinguish the bootloader from
the application. The board's software ecosystem can use the board-assigned USB
identity in both contexts.

Hardware UART remains available to Python applications through
`machine.UART(0, ...)` and `machine.UART(1, ...)`, but neither instance is
attached to the REPL.

## Board mappings

- User LED: P0.06, active-low
- User button: P1.06
- UART RX: P0.25
- UART TX: P0.11
- SPI0 SCK: P0.14
- SPI0 MOSI: P0.10
- SPI0 MISO: P0.12
- NFC: P0.09 / P0.10

The legacy pin names follow the nRF port convention: P2-P31 map to nRF
P0.02-P0.31 and P32-P47 map to nRF P1.00-P1.15. The same pins are also
available through nRF GPIO-style names, from `P0_02` to `P0_31` and
`P1_00` to `P1_15`. Existing numeric `Pin(6)` and string `Pin("P6")`
usage remains supported. Names are aliases of the same hardware GPIO,
not additional pins.

```python
from machine import Pin

led_gpio = Pin("P0_06", Pin.OUT)  # same physical GPIO as Pin("LED")
button = Pin("P1_06", Pin.IN)
# Pin.cpu uses legacy nRF core pin names; the new P0_xx/P1_xx aliases
# are exposed as board names.
assert Pin.board.P0_06 is Pin.board.P6
```

Only GPIOs already listed for this board are aliased; P0.00 and P0.01
are not added by this change.

Board aliases are also provided:

- `LED` -> P0.06
- `TX` -> P0.11
- `RX` -> P0.25

For example, the on-board LED can be opened with
`Pin("LED", Pin.OUT)`.

UART0 keeps P0.11/P0.25 as the board defaults, while the repository's nRF UART
patch also allows applications to select other exposed GPIOs. The same patch
exposes the nRF52840's second UARTE peripheral as `UART(1)`.

```python
from machine import Pin, UART

# UART0 board defaults: TX=P0.11, RX=P0.25
uart0 = UART(0, 115200)

# Override UART0 routing when another pair of exposed GPIOs is needed.
uart0 = UART(0, 115200, tx=Pin(13), rx=Pin(14))

# UARTE1 is also available. Select its pins explicitly so it does not reuse
# UART0's board-default routing.
uart1 = UART(1, 115200, tx=Pin(15), rx=Pin(16))
```

The nRF52840 hardware already provides UARTE0/UARTE1 and the upstream nrfx
configuration enables both. The repository patch only extends MicroPython's nRF
`machine.UART` binding so its object table and IRQ roots can represent both
instances.

## Bootloader / flash layout

The Switch Science board uses an Adafruit-compatible serial DFU bootloader and
S140 6.1.1. The MicroPython application starts at 0x26000 and the current BSP
keeps the application below 0xED000.

This BSP reserves 0xED000-0x100000 so MicroPython's ROMFS/LittleFS regions do
not extend into the top-of-flash bootloader/settings area used by this board
family.

## Filesystem

Internal flash uses LittleFS2.

The upstream MicroPython nRF port mounts its internal flash filesystem at
`/flash`. This BSP uses a board-specific frozen `_boot.py` and mounts the same
flash block device at `/` instead. This makes absolute file paths such as
`/main.py` work with generic MicroPython host tools, including MicroPico's
`Upload File to Board` command.

The filesystem storage region itself is unchanged; only the VFS mount point is
changed for this board.

## Firmware outputs

CI produces both raw debugger images and a serial-DFU package:

```text
firmware.hex
firmware.bin
firmware.elf
firmware.uf2
firmware-dfu.zip
```

For a board that still has the Switch Science/Adafruit-compatible bootloader,
`firmware.uf2` is the easiest image for drag-and-drop installation through
the UF2 mass-storage bootloader. The CI converts the built HEX with
MicroPython's own `tools/uf2conv.py` using the nRF52840 family ID
`0xADA52840`.

`firmware-dfu.zip` remains available for serial DFU. Serial DFU updates the
bootloader's application metadata as part of the normal update flow.

A raw `firmware.hex` is useful for SWD/J-Link development, but replacing only
the application flash while retaining old bootloader settings can leave the
bootloader's stored application metadata inconsistent with the new image.

Example serial DFU command after entering the bootloader:

```bash
adafruit-nrfutil dfu serial \
  --package firmware-dfu.zip \
  -p <serial-port> \
  -b 115200
```

## Bootloader-free SWD/J-Link build (with BLE)

CI also builds a **second** ISP1807 image for targets with no UF2/serial
bootloader. This is **not** a BLE-free build: both firmware variants continue
using S140 v6.1.1, with the MicroPython application's vector table at
`0x26000`. The standalone variant only removes the bootloader tail
reservation (`0xED000..0x100000`), allowing the MicroPython filesystem and
code regions to use the available upper flash.

The original `isp1807-lr-micropython` artifact is unchanged: it still
contains `firmware.uf2`, `firmware-dfu.zip` and application-only HEX/BIN/ELF.

A separate `isp1807-lr-micropython-swd` artifact contains:

- `isp1807-s140-micropython-swd.hex` — **one-shot SWD programming image**
  (MBR/S140 6.1.1 + bootloader-free MicroPython application).
- `firmware.hex`, `firmware.bin` and `firmware.elf` — standalone
  **application-only** debugging images; do not use these alone on an erased
  target because they do not include S140.

For a completely erased target, use a J-Link or equivalent SWD programmer
to perform a full chip erase and then program/verify
`isp1807-s140-micropython-swd.hex`, followed by reset. For example, on a
machine with Nordic's `nrfjprog`:

```sh
nrfjprog --eraseall -f NRF52
nrfjprog --program isp1807-s140-micropython-swd.hex --verify -f NRF52
nrfjprog --reset -f NRF52
```

**Warning:** `--eraseall` destroys all existing firmware, UICR
configuration and on-device Python files. Back up anything important first.
The combined HEX does **not** include UICR programming, a bootloader, or
bootloader settings. A new standalone target may require a first-boot
filesystem format. UF2 drag-and-drop and serial DFU are *not* supported after
removing the bootloader; subsequent updates require SWD.

To reproduce the standalone application build locally after setting up the
nRF toolchain, stage the board as described above and run:

```sh
make -C micropython/ports/nrf BOARD=ISP1807_LR SD=s140 \
    ISP1807_NO_BOOTLOADER=1 BUILD=build-ISP1807_LR-s140-standalone
python3 -m pip install intelhex
python3 scripts/merge_isp1807_swd.py \
    micropython/ports/nrf/drivers/bluetooth/s140_nrf52_6.1.1/s140_nrf52_6.1.1_softdevice.hex \
    micropython/ports/nrf/build-ISP1807_LR-s140-standalone/firmware.hex \
    micropython/ports/nrf/build-ISP1807_LR-s140-standalone/isp1807-s140-micropython-swd.hex
```

**Validation status:** CI verifies the two build variants and combined HEX
content; physical SWD boot, USB CDC/REPL, BLE, GPIO and file-system operation
on bootloader-free hardware still require hardware verification.

## SPI0/TWI0 shared resource (Issue #19)

Like nRF52832, nRF52840 uses shared peripheral resources for SPI0 and TWI0.
The shared nRF driver patch makes conflicting initialization raise
`OSError(EBUSY)`, and allows each driver to release its own instance using
`deinit()`. It also uses a bounded SPI transfer wait to avoid trapping REPL
inside nrfx blocking polling. Use
`tests/common/nrf_spi_i2c_shared.py` (with board-specific pins in
`test_config.py`) for manual verification. The fix has **not** yet been
reproduced/verified on ISP1807 hardware; successful CI is compilation only.

The patch also cleans up active SPI/TWI instances in their `*_init0()`
hooks when MicroPython restarts the VM with Ctrl+D. This is a software
reboot, not a peripheral hardware reset. Verify that SPI0 can be initialized
after an un-deinitialized I2C0 from the previous REPL session, and vice versa.
See `tests/README.md` for the test sequence.

## Local build

The local helper mirrors the nRF build sequence used by CI, but does not install
the compiler toolchain.

From the repository root:

```bash
git submodule update --init
python3 scripts/build.py isp1807
```

The local helper applies the repository-maintained MicroPython patches before
building. Re-running the helper is safe when those patches are already applied.

## GitHub Actions

CI follows the upstream MicroPython nRF build pattern directly. It also runs
`scripts/verify_isp1807_firmware.py` against the generated binary so a build
fails if the vector table, application bounds, USB VID/PID, or expected USB
strings are not actually present in the firmware.

## Bluetooth Low Energy (legacy `ubluepy`)

This BSP uses the legacy nRF52 MicroPython BLE binding `ubluepy` and
Nordic S140 SoftDevice; it does **not** provide the modern `bluetooth.BLE` API.
The Central support is intended for ordinary GATT devices, **not only Nordic
UART Service (NUS)**. Bluetooth 5 extended advertising and other newer features
are not part of this port.

### Central: scan, connect, and inspect UUIDs

The patched firmware exposes the following Central-facing methods:

| Object | API | Purpose |
| --- | --- | --- |
| `ubluepy.Scanner` | `scan(timeout_ms)` | Scan for advertisements |
| `ubluepy.Peripheral` | `connect(address, addr_type=...)` | Connect and discover services / characteristics |
| `ubluepy.Peripheral` | `getServices()` | Access discovered services |
| `ubluepy.Peripheral` | `readHandle(handle)` | Read raw ATT attribute value as bytes |
| `ubluepy.Peripheral` | `writeHandle(handle, data, with_response=True)` | Write an ATT attribute by handle, including a known CCCD |
| `ubluepy.Peripheral` | `setNotificationHandler(callback)` | Receive `callback(value_handle, data)` on notification |
| `ubluepy.Service` | `getStartHandle()` | Primary Service Declaration attribute handle |
| `ubluepy.Service` | `getCharacteristics()` | Enumerate characteristics |
| `ubluepy.Characteristic` | `getDeclarationHandle()` | Characteristic Declaration attribute handle |
| `ubluepy.Characteristic` | `getHandle()` | Characteristic value handle |
| `ubluepy.Characteristic` | `read()` / `write(data, with_response=...)` | Read / write characteristic values |

**Important for arbitrary 128-bit UUIDs:** The legacy SoftDevice discovery
representation does not necessarily resolve an *unregistered* vendor-specific
UUID: `service.uuid()`, `characteristic.uuid()` or `UUID.binVal()` may
still show `0x0000` or only the 16-bit portion. Do not use those values to
identify arbitrary vendor services or characteristics.

Instead, `readHandle(service.getStartHandle())` reads the **Primary Service
Declaration** (2 or 16 raw UUID bytes). For a characteristic,
`readHandle(characteristic.getDeclarationHandle())` reads the **Characteristic
Declaration** (1-byte properties, 2-byte value handle, then 2 or 16 raw UUID
bytes). UUID bytes are little-endian; reverse the 16 bytes to format the
canonical 128-bit UUID. Validate the value handle embedded in the declaration
before using it.

For the complete generic scan/connect/declaration-reading example, see
[`tests/isp1807_ble_raw_uuid.py`](../../../tests/isp1807_ble_raw_uuid.py).
Set `TARGET_ADDR` to the address of the test peripheral.

**Hardware-verified:** scan, connect, 16-bit and two distinct 128-bit service
bases and characteristic UUIDs via raw declaration reads, and characteristic
GATT Read. The arbitrary 128-bit UUID example does **not** require pre-registering
the UUID with `ubluepy.UUID`.

**Not yet hardware-verified:** characteristic Write -> Notify loopback,
automatic CCCD descriptor discovery, and regression testing of all existing
Peripheral functions. CCCD (UUID `0x2902`) must be identified using actual
descriptor discovery or an external GATT inspector; never assume that the
CCCD handle is `characteristic.getHandle() + 1`. Notify is distinct from
GATT Read.

There is currently no automatic full-128-bit UUID reconstruction in
`service.uuid()` / `characteristic.uuid()`. Use the raw declaration route
for generic 128-bit UUID matching.


### Central GATT UART settings Read + NUS Write -> external UART test

Run [`tests/isp1807_ble_central_gatt_rw.py`](../../../tests/isp1807_ble_central_gatt_rw.py)
with a NUS-compatible BLE-to-UART peripheral, such as the Switch Science
product 7453.

Wiring (check compatible 3.3 V logic and connect grounds):
- Peripheral UART TX -> ISP1807 P0.07 (UART0 RX)
- Peripheral UART RX <- ISP1807 P0.08 (UART0 TX; unused in this test)
- GND <-> GND

The test configures UART0 as 115200 8N1 on P0.08/P0.07. It uses
GATT Read on UART-settings UUID `0bf10001-7dfb-4e4a-b734-f40d695f67ab`
(only reads the settings; never writes or changes persistent configuration).
It then discovers the NUS RX characteristic UUID
`6e400002-b5a3-f393-e0a9-e50e24dcca9e`, writes the
`WRITE_DATA` payload (20 bytes maximum), and collects bytes from the
ISP1807 UART RX pin. It reports `RESULT: PASS` only when the complete
UART receive data equals the transmitted BLE payload; otherwise `FAIL`.
The peripheral must bridge BLE NUS writes onto its hardware UART TX at
the matching baud rate.

This exercises GATT Read for configuration, BLE Central Write Request/Command
for the NUS RX characteristic, and the external UART receive path. It deliberately
does **not** use CCCD or GATT Notify.
Separate tests are needed for the inverse UART -> BLE Notify direction.
Avoid writing to the peripheral's UART-configuration UUIDs
(`0bf10001...` / `0bf10002...`) as settings may persist in flash.

**Hardware-verified (2026-10-14):** On the ISP1807, the GATT Read of UART
settings (handle 16) returned `0a 00 00 00 08 07 06 03`; a NUS RX Write
Request to value handle 25 sent `isp1807-test`. The peer UART TX wired to
ISP1807 P0.07 returned exactly `isp1807-test` and the test printed
`RESULT: PASS`. This confirms the Central GATT Read and Write paths and the
BLE-to-UART bridge. CCCD discovery / Notify remains unverified.

## Raw BLE advertising data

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

## HEX conversion

The nRF52840 EXTRA_FEATURES level already enables the HEX conversion APIs.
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
