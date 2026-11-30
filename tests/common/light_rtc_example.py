"""LightRTC example for HY0020 BSP v0.3.0+; requires unused Timer4.

Replace INITIAL_UNIXTIME with UTC epoch seconds from a trusted time source.
"""
import time
from light_rtc import LightRTC

INITIAL_UNIXTIME = 1700000000  # Example only, not the current time.

# Automatic update every 10 seconds; RTC1 remains the clock source.
rtc = LightRTC(INITIAL_UNIXTIME, timer_id=4)

try:
    # Simulate application work without reading the clock for a while.
    time.sleep_ms(12000)
    for _ in range(10):
        print("UNIXTIME [s]:", rtc.time())
        print("UNIXTIME [ms]:", rtc.time_ms())
        time.sleep_ms(1000)

    # Optional correction when a new timestamp is received:
    # rtc.set_time(new_unixtime)
finally:
    rtc.deinit()  # Release Timer4 even on Ctrl+C.

# Manual mode is also available: rtc = LightRTC(INITIAL_UNIXTIME)
# In manual mode call update() or a getter within half the tick period.
# Automatic mode requires the VM to service scheduled callbacks in time.
# Never call clock methods directly from IRQ; reserve the Timer exclusively.
# Reinitialize the clock after reset.
