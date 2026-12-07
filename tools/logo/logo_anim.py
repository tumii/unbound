#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""The animated unbound logo: a timeline of actors, the glow colour over time and a standalone
SVG of any frame.

The animation builds the shield mark of make_logo.py letter by letter. Each letter enters through
one of the game's movement mechanics, then the shield forms and the glow runs through the three
faction effect colours before it settles on the logo's green. beats() lists the beats; scene(t)
gives every actor (letters, props, shield) at time t as a pose, an opacity and a draw fraction.

Drawing rule: every actor is the glowing outline of a stroke along its centre line. An actor
with draw fraction f draws its pieces in its draw order; piece i, with length L_i and cumulative
start C_i over the total L, is dashed "L_i L_i" with the dash offset
L_i * (1 - clamp((f * L - C_i) / L_i, 0, 1)), and a piece with nothing drawn is left out.
A pose's scale also scales the stroke.

Prop shapes, each in its own local frame: the capsule is the segment (-5, 0)-(5, 0), heading
along +x; the discs are circles of radius 6 posed flat; the grenade is a circle of radius 3; the
patch a circle of radius 14 posed flat; the flash ring a circle of radius R; the flames are the
segment (0, 0)-(1, 0) stretched by the pose's sx. A flame's round caps stretch with it, so a
flame posed with sx = k covers x from -2k to 3k along its axis. The grapple is the segment
(0, 0)-(1, 0) with a small anchor ring round its far end (1, 0); its pose scales both axes by
the line's length, so the line and the anchor keep their proportions. The wall is the outline
of a square panel WALL_MARGIN round n1's centre line, in n1's letter space, so n1's pose lays
the letter on the panel.

Usage: imported by make_logo_anim.py, which writes frames, stills and the video.
"""

import functools
import math
import os
import re
import sys
from typing import NamedTuple

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import make_logo as m  # noqa: E402

DURATION_S = 11.0
MARK_SHARE = 0.8
FACTION_ORDER = ("MERC", "CORE", "DEEP")
ACTOR_IDS = ("shield", "patch", "wall-n1", "letter-U", "letter-n1", "letter-b", "letter-o",
             "letter-u", "letter-n2", "letter-d", "flash-o", "disc-o", "disc-d", "grenade",
             "grapple", "capsule", "flame-0", "flame-1", "flame-2", "flame-3", "flame-4")

PALETTE_HEADER = m.ROOT / "src/unbound/world/team_palette.hpp"
STATIC_MARGIN = 10.0

CAPSULE_HALF = 5.0
CAPSULE_STROKE = 9.0
PROP_STROKE = 4.0
GRAPPLE_STROKE = 2.0
GRAPPLE_ANCHOR_R = 1.6
WALL_MARGIN = 9.0
DISC_R = 6.0
DISC_FLAT = 0.45
GRENADE_R = 3.0
PATCH_R = 14.0
PATCH_FLAT = 0.25

_BEATS = (("o", 0.0, 1.2), ("u", 1.2, 2.2), ("n2", 2.2, 3.2), ("d", 3.2, 4.4), ("b", 4.4, 5.6),
          ("reach", 5.6, 6.2), ("n1", 6.2, 7.4), ("U", 7.4, 8.8), ("shield", 8.8, 9.6),
          ("pulse", 9.6, DURATION_S))


class Beat(NamedTuple):
    r"""\brief One beat: its name and its window [start, end) in seconds."""
    name: str
    start: float
    end: float


class Pose(NamedTuple):
    r"""\brief An actor's placement: translate(x y) rotate(deg) skewX(skew) scale(sx sy),
    applied in that order to the actor's local coordinates (for a letter, letter space)."""
    x: float
    y: float
    deg: float = 0.0
    sx: float = 1.0
    sy: float = 1.0
    skew: float = 0.0


class Actor(NamedTuple):
    r"""\brief One actor at one time: id (one of ACTOR_IDS), pose, opacity in [0, 1] and draw
    fraction in [0, 1].
    \detail For "shield", draw is the drawn share of the edge and opacity the fill's opacity;
    the shield's pose is always Pose(0, 0). Props other than the grapple have draw 1."""
    id: str
    pose: Pose
    opacity: float
    draw: float


# --- timeline data ---------------------------------------------------------


def beats():
    r"""\brief The ten beats in order: "o", "u", "n2", "d", "b", "reach", "n1", "U", "shield",
    "pulse".
    \detail The first starts at 0, each starts where the previous ends, and the last ends at
    DURATION_S."""
    return tuple(Beat(*b) for b in _BEATS)


def beat(name):
    r"""\brief The beat called name.
    \pre name is one of the names beats() returns; anything else raises KeyError."""
    return {b.name: b for b in beats()}[name]


def view_box():
    r"""\brief The animation's view box (x0, y0, width, height) in logo units.
    \detail height = (shield tip - shield top_left + 2 * 10) / MARK_SHARE, width = height * 16 / 9;
    centred on the centre of the static mark's view box (make_logo.svg(False)), so the shield's
    height is MARK_SHARE of the view's minus the static margins."""
    g = m.shield_geometry()
    height = (g["tip"] - g["top_left"] + 2 * STATIC_MARGIN) / MARK_SHARE
    width = height * 16 / 9
    cx, cy = (g["left"] + g["right"]) / 2, (g["top_left"] + g["tip"]) / 2
    return cx - width / 2, cy - height / 2, width, height


_POSE_RE = re.compile(r"translate\(\s*(-?[\d.]+)\s+(-?[\d.]+)\s*\)\s*rotate\(\s*(-?[\d.]+)\s*\)")


def final_pose(name):
    r"""\brief A letter's settled pose: the translate and rotate of its make_logo.shield_layout()
    transform, with sx = sy = 1 and skew = 0.
    \pre name is in make_logo.LETTER_NAMES; anything else raises KeyError."""
    transforms = {n: tf for n, (_, tf) in zip(m.LETTER_NAMES, m.shield_layout())}
    match = _POSE_RE.fullmatch(transforms[name])
    return Pose(float(match.group(1)), float(match.group(2)), float(match.group(3)))


def pose_transform(pose):
    r"""\brief The SVG transform text "translate(x y) rotate(deg) skewX(skew) scale(sx sy)", every
    number written with make_logo.f()."""
    return (f"translate({m.f(pose.x)} {m.f(pose.y)}) rotate({m.f(pose.deg)}) "
            f"skewX({m.f(pose.skew)}) scale({m.f(pose.sx)} {m.f(pose.sy)})")


def _apply(pose, point):
    r"""\brief A local point mapped by pose: scaled, skewed along x, rotated, then translated."""
    x, y = point[0] * pose.sx, point[1] * pose.sy
    x += math.tan(math.radians(pose.skew)) * y
    rx, ry = m.rot(x, y, pose.deg)
    return pose.x + rx, pose.y + ry


def _reversed_piece(piece):
    r"""\brief The same piece walked from its end to its start."""
    if piece[0] == "line":
        return ("line", piece[2], piece[1])
    return ("arc", piece[1], piece[2], piece[4], piece[3])


def _draw_pieces(name):
    r"""\brief The centre-line pieces of letter `name` (a make_logo.LETTER_NAMES entry) in its
    draw order: make_logo.glyph_pieces order, except "n2", whose last piece comes first and whose
    pieces are each walked backwards."""
    pieces = m.glyph_pieces(name[0])
    if name == "n2":
        return [_reversed_piece(p) for p in reversed(pieces)]
    return pieces


def _piece_length(piece):
    r"""\brief The exact length of one piece: a line's length, or r * |a1 - a0| for an arc."""
    if piece[0] == "line":
        return math.dist(piece[1], piece[2])
    return piece[2] * abs(piece[4] - piece[3])


def _piece_part(piece, share):
    r"""\brief The piece cut down to its first `share` (0..1) of length."""
    if piece[0] == "line":
        (x0, y0), (x1, y1) = piece[1], piece[2]
        return ("line", (x0, y0), (x0 + (x1 - x0) * share, y0 + (y1 - y0) * share))
    return ("arc", piece[1], piece[2], piece[3], piece[3] + (piece[4] - piece[3]) * share)


