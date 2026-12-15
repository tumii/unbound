# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Builds an advent interview video: logo, a question card read by the interviewer's voice, the
recorded answer over the question with bullet points that pop up, pulse and stay, the ad card.

Usage: python3 tools/capture/advent/interview.py NN [--sections DIR] [--work DIR] [--out FILE]
                                                 [--dry-run]

Reads INTERVIEW_ROOT/NN/interview.json, the timing and ad of assemble.SERIES_PATH and
<sections>/question.wav and <sections>/answer.wav, renders the stills and the two segment videos
into --work, writes --work/assembly.json (a tools/clip_edit list) and runs
tools/clip_edit/edit.py. INTERVIEW.md documents the interview file, the layout and the length.

Public API: INTERVIEW_ROOT, LEAD_MS, QUESTION_HOLD_MS, ANSWER_HOLD_MS, POP_MS, POP_FROM, STRIKE_MS,
STRIKE_OVERHANG, MARGIN, POINT_SCALE, POINT_GAP, INDENT, QUESTION_COLOUR, MAX_TOP, MAX_POINTS,
InterviewError, load_interview, wav_ms, answer_layout, point_colour, pop_state, strike_piece,
answer_svg, ceil50, question_length_ms, answer_length_ms, interview_length_ms, build_edit, main.
"""

import concurrent.futures
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import wave

import assemble

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "logo"))

import alphabet  # noqa: E402
import logo_anim  # noqa: E402
import make_logo  # noqa: E402
import make_message  # noqa: E402
import make_title  # noqa: E402

INTERVIEW_ROOT = pathlib.Path(__file__).resolve().parent
REPO = assemble.REPO
USAGE = "usage: interview.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]"

LEAD_MS = 600
QUESTION_HOLD_MS = 900
ANSWER_HOLD_MS = 1500
POP_MS = 250
POP_FROM = 0.6
STRIKE_MS = 300
STRIKE_OVERHANG = 0.3 * alphabet.W
HEART_STRIKE_OVERHANG = 0.6 * alphabet.W
HEART_STRIKE_LOW = -alphabet.W / 2
HEART_STRIKE_HIGH = -alphabet.ASCENDER
MARGIN = 40
POINT_SCALE = 1.2
POINT_GAP = 16.0
INDENT = 4 * alphabet.W
QUESTION_COLOUR = "#ffffff"
MAX_TOP = 3
MAX_POINTS = 6
MIN_PULSE_MS = 100
MIN_SIZE = 64

_TOP_KEYS = ("logo_from", "card", "top", "pulse_ms", "points")
_POINT_KEYS = ("text", "at_ms", "until_ms")
_POINT_OPTIONAL = ("strike", "then")
_STRIKE_KEYS = ("from", "to", "at_ms")
_THEN_KEYS = ("text", "at_ms")
_X_RE = re.compile(r"translate\(\s*(-?[0-9.]+)")


class InterviewError(Exception):
    r"""\brief A bad interview file; str() is the message printed after "interview: "."""


def _is_int(value):
    r"""\brief True for an int that is not a bool."""
    return isinstance(value, int) and not isinstance(value, bool)


def _keys(block, where, required, optional=()):
    r"""\brief Raises InterviewError for the first key of `block` not in required or optional
    (in the block's order), then for the first required key missing (in `required` order)."""
    for key in block:
        if key not in required and key not in optional:
            raise InterviewError(f"{where}: unknown key '{key}'")
    for key in required:
        if key not in block:
            raise InterviewError(f"{where}: {key} is required")


def _object(value, where, what):
    r"""\brief Raises InterviewError("<where>" + what) unless value is a JSON object."""
    if not isinstance(value, dict):
        raise InterviewError(f"{where}{what}")


def _texts(value, key, low, high):
    r"""\brief Checks `value` as low to high strings each passing alphabet.check_text."""
    if (not isinstance(value, list) or not low <= len(value) <= high
            or not all(isinstance(t, str) for t in value)):
        raise InterviewError(f"interview: {key} must be {low} to {high} strings")
    for j, text in enumerate(value):
        problem = alphabet.check_text(text)
        if problem is not None:
            raise InterviewError(f"{key}[{j}]: {problem}")


def _text(value, where):
    r"""\brief Checks a point's or then line's text: a string passing alphabet.check_text."""
    if not isinstance(value, str):
        raise InterviewError(f"{where}: text must be a string")
    problem = alphabet.check_text(value)
    if problem is not None:
        raise InterviewError(f"{where}: {problem}")


def _int(block, key, where, low=None):
    r"""\brief Checks block[key] as an int (not a bool), at least `low` when given."""
    value = block[key]
    if not _is_int(value) or (low is not None and value < low):
        what = "an int" if low is None else f"an int >= {low}"
        raise InterviewError(f"{where}: {key} must be {what}")


def _check_point(point, i, previous_at):
    r"""\brief Checks points[i] in document order (text, at_ms, until_ms, strike, then)."""
    where = f"points[{i}]"
    _object(point, where, " must be an object")
    _keys(point, where, _POINT_KEYS, _POINT_OPTIONAL)
    _text(point["text"], where)
    _int(point, "at_ms", where, 0)
    if previous_at is not None and point["at_ms"] <= previous_at:
        raise InterviewError(f"{where}: at_ms must be above the previous point's")
    at = point["at_ms"]
    if not _is_int(point["until_ms"]) or point["until_ms"] <= at:
        raise InterviewError(f"{where}: until_ms must be an int above at_ms")
    until = point["until_ms"]
    if "strike" in point:
        swhere = f"{where}.strike"
        strike = point["strike"]
        _object(strike, swhere, " must be an object")
        _keys(strike, swhere, _STRIKE_KEYS)
        for key in _STRIKE_KEYS:
            _int(strike, key, swhere)
        text = point["text"]
        lo, hi = strike["from"], strike["to"]
        if not (0 <= lo < hi <= len(text)) or text[lo:hi].strip() == "":
            raise InterviewError(f"{swhere}: from/to must select a non-space char of the text")
        if not at <= strike["at_ms"] < until:
            raise InterviewError(f"{swhere}: at_ms must be in [at_ms, until_ms)")
    if "then" in point:
        twhere = f"{where}.then"
        then = point["then"]
        _object(then, twhere, " must be an object")
        _keys(then, twhere, _THEN_KEYS)
        _text(then["text"], twhere)
        _int(then, "at_ms", twhere)
        if not at <= then["at_ms"] < until:
            raise InterviewError(f"{twhere}: at_ms must be in [at_ms, until_ms)")


def load_interview(path):
    r"""\brief The interview file at `path`, checked, as a dict.
    \detail Format: {"logo_from": one of assemble.LOGO_FROM, "card": 1 to 4 strings, "top": 1 to
    MAX_TOP strings, "pulse_ms": int >= 100, "points": 1 to MAX_POINTS objects {"text": string,
    "at_ms": int >= 0, "until_ms": int > at_ms, "strike"?: {"from": int, "to": int, "at_ms":
    int}, "then"?: {"text": string, "at_ms": int}}}. No other key at any level; every listed
    key is required except "strike" and "then"; bool is not an int. Every text (card, top,
    point and then texts) passes alphabet.check_text. Points have strictly increasing at_ms.
    A strike has 0 <= from < to <= len(text), at least one non-space char in text[from:to], and
    at_ms <= strike.at_ms < until_ms; a then line has at_ms <= then.at_ms < until_ms.
    Raises InterviewError on the first violation in document order (top-level keys in the
    order logo_from, card, top, pulse_ms, points; inside a point text, at_ms, until_ms, strike,
    then; at each level an unknown key is reported before a missing one, both before any value
    check of that level), with "<path>: cannot read (<reason>)", "<path>: invalid JSON
    (<detail>)", "<where>: unknown key '<k>'", "<where>: <k> is required", "<where>: <k> must be
    <what>" (a top-level value, a list or a point that is not an object included: "interview:
    card must be 1 to 4 strings", "interview: points must be 1 to 6 objects", "points[<i>] must
    be an object"), "<where>: <check_text message>" for a text, "points[<i>]: at_ms must be
    above the previous point's" (checked right after that point's at_ms), "points[<i>].strike:
    from/to must select a non-space char of the text", "points[<i>].strike: at_ms must be in
    [at_ms, until_ms)", "points[<i>].then: at_ms must be in [at_ms, until_ms)"; <where> is
    "interview", "card[<j>]", "top[<j>]", "points[<i>]", "points[<i>].strike" or
    "points[<i>].then" (0-based). A file whose root is not an object raises "interview: must be
    an object". Layout limits (widths, heights) are not checked here (answer_layout and
    make_message.message_layout do)."""
    try:
        raw = pathlib.Path(path).read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as error:
        raise InterviewError(f"{path}: cannot read ({error})") from error
    try:
        data = json.loads(raw)
    except json.JSONDecodeError as error:
        raise InterviewError(f"{path}: invalid JSON ({error})") from error
    _object(data, "interview", ": must be an object")
    _keys(data, "interview", _TOP_KEYS)
    if not isinstance(data["logo_from"], str) or data["logo_from"] not in assemble.LOGO_FROM:
        raise InterviewError(
            f"interview: logo_from must be one of {', '.join(assemble.LOGO_FROM)}")
    _texts(data["card"], "card", 1, make_message.MAX_LINES)
    _texts(data["top"], "top", 1, MAX_TOP)
    _int(data, "pulse_ms", "interview", MIN_PULSE_MS)
    points = data["points"]
    if not isinstance(points, list) or not 1 <= len(points) <= MAX_POINTS:
        raise InterviewError(f"interview: points must be 1 to {MAX_POINTS} objects")
    previous_at = None
    for i, point in enumerate(points):
        _check_point(point, i, previous_at)
        previous_at = point["at_ms"]
    return data


def wav_ms(path):
    r"""\brief The length of the WAV at `path` in ms: floor(frames * 1000 / rate).
    \pre path names a PCM WAV the stdlib wave module reads, else InterviewError("cannot read
    <path> as a WAV")."""
    try:
        with wave.open(str(path), "rb") as handle:
            frames, rate = handle.getnframes(), handle.getframerate()
    except (OSError, EOFError, wave.Error) as error:
        raise InterviewError(f"cannot read {path} as a WAV") from error
    if rate <= 0:
        raise InterviewError(f"cannot read {path} as a WAV")
    return frames * 1000 // rate


def _centred_box(text, scale, width, baseline):
    r"""\brief The line_box of `text` at `scale`, centred horizontally in `width`, and its
    visible width."""
    total = alphabet.layout(text, 0.0, 0.0)[1]
    visible = (total + make_logo.STROKE) * scale
    x = (width - visible) / 2 + make_logo.STROKE / 2 * scale
    return make_title.line_box(x, baseline, scale, total), visible


def answer_layout(top, points, width, height):
    r"""\brief Where the answer screen's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints), else ValueError("size must be at least 64x64");
    `top` is 1 to MAX_TOP strings; `points` is 1 to MAX_POINTS pairs (text, then_text or None);
    every text passes alphabet.check_text, else ValueError("top[<j>]: ..." / "points[<i>]: ..." /
    "points[<i>].then: ...", 0-based; top texts first, then each point's text and then text).
    \detail Returns {"top_scale": st, "top": [box, ...], "point_scale": sp, "points":
    [{"line": box, "then": box or None}, ...]}, every box a make_title.line_box. With
    u = height / 1080: st = PX_PER_UNIT_AT_1080 * TAGLINE_SCALE * u, sp = POINT_SCALE * u,
    m = MARGIN * u. Relations, within 1e-6 px:
      - top[0] top == m; top[j+1] top - top[j] bottom == LINE_GAP * st; every top box has
        left + right == width;
      - the point boxes in order (each point's line, then its then box when present) satisfy:
        then top - line bottom == LINE_GAP * sp, next point's line top - the previous box
        bottom == POINT_GAP * sp;
      - every line box has the same left L; every then box has left == L + INDENT * sp;
      - L + max(right over all point boxes) == width (the column centred);
      - first point top - (top[-1] bottom + m) == (height - m) - last point box bottom.
    Errors after the text checks, ValueError, in this order: a top line wider than
    BODY_MAX_SHARE * width -> "top[<j>] is <w> px wide, more than 85 % of the frame's <width>
    px"; the column (L to the max right) wider than that -> "points are <w> px wide, more than
    85 % of the frame's <width> px"; the column taller than the free height -> "points need <h>
    px, <f> px are free below the question" (<w>, <h>, <f> rounded to ints). Pure."""
    if width < MIN_SIZE or height < MIN_SIZE:
        raise ValueError(f"size must be at least {MIN_SIZE}x{MIN_SIZE}")
    for j, text in enumerate(top):
        problem = alphabet.check_text(text)
        if problem is not None:
            raise ValueError(f"top[{j}]: {problem}")
    for i, (text, then) in enumerate(points):
        problem = alphabet.check_text(text)
        if problem is not None:
            raise ValueError(f"points[{i}]: {problem}")
        if then is not None:
            problem = alphabet.check_text(then)
            if problem is not None:
                raise ValueError(f"points[{i}].then: {problem}")
    u = height / 1080
    st = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE * u
    sp = POINT_SCALE * u
    m = MARGIN * u
    limit = make_message.BODY_MAX_SHARE * width
    share = round(make_message.BODY_MAX_SHARE * 100)
    half = make_logo.STROKE / 2
    top_boxes = []
    edge = m
    for j, text in enumerate(top):
        box, visible = _centred_box(text, st, width, edge - make_title.BOX_TOP * st)
        if visible > limit:
            raise ValueError(f"top[{j}] is {round(visible)} px wide, more than {share} % of the "
                             f"frame's {width} px")
        top_boxes.append(box)
        edge = box["bottom"] + make_title.LINE_GAP * st
    rows = []
    for text, then in points:
        rows.append((text, 0.0, POINT_GAP if rows else 0.0))
        if then is not None:
            rows.append((then, INDENT, make_title.LINE_GAP))
    totals = [alphabet.layout(text, 0.0, 0.0)[1] for text, _, _ in rows]
    reach = max(indent + total + half for (_, indent, _), total in zip(rows, totals))
    column = (reach + half) * sp
    if column > limit:
        raise ValueError(f"points are {round(column)} px wide, more than {share} % of the "
                         f"frame's {width} px")
    box_height = (make_title.BOX_BOTTOM - make_title.BOX_TOP) * sp
    stack = len(rows) * box_height + sum(gap for _, _, gap in rows) * sp
    free_top = top_boxes[-1]["bottom"] + m
    free = (height - m) - free_top
    if stack > free:
        raise ValueError(f"points need {round(stack)} px, {round(free)} px are free below the "
                         "question")
    x = (width - reach * sp + half * sp) / 2
    y = free_top + (free - stack) / 2
    boxes = []
    for (_, indent, gap), total in zip(rows, totals):
        y += gap * sp
        boxes.append(make_title.line_box(x + indent * sp, y - make_title.BOX_TOP * sp, sp, total))
        y = boxes[-1]["bottom"]
    placed = []
    k = 0
    for _, then in points:
        entry = {"line": boxes[k], "then": None}
        k += 1
        if then is not None:
            entry["then"] = boxes[k]
            k += 1
        placed.append(entry)
    return {"top_scale": st, "top": top_boxes, "point_scale": sp, "points": placed}


def point_colour(point, tau_ms, pulse_ms, palette):
    r"""\brief The colour of a point at answer time tau_ms, or None while it is not shown.
    \pre point as in load_interview; pulse_ms >= 100; palette as make_message.cycle_rgb takes.
    \detail None for tau_ms < at_ms. For at_ms <= tau_ms < until_ms: n = max(1, round((until_ms
    - at_ms) / pulse_ms)) (Python round), share = frac(n * (tau_ms - at_ms) / (until_ms -
    at_ms)), result "#%02x%02x%02x" % make_message.cycle_rgb(share, palette). For tau_ms >=
    until_ms: make_logo.GLOW. Consequences: GLOW at tau_ms == at_ms; continuous at until_ms
    (the run ends on GLOW); a span equal to pulse_ms runs the colours once. Pure."""
    at, until = point["at_ms"], point["until_ms"]
    if tau_ms < at:
        return None
    if tau_ms >= until:
        return make_logo.GLOW
    span = until - at
    n = max(1, round(span / pulse_ms))
    runs = n * (tau_ms - at) / span
    return "#%02x%02x%02x" % make_message.cycle_rgb(runs - int(runs), palette)


def pop_state(at_ms, tau_ms):
    r"""\brief (scale, opacity) of a line that appears at at_ms, or None before it.
    \detail None for tau_ms < at_ms; else p = min(1, (tau_ms - at_ms) / POP_MS), scale =
    POP_FROM + (1 - POP_FROM) * (1 - (1 - p) ** 3), opacity = p; exactly (1.0, 1.0) for
    tau_ms >= at_ms + POP_MS. Pure."""
    if tau_ms < at_ms:
        return None
    if tau_ms >= at_ms + POP_MS:
        return (1.0, 1.0)
    p = (tau_ms - at_ms) / POP_MS
    return (POP_FROM + (1 - POP_FROM) * (1 - (1 - p) ** 3), p)


def strike_piece(text, strike, tau_ms):
    r"""\brief The strike's centre-line piece at tau_ms in the line's letter space
    (alphabet.layout(text, 0, 0)), or None while it has no length.
    \pre text passes alphabet.check_text; strike as in load_interview for that text.
    \detail None for tau_ms <= strike.at_ms. Else q = min(1, (tau_ms - at_ms) / STRIKE_MS) and
    ("line", (x0, y0), (x0 + (x1 - x0) * q, y0 + (y1 - y0) * q)). With left = the x of the first
    non-space glyph in text[from:to] and right = the x of the last such glyph +
    alphabet.glyph_width of it (a glyph's x read from its layout transform): when every
    non-space char of text[from:to] is "♥", a diagonal rising to the right, x0 = left -
    HEART_STRIKE_OVERHANG, y0 = HEART_STRIKE_LOW (-W / 2), x1 = right + HEART_STRIKE_OVERHANG,
    y1 = HEART_STRIKE_HIGH (-ASCENDER), so it crosses the heart's outline away from its widest
    row and runs past it on both sides; otherwise a horizontal line at y0 = y1 = -W / 2 with
    x0 = left - STRIKE_OVERHANG, x1 = right + STRIKE_OVERHANG. Pure."""
    at = strike["at_ms"]
    if tau_ms <= at:
        return None
    q = min(1.0, (tau_ms - at) / STRIKE_MS)
    items, _ = alphabet.layout(text, 0.0, 0.0)
    glyph_index = [i for i, c in enumerate(text) if c != " "]
    chosen = [items[glyph_index.index(i)] for i in range(strike["from"], strike["to"])
              if text[i] != " "]
    first_x = float(_X_RE.match(chosen[0][1]).group(1))
    last_ch, last_tf = chosen[-1]
    last_right = float(_X_RE.match(last_tf).group(1)) + alphabet.glyph_width(last_ch)
    if all(ch == "♥" for ch, _ in chosen):
        x0, y0 = first_x - HEART_STRIKE_OVERHANG, HEART_STRIKE_LOW
        x1, y1 = last_right + HEART_STRIKE_OVERHANG, HEART_STRIKE_HIGH
    else:
        x0, x1 = first_x - STRIKE_OVERHANG, last_right + STRIKE_OVERHANG
        y0 = y1 = -alphabet.W / 2
    return ("line", (x0, y0), (x0 + (x1 - x0) * q, y0 + (y1 - y0) * q))


def _wrapped(body, box, state, uid):
    r"""\brief `body` in a group with id `uid`, inside the pop wrapper while `state` is not
    (1.0, 1.0)."""
    if state != (1.0, 1.0):
        scale, opacity = state
        cx = (box["left"] + box["right"]) / 2
        cy = (box["top"] + box["bottom"]) / 2
        body = (f'<g opacity="{opacity:.4f}" transform="translate({cx:.4f} {cy:.4f}) '
                f'scale({scale:.6f}) translate({-cx:.4f} {-cy:.4f})">{body}</g>')
    return f'<g id="{uid}">{body}</g>'


def answer_svg(interview, tau_ms, width, height, palette):
    r"""\brief The answer screen at answer time tau_ms as an SVG document string.
    \pre interview as load_interview returns; answer_layout's errors propagate.
    \detail viewBox "0 0 <width> <height>", width and height attributes equal to the size; the
    first drawn element a full-frame rect filled #000000; defs hold make_logo.glow_filter
    ("title"). Then the top lines (ids "top<j>") in QUESTION_COLOUR at the top scale with
    make_logo.SMALL_OUTLINE; then every shown point (point_colour not None), id "p<i>", in its
    colour at the point scale with SMALL_OUTLINE and, when strike_piece is not None,
    extra=[that piece]; its then line, id "p<i>t", in the same colour once tau_ms >= then.at_ms.
    A line whose pop_state is not (1.0, 1.0) is wrapped in <g opacity="<o>" transform=
    "translate(<cx> <cy>) scale(<k>) translate(<-cx> <-cy>)"> with (cx, cy) its box centre;
    otherwise it is not wrapped. The wrapper sits inside the line's id group (<g id="p<i>"><g
    opacity=...>...</g></g>, likewise for "p<i>t"); top lines never pop. Indices j and i are
    0-based; each id names a group (<g id="...">) holding the line, and the line's own defs ids
    start with the same id followed by "-". Ids are unique. Two times at which every colour, pop
    state and strike piece are equal give equal documents. Pure."""
    points = interview["points"]
    layout = answer_layout(interview["top"],
                           [(p["text"], p["then"]["text"] if "then" in p else None)
                            for p in points], width, height)
    outline = make_logo.SMALL_OUTLINE
    defs, bodies = [], []
    for j, (text, box) in enumerate(zip(interview["top"], layout["top"])):
        more, body = make_title.line_svg(text, f"top{j}", box, layout["top_scale"], outline,
                                         QUESTION_COLOUR)
        defs += more
        bodies.append(f'<g id="top{j}">{body}</g>')
    sp = layout["point_scale"]
    for i, (point, boxes) in enumerate(zip(points, layout["points"])):
        colour = point_colour(point, tau_ms, interview["pulse_ms"], palette)
        if colour is None:
            continue
        extra = ()
        if "strike" in point:
            piece = strike_piece(point["text"], point["strike"], tau_ms)
            if piece is not None:
                extra = (piece,)
        more, body = make_title.line_svg(point["text"], f"p{i}", boxes["line"], sp, outline,
                                         colour, extra)
        defs += more
        bodies.append(_wrapped(body, boxes["line"], pop_state(point["at_ms"], tau_ms), f"p{i}"))
        if "then" in point and tau_ms >= point["then"]["at_ms"]:
            more, body = make_title.line_svg(point["then"]["text"], f"p{i}t", boxes["then"], sp,
                                             outline, colour)
            defs += more
            bodies.append(_wrapped(body, boxes["then"],
                                   pop_state(point["then"]["at_ms"], tau_ms), f"p{i}t"))
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}">'
            f'<rect x="0" y="0" width="{width}" height="{height}" '
            f'fill="{make_title.BACKGROUND}"/>'
            f'<defs>{make_logo.glow_filter("title")}{"".join(defs)}</defs>'
            f'{"".join(bodies)}</svg>\n')


