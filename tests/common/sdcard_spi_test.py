"""Manual test with a backed-up FAT32 card; adjust wiring as needed."""
from machine import SPI, Pin
from sdcard import SDCard
import time
import vfs
import os
import gc

PATH = "/sd/sdtest.tmp"
cs = Pin("P0_03", Pin.OUT, value=1)
spi = SPI(1, baudrate=125000, polarity=0, phase=0,
          sck=Pin("P0_05"), mosi=Pin("P0_04"), miso=Pin("P0_02"))
mounted = False
try:
    gc.collect()
    print("Heap before SD:", gc.mem_free())
    time.sleep_ms(50)
    sd = SDCard(spi, cs, baudrate=1000000)
    assert sd.ioctl(5, 0) == 512
    assert sd.ioctl(4, 0) > 0
    print("Sectors:", sd.ioctl(4, 0))
    buf = bytearray(1024)
    sd.readblocks(0, buf)
    print("Sector zero signature:", bytes(buf[510:512]))
    del buf
    vfs.mount(vfs.VfsFat(sd), "/sd")
    mounted = True
    assert "sdtest.tmp" not in [name.lower() for name in os.listdir("/sd")], "Existing test file; remove manually"
    payload = bytes(range(256)) * 4
    start = time.ticks_ms()
    with open(PATH, "wb") as f:
        for _ in range(16):
            assert f.write(payload) == len(payload)
        f.flush()
    print("Write+flush ms:", time.ticks_diff(time.ticks_ms(), start))
    vfs.umount("/sd")
    mounted = False
    vfs.mount(vfs.VfsFat(sd), "/sd")
    mounted = True
    with open(PATH, "rb") as f:
        for _ in range(16):
            assert f.read(len(payload)) == payload
        assert not f.read(1)
    os.remove(PATH)
    gc.collect()
    print("Heap mounted:", gc.mem_free())
finally:
    try:
        if mounted:
            vfs.umount("/sd")
    finally:
        cs.value(1)
        spi.deinit()

print("RESULT: PASS")