def _piece_shares(pieces, fraction):
    r"""\brief The drawn share (0..1) of each piece when `fraction` of the pieces' total length
    is drawn in order: clamp((fraction * L - C_i) / L_i, 0, 1)."""
    lengths = [_piece_length(p) for p in pieces]
    drawn = fraction * sum(lengths)
    shares = []
    start = 0.0
    for length in lengths:
        shares.append(min(max((drawn - start) / length, 0.0), 1.0))
        start += length
    return shares


def _piece_end(piece):
    r"""\brief The last point of a piece."""
    if piece[0] == "line":
        return piece[2]
    _, (cx, cy), r, _, a1 = piece
    return cx + r * math.cos(a1), cy + r * math.sin(a1)


def _trail_local(name, fraction):
    r"""\brief The letter-space point at `fraction` (clamped to [0, 1]) of the letter's centre
    line along its draw order."""
    pieces = _draw_pieces(name)
    shares = _piece_shares(pieces, min(max(fraction, 0.0), 1.0))
    last = 0
    for i, share in enumerate(shares):
        if share > 0.0:
            last = i
    return _piece_end(_piece_part(pieces[last], shares[last]))


def trail_point(name, fraction, pose=None):
    r"""\brief The point at `fraction` of letter `name`'s centre line along its draw order, mapped
    by pose (default final_pose(name)).
    \pre name is one of "u", "n2", "n1", "b"; anything else raises KeyError.
    \detail Draw orders: "u", "n1" and "b" in make_logo.glyph_pieces order; "n2" reversed (its last
    piece first, each piece walked backwards). fraction is clamped to [0, 1] and measured along
    exact piece lengths (line length, r * |a1 - a0| for an arc). trail_point("n2", 0) is n2's upper
    foot, about (173, 143.1); trail_point("u", 0) is u's left tip, about (123.5, 211)."""
    if name not in ("u", "n2", "n1", "b"):
        raise KeyError(name)
    return _apply(final_pose(name) if pose is None else pose, _trail_local(name, fraction))


# --- glow colour -------------------------------------------------------------

_COLOR_RE = re.compile(r"Color\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}")
_FACTION_ANCHORS = (("MERC", r"k_merc_colors\s*\{"), ("CORE", r"case\s+1\s*:"),
                    ("DEEP", r"case\s+2\s*:"))


def faction_effect_rgb(header_text):
    r"""\brief The effect colours of "MERC", "CORE" and "DEEP" read from the text of
    src/unbound/world/team_palette.hpp.
    \detail MERC: the second `Color{r, g, b, a}` after `k_merc_colors{`; CORE and DEEP: the second
    `Color{...}` after `case 1:` and `case 2:`. Whitespace between tokens is free.
    \pre header_text holds those three blocks; otherwise raises ValueError."""
    colours = {}
    for faction, anchor in _FACTION_ANCHORS:
        found = re.search(anchor, header_text)
        if found is None:
            raise ValueError(f"team palette: no block for {faction}")
        entries = _COLOR_RE.findall(header_text, found.end())
        if len(entries) < 2:
            raise ValueError(f"team palette: no effect colour for {faction}")
        colours[faction] = tuple(int(v) for v in entries[1][:3])
    return colours


PALETTE_ROLES = ("core.effect", "core.player", "deep.effect", "deep.player",
                 "merc.effect", "merc.player")


def faction_colours(header_text):
    r"""\brief The six palette colours read from the text of src/unbound/world/team_palette.hpp,
    as a dict from each PALETTE_ROLES token to an (r, g, b) tuple of ints 0..255.
    \detail Uses the same anchors as faction_effect_rgb: merc after `k_merc_colors{`, core after
    `case 1:`, deep after `case 2:`. "<faction>.effect" is the second `Color{r, g, b, a}` after
    the anchor and "<faction>.player" the third. Whitespace between tokens is free. For every
    faction, faction_colours(text)["<faction>.effect"] == faction_effect_rgb(text)[FACTION].
    \pre header_text holds the three blocks; a missing anchor raises
    ValueError("team palette: no block for <FACTION>"), fewer than three Color entries after
    an anchor raise ValueError("team palette: no player colour for <FACTION>") (FACTION in
    upper case)."""
    colours = {}
    for faction, anchor in _FACTION_ANCHORS:
        found = re.search(anchor, header_text)
        if found is None:
            raise ValueError(f"team palette: no block for {faction}")
        entries = _COLOR_RE.findall(header_text, found.end())
        if len(entries) < 3:
            raise ValueError(f"team palette: no player colour for {faction}")
        colours[f"{faction.lower()}.effect"] = tuple(int(v) for v in entries[1][:3])
        colours[f"{faction.lower()}.player"] = tuple(int(v) for v in entries[2][:3])
    return {role: colours[role] for role in PALETTE_ROLES}


@functools.lru_cache(maxsize=None)
def _palette():
    r"""\brief faction_effect_rgb of the repository's team_palette.hpp, read once."""
    return tuple(faction_effect_rgb(PALETTE_HEADER.read_text()).items())


def _glow_base():
    r"""\brief make_logo.GLOW as 0..255 integers."""
    return tuple(int(m.GLOW[i:i + 2], 16) for i in (1, 3, 5))


def pulse_peaks():
    r"""\brief The three (faction, time) colour peaks in FACTION_ORDER, at pulse start +
    k * (pulse length) / 4 for k = 1, 2, 3."""
    pulse = beat("pulse")
    return tuple((faction, pulse.start + (k + 1) * (pulse.end - pulse.start) / 4)
                 for k, faction in enumerate(FACTION_ORDER))


def glow_rgb(t):
    r"""\brief The glow colour at time t as 0..255 integers.
    \detail make_logo.GLOW for t <= beat("pulse").start and for t >= beat("pulse").end; at each
    pulse_peaks() time exactly that faction's effect colour; linear per channel between those
    keys, rounded to the nearest integer."""
    pulse = beat("pulse")
    base = _glow_base()
    if t <= pulse.start or t >= pulse.end:
        return base
    palette = dict(_palette())
    keys = [(pulse.start, base)] + [(at, palette[faction]) for faction, at in pulse_peaks()]
    keys.append((pulse.end, base))
    for (t0, c0), (t1, c1) in zip(keys, keys[1:]):
        if t <= t1:
            share = (t - t0) / (t1 - t0)
            return tuple(round(a + (b - a) * share) for a, b in zip(c0, c1))
    return base


# --- the scene ---------------------------------------------------------------

# Each letter and the beat whose end settles it.
_LETTER_SETTLES = (("o", "o"), ("u", "u"), ("n2", "n2"), ("d", "d"), ("b", "reach"),
                   ("n1", "n1"), ("U", "U"))


def _offstage():
    r"""\brief The pose of a prop that is not in play: outside the view box."""
    x0, y0, _, _ = view_box()
    return Pose(x0 - 100.0, y0 - 100.0)


def _resting(t):
    r"""\brief Every actor outside its own beats at time t, keyed by id.
    \detail A letter is hidden (final pose, opacity 0, draw 0) before its settle time and final,
    opaque and fully drawn from it; the shield is undrawn before the end of the "shield" beat and
    complete from it; every prop is hidden outside the view box with draw 1. The hidden capsule
    waits where its last flight ended: at the end of _n2_exit from the end of "n2", and at the
    end of _n1_exit from the end of "n1"."""
    actors = {i: Actor(i, _offstage(), 0.0, 1.0) for i in ACTOR_IDS}
    for name, settles in _LETTER_SETTLES:
        done = 1.0 if t >= beat(settles).end else 0.0
        actors[f"letter-{name}"] = Actor(f"letter-{name}", final_pose(name), done, done)
    done = 1.0 if t >= beat("shield").end else 0.0
    actors["shield"] = Actor("shield", Pose(0.0, 0.0), done, done)
    if t >= beat("n2").end:
        x, y, heading = _along(_n1_exit() if t >= beat("n1").end else _n2_exit(), 1.0)
        actors["capsule"] = Actor("capsule", Pose(x, y, heading), 0.0, 1.0)
    return actors


# Each beat's actors while it runs: beat name -> function (t, beat) -> {id: Actor}.
_BEAT_ACTORS = {}

DISC_FADE_S = 0.04


def _ease(u, v0=0.0, v1=0.0):
    r"""\brief Cubic Hermite progress from 0 at u = 0 to 1 at u = 1 with end slopes v0 and v1
    (1 is the mean speed); u is clamped to [0, 1]."""
    u = min(max(u, 0.0), 1.0)
    return (u ** 3 - 2 * u * u + u) * v0 + (3 * u * u - 2 * u ** 3) + (u ** 3 - u * u) * v1


