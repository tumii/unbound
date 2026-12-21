#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates ubd_cave, a 400 m square cave under a pock-marked crater top, as authorable map
source: five 16-bit grayscale PNG layers, an 8-bit sky image and a JSON manifest, written next to
this script.

The cave is a plaza around a bowl under the central crater, ringed by the highway trough and a
higher outer floor; four coloured skylight holes on the quarter bisectors open the roof, and
behind each hole the floor rises as a wedge to the ceiling. Past the open radius
the ceiling curves down onto the floor and closes the cave. Every number lives in the frozen
`Layout` record; the height functions, region builders and zone builders only combine its fields.

Layer doctrine (bottom-up): layer 0 = deep floor (the floor 3 m lower), layer 1 = its twin with
identical samples, layer 2 = cave floor (spawn layer), layer 3 = cave ceiling, layer 4 = crater top.
The 0-1 gap has zero thickness, so the slab 1-2 is ground everywhere until a
region opens it: the trough is a void circle through that slab re-filled inside its inner lip, which
gives it exact vertical, circular lips flush with both floors. The crater and the holes are void
circles through the roof slab 3-4.

Contract (what the map test may pin):
- 5 layers at 1 m baked cells (`cell_mm` / `refine`), a square `half_extent_m` from the origin to
  each side, `spawn_layer` 2, no `overview_layer` (the minimap starts on the floor), mode one_flag;
  the minimap's levels are the floor (layer 2; layer 0 is closed and folds into it) and the crater
  top (layer 4).
- The map is mirror-symmetric about both axes.
- Plaza: between the crater and `inner_lip_m` the floor is `plaza_m`; the bowl inside
  `crater_radius_m` lies below it, `bowl_depth_m` deep at the origin.
- Middle hole: inside `middle_hole_radius_m` the column is open from the floor to the sky; between
  it and `crater_radius_m` the ceiling and the rock above it close over the bowl's rim.
- Outer floor: from `outer_lip_m` outward it is `plaza_m` + `outer_rise_m`, except behind each hole,
  where the wedge rises.
- Trough: between `inner_lip_m` and `outer_lip_m` the only solid under the ceiling is the deep
  floor, `deep_drop_m` under the floors, below the pipe's lowest point (`highway_radius_m`'s pipe of
  `pipe_radius_m` whose bottom lies `pipe_bottom_below_plaza_m` under the plaza).
- The four holes (`hole_radius_m` at `hole_distance_m` on the
  bisectors) are open from the floor to the sky; the holes carry the quadrant colours NE yellow,
  NW blue, SW green, SE red as outline colours.
- Wedges: behind each hole the floor rises to the ceiling inward of `wedge_line_m`. The line follows
  the hole's circle, shrunk by `wedge_tuck_m`, over `wedge_arc_deg` either side of the hole's outward
  direction, then curves out with a continuous slope to `rim_outer_m` at `wedge_flank_deg` off the
  bisector. No floor sample inside a hole's circle reaches the ceiling, so the hole's
  rim is the roof's clean circular cut. A solid seal (`wedge_seal_m` wide at the bisector, tapering to
  nothing `wedge_seal_deg` off the hole's outward direction) fills the cave gap just outside each
  hole's outer edge, so the grid-interpolated floor leaves no slit under the roof there. The wedge's
  foot, the line minus `wedge_run_m`, lies at least `wedge_spawn_margin_m` outside `spawn_r_out_m` at
  every bearing, so the outer floor is flat out to `spawn_r_out_m` + `wedge_spawn_margin_m` and every
  spawn zone stays on it; the generator refuses to write otherwise. Over `wedge_run_m` the floor rises
  as (1 - d / run)^`wedge_power` of the ceiling's height above the plain floor. Outward of the line
  the floor meets the ceiling; toward the map centre the cave stays open. The holes lie on the
  bisectors 45 + 90 k degrees, which `bisector_offset_deg` assumes.
- Clearance: ceiling minus floor is at least 20 m at `highway_radius_m`, 15 m at 125 m and 10 m at
  145 m at least 20 degrees off every bisector (the wedges close the cave there).
- Top: inside `pock_max_centre_m` and outside `crater_radius_m` + `pock_clearance_m` it lies within `pock_depth_max_m` of `top_m` (pock marks at most
  that deep, their rims at most a quarter of it high); past `top_rim_crest_m` it is `top_m` +
  `top_rim_rise_m`.
- Spawn: eight convex zones, four per team (team 1 south, team 2 north), between `spawn_r_in_m` and
  `spawn_r_out_m` and `spawn_wall_margin_deg` off both axes, all on the outer floor.
- Sky: a gradient image (`sky_size`, `sky_zenith` at the zenith to `sky_horizon` at the horizon)
  baked to `sky_face_size` cube faces; it carries no disc.
- Sun: a blue sun of `sun_diameter_deg`; the skybox pass draws its disc over the sky because the
  map carries a sky image.
- Play bounds: a circle of `bounds_radius_m` about the origin.
- Walls: on each compass axis a wall from `wall_outer_m` in to u_end = `middle_hole_radius_m` +
  `hidden_overlap_m`, `wall_half_thickness_m` to each side of its axis, from `wall_bottom_m` (below the deep floor)
  to `wall_top_m` (above the ceiling, below the top), solid without a gap except where its two
  tunnels pierce it and under its arch.
- Arch: inside `wall_inner_m` the wall is open under the circle of radius rho = `wall_inner_m` -
  u_end about (u_end, z_s), z_s = the ceiling at u_end minus rho, and below z_s; above the circle
  it stands up to `wall_top_m`. Its foot stays at `wall_inner_m` and its upper end meets the ceiling
  at the middle hole's rim; no part of it rises through the top.
- Tunnels: each wall is pierced by two exact circles across its thickness, the highway tunnel of
  `pipe_radius_m` + `highway_lining_clear_m` about the pipe axis at `highway_radius_m`, whose
  height is the pipe's bottom (`pipe_bottom_below_plaza_m` under `plaza_m`) plus `pipe_radius_m`
  (the lining sits that clearance behind the highway's ride surface, so inside the wall the bend
  is the only ride surface and no lining face is coplanar with it), and the outer tunnel of
  `outer_tunnel_radius_m` at `outer_tunnel_at_m`, whose axis lies `outer_tunnel_radius_m` over the
  outer floor (`plaza_m` + `outer_rise_m`), so its lowest point lies on the outer floor. A heavy
  (capsule radius 0.7 m, height 2.2 m) standing in it reaches 1.1 m from the axis; two side by side
  would reach 1.506 m, so only one fits at a time.
- Highway: the lower part of the pipe, `pipe_thickness_m` thick, in a full circle through all four
  walls; its ride surface is the pipe's circle and it ends at `inner_lip_m` and `outer_lip_m`, flush
  with the plaza and the outer floor.