def ceil50(ms):
    r"""\brief The smallest multiple of 50 that is >= ms (ms an int >= 0). Pure."""
    return -(-ms // 50) * 50


def question_length_ms(question_ms):
    r"""\brief ceil50(LEAD_MS + question_ms + QUESTION_HOLD_MS). Pure."""
    return ceil50(LEAD_MS + question_ms + QUESTION_HOLD_MS)


def answer_length_ms(points, answer_ms):
    r"""\brief ceil50(LEAD_MS + max(answer_ms, max until_ms over points) + ANSWER_HOLD_MS). Pure."""
    return ceil50(LEAD_MS + max(answer_ms, max(p["until_ms"] for p in points)) + ANSWER_HOLD_MS)


def interview_length_ms(timing, question_len_ms, answer_len_ms):
    r"""\brief logo_ms + question_len_ms + answer_len_ms + ad_ms - 3 * fade_ms. Pure."""
    return (timing["logo_ms"] + question_len_ms + answer_len_ms + timing["ad_ms"]
            - 3 * timing["fade_ms"])


def build_edit(series, interview, question_len_ms, answer_len_ms, assets):
    r"""\brief The clip_edit list {"output": assemble.OUTPUT, "clips": [5 clips]}.
    \pre assets maps "logo_from", "logo", "question", "answer", "ad" to absolute path strings.
    \detail Clips: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms}; {"image":
    logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms, "transition":
    "fade"}; {"file": question, "in_ms": 0, "out_ms": question_len_ms, "audio": true}; {"file":
    answer, "in_ms": 0, "out_ms": answer_len_ms, "audio": true}; {"image": ad, "duration_ms":
    ad_ms}. The last three carry "xfade_ms": fade_ms and "transition": "black", or with fade_ms 0
    "xfade_ms": 0 and no "transition". Its clip_edit length (edit.load_edit's rule) equals
    interview_length_ms. `interview` is accepted for symmetry with the other composers and
    not read. Pure."""
    del interview
    timing = series["timing"]
    clips = [
        {"image": assets["logo_from"],
         "duration_ms": timing["logo_hold_ms"] + timing["logo_fade_ms"]},
        {"image": assets["logo"], "duration_ms": timing["logo_ms"] - timing["logo_hold_ms"],
         "xfade_ms": timing["logo_fade_ms"], "transition": "fade"},
        {"file": assets["question"], "in_ms": 0, "out_ms": question_len_ms, "audio": True},
        {"file": assets["answer"], "in_ms": 0, "out_ms": answer_len_ms, "audio": True},
        {"image": assets["ad"], "duration_ms": timing["ad_ms"]},
    ]
    for clip in clips[2:]:
        clip["xfade_ms"] = timing["fade_ms"]
        if timing["fade_ms"] > 0:
            clip["transition"] = "black"
    return {"output": dict(assemble.OUTPUT), "clips": clips}


def _parse_args(argv):
    r"""\brief (NN, options, dry_run) from the command line, or None when it is bad."""
    video = None
    options = {"sections": None, "work": None, "out": None}
    dry_run = False
    index = 0
    while index < len(argv):
        arg = argv[index]
        if arg == "--dry-run":
            dry_run = True
        elif arg in ("--sections", "--work", "--out"):
            index += 1
            if index >= len(argv):
                return None
            options[arg[2:]] = argv[index]
        elif arg.startswith("-") or video is not None:
            return None
        else:
            video = arg
        index += 1
    if video is None or not assemble.VIDEO_RE.fullmatch(video):
        return None
    return video, options, dry_run


def _run_tool(name, command, document=None):
    r"""\brief Runs `command` (stdin `document` when given); prints "interview: <name> failed"
    and returns False when it fails, else True."""
    result = subprocess.run(command, stdout=subprocess.PIPE, check=False,
                            input=None if document is None else document.encode())
    if result.returncode != 0:
        print(f"interview: {name} failed")
        return False
    return True


def _git_path(args):
    r"""\brief The path git prints for `args`, run in this script's directory; raises OSError
    or subprocess.CalledProcessError when git is missing or fails."""
    result = subprocess.run(["git", *args], cwd=pathlib.Path(__file__).resolve().parent,
                            capture_output=True, text=True, check=True)
    return pathlib.Path(result.stdout.strip())


_PREPARE = "aresample=48000,aformat=channel_layouts=stereo"
_LOUDNORM = "loudnorm=I=-16:TP=-1.5:LRA=11"


def _measure_loudness(wav):
    r"""\brief The first loudnorm pass over `wav`: the dict loudnorm prints (input_i, input_tp,
    input_lra, input_thresh, target_offset, ...), or None after printing "interview: ffmpeg
    failed" (and ffmpeg's stderr) when ffmpeg fails or prints no such dict."""
    command = ["ffmpeg", "-hide_banner", "-nostats", "-i", str(wav), "-af",
               f"{_PREPARE},{_LOUDNORM}:print_format=json", "-f", "null", "-"]
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            check=False)
    text = result.stderr.decode(errors="replace") if isinstance(result.stderr, bytes) else (
        result.stderr or "")
    measured = None
    start, end = text.rfind("{"), text.rfind("}")
    if result.returncode == 0 and 0 <= start < end:
        try:
            measured = json.loads(text[start:end + 1])
        except json.JSONDecodeError:
            measured = None
    keys = ("input_i", "input_tp", "input_lra", "input_thresh", "target_offset")
    if not isinstance(measured, dict) or any(k not in measured for k in keys):
        sys.stderr.write(text)
        print("interview: ffmpeg failed")
        return None
    return measured


