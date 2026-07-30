#!/usr/bin/env python3
"""Generates the 3-layer cave fixture (a central cavern with multiple exits to
the surface) as authorable map source: three 16-bit grayscale PNG layers plus a
JSON manifest, written next to this script.

Layer doctrine (bottom-up): layer 0 = cave floor (fully defined); layer 1 =
cave ceiling (mountain underside); layer 2 = mountain outer top. Layers 1 and 2
bound one slab (the mountain rock); the EXITS are holes (pixel 0) punched
identically through that ceiling/ground pair -- shafts from the cave up to the
sky. This is a pure format/compiler fixture: the runtime samples layer 0 only,
so consuming the cave is the parallel sim stream's job (PLAN-structures Phase 4).

Run from anywhere:  python3 maps/cave_source/gen_cave.py
"""
import json
import math
import os
import struct
import zlib

W = H = 101
CELL_MM = 4000
CX = CY = (W - 1) / 2.0

# Exit shafts: (col, row, radius) in cells. The central skylight stays an open
# funnel; the four side shafts are walled (a lined elevator shaft).
CENTRAL_EXIT = (CX, CY, 12.0)
SIDE_EXITS = [(CX - 28, CY, 7.0), (CX + 28, CY, 7.0),
              (CX, CY - 28, 7.0), (CX, CY + 28, 7.0)]
EXITS = [CENTRAL_EXIT] + SIDE_EXITS


def is_exit(ix, iy):
    return any((ix - hx) ** 2 + (iy - hy) ** 2 <= hr * hr for hx, hy, hr in EXITS)


def is_side_exit(ix, iy):
    return any((ix - hx) ** 2 + (iy - hy) ** 2 <= hr * hr for hx, hy, hr in SIDE_EXITS)


def is_wall_ring(ix, iy):
    # A cell lining a side shaft: not itself a hole, but 8-adjacent to one.
    if is_exit(ix, iy):
        return False
    return any(
        (dx or dy) and is_side_exit(ix + dx, iy + dy)
        for dy in (-1, 0, 1)
        for dx in (-1, 0, 1)
    )


def radius(ix, iy):
    return math.hypot(ix - CX, iy - CY)


def floor_mm(ix, iy):
    # Gently varying cave floor, dipping to 0 in places (layer 0 pixel 0 is a
    # height, not a hole).
    return max(0, int(round(1200 + 1200 * math.sin(ix / 9.0) * math.cos(iy / 11.0))))


def ceiling_mm(ix, iy):
    # Domed cavern ceiling: high (~24 m) at the centre, pinching to ~6 m.
    dome = max(0.0, 1.0 - (radius(ix, iy) / 45.0) ** 2)
    return int(round(6000 + 18000 * dome))


def top_mm(ix, iy):
    # Mountain outer surface: a taller dome, above the ceiling everywhere.
    dome = max(0.0, 1.0 - (radius(ix, iy) / 60.0) ** 2)
    return int(round(40000 + 20000 * dome))


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W, H, 16, 0, 0, 0, 0)  # 16-bit grayscale
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[iy][ix]) for ix in range(W)) for iy in range(H)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def write_png8(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W, H, 8, 0, 0, 0, 0)  # 8-bit grayscale
    raw = b"".join(b"\x00" + bytes(samples[iy][ix] for ix in range(W)) for iy in range(H))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    layer0 = [[floor_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    layer1 = [[0 if is_exit(ix, iy) else ceiling_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    layer2 = [[0 if is_exit(ix, iy) else top_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(here, "cave_layer0.png"), layer0)
    write_png16(os.path.join(here, "cave_layer1.png"), layer1)
    write_png16(os.path.join(here, "cave_layer2.png"), layer2)

    # Kind masks lining the four side shafts: WALL_UP (2) on the ceiling pairs
    # WALL_DOWN (3) on the top. Layer 0 (the floor) has no mask.
    mask1 = [[2 if is_wall_ring(ix, iy) else 0 for ix in range(W)] for iy in range(H)]
    mask2 = [[3 if is_wall_ring(ix, iy) else 0 for ix in range(W)] for iy in range(H)]
    write_png8(os.path.join(here, "cave_layer1_kind.png"), mask1)
    write_png8(os.path.join(here, "cave_layer2_kind.png"), mask2)

    manifest = {
        "name": "cave",
        "cell_size_mm": CELL_MM,
        "layers": [
            {"heightmap": "cave_layer0.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "cave_layer1.png", "kind_mask": "cave_layer1_kind.png",
             "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "cave_layer2.png", "kind_mask": "cave_layer2_kind.png",
             "z_zero_mm": 0, "z_step_mm": 1},
        ],
    }
    with open(os.path.join(here, "cave.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print(f"wrote cave.json + 3 PNG layers + 2 kind masks ({W}x{H}) to {here}")


if __name__ == "__main__":
    main()
