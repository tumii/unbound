#!/usr/bin/env python3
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
patch a circle of radius 14 posed flat; the flash ring a circle of radius R; the grapple and
the flames are the segment (0, 0)-(1, 0) stretched by the pose's sx. A flame's round caps
stretch with it, so a flame posed with sx = k covers x from -2k to 3k along its axis.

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
GRAPPLE_STROKE = 1.6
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

# The beat whose start reveals each letter, and the beat whose end settles it.
_LETTER_BEATS = (("o", "o", "o"), ("u", "u", "u"), ("n2", "n2", "n2"), ("d", "d", "d"),
                 ("b", "b", "reach"), ("n1", "n1", "n1"), ("U", "U", "U"))


def _offstage():
    r"""\brief The pose of a prop that is not in play: outside the view box."""
    x0, y0, _, _ = view_box()
    return Pose(x0 - 100.0, y0 - 100.0)


def _resting(t):
    r"""\brief Every actor outside its own beats at time t, keyed by id.
    \detail A letter is hidden (final pose, opacity 0, draw 0) before its settle time and final,
    opaque and fully drawn from it; the shield is undrawn before the end of the "shield" beat and
    complete from it; every prop is hidden outside the view box with draw 1."""
    actors = {i: Actor(i, _offstage(), 0.0, 1.0) for i in ACTOR_IDS}
    for name, _, settles in _LETTER_BEATS:
        done = 1.0 if t >= beat(settles).end else 0.0
        actors[f"letter-{name}"] = Actor(f"letter-{name}", final_pose(name), done, done)
    done = 1.0 if t >= beat("shield").end else 0.0
    actors["shield"] = Actor("shield", Pose(0.0, 0.0), done, done)
    return actors


# Each beat's actors while it runs: beat name -> function (t, beat) -> {id: Actor}.
_BEAT_ACTORS = {}


def scene(t):
    r"""\brief Every actor at time t, in ACTOR_IDS order (back to front).
    \detail t is clamped to [0, DURATION_S]. Pure: equal t gives equal results. A beat that has
    no entry in _BEAT_ACTORS shows its letter (or the shield) settled from time 0."""
    t = min(max(t, 0.0), DURATION_S)
    actors = _resting(t)
    for b in beats():
        play = _BEAT_ACTORS.get(b.name)
        if play is None:
            for name, _, settles in _LETTER_BEATS:
                if settles == b.name:
                    actors[f"letter-{name}"] = Actor(f"letter-{name}", final_pose(name), 1.0, 1.0)
            if b.name == "shield":
                actors["shield"] = Actor("shield", Pose(0.0, 0.0), 1.0, 1.0)
        elif b.start <= t < b.end:
            actors.update(play(t, b))
    return tuple(actors[i] for i in ACTOR_IDS)
