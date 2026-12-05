#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the katabatic_t2 source from the classic t2_katabatic source.

The manifest is the classic one with "name": "katabatic_t2" and "refine": 8 as its first two keys,
its own layer-0 PNG, no regions, and the structures edited as follows; every other key and value
is carried unchanged, in its order. The layer-0 PNG and the skybox are copied byte for byte.

Frames (manifest mm; a frame point (x, y, z) m maps to F + Rz(yaw) (x, y) and z0 + z, and a
piece's yaw_deg is the frame yaw plus the piece yaw):
- base frame B per team: origin at the team's flag stand, z0 the flag z (the plate top), axes the
  sbunk2 interior's. The base is point-symmetric under P(x, y) = (-x, -y), piece yaw + 180 deg;
  every base piece below is listed for the north half (y > 0) and emitted followed by its P image.
- pad frame: the svpad interior instance, z relative to its z. Tower frame: the stowr6 instance.
- village frame S per team: the stowr4 instance, team 1 ((-100494.0, -74229.0) mm, z0 158626.0 mm,
  yaw -132.536 deg), team 2 ((186597.2, 300809.0) mm, z0 169664.0 mm, yaw 44.6907 deg); the cross
  centre K is S-local (-1, -24). Arm frame A_k (k = 0..3): origin K, z0 S's, yaw S's + 90k deg; x runs
  outward along arm k, y across it; arm k + 1 lies along A_k's +y.

Removed (by centre in the named frame):
- base: in base frame B, |x| <= 40 m, |y| <= 56 m (the plate outline and its 6 m bevel with 3 m
  to spare in x and 2 m in y), z in [-23, 117] m; 289 per team;
- pad: in the svpad frame, |u|, |v| <= 42 m, z in [-20, 120] m; 47 per team;
- tower: |u|, |v| <= 40 m, z in [51.4, 54.6] m; 17 (team 1), at least 10 (team 2);
- all 30 regions (the terrain holes under the two bases);
- village: in S, |u + 1| <= 50 m, |v + 24| <= 50 m, z in [-20, 45] m; 280 per team.

Clipped: every kept box in the stowr6 frame with |u|, |v| <= 40 m whose bottom lies in
[53.95, 61.95) m (the room walls standing on the top deck) is cut back to the deck's footprint,
u -7..7 and, unless it carries top insets, v -11..10.5, so nothing of the room walls overhangs the
balconies (a box already inside to 1 mm is left as it is; the roof above, from 62 m, keeps its
+u eave over the balcony); 15 per team.

Authored, appended after the kept structures in the order team 1 base, team 2 base, team 1 pad,
team 2 pad, team 1 tower, team 2 tower, team 1 village, team 2 village (each its core, then arms
k = 0..3); every piece "ground_relative": false:
- base plate: outline (counter-clockwise, flat top at z 0) A (-21, 48), E' (-21, -2),
  D' (-31, -12), C' (-31, -40), B' (-23, -48), A' (21, -48), E (21, 2), D (31, 12), C (31, 40),
  B (23, 48); edges e0 A-E' .. e4 B'-A' and their images e5 .. e9; E and E' reflex.
  Core, solid z -14..0 over the outline, every piece carving the terrain (carve bottom 0): C0 box
  x -21..21, y -48..48 (its own image, emitted once); W1 x 21..31, y 12..40; W2 x 21..23,
  y 40..48; W3 a box along E-D reaching 7.071 m inward; W4 a box along C-B reaching 5.657 m inward.
  Per edge (local +x along the edge, outward offset o): a bevel strip o -1..6, z -6..0, its top
  inset 6 m on the outward side (45 deg down to z -6 at o 6); a skirt strip o -1..6, z -14..-6;
  a fence o -0.5..0, z 0..1. At each convex corner a 45 deg cone frustum (radius 6 m, z -6..0)
  and a cylinder frustum (radius 6 m, z -14..-6). Bevel, skirt, corners and fence do not carve.
  C0 is cut by the tunnel x -2..2, y -28..28, z -4.5..-1 and the ramp holes x -2..2, y 20..28 and
  y -28..-20, z -4.5..0.5.
- north building (the south one is its image): body box x -14..15, y 7.5..40.5, z 0..7 cut by the
  lower room x -12.5..13.5, y 9..39, z 0..6, the drop hole x -1.5..2.5, y 32.5..36.5, z 6..7 and
  the door x 13..16, y 21..27, z 0..3.5; roof over x -14..15, y 7.5..40.5, z 7..17 with top face
  x -4..15, y 12.11..35.89 (45 deg on -x, vertical on +x, symmetric in y), as two stacked
  tapered boxes split at z 12 so that no cut plane crosses a sloped side (the upper one x -9..15,
  y 9.805..38.195, z 12..17, uncut); the lower one, z 7..12, is cut by the upper room
  x -8..13.5, y 11..37, z 7..12, the entry x -17..-7, y 22..26, z 7..10.5 (through the 45 deg face)
  and the window x 12..17, y 20..28, z 8.25..9.42; ramp wedge x -2..2, y 20..28,
  z -4.5..0 rising toward +y; porch roof x 15..23, y 14..34, z 7..8 on posts x 22..23, y 14..15
  and y 33..34, z 0..7.
- vehicle pad (pad frame u, v): deck box u -21.15..21.15, v -41..25, z -2..2, top insets 0.4 m on
  -u and +u; four feet 4 x 4 m centred (+-9, 11) and (+-9, -27), z -8..-2; one ramp wedge
  u -10..10, v 25..41, z -2.5..2 rising toward -v (onto the deck); side rails u 19.25..20.75 and
  -20.75..-19.25, v -39..9, z 2..4, each with three teeth 1.5 x 2 m, z 4..5, centred on the rail
  at v 5.88, -2 and -10; back wall u -20.75..20.75, v -41..-39, z 2..4.
- side tower (tower frame u, v): top deck box u -7..7, v -11..10.5, z 51..54; two half-disc
  balconies, frustums centred (+-7, -0.25), z 52..54, radius 10.75 m (the deck's half width),
  flush with the deck top.
- village core (in A_0): deck z 19..22 as a bar x -45..45, y -13..13 and two side bars x -13..13,
  y 13..45 and y -45..-13; beam z 2..12 as a bar x -37..37, y -9..9 and side bars x -9..9, y 9..37
  and y -37..-9; centre column a box turned 45 deg with half-diagonal 11 m, z 12..19; centre block
  x -9..9, y -9..9, z 22..33; cap disc radius 7 m, z 33..34, centred on K.
- village arm (in each A_k): base block x 27..44, y -12..12, z -18..-9; lower pillar x 30..37,
  y -9..9, z -9..2, its -x face rising at 45 deg from x 30 at z -9 to x 19 at z 2 (top inset -11 m on
  -x); upper pillar x 30..37, y -9..9, z 12..19; bridge x 9..21, y -5..5, z 22..28; house x 21..41,
  y -10..10, z 22..33; roof x 20..42, y -11..11, z 33..39, top inset 5 m on all four sides (top face
  x 25..37, y -6..6); at both inner roof corners (y > 0 and its mirror) a stack from z 34: low
  x 21..27, y 5..10 to z 36, middle x 22..25, y 6.5..9.5 to z 38.5, chimney x 23..24.5, y 7..8.5 to
  z 40.5; deck fillet toward arm k + 1: a box turned 45 deg centred (13, 13), half-diagonal 6 m,
  z 19.02..21.98, whose part outside the deck cross is the triangle (13, 13), (19, 13), (13, 19).

The generator exits 1 without writing when a removal count differs from the numbers above (a
team's village removal count is not 280 included) or a region lies more than 70 m from both base
origins, or the clipped count differs. It prints one summary line: katabatic_t2: removed base
B1/B2, pad P1/P2, tower W1/W2, regions R; village V1/V2; clipped C1/C2; added N.

Outputs (next to this script): katabatic_t2.json, katabatic_t2_layer0.png and
skybox/katabatic_sky.png. Run from anywhere: python3 maps/katabatic_t2_source/gen_katabatic_t2.py
[--check]. --check regenerates into memory and exits 1 naming the first output that differs from
the file on disk.
"""
import json
import math
import os
import sys

NAME = "katabatic_t2"
REFINE = 8

SBUNK2 = [((487539.0, -174518.0), 93036.0, -89.9544), ((-435345.0, 356355.0), 86545.5, -179.909)]
SVPAD = [((391987.0, -246184.0), 78101.3, 30.3667), ((-465436.0, 534968.0), 77354.0, -115.92)]
STOWR6 = [((296976.0, -274011.0), 97879.3, -68.7549), ((-354498.0, 581022.0), 106448.0, -33.2315)]
STOWR4 = [((-100494.0, -74229.0), 158626.0, -132.536), ((186597.2, 300809.0), 169664.0, 44.6907)]
VILLAGE_CENTRE = (-1.0, -24.0)
VILLAGE_REMOVED = [280, 280]
FLAGS = [((463373.0, -177553.0), 96036.0), ((-438399.1476877343, 380518.58754203335), 89545.5)]

BASE_REMOVED = [289, 289]
PAD_REMOVED = [47, 47]
TOWER_REMOVED_T1 = 17
TOWER_REMOVED_T2_MIN = 10
TOWER_CLIPPED = [15, 15]
DECK_U = (-7.0, 7.0)
DECK_V = (-11.0, 10.5)
REGIONS_REMOVED = 30


class GenError(Exception):
    """A guard failed; the message says which."""


def wrap_deg(a):
    a = math.fmod(a, 360.0)
    if a <= -180.0:
        a += 360.0
    elif a > 180.0:
        a -= 360.0
    return a


def to_local(frame, center_mm):
    (fx, fy), fz, yaw = frame
    c = math.cos(math.radians(yaw))
    s = math.sin(math.radians(yaw))
    dx = center_mm[0] - fx
    dy = center_mm[1] - fy
    return (c * dx + s * dy) / 1000.0, (-s * dx + c * dy) / 1000.0, (center_mm[2] - fz) / 1000.0


def in_base(frame, st):
    x, y, z = to_local(frame, st["center_mm"])
    return abs(x) <= 40.0 and abs(y) <= 56.0 and -23.0 <= z <= 117.0


def in_pad(frame, st):
    u, v, z = to_local(frame, st["center_mm"])
    return abs(u) <= 42.0 and abs(v) <= 42.0 and -20.0 <= z <= 120.0


def in_tower(frame, st):
    u, v, z = to_local(frame, st["center_mm"])
    return abs(u) <= 40.0 and abs(v) <= 40.0 and 51.4 <= z <= 54.6


def in_village(frame, st):
    u, v, z = to_local(frame, st["center_mm"])
    return abs(u - VILLAGE_CENTRE[0]) <= 50.0 and abs(v - VILLAGE_CENTRE[1]) <= 50.0 and -20.0 <= z <= 45.0


# ISSUE 26-11-30-17 katabatic_t2: the side tower's kept room still shows voxel stair-steps at its wall feet
def clip_to_deck(frame, st):
    """The kept stowr6 room box `st` cut back to the deck footprint, as a new dict. None when
    `st` is not a box of that frame within 40 m with its bottom in [53.95, 61.95) m, or already
    lies inside to 1 mm."""
    if st["kind"] != "box":
        return None
    u, v, z = to_local(frame, st["center_mm"])
    hu, hv, hz = (h / 1000.0 for h in st["half_mm"])
    if abs(u) > 40.0 or abs(v) > 40.0 or not 53.95 <= z - hz < 61.95:
        return None
    if abs(wrap_deg(st.get("yaw_deg", 0.0) - frame[2])) > 0.01:
        raise GenError("tower room box at ({:.2f}, {:.2f}) is not axis-aligned".format(u, v))
    u0, u1 = max(u - hu, DECK_U[0]), min(u + hu, DECK_U[1])
    v0, v1 = v - hv, v + hv
    if "top_inset_mm" not in st:
        v0, v1 = max(v0, DECK_V[0]), min(v1, DECK_V[1])
    if max(abs(u0 - (u - hu)), abs(u1 - (u + hu)), abs(v0 - (v - hv)), abs(v1 - (v + hv))) < 0.001:
        return None
    if u0 >= u1 or v0 >= v1:
        raise GenError("tower room box at ({:.2f}, {:.2f}) lies off the deck".format(u, v))
    out = dict(st)
    f = Frame(frame[0], frame[1], frame[2])
    out["center_mm"] = f.point((u0 + u1) / 2.0, (v0 + v1) / 2.0, z)
    out["half_mm"] = [round((u1 - u0) * 500.0, 3), round((v1 - v0) * 500.0, 3), st["half_mm"][2]]
    return out


class Frame:
    """Places frame-local pieces (metres, piece yaw in degrees) into manifest mm."""

    def __init__(self, origin_mm, z0_mm, yaw_deg):
        self.ox, self.oy = origin_mm
        self.z0 = z0_mm
        self.yaw = yaw_deg
        self.c = math.cos(math.radians(yaw_deg))
        self.s = math.sin(math.radians(yaw_deg))

    def point(self, x, y, z):
        return [round(self.ox + 1000.0 * (self.c * x - self.s * y), 3),
                round(self.oy + 1000.0 * (self.s * x + self.c * y), 3), round(self.z0 + 1000.0 * z, 3)]

    def place(self, piece):
        out = {"kind": piece["kind"], "center_mm": self.point(*piece["center"])}
        if piece["kind"] == "frustum":
            out["bottom_radius_mm"] = round(piece["bottom_radius"] * 1000.0, 3)
            out["top_radius_mm"] = round(piece["top_radius"] * 1000.0, 3)
            out["half_height_mm"] = round(piece["half_height"] * 1000.0, 3)
            out["ground_relative"] = False
        else:
            out["half_mm"] = [round(h * 1000.0, 3) for h in piece["half"]]
            out["ground_relative"] = False
            out["yaw_deg"] = round(wrap_deg(self.yaw + piece.get("yaw", 0.0)), 6)
        if "top_inset" in piece:
            out["top_inset_mm"] = [round(i * 1000.0, 3) for i in piece["top_inset"]]
        if "cuts" in piece:
            out["cuts"] = [{"center_mm": [round(v * 1000.0, 3) for v in c],
                            "half_mm": [round(v * 1000.0, 3) for v in h]} for c, h in piece["cuts"]]
        if piece.get("carve"):
            out["carve_terrain"] = True
            out["carve_bottom_mm"] = 0
        return out


def box(x0, x1, y0, y1, z0, z1, **extra):
    """An axis-aligned frame box over the given ranges (m); extra keys pass through."""
    piece = {"kind": "box", "center": ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0),
             "half": ((x1 - x0) / 2.0, (y1 - y0) / 2.0, (z1 - z0) / 2.0)}
    piece.update(extra)
    return piece


def image(piece):
    """The point image P of a frame piece: centre (-x, -y), piece yaw + 180 deg."""
    out = dict(piece)
    x, y, z = piece["center"]
    out["center"] = (-x, -y, z)
    if piece["kind"] != "frustum":
        out["yaw"] = piece.get("yaw", 0.0) + 180.0
    return out


OUTLINE_NORTH = [(-21.0, 48.0), (-21.0, -2.0), (-31.0, -12.0), (-31.0, -40.0), (-23.0, -48.0), (21.0, -48.0)]
CONVEX_NORTH = [(-21.0, 48.0), (-31.0, -12.0), (-31.0, -40.0), (-23.0, -48.0)]


def edge_box(p, q, o0, o1, z0, z1, **extra):
    """A box along the edge p -> q of the counter-clockwise outline, vertex to vertex, over outward
    offsets o0..o1 (m); its local +x runs along the edge, local -y points outward."""
    dx = q[0] - p[0]
    dy = q[1] - p[1]
    length = math.hypot(dx, dy)
    ox, oy = dy / length, -dx / length
    om = (o0 + o1) / 2.0
    piece = {"kind": "box",
             "center": ((p[0] + q[0]) / 2.0 + ox * om, (p[1] + q[1]) / 2.0 + oy * om, (z0 + z1) / 2.0),
             "half": (length / 2.0, (o1 - o0) / 2.0, (z1 - z0) / 2.0),
             "yaw": math.degrees(math.atan2(dy, dx))}
    piece.update(extra)
    return piece


def frustum(x, y, z0, z1, bottom_radius, top_radius):
    """A frustum on the vertical axis through (x, y) over z0..z1 (m)."""
    return {"kind": "frustum", "center": (x, y, (z0 + z1) / 2.0), "bottom_radius": bottom_radius,
            "top_radius": top_radius, "half_height": (z1 - z0) / 2.0}


def base_core():
    """The plate core C0, its own P image, emitted once."""
    core = box(-21, 21, -48, 48, -14, 0, carve=True)
    core["cuts"] = [cut(core, -2, 2, -28, 28, -4.5, -1.0), cut(core, -2, 2, 20, 28, -4.5, 0.5),
                    cut(core, -2, 2, -28, -20, -4.5, 0.5)]
    return [core]


def cut(host, x0, x1, y0, y1, z0, z1):
    """A cut over frame ranges (m) given host-local to an unyawed frame box: (centre, half)."""
    cx, cy, cz = host["center"]
    return (((x0 + x1) / 2.0 - cx, (y0 + y1) / 2.0 - cy, (z0 + z1) / 2.0 - cz),
            ((x1 - x0) / 2.0, (y1 - y0) / 2.0, (z1 - z0) / 2.0))


def building_north():
    """The north building: body with its lower room, roof with its upper room, ramp, porch."""
    body = box(-14, 15, 7.5, 40.5, 0, 7)
    body["cuts"] = [cut(body, -12.5, 13.5, 9, 39, 0, 6), cut(body, -1.5, 2.5, 32.5, 36.5, 6, 7),
                    cut(body, 13, 16, 21, 27, 0, 3.5)]
    roof = box(-14, 15, 7.5, 40.5, 7, 12, top_inset=(5.0, 0.0, 2.305, 2.305))
    roof["cuts"] = [cut(roof, -8, 13.5, 11, 37, 7, 12), cut(roof, -17, -7, 22, 26, 7, 10.5),
                    cut(roof, 12, 17, 20, 28, 8.25, 9.42)]
    roof_top = box(-9, 15, 9.805, 38.195, 12, 17, top_inset=(5.0, 0.0, 2.305, 2.305))
    ramp = {"kind": "wedge", "center": (0.0, 24.0, -2.25), "half": (4.0, 2.0, 2.25), "yaw": 90.0}
    return [body, roof, roof_top, ramp, box(15, 23, 14, 34, 7, 8), box(22, 23, 14, 15, 0, 7),
            box(22, 23, 33, 34, 0, 7)]


def plate_north():
    """The north-half plate pieces: wings, bevel and skirt strips, corner frustums, fence."""
    pieces = [
        box(21, 31, 12, 40, -14, 0, carve=True),
        box(21, 23, 40, 48, -14, 0, carve=True),
        edge_box((21.0, 2.0), (31.0, 12.0), -math.sqrt(50.0), 0.0, -14, 0, carve=True),
        edge_box((31.0, 40.0), (23.0, 48.0), -math.sqrt(32.0), 0.0, -14, 0, carve=True),
    ]
    edges = list(zip(OUTLINE_NORTH[:-1], OUTLINE_NORTH[1:]))
    for p, q in edges:
        pieces.append(edge_box(p, q, -1.0, 6.0, -6, 0, top_inset=(0.0, 0.0, 6.0, 0.0)))
        pieces.append(edge_box(p, q, -1.0, 6.0, -14, -6))
    for x, y in CONVEX_NORTH:
        pieces.append(frustum(x, y, -6, 0, 6.0, 0.0))
        pieces.append(frustum(x, y, -14, -6, 6.0, 6.0))
    for p, q in edges:
        pieces.append(edge_box(p, q, -0.5, 0.0, 0, 1))
    return pieces


def base_north():
    """Every north-half base piece; each is emitted followed by its P image."""
    return plate_north() + building_north()


def base_pieces():
    pieces = base_core()
    for p in base_north():
        pieces.append(p)
        pieces.append(image(p))
    return pieces


def pad_pieces():
    """The vehicle pad: deck, feet, one ramp, rails with teeth, back wall."""
    pieces = [box(-21.15, 21.15, -41, 25, -2, 2, top_inset=(0.4, 0.4, 0.0, 0.0))]
    for u, v in ((9, 11), (-9, 11), (9, -27), (-9, -27)):
        pieces.append(box(u - 2, u + 2, v - 2, v + 2, -8, -2))
    pieces.append({"kind": "wedge", "center": (0.0, 33.0, -0.25), "half": (8.0, 10.0, 2.25), "yaw": -90.0})
    for u0, u1 in ((19.25, 20.75), (-20.75, -19.25)):
        pieces.append(box(u0, u1, -39, 9, 2, 4))
        for v in (5.88, -2.0, -10.0):
            pieces.append(box(u0, u1, v - 1, v + 1, 4, 5))
    pieces.append(box(-20.75, 20.75, -41, -39, 2, 4))
    return pieces


def tower_pieces():
    """The side tower's top deck and its two half-disc balconies."""
    return [box(-7, 7, -11, 10.5, 51, 54), frustum(7.0, -0.25, 52, 54, 10.75, 10.75),
            frustum(-7.0, -0.25, 52, 54, 10.75, 10.75)]


def village_core():
    """The village pieces about the cross centre: deck and beam crosses (a through bar and two side
    arms each, no overlap), the 45 deg centre column, the centre block and its cap disc."""
    return [box(-45, 45, -13, 13, 19, 22), box(-13, 13, 13, 45, 19, 22), box(-13, 13, -45, -13, 19, 22),
            box(-37, 37, -9, 9, 2, 12), box(-9, 9, 9, 37, 2, 12), box(-9, 9, -37, -9, 2, 12),
            {"kind": "box", "center": (0.0, 0.0, 15.5), "half": (math.sqrt(60.5), math.sqrt(60.5), 3.5),
             "yaw": 45.0},
            box(-9, 9, -9, 9, 22, 33), frustum(0.0, 0.0, 33, 34, 7.0, 7.0)]


def village_arm():
    """One arm in its arm frame (x outward from the cross centre, y across): base block, lower
    pillar with its 45 deg inner face, upper pillar, bridge, house, roof, the two three-box stacks at
    the inner roof corners and the deck fillet toward the next arm."""
    pieces = [box(27, 44, -12, 12, -18, -9),
              box(30, 37, -9, 9, -9, 2, top_inset=(-11.0, 0.0, 0.0, 0.0)),
              box(30, 37, -9, 9, 12, 19),
              box(9, 21, -5, 5, 22, 28),
              box(21, 41, -10, 10, 22, 33),
              box(20, 42, -11, 11, 33, 39, top_inset=(5.0, 5.0, 5.0, 5.0))]
    for s in (1.0, -1.0):
        for x0, x1, y0, y1, z1 in ((21, 27, 5, 10, 36), (22, 25, 6.5, 9.5, 38.5), (23, 24.5, 7, 8.5, 40.5)):
            pieces.append(box(x0, x1, min(s * y0, s * y1), max(s * y0, s * y1), 34, z1))
    pieces.append({"kind": "box", "center": (13.0, 13.0, 20.5),
                   "half": (math.sqrt(18.0), math.sqrt(18.0), 1.48), "yaw": 45.0})
    return pieces


def build_manifest(src):
    structures = src["structures"]
    removed = {"base": [0, 0], "pad": [0, 0], "tower": [0, 0], "village": [0, 0], "clipped": [0, 0]}
    kept = []
    for st in structures:
        hit = False
        for team in range(2):
            if in_base((FLAGS[team][0], FLAGS[team][1], SBUNK2[team][2]), st):
                removed["base"][team] += 1
                hit = True
            elif in_pad(SVPAD[team], st):
                removed["pad"][team] += 1
                hit = True
            elif in_tower(STOWR6[team], st):
                removed["tower"][team] += 1
                hit = True
            elif in_village(STOWR4[team], st):
                removed["village"][team] += 1
                hit = True
            if hit:
                break
        if not hit:
            for team in range(2):
                clipped = clip_to_deck(STOWR6[team], st)
                if clipped is not None:
                    st = clipped
                    removed["clipped"][team] += 1
                    break
            kept.append(st)
    regions = src.get("regions", [])
    for r in regions:
        px, py = r["points_mm"][0]
        if min(math.hypot(px - f[0][0], py - f[0][1]) for f in FLAGS) > 70000.0:
            raise GenError("region at ({}, {}) lies more than 70 m from both bases".format(px, py))
    added = []
    for team in range(2):
        f = Frame(FLAGS[team][0], FLAGS[team][1], SBUNK2[team][2])
        added += [f.place(p) for p in base_pieces()]
    for team in range(2):
        (o, z, yaw) = SVPAD[team]
        f = Frame(o, z, yaw)
        added += [f.place(p) for p in pad_pieces()]
    for team in range(2):
        (o, z, yaw) = STOWR6[team]
        f = Frame(o, z, yaw)
        added += [f.place(p) for p in tower_pieces()]
    for team in range(2):
        (o, z, yaw) = STOWR4[team]
        c = Frame(o, z, yaw).point(VILLAGE_CENTRE[0], VILLAGE_CENTRE[1], 0.0)
        core = Frame((c[0], c[1]), z, yaw)
        added += [core.place(p) for p in village_core()]
        for k in range(4):
            arm = Frame((c[0], c[1]), z, yaw + 90.0 * k)
            added += [arm.place(p) for p in village_arm()]
    summary = ("katabatic_t2: removed base {}/{}, pad {}/{}, tower {}/{}, regions {}; village {}/{}; "
               "clipped {}/{}; added {}").format(removed["base"][0], removed["base"][1], removed["pad"][0],
                                                 removed["pad"][1], removed["tower"][0], removed["tower"][1],
                                                 len(regions), removed["village"][0], removed["village"][1],
                                                 removed["clipped"][0], removed["clipped"][1], len(added))
    print(summary)
    if removed["clipped"] != TOWER_CLIPPED:
        raise GenError("clipped count differs from {}".format(TOWER_CLIPPED))
    if removed["village"] != VILLAGE_REMOVED:
        raise GenError("village removal count differs from {}".format(VILLAGE_REMOVED))
    if removed["base"] != BASE_REMOVED:
        raise GenError("base removal count differs from {}".format(BASE_REMOVED))
    if removed["pad"] != PAD_REMOVED:
        raise GenError("pad removal count differs from {}".format(PAD_REMOVED))
    if removed["tower"][0] != TOWER_REMOVED_T1 or removed["tower"][1] < TOWER_REMOVED_T2_MIN:
        raise GenError("tower removal count is not {} / at least {}".format(TOWER_REMOVED_T1,
                                                                            TOWER_REMOVED_T2_MIN))
    if len(regions) != REGIONS_REMOVED:
        raise GenError("region count differs from {}".format(REGIONS_REMOVED))
    out = {"name": NAME, "refine": REFINE}
    for key, value in src.items():
        if key == "name":
            continue
        if key == "layers":
            value = [dict(layer) for layer in value]
            value[0]["heightmap"] = NAME + "_layer0.png"
        elif key == "regions":
            value = []
        elif key == "structures":
            value = kept + added
        out[key] = value
    return out


def build(here):
    src_dir = os.path.join(here, "..", "t2_katabatic_source")
    with open(os.path.join(src_dir, "t2_katabatic.json")) as f:
        src = json.load(f)
    manifest = build_manifest(src)
    with open(os.path.join(src_dir, "t2_katabatic_layer0.png"), "rb") as f:
        layer0 = f.read()
    with open(os.path.join(src_dir, "skybox", "katabatic_sky.png"), "rb") as f:
        sky = f.read()
    return {
        NAME + ".json": (json.dumps(manifest, indent=2) + "\n").encode(),
        NAME + "_layer0.png": layer0,
        os.path.join("skybox", "katabatic_sky.png"): sky,
    }


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    try:
        outputs = build(here)
    except GenError as e:
        print("katabatic_t2: refusing to write: " + str(e))
        return 1
    if "--check" in sys.argv[1:]:
        for name, data in outputs.items():
            path = os.path.join(here, name)
            if not os.path.exists(path) or open(path, "rb").read() != data:
                print(name + " differs")
                return 1
        return 0
    os.makedirs(os.path.join(here, "skybox"), exist_ok=True)
    for name, data in outputs.items():
        with open(os.path.join(here, name), "wb") as f:
            f.write(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
