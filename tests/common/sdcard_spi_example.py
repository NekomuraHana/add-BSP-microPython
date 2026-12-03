"""Example: mount an existing FAT32 microSD, append and read a text log.

HY0020 SPI1 defaults below; adapt to your wiring. No formatting is performed.
Use a 3.3 V card interface. Close and unmount before removing the card.
"""
from machine import Pin, SPI
from sdcard import SDCard
import time
import vfs
import os

SPI_ID = 1
SCK = "P0_05"
MOSI = "P0_04"
MISO = "P0_02"
CS = "P0_03"
BAUDRATE = 1000000
MOUNT_POINT = "/sd"
LOG_PATH = MOUNT_POINT + "/example.log"


def main():
    cs = Pin(CS, Pin.OUT, value=1)
    spi = SPI(SPI_ID, baudrate=125000, polarity=0, phase=0,
              sck=Pin(SCK), mosi=Pin(MOSI), miso=Pin(MISO))
    mounted = False
    try:
        time.sleep_ms(50)
        sd = SDCard(spi, cs, baudrate=BAUDRATE)
        vfs.mount(vfs.VfsFat(sd), MOUNT_POINT)
        mounted = True

        print("SD files:", os.listdir(MOUNT_POINT))
        print("Sectors:", sd.ioctl(4, 0))

        # Append rather than overwrite existing log data.
        with open(LOG_PATH, "a") as f:
            for i in range(3):
                f.write("sample %d, ticks_ms=%d\n" % (i, time.ticks_ms()))
                f.flush()
                time.sleep_ms(250)

        # Stream the file to avoid loading a large log into RAM.
        with open(LOG_PATH, "r") as f:
            for line in f:
                print(line.rstrip())

    finally:
        try:
            if mounted:
                vfs.umount(MOUNT_POINT)
        finally:
            cs.value(1)
            spi.deinit()


main()
