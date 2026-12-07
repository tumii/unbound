# PLAN-logo-alphabet-refine: two radii, refined e f g j l r s y, equidistant spacing

Status: ready
Pair: low (recommended: one Python module plus its test, every glyph given as exact pieces, no sim, wire or threading change; the look was approved by the developer on the probe boards below)
Backlog source: none; the developer's request in the planning session (2026-12-07), decisions taken on the probe boards `generated/probe/font-refine-1..3/font_board.png`.
Concept sources: none; `guidance/` has no lettering rows (checked with `grep -ril "font\|lettering\|typeface" guidance/`: no match).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The unbound lettering (`tools/logo/alphabet.py`, used by the title cards of `tools/logo/make_title.py`) gets a stricter construction: every curve is one of exactly two radii (the logo "o" and the small foot of the loadouts icon's "l"), the letters e, f, g, j, l, r, s, y are redrawn to that rule, and the fixed advance boxes give way to equidistant spacing (every letter sits as close to the letters before it as two neighbouring "o" today). Title cards and the advent videos' titles read as one family with the logo.

## Scope

- In:
  - `SMALL_R = 0.3 * W` (9 letter units) as the second radius; every arc piece of every glyph has radius `R` or `SMALL_R`.
  - `DESCENDER = W` (was `0.75 * W`), so the g/y hook is a full half circle of radius `R`.
  - New pieces for e, f, g, j, l, r, s, y (exact geometry under Design); new widths for f, j, l, r, s.
  - `layout` places each glyph by equidistant kerning instead of width + `LETTER_GAP`.
  - Docstrings of the module, `glyph_pieces`, `glyph_width`, `layout` updated to the new contract.
- Out (non-goals and follow-ups):
  - `make_logo.py`, the logo, the wordmark, the nav icons, `logo_svg.hpp`, `app_icon_shape.hpp`, the animated logo: unchanged (the logo letters o n u b d U stay `make_logo.glyph_pieces` verbatim).
  - `make_title.py` code: unchanged (its line box follows `alphabet.DESCENDER` and `layout`'s total by itself, see Current state).
  - New characters (capitals, digits, punctuation beyond "."): not in this plan.
  - Equal-area spacing: measured (`font-refine-2`) and rejected by the developer; do not add it as an option.
  - A minimum dot distance for "ij": rejected by the developer ("ij is no issue").
  - Re-rendering the advent videos' title cards: they re-render on the next `tools/capture/advent/assemble.py` run; nothing is committed.

## Current state

- `tools/logo/alphabet.py` (165 lines): `W = make_logo.W` (30), `R = make_logo.R` (15), `ASCENDER = make_logo.ASCENDER` (52.5), `DESCENDER = 0.75 * W`, `LETTER_GAP = 0.42 * W` (12.6), `SPACE = 0.6 * W`, `CHARS = "abcdefghijklmnopqrstuvwxyzU. "`, `LOGO_LETTERS = "onubdU"`, `DOT_Y = -1.5 * W`, `TAIL_Y = DESCENDER - R`; `_WIDTHS` (i l . 0; j r s R; t 0.75 W; m w 2 W; space SPACE; else W); helpers `_line`, `_dot`, `_arc`, `_bowl`, `_tail`; `_PIECES` table; public `glyph_pieces`, `glyph_width`, `glyph_points`, `check_text`, `layout`.
  - Pieces: `("line", (x0, y0), (x1, y1))` or `("arc", (cx, cy), r, a0, a1)`, angles in radians, point at angle a = centre + r (cos a, sin a), y grows downwards (`make_logo.py` comment above `circle_pieces`). `a1 > a0` sweeps clockwise on screen.
  - Radii today: j and s use `R / 2` (7.5); every other arc uses `R` (probe `font-refine-1`, RADII lines).
  - `layout(text, origin_x, baseline_y)`: x advances by `glyph_width(c) + LETTER_GAP` per char, spaces included; total = sum of widths + `LETTER_GAP * (len - 1)`.
- `tools/logo/make_logo.py`: `STROKE = 8.0`, `SAMPLE_STEP = 0.5`, `sample_piece`, `glyph_pieces` for o n u b d U; the loadouts icon `ICON_PATHS["loadouts"] = "M -4.5 -15 L -4.5 6 A 9 9 0 0 0 4.5 15"` drawn with the same `STROKE` (8) as the letters, so its foot radius 9 is in letter units: `SMALL_R = 9 = 0.3 * W`.
- `tools/logo/make_title.py`: `BOX_BOTTOM = alphabet.DESCENDER + make_logo.STROKE / 2` (line 40); `title_layout` takes `alphabet.layout(...)[1]` as the centre-line width and `_line_box` sets `left = x - STROKE/2 * scale`, `right = x + (total + STROKE/2) * scale`, so it relies on (a) the first glyph's leftmost centre-line x being the origin and (b) `total` reaching the right edge. Both stay true under this plan (every glyph's samples start at x >= 0 and the box rule holds; total is defined from `glyph_width`).
- Tests: `tools/logo/alphabet_test.py` (215 lines; among others `test_widths_follow_the_documented_classes`, `test_positions_advance_by_width_and_gap`, `test_total_without_and_with_spaces`, `test_neighbour_gap_over_all_pairs`) and `tools/logo/make_title_test.py` (relational, reads `alphabet.DESCENDER` and `alphabet.layout`).
- Consumers: only `make_title.py` imports `alphabet` (`bazel query 'rdeps(//..., //tools/logo:alphabet.py)'`: `alphabet_test`, `make_title_test`). `tools/capture/advent/assemble.py` calls `make_title.py` as a program.
- `docs/status/presentation.md` "Title cards" describes the tool without glyph or spacing numbers; still true after this plan.
- No issue file covers the alphabet (`grep -l alphabet docs/issues/*`: none).

## Design

One module changes: `tools/logo/alphabet.py`. No new file, no BUILD change, no new dependency edge.

### Constants (`alphabet.py`)

| Name | Value | Source |
|---|---|---|
| `SMALL_R` | `0.3 * W` (9) | the loadouts icon's foot radius, `make_logo.ICON_PATHS["loadouts"]` |
| `DESCENDER` | `W` (30, was `0.75 * W`) | developer decision on `font-refine-1` (the g/y hook becomes a half circle of `R`) |
| `TAIL_Y` | `DESCENDER - R` (15) | unchanged formula |
| `LETTER_GAP` | `0.42 * W` (12.6), unchanged | today's centre-line distance of two neighbouring "o"; now the kerning distance |
| `SPACE`, `DOT_Y`, `CHARS`, `LOGO_LETTERS` | unchanged | |

`_WIDTHS` becomes: `"i"`, `"."` 0; `"j"`, `"l"` `SMALL_R`; `"s"` `2 * SMALL_R`; `"f"`, `"r"`, `"t"` `0.75 * W`; `"m"`, `"w"` `2 * W`; `" "` `SPACE`; every other char `W`.

### Glyphs

Letter space as today (baseline y = 0, x-height y = -W, SVG y down). Angles in radians as in `make_logo`. Write `P = math.pi`. Only the glyphs below change; a b c d h i k m n o p q t u v w x z U "." keep today's pieces. Piece order is the order listed.

- **e**: `_arc(R, -R, R, 0.25 P, 1.75 P)` (exactly the c's arc), then `_line(R + R cos(0.25 P), -R - R sin(0.25 P), R - sqrt(R^2 - (R - W/3)^2), -W/3)`: from the upper arc end (25.607, -25.607) down-left to the bowl's left side at the lower third (0.858, -10). (Developer pick: `font-refine-3` row "c outline (open +-45 deg), stroke to left side at y=-10", slope 32.2 deg below horizontal.)
- **f**: `_line(0, 0, 0, -(ASCENDER - R))`, `_arc(R, -(ASCENDER - R), R, P, 1.5 P + P/6)` (from the stem over the top, 30 deg past the vertical, ending at (22.5, -50.49)), `_line(0, -W, R, -W)` (crossbar only right of the stem).
- **r**: `_line(0, 0, 0, -R)`, `_arc(R, -R, R, P, 1.5 P + P/6)` (ends at (22.5, -27.99); its top touches y = -W).
- **g**: `_bowl()`, `_line(W, -W, W, TAIL_Y)`, `_arc(R, TAIL_Y, R, 0, P)` (half circle, ends at (0, TAIL_Y) pointing up; bottom at y = DESCENDER).
- **y**: `make_logo.glyph_pieces("u")`, `_line(W, -R, W, TAIL_Y)`, `_arc(R, TAIL_Y, R, 0, P)`. `_tail(stem_top)` keeps serving g and y with the new hook end `P`.
- **j**: `_line(SMALL_R, -W, SMALL_R, DESCENDER - SMALL_R)`, `_arc(0, DESCENDER - SMALL_R, SMALL_R, 0, 0.5 P)` (ends at (0, DESCENDER) pointing left), `_dot(SMALL_R, DOT_Y)`.
- **l**: `_line(0, -ASCENDER, 0, -SMALL_R)`, `_arc(SMALL_R, -SMALL_R, SMALL_R, P, 0.5 P)` (the loadouts icon's foot: ends at (SMALL_R, 0) pointing right).
- **s** (width `2 * SMALL_R` = 18): `_line(2 SMALL_R, -W, 0, -W)`, `_line(0, -W, 0, -R - SMALL_R)`, `_arc(SMALL_R, -R - SMALL_R, SMALL_R, P, 0.5 P)`, `_arc(SMALL_R, -R + SMALL_R, SMALL_R, 1.5 P, 2 P)`, `_line(2 SMALL_R, -R + SMALL_R, 2 SMALL_R, 0)`, `_line(2 SMALL_R, 0, 0, 0)`. Square outer corners, the middle an S of two small quarter arcs meeting at (SMALL_R, -R).

Every glyph keeps the box rule `0 <= x <= glyph_width(ch)` (maxima: e 25.61 of W, f and r 22.5 of 22.5, s 18 of 18, j and l 9 of 9) and starts at x = 0.

### Equidistant layout

For one line: walk `text`; a run of k spaces closes the current word. For the first glyph x = `origin_x`. For a glyph `ch` after a run of k >= 1 spaces: x = `right + k * SPACE + (k + 1) * LETTER_GAP`, where `right` = max over all earlier placed glyphs g of `x_g + glyph_width(g)` (the same distance today's layout puts between two boxes). For any other glyph (same word as at least one earlier glyph):

x = max over earlier glyphs g of the same word, over p in `glyph_points(g)`, q in `glyph_points(ch)` with |p.y - q.y| < `LETTER_GAP`, of `x_g + p.x - q.x + sqrt(LETTER_GAP^2 - (p.y - q.y)^2)`;

if no pair qualifies, x = `right_word + LETTER_GAP` with `right_word` the max of `x_g + glyph_width(g)` over the word's earlier glyphs. This is the smallest x at which every sample of `ch` is at least `LETTER_GAP` from every sample of the word's earlier glyphs while lying to their right; the maximising pair is exactly `LETTER_GAP` apart. Total = max over placed glyphs of `x_g + glyph_width(g)` minus `origin_x`.

Engineering note: a naive double loop over all sample pairs is exact but slow for the tests' 29 x 29 pair sweep. Bucket each glyph's samples by `floor(y / LETTER_GAP)` and compare only neighbouring buckets; the result must be identical (same max). Keep the module stdlib only.

Measured (`font-refine-1`, `font-refine-2`, `font-refine-3`; BASE `9e9e213` for round 1, `c8f2811` for rounds 2 and 3; sanity lines passed: today's "oo" closest distance 12.605 against 12.6 (sampling), the kerned "oo" advance 42.595 against 42.6, the round-1 alphabet width reproduced as 1011.2 in round 2, the round-2 width 1021.0 in round 3):
- every arc radius in a-z is 15 or 9 (RADII "none" outside);
- every neighbouring pair inside a word has closest sampled centre-line distance 12.60 (min = max = 12.60 over the alphabet, the pangram, "unbound", "flag carrier");
- "unbound" keeps today's width 285.6 = 7 W + 6 `LETTER_GAP` (every pair of the wordmark meets at vertical extremes);
- alphabet width with the l foot: 1021.0 (today 1042.5). These widths are illustrations, not a contract.

The probes kerned against the last three glyphs of the word; the plan kerns against every earlier glyph of the word, which can only differ when a glyph four or more places back binds (not the case for any measured text).

### Public API sketch

```python
SMALL_R = 0.3 * W
DESCENDER = W

def glyph_pieces(ch):
    r"""\brief The centre-line pieces of `ch` in letter space (make_logo's piece format).
    \pre ch is one character of CHARS; anything else raises KeyError.
    \detail "o", "n", "u", "b", "d", "U" return make_logo.glyph_pieces(ch) unchanged; " " returns
    []. Glyph rules, which every char of CHARS except " " meets: every arc piece has radius R or
    SMALL_R (within 1e-9); every sample of glyph_points(ch) has 0 <= x <= glyph_width(ch)
    (within 1e-9) and -ASCENDER <= y <= DESCENDER, except that the logo's "U" rises to its own
    cap height, y = -make_logo.CAP_LEFT; letters "bdfhkl" reach y = -ASCENDER and "gjpqy"
    reach y = DESCENDER (a sample within SAMPLE_STEP of it); "acemnorsuvwxz" stay within
    -W <= y <= 0; "i" and "j" carry a dot (a zero-length line piece) at y = -1.5 W; "." is one
    dot at (0, 0). Shapes: "j" and "l" end in a quarter arc of radius SMALL_R ("j" ending at
    (0, DESCENDER), "l" at (SMALL_R, 0)); "s" uses only radius SMALL_R and otherwise
    horizontal and vertical lines; "g" and "y" end in a half arc of radius R about
    (R, DESCENDER - R) from angle 0 to pi; "f" and "r" carry an arc of radius R from angle pi
    to 5 pi / 3 (30 degrees past the top); "f"'s crossbar at y = -W runs from x = 0 to x = R;
    "e" is the arc of "c" plus one straight line from that arc's upper end to the point of the
    bowl's left side at y = -W / 3."""

def glyph_width(ch):
    r"""\brief The advance box width of `ch`: 0 for "i", "."; SMALL_R for "j", "l"; 2 SMALL_R
    for "s"; 0.75 W for "f", "r", "t"; 2 W for "m", "w"; SPACE for " "; W for every other char
    of CHARS.
    \pre ch is one character of CHARS; anything else raises KeyError."""

def layout(text, origin_x, baseline_y):
    r"""\brief The placed non-space glyphs of one line and its centre-line width, spaced so that
    every glyph is exactly LETTER_GAP from the glyphs before it in its word.
    \pre check_text(text) is None; anything else raises ValueError(check_text(text)).
    \detail Returns (items, total): items is [(ch, make_logo.transform(x, baseline_y, 0))] for
    every char that is not " ", in text order. A word is a maximal run of non-space chars.
    The first glyph has x = origin_x. A glyph after a run of k spaces has
    x = right + k * SPACE + (k + 1) * LETTER_GAP, right = max of (x_g + glyph_width(g)) over
    all earlier glyphs. Any other glyph has the smallest x such that each of its samples
    (glyph_points) is at least LETTER_GAP from each sample of every earlier glyph of its word
    whose y differs by less than LETTER_GAP, and lies right of it: x = max of
    x_g + p.x - q.x + sqrt(LETTER_GAP^2 - (p.y - q.y)^2) over those sample pairs (p of the
    earlier glyph g, q of this glyph); with no such pair, x = (max of x_g + glyph_width(g) over
    the word's earlier glyphs) + LETTER_GAP.
    Consequences: inside a word the smallest sampled centre-line distance from a glyph to all
    earlier glyphs of its word is LETTER_GAP (within 1e-6), so the clear gap is
    LETTER_GAP - STROKE (4.6); "unbound" is placed at origin_x + i * (W + LETTER_GAP).
    total = max of (x_g + glyph_width(g)) over all placed glyphs - origin_x; it does not
    depend on origin_x or baseline_y."""
```

`check_text`, `glyph_points`, `CHARS` keep their contracts.

### Blast radius

- `//tools/logo:alphabet.py`: 3 rdeps (itself, `:alphabet_test`, `:make_title_test`). `//tools/logo:make_title.py`: 2 (itself, `:make_title_test`). No C++ target depends on either.
- Changed files: `tools/logo/alphabet.py` (coder), `tools/logo/alphabet_test.py` (tester). One module (`tools/logo`), about 20 coder turns.

### Derived data

- Committed renders of the alphabet: none (`make_title.py` writes only to paths given on its command line; `generated/` is not committed).
- Title cards grow by `0.25 W` (7.5 letter units, 18 px at 1080p) below the baseline through `BOX_BOTTOM`; `make_title_test` is relational and reads `alphabet.DESCENDER`, so it stays valid.
- Advent title cards (`tools/capture/advent/assemble.py`): re-rendered on the next run; out of scope.
- Logo SVGs, `logo_svg.hpp`, `logo_anim_svg.hpp`, `app_icon_shape.hpp`: untouched, `make_logo_check_test` and `make_logo_anim_check_test` stay green.
- STATUS version block, snapshot, kernel hash: not touched.

## Acceptance criteria

1. `tools/logo/alphabet.py` defines `SMALL_R = 0.3 * W` and `DESCENDER = W`; every arc piece of every char of CHARS has radius `R` or `SMALL_R` (`alphabet_test`).
2. e, f, g, j, l, r, s, y are built from exactly the pieces listed under Design "Glyphs"; every other char's pieces equal today's (`git diff` of `_PIECES`).
3. `glyph_width` returns the widths of the API sketch; the box rule, ascender, descender and x-height band rules of `glyph_pieces`' docstring hold for every char of CHARS (`alphabet_test`).
4. `layout` follows the equidistant rule: for every ordered pair of glyphs l, r of CHARS without " ", `layout(l + r)` puts r so that the smallest sampled centre-line distance between them is `LETTER_GAP` within 1e-6 (`alphabet_test`).
5. `layout("unbound", x0, y0)` places glyph i at `x0 + i * (W + LETTER_GAP)` (`alphabet_test`).
6. `bazel test //tools/logo/...` passes, including the unchanged `make_logo_check_test`, `make_logo_anim_check_test` and `make_title_test`; `alphabet_test` runs in under 60 s.
7. `python3 tools/logo/make_title.py "grey jelly fish" generated/titles/refine.png` exits 0 at 1920x1080 and with `--size 1280x720`.

## Test contract

The tester works from `alphabet.py`'s docstrings and these lines; `make_title_test` stays as is unless a test pins an old width (none does today).

- `glyph_pieces(ch)`:
  - Classes: logo letters (o n u b d U, equal `make_logo.glyph_pieces`), refined letters (e f g j l r s y), unchanged others, "." and " ".
  - Radius rule over all of CHARS: each arc radius is `R` or `SMALL_R`; at least one glyph uses each (j, l, s use `SMALL_R`).
  - Shape statements of the docstring, one assertion each: j's and l's last arc radius `SMALL_R` and end points; s's arcs all `SMALL_R` and every line horizontal or vertical; g's and y's half arc about `(R, DESCENDER - R)` from 0 to pi; f's and r's arc from pi to 5 pi / 3; f's crossbar from (0, -W) to (R, -W); e's arc equals c's arc and its line runs from that arc's upper end point to a point on the bowl circle (distance R from (R, -R) within 1e-9) at y = -W / 3 with x < R.
  - Bands: box rule, ascender/descender reach, x-height band (as today, with the new `DESCENDER`).
  - Violation: a char outside CHARS ("G", "1", ",", "", "ab") raises KeyError.
- `glyph_width(ch)`: each documented class; KeyError outside CHARS.
- `layout(text, ox, by)`:
  - Pair sweep: every ordered pair of non-space glyphs; closest sampled distance equals `LETTER_GAP` within 1e-6 (not merely >=).
  - Three-glyph words where an earlier glyph could bind (e.g. "f.i", "rri", "ljl"): the smallest distance from the third glyph to both earlier glyphs is `LETTER_GAP` within 1e-6 and neither is below `LETTER_GAP - 1e-9`.
  - Spaces: in "a b" and "a  b" the second glyph's x equals `ox + glyph_width("a") + k * SPACE + (k + 1) * LETTER_GAP` for k = 1, 2.
  - "unbound" at `ox + i * (W + LETTER_GAP)`; items are the non-space chars in order; the first item at `ox`; total independent of origin; total = rightmost `x + glyph_width` minus `ox`.
  - Violations: "", " a", "a ", "aGb" raise ValueError with `check_text`'s message.
- Smoke: `make_title.title_svg("grey jelly fish", "in unbound", 1920, 1080)` returns an SVG and `title_layout` keeps its documented relations (centred title, tagline right-aligned, block centred) with the new `DESCENDER`.
- Do not test: exact widths of whole lines other than "unbound", the numeric slope of e's line, the 30 degree constant as a literal beyond the stated angle 5 pi / 3, rendering pixels, piece order beyond `glyph_points` sampling pieces in turn.

## Playtest steps

- P-REP-47 Refined lettering. Run `python3 tools/logo/make_title.py "grey jelly fish" generated/titles/refine.png`, the same with `--size 1280x720 generated/titles/refine720.png`, and `python3 tools/logo/make_title.py "unbound" generated/titles/unbound.png --tagline ""`. Compare with the approved boards `generated/probe/font-refine-2/font_board.png` (l foot, s, g, y, spacing) and `generated/probe/font-refine-3/font_board.png` (last row: the e). Correct: only two curve sizes visible; e is the c with a slanted inner stroke down to the left; f's crossbar only right of the stem; f and r hook 30 deg past the top; s square outside with a small S in the middle; g and y end in a half circle as wide as the o; l ends in the small foot; every letter the same closest distance to its neighbour; "unbound" spaced as the logo wordmark. Wrong: a letter touching its neighbour, a descender cut by the card edge, a bowl of a third size. Over-corrected: straight-stem runs ("lily") so open they read as separate words.

## Sequencing

1. `alphabet.py` constants and widths: add `SMALL_R`, set `DESCENDER = W`, update `_WIDTHS`; the docstring of `glyph_width`. Builds and runs on its own (old tests on widths of j r s fail until step 4; that is the tester's).
2. New pieces for e f g j l r s y in `_PIECES` (and `_tail`'s hook end `P`); `glyph_pieces`' docstring per the API sketch.
3. `layout` per the equidistant rule with the bucketed pair search; module and `layout` docstrings per the API sketch.
4. (Tester) `alphabet_test.py` rewritten from the new docstrings.

Disjoint from every other open plan's files (`tools/logo/alphabet*.py` only); runs in parallel with anything.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`generated/probe/font-refine-1..3/`, BASE `9e9e213` / `c8f2811`) with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-REP-47 is next after P-REP-46); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared header; the plan fits the size limit.
- [x] Simulation invariants: not touched (offline Python tool).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
