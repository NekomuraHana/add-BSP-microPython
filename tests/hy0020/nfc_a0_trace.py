# Temporary A0 diagnostic. Requires the trace-enabled SWD firmware.
# Send one A0 attempt, remove the reader, then Ctrl-C to dump immediately.
import nfc
import time

EVENTS = ("?", "FIELD_ON", "FIELD_OFF", "SELECT", "RX", "RESULT",
          "TX_RETURN", "TX_END", "ERROR", "ARM")

def u32(b, i):
    return b[i] | (b[i+1] << 8) | (b[i+2] << 16) | (b[i+3] << 24)

nfc.stop()
nfc.init(writable=True)
nfc.write(4, b"\xde\xad\xbe\xef")
nfc.debug_trace(True)
nfc.start()
print("Send A0 once, then remove reader and press Ctrl-C (30s timeout)")
try:
    time.sleep(30)
except KeyboardInterrupt:
    pass
finally:
    nfc.stop()

raw = nfc.debug_trace()
print("Page 4:", nfc.read(4).hex())
print("Trace records:", len(raw) // 16)
print("RTC tick | event | selected/pending/field | len | b0 b1 | value")
for i in range(0, len(raw), 16):
    b = raw[i:i+16]
    flags = b[1]
    print("%06x %-10s %d/%d/%d len=%d %02x %02x val=%08x" %
          (u32(b, 12), EVENTS[b[0]], flags & 1, (flags >> 1) & 1,
           (flags >> 2) & 1, b[2], b[3], b[4], u32(b, 8)))
# RX: val=rx_status; RESULT: val=ACK/NAK/READ, b0=changed.
# TX_RETURN/ARM: val=nrfx return code; TX_RETURN len=4 means four bits.
