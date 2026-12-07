# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for logo_anim.py and make_logo_anim.py, written from their module and function
docstrings."""

import contextlib
import io
import math
import os
import pathlib
import re
import shutil
import struct
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import logo_anim as a  # noqa: E402
import make_logo as m  # noqa: E402
import make_logo_anim as cli  # noqa: E402

SVG = "{http://www.w3.org/2000/svg}"
STEP = 0.01
POS = 0.5
BEAT_NAMES = ("o", "u", "n2", "d", "b", "reach", "n1", "U", "shield", "pulse")
SETTLE_ORDER = ("o", "u", "n2", "d", "b", "n1", "U")
TF_RE = re.compile(r"translate\(\s*(-?[\d.]+)\s+(-?[\d.]+)\s*\)\s*rotate\(\s*(-?[\d.]+)\s*\)")


def dist(p, q):
    return math.hypot(p[0] - q[0], p[1] - q[1])


def times(start, end, inclusive=False):
    """Every 10 ms from start, below end (or up to end when inclusive)."""
    n = int(round((end - start) / STEP))
    out = [start + k * STEP for k in range(n)]
    if inclusive:
        out.append(end)
    return out


def actors(t):
    return {x.id: x for x in a.scene(t)}


def apply_pose(pose, point):
    """Pose docstring: scale, skewX, rotate, translate."""
    x, y = point[0] * pose.sx, point[1] * pose.sy
    x += math.tan(math.radians(pose.skew)) * y
    c, s = math.cos(math.radians(pose.deg)), math.sin(math.radians(pose.deg))
    return (pose.x + c * x - s * y, pose.y + s * x + c * y)


def layout():
    return dict(zip(m.LETTER_NAMES, m.shield_layout()))


def body_centre(pose):
    return apply_pose(pose, (m.R, -m.R))


def box_rect():
    x0, y0, w, h = a.view_box()
    return x0, y0, x0 + w, y0 + h


def outside(bounds):
    x0, y0, x1, y1 = box_rect()
    return bounds[2] < x0 or bounds[0] > x1 or bounds[3] < y0 or bounds[1] > y1


def inside_box(bounds):
    x0, y0, x1, y1 = box_rect()
    return bounds[0] >= x0 and bounds[1] >= y0 and bounds[2] <= x1 and bounds[3] <= y1


def angle_diff(d1, d0):
    return (d1 - d0 + 180.0) % 360.0 - 180.0


def piece_start(p):
    if p[0] == "line":
        return p[1]
    (cx, cy), r, a0 = p[1], p[2], p[3]
    return (cx + r * math.cos(a0), cy + r * math.sin(a0))


def piece_end(p):
    if p[0] == "line":
        return p[2]
    (cx, cy), r, a1 = p[1], p[2], p[4]
    return (cx + r * math.cos(a1), cy + r * math.sin(a1))


def placed(name, local):
    return m.apply_transform([local], layout()[name][1])[0]


def palette_text():
    return a.PALETTE_HEADER.read_text()


def hex_rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def png_alpha_at(path, px, py):
    """Alpha of one pixel of an 8-bit RGBA or RGB PNG (RGB counts as opaque)."""
    data = path.read_bytes()
    pos, idat, w = 8, b"", 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and ctype in (2, 6)
            bpp = 4 if ctype == 6 else 3
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = w * bpp
    prev = bytearray(stride)
    for row in range(py + 1):
        ft = raw[row * (stride + 1)]
        line = bytearray(raw[row * (stride + 1) + 1:(row + 1) * (stride + 1)])
        for i in range(stride):
            left = line[i - bpp] if i >= bpp else 0
            up = prev[i]
            ul = prev[i - bpp] if i >= bpp else 0
            if ft == 1:
                line[i] = (line[i] + left) & 255
            elif ft == 2:
                line[i] = (line[i] + up) & 255
            elif ft == 3:
                line[i] = (line[i] + (left + up) // 2) & 255
            elif ft == 4:
                pa, pb, pc = abs(up - ul), abs(left - ul), abs(left + up - 2 * ul)
                pr = left if pa <= pb and pa <= pc else (up if pb <= pc else ul)
                line[i] = (line[i] + pr) & 255
        prev = line
    return prev[px * bpp + 3] if bpp == 4 else 255


class Beats(unittest.TestCase):
    def test_ten_names_in_order(self):
        self.assertEqual(tuple(b.name for b in a.beats()), BEAT_NAMES)

    def test_span_zero_to_duration(self):
        bs = a.beats()
        self.assertEqual(bs[0].start, 0)
        self.assertAlmostEqual(bs[-1].end, a.DURATION_S, places=9)

    def test_contiguous_and_positive(self):
        bs = a.beats()
        for prev, cur in zip(bs, bs[1:]):
            self.assertAlmostEqual(cur.start, prev.end, places=9)
        for b in bs:
            self.assertGreater(b.end, b.start)

    def test_beat_matches_beats(self):
        for b in a.beats():
            self.assertEqual(a.beat(b.name), b)

    def test_beat_unknown_raises(self):
        with self.assertRaises(KeyError):
            a.beat("intro")


class ViewBox(unittest.TestCase):
    def test_aspect_16_9(self):
        _, _, w, h = a.view_box()
        self.assertAlmostEqual(w / h, 16 / 9, places=9)

    def test_static_mark_inside_and_centred(self):
        root = ET.fromstring(m.svg(False))
        sx, sy, sw, sh = (float(v) for v in root.get("viewBox").split())
        x0, y0, w, h = a.view_box()
        self.assertTrue(x0 <= sx and y0 <= sy and sx + sw <= x0 + w and sy + sh <= y0 + h)
        self.assertAlmostEqual(sx + sw / 2, x0 + w / 2, delta=0.01)
        self.assertAlmostEqual(sy + sh / 2, y0 + h / 2, delta=0.01)

    def test_shield_takes_mark_share(self):
        g = m.shield_geometry()
        _, _, _, h = a.view_box()
        self.assertAlmostEqual(g["tip"] - g["top_left"] + 20, a.MARK_SHARE * h, delta=0.01)


class FinalPose(unittest.TestCase):
    def test_matches_shield_layout(self):
        for name, (_, tf) in layout().items():
            pose = a.final_pose(name)
            x, y = m.apply_transform([(0.0, 0.0)], tf)[0]
            deg = float(TF_RE.fullmatch(tf.strip()).group(3))
            self.assertAlmostEqual(pose.x, x, delta=1e-6, msg=name)
            self.assertAlmostEqual(pose.y, y, delta=1e-6, msg=name)
            self.assertAlmostEqual(angle_diff(pose.deg, deg), 0.0, delta=0.5, msg=name)
            self.assertEqual((pose.sx, pose.sy, pose.skew), (1, 1, 0), msg=name)

    def test_unknown_raises(self):
        with self.assertRaises(KeyError):
            a.final_pose("x")


class PoseTransform(unittest.TestCase):
    def test_text_format_mixed_signs(self):
        p = a.Pose(12.345, -6.5, -30.25, 1.5, -0.75, 12.0)
        f = m.f
        self.assertEqual(a.pose_transform(p),
                         f"translate({f(12.345)} {f(-6.5)}) rotate({f(-30.25)}) "
                         f"skewX({f(12.0)}) scale({f(1.5)} {f(-0.75)})")


class TrailPoint(unittest.TestCase):
    def ends(self, name):
        pieces = m.glyph_pieces(name[0])
        if name == "n2":
            return placed(name, piece_end(pieces[-1])), placed(name, piece_start(pieces[0]))
        return placed(name, piece_start(pieces[0])), placed(name, piece_end(pieces[-1]))

    def test_start_and_end_points(self):
        for name in ("u", "n2", "n1", "b"):
            start, end = self.ends(name)
            self.assertLess(dist(a.trail_point(name, 0), start), POS, msg=name)
            self.assertLess(dist(a.trail_point(name, 1), end), POS, msg=name)

    def test_documented_start_points(self):
        self.assertLess(dist(a.trail_point("n2", 0), (173, 143.1)), POS)
        self.assertLess(dist(a.trail_point("u", 0), (123.5, 211)), POS)

    def test_clamps(self):
        for name in ("u", "n2", "n1", "b"):
            self.assertEqual(a.trail_point(name, -0.5), a.trail_point(name, 0))
            self.assertEqual(a.trail_point(name, 1.5), a.trail_point(name, 1))

    def test_midpoint_on_centre_line(self):
        for name in ("u", "n2", "n1", "b"):
            letter, tf = layout()[name]
            pts = m.glyph_points(letter, tf)
            p = a.trail_point(name, 0.5)
            self.assertLess(min(dist(p, q) for q in pts), POS, msg=name)

    def test_passed_pose_maps_same_local_point(self):
        pose = a.Pose(10, 20, 33, 1.2, 0.7, 15)
        for name in ("u", "n2", "n1", "b"):
            final = a.final_pose(name)
            for fr in (0.0, 0.3, 0.8):
                g = a.trail_point(name, fr)
                # invert the final pose (rotate + translate only) to letter space
                c, s = math.cos(math.radians(final.deg)), math.sin(math.radians(final.deg))
                dx, dy = g[0] - final.x, g[1] - final.y
                local = (c * dx + s * dy, -s * dx + c * dy)
                self.assertLess(dist(a.trail_point(name, fr, pose), apply_pose(pose, local)),
                                1e-6)

    def test_other_letters_raise(self):
        for name in ("o", "U"):
            with self.assertRaises(KeyError):
                a.trail_point(name, 0.5)


class SceneStructure(unittest.TestCase):
    def test_ids_at_every_t(self):
        for t in times(0, a.DURATION_S, True):
            self.assertEqual(tuple(x.id for x in a.scene(t)), a.ACTOR_IDS)

    def test_clamped(self):
        self.assertEqual(a.scene(-1.0), a.scene(0.0))
        self.assertEqual(a.scene(a.DURATION_S + 2), a.scene(a.DURATION_S))

    def test_pure(self):
        for t in (0.3, 2.7, 6.9, 10.1):
            self.assertEqual(a.scene(t), a.scene(t))

    def test_ranges(self):
        for t in times(0, a.DURATION_S, True):
            for x in a.scene(t):
                self.assertTrue(0 <= x.opacity <= 1 and 0 <= x.draw <= 1, (t, x))


def settle(name):
    return a.beat("reach").end if name == "b" else a.beat(name).end


class SceneLetters(unittest.TestCase):
    def test_hidden_before_own_beat(self):
        for name in SETTLE_ORDER:
            for t in times(0, a.beat(name).start):
                self.assertEqual(actors(t)["letter-" + name].opacity, 0, (name, t))

    def test_final_from_settle(self):
        for name in SETTLE_ORDER:
            for t in times(settle(name), a.DURATION_S, True):
                x = actors(t)["letter-" + name]
                self.assertEqual((x.pose, x.opacity, x.draw), (a.final_pose(name), 1, 1),
                                 (name, t))

    def test_settle_order(self):
        s = [settle(n) for n in SETTLE_ORDER]
        self.assertEqual(s, sorted(set(s)))


class BeatO(unittest.TestCase):
    def setUp(self):
        self.b = a.beat("o")
        self.s, self.d = self.b.start, self.b.end - self.b.start
        self.hit = self.s + 0.4 * self.d
        self.centre = body_centre(a.final_pose("o"))

    def test_disc_enters_from_left_hits_centre_and_goes(self):
        x0 = box_rect()[0]
        self.assertLess(a.actor_bounds(actors(self.s)["disc-o"])[2], x0)
        disc = actors(self.hit)["disc-o"]
        self.assertLess(dist((disc.pose.x, disc.pose.y), self.centre), POS)
        for t in times(self.hit + 0.05 + STEP, a.DURATION_S, True):
            self.assertEqual(actors(t)["disc-o"].opacity, 0, t)

    def test_letter_grows_from_centre(self):
        biggest = 0.0
        for t in times(self.s, self.b.end):
            x = actors(t)["letter-o"]
            if t < self.hit - 1e-9:
                self.assertEqual(x.opacity, 0, t)
            elif x.opacity > 0:
                self.assertLess(dist(body_centre(x.pose), self.centre), POS, t)
                self.assertAlmostEqual(x.pose.sx, x.pose.sy, places=6)
                biggest = max(biggest, x.pose.sx)
        self.assertGreaterEqual(biggest, 1.3)

    def test_flash_in_window_and_centred(self):
        for t in times(0, a.DURATION_S, True):
            x = actors(t)["flash-o"]
            if x.opacity > 0:
                self.assertTrue(self.hit - 1e-9 <= t <= self.b.end + 1e-9, t)
                self.assertLess(dist((x.pose.x, x.pose.y), self.centre), POS, t)


def check_tracking(test, letter, ts, pose_of=None):
    """letter's draw non-decreasing from 0 to 1 over ts, the capsule on the trail head."""
    prev = -1.0
    draws = []
    for t in ts:
        sc = actors(t)
        x = sc["letter-" + letter]
        test.assertGreaterEqual(x.draw, prev - 1e-9, t)
        prev = x.draw
        draws.append(x.draw)
        if 0 < x.draw < 1:
            pose = x.pose if pose_of else None
            cap = sc["capsule"].pose
            test.assertLess(dist((cap.x, cap.y), a.trail_point(letter, x.draw, pose)), 1.0, t)
    test.assertEqual(draws[0], 0)
    test.assertEqual(draws[-1], 1)