- The walls, tunnels and highway keep both mirror symmetries.
- Orb: a sphere of `orb_radius_m` centred on both mirror axes at `orb_centre_m` height, floating
  in the middle of the crater, with the team-0 flag stand on its apex, in `orb_fill_color` with a
  `orb_outline_color` outline: the fill is white, the outline black, and the grid
  (`orb_grid_color`) a light grey below white, each channel at least 0.85.
  The apex (the stand) stays at 29 m whatever the radius, and 5 m below the apex the orb reaches
  at least 4 m from the vertical axis in every horizontal direction.
  Its bottom (`orb_centre_m` - `orb_radius_m`) lies more than 15 m above the bowl floor at the origin.
- Houses: on each side of each wall, a two-storey house of `house_length_m` by `house_depth_m`
  inside, standing on the outer floor with its back on the wall's face and its middle
  `house_centre_m` out along it. The two houses of a wall are mirror images. Plan coordinate a
  runs along the wall from the outer end, b out from the wall's face; the floor plan is `Layout`'s
  house block. A wall tuple of `ground_walls`, `upper_walls` and `upper_rails` is (a0, b0, a1, b1,
  deep, doors): a0 == a1 is a wall along b, a deep wall stands from the cellar floor, and each door
  is a (from, to) span along the wall. An opening tuple of `front_ground` and `front_upper` is (from, to,
  is_door) along a; `outer_end_windows` and `inner_end_windows` hold (ground spans, upper spans)
  along b. Outer walls are `house_wall_m` thick, inner walls `house_inner_wall_m`. The storeys are
  `storey_m` high and the slabs `slab_m` thick: the upper floor lies `storey_m` above the outer
  floor, the eaves two storeys above it. Doors are `door_height_m` high; windows are
  `window_height_m` high from `window_sill_m` over their storey's floor. A straight up ramp in
  `up_channel_a` over `up_ramp_b` rises toward the wall from the outer floor to a platform at the
  upper floor under the upper slab's ramp hole. The walls in `upper_rails` (the stairwell's sides
  toward the upper corridor) stand only `parapet_height_m` above the upper floor; every other upper
  wall reaches the eaves. A straight down ramp in `down_channel_a` over
  `down_ramp_b` falls toward the wall to the cellar floor, its head on a landing block flush with
  the outer floor from b `down_ramp_b[1]` to `down_ramp_b[1]` + `cellar_landing_m`. A balcony deck
  at the upper floor, `balcony_depth_m` deep from the front wall's outer face over `balcony_a`,
  rests on two capsule pillars at `pillar_a` and carries a parapet `parapet_height_m` above the
  deck. A gable roof of `roof_pitch_deg` over the whole length spans the front wall's outer face
  (`house_depth_m` + `house_wall_m`) from the eaves. Every door, ramp, platform and the balcony is
  passable on foot by every suit.
- Cellars: per wall the ground is open from `cellar_floor_m` up to the outer floor under both
  houses' down channels and landings and through the wall's bottom between them: one straight
  hallway from one down ramp to the other.
- Houses: every record of a house carries its quadrant's hole colour as `outline_color`.
- Highway: the bend is `obsidian_fill_color` with `highway_outline_color` (white).
- Bowl: one terrain paint on layer 2, the circle of `crater_radius_m`, in the obsidian colours.
# ISSUE 26-12-21-02 The cave's crystal clusters blow out with no facets
- Crystals: per quadrant one crystal feature per `crystal_spots` entry (mirrored), capsules hanging
  from the ceiling with the upper end in the rock, in the quadrant's colour; one light each (12 of
  `k_max_local_lights`).
- Rocks: `rock_per_quadrant` rock features per quadrant (mirrored), each centre inside
  `rock_ring_m` and `rock_wall_margin_deg` off the walls, its reach (radius plus half length)
  between `crater_radius_m` and `inner_lip_m`, sunk into the floor; the generator refuses to write
  fewer.

