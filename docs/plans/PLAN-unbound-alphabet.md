# PLAN-unbound-alphabet: lowercase unbound alphabet and title cards

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/short-videos.md ("titles in unbound font, centered, with "in unbound" lower right of it ... need to extend unbound alphabet first (small plan, check design with developer)")
Concept sources: none (no guidance row names the logo lettering); design decided with the developer, recorded under Design.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The advent-calendar videos (backlog `short-videos.md`, videos 2 to 5) open every section with a title card set in the logo's own lettering ("grab a flag" over "in unbound").
Today the logo glyphs cover only `u n b o d U`; this plan adds every lowercase letter and the period in the same construction, and a tool that renders a title card PNG from text.
This is part 1 of the video series; the parts after it are listed under "Out of scope / follow-ups".

## Scope

- In: `tools/logo/alphabet.py` (glyphs a-z, `.`, space, the logo's capital `U`; layout of one line); `tools/logo/make_title.py` (title-card SVG and PNG from a title and a tagline); `py_test` targets for both in `tools/logo/BUILD.bazel`.
- Out: capitals other than the existing `U` (developer: "a-z, no caps used, except the unbound U"), digits, other punctuation; animated transitions (backlog "stretch"); the advertising still; any change to `make_logo.py`, `make_logo_anim.py` or their committed outputs; any edit-list or capture tooling.

## Current state

- `tools/logo/make_logo.py` holds the glyph construction: letter space has the baseline at y = 0, x-height at y = -W, SVG y down; a piece is `("line", p0, p1)` or `("arc", centre, r, a0, a1)` (point at angle a = centre + r(cos a, sin a)); `glyph_pieces(letter)` knows `o n u b d U` and raises `KeyError` otherwise; `W = 30`, `R = 15`, `STROKE = 8`, `ASCENDER = 1.75 W = 52.5`, `OUTLINE = 1.7`, `SMALL_OUTLINE = 2.2`, `GLOW = "#8fd6a0"`.
- `piece_d(piece)` turns a piece into SVG path data (a zero-length line becomes `M x y l 0 0.01`, which a round cap draws as a dot; the info icon uses this); `sample_piece(piece)` samples a piece no more than `SAMPLE_STEP` (0.5) apart.
- `lettering(items, uid, prefix, outline)` draws placed glyphs as the outline of their stroke with a glow: a mask of the full stroke (white, `STROKE` wide, round caps) minus the stroke less `2 * outline` (black), filling a `GLOW` rect, under `glow_filter(prefix)` (`feGaussianBlur stdDeviation 2.2`, merged twice over the source). The capital `U` takes the `cap_u_outline()` path instead. `lettering` calls `make_logo.glyph_pieces`, so it cannot draw the new letters.
- `word_layout` sets "Unbound" upright with a centre-line gap of `0.42 * W` between neighbouring glyph boxes; `glyph_width` is `CAP_W` (= W) for `U`, else `W`.
- `make_logo_anim.py` rasterises SVG with `rsvg-convert -w W -h H -o PNG` (both `/usr/bin/rsvg-convert` and `/usr/bin/ffmpeg` exist on the dev box).
- `tools/logo/BUILD.bazel`: four `py_test`s (`make_logo_check_test`, `make_logo_test`, `logo_anim_test`, `make_logo_anim_check_test`), each `legacy_create_init = False`, `target_compatible_with = ["@platforms//os:linux"]`.
- `tools/clip_edit/edit.py` draws titles with ffmpeg `drawtext` and an fc-match font; it cannot use these glyphs. Image clips in the edit list are the next plan (follow-ups).

## Design

Decisions with the developer: letters are drawn as the logo's are (hollow stroke outline with the green glow on black); the set is lowercase a-z plus the logo's `U`; "in unbound" sits at 45 % of the title's size, right-aligned under it. The period is added because the draft's title "… and shenanigans" needs it.

### Glyphs (`tools/logo/alphabet.py`)

New module; imports `make_logo` (same directory, `sys.path` insert as `make_logo_anim.py` does). Constants:

| Name | Value | Source |
|---|---|---|
| `DESCENDER` | `0.75 * W` = 22.5 | engineering choice: mirrors the ascender's 0.75 W above x-height |
| `LETTER_GAP` | `0.42 * W` = 12.6 | `make_logo.word_layout`'s gap |
| `SPACE` | `0.6 * W` = 18 | engineering choice |
| `CHARS` | `"abcdefghijklmnopqrstuvwxyzU. "` | developer decision |

Pieces in letter space (W = 30, R = 15; angles in radians, SVG sense, y down; a "dot at p" is the zero-length line `("line", p, p)`). `o n u b d U` return `make_logo.glyph_pieces` unchanged. Width is the glyph's advance box.

| char | width | pieces |
|---|---|---|
| a | W | circle (R, -R) r R; line (W, -W)→(W, 0) |
| c | W | arc (R, -R) r R from π/4 to 7π/4 |
| e | W | line (0, -R)→(W, -R); arc (R, -R) r R from 0 to -7π/4 |
| f | W | line (R, 0)→(R, -(ASCENDER - R)); arc (W, -(ASCENDER - R)) r R from π to 3π/2; line (0, -W)→(W, -W) |
| g | W | circle (R, -R) r R; line (W, -W)→(W, DESCENDER - R); arc (R, DESCENDER - R) r R from 0 to 3π/4 |
| h | W | line (0, 0)→(0, -ASCENDER); arc (R, -R) r R from π to 2π; line (W, -R)→(W, 0) |
| i | 0 | line (0, 0)→(0, -W); dot at (0, -1.5 W) |
| j | R | line (R, -W)→(R, DESCENDER - R); arc (0, DESCENDER - R) r R from 0 to π/2; dot at (R, -1.5 W) |
| k | W | line (0, 0)→(0, -ASCENDER); line (W, -W)→(0, -R); line (R, -0.75 W)→(W, 0) |
| l | 0 | line (0, 0)→(0, -ASCENDER) |
| m | 2 W | line (0, 0)→(0, -R); arc (R, -R) r R from π to 2π; line (W, -R)→(W, 0); arc (W + R, -R) r R from π to 2π; line (2 W, -R)→(2 W, 0) |
| p | W | circle (R, -R) r R; line (0, -R)→(0, DESCENDER) |
| q | W | circle (R, -R) r R; line (W, -R)→(W, DESCENDER) |
| r | R | line (0, 0)→(0, -R); arc (R, -R) r R from π to 3π/2 |
| s | R | arc (R/2, -W + R/2) r R/2 from 0 to -3π/2; arc (R/2, -R/2) r R/2 from -π/2 to π |
| t | 0.75 W | line (R/2, -1.4 W)→(R/2, -R); arc (R/2 + R, -R) r R from π to π/2; line (0, -W)→(0.75 W, -W) |
| v | W | line (0, -W)→(R, 0); line (R, 0)→(W, -W) |
| w | 2 W | lines (0, -W)→(R, 0)→(W, -W)→(W + R, 0)→(2 W, -W) (four line pieces) |
| x | W | line (0, -W)→(W, 0); line (0, 0)→(W, -W) |
| y | W | `u`'s three pieces; line (W, -R)→(W, DESCENDER - R); arc (R, DESCENDER - R) r R from 0 to 3π/4 |
| z | W | line (0, -W)→(W, -W); line (W, -W)→(0, 0); line (0, 0)→(W, 0) |
| . | 0 | dot at (0, 0) |
| (space) | SPACE | no pieces |

("circle" is `make_logo.circle_pieces`.) The art pair may reshape a glyph (most likely `s`, whose half-size bowls leave a small counter) only within the glyph rules in the API sketch below; the table is the starting point and the rules are the contract.

Line layout: glyph boxes follow each other left to right with `LETTER_GAP` between neighbouring boxes (a space is a box of width `SPACE`, so a word gap is `SPACE + 2 * LETTER_GAP`). This is `word_layout`'s rule, so "unbound" laid out here matches the wordmark's spacing.

### Title card (`tools/logo/make_title.py`)

Units: "title units" are letter-space units of the title line; the pixel scale is `s = 2.4 * height / 1080` px per title unit (x-height 72 px at 1080p, 48 px at 720p).
The scale is fixed for the whole series, so every card shows its letters at one size. It was picked so that the longest series title, "... and shenanigans", fits: centre-line width 622.8, visible width 630.8 title units, so 1514 px of 1920 at 1080p and 1009 px of 1280 at 720p, 78.9 % of the frame width in both.

Vertical rule, in title units with the title baseline at 0. Every line box is fixed and does not depend on the text, so the cards of a series line up:
- title box: top `-(ASCENDER + STROKE/2)` = -56.5, bottom `DESCENDER + STROKE/2` = 26.5;
- `TAGLINE_SCALE = 0.45`; the tagline's box, scaled, is 25.425 above and 11.925 below its baseline;
- the clear gap from the title box bottom to the tagline box top is `STROKE` (8), so the tagline baseline is 26.5 + 8 + 25.425 = 59.925;
- the block runs from -56.5 to 71.85 (128.35 title units, 308.0 px at 1080p) and its middle, 7.675 below the title baseline, sits at `height / 2`. With no tagline the block is the title box alone (middle at -15 relative to the baseline).

Horizontal rule: the title's visible span (centre-line extent ± STROKE/2) is centred on `width / 2`. The tagline's right edge is its last box's right edge plus `TAGLINE_SCALE * STROKE / 2`, and it equals the title's right edge (last box right plus STROKE/2).

Drawing: one SVG, `viewBox="0 0 width height"`, a full-frame `#000000` rect, then the title and the tagline, each its own group with `translate(...) scale(...)` so the glyphs stay in letter units inside. Each line is drawn exactly as `make_logo.lettering` draws (stroke mask minus inner stroke, `GLOW` fill, `make_logo.glow_filter`), with the pieces from `alphabet.glyph_pieces`; `U` takes `cap_u_outline()` as in `lettering`. The title's outline is `OUTLINE`, the tagline's is `SMALL_OUTLINE`, and both are in their own letter units. The new drawing function lives in `make_title.py`; `make_logo.py` is not edited.

PNG: `rsvg-convert -w width -h height -o OUT` on the SVG, opaque.

CLI: `python3 tools/logo/make_title.py TEXT OUT.png [--tagline TEXT] [--size WxH] [--svg OUT.svg]`; default tagline `in unbound`, `--tagline ""` means none; default size `1920x1080`.

### Public API sketch

```python
# tools/logo/alphabet.py

DESCENDER = 0.75 * make_logo.W
LETTER_GAP = 0.42 * make_logo.W
SPACE = 0.6 * make_logo.W
CHARS = "abcdefghijklmnopqrstuvwxyzU. "

def glyph_pieces(ch):
    r"""\brief The centre-line pieces of `ch` in letter space (make_logo's piece format).
    \pre ch is one character of CHARS; anything else raises KeyError.
    \detail "o", "n", "u", "b", "d", "U" return make_logo.glyph_pieces(ch) unchanged; " " returns
    []. Glyph rules, which every char of CHARS except " " meets: every sample of
    glyph_points(ch) has 0 <= x <= glyph_width(ch) (within 1e-9) and
    -ASCENDER <= y <= DESCENDER; letters "bdfhkl" reach y = -ASCENDER and "gjpqy" reach
    y = DESCENDER (a sample within SAMPLE_STEP of it); "acemnorsuvwxz" stay within -W <= y <= 0;
    "i" and "j" carry a dot (a zero-length line piece) at y = -1.5 W; "." is one dot at (0, 0)."""

def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", "l", "."; R for "j", "r", "s"; 0.75 W
    for "t"; 2 W for "m", "w"; SPACE for " "; W for every other char of CHARS.
    \pre ch is one character of CHARS; anything else raises KeyError."""

def glyph_points(ch):
    r"""\brief Samples of `ch`'s centre line in letter space, make_logo.sample_piece over each
    piece in turn; [] for " ".
    \pre ch is one character of CHARS; anything else raises KeyError."""

def check_text(text):
    r"""\brief None when `text` can be laid out, else the first violation as a message.
    \detail Checked in this order: "" -> "empty text"; a first or last char " " -> "leading or
    trailing space"; the first char, left to right, not in CHARS -> "unsupported character
    '<c>'" (so "Grab" -> "unsupported character 'G'"; "U" is supported)."""

def layout(text, origin_x, baseline_y):
    r"""\brief The placed non-space glyphs of one line and its centre-line width.
    \pre check_text(text) is None; anything else raises ValueError(check_text(text)).
    \detail Returns (items, total): items is [(ch, make_logo.transform(x, baseline_y, 0))] for
    every char that is not " ", in text order, where x is origin_x plus the widths of all earlier
    chars plus LETTER_GAP per earlier char; total = sum(glyph_width) + LETTER_GAP * (len(text) - 1).
    For the pieces of any two neighbouring placed chars the smallest centre-line distance is at
    least LETTER_GAP, so the clear gap is at least LETTER_GAP - STROKE (4.6)."""
```

```python
# tools/logo/make_title.py

PX_PER_UNIT_AT_1080 = 2.4
TAGLINE_SCALE = 0.45
MAX_WIDTH_SHARE = 0.9
DEFAULT_TAGLINE = "in unbound"

def title_layout(title, tagline, width, height):
    r"""\brief Where a card's two lines go, in pixels.
    \pre width >= 64 and height >= 64 (ints); else ValueError("size must be at least 64x64").
    \detail Returns a dict:
      "scale": s = PX_PER_UNIT_AT_1080 * height / 1080 (px per title unit);
      "title": {"x": px of the title origin, "baseline": px, "left": px, "right": px,
                "top": px, "bottom": px} with left/right the visible span (centre-line extent
                +- STROKE/2) and top/bottom the fixed line box (-(ASCENDER + STROKE/2),
                DESCENDER + STROKE/2), all times s from the baseline;
      "tagline": the same keys for the tagline at scale s * TAGLINE_SCALE, or None when tagline
                 is "".
    Relations: (title left + title right) / 2 == width / 2; tagline right == title right;
    tagline top - title bottom == STROKE * s; (block top + block bottom) / 2 == height / 2,
    block = title top to (tagline bottom, or title bottom without a tagline). All +-1e-6 px.
    Errors, ValueError with the message, checked in this order: check_text(title) -> that
    message; check_text(tagline) when tagline != "" -> "tagline: " + that message; a title
    visible width above MAX_WIDTH_SHARE * width -> "title is <w> px wide, more than 90 % of
    the frame's <width> px" (<w> rounded to an int); the same for the tagline with "tagline"
    in place of "title"."""

def title_svg(title, tagline, width, height):
    r"""\brief The title card as an SVG document string.
    \pre as title_layout (same errors).
    \detail viewBox "0 0 <width> <height>", width and height attributes equal to the size; the
    first drawn element is a full-frame rect filled #000000; then the title line and the tagline
    line (absent when tagline is ""), each drawn as make_logo.lettering draws (glow colour
    make_logo.GLOW, the glow filter, outline OUTLINE for the title and SMALL_OUTLINE for the
    tagline in their letter units) at title_layout's positions. Every id is unique in the
    document. Pure."""

def main(argv):
    r"""\brief CLI: make_title.py TEXT OUT.png [--tagline TEXT] [--size WxH] [--svg OUT.svg].
    \detail Returns the exit code. 2 on bad input, before any file is written and before
    rsvg-convert is looked up, printing "make_title: <message>" to stderr: argparse errors, a
    --size that is not <int>x<int>, and every title_layout error. 1 when rsvg-convert is missing
    ("make_title: rsvg-convert not found") or fails (its stderr printed). 0 after writing OUT.png
    (width x height, opaque) and, with --svg, the SVG text title_svg returns."""
```

### Blast radius

New files only, in `//tools/logo`: `alphabet.py`, `make_title.py`, and new `py_test` targets in `tools/logo/BUILD.bazel`. `bazel query 'rdeps(//..., //tools/logo:all)' | wc -l` = 4 (the four existing tests; nothing outside the package depends on it). `make_logo.py` is not edited, so its two check tests and the committed SVGs and headers are untouched.
Size: 3 changed files for the coder (2 new, BUILD), 2 test files for the tester, 1 module, about 40 coder turns.

### Derived data

None. No committed generated output changes (`make_logo.py` and `make_logo_anim.py` are unchanged); the cards are written under `generated/`, which is not committed.

## Acceptance criteria

- `tools/logo/alphabet.py` and `tools/logo/make_title.py` exist with the functions and constants of the API sketch; `git diff main -- tools/logo/make_logo.py tools/logo/make_logo_anim.py` is empty.
- For every char of `CHARS` the glyph rules in `glyph_pieces`' `\detail` hold (pinned by `//tools/logo:alphabet_test`).
- `glyph_pieces` of `o n u b d U` equals `make_logo.glyph_pieces` of the same letter.
- For every ordered pair of chars of `CHARS` minus space, laid out as a two-char line, the clear gap is at least `LETTER_GAP - STROKE`.
- For each series title ("grab a flag", "midair a friend", "... and shenanigans", "stop a capper", "lance a friend", "spot an enemy", "rail a friend", "protect yourself") with the default tagline, `title_layout` succeeds at 1920x1080 and at 1280x720, and its relations hold (pinned by `//tools/logo:make_title_test`).
- `title_layout("abcdefghijklmnopqrstuvwxyz", "", 1920, 1080)` raises the over-width error (visible width 1050.5 title units, 2521 px).
- Running the CLI on each series title writes a 1920x1080 PNG into `generated/titles/`; the coder's last commit message lists the commands, and the art critic judges those PNGs.

## Test contract

`alphabet_test.py` (`py_test` `//tools/logo:alphabet_test`, Linux only like its neighbours):
- `glyph_pieces`, `glyph_width`, `glyph_points`: every char of `CHARS` (classes: x-height letters, ascender letters, descender letters, dotted letters, zero-width chars, the logo letters, space); the box rule, the reach rules (ascender, descender), the x-height band, the dots of `i` and `j` and `.`; unsupported input (`"G"`, `"A"`, `"1"`, `","`, `""`, `"ab"`) raises `KeyError`.
- The logo letters equal `make_logo.glyph_pieces`.
- `check_text`: one case per message and the order (`" G"` gives the space message first; `"aGb"` names `G`; `"unbound U"` is fine).
- `layout`: the item count equals the non-space chars; the first item's transform starts at `origin_x`; `total` follows the formula for a text with and without spaces; the neighbour gap bound over all pairs; a bad text raises `ValueError` carrying `check_text`'s message.

`make_title_test.py` (`py_test` `//tools/logo:make_title_test`):
- `title_layout`: the relations in its `\detail` at 1920x1080, 1280x720 and one non-16:9 size (1080x1080), with and without a tagline; the scale follows `height` only; each error message and the check order; the 90 % boundary: a size just wide enough is accepted and one pixel narrower is refused, computed from the layout's own visible width and not from a literal; sizes 63 and 64.
- `title_svg`: parses as XML; the root's viewBox and size; the first drawn element is the black full-frame rect; it contains the `GLOW` colour; the ids are unique; it is the same for the same input.
- `main`: bad input exits 2 with the `make_title: ` prefix and writes no file (use a temp dir); `--size 1920x` and `--size ax1080` exit 2.
- Smoke: `main([..., "grab a flag", <tmp>/t.png])` exits 0 and writes a PNG with the IHDR size 1920x1080. Run it only when `shutil.which("rsvg-convert")` finds the tool, else skip with a reason.
- Do not test: the exact piece coordinates of the new glyphs (the art pair may reshape within the rules), `PX_PER_UNIT_AT_1080`, `SPACE`, `DESCENDER` values, glow parameters, pixel colours of the PNG.

## Playtest steps

- P-REP-26 Title cards. Run `python3 tools/logo/make_title.py "grab a flag" generated/titles/grab.png`, the same for "... and shenanigans" and "protect yourself", and once with `--size 1280x720`. Open the PNGs. Correct: each letter reads at a glance as the logo's lettering (hollow green-glow stroke on black, round bowls); "in unbound" sits under the title's right end, smaller, not touching a descender (g, y, p); the title is centred; the dots of "..." are evenly spaced; the 720p card is the 1080p one scaled. Wrong: a letter is hard to read (look at `s`, `k`, `t`, `g`), letters touch, or the tagline crowds the title. Over-corrected: spacing so wide that a word falls apart into letters.

## Sequencing

1. `tools/logo/alphabet.py`: the constants, `glyph_pieces`, `glyph_width`, `glyph_points`, `check_text`, `layout`. Builds alone (Python; `bazel build //tools/logo:all` stays green).
2. `tools/logo/make_title.py`: `title_layout`, `title_svg`, `main`. Imports step 1.
3. `tools/logo/BUILD.bazel`: `py_test` targets `alphabet_test` (srcs `alphabet.py`, `make_logo.py`, `alphabet_test.py`) and `make_title_test` (srcs `alphabet.py`, `make_logo.py`, `make_title.py`, `make_title_test.py`), shaped like `make_logo_test` (`legacy_create_init = False`, Linux only). The test files come from the tester; until they exist, leave the targets out or let the tester add them in its own commit.
4. Render the eight series titles at 1920x1080 and "grab a flag" at 1280x720 into `generated/titles/` (rsvg-convert runs inside the sandbox) and list the commands in the commit message.

Disjoint from every open plan (only new files plus `tools/logo/BUILD.bazel`); runs in parallel with anything.

## Out of scope / follow-ups

This plan is part 1 of the advent-calendar series. The planner writes the next plans in this order once this one is ready; parts 2 to 5 touch disjoint files and can run in parallel:
2. `PLAN-clip-edit-cards` (`tools/clip_edit`, Python): image clips with a duration (title cards, the advertising still, a cut of the logo animation as the sting), a fade-to-black transition, and a per-clip `speed` for the fast-forward to the capture (video only). The 400 % playback cap in `common/playback_speed.hpp` stays, because that header is shared.
3. `PLAN-track-chase-pov` (`shell/camera_track`): `pov @<ms> [<id>]` for any agent, and a bullet-cam key `chase` that follows an agent's newest live round (the highest `ProjectileSpawn::id` with that `owner`; ids are `(owner << 32) | counter`, `state/projectile.hpp`).
4. `PLAN-replay-pov-knowledge` (shell, visibility): in a replay POV of agent X, enemies are drawn by X's team knowledge (`visibility/knowledge.hpp` `stepKnowledge` on the replay world), so video 4's spot ping visibly reveals the target.
5. `PLAN-scene-replay-route-agent` (`tools/scene_replay`, `//src/unbound/route`): `--agent route=<file>` drives a bot through `followRoute`, so a route runner and scripted defenders share one recording (videos 3 and 4).
6. `PLAN-advent-02` to `-05`: one content plan per video (scene scripts, tracks, edit list and a render script under one directory per video). Budget per video, decided with the developer: logo sting 2 s, then for each of feature, gameplay and shenanigans a 1 s black title card faded in and out followed by the section (8 s, 7 s, 6 s), then the advertising still for 3 s, 29 s in all. Agents run the captures; like the scene viewer, a capture runs outside the sandbox as a lone command. The playtest scenes come from the developer as a replay file plus time marks. Video 2 needs parts 1 to 3 and a probe of whether a client-low recording holds other players' discs (`recordPresentedWorld`). Videos 3 and 4 also need part 5 and video 4 needs part 4; video 5 needs part 3.
- Risk for part 6: the playtest replays in `replays/` (replay format 9, snapshot 84) stop loading at the next snapshot version bump. Capture their raw clips before one lands, or capture from a worktree pinned at a commit that still reads them.
- Later: capitals, digits and punctuation for the advertising text; logo-font stretch transitions (backlog "stretch").
- `tools/clip_edit` keeps its fc-match `drawtext` titles; the unbound cards replace them only in the advent edit lists.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (2D glyph geometry checked by the glyph rules; widths recomputed by hand from the table); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
