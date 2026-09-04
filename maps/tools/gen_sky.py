#!/usr/bin/env python3
"""Generates the two small procedural sky equirectangulars that replaced the classic maps'
mismatched stock-photo skyboxes (2026-09-04 playtest finding: "skyboxes of katabatic and raindance
are not fit as sky boxes"): Raindance gets a uniform rainy grey with a slightly darker zenith,
Katabatic a cold blue-black icy winter night sky (near-black zenith, a deep blue horizon band, a
faint star sprinkle). Pure stdlib (struct/zlib), like maps/*_source/gen_*.py -- no Pillow.

Row 0 is the image top, which world/map_compile_lib.cpp's loadSkyboxImage reads as the zenith
(straight up) with no vertical flip -- unlike the *_layer*.png heightmaps, whose gen_*.py scripts
flip on write to match loadHeightmapPng's own flip-on-load.

Deterministic (a fixed RNG seed for the star sprinkle); each PNG is WIDTHxHEIGHT, well under the
512x256 cap this replaced the multi-hundred-KB JPGs with. The two manifests' skybox.equirect
fields point at the generated file names already; this script only (re)writes the PNGs.

Run from anywhere:  python3 maps/tools/gen_sky.py
"""
import os
import random
import struct
import zlib

WIDTH = 256
HEIGHT = 128
STAR_SEED = 20260904
STAR_COUNT = 220


def lerp(a, b, t):
    return a + (b - a) * t


def clamp01(t):
    return 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)


def raindance_pixel(u, v):
    """Uniform rainy grey, slightly darker at the zenith (v near 0, straight up) and flat
    everywhere past a narrow band near the top."""
    del u
    base = (150, 150, 156)
    zenith = (108, 108, 114)
    band = clamp01(1.0 - v / 0.2)  # 1 at the zenith, 0 by 20% of the way down from the top
    ease = band * band * (3.0 - 2.0 * band)
    return tuple(int(round(lerp(base[i], zenith[i], ease))) for i in range(3))


def katabatic_pixel(u, v):
    """Cold winter night sky: near-black zenith/nadir, a deep blue horizon band centred at
    v=0.5 (the equator, i.e. the horizon on every side)."""
    del u
    zenith = (4, 5, 14)
    horizon = (18, 34, 82)
    t = 1.0 - abs(v - 0.5) / 0.5  # 0 at the zenith or nadir, 1 at the horizon band
    ease = t * t * (3.0 - 2.0 * t)
    return tuple(int(round(lerp(zenith[i], horizon[i], ease))) for i in range(3))


def add_stars(pixels, width, height, rng, count):
    """Sprinkles `count` faint-to-bright single-pixel stars into the sky's upper half (above the
    horizon band, v < 0.45) -- a night-sky-only touch, so raindance's daytime overcast never calls
    this."""
    for _ in range(count):
        x = rng.randrange(width)
        y = rng.randrange(int(height * 0.45))
        boost = rng.randint(60, 170)
        r, g, b = pixels[y][x]
        pixels[y][x] = (min(255, r + boost), min(255, g + boost), min(255, b + boost))


def render(width, height, pixel_fn, stars):
    """Evaluates `pixel_fn(u, v)` over a width x height grid (u, v in [0, 1], row 0 = v = 0 = the
    image top), optionally sprinkling stars (see add_stars) afterwards."""
    pixels = []
    for y in range(height):
        v = y / (height - 1)
        row = [pixel_fn(x / (width - 1), v) for x in range(width)]
        pixels.append(row)
    if stars:
        add_stars(pixels, width, height, random.Random(STAR_SEED), STAR_COUNT)
    return pixels


def write_png_rgb8(path, pixels):
    """Writes `pixels` (row 0 = top, one (r, g, b) tuple per pixel) as an 8-bit RGB PNG,
    stdlib-only (struct + zlib), matching maps/*_source/gen_*.py's write_png16 pattern for the
    grayscale heightmaps (same chunk-framing helper, RGB color type instead of 16-bit grayscale)."""
    height = len(pixels)
    width = len(pixels[0])

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8-bit depth, RGB color type
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">BBB", *pixels[row][col]) for col in range(width))
        for row in range(height)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    maps_dir = os.path.dirname(here)

    targets = [
        (os.path.join(maps_dir, "raindance_t2_source", "skybox", "raindance_sky.png"),
         raindance_pixel, False),
        (os.path.join(maps_dir, "katabatic_t2_source", "skybox", "katabatic_sky.png"),
         katabatic_pixel, True),
    ]
    for path, pixel_fn, stars in targets:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        write_png_rgb8(path, render(WIDTH, HEIGHT, pixel_fn, stars))
        print(f"wrote {path} ({WIDTH}x{HEIGHT})")


if __name__ == "__main__":
    main()