Run from anywhere:  python3 maps/ubd_cave_source/gen_cave.py [--check]
"""
import json
import math
import os
import random
import struct
import sys
import zlib
from dataclasses import dataclass


@dataclass(frozen=True)
class Layout:
    """Every number of the map, frozen; the builders only combine these fields (metres and degrees unless the name says otherwise)."""
    cell_mm: int = 2000
    refine: int = 2
    half_extent_m: float = 200.0
    plaza_m: float = 10.0
    outer_rise_m: float = 1.5
    deep_drop_m: float = 3.0
    crater_radius_m: float = 48.0
    middle_hole_radius_m: float = 24.0
    bowl_depth_m: float = 16.0
    open_radius_m: float = 152.0
    rim_outer_m: float = 184.0
    ceil_base_m: float = 14.0
    ceil_dome_m: float = 30.0
    ceil_dome_radius_m: float = 175.0
    pipe_radius_m: float = 6.0
    pipe_bottom_below_plaza_m: float = 0.5
    hole_radius_m: float = 28.0
    hole_distance_m: float = 112.0
    hole_angles_deg: tuple = (45.0, 135.0, 225.0, 315.0)
    hole_colors: tuple = ((1.0, 0.90, 0.10), (0.10, 0.55, 1.0), (0.20, 1.0, 0.35), (1.0, 0.15, 0.15))
    hole_fill_color: tuple = (0.08, 0.08, 0.09, 1.0)
    # alpha of a hole's grid lines (its quadrant colour)
    hole_grid_alpha: float = 0.35
    top_m: float = 50.0
    top_rim_rise_m: float = 30.0
    top_rim_inner_m: float = 170.0
    top_rim_crest_m: float = 190.0
    pock_per_quadrant: int = 12
    pock_seed: int = 7
    pock_max_centre_m: float = 160.0
    pock_radius_min_m: float = 8.0
    pock_radius_max_m: float = 20.0
    pock_depth_min_m: float = 1.6
    pock_depth_max_m: float = 4.0
    # how far a pock mark's rim keeps from the quadrant's axes
    pock_edge_margin_m: float = 1.0
    pock_clearance_m: float = 4.0
    pock_max_tries: int = 100000
    spawn_r_in_m: float = 108.0
    spawn_r_out_m: float = 120.0
    spawn_wall_margin_deg: float = 10.0
    wall_inner_m: float = 48.0
    wall_outer_m: float = 184.0
    wall_half_thickness_m: float = 2.0
    # how far each wall cut reaches past the wall's faces
    wall_cut_margin_m: float = 1.0
    wall_bottom_m: float = 6.0
    wall_top_m: float = 45.0
    pipe_thickness_m: float = 1.0
    highway_lining_thickness_m: float = 2.6
    highway_lining_clear_m: float = 0.02
    outer_tunnel_radius_m: float = 1.5
    outer_tunnel_at_m: float = 145.0
    outer_lining_thickness_m: float = 0.7
    lining_proud_m: float = 0.05
    orb_radius_m: float = 5.0
    orb_centre_m: float = 24.0
    orb_fill_color: tuple = (1.0, 1.0, 1.0, 1.0)
    orb_grid_color: tuple = (0.93, 0.93, 0.93, 1.0)
    orb_outline_color: tuple = (0.0, 0.0, 0.0, 1.0)
    house_centre_m: float = 124.0
    house_length_m: float = 14.0
    house_depth_m: float = 10.0
    house_wall_m: float = 0.3
    house_inner_wall_m: float = 0.2
    slab_m: float = 0.3
    storey_m: float = 3.0
    roof_pitch_deg: float = 40.0
    door_height_m: float = 2.4
    window_sill_m: float = 1.0
    window_height_m: float = 1.2
    cellar_floor_m: float = 9.0
    down_channel_a: tuple = (5.0, 7.0)
    up_channel_a: tuple = (7.0, 9.0)
    down_ramp_b: tuple = (1.0, 6.5)
    up_ramp_b: tuple = (2.0, 8.0)
    cellar_landing_m: float = 1.0
    ground_walls: tuple = ((5.0, 0.0, 5.0, 6.5, True, ()), (7.0, 0.0, 7.0, 6.5, True, ()),
                           (9.0, 0.0, 9.0, 6.5, False, ()), (5.0, 9.0, 5.0, 10.0, False, ()),
                           (9.0, 9.0, 9.0, 10.0, False, ()), (9.1, 5.0, 14.0, 5.0, False, ((10.0, 12.0),)))
    upper_walls: tuple = ((5.0, 0.0, 5.0, 8.6, False, ((1.0, 3.0), (5.5, 7.5))),
                          (0.0, 4.0, 4.9, 4.0, False, ()), (0.0, 8.5, 4.9, 8.5, False, ()),
                          (9.0, 0.0, 9.0, 8.2, False, ()))
    # upper walls that stand only parapet_height_m above the upper floor (the stairwell's corridor sides)
    upper_rails: tuple = ((7.0, 2.0, 7.0, 8.2, False, ()), (7.1, 8.1, 8.9, 8.1, False, ()))
    front_ground: tuple = ((1.5, 3.5, False), (6.0, 8.0, True), (10.0, 12.5, False))
    front_upper: tuple = ((2.5, 4.0, False), (5.0, 7.0, True), (10.0, 12.0, False))
    outer_end_windows: tuple = (((1.0, 3.5), (6.0, 8.5)), ((1.0, 3.0),))
    inner_end_windows: tuple = (((0.5, 3.5),), ((0.5, 3.5), (6.0, 9.0)))
    balcony_a: tuple = (1.0, 13.0)
    balcony_depth_m: float = 3.0
    parapet_height_m: float = 1.0
    pillar_a: tuple = (5.0, 9.0)
    pillar_radius_m: float = 0.25
    hidden_overlap_m: float = 0.1
    arch_split_deg: tuple = (135.0, 140.0, 150.0, 165.0, 180.0)
    bounds_radius_m: float = 200.0
    sky_size: tuple = (256, 128)
    sky_zenith: tuple = (0.02, 0.03, 0.06)
    sky_horizon: tuple = (0.10, 0.11, 0.14)
    sky_face_size: int = 128
    obsidian_fill_color: tuple = (0.03, 0.03, 0.04, 1.0)
    obsidian_grid_color: tuple = (0.10, 0.10, 0.12, 1.0)
    highway_outline_color: tuple = (1.0, 1.0, 1.0, 1.0)
    crystal_spots: tuple = ((40.0, 45.0), (80.0, 22.0), (80.0, 68.0))
    crystal_per_cluster: int = 5
    crystal_seed: int = 11
    crystal_spread_m: tuple = (0.3, 1.2)
    crystal_radius_m: tuple = (0.4, 0.6)
    crystal_half_length_m: tuple = (1.3, 2.2)
    crystal_tilt_deg: tuple = (20.0, 30.0)
    rock_per_quadrant: int = 12
    rock_seed: int = 13
    rock_ring_m: tuple = (55.0, 90.0)
    rock_wall_margin_deg: float = 10.0
    rock_radius_m: tuple = (0.8, 2.0)
    rock_half_length_m: tuple = (0.0, 1.5)
    rock_tilt_deg: tuple = (60.0, 90.0)
    rock_sink: float = 0.5
    rock_spacing: float = 1.6
    rock_max_tries: int = 100000
    # ISSUE 26-11-30-15 ubd_cave: map-select overview is a flat dark square
    sun_azimuth_deg: float = 51
    sun_elevation_deg: float = 50
    sun_diameter_deg: float = 4.24
    sun_color: tuple = (0.30, 0.50, 1.0)
    sun_intensity: float = 0.6
    sun_ambient: float = 0.65
    z_zero_mm: int = -10000
    z_step_mm: int = 2
    wedge_flank_deg: float = 30.0
    wedge_run_m: float = 8.0
    wedge_power: float = 3.0
    wedge_arc_deg: float = 45.0
    # how far outside spawn_r_out_m the wedges' foot must stay
    wedge_spawn_margin_m: float = 2.0
    wedge_tuck_m: float = 0.0
    wedge_seal_m: float = 3.0
    wedge_seal_deg: float = 45.0

    @property
    def samples(self):
        """Authored samples per side."""
        return int(round(2 * self.half_extent_m * 1000 / self.cell_mm)) + 1

    @property
    def highway_radius_m(self):
        """Radius of the highway's centre line: two thirds of the open radius."""
        return 2.0 / 3.0 * self.open_radius_m

    @property
    def inner_lip_m(self):
        """Radius where the pipe's circle crosses the plaza floor."""
        r = self.pipe_radius_m
        d = r - self.pipe_bottom_below_plaza_m
        return self.highway_radius_m - math.sqrt(r * r - d * d)

    @property
    def outer_lip_m(self):
        """Radius where the pipe's circle crosses the outer floor."""
        r = self.pipe_radius_m
        d = r - self.pipe_bottom_below_plaza_m - self.outer_rise_m
        return self.highway_radius_m + math.sqrt(r * r - d * d)

    @property
    def step_radius_m(self):
        """Radius of the floor step from plaza to outer floor, midway between the lips."""
        return 0.5 * (self.inner_lip_m + self.outer_lip_m)


def smoothstep(t):
    """Cubic ease t^2 (3 - 2t) on t clamped to [0, 1]."""
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def sample_xy(lay, ix, iy):
    """Metres east and north of the map centre of authored sample (ix, iy)."""
    c = (lay.samples - 1) / 2.0
    cell_m = lay.cell_mm / 1000.0
    return (ix - c) * cell_m, (iy - c) * cell_m


def plain_floor_height(lay, x, y):
    """Cave floor without the hole wedges: the bowl inside the crater, the plaza out to the step, the outer floor beyond."""
    r = math.hypot(x, y)
    if r < lay.crater_radius_m:
        q = 1.0 - (r / lay.crater_radius_m) ** 2
        return lay.plaza_m - lay.bowl_depth_m * q * q
    if r < lay.step_radius_m:
        return lay.plaza_m
    return lay.plaza_m + lay.outer_rise_m


def ceiling_height(lay, x, y):
    """Domed ceiling that curves down onto the floor across the closing rim, never below the floor."""
    r = math.hypot(x, y)
    dome = lay.ceil_base_m + lay.ceil_dome_m * (1.0 - (r / lay.ceil_dome_radius_m) ** 2)
    f = plain_floor_height(lay, x, y)
    t = smoothstep((r - lay.open_radius_m) / (lay.rim_outer_m - lay.open_radius_m))
    return max(f, dome + (f - dome) * t)