def _body_centre(name):
    r"""\brief The settled body centre of a lowercase letter: letter-space (R, -R) under
    final_pose(name)."""
    return _apply(final_pose(name), (m.R, -m.R))


def _centred(cx, cy, deg=0.0, sx=1.0, sy=1.0):
    r"""\brief The pose that puts a lowercase letter's body centre (letter-space (R, -R)) at
    (cx, cy), turned by deg and scaled by (sx, sy)."""
    rx, ry = m.rot(m.R * sx, -m.R * sy, deg)
    return Pose(cx - rx, cy - ry, deg, sx, sy)


@functools.lru_cache(maxsize=None)
def _curve(controls):
    r"""\brief A Bezier curve (three or four control points) as 201 samples and their cumulative
    lengths."""
    fn = m.quad if len(controls) == 3 else m.cubic
    points = tuple(fn(*controls, i / 200) for i in range(201))
    lengths = [0.0]
    for a, b in zip(points, points[1:]):
        lengths.append(lengths[-1] + math.dist(a, b))
    return points, tuple(lengths)


def _along(controls, share):
    r"""\brief (x, y, heading in degrees) at `share` (clamped to [0, 1]) of the arc length of the
    Bezier curve through `controls`."""
    points, lengths = _curve(controls)
    target = min(max(share, 0.0), 1.0) * lengths[-1]
    i = 1
    while i < len(points) - 1 and lengths[i] < target:
        i += 1
    (x0, y0), (x1, y1) = points[i - 1], points[i]
    part = (target - lengths[i - 1]) / (lengths[i] - lengths[i - 1])
    return (x0 + (x1 - x0) * part, y0 + (y1 - y0) * part,
            math.degrees(math.atan2(y1 - y0, x1 - x0)))


def _disc(actor_id, controls, t, start, hit):
    r"""\brief A flying disc: along `controls` from time start to time hit, tilted along its
    flight with a wobble, then held at the end of the curve while it fades over DISC_FADE_S."""
    x, y, heading = _along(controls, _ease((t - start) / (hit - start), 0.8, 1.2))
    wobble = 14.0 * math.sin(2 * math.pi * 6.0 * (t - start))
    opacity = 1.0 if t <= hit else max(0.0, 1.0 - (t - hit) / DISC_FADE_S)
    return Actor(actor_id, Pose(x, y, heading + wobble, 1.0, DISC_FLAT), opacity, 1.0)


def _play_o(t, b):
    r"""\brief The "o" beat: a disc flies in from the left and hits o's centre at 0.4 of the beat;
    a flash ring expands from the hit and fades, and the o grows out of it past full size and
    settles."""
    hit = b.start + 0.4 * (b.end - b.start)
    cx, cy = _body_centre("o")
    x0 = view_box()[0]
    flight = ((x0 - 20.0, cy - 95.0), (cx - 170.0, cy - 90.0), (cx, cy))
    out = {"disc-o": _disc("disc-o", flight, t, b.start, hit)}
    if t > hit:
        u = (t - hit) / (b.end - hit)
        if u < 0.28:
            size = 1.4 * _ease(u / 0.28, 2.6, 0.0)
        else:
            v = (u - 0.28) / 0.72
            size = 1.0 + 0.4 * (1 - v) ** 2 * math.cos(1.5 * math.pi * v)
        if size > 0.03:
            out["letter-o"] = Actor("letter-o", _centred(cx, cy, 0.0, size, size), 1.0, 1.0)
        if u < 0.55:
            ring = 0.5 + 2.9 * _ease(u / 0.55, 2.2, 0.0)
            out["flash-o"] = Actor("flash-o", Pose(cx, cy, 0.0, ring, ring),
                                   (1 - u / 0.55) ** 1.5, 1.0)
    return out


_BEAT_ACTORS["o"] = _play_o


def _trail_heading(name, fraction, pose=None, reach=0.01):
    r"""\brief The direction of travel, in degrees, at `fraction` of the letter's trail under
    pose (default final_pose(name)): the direction of the chord from fraction - reach to
    fraction + reach, both clamped to the trail. A larger reach turns the heading smoothly
    through the trail's corners."""
    x0, y0 = trail_point(name, fraction - reach, pose)
    x1, y1 = trail_point(name, fraction + reach, pose)
    return math.degrees(math.atan2(y1 - y0, x1 - x0))


def _on_trail(name, fraction, pose=None):
    r"""\brief The capsule riding the head of the letter's trail at `fraction`, heading along
    it."""
    x, y = trail_point(name, fraction, pose)
    return Actor("capsule", Pose(x, y, _trail_heading(name, fraction, pose)), 1.0, 1.0)


def _step(point, heading, distance):
    r"""\brief The point `distance` from `point` in the direction heading (degrees)."""
    a = math.radians(heading)
    return point[0] + distance * math.cos(a), point[1] + distance * math.sin(a)


def _u_approach():
    r"""\brief The capsule's drop from above the view box onto u's left tip, arriving along the
    trail's first direction."""
    tip = trail_point("u", 0.0)
    y0 = view_box()[1]
    return ((tip[0] - 300.0, y0 - 20.0), _step(tip, _trail_heading("u", 0.0), -120.0), tip)


def _play_u(t, b):
    r"""\brief The "u" beat: the capsule drops in from above-left, lands on u's left tip at 0.45
    of the beat and skis the bowl to the top tip; the u is drawn as its trail."""
    land = b.start + 0.45 * (b.end - b.start)
    if t < land:
        x, y, heading = _along(_u_approach(), _ease((t - b.start) / (land - b.start), 1.85, 0.13))
        return {"capsule": Actor("capsule", Pose(x, y, heading), 1.0, 1.0)}
    draw = _ease((t - land) / (b.end - land), 0.8, 0.93)
    return {"capsule": _on_trail("u", draw),
            "letter-u": Actor("letter-u", final_pose("u"), 1.0 if draw > 0.0 else 0.0, draw)}


_BEAT_ACTORS["u"] = _play_u


def _n2_flight():
    r"""\brief The capsule's flight from u's top tip to n2's upper foot as two cubic curves: up
    out of the bowl and over n2 to the right, then a turn left into the foot."""
    tip = trail_point("u", 1.0)
    foot = trail_point("n2", 0.0)
    top = (foot[0] - 13.0, foot[1] - 45.0)
    rise = (tip, _step(tip, _trail_heading("u", 1.0), 38.0), (top[0] - 32.0, top[1]), top)
    turn = (top, (top[0] + 32.0, top[1]), (foot[0] + 27.0, foot[1]), foot)
    return rise, turn


def _n2_exit():
    r"""\brief The capsule's way out from n2's lower foot to beyond the right edge of the view
    box."""
    foot = trail_point("n2", 1.0)
    x0, _, width, _ = view_box()
    return (foot, (foot[0] + 120.0, foot[1]), (x0 + width + 16.0, foot[1] - 40.0))


def _n2_arch_shares():
    r"""\brief The draw fractions at which n2's trail enters and leaves its arch."""
    lengths = [_piece_length(p) for p in _draw_pieces("n2")]
    return lengths[0] / sum(lengths), (lengths[0] + lengths[1]) / sum(lengths)


def _play_n2(t, b):
    r"""\brief The "n2" beat: the capsule flies on from the u over n2 and turns into its upper
    foot (0.3 of the beat), draws n2 as its trail while a grapple line, anchored by a ring on the
    arch centre, whips it round the arch (until 0.7), then leaves to the right."""
    d = b.end - b.start
    on, off = b.start + 0.3 * d, b.start + 0.7 * d
    if t < on:
        rise, turn = _n2_flight()
        first = _curve(rise)[1][-1]
        gone = _ease((t - b.start) / (on - b.start), 0.2, 0.25) * (first + _curve(turn)[1][-1])
        if gone < first:
            x, y, heading = _along(rise, gone / first)
        else:
            x, y, heading = _along(turn, (gone - first) / _curve(turn)[1][-1])
        return {"capsule": Actor("capsule", Pose(x, y, heading), 1.0, 1.0)}
    if t >= off:
        x, y, heading = _along(_n2_exit(), _ease((t - off) / (b.end - off), 0.17, 1.4))
        return {"capsule": Actor("capsule", Pose(x, y, heading), 1.0, 1.0),
                "letter-n2": Actor("letter-n2", final_pose("n2"), 1.0, 1.0)}
    draw = _ease((t - on) / (off - on), 0.8, 0.8)
    capsule = _on_trail("n2", draw)
    out = {"capsule": capsule,
           "letter-n2": Actor("letter-n2", final_pose("n2"), 1.0 if draw > 0.0 else 0.0, draw)}
    enter, leave = _n2_arch_shares()
    if enter < draw < leave:
        cx, cy = _body_centre("n2")
        dx, dy = cx - capsule.pose.x, cy - capsule.pose.y
        out["grapple"] = Actor(
            "grapple", Pose(capsule.pose.x, capsule.pose.y, math.degrees(math.atan2(dy, dx)),
                            math.hypot(dx, dy), math.hypot(dx, dy)),
            1.0, min(1.0, (draw - enter) / 0.05 + 0.2))
    return out


