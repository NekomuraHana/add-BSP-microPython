MCU_SERIES = m4
MCU_VARIANT = nrf52
MCU_SUB_VARIANT = nrf52832
SOFTDEV_VERSION = 6.1.1

# HY0020 uses the 512 KiB / 64 KiB nRF52832.
LD_FILES += boards/nrf52832_512k_64k.ld

# Match the Adafruit nRF52 bootloader memory map used by the Akizuki kit.
HY0020_NO_BOOTLOADER ?= 0
ifeq ($(HY0020_NO_BOOTLOADER),1)
NRF_DEFINES += -DHY0020_NO_BOOTLOADER=1
FROZEN_MANIFEST = $(BOARD_DIR)/manifest_standalone.py
LD_FILES += $(BOARD_DIR)/hy0020_standalone.ld
else
LD_FILES += $(BOARD_DIR)/hy0020_adafruit_bootloader.ld
endif

NRF_DEFINES += -DNRF52832_XXAA

MICROPY_VFS_LFS2 = 1
# External SD cards use FAT; internal flash remains LFS2.
MICROPY_VFS_FAT = 1

# Mount internal flash at /; the REPL-mode selector is P0.12 for DFU builds
# and P0.20 for standalone builds (selected at compile time).
FROZEN_MANIFEST ?= $(BOARD_DIR)/manifest.py

# Standalone includes NFCT; DFU exposes an error-only API, no NFCT driver.
ifeq ($(HY0020_NO_BOOTLOADER),1)
ifneq ($(SD),s132)
$(error HY0020_NFC requires SD=s132)
endif
NRF_DEFINES += -DHY0020_NFC=1 -DNRFX_NFCT_ENABLED=1 -DNRFX_NFCT_CONFIG_TIMER_INSTANCE_ID=4
# nrfx_nfct uses NRFX_TIMER_DEFAULT_CONFIG before overriding its priority.
# Match the nRF port's application IRQ priority (6, allowed by S132).
NRF_DEFINES += -DNRFX_TIMER_DEFAULT_CONFIG_IRQ_PRIORITY=6
SRC_C += $(BOARD_DIR)/nfc/modnfc.c $(BOARD_DIR)/nfc/pin_config.c
SRC_NRFX += lib/nrfx/drivers/src/nrfx_nfct.c
else
SRC_C += $(BOARD_DIR)/nfc/modnfc_disabled.c
endif