def bisector_offset_deg(x, y):
    """Bearing of (x, y) off the nearest hole bisector (45 + 90 k degrees), 0 to 45 degrees."""
    return abs(math.degrees(math.atan2(y, x)) % 90.0 - 45.0)


# ISSUE 26-12-21-08 A sawtooth shows where the cave's hole wedges meet the ceiling
def wedge_line_m(lay, delta_deg):
    """Radius of the wedges' top line `delta_deg` off the nearest hole bisector. Up to `wedge_arc_deg`
    around the hole's centre from its outward direction, the line is the hole's circle, shrunk by
    `wedge_tuck_m`. Past that, a cubic curve leaves it with the circle's slope and reaches
    `rim_outer_m` flat at `wedge_flank_deg`, staying there beyond."""
    hd = lay.hole_distance_m
    rh = lay.hole_radius_m - lay.wedge_tuck_m
    q = math.radians(lay.wedge_arc_deg)
    r_e = math.hypot(hd + rh * math.cos(q), rh * math.sin(q))
    d_e = math.degrees(math.atan2(rh * math.sin(q), hd + rh * math.cos(q)))
    if delta_deg <= d_e:
        s = hd * math.sin(math.radians(delta_deg))
        return hd * math.cos(math.radians(delta_deg)) + math.sqrt(rh * rh - s * s)
    if delta_deg >= lay.wedge_flank_deg:
        return lay.rim_outer_m
    slope = -hd * math.sin(q) * r_e / (hd * math.cos(q) + rh) * math.pi / 180.0
    h = lay.wedge_flank_deg - d_e
    t = (delta_deg - d_e) / h
    return r_e + (lay.rim_outer_m - r_e) * t * t * (3.0 - 2.0 * t) + slope * h * t * (1.0 - t) ** 2


def floor_height(lay, x, y):
    """Cave floor: the plain floor, rising behind each coloured hole as a wedge up to the ceiling.
    Inward of the wedge line by d < `wedge_run_m` the floor is the plain floor plus (ceiling - plain)
    (1 - d / run)^`wedge_power`, so the face leans steeply at the top and flattens into the floor;
    outward of the line the floor meets the ceiling."""
    f = plain_floor_height(lay, x, y)
    d = wedge_line_m(lay, bisector_offset_deg(x, y)) - math.hypot(x, y)
    if d >= lay.wedge_run_m:
        return f
    c = ceiling_height(lay, x, y)
    if d <= 0.0:
        return c
    return f + (c - f) * (1.0 - d / lay.wedge_run_m) ** lay.wedge_power


def hole_centre(lay, deg):
    """Centre of the hole on the bisector at deg degrees."""
    a = math.radians(deg)
    return lay.hole_distance_m * math.cos(a), lay.hole_distance_m * math.sin(a)


def pock_marks(lay):
    """Seeded pock marks (x, y, radius, depth) of the first quadrant, mirrored into all four."""
    rng = random.Random(lay.pock_seed)
    quad = []
    tries = 0
    hx, hy = hole_centre(lay, lay.hole_angles_deg[0])
    while len(quad) < lay.pock_per_quadrant and tries < lay.pock_max_tries:
        tries += 1
        a = rng.uniform(lay.pock_radius_min_m, lay.pock_radius_max_m)
        depth = rng.uniform(lay.pock_depth_min_m, lay.pock_depth_max_m)
        x = rng.uniform(a + lay.pock_edge_margin_m, lay.pock_max_centre_m)
        y = rng.uniform(a + lay.pock_edge_margin_m, lay.pock_max_centre_m)
        if math.hypot(x, y) > lay.pock_max_centre_m - a:
            continue
        if math.hypot(x, y) < lay.crater_radius_m + a + lay.pock_clearance_m:
            continue
        if math.hypot(x - hx, y - hy) < lay.hole_radius_m + a + lay.pock_clearance_m:
            continue
        if any(math.hypot(x - qx, y - qy) < 1.6 * (a + qa) for qx, qy, qa, _ in quad):
            continue
        quad.append((x, y, a, depth))
    out = []
    for sx in (1, -1):
        for sy in (1, -1):
            out += [(sx * x, sy * y, a, d) for x, y, a, d in quad]
    return out


def top_height(lay, pocks, x, y):
    """Crater top: flat inside the rim, rising to the crest, with every pock mark's dent and rim."""
    r = math.hypot(x, y)
    z = lay.top_m + lay.top_rim_rise_m * smoothstep((r - lay.top_rim_inner_m) /
                                                     (lay.top_rim_crest_m - lay.top_rim_inner_m))
    for cx, cy, a, depth in pocks:
        rho = math.hypot(x - cx, y - cy) / a
        if rho >= 2.0:
            continue
        if rho < 1.0:
            q = 1.0 - rho * rho
            z -= 0.75 * depth * q * q
        z += 0.25 * depth * math.exp(-((rho - 1.0) / 0.25) ** 2)
    return z


def png16(lay, rows_m):
    """16-bit grayscale PNG bytes of a grid of heights in metres, rows written north to south."""
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    def px(h_m):
        return int(round((h_m * 1000.0 - lay.z_zero_mm) / lay.z_step_mm))

    n = lay.samples
    ihdr = struct.pack(">IIBBBBB", n, n, 16, 0, 0, 0, 0)
    # Rows written north-to-south (grid row n-1 first) so loadHeightmapPng's
    # flip-on-load reproduces this script's own grid row order exactly (see
    # map_compile_lib.cpp's writeHeightmapPng, the inverse of the same rule).
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", px(rows_m[n - 1 - row][ix])) for ix in range(n))
        for row in range(n))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) +
            chunk(b"IEND", b""))


def mm(v):
    """Metres to millimetres, rounded to a micrometre, never negative zero."""
    return round(v * 1000.0, 3) + 0.0


def circle(cx, cy, r, sign, base, style=None):
    """A layer_gap circle region on base_layer base, with optional colour fields."""
    d = {"shape": "circle", "sign": sign, "extent": "layer_gap", "base_layer": base,
         "center_mm": [mm(cx), mm(cy)], "radius_mm": mm(r)}
    if style:
        d.update(style)
    return d


def wedge_seal(lay, deg):
    """Solid cave-gap crescent hugging the outer edge of the hole at deg: the hole's arc within
    `wedge_seal_deg` of its outward direction, widened outward by `wedge_seal_m` cos(90 degrees * off /
    `wedge_seal_deg`), so it is widest on the bisector and ends at the hole's edge."""
    cx, cy = hole_centre(lay, deg)
    n = int(lay.wedge_seal_deg)
    pts = []
    for k in range(-n, n + 1):
        a = math.radians(deg + lay.wedge_seal_deg * k / n)
        pts.append([mm(cx + lay.hole_radius_m * math.cos(a)), mm(cy + lay.hole_radius_m * math.sin(a))])
    for k in range(n - 1, -n, -1):
        a = math.radians(deg + lay.wedge_seal_deg * k / n)
        w = lay.hole_radius_m + lay.wedge_seal_m * math.cos(math.pi / 2 * k / n)
        pts.append([mm(cx + w * math.cos(a)), mm(cy + w * math.sin(a))])
    return {"shape": "polygon", "sign": "solid", "extent": "layer_gap", "base_layer": 2, "points_mm": pts}