class BeatU(unittest.TestCase):
    def test_capsule_offstage_at_start(self):
        self.assertTrue(outside(a.actor_bounds(actors(a.beat("u").start)["capsule"])))

    def test_trail(self):
        b = a.beat("u")
        check_tracking(self, "u", times(b.start, b.end, True))


class BeatN2(unittest.TestCase):
    def test_capsule_continuous_from_u(self):
        prev = None
        for t in times(a.beat("u").start + 0.1, a.beat("n2").end):
            p = actors(t)["capsule"].pose
            if prev is not None:
                self.assertLessEqual(dist((p.x, p.y), prev), 15, t)
            prev = (p.x, p.y)

    def test_trail(self):
        b = a.beat("n2")
        check_tracking(self, "n2", times(b.start, b.end, True))

    def test_grapple_on_arch(self):
        b = a.beat("n2")
        lo, hi = 15 / 77.12, 62.12 / 77.12
        arc = next(p for p in m.glyph_pieces("n") if p[0] == "arc")
        arch_centre = placed("n2", arc[1])
        seen = False
        for t in times(0, a.DURATION_S, True):
            sc = actors(t)
            g = sc["grapple"]
            if g.opacity > 0:
                seen = True
                self.assertTrue(b.start <= t < b.end, t)
                dr = sc["letter-n2"].draw
                self.assertTrue(lo - 0.005 <= dr <= hi + 0.005, (t, dr))
                cap = sc["capsule"].pose
                self.assertLess(dist((g.pose.x, g.pose.y), (cap.x, cap.y)), POS, t)
                self.assertLess(dist(apply_pose(g.pose, (1, 0)), arch_centre), POS, t)
        self.assertTrue(seen)

    def test_capsule_gone_at_end(self):
        self.assertTrue(outside(a.actor_bounds(actors(a.beat("n2").end)["capsule"])))


