#!/usr/bin/env python3
"""Turns a Tribes: Ascend `.r16` heightmap into a map-source layer PNG with one height factor.

Usage:
    python3 maps/tools/r16_to_layer.py --r16 maps/classic_import/ta/outs/arx.r16 --size 513 513 \\
        --m-per-unit 0.01 --out maps/ta_arx_novena_source/ta_arx_novena_layer0.png

Every `.r16` sample becomes one PNG sample (no crop, no resampling); the file's first row is the
south row. A level `v` becomes `(v - vmin) * Q` metres, written at 1/32 m per PNG unit, so the
manifest layer decodes it with `z_zero_mm` 0 and `z_step_mm` 31.25. Prints the PNG size and
`relief_m`. maps/tools/README.md gives the command for each TA map.
"""

import argparse
import sys

from ter_to_source import read_r16, write_png16

PNG_UNITS_PER_METRE = 32
PNG_MAX = 65535


def r16_to_grid(levels, m_per_unit):
    """\\brief Turns .r16 levels into a write_png16 grid at 1/32 m per level.

    \\pre `levels` rectangular, non-empty, ints in [0, 65535].
    \\detail Returns `[[round((v - vmin) * m_per_unit * 32) for v in row] for row in levels]`,
    `vmin` the minimum over all of `levels`; row order unchanged (row 0 = the file's first row,
    south). So the lowest sample is 0 and decoding at z_step 31.25 mm gives
    (v - vmin) * m_per_unit metres within 1/64 m.
    \\throws ValueError if any result exceeds 65535 or `m_per_unit <= 0`.
    """
    if m_per_unit <= 0:
        raise ValueError("m_per_unit must be positive, got {}".format(m_per_unit))
    vmin = min(min(row) for row in levels)
    scale = m_per_unit * PNG_UNITS_PER_METRE
    grid = [[int(round((v - vmin) * scale)) for v in row] for row in levels]
    top = max(max(row) for row in grid)
    if top > PNG_MAX:
        raise ValueError("height {} exceeds {} at m_per_unit {}".format(top, PNG_MAX, m_per_unit))
    return grid


def main(argv=None):
    """\\brief The CLI: reads --r16 at --size W H, writes --out with r16_to_grid at --m-per-unit
    and prints `<W>x<H> relief_m <(vmax - vmin) * Q>`.
    \\return 0 on success; 2 with a message on stderr when the file's byte count does not match
    --size (read_r16's ValueError) or r16_to_grid raises ValueError."""
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--r16", required=True, help="raw little-endian u16 heightmap")
    parser.add_argument("--size", required=True, type=int, nargs=2, metavar=("W", "H"),
                        help="columns and rows of the .r16")
    parser.add_argument("--m-per-unit", dest="m_per_unit", required=True, type=float,
                        help="metres per .r16 level (Q)")
    parser.add_argument("--out", required=True, help="layer PNG to write")
    args = parser.parse_args(argv)

    with open(args.r16, "rb") as handle:
        data = handle.read()
    try:
        levels = read_r16(data, args.size[0], args.size[1])
        grid = r16_to_grid(levels, args.m_per_unit)
    except ValueError as error:
        print("r16_to_layer: {}".format(error), file=sys.stderr)
        return 2
    write_png16(args.out, grid)
    vmin = min(min(row) for row in levels)
    vmax = max(max(row) for row in levels)
    print("r16_to_layer: {}x{} relief_m {:.2f}".format(
        args.size[0], args.size[1], (vmax - vmin) * args.m_per_unit))
    return 0


if __name__ == "__main__":
    sys.exit(main())
