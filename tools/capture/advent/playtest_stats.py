# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Turns the `replay_info --facts` output of several replays into the six playtest statistic rows
and renders them as a 9 s card clip with a silent audio track.

Usage: python3 tools/capture/advent/playtest_stats.py OUT.mp4 FACTS [FACTS ...]

Public API: TITLE, KEYS, BRAG, STATS_MS, FPS, ROW_FIRST, ROW_PITCH, BRAG_BASELINE,
REVEAL_START_MS, REVEAL_STEP_MS, REVEAL_FADE_MS, NON_WEAPON, FAMILY_LABELS, SUIT_ORDER,
StatsError, parse_facts, percent, family_label, stats_rows, check_rows, reveal, brag_share,
stats_svg, frame_times, main.
"""

import concurrent.futures
import json
import math
import os
import pathlib
import subprocess
import sys
import tempfile

import lesson

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "logo"))

import alphabet  # noqa: E402
import logo_anim  # noqa: E402
import make_logo  # noqa: E402
import make_message  # noqa: E402
import make_title  # noqa: E402

TITLE = "the playtest"
KEYS = ("top weapons", "top suits", "chaingun rounds", "longest midair", "fastest grab",
        "longest pass")
BRAG = "we can do better!"
STATS_MS = 9000
FPS = 60
ROW_FIRST = 300
ROW_PITCH = 120
BRAG_BASELINE = 1000
REVEAL_START_MS = 1500
REVEAL_STEP_MS = 1500
REVEAL_FADE_MS = 600
NON_WEAPON = ("melee", "environment", "collision", "crater", "unknown")
FAMILY_LABELS = {"disc_launcher": "disc", "shuriken_launcher": "shuriken",
                 "grenade_launcher": "grenade launcher", "ball_launcher": "ball launcher",
                 "arm": "throwables"}
SUIT_ORDER = ("light", "medium", "heavy")
USAGE = "usage: playtest_stats.py OUT.mp4 FACTS [FACTS ...]"


class StatsError(Exception):
    """A bad facts file or a row that does not fit; str() is the message after "playtest_stats: "."""


def parse_facts(text, where):
    r"""\brief The facts of one `replay_info --facts` output, as a list of dicts in line order.
    \detail Blank lines are skipped. A line that is not a JSON object with a string "fact"
    raises StatsError("<where>:<n>: not a fact line"), n the 1-based line number. Pure."""
    facts = []
    for n, line in enumerate(text.splitlines(), start=1):
        if not line.strip():
            continue
        try:
            fact = json.loads(line)
        except ValueError:
            fact = None
        if not isinstance(fact, dict) or not isinstance(fact.get("fact"), str):
            raise StatsError(f"{where}:{n}: not a fact line")
        facts.append(fact)
    return facts


def percent(n, total):
    r"""\brief floor(100 * n / total + 0.5) as an int (half rounds up). \pre total > 0. Pure."""
    return (200 * n + total) // (2 * total)


def family_label(family):
    r"""\brief FAMILY_LABELS[family] when present, else family with "_" replaced by " ". Pure."""
    return FAMILY_LABELS.get(family, family.replace("_", " "))


def _shares(labelled, total):
    r"""\brief "<l1>/.../<ln> (<p1>%/.../<pn>%)" of (label, count) pairs against `total`."""
    labels = "/".join(label for label, _ in labelled)
    shares = "/".join(f"{percent(count, total)}%" for _, count in labelled)
    return f"{labels} ({shares})"


def _first_max(items, key):
    r"""\brief The first item with the largest key, or None for no items."""
    best = None
    for item in items:
        if best is None or key(item) > key(best):
            best = item
    return best


def _top_weapons(facts):
    r"""\brief The "top weapons" body (see stats_rows)."""
    counts = {}
    for f in facts:
        if f["fact"] == "kill" and f["family"] not in NON_WEAPON:
            counts[f["family"]] = counts.get(f["family"], 0) + 1
    if not counts:
        return "none"
    ranked = sorted(counts.items(), key=lambda item: (-item[1], item[0]))
    kept = [item for k, item in enumerate(ranked) if k < 3 or item[1] == ranked[2][1]]
    total = sum(counts.values())
    return _shares([(family_label(family), n) for family, n in kept], total)


def _top_suits(facts):
    r"""\brief The "top suits" body (see stats_rows)."""
    counts = {}
    for f in facts:
        if f["fact"] == "spawn":
            counts[f["suit"]] = counts.get(f["suit"], 0) + 1
    if not counts:
        return "none"
    order = {suit: k for k, suit in enumerate(SUIT_ORDER)}
    ranked = sorted(counts.items(), key=lambda item: (-item[1], order.get(item[0], len(order))))
    return _shares(ranked, sum(counts.values()))


def stats_rows(facts):
    r"""\brief The six card rows, [{"key": KEYS[i], "body": ...}] in KEYS order, from the facts
    of all files together.
    \detail
    - top weapons: kill facts whose family is not in NON_WEAPON, counted per family, sorted by
      count descending, then family token ascending; the first three, plus every further family
      whose count equals the third's (a tie at third place lists all tied families); body
      "<l1>/<l2>/.../<ln> (<p1>%/<p2>%/.../<pn>%)" with l = family_label, p = percent(count, all
      counted kills); fewer families give fewer entries in both lists; none gives "none".
    - top suits: spawn facts counted per suit; suits with a count, largest first, ties in
      SUIT_ORDER (at most three suits, so all are listed); the same body shape with the suit
      token as label; none gives "none".
    - chaingun rounds: the sum of "count" over fires facts whose family is "chaingun"; body
      "<n> fired" with a comma every three digits ("{:,}"), also "0 fired".
    - longest midair: the kill fact with midair true and the largest flight_mm > 0, the first
      in input order on ties; body "<m> m, <killer>", m = flight_mm / 1000 with one decimal;
      none gives "none".
    - fastest grab: the grab fact with the largest speed_mm_s, first on ties; body
      "<v> m/s (<k> km/h, <p> mph), <agent>", v = speed_mm_s / 1000 with one decimal,
      k = floor(speed_mm_s * 3.6 / 1000 + 0.5), p = floor(speed_mm_s / 447.04 + 0.5)
      (1 mph = 0.44704 m/s), both from speed_mm_s, not from v; none gives
      "none". (64100 mm/s gives "64.1 m/s (231 km/h, 143 mph)".)
    - longest pass: the pass fact with the largest catch_ms - throw_ms, first on ties; body
      "<s> s, <thrower> -> <catcher>", s = (catch_ms - throw_ms) / 1000 with two decimals;
      none gives "none".
    No body carries BRAG.
    \pre every fact passed parse_facts. Pure."""
    rounds = sum(f["count"] for f in facts if f["fact"] == "fires" and f["family"] == "chaingun")
    midair = _first_max([f for f in facts if f["fact"] == "kill" and f["midair"]
                         and f["flight_mm"] > 0], lambda f: f["flight_mm"])
    grab = _first_max([f for f in facts if f["fact"] == "grab"], lambda f: f["speed_mm_s"])
    best_pass = _first_max([f for f in facts if f["fact"] == "pass"],
                           lambda f: f["catch_ms"] - f["throw_ms"])
    bodies = [_top_weapons(facts), _top_suits(facts), f"{rounds:,} fired"]
    bodies.append("none" if midair is None
                  else f"{midair['flight_mm'] / 1000:.1f} m, {midair['killer']}")
    if grab is None:
        bodies.append("none")
    else:
        v = grab["speed_mm_s"]
        kmh = math.floor(v * 3.6 / 1000 + 0.5)
        mph = math.floor(v / 447.04 + 0.5)
        bodies.append(f"{v / 1000:.1f} m/s ({kmh} km/h, {mph} mph), {grab['agent']}")
    if best_pass is None:
        bodies.append("none")
    else:
        airtime = (best_pass["catch_ms"] - best_pass["throw_ms"]) / 1000
        bodies.append(f"{airtime:.2f} s, {best_pass['thrower']} -> {best_pass['catcher']}")
    return [{"key": key, "body": body} for key, body in zip(KEYS, bodies)]


def check_rows(rows):
    r"""\brief None when every row fits the card, else the first violation:
    "<key>: body is longer than 52 characters" / "<key>: body is wider than 1000 px" (limits
    lesson.SUMMARY_BODY "chars" and "width" at its "px", text_width regular), and the same for
    the key against lesson.SUMMARY_KEY ("<key>: key is ..."), bold; a body outside printable
    ASCII gives "<key>: body is not printable ASCII". Pure."""
    for row in rows:
        key, body = row["key"], row["body"]
        for what, text, limit, bold in (("key", key, lesson.SUMMARY_KEY, True),
                                        ("body", body, lesson.SUMMARY_BODY, False)):
            if what == "body" and not all(" " <= c <= "~" for c in text):
                return f"{key}: body is not printable ASCII"
            if len(text) > limit["chars"]:
                return f"{key}: {what} is longer than {limit['chars']} characters"
            if lesson.text_width(text, limit["px"], bold) > limit["width"]:
                return f"{key}: {what} is wider than {limit['width']} px"
    return None


def reveal(t_ms, j):
    r"""\brief The opacity of revealed row 3 + j at time t_ms: clamp((t_ms - REVEAL_START_MS -
    j * REVEAL_STEP_MS) / REVEAL_FADE_MS, 0, 1). \pre j in (0, 1, 2). Pure."""
    return min(1.0, max(0.0, (t_ms - REVEAL_START_MS - j * REVEAL_STEP_MS) / REVEAL_FADE_MS))


def brag_share(t_ms):
    r"""\brief The share of the brag line's colour run at t_ms: clamp((t_ms - REVEAL_START_MS)
    / (2 * REVEAL_STEP_MS + REVEAL_FADE_MS), 0, 1); 0 up to 1500 ms, 1 from 5100 ms. Pure."""
    run = 2 * REVEAL_STEP_MS + REVEAL_FADE_MS
    return min(1.0, max(0.0, (t_ms - REVEAL_START_MS) / run))


def _row_parts(k, row):
    r"""\brief The rule, key and body SVG elements of row k at baseline ROW_FIRST + k * ROW_PITCH."""
    y = ROW_FIRST + k * ROW_PITCH
    key_style = {"px": lesson.SUMMARY_KEY["px"], "colour": lesson.GREEN}
    body_style = {"px": lesson.SUMMARY_BODY["px"], "colour": "#ffffff"}
    rule = lesson.RULE
    return [f'<rect x="{rule["x"]}" y="{y - round(ROW_PITCH * 7 / 18)}" '
            f'width="{rule["width"]}" height="{rule["height"]}" fill="{rule["colour"]}"/>',
            lesson._svg_text(lesson.SUMMARY_KEY["x"], y, key_style, True, row["key"]),
            lesson._svg_text(lesson.SUMMARY_BODY["x"], y, body_style, False, row["body"])]


def _line(text, uid, baseline, colour):
    r"""\brief make_title.line_svg of `text` in the logo lettering at the heading scale, its
    visible span centred on x 960 at `baseline`."""
    scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE
    total = alphabet.layout(text, 0.0, 0.0)[1]
    x = lesson.SUMMARY_HEADING["x"] - total * scale / 2
    box = make_title.line_box(x, baseline, scale, total)
    return make_title.line_svg(text, uid, box, scale, make_logo.SMALL_OUTLINE, colour)


def stats_svg(rows, t_ms, palette):
    r"""\brief The card at t_ms as an SVG document string (1920x1080, black).
    \detail The heading exactly as lesson.summary_svg draws it for TITLE. Row k at baseline
    ROW_FIRST + k * ROW_PITCH with summary_svg's rule, key and body styles and x positions
    (rule y = baseline - round(ROW_PITCH * 7 / 18)); rows 0-2 at full opacity; row 3 + j (rule,
    key and body) in a group of opacity reveal(t_ms, j), written with three decimals; a group
    of opacity 0 is still written. The brag line: make_title.line_svg(BRAG, "brag", box, scale,
    make_logo.SMALL_OUTLINE, colour) with scale = make_title.PX_PER_UNIT_AT_1080 *
    make_title.TAGLINE_SCALE, its visible span centred on x 960 at baseline BRAG_BASELINE (as
    summary_svg centres its heading), in a group of opacity reveal(t_ms, 0), colour =
    "#rrggbb" of make_message.cycle_rgb(brag_share(t_ms), palette). Equal (rows, opacities,
    colour) give equal documents.
    \pre len(rows) == 6 and check_rows(rows) is None; palette as make_message.cycle_rgb's. Pure."""
    heading_defs, heading = _line(f"{TITLE} in Unbound", "heading",
                                  lesson.SUMMARY_HEADING["baseline"], "#ffffff")
    r, g, b = make_message.cycle_rgb(brag_share(t_ms), palette)
    brag_defs, brag = _line(BRAG, "brag", BRAG_BASELINE, f"#{r:02x}{g:02x}{b:02x}")
    parts = [f'<defs>{make_logo.glow_filter("title")}{"".join(heading_defs)}'
             f'{"".join(brag_defs)}</defs>', heading]
    for k, row in enumerate(rows[:3]):
        parts.extend(_row_parts(k, row))
    for j, row in enumerate(rows[3:]):
        parts.append(f'<g opacity="{reveal(t_ms, j):.3f}">{"".join(_row_parts(3 + j, row))}</g>')
    parts.append(f'<g opacity="{reveal(t_ms, 0):.3f}">{brag}</g>')
    return lesson._svg(lesson.FRAME_W, lesson.FRAME_H, parts)


