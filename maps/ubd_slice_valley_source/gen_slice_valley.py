#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the slice-wars valley map: a single-layer terrain (a 16-bit
grayscale PNG heightmap) plus a JSON manifest declaring the five slice zones,
their linked spawn zones, the two flag stands and the two defending hills --
the map the `slice_wars` mode is built for. A rectangular play area lies one cell inside the
terrain's edge.

North (+y) is team 1's end, south (-y) team 2's. The valley floor rises
quadratically from the centre line to both rims (x = +-60m); a hill sits at
each end (NW for team 1, SE for team 2). The hill's top is a LEVEL plateau at
an absolute height (not floor + height, which would tilt the plateau with the
rising valley floor underneath it), carrying the
flag stand, blending back into the valley floor by its own outer radius.

Run from anywhere: python3 maps/ubd_slice_valley_source/gen_slice_valley.py
"""
import json
import math
import os
import struct
import zlib

SKY_SIZE = (64, 32)
SKY_COLOR = (20, 20, 30)
SKY_FACE_SIZE = 64
MOON_AZIMUTH_DEG = 45
MOON_ELEVATION_DEG = 45
MOON_DIAMETER_DEG = 1.06
MOON_COLOR = [0.80, 0.86, 1.0]
MOON_INTENSITY = 0.6
MOON_AMBIENT = 0.65

# ISSUE 26-09-13-09 Slice-wars map: featureless sight line, dark low-contrast grid
W = 61
H = 151
CELL_MM = 2000
CX = (W - 1) / 2.0
CY = (H - 1) / 2.0

VALLEY_RIM_HEIGHT_MM = 20000.0
HALF_WIDTH_MM = (W - 1) * CELL_MM / 2.0  # 60000
HALF_DEPTH_MM = (H - 1) * CELL_MM / 2.0  # 150000

# The play area: a rectangle one cell inside the terrain's edge on every side, so a player meets
# the bounds wall before the world's straight silhouette ends.
PLAY_BOUNDS_INSET_MM = CELL_MM

# The hill's plateau is an ABSOLUTE clamp, never floor(x) + a height (that summed form
# lets the rising valley floor tilt the "flat" top into a 21 degree ramp near the rim). Flat over
# FLAT_RADIUS_MM
# around the stand (comfortably past the stand's own 1.5m disc and the
# protector's 3m offset), blending via the same smoothstep down to the
# underlying floor by OUTER_RADIUS_MM -- surfaceMm's `max(floor, hill)` is
# what keeps the plateau clear of the 20m rim and leaves no crease at the
# blend's outer edge (there the hill term equals floor(x) exactly).
PLATEAU_ABS_HEIGHT_MM = 26000.0
FLAT_RADIUS_MM = 8000.0
OUTER_RADIUS_MM = 30000.0
NW_HILL_CENTER_MM = (-35000.0, 125000.0)
SE_HILL_CENTER_MM = (35000.0, -125000.0)

ZONE_COUNT = 5
ZONE_DEPTH_MM = 60000.0
SPAWN_RADIUS_MM = 8000.0
SPAWN_X_MM = 40000.0

# rules/slice_wars.hpp's k_slice_wars_turret_offset_mm, duplicated here (not read from C++) only
# to print a sanity check of the ground under the turret point at generation time.
TURRET_OFFSET_MM = 3000.0


def world_x_mm(ix):
    return (ix - CX) * CELL_MM


def world_y_mm(iy):
    return (iy - CY) * CELL_MM


def zone_center_y_mm(i):
    return 120000.0 - ZONE_DEPTH_MM * i


def floor_mm(x_mm):
    return VALLEY_RIM_HEIGHT_MM * (abs(x_mm) / HALF_WIDTH_MM) ** 2


def hill_surface_mm(x_mm, y_mm, center_mm):
    # The hill's own candidate surface at (x_mm, y_mm): PLATEAU_ABS_HEIGHT_MM (absolute, flat)
    # inside FLAT_RADIUS_MM, smoothstepped down to floor_mm(x_mm) (the point's own underlying
    # floor, not the centre's) by OUTER_RADIUS_MM, and floor_mm(x_mm) itself beyond that -- so at
    # r == OUTER_RADIUS_MM this already equals floor_mm(x_mm) exactly, no crease.
    r_mm = math.hypot(x_mm - center_mm[0], y_mm - center_mm[1])
    base_here = floor_mm(x_mm)
    if r_mm >= OUTER_RADIUS_MM:
        return base_here
    if r_mm <= FLAT_RADIUS_MM:
        return PLATEAU_ABS_HEIGHT_MM
    t = (r_mm - FLAT_RADIUS_MM) / (OUTER_RADIUS_MM - FLAT_RADIUS_MM)
    smoothed = t * t * (3.0 - 2.0 * t)
    return PLATEAU_ABS_HEIGHT_MM * (1.0 - smoothed) + base_here * smoothed


def surface_mm(x_mm, y_mm):
    return max(
        floor_mm(x_mm),
        hill_surface_mm(x_mm, y_mm, NW_HILL_CENTER_MM),
        hill_surface_mm(x_mm, y_mm, SE_HILL_CENTER_MM),
    )


def height_mm(x_mm, y_mm):
    return int(round(surface_mm(x_mm, y_mm)))


def max_floor_within_radius_mm(center_mm, radius_mm, samples=720):
    # The highest point of the BASE floor (never the hill) reachable within `radius_mm` of
    # `center_mm`, clipped to the map extent -- floor_mm is monotonic in |x|, so this max is
    # always attained on the sampled boundary circle (clipped), never in its interior.
    cx, cy = center_mm
    best = floor_mm(max(-HALF_WIDTH_MM, min(HALF_WIDTH_MM, cx)))
    for i in range(samples):
        theta = 2.0 * math.pi * i / samples
        x = max(-HALF_WIDTH_MM, min(HALF_WIDTH_MM, cx + radius_mm * math.cos(theta)))
        best = max(best, floor_mm(x))
    return best


def turret_point_mm(stand_mm, attacker_anchor_mm):
    dx = attacker_anchor_mm[0] - stand_mm[0]
    dy = attacker_anchor_mm[1] - stand_mm[1]
    length = math.hypot(dx, dy)
    ux, uy = (dx / length, dy / length) if length > 0.0 else (0.0, 0.0)
    return (stand_mm[0] + TURRET_OFFSET_MM * ux, stand_mm[1] + TURRET_OFFSET_MM * uy)


def report_hill(name, stand_mm, attacker_anchor_mm):
    turret_mm = turret_point_mm(stand_mm, attacker_anchor_mm)
    stand_z = surface_mm(*stand_mm)
    turret_z = surface_mm(*turret_mm)
    rim_max = max_floor_within_radius_mm(stand_mm, OUTER_RADIUS_MM)
    print(
        f"{name}: stand ground {stand_z / 1000.0:.2f} m, turret point ground "
        f"{turret_z / 1000.0:.2f} m, rim max within {OUTER_RADIUS_MM / 1000.0:.0f} m "
        f"{rim_max / 1000.0:.2f} m"
    )
    assert abs(stand_z - PLATEAU_ABS_HEIGHT_MM) < 1.0, (
        f"{name}: stand ground {stand_z} mm is not the flat plateau {PLATEAU_ABS_HEIGHT_MM} mm"
    )
    assert abs(turret_z - PLATEAU_ABS_HEIGHT_MM) < 1.0, (
        f"{name}: turret ground {turret_z} mm is not the flat plateau {PLATEAU_ABS_HEIGHT_MM} mm"
    )
    assert PLATEAU_ABS_HEIGHT_MM > rim_max, (
        f"{name}: plateau {PLATEAU_ABS_HEIGHT_MM} mm does not clear the rim max {rim_max} mm"
    )


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W, H, 16, 0, 0, 0, 0)
    # Rows written north-to-south (grid row H-1 first) so loadHeightmapPng's
    # flip-on-load reproduces this script's own grid row order exactly (see
    # map_compile_lib.cpp's writeHeightmapPng, the inverse of the same rule).
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[H - 1 - row][ix]) for ix in range(W))
        for row in range(H)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def zone(i):
    cy = zone_center_y_mm(i)
    y0 = cy - ZONE_DEPTH_MM / 2.0
    y1 = cy + ZONE_DEPTH_MM / 2.0
    return {
        "shape": "polygon",
        "points_mm": [
            [-HALF_WIDTH_MM, y0],
            [HALF_WIDTH_MM, y0],
            [HALF_WIDTH_MM, y1],
            [-HALF_WIDTH_MM, y1],
        ],
        "kind": "capture",
        "owner": 0,
        "name": f"slice_{i}",
    }


def spawn_zones_for(i):
    cy = zone_center_y_mm(i)
    return [
        {
            "shape": "circle",
            "center_mm": [-SPAWN_X_MM, cy],
            "radius_mm": SPAWN_RADIUS_MM,
            "team": 1,
            "zone": i,
        },
        {
            "shape": "circle",
            "center_mm": [SPAWN_X_MM, cy],
            "radius_mm": SPAWN_RADIUS_MM,
            "team": 2,
            "zone": i,
        },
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

    # Flatness sanity check, asserted (not just printed) before anything is written: the stand and
    # the turret point (rules/slice_wars.hpp's sliceWarsProtector offset, toward the attacking
    # team's front-slice spawn anchor) both read back the plateau's own absolute height, and that
    # height clears the rim within OUTER_RADIUS_MM.
    report_hill(
        "team 1 (NW)", NW_HILL_CENTER_MM, (SPAWN_X_MM, zone_center_y_mm(0))
    )
    report_hill(
        "team 2 (SE)", SE_HILL_CENTER_MM, (-SPAWN_X_MM, zone_center_y_mm(ZONE_COUNT - 1))
    )

    heights = [[height_mm(world_x_mm(ix), world_y_mm(iy)) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(out_dir, "ubd_slice_valley_layer0.png"), heights)
    write_sky(os.path.join(out_dir, "ubd_slice_valley_sky.png"))

    zones = [zone(i) for i in range(ZONE_COUNT)]
    spawn_zones = []
    for i in range(ZONE_COUNT):
        spawn_zones.extend(spawn_zones_for(i))

    manifest = {
        "name": "ubd_slice_valley",
        "skybox": {"equirect": "ubd_slice_valley_sky.png", "face_size": SKY_FACE_SIZE,
                   "sun": {"azimuth_deg": MOON_AZIMUTH_DEG, "elevation_deg": MOON_ELEVATION_DEG,
                           "diameter_deg": MOON_DIAMETER_DEG, "color": MOON_COLOR,
                           "intensity": MOON_INTENSITY, "ambient": MOON_AMBIENT}},
        "cell_size_mm": CELL_MM,
        "refine": 2,
        "layers": [
            {
                "heightmap": "ubd_slice_valley_layer0.png",
                "z_zero_mm": 0,
                "z_step_mm": 1,
                "fill_color": [0.40, 0.46, 0.36, 0.5],
                "grid_color": [0.6, 0.72, 0.55, 0.25],
                "height_line_color": [0.2, 0.24, 0.2, 0.4],
            }
        ],
        "zones": zones,
        "spawn_zones": spawn_zones,
        "objectives": [
            {
                "kind": "flag_stand",
                "team": 1,
                "position_mm": [NW_HILL_CENTER_MM[0], NW_HILL_CENTER_MM[1], 0],
                "ground_relative": True,
            },
            {
                "kind": "flag_stand",
                "team": 2,
                "position_mm": [SE_HILL_CENTER_MM[0], SE_HILL_CENTER_MM[1], 0],
                "ground_relative": True,
            },
        ],
    }

    manifest["play_bounds"] = {
        "shape": "rectangle",
        "x_mm": [-HALF_WIDTH_MM + PLAY_BOUNDS_INSET_MM, HALF_WIDTH_MM - PLAY_BOUNDS_INSET_MM],
        "y_mm": [-HALF_DEPTH_MM + PLAY_BOUNDS_INSET_MM, HALF_DEPTH_MM - PLAY_BOUNDS_INSET_MM],
    }
    manifest["modes"] = ["two_flag"]
    with open(os.path.join(out_dir, "ubd_slice_valley.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")

    print(f"wrote {out_dir}/ubd_slice_valley.json + 1 PNG layer ({W}x{H}, {CELL_MM} mm cells)")


if __name__ == "__main__":
    main()