def regions(lay):
    """Trough cut and refill, crater, the four coloured holes, then the four wedge seals."""
    out = [circle(0.0, 0.0, lay.outer_lip_m, "void", 1),
           circle(0.0, 0.0, lay.inner_lip_m, "solid", 1),
           circle(0.0, 0.0, lay.middle_hole_radius_m, "void", 3)]
    for deg, rgb in zip(lay.hole_angles_deg, lay.hole_colors):
        cx, cy = hole_centre(lay, deg)
        out.append(circle(cx, cy, lay.hole_radius_m, "void", 3, {
            "fill_color": list(lay.hole_fill_color),
            "grid_color": [rgb[0], rgb[1], rgb[2], lay.hole_grid_alpha],
            "outline_color": [rgb[0], rgb[1], rgb[2], 1.0]}))
    for deg in lay.hole_angles_deg:
        out.append(wedge_seal(lay, deg))
    return out


def zone_piece(lay, t0, t1, team):
    """A convex zone piece: the outer arc at spawn_r_out_m from t0 to t1, then a straight inner chord
    whose midpoint lies at spawn_r_in_m (its corners at spawn_r_in_m / cos(half the span))."""
    half = math.radians(0.5 * (t1 - t0))
    r_in = lay.spawn_r_in_m / math.cos(half)
    n = int(round((t1 - t0) / 2.5))
    pts = []
    for k in range(n + 1):
        a = math.radians(t0 + (t1 - t0) * k / n)
        pts.append([mm(lay.spawn_r_out_m * math.cos(a)), mm(lay.spawn_r_out_m * math.sin(a))])
    for a_deg in (t1, t0):
        a = math.radians(a_deg)
        pts.append([mm(r_in * math.cos(a)), mm(r_in * math.sin(a))])
    return {"shape": "polygon", "points_mm": pts, "team": team}


def spawn_zones(lay):
    """Two convex pieces per quarter, kept off both axes: team 1 south, team 2 north."""
    m = lay.spawn_wall_margin_deg
    out = []
    for lo, hi, team in ((-90.0, 0.0, 1), (-180.0, -90.0, 1), (0.0, 90.0, 2), (90.0, 180.0, 2)):
        a0, a1 = lo + m, hi - m
        mid = 0.5 * (a0 + a1)
        out += [zone_piece(lay, a0, mid, team), zone_piece(lay, mid, a1, team)]
    return out


def wall_tunnel(lay, deg, at_m, axis_z, radius_m, lining_m):
    """Closed arc lining a wall's square tunnel cut: it fills the cut outside the tunnel's circle of
    radius_m about the point at_m out along the wall at deg, height axis_z, through the wall's
    thickness and `lining_proud_m` past each face, so its end faces never lie in the wall's faces."""
    a = math.radians(deg)
    return {"kind": "arc", "center_mm": [mm(at_m * math.cos(a)), mm(at_m * math.sin(a)), mm(axis_z)],
            "yaw_deg": deg, "length_mm": mm(2.0 * (lay.wall_half_thickness_m + lay.lining_proud_m)), "radius_mm": mm(radius_m),
            "thickness_mm": mm(lining_m), "sweep_start_deg": 0, "sweep_deg": 360}


def arch(lay, deg):
    """A wall's inner-end arch in the wall's frame (u outward along its axis at yaw `deg`, z up):
    returns (u_end, rho, z_s, arcs). The wall ends at u_end, `hidden_overlap_m` outside the middle
    hole; the arch is the circle of radius rho about (u_end, z_s) from the pier top (`wall_inner_m`,
    z_s) to the ceiling at u_end. The wall's arch cut clears the box inside `wall_inner_m` up to the
    circle's top; the arc sectors (90 to 135 degrees, then consecutive pairs of `arch_split_deg`)
    fill that cut back outside the circle, each just thick enough plus `hidden_overlap_m` to reach
    the cut's far edge over its sweep, so every sector stays inside the rock under the top."""
    a = math.radians(deg)
    u_end = lay.middle_hole_radius_m + lay.hidden_overlap_m
    rho = lay.wall_inner_m - u_end
    z_s = ceiling_height(lay, u_end, 0.0) - rho
    sectors = [(90.0, 135.0)] + list(zip(lay.arch_split_deg[:-1], lay.arch_split_deg[1:]))
    arcs = []
    for s0, s1 in sectors:
        far = rho / math.cos(math.radians(45.0 if s1 <= 135.0 else 180.0 - s0))
        arcs.append({"kind": "arc", "center_mm": [mm(u_end * math.cos(a)), mm(u_end * math.sin(a)), mm(z_s)],
                     "yaw_deg": deg, "length_mm": mm(2.0 * (lay.wall_half_thickness_m + lay.lining_proud_m)),
                     "radius_mm": mm(rho), "thickness_mm": mm(far - rho + lay.hidden_overlap_m),
                     "sweep_start_deg": s0, "sweep_deg": s1 - s0})
    return u_end, rho, z_s, arcs


