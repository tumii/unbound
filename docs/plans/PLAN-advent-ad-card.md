# PLAN-advent-ad-card: digits and dash in the unbound lettering, the multi-line ad card

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-advent-videos-2-4.md ("all videos shall be regenerated (new font, ad text)", the end ad text, "(we will need a dash added to the font)", "(Unbound is upper center and has larger font)")
Concept sources: none (offline video tooling; no game rule touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of the advent 02–04 redo. The others: `PLAN-advent-02-redo.md`, `PLAN-replay-respawn-snap.md`, `PLAN-advent-03-redo.md`, `PLAN-advent-04-redo.md`; the final re-assembly of 02–04 is an orchestrator step in `PLAN-RUNWAY-advent-videos.md`.

## Goal

Every advent video ends on an ad still. Today it shows the placeholder "coming soon" for 2.5 s in the title-card lettering, which has no digits and no dash. The developer's ad is five lines with "2013" and "- tumi", and "Unbound" as a larger heading in the upper centre. This plan adds the digits 0–9 and "-" to the lettering and a card renderer for a heading, body lines and a right-aligned signature. `assemble.py` then draws the real ad for 4 s.

## Scope

- In:
  - `tools/logo/alphabet.py`: glyphs `0123456789` and `-`.
  - New `tools/logo/make_ad.py`: the ad card's layout, SVG and CLI.
  - `tools/logo/make_title.py`: its two line helpers become public so `make_ad.py` draws lines exactly as title cards do.
  - `tools/capture/advent/series.json`: the new `"ad"` shape, the developer's text, and `ad_ms` 4000.
  - `tools/capture/advent/assemble.py`: validates the new `"ad"` shape and renders `ad.png` with `make_ad.py`.
  - The docs next to the tools: `ASSEMBLY.md`, the module docstrings.
- Out:
  - Upper-case letters other than the logo `U`, and punctuation other than `.` and `-`.
  - Re-running `assemble.py` for 02–04 (the orchestrator does it once all redo plans have landed, see the runway).
  - Issue 26-12-07-10 (the space before a word starting with `j` looks wider); no ad word starts with `j`.
  - Issue 26-12-07-06 (`assemble.py` always reads the committed `series.json`).

## Current state

- `tools/logo/alphabet.py`:
  - `CHARS = "abcdefghijklmnopqrstuvwxyzU. "`.
  - Glyphs are centre-line pieces (`("line", p0, p1)`, `("arc", c, r, a0, a1)`) in letter space: baseline y = 0, x-height y = −W, ascender y = −ASCENDER, descender y = DESCENDER = W.
  - Units from `make_logo.py`: W = 30, R = W/2, ASCENDER = 1.75 W, STROKE = 8, SAMPLE_STEP = 0.5. `alphabet.py` adds SMALL_R = 0.3 W, LETTER_GAP = 0.42 W and SPACE = 0.6 W.
  - The rules every glyph meets (docstring of `glyph_pieces`): every arc has radius R or SMALL_R; samples lie in 0 ≤ x ≤ `glyph_width(ch)` and −ASCENDER ≤ y ≤ DESCENDER.
  - Widths: `_WIDTHS`, default W.
  - `layout(text, origin_x, baseline_y)` kerns each glyph LETTER_GAP from the earlier glyphs of its word.
  - `check_text` returns the first problem: "empty text", "leading or trailing space", "unsupported character '<c>'".
- `tools/logo/make_title.py`:
  - `title_layout`, `title_svg` and `main`. Scale `s = PX_PER_UNIT_AT_1080 (2.4) * height / 1080`; the tagline is drawn at `TAGLINE_SCALE` (0.45) × s.
  - Constants: `MAX_WIDTH_SHARE` 0.9, `BOX_TOP = -(ASCENDER + STROKE/2)`, `BOX_BOTTOM = DESCENDER + STROKE/2`, `LINE_GAP = STROKE`.
  - Lines are drawn by `_line_svg(text, uid, box, scale, outline)` at boxes from `_line_box(x, baseline, scale, total)`, with outline `make_logo.OUTLINE` for the title and `make_logo.SMALL_OUTLINE` for the tagline. PNGs come from `rsvg-convert`.
- `tools/capture/advent/assemble.py`:
  - `load_series` accepts `"ad": {"text": non-empty str, "tagline": str}`.
  - `main` renders `ad.png` as `make_title.py <text> <ad.png> --tagline <tagline>`, last of the renders.
  - The edit list shows `ad.png` as an image clip of `ad_ms`.
- `tools/capture/advent/series.json`: `"ad": {"text": "coming soon", "tagline": ""}`, `ad_ms` 2500.
- Tests: `tools/logo:alphabet_test` and `tools/logo:make_title_test` use `'1'` as their example of an unsupported character (`alphabet_test.py:273`, `make_title_test.py:121,142`). `tools/capture/advent:assemble_test` and `:assemble_smoke_test` build series with the old `"ad"` shape.

## Design

### Glyphs (art-coder's design inside these rules)

- `CHARS = "abcdefghijklmnopqrstuvwxyzU.-0123456789 "` (space stays last).
- Digits are lining figures from the logo's parts:
  - arcs of radius R or SMALL_R only, straight lines, round caps;
  - every sample in −ASCENDER ≤ y ≤ 0 and 0 ≤ x ≤ `glyph_width(d)`;
  - each digit reaches y = −ASCENDER and y = 0, each within SAMPLE_STEP.
  - Width W for every digit except `1`, whose width the art-coder sets from its design, between 0 and W.
  - A digit must read as that digit at the ad's body size (x-height about 30 px at 1080p); that is the art-critic's call, not a test.
- `-`: one straight horizontal line piece at y = −W/2 from x = 0 to x = 0.6 W; `glyph_width("-")` = 0.6 W.
- `layout` and `check_text` are unchanged; the new characters are kerned like the letters.

### Ad card

- New `tools/logo/make_ad.py`, beside `make_title.py`, importing `alphabet`, `make_logo` and `make_title`.
- `make_title._line_box` → `make_title.line_box`, `make_title._line_svg` → `make_title.line_svg`. Behaviour unchanged; `make_title`'s own calls follow.
- Layout (pixels, s = `make_title.PX_PER_UNIT_AT_1080 * height / 1080`), as in the sketch below:
  - The heading is drawn at s, the title cards' size, with outline `make_logo.OUTLINE`.
  - Body lines and the signature are drawn at one body scale b, with outline `make_logo.SMALL_OUTLINE`.
  - b = min(`make_title.TAGLINE_SCALE` × s, `BODY_MAX_SHARE` × width / (widest + STROKE)), where `BODY_MAX_SHARE` = 0.85 and `widest` is the largest `alphabet.layout(...)[1]` over the body lines and the signature.
  - Every body line starts at the same x.
  - The body block spans from that x's visible left to the largest visible right of the body lines, and is centred on width/2.
  - The signature's visible right equals the body block's right.
  - The heading is centred on width/2.
  - Vertical stack, top to bottom:
    1. the heading box (`BOX_TOP`·s to `BOX_BOTTOM`·s about its baseline);
    2. a gap of one body line box, (`BOX_BOTTOM` − `BOX_TOP`)·b, which is the draft's empty line;
    3. each body line box, with `LINE_GAP`·b between two of them;
    4. `LINE_GAP`·b and the signature box, when there is a signature.
  - The whole stack is centred vertically. With the committed text the heading then sits in the upper third (about 190 px from the top at 1080p).
- `series.json` `"ad"` becomes `{"heading": str, "lines": [str, ...], "signature": str}`:

  ```json
  "ad": {"heading": "Unbound",
         "lines": ["is a prototype based on my 2013 design docs.",
                   "playtests will happen regularly in december.",
                   "stay tuned."],
         "signature": "- tumi"}
  ```

  `timing.ad_ms` becomes 4000 (developer).
- `assemble.py`:
  - `load_series` checks the new `"ad"` keys.
  - `main` renders `ad.png` as `[sys.executable, <repo>/tools/logo/make_ad.py, <ad.png>, "--heading", heading, "--line", l1, "--line", l2, ..., "--signature", signature]`. `--signature` is left out when the signature is "". It is still the last render.
  - Nothing else in the edit list changes.

```
+--------------------------------------------------+
|                                                  |
|                    U n b o u n d                 |   heading, scale s, centred
|                                                  |   one body line box (the empty line)
|      is a prototype based on my 2013 design docs.|   body, scale b, block centred,
|      playtests will happen regularly in december.|   lines left-aligned
|      stay tuned.                                 |
|                                          - tumi  |   signature, right edge = block right
|                                                  |
+--------------------------------------------------+
```

### Public API sketch

`tools/logo/alphabet.py` (changed):

```python
CHARS = "abcdefghijklmnopqrstuvwxyzU.-0123456789 "

def glyph_pieces(ch):
    r"""\brief The centre-line pieces of `ch` in letter space (make_logo's piece format).
    \pre ch is one character of CHARS; anything else raises KeyError.
    \detail (existing rules unchanged, plus:) digits "0"-"9": arcs of radius R or SMALL_R only
    (within 1e-9); every sample has -ASCENDER <= y <= 0 and 0 <= x <= glyph_width(d) (within
    1e-9); each digit has a sample within SAMPLE_STEP of y = -ASCENDER and one within SAMPLE_STEP
    of y = 0. "-" is exactly one line piece from (0, -W/2) to (0.6 W, -W/2)."""

def glyph_width(ch):
    r"""\brief ... (existing classes unchanged, plus:) W for "0" and "2"-"9"; 0.6 W for "-";
    for "1" a value in [0, W] fixed by its design (documented with the glyph).
    \pre ch is one character of CHARS; anything else raises KeyError."""
```

`tools/logo/make_title.py` (renamed, behaviour unchanged):

```python
def line_box(x, baseline, scale, total):
    r"""\brief The pixel box of one line whose origin is (x, baseline), drawn at `scale` px per
    letter unit with the centre-line width `total`: keys "x", "baseline", "left" (x - STROKE/2 *
    scale), "right" (x + (total + STROKE/2) * scale), "top" (baseline + BOX_TOP * scale),
    "bottom" (baseline + BOX_BOTTOM * scale)."""

def line_svg(text, uid, box, scale, outline):
    r"""\brief One line of text as SVG (defs, body), drawn as make_logo.lettering draws.
    \detail (the former _line_svg docstring, unchanged)."""
```

`tools/logo/make_ad.py` (new):

```python
r"""Writes the advent ad card: a heading in the title cards' lettering and size, centred in the
upper part of the frame, body lines in a smaller size under it, and an optional signature
right-aligned under the body, on black, as a PNG and optionally as its SVG.

Usage:
  python3 tools/logo/make_ad.py OUT.png --heading TEXT --line TEXT [--line TEXT ...]
                                [--signature TEXT] [--size WxH] [--svg OUT.svg]

Exit codes: 0 done; 1 rsvg-convert is missing or failed (its stderr is printed); 2 a bad
argument, an unsupported text or a heading wider than make_title.MAX_WIDTH_SHARE of the frame,
the message printed after "make_ad: "."""

BODY_MAX_SHARE = 0.85

def ad_layout(heading, lines, signature, width, height):
    r"""\brief Where the card's lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints), else ValueError("size must be at least 64x64");
    lines is a non-empty list, else ValueError("no body line").
    \detail Returns {"scale": s, "body_scale": b, "heading": box, "lines": [box, ...],
    "signature": box or None}; each box has make_title.line_box's keys. s =
    make_title.PX_PER_UNIT_AT_1080 * height / 1080. b = min(make_title.TAGLINE_SCALE * s,
    BODY_MAX_SHARE * width / (widest + make_logo.STROKE)), widest = the largest
    alphabet.layout(t, 0, 0)[1] over lines and the signature (when not "").
    Relations, all within 1e-6 px:
      - heading left + heading right == width;
      - every line box has the same "x";
      - min line left + max line right == width (the body block is centred);
      - signature right == max line right;
      - line[0] top - heading bottom == (make_title.BOX_BOTTOM - make_title.BOX_TOP) * b;
      - line[i+1] top - line[i] bottom == make_title.LINE_GAP * b;
      - signature top - last line bottom == make_title.LINE_GAP * b;
      - heading top + (signature bottom, or last line bottom without a signature) == height;
      - every body line's and the signature's visible width (right - left) <= BODY_MAX_SHARE *
        width.
    Errors, ValueError with the message, in this order: the size; "no body line"; check_text of
    the heading -> "heading: " + message; of each line in order -> "line <i>: " + message (i from
    1); of the signature when not "" -> "signature: " + message; a heading visible width above
    make_title.MAX_WIDTH_SHARE * width -> "heading is <w> px wide, more than 90 % of the frame's
    <width> px" (<w> rounded to an int). Pure."""

def ad_svg(heading, lines, signature, width, height):
    r"""\brief The ad card as an SVG document string.
    \pre as ad_layout (same errors, same order).
    \detail viewBox "0 0 <width> <height>" and width/height attributes equal to the size; the
    first drawn element is a full-frame rect filled #000000; then the heading, each body line
    and the signature (none when ""), each drawn by make_title.line_svg at ad_layout's boxes, the
    heading with make_logo.OUTLINE, the others with make_logo.SMALL_OUTLINE. Every id is unique in
    the document. Pure."""

def main(argv):
    r"""\brief CLI: make_ad.py OUT.png --heading TEXT --line TEXT [--line TEXT ...]
    [--signature TEXT] [--size WxH] [--svg OUT.svg]. Returns the exit code.
    \detail 2 on bad input, before any file is written and before rsvg-convert is looked up,
    printing "make_ad: <message>" to stderr: argparse errors (a missing --heading or no --line
    included), a --size that is not <int>x<int>, and every ad_layout error. 1 when rsvg-convert is
    missing ("make_ad: rsvg-convert not found") or fails (its stderr printed). 0 after writing
    OUT.png (width x height, opaque) and, with --svg, the SVG text ad_svg returns. Missing parent
    directories are created. --signature defaults to ""."""
```

`tools/capture/advent/assemble.py` (changed docstrings):

```python
def load_series(path):
    r"""... "ad" {heading: non-empty string; lines: a non-empty list of non-empty strings;
    signature: string, may be empty}. Checked in that order with "ad: heading must be a non-empty
    string", "ad: lines must be a non-empty list of non-empty strings", "ad: signature must be a
    string"; the former keys give "ad: unknown key 'text'" / "ad: unknown key 'tagline'". Ad text
    is not checked against the alphabet here (make_ad refuses it at render time). ..."""

def main(argv):
    r"""... ad.png via make_ad as [<ad.png>, "--heading", heading, then "--line", <line> per
    line in order, then "--signature", signature unless it is ""], ad.png last. ..."""
```

### Blast radius

| changed file | target(s) | `rdeps` count |
|---|---|---|
| `tools/logo/alphabet.py` | srcs of `alphabet_test`, `make_title_test` | 3 |
| `tools/logo/make_title.py` | srcs of `make_title_test` | 2 |
| `tools/capture/advent/assemble.py`, `series.json` | `:assemble` and its tests | 5 each |
| `tools/logo/make_ad.py` (new) | new `make_ad_test` | 1 |

No C++ header is touched. Size: 7 changed or new files, plus the tester's tests. Two tool directories, no module of `src/`. About 60–90 coder turns, most of them on glyph design and stills.

### Derived data

- `generated/advent/final/0N.mp4` and `generated/advent/0N/asm/ad.png` are stale until the runway's re-assembly step. They are not regenerated here.
- Committed SVGs and headers (`docs/art/logo/*`, `logo_svg.hpp`, `logo_anim_svg.hpp`) do not use `alphabet.py`, so they are unchanged. `make_logo_check_test` and `make_logo_anim_check_test` must stay green.
- No kernel, snapshot or map data.

## Acceptance criteria

- `alphabet.CHARS` holds `0`–`9` and `-`. Every glyph passes the rules of the `glyph_pieces` docstring above.
- `python3 tools/logo/make_ad.py generated/advent/ad_check/ad_1080.png --heading Unbound --line "is a prototype based on my 2013 design docs." --line "playtests will happen regularly in december." --line "stay tuned." --signature "- tumi"` exits 0. The same command with `--size 1280x720` and `ad_720.png` exits 0 too. Both commands are listed in `ASSEMBLY.md`.
- In both PNGs, as the art-critic sees them:
  - "Unbound" is the largest text, centred horizontally, in the upper third;
  - the three body lines are left-aligned and centred as a block;
  - "- tumi" is right-aligned under the last line;
  - "2013" and "-" read unambiguously;
  - no glyph or glow is clipped by the frame.
- `series.json` holds the `"ad"` object of the Design verbatim and `ad_ms` 4000. `python3 tools/capture/advent/assemble.py 02 --dry-run` exits 0 and shows an ad image clip of 4000 ms.
- `make_title.py` cards render as before. The SVG of `make_title.py "grab a flag" x.png --svg x.svg` is byte-identical before and after this plan (the reviewer checks it on both commits).
- `tools/logo/make_title.py` has no `_line_box` or `_line_svg` left.
- `ASSEMBLY.md` describes the ad card (heading, lines, signature, 4000 ms) and no longer mentions "coming soon" or the tagline.

## Test contract

- `alphabet` (extend `alphabet_test`):
  - Classes: each digit and `-` pass the box, band and radius rules.
  - Each digit reaches the ascender line and the baseline (within SAMPLE_STEP).
  - `-` is exactly the documented single line, and its width is 0.6 W.
  - `check_text("2013")` and `check_text("- tumi")` are None. `check_text("a,b")` gives "unsupported character ','". Replace the tests' `'1'` examples by `','`, because `1` is now supported.
  - Layout: in "2013" each glyph is LETTER_GAP from the earlier glyphs (the existing pair rule).
  - Do not pin glyph piece coordinates beyond the docstring, nor the width of `1`.
- `make_title` (`make_title_test`):
  - `line_box` and `line_svg` exist and `_line_box`/`_line_svg` do not.
  - The existing title-card relations still hold.
  - Swap the `'1'` examples for `','`.
- `make_ad` (new `tools/logo:make_ad_test`; BUILD `py_test` with srcs `alphabet.py`, `make_logo.py`, `make_title.py`, `make_ad.py`, `make_ad_test.py`, Linux-only like its neighbours):
  - Every relation of `ad_layout` at 1920x1080 and 1280x720, with the committed text, with and without a signature, and with one line only.
  - b equals `TAGLINE_SCALE` × s when every line is short (e.g. "stay tuned."), and is below it when the widest line forces it.
  - Errors and their order: size 63x1080 together with a bad heading reports the size; `lines=[]` gives "no body line"; a heading "Grab" gives "heading: unsupported character 'G'"; line 2 "a,b" gives "line 2: unsupported character ','"; a signature "x," gives "signature: ..."; a heading of 40 "m"s gives the over-width message.
  - `ad_svg`: ids are unique; the first element is the black rect; there is one line group per non-empty text.
  - `main`:
    - bad `--size` and no `--line` exit 2 without writing a file;
    - with a PATH that has no `rsvg-convert`, it exits 1 with "make_ad: rsvg-convert not found";
    - with rsvg-convert present (skip otherwise), it writes an opaque PNG of the given size.
- `assemble` (`assemble_test`):
  - The new `"ad"` shape is accepted.
  - Each violation gives its message, checked in order, including the former keys `text` and `tagline` as unknown keys.
  - `main` calls make_ad with the documented argv, with and without a signature, as the last render (stub the subprocess seam as the existing tests do).
  - Update the fixtures and `assemble_smoke_test`'s series to the new shape.
- Smoke: `assemble_smoke_test` (manual, smoke) renders three 1 s sections with the new ad and checks the length from `ad_ms`.
- Not tested: pixel content of the PNGs, glyph aesthetics, the value of `BODY_MAX_SHARE` beyond the relations, exact font sizes.

## Playtest steps

- P-REP-48 Advent ad card.
  - Open `generated/advent/ad_check/ad_1080.png` and `ad_720.png` (the commands in `ASSEMBLY.md`).
  - Correct: "Unbound" large and centred in the upper third, the three lines readable at a glance, "2013" reads as a year, "- tumi" right-aligned under "stay tuned."
  - Wrong: a digit that could be a letter (`0`/`o`, `1`/`l`, `5`/`s`), a dash that reads as an underscore, a body line touching the frame edge.
  - Over-corrected: body text so small that it does not read at 720p on a phone-sized window.

## Sequencing

1. `alphabet.py`: `-` and the digits `0`–`9`, `CHARS`, `_WIDTHS`, and the docstrings. Builds on its own (the old tests that use `'1'` as unsupported fail until the tester swaps them; the coder notes this in the commit message).
2. `make_title.py`: rename the two helpers to `line_box`/`line_svg` and follow the calls.
3. `make_ad.py`: layout, SVG and CLI. Add the `make_ad_test` `py_test` block to `tools/logo/BUILD.bazel`, listing the srcs above.
4. Render both check PNGs and adjust the digit shapes until they read at body size. Write `generated/advent/ad_check/` stills for the art-critic.
5. `assemble.py` and `series.json`: the new `"ad"` shape, the `make_ad` render, `ad_ms` 4000; `ASSEMBLY.md`.

Steps 1–4 touch only `tools/logo/`; they can run in parallel with every other advent redo plan. Step 5 edits `series.json` and `assemble.py`. `PLAN-advent-03-redo.md` and `PLAN-advent-04-redo.md` also edit `series.json`, but only their videos' `"sections"` lines; merge in landing order.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here. Widths were measured with `alphabet.layout`: "playtests will happen regularly in december." totals 1532.6 units, so at the tagline scale it would be 1664 px. The line with "2013" exceeds 85 % of 1920 px at that scale, which is why b has the width cap.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