_BEAT_ACTORS["n2"] = _play_n2

FLAG_REST_DEG = 180.0


def _play_d(t, b):
    r"""\brief The "d" beat: the d stands right of the shield as a flag (turned upside down, its
    stem the pole), a disc from the right hits its body centre at 0.3 of the beat, and it tumbles
    along an arc into place, turning forward by more than a full turn."""
    hit = b.start + 0.3 * (b.end - b.start)
    x0, _, width, _ = view_box()
    rest = (m.shield_geometry()["right"] + 105.0, 205.0)
    flight = ((x0 + width + 20.0, rest[1] - 60.0), (rest[0] + 90.0, rest[1] - 40.0), rest)
    out = {"disc-d": _disc("disc-d", flight, t, b.start, hit)}
    if t <= hit:
        out["letter-d"] = Actor("letter-d", _centred(rest[0], rest[1], FLAG_REST_DEG),
                                min(1.0, 0.15 + (t - b.start) / 0.15), 1.0)
        return out
    u = (t - hit) / (b.end - hit)
    home = _body_centre("d")
    arc = (rest, ((rest[0] + home[0]) / 2 - 10.0, home[1] - 115.0), home)
    x, y, _ = _along(arc, _ease(u, 2.2, 0.0))
    turn = final_pose("d").deg + 360.0 - FLAG_REST_DEG
    out["letter-d"] = Actor(
        "letter-d", _centred(x, y, FLAG_REST_DEG + turn * _ease(u, 2.0, 0.0)), 1.0, 1.0)
    return out


_BEAT_ACTORS["d"] = _play_d

PATCH_BELOW = 51.0
BOWL_HALF = m.R + m.STROKE / 2


def _b_circle_share():
    r"""\brief The share of b's centre line that is its circle: the draw fraction at which only
    the bowl shows."""
    lengths = [_piece_length(p) for p in _draw_pieces("b")]
    return lengths[0] / sum(lengths)


def _patch_centre():
    r"""\brief The centre of the rubber patch: PATCH_BELOW under b's settled body centre."""
    cx, cy = _body_centre("b")
    return cx, cy + PATCH_BELOW


def _play_b(t, b):
    r"""\brief The "b" beat: a grenade lobbed from the left lands under b's place at 0.3 of the
    beat and leaves a rubber patch; b's bowl (stem undrawn) falls from above the view box, lands
    on the patch at 0.56, squashes until 0.7 and bounces up into place, swinging past it twice
    until the beat ends and turning to its final angle on the way."""
    d = b.end - b.start
    land, drop = b.start + 0.3 * d - 1e-9, b.start + 0.26 * d
    touch, launch = b.start + 0.56 * d, b.start + 0.7 * d
    cx, cy = _body_centre("b")
    px, py = _patch_centre()
    x0, y0, _, _ = view_box()
    out = {}
    press = 0.0
    if touch <= t < launch:
        press = math.sin(math.pi * (t - touch) / (launch - touch))
    if t < land:
        lob = ((x0 - 16.0, py - 110.0), (px - 150.0, py - 200.0), (px, py))
        x, y, _ = _along(lob, _ease((t - b.start) / (land - b.start), 1.1, 0.9))
        out["grenade"] = Actor("grenade", Pose(x, y), 1.0, 1.0)
    else:
        size = 0.3 + 0.7 * _ease((t - land) / 0.14, 2.4, 0.0)
        out["patch"] = Actor("patch", Pose(px, py + 2.0 * press, 0.0, size,
                                           size * PATCH_FLAT * (1 - 0.4 * press)), 1.0, 1.0)
    if t < drop:
        return out
    rest = py - BOWL_HALF
    if t < touch:
        top = y0 - BOWL_HALF - 9.0
        pose = _centred(cx, top + (rest - top) * ((t - drop) / (touch - drop)) ** 2)
    elif t < launch:
        sy = 1 - 0.38 * press
        pose = _centred(cx, py + 2.0 * press - BOWL_HALF * sy, 0.0, 1 + 0.3 * press, sy)
    else:
        v = (t - launch) / (b.end - launch)
        swing = math.exp(-2.0 * v) * math.cos(2.5 * math.pi * v) * (1 - v)
        pose = _centred(cx, cy + (rest - cy) * swing, final_pose("b").deg * _ease(v))
    out["letter-b"] = Actor("letter-b", pose, 1.0, _b_circle_share())
    return out


_BEAT_ACTORS["b"] = _play_b


def _play_reach(t, b):
    r"""\brief The "reach" beat: b's stem grows out of its bowl towards d's stem, fastest as
    the beat starts and slowing into its full length, while the rubber patch fades."""
    u = (t - b.start) / (b.end - b.start)
    share = _b_circle_share()
    px, py = _patch_centre()
    return {"letter-b": Actor("letter-b", final_pose("b"), 1.0, share + (1 - share) * _ease(u, 2.4)),
            "patch": Actor("patch", Pose(px, py, 0.0, 1.0, PATCH_FLAT), 1.0 - u, 1.0)}


_BEAT_ACTORS["reach"] = _play_reach

WALL_LENGTH = 0.75
WALL_DEPTH = 0.4
WALL_LEAN_DEG = -35.0
WALL_OPACITY = 0.5
WALL_CAPSULE = 0.55
WALL_HEADING_REACH = 0.3


def _wall_pose(fold):
    r"""\brief n1's pose on its wall: fold 0 is the wall seen from afar at a grazing angle
    (smaller along its feet line, foreshortened towards it and leaning along it), fold 1 is
    final_pose("n1"); the middle of the feet line stays put."""
    home = final_pose("n1")
    length = WALL_LENGTH + (1 - WALL_LENGTH) * fold
    middle = _apply(home, (m.R, 0.0))
    upper = _apply(Pose(middle[0], middle[1], home.deg, length), (-m.R, 0.0))
    return Pose(upper[0], upper[1], home.deg, length, WALL_DEPTH + (1 - WALL_DEPTH) * fold,
                WALL_LEAN_DEG * (1 - fold))


def _wall_heading(fraction, pose):
    r"""\brief The capsule's heading at `fraction` of n1's trail on the wall: the trail's
    direction over WALL_HEADING_REACH to either side, so it turns steadily round the letter
    instead of snapping at the corners the lean puts between the legs and the arch."""
    return _trail_heading("n1", fraction, pose, WALL_HEADING_REACH)


def _n1_entry():
    r"""\brief The capsule's way from beyond the left edge of the view box onto the wall's upper
    foot, arriving along the wall."""
    pose = _wall_pose(0.0)
    foot = trail_point("n1", 0.0, pose)
    return ((view_box()[0] - 20.0, foot[1] - 125.0),
            _step(foot, _wall_heading(0.0, pose), -110.0), foot)


def _n1_exit():
    r"""\brief The capsule's way off the wall's lower foot to beyond the left edge of the view
    box."""
    pose = _wall_pose(0.0)
    foot = trail_point("n1", 1.0, pose)
    return (foot, _step(foot, _wall_heading(1.0, pose), 110.0),
            (view_box()[0] - 20.0, foot[1] - 60.0))


