"""Checks printerrevived-wia's bitmap conversion, the part of the Windows helper that needs no scanner.

    python tools/check-wia-helper.py path/to/printerrevived-wia.exe
"""
import pathlib
import struct
import subprocess
import sys
import tempfile

HELPER = sys.argv[1]
W, H = 5, 3


def bmp(bits, rows, palette=b"", top_down=False, cut=0):
    """`rows` are packed pixel rows, top row first."""
    body = b"".join(r + bytes(-len(r) % 4) for r in (rows if top_down else rows[::-1]))
    at = 54 + len(palette)
    head = b"BM" + struct.pack("<IHHI", at + len(body), 0, 0, at)
    info = struct.pack("<IiiHHIIiiII", 40, W, -H if top_down else H, 1, bits, 0, len(body), 0, 0, len(palette) // 4, 0)
    data = head + info + palette + body
    return data[: len(data) - cut] if cut else data


def convert(data):
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = pathlib.Path(tmp, "in.bmp"), pathlib.Path(tmp, "out.raw")
        src.write_bytes(data)
        code = subprocess.run([HELPER, "-B", src, "-r", "200", "-S", dst]).returncode
        return code, dst.read_bytes() if dst.exists() else b""


def expect(name, data, channels, pixels, rows=H):
    code, out = convert(data)
    head = f"SCAN1 {W} {rows} {channels} 200".ljust(63).encode() + b"\n"
    assert code == 0, f"{name}: exit {code}"
    assert out[:64] == head, f"{name}: header {out[:64]!r}"
    assert out[64:] == pixels, f"{name}: wrong pixels"
    print("ok   ", name)


rgb = [[(x * 40, y * 90, 255 - x * 20) for x in range(W)] for y in range(H)]
flat = bytes(v for row in rgb for px in row for v in px)
bgr = [b"".join(bytes(px[::-1]) for px in row) for row in rgb]
bgrx = [b"".join(bytes(px[::-1]) + b"\0" for px in row) for row in rgb]
expect("24 bit", bmp(24, bgr), 3, flat)
expect("24 bit, top row first", bmp(24, bgr, top_down=True), 3, flat)
expect("32 bit", bmp(32, bgrx), 3, flat)
expect("cut short keeps the lower rows", bmp(24, bgr, cut=16), 3, flat[W * 3:], rows=H - 1)

gray = [bytes(x * 50 + y for x in range(W)) for y in range(H)]
ramp = b"".join(bytes((i, i, i, 0)) for i in range(256))
expect("8 bit gray", bmp(8, gray, ramp), 1, b"".join(gray))
mono = [bytes([0b10100000]), bytes([0b01011000]), bytes([0b11111000])]
bw = bytes((0, 0, 0, 0, 255, 255, 255, 0))
bits = b"".join(bytes(255 if row[0] >> (7 - x) & 1 else 0 for x in range(W)) for row in mono)
expect("1 bit", bmp(1, mono, bw), 1, bits)

for name, data in {"empty": b"", "not a bitmap": b"x" * 200, "header only": bmp(24, bgr)[:54],
                   "huge size": bmp(24, bgr)[:18] + struct.pack("<ii", 2**31 - 1, 2**31 - 1) + bmp(24, bgr)[26:],
                   "missing palette": bmp(8, gray, ramp)[:200]}.items():
    code, _ = convert(data)
    assert code in (3, 5), f"{name}: exit {code}"
    print("ok    refuses", name)
