# PLAN-advent-08-compose: lesson.py pointers, attention boxes and design-note segments

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-learning-arm-slot.md; runway `docs/plans/PLAN-RUNWAY-advent-learn.md`, piece L-08-compose
Concept sources: none (video tooling; the texts come from `guidance/unbound - loadout.csv` row "very special: the arm slot" through the lesson file, not through this plan)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 08 needs four things from `tools/capture/advent/lesson.py`:
- an arrow in the info column that points left at a row of the HUD's weapon list ("<- flag replaces equipped", "<- slugs regenerate like grenades");
- a frame drawn around a key cap for a moment, to draw the viewer's eye to it;
- a **design note** card: text on the top half, two clips side by side on the bottom half;
- the same card again after the summary, before the ad.

This plan adds them to the lesson format, so the scene and assembly plans of 08 (and later videos) only write `lesson.json`.

## Scope

- In:
  - `pointers` on split segments;
  - `boxes` on split segments;
  - a third segment kind `design` (text card plus two clips);
  - a top-level `coda`: 1–2 design segments after the summary;
  - `LESSON.md` documenting all four;
  - the length formula and the edit list covering them.
- Out:
  - any capture, track or `lesson.json` for 08 (the scene and assembly pieces);
  - pointers or boxes on grids or design segments;
  - fading a box in or out;
  - a logo-lettering heading on the design card (it uses the panel's plain font);
  - changing `outro`; a lesson has an `outro` or a `coda`, not both.

## Current state

`tools/capture/advent/lesson.py` (980 lines; doc `tools/capture/advent/LESSON.md`; targets `//tools/capture/advent:lesson`, `:lesson_test`, `:lesson_smoke_test`):
- Segment kinds:
  - `_check_segment`: exactly one of `split`, `grid`;
  - `common = ("point", "body")`; optional `note`, `hold_ms` and (split only) `marks`.
- Helpers (all raise `LessonError`):
  - `_keys` raises "`<where>: unknown key '<k>'`" and "`<where>: <k> is required`";
  - `_require` raises "`<where>: <key> must be <what>`";
  - `_object` raises "`<where>: must be an object`".
- `panel_svg(point, count, keyword, body, note)` draws the 384 × 1080 panel.
  - `_panel_lines` returns the placed lines; `placed[-1][3]` is the last baseline, checked against `PANEL_BOTTOM` (1040).
  - Panel text sits at `PANEL_X` 28 and is 328 px wide (`PANEL_TEXT_W`).
- Marks are overlaid in `_segment_command` (`overlay ... enable='gte(t,a)*lt(t,b)'`), times in the capture clock relative to `in_ms`.
- `_runs` counts maximal runs of equal `point`.
  - `expected_length_ms` = `logo_ms + title_ms + sum(segments) + summary_ms + ad_ms - (runs + 3) * fade_ms`;
  - an outro adds `title_ms + sum(clips) - 2 * fade_ms`.
- `build_edit` fades the title, the first segment, each segment whose point differs from the previous one, the summary, the outro title and first outro clip, and the ad.
- `_segment_uses`, `_played_ms` and `_segment_ms` know split and grid.
- Grid tiles are fitted with `_fit(508, 356)` and padded to 512 × 360 (2 px black border).
- `text_width(text, px, bold)` uses the Noto Sans advance tables.
- Colours: `GREEN` `#8fd6a0`; note grey `#b0b8c0`; counter grey `#808890`.

Text widths measured with `text_width` for the draft's texts:
- "flag replaces equipped" is 278 px at 26 px;
- "slugs regenerate like grenades" is 377 px, so a pointer text needs two lines;
- the widest design line, "not an option on outbound routes: impulse grenades, rubber grenades", is 1271 px at 38 px.

Issues near this code: 26-12-10-03 (segment frame rounding), 26-12-11-04 (grid rows out of step), 26-12-11-07 (speed mark has no dark rim). This plan touches none of them.

## Design

All in `lesson.py` and `LESSON.md`; no new module, no new dependency.

**Pointers** (split only, optional `pointers`): a list of 1–2 `{"y": int, "text": text | [text, text]}`.
- `y` is the frame row (0–1079) the arrow points at. A 1536 × 1080 capture fills the video area 1:1, so `y` is the row's centre measured on a capture still.
- Drawn on the panel, in GREEN:
  - a filled triangle with its tip at panel (0, y) and its base at x 14, from y − 8 to y + 8;
  - a 2 px line from x 0 to x 36 at y.
- The text is white (`#ffffff`), 26 px regular, at x 44. Its first baseline is y + 9 and further lines follow at a 32 px pitch. Each line is at most `POINTER_TEXT_W` = 384 − 44 − 12 = 328 px wide and is never wrapped. A string is one line; a list is 1–2 lines.
- Checks:
  - `y` is an integer;
  - y ≥ last panel baseline + 41 (the text's top, y − 17, stays 24 px under the panel text);
  - the pointer's last baseline is ≤ 1040;
  - pointers are in increasing `y`, each `y` ≥ the previous pointer's last baseline + 41.

**Boxes** (split only, optional `boxes`): a list of 1–8 `{"x","y","w","h","from_ms","to_ms"}` integers.
- Frame pixels, inside the video area: x ≥ 0, y ≥ 0, w ≥ 8, h ≥ 8, x + w ≤ 1536, y + h ≤ 1080.
- Times are as for marks: `in_ms ≤ from_ms < to_ms ≤ out_ms`, in the capture's clock. Boxes may overlap in time and space.
- Each is drawn after the area is padded and before the marks and the panel: an outline of thickness 4 px in GREEN (`drawbox=x=X:y=Y:w=W:h=H:color=0x8fd6a0:t=4:enable='gte(t,a)*lt(t,b)'`, with a, b relative to `in_ms` as for marks).
- The hold never shows a box (`to_ms ≤ out_ms`).

**Design segments** (kind key `design`; the name `note` is taken by the split's sub-note):
```json
{"design": {"heading": "design note",
            "lines": ["arm holds all advanced mobility + flagplay options",
                      {"text": "no grapple cap", "level": 1, "accent": "... except shenanigans"}]},
 "left":  {"file": "a.mp4", "in_ms": 100},
 "right": {"file": "b.mp4", "in_ms": 100},
 "duration_ms": 5000, "hold_ms": 0}
```
- Keys: `design`, `left`, `right` and `duration_ms` (a positive integer) are required; `hold_ms` is optional. No `point`, `body`, `note`, `marks`, `pointers` or `boxes`.
- `design` has a required `heading` (a text) and `lines`: 1–6 entries. Each entry is a text (level 0), or an object with `text` (required), `level` (0 or 1, default 0) and `accent` (an optional text).
- `left` and `right` are `{"file", "in_ms"}`, checked like a grid tile. Each plays `[in_ms, in_ms + duration_ms)`.
- Layout, 1920 × 1080, black:
  - top half (`design_<k>.png`, 1920 × 540):
    - heading: 32 px regular, `#808890`, x 160, baseline 90;
    - line 0: baseline 170. Each later line's baseline is the previous one plus 64 when the new line is level 0, or 54 when it is level 1;
    - level 0: 48 px bold, white, at x 160;
    - level 1: a `-` at x 200, then the text at x 240, both 38 px regular; the dash is `#b0b8c0`, the text white;
    - `accent`: same size and weight as its line, in GREEN, starting at the text's x + `text_width(text)` + `text_width(" ")`.
  - bottom half: `left` in the cell (0, 540) and `right` in (960, 540), each fitted to 956 × 536 and padded to 960 × 540 (2 px black border), like grid tiles.
  - Audio: `left`'s file, or silence when it has none.
- Checks:
  - the last line's baseline is ≤ 500;
  - every line's right end (accent included) is ≤ 1760;
  - the heading's width is ≤ 1600.

Line-width check: the draft's texts at their levels (1201 px at 48 px bold for level 0 from x 160; 1271 px at 38 px for level 1 from x 240) end at 1361 and 1511, inside 1760.

**Joins and placement:**
- A design segment in `segments` is a run of its own: `_runs` counts a segment as starting a run when it is the first, when it or the previous segment is a design segment, or when its point differs. So it fades in, and the segment after it fades in.
- `coda` (top level, optional) is a list of 1–2 design segments. They play after the summary, each faded in, and the ad fades in after them.
- A lesson with both `outro` and `coda` is refused: "`lesson: outro and coda exclude each other`".

**Length:**
```
length = logo_ms + title_ms + sum(segments) + summary_ms + ad_ms - (runs + 3) * fade_ms
       [+ outro as today]
       + sum(coda segments) - len(coda) * fade_ms
```
A design segment lasts `duration_ms + hold_ms`.

**Files in `--work`:**
- `design_<k>.png` for segment k (1-based);
- `coda_design_<j>.png` and `coda_<j>.mp4` for coda entry j (1-based).

`assembly.json` and `--dry-run` list the coda clips. Captures used by a design segment or a coda entry join the missing and too-short checks with end `in_ms + duration_ms`. A design or coda segment not longer than `fade_ms` is refused like a short segment ("`lesson: coda[<j>] is <m> ms, not longer than fade_ms`", j 0-based).

### Public API sketch

```python
def load_lesson(path, point_limit=POINT_LIMIT):
    r"""\brief The lesson file at `path`, checked, as a dict.
    \detail (existing rules) plus:
      - a segment has exactly one of "split", "grid", "design" (else "<where>: exactly one of
        split, grid, design");
      - split: optional "pointers" (1..2, see LESSON.md "Pointers") and "boxes" (1..8, see
        "Boxes"); a grid or design segment with either is "<where>: unknown key '<k>'";
      - design: required "design", "left", "right", "duration_ms"; optional "hold_ms";
        "design" requires "heading" and "lines" (1..6 entries, each a text or {"text",
        "level" 0|1, "accent"}); the layout checks of LESSON.md "Design segments";
      - top-level optional "coda": a list of 1..2 design segments, where "coda[<j>]"; with
        "outro" also present: "lesson: outro and coda exclude each other".
    Errors name the first violation with the where-prefixes segments[i].pointers[j],
    segments[i].boxes[j], segments[i].design, segments[i].design.lines[j], segments[i].left,
    segments[i].right, coda[j] (and coda[j].design... below it)."""

def panel_svg(point, count, keyword, body, note, pointers=()):
    r"""\brief The 384x1080 info panel of one split or grid segment as an SVG string.
    \detail (existing) plus, for each pointer {"y", "text"}: a #8fd6a0 triangle (0,y), (14,y-8),
    (14,y+8), a 2 px #8fd6a0 line from x 0 to x 36 at y, and the text's lines (one for a
    string, the list's in order) at x 44, 26 px, #ffffff, first baseline y + 9, pitch 32.
    \pre the texts and pointers passed load_lesson's checks. Pure."""

def design_svg(design):
    r"""\brief The 1920x540 top half of a design segment as an SVG string.
    \detail Black; heading 32 px #808890 at (160, 90); lines from baseline 170, +64 before a
    level-0 line, +54 before a level-1 line; level 0 48 px bold #ffffff at x 160; level 1 a "-"
    at x 200 in #b0b8c0 and the text at x 240, 38 px regular #ffffff; an accent in #8fd6a0, same
    size and weight, at the text's x + text_width(text) + text_width(" "). sans-serif.
    \pre `design` passed load_lesson's checks. Pure."""

def expected_length_ms(timing, lesson, segment_ms, coda_ms=()):
    r"""\brief (existing formula, runs as in LESSON.md: a design segment is a run of its own)
    + sum(coda_ms) - len(coda_ms) * fade_ms.
    \pre segment_ms as before (a design segment: duration_ms + hold_ms); coda_ms[j] is coda
    entry j's duration_ms + hold_ms, empty without a coda. Pure."""

def build_edit(timing, lesson, segment_ms, assets, coda_ms=()):
    r"""\brief The clip_edit list of the timeline.
    \detail (existing order) with design segments joined like a point change (faded in, and the
    next segment faded in); after the summary (and instead of an outro) each coda entry j as
    {"file": assets["coda_<j>"], "in_ms": 0, "out_ms": coda_ms[j-1], "audio": true}, faded
    ("xfade_ms" fade_ms, "transition" "black"); then the ad, faded. Its length equals
    expected_length_ms(timing, lesson, segment_ms, coda_ms).
    \pre assets has "coda_<j>" for every coda entry. Pure."""
```

### Blast radius

`//tools/capture/advent:lesson` has 3 dependents (`:lesson_test`, `:lesson_smoke_test`, `//:smoke`). No C++ header is touched. Size: 2 files (`lesson.py`, `LESSON.md`), 1 module (tools), about 60 coder turns.

### Derived data

None. Videos 06 and 07 use neither new key, and their `lesson.json` files load and render unchanged. The length formula is unchanged for lessons without design segments or a coda.

## Acceptance criteria

- `tools/capture/advent/06/lesson.json` and `07/lesson.json` load unchanged. For both, `build_edit(..., coda_ms=())` equals `build_edit` called without `coda_ms`, and `expected_length_ms` with no `coda_ms` is the pre-plan formula (a `lesson_test` case loads both files).
- `LESSON.md` documents `pointers`, `boxes`, design segments and `coda`, with every number of "Design" and the new length formula.
- A lesson with a split carrying a pointer and a box, a design segment and a one-entry coda renders. In the result:
  - the pointer's triangle tip is at frame x 1536, y as given;
  - the box is drawn only within its time span;
  - the design segment has its text on the top half and the two clips side by side on the bottom half;
  - the coda plays between the summary and the ad.
  The smoke test checks the file's length against `expected_length_ms` and the frame size with ffprobe.
- `tools/run_tests.sh` passes.

## Test contract

`load_lesson`, each class with the where-prefix of its error:
- **pointers**:
  - valid with one and with two pointers;
  - text as a string and as a list of two lines;
  - a line of `POINTER_TEXT_W` px is accepted and one 1 px wider is refused (build the texts with `text_width`, not literals);
  - y = last panel baseline + 41 is accepted and + 40 refused;
  - a last pointer baseline of 1040 is accepted and 1041 refused;
  - two pointers out of order, or closer than the rule, are refused;
  - 0 or 3 pointers are refused;
  - `pointers` on a grid is refused.
- **boxes**:
  - valid at the video area's edges (x + w = 1536, y + h = 1080) and refused 1 px past either;
  - w or h of 8 accepted and 7 refused;
  - `from_ms` = `in_ms` and `to_ms` = `out_ms` accepted; `from_ms` < `in_ms`, `to_ms` > `out_ms` and `from_ms` ≥ `to_ms` refused;
  - 0 or 9 boxes refused;
  - a non-integer field refused.
- **design**:
  - a missing `left`, `right`, `duration_ms`, `heading` or `lines` is refused;
  - 0 or 7 lines refused;
  - level 2 refused;
  - an unknown key in a line object refused;
  - a non-ASCII accent refused;
  - the last baseline at 500 accepted and past it refused (built from level-0 and level-1 counts);
  - a level-1 line whose accent ends at 1760 is accepted and at 1761 refused;
  - `point`, `body` or `marks` on a design segment refused.
- **coda**:
  - 1 and 2 entries accepted, 0 and 3 refused;
  - a split inside `coda` refused;
  - `coda` with `outro` refused with the documented message.
- `_runs` / `expected_length_ms`:
  - split p1, design, split p1 counts 3 runs;
  - with a coda of lengths [a, b] the length grows by a + b − 2 · fade_ms;
  - `build_edit`'s summed clip lengths minus its fades equal `expected_length_ms` for lessons with and without design segments and a coda;
  - every clip after a design segment carries the fade.
- `panel_svg`: with a pointer, the SVG holds a polygon whose first point is (0, y) and a text at y + 9. `design_svg` places line k's baseline by the rule (assert the relation, not a list of literals).
- `main --dry-run` with a coda lists `coda_1` after the summary and before the ad. A missing coda capture exits 3 naming it.
- Smoke (`lesson_smoke_test`, real ffmpeg): a lesson with one split carrying a pointer and a box, a design segment and a one-entry coda builds; length and size are as in the acceptance criteria.
- Not tested: pixel colours, glyph shapes, exact SVG strings.

## Playtest steps

`P-REP-76` Lesson pointers, boxes and design cards (`bazel test //tools/capture/advent:lesson_smoke_test --test_output=errors`, then open `lesson.mp4` from `bazel-testlogs/tools/capture/advent/lesson_smoke_test/test.outputs/outputs.zip`):
- Correct:
  - in the split with the pointer, a green arrow at the column's left edge points left into the video, with white text beside it, clear of the panel text above;
  - the green box appears and disappears with hard cuts at its times, 4 px thick, fully inside the video area;
  - the design card shows grey "design note" over large white text on the top half, a dashed sub-line with a green accent after it, and two clips side by side on the bottom half with thin black borders;
  - the coda card comes after the summary and before the ad, faded in and out.
- Wrong:
  - the arrow drawn inside the video area or detached from the column edge;
  - the box visible during the hold;
  - text running past the right margin;
  - clips stretched out of their aspect.
- Over-corrected: the arrow or box so heavy it covers the HUD row it points at.

Supersedes none (P-REP-65 stays: it covers the base layout).

## Sequencing

1. `load_lesson` checks for `pointers`, `boxes`, `design` and `coda`, plus `POINTER_TEXT_W` and the layout constants. Rendering ignores the new keys until step 3; the tree stays green because no shipped lesson uses them.
2. `panel_svg` pointers, `design_svg`, `_runs`, `expected_length_ms` and `build_edit` with `coda_ms`; `_segment_uses` and `_played_ms` for design segments.
3. `main` and `_segment_command`: boxes as `drawbox`, the design segment's ffmpeg command (two fitted cells via `hstack`, the PNG via `vstack`), the coda renders, the missing and short checks, `--dry-run`.
4. `LESSON.md`.

Disjoint from `PLAN-advent-08-keys.md` (C++ only); the two can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (layout only; widths measured with `text_width`); derived data listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