def walls_and_highway(lay):
    """The four axis walls, each a box from the arch's u_end out with a square cut per tunnel, the
    arch cut under its inner end, the cellar passage cut under the houses (`hidden_overlap_m` wider
    on each side and deeper than the passage, so its faces lie in the rock behind the cellar
    region's walls and floor) and the two linings that round the tunnel cuts into circles and the
    arch's sectors, then the highway: the lower part of the pipe as one closed bend, from its
    inner lip on the plaza to its outer lip on the outer floor."""
    u_end, rho, z_s, _ = arch(lay, 0.0)
    mid_m = 0.5 * (u_end + lay.wall_outer_m)
    half_m = 0.5 * (lay.wall_outer_m - u_end)
    mid_z = 0.5 * (lay.wall_bottom_m + lay.wall_top_m)
    half_z = 0.5 * (lay.wall_top_m - lay.wall_bottom_m)
    axis_z = lay.plaza_m - lay.pipe_bottom_below_plaza_m + lay.pipe_radius_m
    outer_floor = lay.plaza_m + lay.outer_rise_m
    outer_axis_z = outer_floor + lay.outer_tunnel_radius_m
    passage_bottom = lay.cellar_floor_m - lay.hidden_overlap_m
    passage_u = lay.house_centre_m + 0.5 * lay.house_length_m - 0.5 * sum(lay.down_channel_a)
    passage_half = 0.5 * (lay.down_channel_a[1] - lay.down_channel_a[0])
    r_hw = lay.highway_radius_m
    cut_half_y = lay.wall_half_thickness_m + lay.wall_cut_margin_m
    out = []
    for k in range(4):
        deg = 90.0 * k
        a = math.radians(deg)
        out.append({
            "kind": "box",
            "center_mm": [mm(mid_m * math.cos(a)), mm(mid_m * math.sin(a)), mm(mid_z)],
            "half_mm": [mm(half_m), mm(lay.wall_half_thickness_m), mm(half_z)],
            "yaw_deg": deg,
            "cuts": [{"center_mm": [mm(r_hw - mid_m), 0.0, mm(axis_z - mid_z)],
                      "half_mm": [mm(lay.pipe_radius_m + lay.highway_lining_clear_m), mm(cut_half_y),
                                  mm(lay.pipe_radius_m + lay.highway_lining_clear_m)]},
                     {"center_mm": [mm(lay.outer_tunnel_at_m - mid_m), 0.0, mm(outer_axis_z - mid_z)],
                      "half_mm": [mm(lay.outer_tunnel_radius_m), mm(cut_half_y),
                                  mm(lay.outer_tunnel_radius_m)]},
                     {"center_mm": [mm(passage_u - mid_m), 0.0,
                                    mm(0.5 * (passage_bottom + outer_floor) - mid_z)],
                      "half_mm": [mm(passage_half + lay.hidden_overlap_m), mm(cut_half_y),
                                  mm(0.5 * (outer_floor - passage_bottom))]},
                     {"center_mm": [mm(0.5 * (u_end - 1.0 + lay.wall_inner_m) - mid_m), 0.0,
                                    mm(0.5 * (lay.wall_bottom_m - 1.0 + z_s + rho) - mid_z)],
                      "half_mm": [mm(0.5 * (lay.wall_inner_m - u_end + 1.0)), mm(cut_half_y),
                                  mm(0.5 * (z_s + rho - lay.wall_bottom_m + 1.0))]}]})
        out.append(wall_tunnel(lay, deg, r_hw, axis_z, lay.pipe_radius_m + lay.highway_lining_clear_m,
                               lay.highway_lining_thickness_m - lay.highway_lining_clear_m))
        out.append(wall_tunnel(lay, deg, lay.outer_tunnel_at_m, outer_axis_z, lay.outer_tunnel_radius_m,
                               lay.outer_lining_thickness_m))
        out += arch(lay, deg)[3]
    r = lay.pipe_radius_m
    inner_deg = math.degrees(math.acos((r - lay.pipe_bottom_below_plaza_m) / r))
    outer_deg = math.degrees(math.acos((r - lay.pipe_bottom_below_plaza_m - lay.outer_rise_m) / r))
    out.append({"kind": "bend", "center_mm": [0.0, 0.0, mm(axis_z)], "yaw_deg": 0, "bend_radius_mm": mm(r_hw),
                "bend_deg": 360, "radius_mm": mm(r), "thickness_mm": mm(lay.pipe_thickness_m),
                "sweep_start_deg": round(-inner_deg, 6), "sweep_deg": round(inner_deg + outer_deg, 6),
                "fill_color": list(lay.obsidian_fill_color), "grid_color": list(lay.obsidian_grid_color),
                "outline_color": list(lay.highway_outline_color)})
    return out


def local_xy(k, u, v):
    """World (x, y) of the point u out along wall k's axis (at 90 k degrees) and v across it."""
    a = math.radians(90.0 * k)
    return u * math.cos(a) - v * math.sin(a), u * math.sin(a) + v * math.cos(a)


QUADRANT_SIGNS = ((1, 1), (-1, 1), (-1, -1), (1, -1))


def quadrant_rgba(lay, q):
    """Quadrant q's colour, the colour of the hole on its bisector (hole_angles_deg[q]), opaque."""
    rgb = lay.hole_colors[q]
    return [rgb[0], rgb[1], rgb[2], 1.0]


def mirrored_capsule(x, y, z, radius, half, tilt, toward, sx, sy):
    """A capsule record at (sx x, sy y, z), its lean reflected the same way."""
    t = math.radians(toward)
    return {"kind": "capsule", "center_mm": [mm(sx * x), mm(sy * y), mm(z)], "radius_mm": mm(radius),
            "half_length_mm": mm(half), "tilt_deg": round(tilt, 6),
            "tilt_toward_deg": round(math.degrees(math.atan2(sy * math.sin(t), sx * math.cos(t))), 6)}