def _play_n1(t, b):
    r"""\brief The "n1" beat: a faint panel stands where n1 belongs, seen from afar at a grazing
    angle; the capsule flies in from the left, shrinking with the distance (until 0.24 of the
    beat), rides the panel and draws the bright n1 on it (until 0.6), leaves to the left,
    growing again (until 0.8), and the panel then turns flat into the logo plane, bringing the
    letter to its full size, and fades."""
    d = b.end - b.start
    on, off, gone = b.start + 0.24 * d, b.start + 0.6 * d, b.start + 0.8 * d
    fold = _ease((t - gone) / (b.end - gone))
    pose = _wall_pose(fold)
    out = {"wall-n1": Actor("wall-n1", pose, WALL_OPACITY * (1 - fold)
                            * min(1.0, 0.3 + (t - b.start) / 0.12), 1.0)}
    if t < on:
        share = _ease((t - b.start) / (on - b.start), 1.7, 0.15)
        x, y, heading = _along(_n1_entry(), share)
        size = 1 + (WALL_CAPSULE - 1) * share
        out["capsule"] = Actor("capsule", Pose(x, y, heading, size, size), 1.0, 1.0)
        return out
    if t < off:
        draw = _ease((t - on) / (off - on), 0.9, 0.9)
        x, y = trail_point("n1", draw, pose)
        out["capsule"] = Actor("capsule", Pose(x, y, _wall_heading(draw, pose), WALL_CAPSULE,
                                               WALL_CAPSULE), 1.0, 1.0)
        out["letter-n1"] = Actor("letter-n1", pose, 1.0 if draw > 0.0 else 0.0, draw)
        return out
    share = _ease((t - off) / (gone - off), 0.12, 1.5)
    x, y, heading = _along(_n1_exit(), share)
    size = WALL_CAPSULE + (1 - WALL_CAPSULE) * share
    out["capsule"] = Actor("capsule", Pose(x, y, heading, size, size),
                           1.0 if t < gone else 0.0, 1.0)
    out["letter-n1"] = Actor("letter-n1", pose, 1.0, 1.0)
    return out


_BEAT_ACTORS["n1"] = _play_n1

FLAME_COUNT = 5
FLAME_REACH = 44.0
FLAME_SLIM_BELOW = 2.5


def _play_cap_u(t, b):
    r"""\brief The "U" beat: the capital U lowers from above the view box straight into place,
    decelerating, on a fan of five flames under its bowl; the flames grow out of the bowl over
    the first 0.12 of the beat, flicker, shorten as it slows, and thin and fade away before it
    settles.
    \detail A flame's pose starts two of its sx behind its nozzle end, so its stretched round
    cap begins at the bowl's outer edge and the flame is five sx long. Below an sx of
    FLAME_SLIM_BELOW the flame's sy shrinks with its sx, so a short flame keeps its slender
    shape."""
    u = (t - b.start) / (b.end - b.start)
    home = final_pose("U")
    top = view_box()[1] - m.STROKE / 2 - 6.0
    y = top + (home.y - top) * (1 - (1 - u) ** 2)
    out = {"letter-U": Actor("letter-U", Pose(home.x, y), 1.0, 1.0)}
    burn = _ease(u / 0.12) * (1 - u) ** 0.9
    half = m.CAP_W / 2
    for i in range(FLAME_COUNT):
        k = i - FLAME_COUNT // 2
        deg = 90.0 + 15.0 * k + 3.0 * math.sin(2 * math.pi * 7.0 * t + 2.3 * i)
        flicker = 0.82 + 0.18 * math.sin(2 * math.pi * 11.0 * t + 1.9 * i)
        sx = (FLAME_REACH - 7.0 * abs(k)) * burn * flicker / 5
        if sx < 0.05:
            continue
        nozzle = _step((home.x + half, y - half), 90.0 + 21.0 * k, half + m.STROKE / 2)
        x, y_flame = _step(nozzle, deg, 2 * sx)
        out[f"flame-{i}"] = Actor(
            f"flame-{i}", Pose(x, y_flame, deg, sx, min(1.0, sx / FLAME_SLIM_BELOW)),
            min(1.0, (1 - u) / 0.3), 1.0)
    return out


_BEAT_ACTORS["U"] = _play_cap_u


def _play_shield(t, b):
    r"""\brief The "shield" beat: the edge draws itself round from the top-left corner over the
    first 0.85 of the beat, and the black fill fades in from 0.35 to the end."""
    u = (t - b.start) / (b.end - b.start)
    return {"shield": Actor("shield", Pose(0.0, 0.0), _ease((u - 0.35) / 0.65), _ease(u / 0.85))}


_BEAT_ACTORS["shield"] = _play_shield


def scene(t):
    r"""\brief Every actor at time t, in ACTOR_IDS order (back to front).
    \detail t is clamped to [0, DURATION_S]. Pure: equal t gives equal results. Outside its
    beats every actor rests as _resting describes; the beat running at t (its window is
    [start, end)) places its own actors through its _BEAT_ACTORS entry. The "pulse" beat moves
    no actor: it only changes glow_rgb. Settle times, from which a letter is final, opaque and
    fully drawn: the end of its own beat, and for b the end of "reach"."""
    t = min(max(t, 0.0), DURATION_S)
    actors = _resting(t)
    for b in beats():
        if b.name in _BEAT_ACTORS and b.start <= t < b.end:
            actors.update(_BEAT_ACTORS[b.name](t, b))
    return tuple(actors[i] for i in ACTOR_IDS)


# --- shapes, bounds and frames -----------------------------------------------


class _Shape(NamedTuple):
    r"""\brief An actor's local geometry: centre-line pieces in draw order, stroke width, whether
    only the stroke's outline is drawn (hollow) and the line cap."""
    pieces: list
    stroke: float
    hollow: bool
    cap: str


def _shape(actor_id):
    r"""\brief The local shape of the actor called actor_id.
    \pre actor_id is in ACTOR_IDS and is not "shield"; anything else raises KeyError.
    \detail Letters are their glyph's centre line at make_logo.STROKE; for the capital U this
    is the centre line its bounds are measured on, while frames draw make_logo.cap_u_outline().
    The wall is the square from (-WALL_MARGIN, WALL_MARGIN) to (W + WALL_MARGIN,
    -W - WALL_MARGIN) in n1's letter space. The grapple's widths are in units of its length:
    the pose scales it by the capsule's distance from the arch centre, which is R."""
    if actor_id.startswith("letter-"):
        return _Shape(_draw_pieces(actor_id[len("letter-"):]), m.STROKE, True, "round")
    if actor_id == "wall-n1":
        lo, hi = -WALL_MARGIN, m.W + WALL_MARGIN
        corners = [(lo, -lo), (hi, -lo), (hi, -hi), (lo, -hi), (lo, -lo)]
        return _Shape([("line", a, b) for a, b in zip(corners, corners[1:])], PROP_STROKE, True,
                      "round")
    unit = [("line", (0.0, 0.0), (1.0, 0.0))]
    if actor_id.startswith("flame-"):
        return _Shape(unit, PROP_STROKE, True, "round")
    shapes = {
        "capsule": _Shape([("line", (-CAPSULE_HALF, 0.0), (CAPSULE_HALF, 0.0))], CAPSULE_STROKE,
                          True, "round"),
        "disc-o": _Shape(m.circle_pieces(0.0, 0.0, DISC_R), PROP_STROKE, True, "round"),
        "disc-d": _Shape(m.circle_pieces(0.0, 0.0, DISC_R), PROP_STROKE, True, "round"),
        "grenade": _Shape(m.circle_pieces(0.0, 0.0, GRENADE_R), PROP_STROKE, True, "round"),
        "patch": _Shape(m.circle_pieces(0.0, 0.0, PATCH_R), PROP_STROKE, True, "round"),
        "flash-o": _Shape(m.circle_pieces(0.0, 0.0, m.R), PROP_STROKE, True, "round"),
        "grapple": _Shape(unit + m.circle_pieces(1.0, 0.0, GRAPPLE_ANCHOR_R / m.R),
                          GRAPPLE_STROKE / m.R, False, "butt"),
    }
    return shapes[actor_id]


def _shield_length():
    r"""\brief The length of the shield's edge, walked along make_logo.shield_outline_points()."""
    points = [(x, y) for x, y, _ in m.shield_outline_points()]
    return sum(math.dist(a, b) for a, b in zip(points, points[1:] + points[:1]))


