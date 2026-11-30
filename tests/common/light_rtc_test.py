import time
from light_rtc import LightRTC


class FakeTime:
    def __init__(self):
        self.now = 250

    def ticks_ms(self):
        return self.now

    def ticks_diff(self, a, b):
        return ((a - b + 128) % 256) - 128


fake = FakeTime()
rtc = LightRTC(1700000000, time_module=fake)
assert rtc.time_ms() == 1700000000000
fake.now = 4
assert rtc.time_ms() == 1700000000010
for _ in range(20):
    fake.now = (fake.now + 100) % 256
    rtc.update()
assert rtc.time_ms() == 1700000002010
assert rtc.time() == 1700000002
rtc.set_time(1800000000)
assert rtc.time_ms() == 1800000000000
fake.now = (fake.now + 128) % 256
try:
    rtc.update()
except RuntimeError:
    pass
else:
    raise AssertionError("ambiguous tick delta not rejected")

rtc = LightRTC(1700000000)
start = rtc.time_ms()
time.sleep_ms(1000)
elapsed = rtc.time_ms() - start
assert 950 <= elapsed <= 1500, elapsed
# Verify automatic updates WITHOUT calling a getter or update().
# Fake ticks make wraparound observable without waiting days.
fake = FakeTime()
rtc = LightRTC(1700000000, time_module=fake, timer_id=4,
               update_period_ms=100)
try:
    for step in range(1, 5):
        fake.now = (fake.now + 100) % 256
        expected = 1700000000000 + step * 100
        start = time.ticks_ms()
        # Inspect internal state to avoid triggering a manual update.
        while rtc._state[1] != expected:
            assert time.ticks_diff(time.ticks_ms(), start) < 2000
            time.sleep_ms(10)

    rtc.set_time(1800000000)
    fake.now = (fake.now + 50) % 256
    start = time.ticks_ms()
    while rtc._state[1] != 1800000000050:
        assert time.ticks_diff(time.ticks_ms(), start) < 2000
        time.sleep_ms(10)

    try:
        LightRTC(1700000000, timer_id=4)
    except OSError:
        pass
    else:
        raise AssertionError("duplicate LightRTC Timer accepted")
finally:
    rtc.deinit()

# No automatic update after deinit, and manual getters still work.
rtc.deinit()
saved = rtc._state
fake.now = (fake.now + 30) % 256
time.sleep_ms(300)
assert rtc._state == saved
assert rtc.time_ms() == 1800000000080

# Verify the released Timer can be reused.
rtc = LightRTC(1700000000, timer_id=4, update_period_ms=100)
try:
    time.sleep_ms(300)
    assert rtc._state[1] > 1700000000000
finally:
    rtc.deinit()

print("LightRTC PASS")