class BeatD(unittest.TestCase):
    def setUp(self):
        self.b = a.beat("d")
        self.s, self.d = self.b.start, self.b.end - self.b.start
        self.hit = self.s + 0.3 * self.d

    def test_flag_at_rest(self):
        right = m.shield_geometry()["right"]
        first = actors(self.s)["letter-d"]
        for t in times(self.s, self.hit):
            x = actors(t)["letter-d"]
            self.assertGreater(x.opacity, 0, t)
            self.assertEqual(x.pose, first.pose, t)
            bounds = a.actor_bounds(x)
            self.assertTrue(inside_box(bounds), t)
            self.assertGreater(bounds[0], right + 20, t)

    def test_disc_hits_body_centre(self):
        self.assertTrue(outside(a.actor_bounds(actors(self.s)["disc-d"])))
        sc = actors(self.hit)
        disc = sc["disc-d"].pose
        self.assertLess(dist((disc.x, disc.y), body_centre(sc["letter-d"].pose)), POS)

    def test_tumbles_full_turn(self):
        ts = times(self.hit, self.b.end, True)
        degs = [actors(t)["letter-d"].pose.deg for t in ts]
        total = sum(angle_diff(d1, d0) for d0, d1 in zip(degs, degs[1:]))
        self.assertGreaterEqual(abs(total), 360)


class BeatB(unittest.TestCase):
    def setUp(self):
        self.b = a.beat("b")
        self.s, self.d = self.b.start, self.b.end - self.b.start
        self.share = 94.25 / 131.75

    def test_grenade_offstage_at_start(self):
        self.assertTrue(outside(a.actor_bounds(actors(self.s)["grenade"])))

    def test_patch_window(self):
        for t in times(self.s + 0.3 * self.d, self.b.end):
            self.assertGreater(actors(t)["patch"].opacity, 0, t)
        self.assertEqual(actors(a.beat("reach").end)["patch"].opacity, 0)

    def test_bowl_drops_from_above_with_circle_drawn(self):
        first = None
        for t in times(self.s, self.b.end):
            x = actors(t)["letter-b"]
            if x.opacity > 0:
                if first is None:
                    first = t
                    self.assertLess(a.actor_bounds(x)[3], box_rect()[1])
                self.assertAlmostEqual(x.draw, self.share, delta=0.001)
        self.assertIsNotNone(first)


class BeatReach(unittest.TestCase):
    def test_stem_grows_towards_d(self):
        b = a.beat("reach")
        d_tip = placed("d", piece_end(m.glyph_pieces("d")[-1]))
        ts = times(b.start, b.end, True)
        draws = []
        gaps = []
        for t in ts:
            x = actors(t)["letter-b"]
            self.assertEqual(x.pose, a.final_pose("b"), t)
            draws.append(x.draw)
            gaps.append(dist(a.trail_point("b", x.draw), d_tip))
        self.assertAlmostEqual(draws[0], 94.25 / 131.75, delta=0.001)
        self.assertEqual(draws[-1], 1)
        for d0, d1 in zip(draws, draws[1:]):
            self.assertGreaterEqual(d1, d0 - 1e-9)
        self.assertGreaterEqual(min(gaps), gaps[-1] - 1e-6)


class BeatN1(unittest.TestCase):
    def setUp(self):
        self.b = a.beat("n1")

    def test_wall(self):
        w = actors(self.b.start)["wall-n1"]
        self.assertGreater(w.opacity, 0)
        self.assertLessEqual(w.pose.sy, 0.4)
        self.assertNotEqual(w.pose.skew, 0)
        self.assertEqual(actors(self.b.end)["wall-n1"].opacity, 0)

    def test_letter_on_wall(self):
        for t in times(self.b.start, self.b.end):
            sc = actors(t)
            if sc["wall-n1"].opacity > 0 and sc["letter-n1"].opacity > 0:
                self.assertEqual(sc["letter-n1"].pose, sc["wall-n1"].pose, t)

    def test_trail(self):
        check_tracking(self, "n1", times(self.b.start, self.b.end, True), pose_of=True)

    def test_capsule_offstage_at_ends(self):
        for t in (self.b.start, self.b.end):
            self.assertTrue(outside(a.actor_bounds(actors(t)["capsule"])), t)