def houses(lay):
    """Per wall k and side sg (+1, then -1), the house of the floor plan with its back on the wall's
    face. Plan coordinates a (along the wall, 0 at the outer end) and b (out from the wall's face)
    map to u = house_centre_m + house_length_m / 2 - a and v = sg (wall_half_thickness_m + b), so
    the two houses of a wall are mirror images."""
    floor = lay.plaza_m + lay.outer_rise_m
    hw = lay.wall_half_thickness_m
    length, depth = lay.house_length_m, lay.house_depth_m
    u_a0 = lay.house_centre_m + 0.5 * length
    t, ti = lay.house_wall_m, lay.house_inner_wall_m
    up = floor + lay.storey_m
    under = up - lay.slab_m
    top = floor + 2.0 * lay.storey_m
    front = depth + t
    roof_half_z = 0.25 * front * math.tan(math.radians(lay.roof_pitch_deg))
    out = []
    for k in range(4):
        a_yaw = 90.0 * k
        for sg in (1, -1):
            start = len(out)
            outline = quadrant_rgba(lay, round(((90.0 * k + 45.0 * sg) % 360.0 - 45.0) / 90.0))

            def centre(a, b, z):
                x, y = local_xy(k, u_a0 - a, sg * (hw + b))
                return [mm(x), mm(y), mm(z)]

            def box(a0, a1, b0, b1, z0, z1, cuts=()):
                ac, bc, zc = 0.5 * (a0 + a1), 0.5 * (b0 + b1), 0.5 * (z0 + z1)
                rec = {"kind": "box", "center_mm": centre(ac, bc, zc),
                       "half_mm": [mm(0.5 * (a1 - a0)), mm(0.5 * (b1 - b0)), mm(0.5 * (z1 - z0))],
                       "yaw_deg": a_yaw}
                if cuts:
                    rec["cuts"] = [{"center_mm": [mm(ac - 0.5 * (c[0] + c[1])),
                                                  mm(sg * (0.5 * (c[2] + c[3]) - bc)),
                                                  mm(0.5 * (c[4] + c[5]) - zc)],
                                    "half_mm": [mm(0.5 * (c[1] - c[0])), mm(0.5 * (c[3] - c[2])),
                                                mm(0.5 * (c[5] - c[4]))]} for c in cuts]
                return rec

            def ramp(a0, a1, b0, b1, z0, z1, toward_wall):
                return {"kind": "wedge",
                        "center_mm": centre(0.5 * (a0 + a1), 0.5 * (b0 + b1), 0.5 * (z0 + z1)),
                        "half_mm": [mm(0.5 * (b1 - b0)), mm(0.5 * (a1 - a0)), mm(0.5 * (z1 - z0))],
                        "yaw_deg": a_yaw - 90.0 * sg if toward_wall else a_yaw + 90.0 * sg}

            def walls(plan, z0_deep, z0, z1):
                for a0, b0, a1, b1, deep, doors in plan:
                    zb = z0_deep if deep else z0
                    if a0 == a1:
                        out.append(box(a0 - 0.5 * ti, a0 + 0.5 * ti, b0, b1, zb, z1,
                                       [(a0 - ti, a0 + ti, s0, s1, z0, z0 + lay.door_height_m)
                                        for s0, s1 in doors]))
                    else:
                        out.append(box(a0, a1, b0 - 0.5 * ti, b0 + 0.5 * ti, zb, z1,
                                       [(s0, s1, b0 - ti, b0 + ti, z0, z0 + lay.door_height_m)
                                        for s0, s1 in doors]))

            def opening(base, is_door):
                z0 = base if is_door else base + lay.window_sill_m
                return z0, z0 + (lay.door_height_m if is_door else lay.window_height_m)

            front_cuts = []
            for base, plan in ((floor, lay.front_ground), (up, lay.front_upper)):
                for s0, s1, is_door in plan:
                    z0, z1 = opening(base, is_door)
                    front_cuts.append((s0, s1, depth - t, front + t, z0, z1))
            out.append(box(-t, length + t, depth, front, floor, top, front_cuts))
            for a0, a1, windows in ((-t, 0.0, lay.outer_end_windows),
                                    (length, length + t, lay.inner_end_windows)):
                cuts = []
                for base, spans in zip((floor, up), windows):
                    for s0, s1 in spans:
                        z0, z1 = opening(base, False)
                        cuts.append((a0 - t, a1 + t, s0, s1, z0, z1))
                out.append(box(a0, a1, 0.0, depth, floor, top, cuts))
            walls(lay.ground_walls, lay.cellar_floor_m, floor, under)
            walls(lay.upper_walls, up, up, top)
            walls(lay.upper_rails, up, up, up + lay.parapet_height_m)
            ua0, ua1 = lay.up_channel_a
            da0, da1 = lay.down_channel_a
            ub0, ub1 = lay.up_ramp_b
            out.append(box(0.0, length, 0.0, depth, under, up,
                           [(ua0 + 0.5 * ti, ua1 - 0.5 * ti, ub0, ub1, under - lay.slab_m, up + lay.slab_m)]))
            out.append(box(ua0 + 0.5 * ti, ua1 - 0.5 * ti, 0.0, ub0, floor, under))
            out.append(ramp(ua0 + 0.5 * ti, ua1 - 0.5 * ti, ub0, ub1, floor, up, True))
            out.append(ramp(da0 + 0.5 * ti, da1 - 0.5 * ti, lay.down_ramp_b[0], lay.down_ramp_b[1],
                            lay.cellar_floor_m, floor, False))
            out.append(box(da0 - 0.5 * ti, da1 + 0.5 * ti, lay.down_ramp_b[1],
                           lay.down_ramp_b[1] + lay.cellar_landing_m + lay.hidden_overlap_m,
                           lay.cellar_floor_m, floor))
            ba0, ba1 = lay.balcony_a
            bb1 = front + lay.balcony_depth_m
            out.append(box(ba0, ba1, front, bb1, under, up))
            rail = up + lay.parapet_height_m
            out.append(box(ba0, ba1, bb1 - ti, bb1, up, rail))
            out.append(box(ba0, ba0 + ti, front, bb1 - ti, up, rail))
            out.append(box(ba1 - ti, ba1, front, bb1 - ti, up, rail))
            for pa in lay.pillar_a:
                out.append({"kind": "capsule",
                            "center_mm": centre(pa, front + 0.5 * lay.balcony_depth_m, 0.5 * (floor + under)),
                            "radius_mm": mm(lay.pillar_radius_m), "half_length_mm": mm(0.5 * (under - floor))})
            for vc, face in ((0.25 * front, 1), (0.75 * front, -1)):
                yaw = a_yaw + (90.0 if sg * face > 0 else -90.0)
                out.append({"kind": "wedge", "center_mm": centre(0.5 * length, vc, top + roof_half_z),
                            "half_mm": [mm(0.25 * front), mm(0.5 * length + t), mm(roof_half_z)],
                            "yaw_deg": yaw})
            for rec in out[start:]:
                rec["outline_color"] = outline
    return out


def cellar_regions(lay):
    """Per wall, one z_span void from `cellar_floor_m` to `hidden_overlap_m` above the outer floor,
    under both houses' down channels, their landings and the wall between them: the straight cellar
    hallway from one down ramp's head to the other's."""
    hw = lay.wall_half_thickness_m
    u_a0 = lay.house_centre_m + 0.5 * lay.house_length_m
    c0, c1 = lay.down_channel_a
    v = hw + lay.down_ramp_b[1] + lay.cellar_landing_m
    floor = lay.plaza_m + lay.outer_rise_m
    out = []
    for k in range(4):
        uv = [(u_a0 - c1, -v), (u_a0 - c1, v), (u_a0 - c0, v), (u_a0 - c0, -v)]
        pts = [[mm(x), mm(y)] for x, y in (local_xy(k, u, w) for u, w in uv)]
        out.append({"shape": "polygon", "sign": "void", "extent": "z_span", "base_layer": 0,
                    "z_min_mm": mm(lay.cellar_floor_m), "z_max_mm": mm(floor + lay.hidden_overlap_m),
                    "points_mm": pts})
    return out


def layer_grids(lay):
    """The five layer grids in metres, bottom up, and the pock marks of the top."""
    n = lay.samples
    pocks = pock_marks(lay)
    pts = [[sample_xy(lay, ix, iy) for ix in range(n)] for iy in range(n)]
    floor = [[floor_height(lay, x, y) for x, y in row] for row in pts]
    deep = [[v - lay.deep_drop_m for v in row] for row in floor]
    ceil = [[ceiling_height(lay, x, y) for x, y in row] for row in pts]
    top = [[top_height(lay, pocks, x, y) for x, y in row] for row in pts]
    return [deep, deep, floor, ceil, top], pocks


def guard_failure(lay, grids, pocks):
    """Reason the outputs must not be written, or None: unordered layers, too deep a pock mark, a
    height outside the 16-bit range, a `wedge_seal_deg` below one degree or a wedge foot less than
    `wedge_spawn_margin_m` outside the spawn zones at any bearing."""
    if lay.wedge_seal_deg < 1.0:
        return "wedge_seal_deg below one degree"
    if min(wedge_line_m(lay, 0.1 * i) for i in range(451)) - lay.wedge_run_m < lay.spawn_r_out_m + lay.wedge_spawn_margin_m:
        return "wedge foot inside spawn_r_out_m"
    for i in range(len(grids) - 1):
        for row_lo, row_hi in zip(grids[i], grids[i + 1]):
            if any(lo > hi for lo, hi in zip(row_lo, row_hi)):
                return "layer %d rises above layer %d" % (i, i + 1)
    for _, _, _, depth in pocks:
        if depth > lay.pock_depth_max_m:
            return "pock mark deeper than %.1f m" % lay.pock_depth_max_m
    top_m = (lay.z_zero_mm + 65535 * lay.z_step_mm) / 1000.0
    for grid in grids:
        for row in grid:
            if min(row) < lay.z_zero_mm / 1000.0 or max(row) > top_m:
                return "height outside the PNG range"
    return None