def _audio_chain(measured):
    r"""\brief The ffmpeg filter graph of a segment: input 1's audio brought to -16 LUFS
    integrated with a -1.5 dBTP ceiling by loudnorm's second pass over the first pass's
    `measured` values, then delayed by LEAD_MS and padded with silence."""
    second = (f"{_LOUDNORM}:measured_I={measured['input_i']}:measured_TP={measured['input_tp']}"
              f":measured_LRA={measured['input_lra']}:measured_thresh={measured['input_thresh']}"
              f":offset={measured['target_offset']}:linear=true")
    return f"[1:a]{_PREPARE},{second},aresample=48000,adelay={LEAD_MS}:all=1,apad[a]"


def _question_command(card, wav, measured, length_ms, out):
    r"""\brief The ffmpeg argv of the question segment: the card held length_ms with the speech."""
    fps = str(assemble.OUTPUT["fps"])
    return ["ffmpeg", "-y", "-loglevel", "error", "-loop", "1", "-framerate", fps, "-i",
            str(card), "-i", str(wav), "-filter_complex", _audio_chain(measured), "-map", "0:v",
            "-map", "[a]", "-t", f"{length_ms / 1000:.3f}", "-c:v", "libx264", "-crf",
            str(assemble.OUTPUT["crf"]), "-pix_fmt", "yuv420p", "-r", fps, "-c:a", "aac",
            "-b:a", "192k", str(out)]