class BeatCapU(unittest.TestCase):
    def setUp(self):
        self.b = a.beat("U")
        self.s, self.e = self.b.start, self.b.end
        self.d = self.e - self.s

    def test_enters_from_above(self):
        self.assertLess(a.actor_bounds(actors(self.s)["letter-U"])[3], box_rect()[1])

    def test_straight_decelerating_descent(self):
        final = a.final_pose("U")
        ys = []
        for t in times(self.s, self.e, True):
            p = actors(t)["letter-U"].pose
            self.assertAlmostEqual(p.x, final.x, delta=POS)
            ys.append(p.y)
        for y0, y1 in zip(ys, ys[1:]):
            self.assertGreaterEqual(y1, y0 - 1e-9)
        y = lambda t: actors(t)["letter-U"].pose.y  # noqa: E731
        self.assertGreater(y(self.s + self.d / 4) - y(self.s), y(self.e) - y(self.e - self.d / 4))

    def test_flames(self):
        ids = [f"flame-{k}" for k in range(5)]
        for t in times(0, a.DURATION_S, True):
            sc = actors(t)
            degs = []
            for i in ids:
                x = sc[i]
                if x.opacity > 0:
                    self.assertTrue(self.s <= t < self.e, (i, t))
                    self.assertLessEqual(abs(angle_diff(x.pose.deg, 90)), 40, (i, t))
                    degs.append(round(x.pose.deg, 6))
            self.assertEqual(len(degs), len(set(degs)), t)
        for i in ids:
            self.assertEqual(actors(self.e)[i].opacity, 0)


class BeatShield(unittest.TestCase):
    def test_draws_and_fills(self):
        b = a.beat("shield")
        for t in times(0, b.start):
            x = actors(t)["shield"]
            self.assertEqual((x.draw, x.opacity), (0, 0), t)
        prev = (0.0, 0.0)
        for t in times(b.start, b.end):
            x = actors(t)["shield"]
            self.assertGreaterEqual(x.draw, prev[0] - 1e-9, t)
            self.assertGreaterEqual(x.opacity, prev[1] - 1e-9, t)
            prev = (x.draw, x.opacity)
        for t in times(b.end, a.DURATION_S, True):
            x = actors(t)["shield"]
            self.assertEqual((x.draw, x.opacity), (1, 1), t)

    def test_props_gone_from_shield(self):
        for t in times(a.beat("shield").start, a.DURATION_S, True):
            for x in a.scene(t):
                if x.id != "shield" and not x.id.startswith("letter-"):
                    self.assertEqual(x.opacity, 0, (x.id, t))


class Glow(unittest.TestCase):
    def setUp(self):
        self.pulse = a.beat("pulse")
        self.glow = hex_rgb(m.GLOW)
        self.pal = a.faction_effect_rgb(palette_text())

    def test_glow_outside_pulse(self):
        for t in (0.0, self.pulse.start, self.pulse.end, a.DURATION_S, a.DURATION_S + 1):
            self.assertEqual(tuple(a.glow_rgb(t)), self.glow, t)

    def test_peaks_are_faction_colours(self):
        for faction, t in a.pulse_peaks():
            self.assertEqual(tuple(a.glow_rgb(t)), tuple(self.pal[faction]))

    def test_midway_is_mean(self):
        keys = ([(self.pulse.start, self.glow)]
                + [(t, tuple(self.pal[f])) for f, t in a.pulse_peaks()]
                + [(self.pulse.end, self.glow)])
        for (t0, c0), (t1, c1) in zip(keys, keys[1:]):
            mid = a.glow_rgb((t0 + t1) / 2)
            for ch in range(3):
                self.assertLessEqual(abs(mid[ch] - (c0[ch] + c1[ch]) / 2), 1)

    def test_pulse_peaks(self):
        peaks = a.pulse_peaks()
        self.assertEqual(tuple(f for f, _ in peaks), a.FACTION_ORDER)
        ts = [t for _, t in peaks]
        self.assertEqual(ts, sorted(set(ts)))
        for t in ts:
            self.assertTrue(self.pulse.start < t < self.pulse.end)


class FactionEffect(unittest.TestCase):
    def test_real_header(self):
        pal = a.faction_effect_rgb(palette_text())
        self.assertEqual(set(pal), {"MERC", "CORE", "DEEP"})
        cols = [tuple(c) for c in pal.values()]
        self.assertEqual(len(set(cols)), 3)
        self.assertNotIn(hex_rgb(m.GLOW), cols)

    def test_reformatted(self):
        text = palette_text()
        spread = re.sub(r"Color\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}",
                        r"Color{\n    \1,\n    \2,\n  \3 ,\n\4\n}", text)
        spread = spread.replace("k_merc_colors{", "k_merc_colors{\n\n")
        self.assertNotEqual(spread, text)
        self.assertEqual(a.faction_effect_rgb(spread), a.faction_effect_rgb(text))

    def test_missing_case_raises(self):
        text = palette_text().replace("case 2:", "")
        with self.assertRaises(ValueError):
            a.faction_effect_rgb(text)


class FactionColours(unittest.TestCase):
    def test_real_header_has_exactly_the_palette_roles(self):
        cols = a.faction_colours(palette_text())
        self.assertEqual(set(cols), set(a.PALETTE_ROLES))
        for role, rgb in cols.items():
            self.assertIsInstance(rgb, tuple, role)
            self.assertEqual(len(rgb), 3, role)
            for v in rgb:
                self.assertIsInstance(v, int, role)
                self.assertTrue(0 <= v <= 255, role)

    def test_effect_matches_faction_effect_rgb_and_player_differs(self):
        text = palette_text()
        cols, eff = a.faction_colours(text), a.faction_effect_rgb(text)
        for faction in ("MERC", "CORE", "DEEP"):
            key = faction.lower()
            self.assertEqual(cols[f"{key}.effect"], tuple(eff[faction]), faction)
            self.assertNotEqual(cols[f"{key}.player"], cols[f"{key}.effect"], faction)

    def test_reformatted(self):
        text = palette_text()
        spread = re.sub(r"Color\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}",
                        r"Color{\n    \1,\n    \2,\n  \3 ,\n\4\n}", text)
        spread = spread.replace("k_merc_colors{", "k_merc_colors{\n\n")
        self.assertNotEqual(spread, text)
        self.assertEqual(a.faction_colours(spread), a.faction_colours(text))

    def test_missing_deep_block_raises(self):
        text = palette_text().replace("case 2:", "")
        with self.assertRaises(ValueError) as caught:
            a.faction_colours(text)
        self.assertEqual(str(caught.exception), "team palette: no block for DEEP")

    def test_block_with_two_colours_raises_no_player_colour(self):
        three = "Color{1, 2, 3, 255}, Color{4, 5, 6, 255}, Color{7, 8, 9, 255}"
        text = (f"case 1: {{ {three} }}\ncase 2: {{ {three} }}\n"
                "k_merc_colors{ Color{1, 1, 1, 255}, Color{2, 2, 2, 255} };")
        with self.assertRaises(ValueError) as caught:
            a.faction_colours(text)
        self.assertEqual(str(caught.exception), "team palette: no player colour for MERC")


