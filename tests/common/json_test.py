"""Verify native JSON APIs on HY0020 and ISP1807 without external wiring."""
import gc

gc.collect()
print("Heap before test:", gc.mem_free())

import json
import io

record = {
    "timestamp": 1700000000,
    "address": "aa:bb:cc:dd:ee:ff",
    "rssi": -65,
    "data": b"\x02\x01\x06".hex(),
    "flags": [True, False, None],
    "nested": {"count": 1},
}

encoded = json.dumps(record)
assert isinstance(encoded, str)
assert json.loads(encoded) == record
assert json.loads(json.dumps('quote"\\\n')) == 'quote"\\\n'
assert json.dumps([1, 2], separators=(",", ":")) == "[1,2]"

stream = io.StringIO()
json.dump(record, stream)
stream.seek(0)
assert json.load(stream) == record
stream.close()

try:
    json.loads("{invalid}")
except ValueError:
    pass
else:
    raise AssertionError("Invalid JSON accepted")

del record, encoded, stream
gc.collect()
print("Heap after test:", gc.mem_free())
print("RESULT: PASS")
