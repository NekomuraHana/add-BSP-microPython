"""Unix clock based on monotonic ticks, with optional Timer updates.

Timer mode uses a hardware Timer only to schedule updates in VM context.
The caller must reserve the selected Timer exclusively. Pending callbacks
must be serviced within half the tick period; long VM stalls are not safe.
No persistence across reset. Call public methods from one VM context only.
"""
import time
import micropython
from machine import Timer

# Root active instances and use a plain function for the nRF Timer callback.
_owners = [None] * 5


def _timer_irq(timer):
    # No iterator, bound method creation or clock arithmetic in the IRQ.
    i = 1
    while i < len(_owners):
        rtc = _owners[i]
        if rtc is not None and rtc._timer is timer:
            if rtc._active and not rtc._pending:
                rtc._pending = True
                try:
                    micropython.schedule(_scheduled_update, rtc)
                except RuntimeError:
                    # Full queue: retry on the next hardware period.
                    rtc._pending = False
            return
        i += 1


def _scheduled_update(rtc):
    try:
        if rtc._active and not rtc._busy:
            rtc.update()
    finally:
        rtc._pending = False


class LightRTC:
    def __init__(self, unixtime, time_module=time, *, timer_id=None,
                 update_period_ms=10000):
        self._time = time_module
        self._timer = None
        self._timer_id = timer_id
        self._active = False
        self._pending = False
        self._busy = False
        self.set_time(unixtime)

        if timer_id is None:
            return
        if not isinstance(timer_id, int) or not 1 <= timer_id <= 4:
            raise ValueError("LightRTC timer_id must be 1..4")
        # nRF Timer runs at 1 MHz with a 24-bit counter.
        if not isinstance(update_period_ms, int) or not 1 <= update_period_ms <= 16000:
            raise ValueError("LightRTC update_period_ms must be 1..16000")
        if _owners[timer_id] is not None:
            raise OSError("LightRTC timer already in use")

        _owners[timer_id] = self
        try:
            self._timer = Timer(timer_id, period=update_period_ms * 1000,
                                mode=Timer.PERIODIC, callback=_timer_irq)
            self._active = True
            self._timer.start()
        except BaseException:
            self.deinit()
            raise

    def set_time(self, unixtime):
        if self._busy:
            raise RuntimeError("LightRTC update in progress")
        try:
            self._busy = True
            # Publish timestamp and tick together to avoid a partial update.
            self._state = (self._time.ticks_ms(), int(unixtime) * 1000)
        finally:
            self._busy = False

    def update(self):
        if self._busy:
            raise RuntimeError("LightRTC update in progress")
        try:
            self._busy = True
            last_ticks, unix_ms = self._state
            now = self._time.ticks_ms()
            elapsed = self._time.ticks_diff(now, last_ticks)
            if elapsed < 0:
                raise RuntimeError("LightRTC tick interval exceeded")
            self._state = (now, unix_ms + elapsed)
        finally:
            self._busy = False

    def time_ms(self):
        self.update()
        return self._state[1]

    def time(self):
        return self.time_ms() // 1000

    def deinit(self):
        """Release the Timer; the clock continues in manual-update mode."""
        self._active = False
        timer = self._timer
        if timer is not None:
            try:
                timer.stop()
            finally:
                timer.deinit()
            self._timer = None
        timer_id = self._timer_id
        if timer_id is not None and _owners[timer_id] is self:
            _owners[timer_id] = None
        # A previously queued callback sees _active == False and does nothing.
