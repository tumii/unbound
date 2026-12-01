#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Widen the team-1 and team-2 spawn zones of two-team map manifests.

The rule, per team t with own flag f and enemy flag e, in the manifest frame:

1. Axis: x when |e.x - f.x| >= |e.y - f.y| of the team-1 to team-2 flag vector, else y (the
   spawn_boxes rule of ter_to_source.py; both teams share the axis). s = +1 when the enemy flag
   lies at a larger axis coordinate than the own flag, else -1.
2. B = the axis-aligned bounding box of all of team t's zones; play = the play rectangle. a0, a1
   are B's axis extent, c0, c1 its cross extent; p_a0, p_a1, p_c0, p_c1 are play's.
3. front = a1 if s > 0 else a0; rear_oob = p_a0 if s > 0 else p_a1; dist = |front - rear_oob|.
4. new_width = max(c1 - c0, (p_c1 - p_c0) * 2/3); new_depth = max(a1 - a0, dist * 2/3).
5. Already satisfied (new_width - width <= 1 mm and new_depth - depth <= 1 mm): team t's zones are
   left exactly as they are.
6. Otherwise team t must have exactly one zone and it must be a 4-point axis-aligned rectangle.
   The new rectangle keeps the front edge at `front`, moves the rear edge to
   front - s * new_depth, is centred across on (c0 + c1) / 2 with width new_width, then shifted by
   the smallest amount that puts it inside [p_c0, p_c1]. It replaces the old zone at the same
   list index as a polygon zone with points [[x0, y0], [x1, y0], [x1, y1], [x0, y1]].
7. "Map width" is the play-area extent across the base axis, the distance between the OOB walls
   the player sees, not the heightmap extent when play bounds are set.