def actor_bounds(actor):
    r"""\brief (xmin, ymin, xmax, ymax) of the actor's drawn stroke after its pose: the drawn
    centre-line samples (at most make_logo.SAMPLE_STEP apart in local space), posed, widened by
    half the stroke width times the pose's largest scale. For an actor with draw 0, the bounds
    of its undrawn centre line.
    \detail The capital U is measured on its centre line (make_logo.glyph_pieces("U")). The
    shield is the extent of its whole outline, whatever its draw."""
    if actor.id == "shield":
        g = m.shield_geometry()
        return g["left"], g["top_left"], g["right"], g["tip"]
    shape = _shape(actor.id)
    shares = _piece_shares(shape.pieces, actor.draw if actor.draw > 0.0 else 1.0)
    points = []
    for piece, share in zip(shape.pieces, shares):
        if share > 0.0:
            points += [_apply(actor.pose, p) for p in m.sample_piece(_piece_part(piece, share))]
    pad = shape.stroke / 2 * max(abs(actor.pose.sx), abs(actor.pose.sy))
    xs = [x for x, _ in points]
    ys = [y for _, y in points]
    return min(xs) - pad, min(ys) - pad, max(xs) + pad, max(ys) + pad


def _stroke_paths(shape, draw, outer):
    r"""\brief The mask paths of a shape at draw fraction `draw`: the full stroke in white
    (outer) or the stroke less its outline in black, dashed by the drawing rule when draw < 1."""
    width = shape.stroke if outer else shape.stroke - 2 * m.OUTLINE
    colour = "#fff" if outer else "#000"
    out = []
    for piece, share in zip(shape.pieces, _piece_shares(shape.pieces, draw)):
        if share <= 0.0:
            continue
        dash = ""
        if draw < 1.0:
            length = _piece_length(piece)
            dash = (f' stroke-dasharray="{m.f(length)} {m.f(length)}" '
                    f'stroke-dashoffset="{m.f(length * (1 - share))}"')
        out.append(f'<path d="{m.piece_d(piece)}" fill="none" stroke="{colour}" '
                   f'stroke-width="{m.f(width)}" stroke-linecap="{shape.cap}"{dash}/>')
    return "".join(out)


def _actor_svg(actor, colour, box):
    r"""\brief One visible actor other than the shield as (defs, body): its mask "f-<id>-m"
    holding one posed group of strokes, and its group "f-<id>" holding the masked glowing rect."""
    defs = ""
    if actor.id == "letter-U":
        clip = "f-letter-U-c"
        defs = f'<clipPath id="{clip}"><path d="{m.cap_u_outline()}"/></clipPath>'
        posed = m.outline_mask_part(pose_transform(actor.pose), clip, m.OUTLINE)
    else:
        shape = _shape(actor.id)
        strokes = _stroke_paths(shape, actor.draw, True)
        if shape.hollow:
            strokes += _stroke_paths(shape, actor.draw, False)
        posed = f'<g transform="{pose_transform(actor.pose)}">{strokes}</g>'
    defs += f'<mask id="f-{actor.id}-m" maskUnits="userSpaceOnUse" {box}>{posed}</mask>'
    body = (f'<g id="f-{actor.id}" opacity="{m.f(actor.opacity)}"><g filter="url(#f-glow)">'
            f'<rect {box} fill="{colour}" mask="url(#f-{actor.id}-m)"/></g></g>')
    return defs, body


def _shield_svg(actor, colour):
    r"""\brief The shield as (defs, body): the black fill at the actor's opacity and, in front of
    it, the glowing edge band dashed to the actor's draw."""
    path = m.shield_path()
    defs = f'<clipPath id="f-shield-c"><path d="{path}"/></clipPath>'
    body = (f'<g id="f-shield" opacity="1"><path d="{path}" fill="{m.SHIELD_FILL}" '
            f'fill-opacity="{m.f(actor.opacity)}"/>')
    if actor.draw > 0.0:
        dash = ""
        if actor.draw < 1.0:
            length = _shield_length()
            dash = (f' stroke-dasharray="{m.f(length)} {m.f(length)}" '
                    f'stroke-dashoffset="{m.f(length * (1 - actor.draw))}"')
        body += (f'<g filter="url(#f-glow)"><path d="{path}" fill="none" stroke="{colour}" '
                 f'stroke-width="{m.f(2 * m.OUTLINE)}" clip-path="url(#f-shield-c)"{dash}/></g>')
    return defs, body + "</g>"


def frame_svg(t, width, height, background=None, glow=None):
    r"""\brief A standalone SVG of the scene at time t.
    \detail Root <svg> has width, height and viewBox = view_box() (numbers with make_logo.f()),
    role="img" and aria-label="unbound"; every id starts with "f-". One glow filter "f-glow" with
    filterUnits="userSpaceOnUse" and the view box as its region; its content is
    make_logo.glow_filter's. background None draws no
    backdrop; a colour adds <rect id="f-bg"> over the whole view box, first in the body.
    Each actor with opacity > 0 has a mask "f-<actor id>-m" holding one
    <g transform="pose_transform(actor.pose)"> with its strokes (dashed by the drawing rule), and a
    group <g id="f-<actor id>" opacity="f(opacity)"> holding the masked rect in glow_rgb(t). The
    shield is the exception: it is drawn while its draw or its opacity is above 0, its group has
    opacity 1, and its black fill path (make_logo.shield_path()) carries the fill opacity behind
    the edge, whose dash follows the drawing rule with the shield's draw. The capital U's mask
    holds make_logo.outline_mask_part() under its pose, clipped by the clip path
    "f-letter-U-c".
    glow None draws every glowing element in glow_rgb(t); a "#rrggbb" string (lowercase, as
    parse_colour returns it) draws them all in that colour instead, at every t. The shield's fill
    stays make_logo.SHIELD_FILL and the background stays `background`."""
    x0, y0, w, h = view_box()
    box = f'x="{m.f(x0)}" y="{m.f(y0)}" width="{m.f(w)}" height="{m.f(h)}"'
    colour = glow if glow is not None else "#%02x%02x%02x" % glow_rgb(t)
    defs = [re.sub(r"<filter[^>]*>", f'<filter id="f-glow" filterUnits="userSpaceOnUse" {box}>',
                   m.glow_filter("f"), count=1)]
    body = []
    if background is not None:
        body.append(f'<rect id="f-bg" {box} fill="{background}"/>')
    for actor in scene(t):
        if actor.id == "shield":
            if actor.draw <= 0.0 and actor.opacity <= 0.0:
                continue
            part = _shield_svg(actor, colour)
        elif actor.opacity > 0.0:
            part = _actor_svg(actor, colour, box)
        else:
            continue
        defs.append(part[0])
        body.append(part[1])
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="{m.f(x0)} {m.f(y0)} {m.f(w)} {m.f(h)}" role="img" aria-label="unbound">'
            f"<defs>{''.join(defs)}</defs>{''.join(body)}</svg>\n")


# --- the animated SVG ----------------------------------------------------------

SMIL_RATE_HZ = 30
SMIL_MAX_BYTES = 300000
SMIL_STEP_S = 1e-8

_SMIL_TOLERANCE = {"translate": 0.05, "rotate": 0.1, "skewX": 0.1, "scale": 0.005,
                   "opacity": 0.004, "fill": 0.004, "dash": 0.05, "glow": 1.0}
_SMIL_TRANSFORMS = ("translate", "rotate", "skewX", "scale")


def _actor_change(a, b):
    r"""\brief How far one actor differs between two scenes, in units of a just visible change:
    the largest of its position difference / 2, angle and skew difference / 5, scale and
    opacity difference / 0.1 and draw difference / 0.05."""
    return max(abs(a.pose.x - b.pose.x) / 2, abs(a.pose.y - b.pose.y) / 2,
               abs(a.pose.deg - b.pose.deg) / 5, abs(a.pose.skew - b.pose.skew) / 5,
               abs(a.pose.sx - b.pose.sx) / 0.1, abs(a.pose.sy - b.pose.sy) / 0.1,
               abs(a.opacity - b.opacity) / 0.1, abs(a.draw - b.draw) / 0.05)


def _jumps_between(lo, hi, before, after, ids):
    r"""\brief The times in (lo, hi] at which one of the actors `ids` jumps: found by halving
    the interval and following each actor into the half that holds at least 0.8 of its change
    (and at least one unit of _actor_change), until the interval is shorter than
    SMIL_STEP_S / 8.
    \detail before and after are the scenes at lo and hi keyed by actor id. A motion that is
    merely fast spreads over both halves and is dropped; a jump stays whole in one half. The
    time reported is the upper end of the last interval, at which the new state holds, so the
    old state still holds SMIL_STEP_S before it."""
    if not ids:
        return []
    if hi - lo < SMIL_STEP_S / 8:
        return [hi]
    mid = (lo + hi) / 2
    middle = {actor.id: actor for actor in scene(mid)}
    left, right = [], []
    for i in ids:
        least = max(1.0, 0.8 * _actor_change(before[i], after[i]))
        if _actor_change(before[i], middle[i]) >= least:
            left.append(i)
        if _actor_change(middle[i], after[i]) >= least:
            right.append(i)
    return (_jumps_between(lo, mid, before, middle, left)
            + _jumps_between(mid, hi, middle, after, right))


