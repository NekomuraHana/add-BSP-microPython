"""Run on HY0020 or ISP1807 with a nearby advertising BLE device."""
from ubluepy import Scanner
import gc


def to_hex(data):
    return "".join("%02x" % value for value in data)


scanner = Scanner()
checked = 0
for attempt in range(4):
    entries = scanner.scan(250)
    for entry in entries:
        raw = entry.getRawScanData()
        assert isinstance(raw, bytes)
        # Avoid passing malformed/padded advertisements to the legacy parser.
        offset = 0
        expected = []
        while offset < len(raw):
            length = raw[offset]
            if length == 0 or offset + 1 + length > len(raw):
                break
            expected.append((raw[offset + 1], raw[offset + 2:offset + 1 + length]))
            offset += 1 + length
        if raw and offset == len(raw):
            parsed = entry.getScanData()
            assert len(parsed) == len(expected)
            for item, pair in zip(parsed, expected):
                assert item[0] == pair[0]
                assert bytes(item[2]) == pair[1]
            assert entry.getRawScanData() == raw
            print(entry.addr(), entry.rssi(), to_hex(raw))
            checked += 1
            if checked == 1:
                saved = raw
                saved_hex = to_hex(raw)
            del parsed
        del raw, expected
    del entries
    gc.collect()

if checked:
    assert to_hex(saved) == saved_hex
    print("RESULT: PASS", checked)
else:
    print("RESULT: INCONCLUSIVE (no complete non-empty advertisement)")
