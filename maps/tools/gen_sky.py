#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates every classic map's small procedural sky equirectangular:
Raindance/Riverdance get a uniform rainy grey with a slightly darker
zenith, Katabatic a cold blue-black icy winter night sky (near-black zenith, a deep blue horizon
band), and the rest a table-driven two-colour vertical gradient picked for the map's vibe (SKIES
below). t2_dangerous_crossing is not in SKIES: it keeps its fetched Poly Haven photo (see
maps/tools/README.md). Gradient only -- no star sprinkle: render/star_renderer.hpp already draws
sharp per-pixel stars over the baked sky, and a sprinkle baked into this small a texture upscales
into large blurry blobs instead of points once it is stretched across the sky dome. Pure stdlib
(struct/zlib), like maps/*_source/gen_*.py -- no Pillow.

Row 0 is the image top, which world/map_compile_lib.cpp's loadSkyboxImage reads as the zenith
(straight up) with no vertical flip -- unlike the *_layer*.png heightmaps, whose gen_*.py scripts
flip on write to match loadHeightmapPng's own flip-on-load.

Deterministic (a pure function of (u, v), no RNG); each PNG is WIDTHxHEIGHT, well under the
512x256 cap this replaced the multi-hundred-KB JPGs with. Every manifest's skybox.equirect field
points at the generated file name already; this script only (re)writes the PNGs.

Run from anywhere:  python3 maps/tools/gen_sky.py [name ...]
"""
import argparse
import os
import struct
import sys
import zlib

WIDTH = 256
HEIGHT = 128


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


def gradient_pixel(zenith_rgb, horizon_rgb):
    """Returns a `pixel(u, v)` for a two-colour sky: `zenith_rgb` at v=0 (up)
    and v=1 (down), `horizon_rgb` at v=0.5, smoothstep-eased on
    `1 - |v - 0.5| / 0.5`, independent of u. Deterministic; components
    rounded to ints."""
    def pixel(u, v):
        del u
        t = 1.0 - abs(v - 0.5) / 0.5
        ease = t * t * (3.0 - 2.0 * t)
        return tuple(int(round(lerp(zenith_rgb[i], horizon_rgb[i], ease))) for i in range(3))
    return pixel


# Map name -> pixel function; the target path is
# maps/<name>_source/skybox/<name>_sky.png (t2_katabatic/t2_raindance keep
# their pre-existing katabatic_sky.png/raindance_sky.png names, see
# main()/_target_path). t2_dangerous_crossing is deliberately absent -- it
# keeps its fetched Poly Haven photo.
# ISSUE 26-12-15-13 Classic night and dark-sky maps: no stars, lit as day
SKIES = {
    "t2_raindance": raindance_pixel,
    "t2_riverdance": raindance_pixel,
    "t1_raindance": raindance_pixel,
    "ta_raindance": raindance_pixel,
    "t2_katabatic": katabatic_pixel,
    "ta_katabatic": gradient_pixel((120, 150, 200), (200, 215, 230)),
    "t1_dangerous_crossing": gradient_pixel((110, 120, 135), (170, 178, 190)),
    "t1_rollercoaster": gradient_pixel((150, 90, 60), (215, 170, 130)),
    "t1_stonehenge": gradient_pixel((110, 120, 135), (170, 178, 190)),
    "t1_scarabrae": gradient_pixel((90, 130, 190), (190, 205, 225)),
    "t2_scarabrae": gradient_pixel((90, 130, 190), (190, 205, 225)),
    "ta_dangerous_crossing": gradient_pixel((110, 120, 135), (170, 178, 190)),
    "ta_arx_novena": gradient_pixel((60, 70, 110), (200, 150, 110)),
    "ta_drydock": gradient_pixel((70, 110, 180), (190, 200, 210)),
    "ta_bella_omega": gradient_pixel((150, 110, 80), (225, 190, 150)),
    "ta_permafrost": gradient_pixel((150, 170, 200), (225, 232, 240)),
    "ta_stonehenge": gradient_pixel((110, 120, 135), (170, 178, 190)),
    "ta_sun_star": gradient_pixel((70, 110, 180), (215, 200, 170)),
    "ta_terminus": gradient_pixel((90, 130, 190), (190, 205, 225)),
    "t2_slapdash": gradient_pixel((90, 130, 190), (190, 205, 225)),
    "t2_quagmire": gradient_pixel((90, 130, 190), (190, 205, 225)),
    "t2_damnation": gradient_pixel((90, 130, 190), (190, 205, 225)),
    "t2_reversion": gradient_pixel((40, 50, 80), (110, 120, 140)),
    "t2_sanctuary": gradient_pixel((40, 50, 80), (110, 120, 140)),
    "t2_firestorm": gradient_pixel((10, 12, 30), (50, 60, 90)),
    "t2_desiccator": gradient_pixel((70, 110, 180), (215, 200, 170)),
    "t2_death_birds_fly": gradient_pixel((120, 90, 60), (215, 180, 140)),
    "t1_ice_ridge": gradient_pixel((150, 170, 200), (225, 232, 240)),
    "t1_snowblind": gradient_pixel((150, 170, 200), (225, 232, 240)),
    "ubd_rabbit_hole": gradient_pixel((40, 95, 200), (150, 195, 240)),
}


def render(width, height, pixel_fn):
    """Evaluates `pixel_fn(u, v)` over a width x height grid (u, v in [0, 1], row 0 = v = 0 = the
    image top)."""
    return [[pixel_fn(x / (width - 1), y / (height - 1)) for x in range(width)]
            for y in range(height)]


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


# Pre-existing file names, kept so already-authored manifests do not need to
# change their skybox.equirect field.
_LEGACY_FILENAMES = {
    "t2_katabatic": "katabatic_sky.png",
    "t2_raindance": "raindance_sky.png",
}


def _target_path(maps_dir, name):
    filename = _LEGACY_FILENAMES.get(name, "{}_sky.png".format(name))
    return os.path.join(maps_dir, "{}_source".format(name), "skybox", filename)


def main(argv=None):
    """`gen_sky.py [name ...]`: writes the listed maps' skies (all of SKIES
    when none given). Existing file names for t2_katabatic/t2_raindance are
    unchanged (`katabatic_sky.png`, `raindance_sky.png`); every other map's
    file is `<name>_sky.png`. Exit 2 on an unknown name."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names", nargs="*",
                        help="map names to (re)generate skies for; all of SKIES when none given")
    args = parser.parse_args(argv)

    names = args.names if args.names else sorted(SKIES.keys())
    unknown = [name for name in names if name not in SKIES]
    if unknown:
        print("gen_sky: unknown map(s) {}; known: {}".format(
            ", ".join(unknown), ", ".join(sorted(SKIES))), file=sys.stderr)
        return 2

    here = os.path.dirname(os.path.abspath(__file__))
    maps_dir = os.path.dirname(here)
    for name in names:
        path = _target_path(maps_dir, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        write_png_rgb8(path, render(WIDTH, HEIGHT, SKIES[name]))
        print("wrote {} ({}x{})".format(path, WIDTH, HEIGHT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