def _answer_command(frames, wav, measured, length_ms, out):
    r"""\brief The ffmpeg argv of the answer segment from the numbered frames in `frames`."""
    return ["ffmpeg", "-y", "-loglevel", "error", "-framerate", str(assemble.OUTPUT["fps"]),
            "-i", f"{frames}/frame_%05d.png", "-i", str(wav), "-filter_complex",
            _audio_chain(measured), "-map", "0:v", "-map", "[a]", "-t",
            f"{length_ms / 1000:.3f}", "-c:v", "libx264",
            "-crf", str(assemble.OUTPUT["crf"]), "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a",
            "192k", str(out)]


_FRAME_JOB = {}


def _frame_init(job):
    r"""\brief Stores the frame job (interview, palette, size, fps, directory) in a pool worker."""
    _FRAME_JOB.update(job)


def _frame_document(k):
    r"""\brief Builds answer frame k's document in a pool worker, writes it once per distinct
    document as <directory>/<digest>.svg (the first worker to claim the digest writes it) and
    returns the digest."""
    job = _FRAME_JOB
    document = answer_svg(job["interview"], k * 1000 / job["fps"] - LEAD_MS, job["width"],
                          job["height"], job["palette"])
    digest = hashlib.sha256(document.encode()).hexdigest()
    folder = pathlib.Path(job["directory"])
    try:
        os.close(os.open(folder / f"{digest}.claim", os.O_CREAT | os.O_EXCL | os.O_WRONLY))
    except FileExistsError:
        return digest
    (folder / f"{digest}.svg").write_text(document, encoding="utf-8")
    return digest