@functools.lru_cache(maxsize=None)
def smil_sample_times():
    r"""\brief The times the animated SVG samples scene(): k / SMIL_RATE_HZ up to DURATION_S, every
    beat start and end and every pulse_peaks() time, and round every jump of a visible actor the
    jump's time and the time SMIL_STEP_S before it; sorted, duplicates within 1e-9 removed.
    \detail Starts at 0 and ends at DURATION_S. A jump is a time at which an actor that is
    visible before or after it (opacity above 0, or the shield) changes at once instead of
    moving there: a prop placed on stage as it appears, a letter that pops in, an angle that
    wraps by a full turn. The earlier sample holds the state before the jump and the later one
    the state after it; anim_svg() writes the two at one key time, so the linear tracks step
    there instead of sweeping the actor across the view. A jump sample closer than SMIL_STEP_S
    to another sample is left out (never one of the k / SMIL_RATE_HZ, beat or peak times), so
    any two samples are at least SMIL_STEP_S apart. Raises ValueError when two of the
    k / SMIL_RATE_HZ, beat and peak times lie more than 1e-9 but less than SMIL_STEP_S
    apart."""
    base = [k / SMIL_RATE_HZ for k in range(int(DURATION_S * SMIL_RATE_HZ + 1e-9) + 1)]
    for b in beats():
        base += [b.start, b.end]
    base += [at for _, at in pulse_peaks()]
    kept = []
    for t in sorted(base):
        if not kept or t - kept[-1] > 1e-9:
            kept.append(t)
    for lo, hi in zip(kept, kept[1:]):
        if hi - lo < SMIL_STEP_S - 1e-9:
            raise ValueError(f"animated logo: the sample times {lo!r} and {hi!r} (rate grid, "
                             f"beat or pulse peak) lie less than SMIL_STEP_S apart")
    extra = []
    before = {actor.id: actor for actor in scene(kept[0])}
    for lo, hi in zip(kept, kept[1:]):
        after = {actor.id: actor for actor in scene(hi)}
        ids = [i for i in ACTOR_IDS
               if (i == "shield" or before[i].opacity > 0.0 or after[i].opacity > 0.0)
               and _actor_change(before[i], after[i]) >= 1.0]
        for jump in _jumps_between(lo, hi, before, after, ids):
            extra += [jump - SMIL_STEP_S, jump]
        before = after
    times = []
    spacing = SMIL_STEP_S - 1e-9
    for t, sampled in sorted([(t, True) for t in kept] + [(t, False) for t in extra]):
        if sampled:
            while times and not times[-1][1] and t - times[-1][0] < spacing:
                times.pop()
            times.append((t, True))
        elif t - times[-1][0] >= spacing:
            times.append((t, False))
    return tuple(t for t, _ in times)


def _dash_pieces(actor_id):
    r"""\brief The actor's pieces in its draw order; for "shield" a single line as long as its
    edge, so that the edge is dashed as one piece."""
    if actor_id == "shield":
        return [("line", (0.0, 0.0), (_shield_length(), 0.0))]
    return _shape(actor_id).pieces


def _smil_samples():
    r"""\brief Every track's value at every smil_sample_times() time: (actor id or "*",
    attribute) to a list of values, scalars as 1-tuples."""
    pieces = {actor_id: _dash_pieces(actor_id) for actor_id in ACTOR_IDS}
    samples = {}
    for actor_id in ACTOR_IDS:
        for attribute in ("opacity",) + _SMIL_TRANSFORMS:
            samples[(actor_id, attribute)] = []
        for i in range(len(pieces[actor_id])):
            samples[(actor_id, f"dash{i}")] = []
    samples[("shield", "fill")] = []
    samples[("*", "glow")] = []
    for t in smil_sample_times():
        for actor in scene(t):
            shield = actor.id == "shield"
            pose = actor.pose
            samples[(actor.id, "opacity")].append((1.0 if shield else actor.opacity,))
            samples[(actor.id, "translate")].append((pose.x, pose.y))
            samples[(actor.id, "rotate")].append((pose.deg,))
            samples[(actor.id, "skewX")].append((pose.skew,))
            samples[(actor.id, "scale")].append((pose.sx, pose.sy))
            shares = _piece_shares(pieces[actor.id], actor.draw)
            for i, (piece, share) in enumerate(zip(pieces[actor.id], shares)):
                samples[(actor.id, f"dash{i}")].append((_piece_length(piece) * (1 - share),))
            if shield:
                samples[("shield", "fill")].append((actor.opacity,))
        samples[("*", "glow")].append(tuple(float(c) for c in glow_rgb(t)))
    return samples


def _reduced(times, values, tolerance):
    r"""\brief The indices of the samples kept as keys: the first, the last, and greedily from
    each kept sample the farthest one up to which linear interpolation between the two stays
    within tolerance of every skipped sample (per component); the search from a kept sample
    stops at the first candidate that fails."""
    kept = [0]
    last = len(times) - 1
    while kept[-1] < last:
        i = kept[-1]
        j = i + 1
        while j < last:
            span = times[j + 1] - times[i]
            fits = all(
                abs(a + (b - a) * (times[k] - times[i]) / span - v) <= tolerance
                for k in range(i + 1, j + 1)
                for a, b, v in zip(values[i], values[j + 1], values[k]))
            if not fits:
                break
            j += 1
        kept.append(j)
    return kept


@functools.lru_cache(maxsize=None)
def smil_tracks():
    r"""\brief The animated SVG's keyframes: (actor id or "*", attribute) to (time, value) keys.
    \detail Attributes per actor: "opacity", "translate" (x, y), "rotate", "skewX", "scale" (sx, sy),
    "dash<i>" per piece of its draw order, and for "shield" also "fill"; ("*", "glow") holds (r, g, b).
    Scalar values are floats, the others tuples. A dash value is the piece's dash offset by the
    drawing rule, length * (1 - drawn share), so an undrawn piece holds its length. The shield's
    "opacity" is 1 throughout, its "fill" the shield actor's opacity and its "dash0" the offset of
    its edge, one piece of the edge's length. Keys are a subset of smil_sample_times() containing
    its first and last time; for every sample time, linear interpolation of the keys equals
    scene() (or glow_rgb()) within the attribute's tolerance: positions 0.05, angles 0.1, scale
    0.005, opacity 0.004, dashoffset 0.05, glow 1 per channel."""
    times = smil_sample_times()
    tracks = {}
    for key, values in _smil_samples().items():
        kind = "dash" if key[1].startswith("dash") else key[1]
        keys = []
        for i in _reduced(times, values, _SMIL_TOLERANCE[kind]):
            value = values[i]
            if key[1] == "glow":
                value = tuple(round(c) for c in value)
            elif len(value) == 1:
                value = value[0]
            keys.append((times[i], value))
        tracks[key] = tuple(keys)
    return tracks


def _smil_value(value):
    r"""\brief One key value as SMIL text: a number with make_logo.f(), a pair as "a b", a
    colour (three integers) as "#rrggbb"."""
    if not isinstance(value, tuple):
        return m.f(value)
    if len(value) == 3:
        return "#%02x%02x%02x" % value
    return " ".join(m.f(v) for v in value)


def _smil_element(element_id, keys, tag, attributes):
    r"""\brief The animation element of one track, or "" when its keys hold a single distinct
    value.
    \detail tag is "animate" or "animateTransform" and attributes its attributeName (and type)
    text; the element runs from 0 s for DURATION_S, linear, frozen at its end. Key times are
    written as time / DURATION_S with four decimals, the first as "0" and the last as "1"; a
    key at most 1.5 * SMIL_STEP_S before the next one (the sample before a jump) takes the next
    one's key time, so the value steps there at one instant."""
    if len({value for _, value in keys}) < 2:
        return ""
    stamps = [f"{t / DURATION_S:.4f}" for t, _ in keys]
    stamps[0], stamps[-1] = "0", "1"
    for i in range(len(keys) - 2, -1, -1):
        if keys[i + 1][0] - keys[i][0] <= 1.5 * SMIL_STEP_S:
            stamps[i] = stamps[i + 1]
    return (f'<{tag} id="{element_id}" {attributes} begin="0s" dur="{m.f(DURATION_S)}s" '
            f'fill="freeze" calcMode="linear" keyTimes="{";".join(stamps)}" '
            f'values="{";".join(_smil_value(value) for _, value in keys)}"/>')