class ActorBounds(unittest.TestCase):
    def test_final_letter_is_glyph_extent_plus_half_stroke(self):
        for name, (letter, tf) in layout().items():
            pts = m.glyph_points(letter, tf)
            want = (min(p[0] for p in pts) - m.STROKE / 2, min(p[1] for p in pts) - m.STROKE / 2,
                    max(p[0] for p in pts) + m.STROKE / 2, max(p[1] for p in pts) + m.STROKE / 2)
            got = a.actor_bounds(a.Actor("letter-" + name, a.final_pose(name), 1.0, 1.0))
            for g, w in zip(got, want):
                self.assertAlmostEqual(g, w, delta=0.6, msg=name)


def parse(t, bg=None, w=640, h=360):
    return ET.fromstring(a.frame_svg(t, w, h, bg))


def mask_g(root, actor_id):
    mask = next(e for e in root.iter(SVG + "mask") if e.get("id") == f"f-{actor_id}-m")
    return next(g for g in mask.iter(SVG + "g") if g.get("transform") is not None), mask


class FrameSvg(unittest.TestCase):
    def test_root(self):
        root = parse(3.0, w=640, h=360)
        self.assertEqual((root.get("width"), root.get("height")), ("640", "360"))
        self.assertEqual(root.get("viewBox"), " ".join(m.f(v) for v in a.view_box()))

    def test_ids_and_filters(self):
        for t in (0.5, 2.5, 5.0, 7.0, 8.0, 9.0, 10.0, a.DURATION_S):
            root = parse(t, "#000000")
            for e in root.iter():
                if e.get("id") is not None:
                    self.assertTrue(e.get("id").startswith("f-"), (t, e.get("id")))
            filters = list(root.iter(SVG + "filter"))
            self.assertTrue(filters)
            for fl in filters:
                self.assertEqual(fl.get("filterUnits"), "userSpaceOnUse")

    def test_background(self):
        root = parse(4.0)
        self.assertFalse([e for e in root.iter() if e.get("id") == "f-bg"])
        root = parse(4.0, "#123456")
        body = [e for e in root if e.tag != SVG + "defs"]
        self.assertEqual(body[0].get("id"), "f-bg")

    def test_end_frame(self):
        root = parse(a.DURATION_S)
        for name in m.LETTER_NAMES:
            g, _ = mask_g(root, "letter-" + name)
            self.assertEqual(g.get("transform"), a.pose_transform(a.final_pose(name)))
        ids = {e.get("id") for e in root.iter(SVG + "g")}
        for actor_id in a.ACTOR_IDS:
            if actor_id != "shield" and not actor_id.startswith("letter-"):
                self.assertNotIn("f-" + actor_id, ids)

    def test_end_frame_glow_fill(self):
        root = parse(a.DURATION_S)
        for name in m.LETTER_NAMES:
            grp = next(e for e in root.iter(SVG + "g") if e.get("id") == "f-letter-" + name)
            fills = {r.get("fill") for r in grp.iter(SVG + "rect")}
            self.assertEqual(fills, {m.GLOW}, name)

    def test_no_capital_u_at_start(self):
        root = parse(a.beat("o").start)
        self.assertNotIn("f-letter-U", {e.get("id") for e in root.iter(SVG + "g")})

    def test_partial_draw_is_dashed(self):
        b = a.beat("u")
        t = next(t for t in times(b.start, b.end) if 0 < actors(t)["letter-u"].draw < 1)
        _, mask = mask_g(parse(t), "letter-u")
        paths = list(mask.iter(SVG + "path"))
        self.assertTrue(paths)
        for p in paths:
            self.assertIsNotNone(p.get("stroke-dasharray"))


def glow_hex(t):
    return "#%02x%02x%02x" % a.glow_rgb(t)


def attr_pairs(root):
    return [(e, k, v) for e in root.iter() for k, v in sorted(e.attrib.items())]


class FrameSvgGlowColour(unittest.TestCase):
    OTHER = "#4fc3f7"

    def glow_times(self):
        return (a.DURATION_S, a.pulse_peaks()[1][1])

    def test_glow_recolours_every_glowing_element(self):
        for t in self.glow_times():
            base = glow_hex(t)
            self.assertNotEqual(base, self.OTHER)
            plain = attr_pairs(ET.fromstring(a.frame_svg(t, 640, 360, "#000000")))
            tinted = attr_pairs(ET.fromstring(a.frame_svg(t, 640, 360, "#000000", self.OTHER)))
            self.assertEqual(len(plain), len(tinted), t)
            recoloured = 0
            for (pe, pk, pv), (te, tk, tv) in zip(plain, tinted):
                self.assertEqual((pe.tag, pk), (te.tag, tk), t)
                if pv == base:
                    self.assertEqual(tv, self.OTHER, (t, pe.tag, pk))
                    recoloured += 1
                self.assertNotEqual(tv, base, (t, te.tag, tk))
            self.assertGreater(recoloured, 0, t)

    def test_shield_fill_and_background_unchanged(self):
        root = ET.fromstring(a.frame_svg(a.DURATION_S, 640, 360, "#123456", self.OTHER))
        bg = next(e for e in root.iter() if e.get("id") == "f-bg")
        self.assertEqual(bg.get("fill"), "#123456")
        shield = next(e for e in root.iter(SVG + "g") if e.get("id") == "f-shield")
        self.assertIn(m.SHIELD_FILL, {p.get("fill") for p in shield.iter(SVG + "path")})

    def test_default_is_unchanged_document(self):
        for t in self.glow_times():
            self.assertEqual(a.frame_svg(t, 640, 360, "#000000", None),
                             a.frame_svg(t, 640, 360, "#000000"))