def _render_answer(interview, length_ms, wav, measured, out):
    r"""\brief Renders the answer frames into a temporary directory and encodes answer.mp4;
    returns True on success.
    \detail The documents are built in a pool of os.cpu_count() processes; each distinct
    document is rendered once by rsvg-convert in a pool of os.cpu_count() threads and
    hard-linked under every frame name that shows it."""
    width, height, fps = (assemble.OUTPUT["width"], assemble.OUTPUT["height"],
                          assemble.OUTPUT["fps"])
    palette = logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text())
    count = length_ms * fps // 1000
    with tempfile.TemporaryDirectory() as tmp:
        frames = pathlib.Path(tmp)
        job = {"interview": interview, "palette": palette, "width": width, "height": height,
               "fps": fps, "directory": tmp}
        with concurrent.futures.ProcessPoolExecutor(max_workers=os.cpu_count(),
                                                    initializer=_frame_init,
                                                    initargs=(job,)) as pool:
            digests = list(pool.map(_frame_document, range(count), chunksize=8))
        first = {}
        for k, digest in enumerate(digests):
            first.setdefault(digest, k)

        def render(item):
            digest, k = item
            command = ["rsvg-convert", "-w", str(width), "-h", str(height), "-o",
                       str(frames / f"frame_{k:05d}.png"), str(frames / f"{digest}.svg")]
            return subprocess.run(command, stdout=subprocess.PIPE, check=False).returncode == 0

        with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
            done = list(pool.map(render, first.items()))
        if not all(done):
            print("interview: rsvg-convert failed")
            return False
        for k, digest in enumerate(digests):
            if first[digest] != k:
                os.link(frames / f"frame_{first[digest]:05d}.png", frames / f"frame_{k:05d}.png")
        return _run_tool("ffmpeg", _answer_command(frames, wav, measured, length_ms, out))


