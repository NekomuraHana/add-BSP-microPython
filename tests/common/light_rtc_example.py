"""LightRTC usage example for HY0020 BSP v0.3.0 or later.

No wiring or test_config.py required. Run from REPL or adapt for main.py.
Replace the example Unix timestamp with the actual UTC epoch seconds
obtained from a host or another trusted time source at startup.
"""
import time
from light_rtc import LightRTC

INITIAL_UNIXTIME = 1700000000  # Example only; not the current time.

# Initialize once at startup.
rtc = LightRTC(INITIAL_UNIXTIME)

# Optional: correct the clock when a new Unix timestamp is received.
# rtc.set_time(new_unixtime)

# Read the same clock in seconds and milliseconds.
# Each getter also updates the clock, so update() is not needed here.
for _ in range(10):
    print("UNIXTIME [s]:", rtc.time())
    print("UNIXTIME [ms]:", rtc.time_ms())
    time.sleep_ms(1000)

# If no timestamp is needed during normal processing, call rtc.update()
# periodically in the main loop (well within half the ticks_ms period).
# Do not call LightRTC methods directly from a hardware IRQ.
# If using micropython.schedule(), keep access serialized in VM context.
# The clock is not retained across reset; initialize it again on startup.
