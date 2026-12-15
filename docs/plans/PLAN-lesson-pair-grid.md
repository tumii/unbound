# PLAN-lesson-pair-grid: two-tile grids and blank panel lines in lesson.py

Status: ready
Pair: low
Backlog source: docs/backlog/advent-learning-improve-10.md ("both show first person scenes (2x1 layout, i.e., disc and shuriken side by side and playing simultaneously)"; the "in every size" note list with an empty line `""` before "other stats remain")
Concept sources: none (video tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three plans for the video-10 rework. It is independent of `PLAN-scene-aim-hold.md`, and `PLAN-advent-10-rework.md` waits for it.

## Goal

Video 10's new "main line alts" point compares two first-person captures side by side, and its "in every size" note needs an empty line between two groups. `lesson.py` supports neither today: grids are 4, 9 or 16 tiles, and every listed line must be non-blank text.

## Scope

- In:
  - a 2-tile grid (2 columns × 1 row), with the same tile rules as the other grids (`U`, `still`, audio from the first playing tile);
  - an empty string `""` allowed as a blank line inside a listed `body` or `note`;
  - `LESSON.md` updated for both.
- Out:
  - other grid shapes;
  - blank lines in summary, design or pointer texts;
  - any change to video 10's `lesson.json` (that is `PLAN-advent-10-rework.md`).

## Current state

- `tools/capture/advent/lesson.py`:
  - `GRID_COUNTS = (4, 9, 16)`;
  - `_grid_size(count)` returns `n, 1536 // n, 1080 // n` for square grids;
  - `grid_tile_rects(count)` (public, documented, raises `ValueError` outside `GRID_COUNTS`);
  - `_check_segment` refuses other counts with "`<where>: grid must be a list of 4, 9 or 16 tiles`";
  - `_segment_command` builds the xstack layout from `_grid_size` (`cell_w * (i % n)`, `cell_h * (i // n)`), and fits each tile into `cell − 4` with `_fit` (`force_original_aspect_ratio=decrease`, padded centred, black).
- Listed text: `_check_field` requires `1 <= len <= LINE_LIMIT` (6), each entry passing `_text` (printable ASCII, not only spaces), and each entry no wider than 328 px. `_panel_lines` places every entry at its pitch. `panel_svg` emits one `<text>` per entry.
- Tests: `tools/capture/advent/lesson_test.py`, `lesson_smoke_test.py` (`//tools/capture/advent:lesson_test`, `:lesson_smoke_test`).
- Docs: `tools/capture/advent/LESSON.md` ("The lesson file", "Layout").

## Design

All changes are in `lesson.py` and `LESSON.md`.

- Grid shape: `_grid_size(count)` returns `(cols, rows, cell_w, cell_h)`: `2 → (2, 1, 768, 1080)`, `4 → (2, 2, 768, 540)`, `9 → (3, 3, 512, 360)`, `16 → (4, 4, 384, 270)`. Tile i sits at column `i % cols`, row `i // cols`. `GRID_COUNTS = (2, 4, 9, 16)`. The two-tile content boxes are `(2, 2, 764, 1076)` and `(770, 2, 764, 1076)`. A 1536×1080 capture is fitted to 764×537 inside its box and centred vertically, with black above and below (the developer's choice: 16:9 tiles, centred). Every other code path (still, U, audio, hold) is shared with the existing grids.
- Refusal text becomes "`<where>: grid must be a list of 2, 4, 9 or 16 tiles`".
- Blank lines: in a listed `body` or `note`, an entry may be exactly `""`. The list still holds 1 to 6 entries, blanks included. The first and last entries must be texts (`_text`). A blank entry takes its pitch like any line and draws nothing: no `<text>` element in `panel_svg`. The width check skips it. A list that breaks these rules is refused with the existing message, now reading "`<where>: <key> must be a text or a list of 1 to 6 lines, blank lines only between texts`". A string entry made only of spaces stays refused.
- The panel's bottom check and the pointer placement still use the last placed baseline, which is now always a text line.

### Public API sketch

```python
GRID_COUNTS = (2, 4, 9, 16)

def grid_tile_rects(count):
    r"""\brief The content box (x, y, w, h) of every tile of a `count`-tile grid in the
    1920x1080 frame, row-major.
    \pre count is 2, 4, 9 or 16; any other value (including a bool) raises ValueError.
    \detail (cols, rows) = (2, 1), (2, 2), (3, 3), (4, 4) for count 2, 4, 9, 16;
    cell_w = 1536 // cols, cell_h = 1080 // rows; tile i has x = cell_w * (i % cols) + 2,
    y = cell_h * (i // cols) + 2, w = cell_w - 4, h = cell_h - 4. So 2 -> 764 x 1076 boxes side
    by side, 4 -> 764 x 536, 9 -> 508 x 356, 16 -> 380 x 266. The boxes lie inside the
    1536 x 1080 video area, do not overlap, and are separated by 4 px of black. A tile's content
    is fitted into its box keeping its aspect and centred; the rest of the box is black."""

def load_lesson(path, point_limit=POINT_LIMIT):
    r"""... (unchanged, except:)
    a grid is a list of 2, 4, 9 or 16 entries (else "<where>: grid must be a list of 2, 4, 9 or
    16 tiles"); a listed body or note is 1 to 6 entries, each a text no wider than 328 px at its
    size or exactly "" (a blank line), the first and the last a text (else "<where>: <key> must
    be a text or a list of 1 to 6 lines, blank lines only between texts")."""

def panel_svg(point, count, keyword, body, note, pointers=()):
    r"""... (unchanged, plus:) a "" entry of a listed body or note takes its line's place and
    pitch and emits no <text>."""
```

### Blast radius

- `//tools/capture/advent:lesson`: 4 reverse dependencies (its own tests and the binary). Python only. Video 06–09 lessons are unaffected because they contain no `""` and no 2-tile grid.
- Size: 2 files (`lesson.py`, `LESSON.md`), 1 module, about 20 coder turns.

### Derived data

None. Rendered videos change only when re-rendered, and no existing lesson uses the new forms.

## Acceptance criteria

- `grid_tile_rects(2) == [(2, 2, 764, 1076), (770, 2, 764, 1076)]`, and the results for 4, 9 and 16 are unchanged.
- A lesson with a 2-tile grid loads, and `--dry-run` reports the same length rule as for any grid.
- A lesson with `"note": ["a", "", "b"]` loads. One with `["", "a"]`, `["a", ""]`, `[""]` or `["a", " ", "b"]` is refused with the new message.
- `python3 tools/capture/advent/lesson.py 06 --dry-run` through `09 --dry-run` still pass.
- `LESSON.md` describes the 2-tile grid (layout row, boxes) and the blank line rule.
- `tools/run_tests.sh` is green.

## Test contract

- `grid_tile_rects`:
  - classes count 2, 4, 9, 16 (boxes inside the video area, non-overlapping, 4 px gaps, row-major order);
  - invalid counts 0, 1, 3, 5, 8, `True` raise `ValueError`;
  - for 2, both boxes have the full video height minus 4 and half the width minus 4.
- `load_lesson`:
  - grid lengths 1, 2, 3, 4 (2 and 4 accepted, 1 and 3 refused with the new text);
  - a 2-tile grid with a `U` tile and with a `still` tile accepted;
  - listed lines: blank in the middle accepted; blank first, blank last, all blank, or a spaces-only entry refused;
  - 6 entries including one blank accepted, 7 refused;
  - a blank entry never trips the width check.
- `panel_svg`: a body `["a", "", "b"]` gives two `<text>` elements for the body, the second at the baseline of the third line (2 pitches below the first).
- Smoke: a two-tile-grid segment rendered by the existing smoke harness from two synthetic 1536×1080 clips. A frame of the output has the clip content in both halves of the video area, and black above y ≈ 271 and below y ≈ 809 inside each box. Assert by relation: content rows centred in the box, with 537 ± 2 rows.
- Do not test colours, font sizes or the exact ffmpeg filter string.

## Playtest steps

None. Video 10's step covers how it looks.

## Sequencing

1. `lesson.py`: `_grid_size` and its uses, `GRID_COUNTS`, the refusal text, and the docstrings of `grid_tile_rects`/`load_lesson`/`_segment_command`.
2. `lesson.py`: blank lines in `_check_field`, `_panel_lines`/`panel_svg`.
3. `LESSON.md`: both rules.

This plan can run in parallel with `PLAN-scene-aim-hold.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch has `\brief` and `\pre`.
- [x] Numbers sourced (1536×1080 video area, existing cell rule); 764×537 recomputed: 1536·764/1536 = 764 wide, 1080·764/1536 = 537.2 high.
- [x] Current state read from `lesson.py`.
- [x] No geometric premise; derived data none.
- [x] Playtest none, by reason.
- [x] No "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in.
- [x] No sim involvement.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
