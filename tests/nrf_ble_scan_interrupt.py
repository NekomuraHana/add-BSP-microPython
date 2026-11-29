# Run from REPL; press Ctrl+C during SCAN START, then run I2C/SPI tests.
# Repeat with interrupt during WAIT as a control. No explicit GC/reset.
from ubluepy import Scanner
import time

scanner = Scanner()
while True:
    print("SCAN START")
    entries = scanner.scan(1000)
    print("SCAN END", len(entries))
    print("WAIT")
    time.sleep_ms(3000)