Usage: widen_spawn_zones.py [--check] <manifest.json>...
"""

import copy
import json
import os
import struct
import sys

TOLERANCE_MM = 1.0
FRACTION = 2.0 / 3.0
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def play_rect(manifest, manifest_dir):
    """The play rectangle (x0, x1, y0, y1) in mm: manifest["play_bounds"] x_mm/y_mm when present
    (shape absent or "rectangle"), else the extent centred on the origin, (cols - 1) *
    cell_size_mm by (rows - 1) * cell_size_mm, cols/rows from layer 0's PNG IHDR (path relative
    to manifest_dir).

    \\throws ValueError when play_bounds has another shape ("circle play bounds are not
    supported"), or when the PNG is not a PNG.
    """
    bounds = manifest.get("play_bounds")
    if bounds is not None:
        shape = bounds.get("shape", "rectangle")
        if shape != "rectangle":
            raise ValueError("{} play bounds are not supported".format(shape))
        return (bounds["x_mm"][0], bounds["x_mm"][1], bounds["y_mm"][0], bounds["y_mm"][1])
    path = os.path.join(manifest_dir, manifest["layers"][0]["heightmap"])
    with open(path, "rb") as f:
        header = f.read(24)
    if len(header) < 24 or header[:8] != PNG_SIGNATURE:
        raise ValueError("{} is not a PNG".format(path))
    cols, rows = struct.unpack(">II", header[16:24])
    half_w = (cols - 1) * manifest["cell_size_mm"] / 2.0
    half_h = (rows - 1) * manifest["cell_size_mm"] / 2.0
    return (-half_w, half_w, -half_h, half_h)


def _axis_rectangle(zone):
    """(x0, x1, y0, y1) of a 4-point axis-aligned polygon zone, else None."""
    points = zone.get("points_mm", [])
    if zone.get("shape") != "polygon" or len(points) != 4:
        return None
    xs = sorted(set(p[0] for p in points))
    ys = sorted(set(p[1] for p in points))
    if len(xs) != 2 or len(ys) != 2:
        return None
    if len(set((p[0], p[1]) for p in points)) != 4:
        return None
    return (xs[0], xs[1], ys[0], ys[1])


def _bounding_box(zones):
    """(x0, x1, y0, y1) over every vertex of every polygon zone."""
    xs = []
    ys = []
    for zone in zones:
        for x, y in zone["points_mm"]:
            xs.append(x)
            ys.append(y)
    return (min(xs), max(xs), min(ys), max(ys))


def _widen(zones, dx, dy, axis_is_x, play):
    """widen_team_zones with the team's flag vector (dx, dy) = enemy - own and the shared axis
    already decided; same contract otherwise."""
    px0, px1, py0, py1 = play
    bx0, bx1, by0, by1 = _bounding_box(zones)
    if axis_is_x:
        a0, a1, c0, c1 = bx0, bx1, by0, by1
        p_a0, p_a1, p_c0, p_c1 = px0, px1, py0, py1
        step = dx
    else:
        a0, a1, c0, c1 = by0, by1, bx0, bx1
        p_a0, p_a1, p_c0, p_c1 = py0, py1, px0, px1
        step = dy
    s = 1.0 if step >= 0.0 else -1.0
    front = a1 if s > 0 else a0
    rear_oob = p_a0 if s > 0 else p_a1
    dist = abs(front - rear_oob)
    width = c1 - c0
    depth = a1 - a0
    new_width = max(width, (p_c1 - p_c0) * FRACTION)
    new_depth = max(depth, dist * FRACTION)
    if new_width - width <= TOLERANCE_MM and new_depth - depth <= TOLERANCE_MM:
        return copy.deepcopy(zones)
    if len(zones) != 1 or _axis_rectangle(zones[0]) is None:
        raise ValueError("team zones are not one axis-aligned rectangle")
    rear = front - s * new_depth
    lo_a, hi_a = min(front, rear), max(front, rear)
    centre = (c0 + c1) / 2.0
    lo_c = centre - new_width / 2.0
    hi_c = centre + new_width / 2.0
    if lo_c < p_c0:
        hi_c += p_c0 - lo_c
        lo_c = p_c0
    elif hi_c > p_c1:
        lo_c -= hi_c - p_c1
        hi_c = p_c1
    if axis_is_x:
        x0, x1, y0, y1 = lo_a, hi_a, lo_c, hi_c
    else:
        x0, x1, y0, y1 = lo_c, hi_c, lo_a, hi_a
    zone = {
        "shape": "polygon",
        "points_mm": [[x0, y0], [x1, y0], [x1, y1], [x0, y1]],
        "team": zones[0].get("team"),
    }
    return [zone]


def widen_team_zones(zones, own_flag_xy, enemy_flag_xy, play):
    """Team zones after rule steps 1-6 (module docstring): a new list, same length and order.

    \\pre zones non-empty; own_flag_xy != enemy_flag_xy; play = (x0, x1, y0, y1), x0 < x1, y0 < y1.
    \\detail Returns `zones` unchanged (equal list, each zone dict equal) when the bounding box
    already meets both minimums within 1 mm. Otherwise requires one zone that is a 4-point
    axis-aligned polygon, else ValueError("team zones are not one axis-aligned rectangle").
    The widened rectangle keeps the front edge (the edge facing the enemy flag along the axis),
    has width max(old, 2/3 * play extent across) and depth max(old, 2/3 * distance from the
    front edge to the play edge behind it), lies inside `play`, and is centred across on the old
    centre unless that would leave `play`, in which case it is shifted the least amount
    inward.
    """
    dx = enemy_flag_xy[0] - own_flag_xy[0]
    dy = enemy_flag_xy[1] - own_flag_xy[1]
    return _widen(zones, dx, dy, abs(dx) >= abs(dy), play)


def widen_manifest(manifest, manifest_dir):
    """A deep copy of `manifest` with the team-1 and team-2 spawn zones widened by
    widen_team_zones (each team against the other's flag), every other key and zone unchanged.

    \\pre exactly one flag_stand objective each for teams 1 and 2, and at least one spawn zone per
    team; else ValueError naming what is missing. Pure apart from reading the PNG header.
    """
    flags = {1: [], 2: []}
    for objective in manifest.get("objectives", []):
        if objective.get("kind") == "flag_stand" and objective.get("team") in flags:
            flags[objective["team"]].append(objective["position_mm"][:2])
    for team in (1, 2):
        if len(flags[team]) != 1:
            raise ValueError("team {} needs exactly one flag_stand, has {}".format(
                team, len(flags[team])))
    spawn_zones = manifest.get("spawn_zones", [])
    for team in (1, 2):
        if not any(z.get("team") == team for z in spawn_zones):
            raise ValueError("team {} has no spawn zone".format(team))
    play = play_rect(manifest, manifest_dir)
    f1, f2 = flags[1][0], flags[2][0]
    dx, dy = f2[0] - f1[0], f2[1] - f1[1]
    axis_is_x = abs(dx) >= abs(dy)
    out = copy.deepcopy(manifest)
    for team, sign in ((1, 1.0), (2, -1.0)):
        indices = [i for i, z in enumerate(spawn_zones) if z.get("team") == team]
        try:
            widened = _widen([spawn_zones[i] for i in indices], sign * dx, sign * dy, axis_is_x,
                             play)
        except ValueError as error:
            raise ValueError("team {}: {}".format(team, error))
        for i, zone in zip(indices, widened):
            out["spawn_zones"][i] = zone
    return out


def main(argv):
    """CLI: `widen_spawn_zones.py [--check] <manifest.json>...`.

    Without --check: rewrites each manifest whose widen_manifest result differs (indent 2,
    trailing newline) and prints `<path>: widened` or `<path>: unchanged`; exit 0.
    --check: writes nothing, prints `<path>: needs widening` for each manifest that would
    change, exit 1 if any would, else 0. Any ValueError or unreadable file: one line on stderr
    `<path>: <message>`, exit 2 (no file written after the first error in apply mode).
    """
    args = list(argv)
    check = "--check" in args
    paths = [a for a in args if a != "--check"]
    pending = 0
    for path in paths:
        try:
            with open(path, "r", encoding="utf-8") as f:
                manifest = json.load(f)
            widened = widen_manifest(manifest, os.path.dirname(os.path.abspath(path)))
        except (OSError, ValueError, KeyError, IndexError, TypeError) as error:
            sys.stderr.write("{}: {}\n".format(path, error))
            return 2
        changed = widened != manifest
        if check:
            if changed:
                print("{}: needs widening".format(path))
                pending += 1
            continue
        if changed:
            with open(path, "w", encoding="utf-8") as f:
                json.dump(widened, f, indent=2)
                f.write("\n")
        print("{}: {}".format(path, "widened" if changed else "unchanged"))
    return 1 if pending else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
