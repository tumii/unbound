#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubd_drop" map: a water surface frozen just after a drop
hit it -- a 30 m peak in the middle and concentric ripples around it -- with bone-white towers
standing in the ripples inside a round play area of 200 m radius.

Spawn zones: the north (team 2) and south (team 1) fifths of the play circle, inset 2 m.

Objective: a team 0 (MERC) flag_stand on the big sphere's apex; it is in play only in modes where
flag scoring counts (server/flag_presence.hpp).

Frame: +x east, +y north, the map centre at (0, 0). Azimuth `az` is the compass angle (0 = N,
90 = E): x = r sin(az), y = r cos(az). Every height below is first computed in "wave space",
where the ripples' flat rest level is z = 0; the whole map is then raised by z_rest whole metres
so the lowest terrain sample sits at or above z = 0.

The towers are placed first (their heights are fixed relative to the rest level); the ripple
amplitude A is then shrunk by 10% steps until every tower shows at least CLEARANCE_M of itself
above the highest terrain in its footprint. The script fails (exit 1) if A would drop below 1 m.

Outputs (next to this script, byte-identical on every run): ubd_drop.json, ubd_drop_layer0.png and ubd_drop_sky.png.
Run from anywhere: python3 maps/ubd_drop_source/gen_drop.py
"""
import json
import math
import os
import struct
import sys
import zlib

SKY_SIZE = (64, 32)
SKY_COLOR = (20, 20, 30)
SKY_FACE_SIZE = 64
MOON_AZIMUTH_DEG = 135
MOON_ELEVATION_DEG = 45
MOON_DIAMETER_DEG = 1.06
MOON_COLOR = [0.80, 0.86, 1.0]
MOON_INTENSITY = 0.6
MOON_AMBIENT = 0.65

GRID = 401
CELL_MM = 1000
HALF_EXTENT_M = (GRID - 1) * CELL_MM / 1000.0 / 2.0

PLAY_RADIUS_M = 200.0

PEAK_HEIGHT_M = 30.0
PEAK_WIDTH_M = 16.0
RIPPLE_DECAY_M = 100.0
RIPPLE_WAVELENGTH_M = 40.0
RIPPLE_CREST_M = 110.0
START_AMPLITUDE_M = 7.0
AMPLITUDE_SHRINK = 0.9
MIN_AMPLITUDE_M = 1.0

CORNER_EDGE_MARGIN_M = 1.0
CORNER_OFFSET_M = (PLAY_RADIUS_M - CORNER_EDGE_MARGIN_M) / math.sqrt(2.0)
CORNER_TOP_M = 20.0
CORNER_TOP_RADIUS_M = 5.0
CORNER_BOTTOM_RADIUS_M = 6.0

RING_TOP_RADIUS_M = 1.5
RING_BOTTOM_RADIUS_M = 1.7
INNER_RING_RADIUS_M = 90.0
OUTER_RING_RADIUS_M = 110.0
RING_COUNT = 12
RING_LOW_TOP_M = 5.0
RING_HIGH_TOP_M = 30.0

FOOTPRINT_MARGIN_M = 1.5
BASE_PLUNGE_M = 1.0
CLEARANCE_M = 2.0

BIG_SPHERE_CENTER_M = (0.0, 0.0, 40.0)
BIG_SPHERE_RADIUS_M = 3.0
SMALL_SPHERE_RADIUS_M = 1.0
SMALL_SPHERE_LIFT_M = 3.0
SMALL_SPHERE_SEARCH_M = 1.5
SMALL_SPHERE_CRESTS = [
    (RIPPLE_CREST_M + crest_index * RIPPLE_WAVELENGTH_M, offset_deg)
    for crest_index, offset_deg in ((-2, 30.0), (-1, 60.0), (1, 15.0), (2, 20.0))
]

SPAWN_BAND_SHARE = 0.2
SPAWN_EDGE_INSET_M = 2.0
SPAWN_ARC_POINTS = 33

LAYER_FILL = [0.10, 0.27, 0.48, 0.85]
LAYER_GRID = [0.3, 0.85, 1.0, 0.5]
LAYER_HEIGHT_LINES = [0.0, 0.2, 0.6, 0.5]
STRUCTURE_FILL = [0.93, 0.89, 0.80, 1.0]
STRUCTURE_GRID = [0.84, 0.80, 0.71, 1.0]
STRUCTURE_OUTLINE = [1.0, 0.08, 0.02, 1.0]


def terrain_m(r_m, amplitude_m):
    peak_weight = math.exp(-((r_m / PEAK_WIDTH_M) ** 2))
    ripple = (
        amplitude_m
        * math.exp(-r_m / RIPPLE_DECAY_M)
        * math.cos(2.0 * math.pi * (r_m - RIPPLE_CREST_M) / RIPPLE_WAVELENGTH_M)
    )
    return PEAK_HEIGHT_M * peak_weight + ripple * (1.0 - peak_weight)


def sample_coord_m(index):
    return index * CELL_MM / 1000.0 - HALF_EXTENT_M


def terrain_grid(amplitude_m):
    return [
        [terrain_m(math.hypot(sample_coord_m(ix), sample_coord_m(iy)), amplitude_m) for ix in range(GRID)]
        for iy in range(GRID)
    ]


def samples_within(grid, x_m, y_m, radius_m):
    out = []
    for iy in range(GRID):
        dy = sample_coord_m(iy) - y_m
        if abs(dy) > radius_m:
            continue
        for ix in range(GRID):
            dx = sample_coord_m(ix) - x_m
            if dx * dx + dy * dy <= radius_m * radius_m:
                out.append(grid[iy][ix])
    return out


def plan_mm(r_m, az_deg):
    az = math.radians(az_deg)
    return (round(r_m * math.sin(az) * 1000.0), round(r_m * math.cos(az) * 1000.0))


def ring_tops(azimuths, wave):
    weights = [wave(az) for az in azimuths]
    w_min = min(weights)
    w_max = max(weights)
    return [
        RING_LOW_TOP_M + (RING_HIGH_TOP_M - RING_LOW_TOP_M) * (w - w_min) / (w_max - w_min)
        for w in weights
    ]


# ISSUE 26-09-30-27 Drop map: tower palette and area-edge cues
def towers():
    out = []
    for sx, sy in [(-1, 1), (1, 1), (-1, -1), (1, -1)]:
        center = (round(sx * CORNER_OFFSET_M * 1000.0), round(sy * CORNER_OFFSET_M * 1000.0))
        out.append((center, CORNER_BOTTOM_RADIUS_M, CORNER_TOP_RADIUS_M, CORNER_TOP_M))
    outer_az = [30.0 * k for k in range(RING_COUNT)]
    outer_tops = ring_tops(outer_az, lambda az: -math.cos(math.radians(2.0 * az)))
    inner_az = [15.0 + 30.0 * k for k in range(RING_COUNT)]
    inner_tops = ring_tops(inner_az, lambda az: math.cos(math.radians(2.0 * az)))
    for az, top in zip(inner_az, inner_tops):
        out.append((plan_mm(INNER_RING_RADIUS_M, az), RING_BOTTOM_RADIUS_M, RING_TOP_RADIUS_M, top))
    for az, top in zip(outer_az, outer_tops):
        out.append((plan_mm(OUTER_RING_RADIUS_M, az), RING_BOTTOM_RADIUS_M, RING_TOP_RADIUS_M, top))
    return out


def footprint_samples(grid, tower):
    (x_mm, y_mm), bottom_radius_m, _, _ = tower
    return samples_within(grid, x_mm / 1000.0, y_mm / 1000.0, bottom_radius_m + FOOTPRINT_MARGIN_M)


def min_clearance_m(grid, tower_list):
    return min(top - max(footprint_samples(grid, t)) for t in tower_list for top in [t[3]])


def settle_amplitude(tower_list):
    amplitude_m = START_AMPLITUDE_M
    while True:
        grid = terrain_grid(amplitude_m)
        clearance_m = min_clearance_m(grid, tower_list)
        if clearance_m >= CLEARANCE_M:
            return amplitude_m, grid, clearance_m
        amplitude_m *= AMPLITUDE_SHRINK
        if amplitude_m < MIN_AMPLITUDE_M:
            print(f"gen_drop: no amplitude >= {MIN_AMPLITUDE_M} m keeps every tower above water")
            sys.exit(1)


def mm(value_m):
    return round(value_m * 1000.0)


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", GRID, GRID, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[GRID - 1 - row][ix]) for ix in range(GRID))
        for row in range(GRID)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def frustum_record(tower, grid, z_rest_m):
    (x_mm, y_mm), bottom_radius_m, top_radius_m, top_m = tower
    base_m = min(footprint_samples(grid, tower)) - BASE_PLUNGE_M
    top_mm = mm(top_m + z_rest_m)
    base_mm = mm(base_m + z_rest_m)
    return {
        "kind": "frustum",
        "center_mm": [x_mm, y_mm, (top_mm + base_mm) / 2.0],
        "bottom_radius_mm": mm(bottom_radius_m),
        "top_radius_mm": mm(top_radius_m),
        "half_height_mm": (top_mm - base_mm) / 2.0,
    }


def sphere_record(x_mm, y_mm, z_mm, radius_m):
    return {"kind": "sphere", "center_mm": [x_mm, y_mm, z_mm], "radius_mm": mm(radius_m)}


def small_spheres(grid, z_rest_m, tower_list):
    out = []
    for crest_m, offset_deg in SMALL_SPHERE_CRESTS:
        for k in range(4):
            x_mm, y_mm = plan_mm(crest_m, offset_deg + 90.0 * k)
            under = max(samples_within(grid, x_mm / 1000.0, y_mm / 1000.0, SMALL_SPHERE_SEARCH_M))
            for (tx_mm, ty_mm), bottom_radius_m, _, _ in tower_list:
                gap_m = math.hypot(x_mm - tx_mm, y_mm - ty_mm) / 1000.0
                assert gap_m > bottom_radius_m + SMALL_SPHERE_RADIUS_M, (
                    f"small sphere at ({x_mm}, {y_mm}) touches a tower"
                )
            out.append(sphere_record(x_mm, y_mm, mm(under + SMALL_SPHERE_LIFT_M + z_rest_m), SMALL_SPHERE_RADIUS_M))
    return out


def spawn_band_points_mm():
    """Vertices of the northern band, clockwise from above: an arc inside the boundary wall from
    (-x0, y0) to (x0, y0), closed by the chord at y = y0."""
    y0_m = PLAY_RADIUS_M * (1.0 - 2.0 * SPAWN_BAND_SHARE)
    ri_m = PLAY_RADIUS_M - SPAWN_EDGE_INSET_M
    x0_m = math.sqrt(ri_m * ri_m - y0_m * y0_m)
    theta_max = math.asin(x0_m / ri_m)
    points = []
    for i in range(SPAWN_ARC_POINTS):
        theta = -theta_max + 2.0 * theta_max * i / (SPAWN_ARC_POINTS - 1)
        points.append([mm(ri_m * math.sin(theta)), mm(ri_m * math.cos(theta))])
    return points


def spawn_zones():
    north = spawn_band_points_mm()
    south = [[x, -y] for x, y in reversed(north)]
    return [
        {"shape": "polygon", "points_mm": south, "team": 1},
        {"shape": "polygon", "points_mm": north, "team": 2},
    ]


def write_sky(path):
    """Writes the flat night-sky equirect PNG (8-bit RGB, SKY_SIZE, every pixel SKY_COLOR)."""
    width, height = SKY_SIZE

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    rows = [b"\x00" + bytes(SKY_COLOR) * width for _ in range(height)]
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(b"".join(rows), 9)))
        f.write(chunk(b"IEND", b""))


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))
    tower_list = towers()
    amplitude_m, grid, clearance_m = settle_amplitude(tower_list)
    lowest_m = min(min(row) for row in grid)
    z_rest_m = math.ceil(max(0.0, -lowest_m))

    pixels = [[mm(h + z_rest_m) for h in row] for row in grid]
    write_png16(os.path.join(out_dir, "ubd_drop_layer0.png"), pixels)
    write_sky(os.path.join(out_dir, "ubd_drop_sky.png"))

    structures = [frustum_record(t, grid, z_rest_m) for t in tower_list]
    big_x, big_y, big_z = BIG_SPHERE_CENTER_M
    structures.append(sphere_record(mm(big_x), mm(big_y), mm(big_z + z_rest_m), BIG_SPHERE_RADIUS_M))
    structures.extend(small_spheres(grid, z_rest_m, tower_list))

    manifest = {
        "name": "ubd_drop",
        "skybox": {"equirect": "ubd_drop_sky.png", "face_size": SKY_FACE_SIZE,
                   "sun": {"azimuth_deg": MOON_AZIMUTH_DEG, "elevation_deg": MOON_ELEVATION_DEG,
                           "diameter_deg": MOON_DIAMETER_DEG, "color": MOON_COLOR,
                           "intensity": MOON_INTENSITY, "ambient": MOON_AMBIENT}},
        "cell_size_mm": CELL_MM,
        "layers": [
            {
                "heightmap": "ubd_drop_layer0.png",
                "z_zero_mm": 0,
                "z_step_mm": 1,
                "fill_color": LAYER_FILL,
                "grid_color": LAYER_GRID,
                "height_line_color": LAYER_HEIGHT_LINES,
            }
        ],
        "play_bounds": {"shape": "circle", "center_mm": [0, 0], "radius_mm": mm(PLAY_RADIUS_M)},
        "structure_fill_color": STRUCTURE_FILL,
        "structure_grid_color": STRUCTURE_GRID,
        "structure_outline_color": STRUCTURE_OUTLINE,
        "structures": structures,
        "spawn_zones": spawn_zones(),
        "objectives": [
            {
                "kind": "flag_stand",
                "team": 0,
                "position_mm": [mm(big_x), mm(big_y), mm(big_z + z_rest_m + BIG_SPHERE_RADIUS_M)],
            }
        ],
    }
    manifest["modes"] = ["one_flag"]
    with open(os.path.join(out_dir, "ubd_drop.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")

    print(
        f"gen_drop: A = {amplitude_m:.4f} m, z_rest = {z_rest_m} m, "
        f"min tower clearance = {clearance_m:.3f} m, {len(structures)} structures"
    )


if __name__ == "__main__":
    main()
