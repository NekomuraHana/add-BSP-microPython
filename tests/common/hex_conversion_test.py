"""Verify built-in and binascii HEX APIs on HY0020 and ISP1807."""
import gc

gc.collect()
print("Heap before test:", gc.mem_free())

data = b"\x00\x01\x0f\x10\x80\xff"
expected = "00010f1080ff"

assert data.hex() == expected
assert isinstance(data.hex(), str)
assert bytes.fromhex(expected) == data
assert bytes.fromhex("00 01 0F 10 80 FF") == data
assert b"".hex() == ""
assert bytes.fromhex("") == b""

try:
    bytes.fromhex("gg")
except ValueError:
    pass
else:
    raise AssertionError("Invalid HEX accepted")

# Import only to verify compatibility with the binascii API.
import binascii

assert binascii.hexlify(data) == b"00010f1080ff"
assert isinstance(binascii.hexlify(data), bytes)
assert binascii.unhexlify(b"00010f1080ff") == data
assert binascii.hexlify(b"") == b""
assert binascii.unhexlify(b"") == b""
assert binascii.a2b_base64(binascii.b2a_base64(data)) == data

try:
    binascii.unhexlify(b"gg")
except ValueError:
    pass
else:
    raise AssertionError("Invalid HEX accepted by binascii")

gc.collect()
print("Heap after test:", gc.mem_free())
print("RESULT: PASS")