def crystals(lay):
    """Per quadrant one crystal feature per crystal spot (r, degrees in the first quadrant, mirrored):
    seeded capsules hanging from the ceiling, the upper end in the rock, each leaning its upper end
    toward the cluster's centre so the lower tips splay outward, in the quadrant's colour."""
    rng = random.Random(lay.crystal_seed)
    quad = []
    for r, deg in lay.crystal_spots:
        cx, cy = r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))
        caps = []
        for i in range(lay.crystal_per_cluster):
            phi = 360.0 * i / lay.crystal_per_cluster + rng.uniform(-20.0, 20.0)
            d = rng.uniform(*lay.crystal_spread_m)
            x = cx + d * math.cos(math.radians(phi))
            y = cy + d * math.sin(math.radians(phi))
            radius = rng.uniform(*lay.crystal_radius_m)
            half = rng.uniform(*lay.crystal_half_length_m)
            tilt = rng.uniform(*lay.crystal_tilt_deg)
            z = ceiling_height(lay, x, y) - 0.5 * half * math.cos(math.radians(tilt))
            caps.append((x, y, z, radius, half, tilt, phi + 180.0))
        quad.append(caps)
    out = []
    for q, (sx, sy) in enumerate(QUADRANT_SIGNS):
        for j, caps in enumerate(quad):
            out.append({"look": "crystal", "seed": lay.crystal_seed * 100 + q * len(quad) + j,
                        "fill_color": quadrant_rgba(lay, q),
                        "blocks": [mirrored_capsule(*c, sx, sy) for c in caps]})
    return out


def rocks(lay):
    """`rock_per_quadrant` seeded rock capsules on the plaza between `rock_ring_m`, at least
    `rock_wall_margin_deg` off the walls, mirrored into all four quadrants; each sunk `rock_sink` of
    its radius into the floor, any two at least `rock_spacing` times their summed reach apart."""
    rng = random.Random(lay.rock_seed)
    quad = []
    tries = 0
    while len(quad) < lay.rock_per_quadrant and tries < lay.rock_max_tries:
        tries += 1
        r = rng.uniform(*lay.rock_ring_m)
        deg = rng.uniform(lay.rock_wall_margin_deg, 90.0 - lay.rock_wall_margin_deg)
        radius = rng.uniform(*lay.rock_radius_m)
        half = rng.uniform(*lay.rock_half_length_m)
        tilt = rng.uniform(*lay.rock_tilt_deg)
        toward = rng.uniform(0.0, 360.0)
        x, y = r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))
        if any(math.hypot(x - c[0], y - c[1]) < lay.rock_spacing * (radius + half + c[3] + c[4]) for c in quad):
            continue
        quad.append((x, y, floor_height(lay, x, y) + lay.rock_sink * radius, radius, half, tilt, toward))
    out = []
    for q, (sx, sy) in enumerate(QUADRANT_SIGNS):
        for i, c in enumerate(quad):
            cap = mirrored_capsule(*c, sx, sy)
            del cap["kind"]
            out.append(dict({"look": "rock", "seed": lay.rock_seed * 100 + q * len(quad) + i}, **cap))
    return out


def bowl_paint(lay):
    """The bowl painted obsidian on the floor layer: the circle of `crater_radius_m` as two half arcs."""
    r = mm(lay.crater_radius_m)
    return {"layers": [2], "points_mm": [[r, 0.0], [-r, 0.0]], "arc_deg": [180.0, 180.0],
            "fill_color": list(lay.obsidian_fill_color), "grid_color": list(lay.obsidian_grid_color)}


def sky_png(lay):
    """Dark equirect sky, 8-bit RGB: sky_zenith at the top row, sky_horizon from the middle row down."""
    width, height = lay.sky_size
    raw = bytearray()
    for row in range(height):
        t = min(1.0, row / (height / 2.0))
        rgb = bytes(round(255.0 * (z + (h - z) * t)) for z, h in zip(lay.sky_zenith, lay.sky_horizon))
        raw += b"\x00" + rgb * width

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def build(lay):
    """Renders the manifest, the five PNG layers and the sky image into memory, keyed by file name."""
    grids, pocks = layer_grids(lay)
    failure = guard_failure(lay, grids, pocks)
    rock_features = rocks(lay)
    if failure is None and len(rock_features) != 4 * lay.rock_per_quadrant:
        failure = "rocks: placed %d of %d" % (len(rock_features), 4 * lay.rock_per_quadrant)
    outputs = {}
    for i, rows in enumerate(grids):
        outputs["ubd_cave_layer%d.png" % i] = png16(lay, rows)
    outputs["skybox/ubd_cave_sky.png"] = sky_png(lay)
    manifest = {
        "name": "ubd_cave",
        "skybox": {"equirect": "skybox/ubd_cave_sky.png", "face_size": lay.sky_face_size,
                   "sun": {"azimuth_deg": lay.sun_azimuth_deg, "elevation_deg": lay.sun_elevation_deg,
                           "diameter_deg": lay.sun_diameter_deg, "color": list(lay.sun_color),
                           "intensity": lay.sun_intensity, "ambient": lay.sun_ambient}},
        "cell_size_mm": lay.cell_mm,
        "refine": lay.refine,
        "layers": [{"heightmap": "ubd_cave_layer%d.png" % i, "z_zero_mm": lay.z_zero_mm,
                    "z_step_mm": lay.z_step_mm} for i in range(len(grids))],
        "spawn_layer": 2,
        "play_bounds": {"shape": "circle", "center_mm": [0, 0], "radius_mm": mm(lay.bounds_radius_m)},
        "regions": regions(lay) + cellar_regions(lay),
        "spawn_zones": spawn_zones(lay),
        "structures": walls_and_highway(lay) + [
            {"kind": "sphere", "center_mm": [0, 0, mm(lay.orb_centre_m)], "radius_mm": mm(lay.orb_radius_m),
             "fill_color": list(lay.orb_fill_color), "grid_color": list(lay.orb_grid_color),
             "outline_color": list(lay.orb_outline_color)}] + houses(lay),
        "objectives": [{"kind": "flag_stand", "team": 0,
                        "position_mm": [0, 0, mm(lay.orb_centre_m + lay.orb_radius_m)]}],
        "modes": ["one_flag"],
        "features": crystals(lay) + rock_features,
        "terrain_paints": [bowl_paint(lay)],
    }
    outputs["ubd_cave.json"] = (json.dumps(manifest, indent=2) + "\n").encode()
    return outputs, failure


def main():
    """Writes the outputs next to this script; with --check, compares them byte for byte instead."""
    here = os.path.dirname(os.path.abspath(__file__))
    lay = Layout()
    outputs, failure = build(lay)
    if failure is not None:
        print("refusing to write: " + failure)
        return 1
    if "--check" in sys.argv[1:]:
        for name, data in outputs.items():
            path = os.path.join(here, name)
            if not os.path.exists(path) or open(path, "rb").read() != data:
                print(name + " differs")
                return 1
        return 0
    for name, data in outputs.items():
        os.makedirs(os.path.dirname(os.path.join(here, name)), exist_ok=True)
        with open(os.path.join(here, name), "wb") as f:
            f.write(data)
    print("wrote ubd_cave.json + %d PNG layers (%dx%d) + sky to %s" % (len(outputs) - 2, lay.samples, lay.samples, here))
    return 0


if __name__ == "__main__":
    sys.exit(main())