class ParseColour(unittest.TestCase):
    def test_accepted_forms_normalise(self):
        for text in ("#FFB347", "ffb347", "#ffb347"):
            self.assertEqual(cli.parse_colour(text), "#ffb347", text)

    def test_rejected(self):
        for text in ("#fff", "#ffb3477", "#ffb34g", "", "ffb34"):
            with self.assertRaises(ValueError, msg=text):
                cli.parse_colour(text)

    def test_palette_tokens_resolve_to_faction_colours(self):
        cols = a.faction_colours(palette_text())
        for token in a.PALETTE_ROLES:
            self.assertEqual(cli.parse_colour(token), "#%02x%02x%02x" % cols[token], token)

    def test_bad_tokens_rejected(self):
        for text in ("CORE.effect", "core.team", "core.", ".effect", "core effect"):
            with self.assertRaises(ValueError, msg=text):
                cli.parse_colour(text)


def run_cli(*args):
    with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
        return cli.main(["make_logo_anim.py", *args])


class CliColour(unittest.TestCase):
    def test_color_without_mode_is_usage_error(self):
        self.assertEqual(run_cli("--color", "#4fc3f7"), 2)

    def test_color_with_video_or_stills_is_usage_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(run_cli("--video", tmp, "--dry-run", "--color", "#4fc3f7"), 2)
            self.assertEqual(run_cli("--stills", tmp, "--color", "#4fc3f7"), 2)
            self.assertEqual(list(pathlib.Path(tmp).rglob("*")), [])

    def test_bad_colour_is_usage_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(run_cli("--still", str(pathlib.Path(tmp, "s.png")),
                                     "--color", "#4fc3f"), 2)
            self.assertEqual(run_cli("--frame", "3", str(pathlib.Path(tmp, "f.svg")),
                                     "--color", "zzzzzz"), 2)

    def test_frame_with_palette_token_draws_the_resolved_colour(self):
        hexcol = cli.parse_colour("core.player")
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp, "f.svg")
            self.assertEqual(run_cli("--frame", "11", str(out), "--color", "core.player"), 0)
            self.assertIn(hexcol, out.read_text().lower())

    def test_unknown_token_with_still_is_usage_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(run_cli("--still", str(pathlib.Path(tmp, "s.png")),
                                     "--color", "nope"), 2)

    def test_still_too_narrow_is_usage_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(run_cli("--still", str(pathlib.Path(tmp, "s.png")),
                                     "--width", "8"), 2)

    @unittest.skipUnless(shutil.which("rsvg-convert"), "no rsvg-convert")
    def test_smoke_still_with_colour(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp, "sub", "s.png")
            rc = run_cli("--still", str(out), "--color", "#4fc3f7", "--width", "320",
                         "--height", "180")
            self.assertEqual(rc, 0)
            head = out.read_bytes()[:24]
            self.assertEqual(head[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(struct.unpack(">II", head[16:24]), (320, 180))


class Cli(unittest.TestCase):
    def test_still_times(self):
        st = cli.still_times()
        self.assertEqual(list(st), sorted(set(st)))
        for b in a.beats():
            for want in ((b.start + b.end) / 2, b.end):
                self.assertTrue(any(abs(s - want) < 1e-9 for s in st), (b.name, want))

    def test_frame_times(self):
        ft = cli.frame_times(10, 0)
        self.assertEqual(len(ft), 111)
        self.assertEqual(ft[0], 0)
        self.assertAlmostEqual(ft[-1], 11.0, places=9)
        self.assertEqual(len(cli.frame_times(60, 1000)), 721)

    def test_frame_times_preconditions(self):
        for fps, hold in ((0, 0), (10, -1)):
            with self.assertRaises(ValueError):
                cli.frame_times(fps, hold)

    def test_video_commands(self):
        out = pathlib.Path("/tmp/x")
        frames, encode = cli.video_commands(out, 320, 180, 10, 0)
        ft = cli.frame_times(10, 0)
        self.assertEqual(len(frames), len(ft))
        for k, (t, svg, png, argv) in enumerate(frames):
            self.assertAlmostEqual(t, ft[k], places=9)
            self.assertEqual(pathlib.Path(svg), out / "svg" / f"frame_{k:05d}.svg")
            self.assertEqual(pathlib.Path(png), out / "frames" / f"frame_{k:05d}.png")
            self.assertEqual(list(argv), ["rsvg-convert", "-w", "320", "-h", "180", "-o",
                                          str(png), str(svg)])
        self.assertTrue(all(isinstance(x, str) for x in encode))
        self.assertIn(str(out / "frames" / "frame_%05d.png"), encode)
        self.assertEqual(encode[encode.index("-framerate") + 1], "10")
        for item in ("libx264", "yuv420p", "-y", str(out / "unbound_logo_anim.mp4")):
            self.assertIn(item, encode)

    def test_video_commands_preconditions(self):
        out = pathlib.Path("/tmp/x")
        for args in ((321, 180, 10, 0), (320, 0, 10, 0), (320, 180, 0, 0)):
            with self.assertRaises(ValueError):
                cli.video_commands(out, *args)

    def test_bad_flag(self):
        with contextlib.redirect_stderr(io.StringIO()), contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(cli.main(["make_logo_anim.py", "--bogus"]), 2)

    @unittest.skipUnless(shutil.which("rsvg-convert") and shutil.which("ffmpeg"), "no tools")
    def test_dry_run_writes_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = cli.main(["make_logo_anim.py", "--video", tmp, "--fps", "10",
                               "--dry-run"])
            self.assertEqual(rc, 0)
            self.assertIn("rsvg-convert", buf.getvalue())
            self.assertIn("ffmpeg", buf.getvalue())
            self.assertEqual(list(pathlib.Path(tmp).rglob("*")), [])

    @unittest.skipUnless(shutil.which("rsvg-convert") and shutil.which("ffmpeg"), "no tools")
    def test_smoke_video(self):
        with tempfile.TemporaryDirectory() as tmp:
            with contextlib.redirect_stdout(io.StringIO()):
                rc = cli.main(["make_logo_anim.py", "--video", tmp, "--width", "320",
                               "--height", "180", "--fps", "10", "--hold-ms", "0"])
            self.assertEqual(rc, 0)
            pngs = sorted(pathlib.Path(tmp, "frames").glob("*.png"))
            self.assertEqual(len(pngs), 111)
            self.assertEqual(png_alpha_at(pngs[0], 160, 90), 0)
            self.assertNotEqual(png_alpha_at(pngs[-1], 160, 90), 0)
            mp4 = pathlib.Path(tmp, "unbound_logo_anim.mp4")
            self.assertGreater(mp4.stat().st_size, 0)


def near(times, want, tol=1e-9):
    return any(abs(t - want) <= tol for t in times)


def lerp_at(keys, t):
    """Linear interpolation of (time, value) keys at t; values float or tuple."""
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t0 - 1e-12 <= t <= t1 + 1e-12:
            u = 0.0 if t1 == t0 else (t - t0) / (t1 - t0)
            if isinstance(v0, tuple):
                return tuple(a0 + (a1 - a0) * u for a0, a1 in zip(v0, v1))
            return v0 + (v1 - v0) * u
    return keys[-1][1]


def expected(actor, attr):
    """The scene value smil_tracks() documents for an actor attribute."""
    p = actor.pose
    if attr == "opacity":
        return 1.0 if actor.id == "shield" else actor.opacity
    return {"translate": (p.x, p.y), "rotate": p.deg, "skewX": p.skew,
            "scale": (p.sx, p.sy), "fill": actor.opacity}[attr]


# The tolerances smil_tracks() documents per attribute.
TOL = {"translate": 0.05, "rotate": 0.1, "skewX": 0.1, "scale": 0.005, "opacity": 0.004,
       "fill": 0.004, "glow": 1.0, "dash": 0.05}


def max_diff(got, want):
    if isinstance(want, tuple):
        return max(abs(g - w) for g, w in zip(got, want))
    return abs(got - want)


def smil_value(v):
    if isinstance(v, tuple):
        return " ".join(m.f(c) for c in v)
    return m.f(v)


class SmilSampleTimes(unittest.TestCase):
    def setUp(self):
        self.ts = a.smil_sample_times()

    def test_strictly_increasing_from_zero_to_duration(self):
        self.assertEqual(self.ts[0], 0)
        self.assertAlmostEqual(self.ts[-1], a.DURATION_S, places=9)
        self.assertTrue(all(t1 > t0 for t0, t1 in zip(self.ts, self.ts[1:])))

    def test_samples_at_least_step_apart(self):
        self.assertTrue(all(t1 - t0 >= a.SMIL_STEP_S - 1e-9
                            for t0, t1 in zip(self.ts, self.ts[1:])))

    def test_contains_beat_edges_and_pulse_peaks(self):
        for b in a.beats():
            self.assertTrue(near(self.ts, b.start), b.name)
            self.assertTrue(near(self.ts, b.end), b.name)
        for _, at in a.pulse_peaks():
            self.assertTrue(near(self.ts, at), at)

    def test_contains_rate_grid(self):
        k_max = int(a.DURATION_S * a.SMIL_RATE_HZ + 1e-9)
        for k in (0, 1, k_max // 2, k_max):
            self.assertTrue(near(self.ts, k / a.SMIL_RATE_HZ), k)


class SmilTracks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ts = a.smil_sample_times()
        cls.tracks = a.smil_tracks()

    def test_keys_exist(self):
        for actor_id in a.ACTOR_IDS:
            for attr in ("opacity", "translate", "rotate", "skewX", "scale"):
                self.assertIn((actor_id, attr), self.tracks)
        self.assertIn(("shield", "fill"), self.tracks)
        self.assertIn(("*", "glow"), self.tracks)

    def test_key_times_are_samples_with_first_and_last(self):
        samples = set(self.ts)
        for key, keys in self.tracks.items():
            times = [t for t, _ in keys]
            self.assertEqual(times[0], self.ts[0], key)
            self.assertEqual(times[-1], self.ts[-1], key)
            self.assertTrue(all(t1 > t0 for t0, t1 in zip(times, times[1:])), key)
            self.assertTrue(set(times) <= samples, key)

    def test_interpolation_matches_scene_at_every_sample(self):
        for t in self.ts:
            actors = {x.id: x for x in a.scene(t)}
            for (actor_id, attr), keys in self.tracks.items():
                if attr.startswith("dash"):
                    continue
                want = a.glow_rgb(t) if attr == "glow" else expected(actors[actor_id], attr)
                got = lerp_at(keys, t)
                self.assertLessEqual(max_diff(got, want), TOL[attr] + 1e-6,
                                     (actor_id, attr, t, got, want))

    def test_shield_opacity_is_one(self):
        self.assertTrue(all(v == 1 for _, v in self.tracks[("shield", "opacity")]))

    def test_end_values_equal_scene_and_final_pose(self):
        for actor in a.scene(a.DURATION_S):
            for attr in ("translate", "rotate", "opacity"):
                got = self.tracks[(actor.id, attr)][-1][1]
                self.assertLessEqual(max_diff(got, expected(actor, attr)), TOL[attr] + 1e-6,
                                     (actor.id, attr))
        for name in ("U", "n1", "b", "o", "u", "n2", "d"):
            pose = a.final_pose(name)
            got_xy = self.tracks[(f"letter-{name}", "translate")][-1][1]
            self.assertLessEqual(max_diff(got_xy, (pose.x, pose.y)), TOL["translate"] + 1e-6,
                                 name)
            got_deg = self.tracks[(f"letter-{name}", "rotate")][-1][1]
            self.assertLessEqual(abs(got_deg - pose.deg), TOL["rotate"] + 1e-6, name)

    def test_settled_letter_dash_offsets_end_at_zero(self):
        # A dash value is length * (1 - drawn share); every letter is fully drawn at the end.
        dashes = [(k, v) for k, v in self.tracks.items()
                  if k[1].startswith("dash") and k[0].startswith("letter-")]
        self.assertTrue(dashes)
        for key, keys in dashes:
            self.assertLessEqual(abs(keys[-1][1]), TOL["dash"] + 1e-6, key)
            self.assertTrue(all(v >= -TOL["dash"] - 1e-6 for _, v in keys), key)


class AnimSvg(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = a.anim_svg()
        cls.root = ET.fromstring(cls.text)
        cls.tracks = a.smil_tracks()
        cls.by_id = {e.get("id"): e for e in cls.root.iter() if e.get("id")}

    def test_root(self):
        x0, y0, w, h = a.view_box()
        self.assertEqual(self.root.tag, SVG + "svg")
        self.assertEqual(self.root.get("viewBox"), " ".join(m.f(v) for v in (x0, y0, w, h)))
        self.assertEqual(self.root.get("role"), "img")
        self.assertEqual(self.root.get("aria-label"), "unbound")
        self.assertEqual(self.root.get("data-duration-s"), m.f(a.DURATION_S))

    def test_ids_and_filters(self):
        self.assertTrue(self.by_id)
        for i in self.by_id:
            self.assertTrue(i.startswith("anim-"), i)
        filters = list(self.root.iter(SVG + "filter"))
        self.assertTrue(filters)
        for flt in filters:
            self.assertEqual(flt.get("filterUnits"), "userSpaceOnUse")

    def test_animation_elements_shape(self):
        elems = [e for e in self.root.iter()
                 if e.tag in (SVG + "animate", SVG + "animateTransform")]
        self.assertTrue(elems)
        for e in elems:
            self.assertEqual(e.get("begin"), "0s")
            self.assertEqual(e.get("dur"), m.f(a.DURATION_S) + "s")
            self.assertEqual(e.get("fill"), "freeze")
            self.assertEqual(e.get("calcMode"), "linear")
            kt = e.get("keyTimes").split(";")
            self.assertEqual(kt[0], "0")
            self.assertEqual(kt[-1], "1")
            nums = [float(k) for k in kt]
            self.assertTrue(all(c >= b for b, c in zip(nums, nums[1:])), e.get("id"))
            self.assertEqual(len(e.get("values").split(";")), len(kt), e.get("id"))

    def check_track(self, elem_id, key, fmt=smil_value):
        self.assertIn(elem_id, self.by_id)
        e = self.by_id[elem_id]
        keys = self.tracks[key]
        got_t = [float(k) for k in e.get("keyTimes").split(";")]
        self.assertEqual(len(got_t), len(keys), elem_id)
        for g, (t, _) in zip(got_t, keys):
            self.assertAlmostEqual(g, t / a.DURATION_S, delta=0.5e-4 + 1e-9)
        self.assertEqual(e.get("values").split(";"), [fmt(v) for _, v in keys], elem_id)

    def test_sampled_tracks_carry_their_keys(self):
        self.check_track("anim-letter-u-dash0o", ("letter-u", "dash0"))
        self.check_track("anim-capsule-translate", ("capsule", "translate"))
        self.check_track("anim-letter-U-translate", ("letter-U", "translate"))
        self.check_track("anim-shield-fill", ("shield", "fill"))
        self.check_track("anim-letter-o-glow", ("*", "glow"),
                         lambda v: "#%02x%02x%02x" % tuple(int(c) for c in v))

    def test_jump_keys_share_the_later_keytime(self):
        found = 0
        for (actor_id, attr), keys in self.tracks.items():
            if actor_id == "*" or attr not in ("opacity", "translate"):
                continue
            e = self.by_id.get(f"anim-{actor_id}-{attr}")
            if e is None:
                continue
            kt = [float(k) for k in e.get("keyTimes").split(";")]
            for i, ((t0, v0), (t1, v1)) in enumerate(zip(keys, keys[1:])):
                if t1 - t0 <= 2 * a.SMIL_STEP_S and v0 != v1:
                    found += 1
                    self.assertEqual(kt[i], kt[i + 1], (actor_id, attr, t1))
                    self.assertAlmostEqual(kt[i + 1], t1 / a.DURATION_S, delta=0.5e-4 + 1e-9)
        self.assertGreater(found, 0, "the timeline has at least one jump")

    def test_single_valued_track_has_no_element(self):
        self.assertEqual(len({v for _, v in self.tracks[("letter-o", "skewX")]}), 1)
        for key, keys in self.tracks.items():
            if key[0] != "*" and len({v for _, v in keys}) == 1:
                for suffix in ("", "o", "i"):
                    self.assertNotIn(f"anim-{key[0]}-{key[1]}{suffix}", self.by_id, key)

    def test_capital_u_dash_tracks_have_no_element(self):
        self.assertEqual([i for i in self.by_id if i.startswith("anim-letter-U-dash")], [])

    def test_within_size_limit(self):
        self.assertLessEqual(len(self.text.encode()), a.SMIL_MAX_BYTES)
        self.assertLessEqual(a.SMIL_MAX_BYTES, 300000)


class MakeLogoAnimOutputs(unittest.TestCase):
    def test_two_outputs_and_header_holds_the_document(self):
        out = cli.outputs()
        self.assertEqual(len(out), 2)
        svg = [t for p, t in out.items() if str(p).endswith("docs/art/logo/unbound_anim.svg")]
        hpp = [t for p, t in out.items()
               if str(p).endswith("src/unbound/serve/logo_anim_svg.hpp")]
        self.assertEqual(len(svg), 1)
        self.assertEqual(len(hpp), 1)
        self.assertEqual(svg[0], a.anim_svg() + "\n")
        self.assertIn("#pragma once", hpp[0])
        self.assertIn("k_logo_anim_svg", hpp[0])
        self.assertIn("Generated by tools/logo/make_logo_anim.py", hpp[0])
        raw = re.search(r'R"SVG\((.*)\)SVG"', hpp[0], re.S).group(1)
        self.assertEqual(raw, a.anim_svg().rstrip("\n"))

    def test_check_on_committed_tree(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            self.assertEqual(cli.main(["make_logo_anim.py", "--check"]), 0, buf.getvalue())

    def test_write_then_check_round_trip_and_stale(self):
        real_root = m.ROOT
        with tempfile.TemporaryDirectory() as tmp:
            try:
                m.ROOT = pathlib.Path(tmp)
                stale = m.ROOT / "docs/art/logo/unbound_anim.svg"
                stale.parent.mkdir(parents=True)
                stale.write_text("other text\n")
                buf = io.StringIO()
                with contextlib.redirect_stdout(buf):
                    self.assertEqual(cli.main(["make_logo_anim.py", "--check"]), 1)
                self.assertIn("stale:", buf.getvalue())
                self.assertEqual(stale.read_text(), "other text\n", "--check writes nothing")
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(cli.main(["make_logo_anim.py"]), 0)
                for path, text in cli.outputs().items():
                    self.assertEqual(path.read_text(), text, path)
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(cli.main(["make_logo_anim.py", "--check"]), 0)
            finally:
                m.ROOT = real_root


if __name__ == "__main__":
    unittest.main()