def frame_times(duration_ms=STATS_MS, fps=FPS):
    r"""\brief [k * 1000 / fps for k in range(duration_ms * fps // 1000)] (540 entries for the
    defaults). Pure."""
    return [k * 1000 / fps for k in range(duration_ms * fps // 1000)]


def _render(svg, path):
    r"""\brief Renders `svg` to the PNG `path` by rsvg-convert; returns None or the error text."""
    try:
        done = subprocess.run(["rsvg-convert", "-w", str(lesson.FRAME_W), "-h",
                               str(lesson.FRAME_H), "-o", str(path)], input=svg, text=True,
                              check=False)
    except FileNotFoundError:
        return "rsvg-convert not found"
    if done.returncode != 0:
        return f"rsvg-convert failed ({done.returncode})"
    return None


def _write_clip(documents, out):
    r"""\brief Renders each distinct document of `documents` (one per frame) once and encodes the
    frames with a silent audio track to `out`; returns None or the error text."""
    with tempfile.TemporaryDirectory() as tmp:
        distinct = list(dict.fromkeys(documents))
        index = {svg: k for k, svg in enumerate(distinct)}
        with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
            errors = [e for e in pool.map(
                lambda job: _render(job[1], pathlib.Path(tmp) / f"doc_{job[0]:05d}.png"),
                enumerate(distinct)) if e]
        if errors:
            return errors[0]
        for k, svg in enumerate(documents):
            os.link(pathlib.Path(tmp) / f"doc_{index[svg]:05d}.png",
                    pathlib.Path(tmp) / f"frame_{k:05d}.png")
        encode = ["ffmpeg", "-y", "-loglevel", "error", "-framerate", str(FPS), "-i",
                  f"{tmp}/frame_%05d.png", "-f", "lavfi", "-i",
                  "anullsrc=r=48000:cl=stereo", "-c:v", "libx264", "-crf", "18", "-pix_fmt",
                  "yuv420p", "-c:a", "aac", "-b:a", "192k", "-shortest", "-movflags",
                  "+faststart", str(out)]
        try:
            done = subprocess.run(encode, check=False)
        except FileNotFoundError:
            return "ffmpeg not found"
        if done.returncode != 0:
            return f"ffmpeg failed ({done.returncode})"
    return None


def main(argv):
    r"""\brief CLI OUT.mp4 FACTS [FACTS ...]: reads every FACTS file (utf-8), computes
    stats_rows over all their facts, prints the rows as JSON (json.dumps, indent 2) to stdout,
    renders stats_svg for every frame_times entry (each distinct document once, through
    rsvg-convert -w 1920 -h 1080 in a thread pool of os.cpu_count() workers, as make_message
    does) into a temporary directory and encodes OUT: H.264 yuv420p crf 18 at FPS from the
    frames, plus a silent 48 kHz stereo AAC track of the same length (ffmpeg lavfi
    anullsrc=r=48000:cl=stereo, -shortest, 192 kb/s), -movflags +faststart; creates OUT's parent
    directory; returns 0. OUT measures STATS_MS (9000 ms, 540 frames).
    \detail Exit 2 with "usage: playtest_stats.py OUT.mp4 FACTS [FACTS ...]" on stderr for
    fewer than two arguments or an OUT not ending in ".mp4"; exit 2 with "playtest_stats:
    <message>" on stderr for an unreadable file ("<path>: cannot read"), a StatsError or a
    check_rows violation, before anything is rendered; exit 1 with "playtest_stats: <tool> not
    found" (rsvg-convert, then ffmpeg) or "playtest_stats: <tool> failed (<code>)". The palette
    is logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text()) as in make_message."""
    if len(argv) < 2 or not argv[0].endswith(".mp4"):
        print(USAGE, file=sys.stderr)
        return 2
    out = pathlib.Path(argv[0])
    try:
        facts = []
        for path in argv[1:]:
            try:
                text = pathlib.Path(path).read_text(encoding="utf-8")
            except (OSError, UnicodeDecodeError):
                raise StatsError(f"{path}: cannot read") from None
            facts.extend(parse_facts(text, path))
        rows = stats_rows(facts)
        problem = check_rows(rows)
        if problem is not None:
            raise StatsError(problem)
    except StatsError as error:
        print(f"playtest_stats: {error}", file=sys.stderr)
        return 2
    print(json.dumps(rows, indent=2))
    palette = logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text())
    documents = [stats_svg(rows, t, palette) for t in frame_times()]
    out.parent.mkdir(parents=True, exist_ok=True)
    problem = _write_clip(documents, out)
    if problem is not None:
        print(f"playtest_stats: {problem}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