def main(argv):
    r"""\brief The command line; returns the exit code.
    \detail argv = NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]. Reads
    assemble.load_series(assemble.SERIES_PATH) (timing and ad only) and the interview file
    INTERVIEW_ROOT/NN/interview.json (the directory of this script; both module attributes are
    read at the call). Defaults: --sections <main>/generated/advent/NN, --work
    <checkout>/generated/advent/NN/interview, --out <main>/generated/advent/final/NN.mp4
    (<main> the main checkout, <checkout> the one the command runs in; git runs only for
    defaults not given, right after the interview file loads; a git failure then exits 2 with
    "interview: cannot find the checkout for the default directories (<reason>)"). Inputs:
    <sections>/question.wav and <sections>/answer.wav.
    Order: arguments; series; interview file; the two inputs (each missing one prints
    "interview: missing <path>", question first, then exit 3; an unreadable one "interview:
    cannot read <path> as a WAV", exit 3); lengths; make_message.message_layout of the card and
    answer_layout at OUTPUT's size (a ValueError -> "interview: <message>", exit 2). --dry-run
    then prints build_edit's list (json.dumps, indent 2) and returns 0, writing nothing.
    Renders into --work, in order, stopping at the first failure with "interview: <tool>
    failed", exit 1: logo_from.png and logo.png (make_logo_anim, as assemble does), card.png
    (message_svg in QUESTION_COLOUR through rsvg-convert, the document on stdin), the loudness
    of question.wav (ffmpeg, loudnorm's first pass with print_format=json, read from ffmpeg's
    stderr; no such JSON counts as a failure), question.mp4 (ffmpeg), the loudness of
    answer.wav (as for the question), the answer frames (documents built in a pool of
    os.cpu_count() processes, each distinct document rendered once by rsvg-convert, the SVG
    file as its last argument, in a pool of os.cpu_count() threads and hard-linked under every
    frame that shows it, in a temporary directory removed afterwards) and answer.mp4 (ffmpeg),
    ad.png (make_ad with series ad), assembly.json, then tools/clip_edit/
    edit.py. Both segment ffmpeg calls bring the speech to -16 LUFS integrated with a -1.5 dBTP
    ceiling (loudnorm's second pass over the measured values), start it at LEAD_MS, cut the
    segment at its length and encode H.264 yuv420p
    at OUTPUT's fps and crf with AAC 192 kbit/s. Prints "interview: wrote <out>
    (<interview_length_ms> ms)" and returns 0.
    Exit 2 also for a bad command line ("usage: interview.py NN [--sections DIR] [--work DIR]
    [--out FILE] [--dry-run]"; NN is two decimal digits), a SeriesError or InterviewError
    ("interview: <message>"), or no interview file ("interview: no interview file <path>").
    Every "interview: ..." line goes to stdout; a failed tool's own stderr goes to stderr.
    Every external tool runs through subprocess.run with an argv list and no shell (the Python
    tools as [sys.executable, <repo>/tools/...]; the test seam)."""
    parsed = _parse_args(argv)
    if parsed is None:
        print(USAGE)
        return 2
    video, options, dry_run = parsed
    try:
        series = assemble.load_series(assemble.SERIES_PATH)
    except assemble.SeriesError as error:
        print(f"interview: {error}")
        return 2
    path = INTERVIEW_ROOT / video / "interview.json"
    if not path.is_file():
        print(f"interview: no interview file {path}")
        return 2
    try:
        interview = load_interview(path)
    except InterviewError as error:
        print(f"interview: {error}")
        return 2
    try:
        main_checkout = None
        if options["sections"] is None or options["out"] is None:
            main_checkout = _git_path(
                ["rev-parse", "--path-format=absolute", "--git-common-dir"]).parent
        checkout = None
        if options["work"] is None:
            checkout = _git_path(["rev-parse", "--show-toplevel"])
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"interview: cannot find the checkout for the default directories ({error})")
        return 2
    sections = pathlib.Path(
        options["sections"] or main_checkout / "generated/advent" / video).resolve()
    work = pathlib.Path(
        options["work"] or checkout / "generated/advent" / video / "interview").resolve()
    out = pathlib.Path(options["out"] or main_checkout / "generated/advent/final" / f"{video}.mp4")

    question_wav, answer_wav = sections / "question.wav", sections / "answer.wav"
    missing = [p for p in (question_wav, answer_wav) if not p.is_file()]
    if missing:
        for p in missing:
            print(f"interview: missing {p}")
        return 3
    try:
        question_ms, answer_ms = wav_ms(question_wav), wav_ms(answer_wav)
    except InterviewError as error:
        print(f"interview: {error}")
        return 3
    question_len = question_length_ms(question_ms)
    answer_len = answer_length_ms(interview["points"], answer_ms)
    width, height = assemble.OUTPUT["width"], assemble.OUTPUT["height"]
    try:
        card_document = make_message.message_svg(interview["card"], width, height,
                                                 QUESTION_COLOUR)
        answer_layout(interview["top"],
                      [(p["text"], p["then"]["text"] if "then" in p else None)
                       for p in interview["points"]], width, height)
    except ValueError as error:
        print(f"interview: {error}")
        return 2
    assets = {name: str(work / f"{name}.png") for name in ("logo_from", "logo", "ad")}
    assets["question"] = str(work / "question.mp4")
    assets["answer"] = str(work / "answer.mp4")
    edit = build_edit(series, interview, question_len, answer_len, assets)
    if dry_run:
        print(json.dumps(edit, indent=2))
        return 0

    work.mkdir(parents=True, exist_ok=True)
    py = sys.executable
    logo_tool = str(REPO / "tools/logo/make_logo_anim.py")
    card = work / "card.png"
    steps = [
        ("make_logo_anim",
         [py, logo_tool, "--still", assets["logo_from"], "--color", interview["logo_from"]],
         None),
        ("make_logo_anim", [py, logo_tool, "--still", assets["logo"]], None),
        ("rsvg-convert", ["rsvg-convert", "-w", str(width), "-h", str(height), "-o", str(card)],
         card_document),
    ]
    for name, command, document in steps:
        if not _run_tool(name, command, document):
            return 1
    measured = _measure_loudness(question_wav)
    if measured is None or not _run_tool(
            "ffmpeg", _question_command(card, question_wav, measured, question_len,
                                        assets["question"])):
        return 1
    measured = _measure_loudness(answer_wav)
    if measured is None or not _render_answer(interview, answer_len, answer_wav, measured,
                                              assets["answer"]):
        return 1
    ad = series["ad"]
    ad_command = [py, str(REPO / "tools/logo/make_ad.py"), assets["ad"], "--heading", ad["heading"]]
    for line in ad["lines"]:
        ad_command += ["--line", line]
    if ad["signature"] != "":
        ad_command += ["--signature", ad["signature"]]
    if not _run_tool("make_ad", ad_command):
        return 1
    edit_path = work / "assembly.json"
    edit_path.write_text(json.dumps(edit, indent=2) + "\n", encoding="utf-8")
    out.parent.mkdir(parents=True, exist_ok=True)
    edit_command = [py, str(REPO / "tools/clip_edit/edit.py"), str(edit_path), str(out)]
    if not _run_tool("edit.py", edit_command):
        return 1
    timing = series["timing"]
    print(f"interview: wrote {out} ({interview_length_ms(timing, question_len, answer_len)} ms)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
