"""Build lossless runtime tables from the original DV01 pose files."""
from pathlib import Path
import struct
import sys
import zlib

STRIDE = 189 * 4
SOURCE = Path(__file__).resolve().parent


def read(name):
    data = (SOURCE / (name + ".motion")).read_bytes()
    magic, count = struct.unpack("<4sI", data[:8])
    raw = zlib.decompress(data[8:])
    if magic != b"DV01" or not count or len(raw) != count * STRIDE:
        raise ValueError(f"Unexpected motion layout for {name}")
    return raw


def encode(raw):
    # Byte columns keep unrelated floats apart. Deltas wrap modulo 256.
    prev = bytes(STRIDE) + raw
    delta = bytes((a - b) % 256 for a, b in zip(raw, prev))
    columns = b"".join(delta[i::STRIDE] for i in range(STRIDE))
    return struct.pack("<4sI", b"DV02", len(raw) // STRIDE) + zlib.compress(columns, 9)


def patch(raw, base, index, packed):
    rows = [struct.pack("<I", pos // STRIDE) + raw[pos:pos + STRIDE]
            for pos in range(0, len(raw), STRIDE)
            if raw[pos:pos + STRIDE] != base[pos:pos + STRIDE]]
    # Bind the patch to the zlib trailer of the exact base table.
    header = struct.pack("<4sIII", b"DP02", len(raw) // STRIDE, index, len(rows))
    return header + packed[-4:] + zlib.compress(b"".join(rows), 9)


def build(out, breeds):
    out.mkdir(parents=True, exist_ok=True)
    bases = []
    for index, name in enumerate(breeds):
        raw = read(name)
        packed = encode(raw)
        for base_index, base, data in bases:
            if len(raw) == len(base):
                candidate = patch(raw, base, base_index, data)
                if len(candidate) < len(packed):
                    packed = candidate
        if packed.startswith(b"DV02"):
            bases.append((index, raw, packed))  # No chained dependencies.
        (out / (name + ".motion")).write_bytes(packed)


if __name__ == "__main__":
    build(Path(sys.argv[1]), sys.argv[2:])