def _smil_dashed(actor_id, index, length, suffix, path_open):
    r"""\brief One mask path of a piece with its dash and dash animation: path_open is the
    path's tag without its end, suffix "o" or "i" for the outer or inner stroke.
    \detail A piece that is fully drawn throughout carries no dash. Otherwise it is dashed
    "length 2 * length": the gap is longer than the piece, so the rounding of the written
    numbers never lets a second dash in at the piece's end."""
    keys = smil_tracks()[(actor_id, f"dash{index}")]
    if all(value == 0.0 for _, value in keys):
        return path_open + "/>"
    animate = _smil_element(f"anim-{actor_id}-dash{index}{suffix}", keys, "animate",
                            'attributeName="stroke-dashoffset"')
    return (f'{path_open} stroke-dasharray="{m.f(length)} {m.f(2 * length)}" '
            f'stroke-dashoffset="{m.f(keys[-1][1])}">{animate}</path>')


def _smil_strokes(actor_id):
    r"""\brief The mask content of one actor in its local frame: for the capital U the inner
    band of its outline, for the shield the inner band of its edge (dashed), otherwise every
    piece's outer stroke in white and, for a hollow shape, its inner stroke in black."""
    if actor_id == "letter-U":
        return (f'<path d="{m.cap_u_outline()}" fill="none" stroke="#fff" '
                f'stroke-width="{m.f(2 * m.OUTLINE)}" stroke-linejoin="miter" '
                f'stroke-miterlimit="20" clip-path="url(#anim-letter-U-c)"/>')
    if actor_id == "shield":
        return _smil_dashed(
            "shield", 0, _shield_length(), "o",
            f'<path d="{m.shield_path()}" fill="none" stroke="#fff" '
            f'stroke-width="{m.f(2 * m.OUTLINE)}" clip-path="url(#anim-shield-c)"')
    shape = _shape(actor_id)
    out = []
    for outer in (True, False) if shape.hollow else (True,):
        width = shape.stroke if outer else shape.stroke - 2 * m.OUTLINE
        for i, piece in enumerate(shape.pieces):
            out.append(_smil_dashed(
                actor_id, i, _piece_length(piece), "o" if outer else "i",
                f'<path d="{m.piece_d(piece)}" fill="none" stroke="{"#fff" if outer else "#000"}" '
                f'stroke-width="{m.f(width)}" stroke-linecap="{shape.cap}"'))
    return "".join(out)


def _smil_mask(actor_id, box):
    r"""\brief The actor's mask "anim-<actor>-m": its strokes inside four nested groups,
    outermost first translate, rotate, skewX and scale, each holding its final transform and
    its track's animation."""
    tracks = smil_tracks()
    content = _smil_strokes(actor_id)
    for kind in reversed(_SMIL_TRANSFORMS):
        keys = tracks[(actor_id, kind)]
        animate = _smil_element(f"anim-{actor_id}-{kind}", keys, "animateTransform",
                                f'attributeName="transform" type="{kind}"')
        content = f'<g transform="{kind}({_smil_value(keys[-1][1])})">{animate}{content}</g>'
    return f'<mask id="anim-{actor_id}-m" maskUnits="userSpaceOnUse" {box}>{content}</mask>'


def _smil_body(actor_id, box):
    r"""\brief The actor's group "anim-<actor>": the glowing view-box rect masked by its mask,
    with the opacity and glow animations; the shield's also holds its black fill behind it."""
    tracks = smil_tracks()
    glow = tracks[("*", "glow")]
    opacity = tracks[(actor_id, "opacity")]
    fill = ""
    if actor_id == "shield":
        keys = tracks[("shield", "fill")]
        fill = (f'<path d="{m.shield_path()}" fill="{m.SHIELD_FILL}" '
                f'opacity="{m.f(keys[-1][1])}">'
                + _smil_element("anim-shield-fill", keys, "animate", 'attributeName="opacity"')
                + "</path>")
    return (f'<g id="anim-{actor_id}" opacity="{m.f(opacity[-1][1])}">'
            + _smil_element(f"anim-{actor_id}-opacity", opacity, "animate",
                            'attributeName="opacity"')
            + fill
            + f'<g filter="url(#anim-glow)"><rect {box} fill="{_smil_value(glow[-1][1])}" '
            f'mask="url(#anim-{actor_id}-m)">'
            + _smil_element(f"anim-{actor_id}-glow", glow, "animate", 'attributeName="fill"')
            + "</rect></g></g>")


@functools.lru_cache(maxsize=None)
# ISSUE 26-12-01-15 Configure page logo animation may stutter from its glow filter
def anim_svg():
    r"""\brief The animated shield mark as one SVG document (SMIL), DURATION_S long, frozen at its end.
    \detail Root: viewBox = view_box(), role="img", aria-label="unbound", data-duration-s =
    f(DURATION_S); every id starts with "anim-"; every <filter> has filterUnits="userSpaceOnUse".
    <defs> holds the glow filter "anim-glow" (make_logo.glow_filter's content over the view box),
    the clip paths "anim-letter-U-c" and "anim-shield-c", and per actor a mask "anim-<actor>-m"
    holding four nested groups, outermost first translate, rotate, skewX and scale, round the
    actor's strokes; the body holds per actor in ACTOR_IDS order <g id="anim-<actor>"> with the
    view-box rect in the glow colour, filtered and masked. The shield's mask holds its edge, and
    its group its black fill path, whose opacity follows the "fill" track, behind the edge.
    A track of smil_tracks() with more than one distinct value is one element with id
    "anim-<actor>-<attribute>" ("anim-<actor>-glow" per actor for ("*", "glow"); "anim-<actor>-dash<i>o"
    and "...i" for the outer and inner stroke), begin="0s", dur="<f(DURATION_S)>s", fill="freeze",
    calcMode="linear", keyTimes = key time / DURATION_S with four decimals (first "0", last "1",
    never decreasing) and values written with make_logo.f() (pairs "a b", colours "#rrggbb"),
    as many values as keyTimes; a single-valued track has no element. The two keys round a jump
    (see smil_sample_times()) share the later one's keyTime, so at every time, also at the jump,
    each actor is wholly in its state before or after it; other keys closer than a keyTimes step
    may share a keyTime too. The capital U is drawn as
    its outline, so its dash tracks have no element; a piece that is not hollow has no inner
    stroke and no "...i" element. A dashed piece carries stroke-dasharray="length 2 * length".
    Static attributes hold the values at DURATION_S, so a viewer without SMIL shows the settled
    mark. At most SMIL_MAX_BYTES (300000) bytes; a longer document raises ValueError."""
    x0, y0, w, h = view_box()
    box = f'x="{m.f(x0)}" y="{m.f(y0)}" width="{m.f(w)}" height="{m.f(h)}"'
    defs = [re.sub(r"<filter[^>]*>",
                   f'<filter id="anim-glow" filterUnits="userSpaceOnUse" {box}>',
                   m.glow_filter("anim"), count=1),
            f'<clipPath id="anim-letter-U-c"><path d="{m.cap_u_outline()}"/></clipPath>',
            f'<clipPath id="anim-shield-c"><path d="{m.shield_path()}"/></clipPath>']
    defs += [_smil_mask(actor_id, box) for actor_id in ACTOR_IDS]
    body = [_smil_body(actor_id, box) for actor_id in ACTOR_IDS]
    text = (f'<svg xmlns="http://www.w3.org/2000/svg" '
            f'viewBox="{m.f(x0)} {m.f(y0)} {m.f(w)} {m.f(h)}" role="img" aria-label="unbound" '
            f'data-duration-s="{m.f(DURATION_S)}"><defs>{"".join(defs)}</defs>{"".join(body)}</svg>')
    if len(text.encode()) > SMIL_MAX_BYTES:
        raise ValueError(f"animated logo: {len(text.encode())} bytes exceed {SMIL_MAX_BYTES}")
    return text
