# PLAN-lesson-callouts: lesson.py callouts, blackout, table segments; narration on by default

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-19-scoring.md (piece 4 of `docs/plans/PLAN-RUNWAY-advent-19.md`)
Concept sources: none (video tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 19 needs three things lesson.py cannot draw:
- the "+X" score pop-up as large text above the crosshair ("score added as video overlay +X large central above crosshair", draft);
- a black start that fades up into the scene while the capture's own audio (the VR4 call) plays;
- a table of the CTF shared points in the video area ("a table of the shared points instead of a game capture on the main slide").

The developer also decided (2026-12-19) that narration is now the default for lessons, reading the main text (the body; already the narration rule).

## Scope

- In:
  - `callouts` on a split: timed large text centred above the crosshair.
  - `blackout` on a split: black from the segment's start, then a fade up.
  - A `table` segment kind: a rendered table in the video area with the usual info panel.
  - `"narration"` defaults to true. The existing lessons without the key (06, 07, 08, 09, 10) get `"narration": false`, so their renders do not change.
  - `LESSON.md` documents all of it.
- Out:
  - Any change to the narration rules (what is read, timing, mixing), the panel, grids, design cards, summary or assembly.
  - Callouts, blackouts or tables in grids, design segments, outro or coda.
  - Video 19's lesson file (piece 7).

## Current state

- `tools/capture/advent/lesson.py`:
  - `load_lesson` (`:568`) checks the lesson; `_check_segment` (`:467`) accepts `split`, `grid` or `design` and a split's optional `marks`, `pointers`, `boxes`, `spotlights`, `say` (the `_check_boxes` / `_check_spotlights` pattern at `:296`, `:319`).
  - `_segment_command` (`:1260`) builds the split or grid ffmpeg graph: area chain (trim, fit, hold pad) → pad to 1920 × 1080 → spotlights → boxes → marks (PNG overlays with `enable='gte(t,a)*lt(t,b)'`) → panel.
  - `mark_svg` (`:854`) renders an overlay PNG through `rsvg-convert`.
  - `_segment_uses` (`:1175`) lists capture uses; `_played_ms` / `_segment_ms` (`:1188`) give lengths.
  - `_starts_run` (`:891`) decides the fades.
  - `spoken_texts` (`:944`) returns `[]` unless `lesson.get("narration", False)`; a split or grid reads its body's new lines (`_segment_sentences`).
  - `_check_say` (`:449`) refuses `say` without narration (`lesson: say needs narration`).
  - Constants: `GREEN` `#8fd6a0`, `VIDEO_W` 1536, `FRAME_H` 1080, `text_width(text, px, bold)`.
- `tools/capture/advent/LESSON.md`: the format, layout, "Narration" (`"narration": true` optional, default false) and "Order and length".
- Lesson files: `06`, `07`, `08`, `09`, `10/lesson.json` have no `narration` key; `18/lesson.json` has it.
- A 1536 × 1080 capture fills the video area 1:1, so the crosshair sits at frame (768, 540) (LESSON.md "Pointers": the area is 1:1).

## Design

All in `tools/capture/advent/lesson.py` and `LESSON.md`; no new module, no new dependency. Numbers are engineering choices, listed here once.

**Callouts** (split only, optional): `"callouts": [{"text": "+900", "from_ms": 2400, "to_ms": 3400}, ...]`.
- 1 to 8 entries. Times as for boxes: `in_ms <= from_ms < to_ms <= out_ms`, in increasing time, each `from_ms` at least the previous entry's `to_ms`.
- `text`: a text (printable ASCII), at most 1400 px wide at 72 px bold (`text_width`).
- Drawn as `callout_<k>_<j>.png` (1536 × 200, transparent): the text 72 px bold sans, white, with a 6 px black stroke under the fill (`paint-order: stroke`), anchored at its centre x 768, baseline y 160 of the PNG.
- The PNG is overlaid at frame (0, 300), so the baseline is at frame y 460, 80 px above the crosshair centre. It shows while the segment clock is in `[(from_ms − in_ms)/1000, (to_ms − in_ms)/1000)` with hard cuts.
- Drawn after the marks and before the panel; the hold never shows one.

**Blackout** (split only, optional): `"blackout": {"to_ms": 3000, "fade_ms": 500}`.
- `in_ms < to_ms` and `to_ms + fade_ms <= out_ms`; `fade_ms` an integer >= 0.
- The video area is black from the segment's start to `to_ms`, then fades up linearly over `fade_ms`. Implementation: `fade=t=in:st=(to_ms − in_ms)/1000:d=fade_ms/1000` on the area chain after the fit, before the pad; ffmpeg's fade-in draws every frame before `st` black.
- The audio plays unchanged. Boxes, marks and callouts inside the black still draw. The panel never dims.

**Table segments**: `{"table": {"header": [...]?, "rows": [[...], ...]}, "duration_ms": 6000, "point": 2, "body": ..., "note"?: ..., "hold_ms"?: ..., "say"?: ...}`.
- Every row (and the header) has the same number of cells, 2 or 3; `rows` has 1 to 9 entries; each cell is a text.
- Rendered as `table_<k>.png`, 1536 × 1080, black:
  - header row: 26 px regular `#808890` at baseline 190;
  - row r (0-based) at baseline `260 + 80 r` (the last of 9 at 900), 38 px;
  - a 1344 × 2 rule `#303840` at x 96, 52 px above every row's baseline;
  - cells: column 0 left-aligned at x 96, white regular; with 3 columns, the middle one left-aligned at x 760, `#b0b8c0` regular; the last column right-aligned at x 1440, green (`GREEN`) bold.
  - Width limits at 38 px (header cells at 26 px): column 0 at most 1000 px with 2 columns, 620 with 3; the middle 440; the last 300.
- The segment shows the PNG for `duration_ms` plus `hold_ms`, with silence and the panel. It counts as a segment for runs, fades and points like a split. A table segment takes no `marks`, `pointers`, `boxes`, `spotlights`, `callouts` or `blackout` (the unknown-key message).

**Narration default:** `spoken_texts` and `_check_say` read `lesson.get("narration", True)`. A table segment is narrated like a split (its body's new lines, `say` overriding). `"narration": false` keeps the old silent build; `say` or `title_say` with it is refused as before ("lesson: say needs narration"). `06`–`10/lesson.json` get `"narration": false` as their last key.

### Public API sketch

```python
def load_lesson(path, point_limit=POINT_LIMIT):
    r"""(existing Doxygen, plus:)
    A split may carry "callouts" (list of 1..8 {"text": text, "from_ms": int, "to_ms": int})
    and "blackout" ({"to_ms": int, "fade_ms": int}). A segment may be
    {"table": {"rows": list of 1..9 lists of 2 or 3 texts, "header"?: list of the same count},
     "duration_ms": int > 0, "point", "body", "note"?, "hold_ms"?, "say"?}.
    "narration" is optional, default true.
    Errors, first violation (where = "segments[i]"):
      "<where>: callouts must be a list of 1 to 8 callouts";
      "<where>.callouts[<j>]: text must be <TEXT_WHAT>";
      "<where>.callouts[<j>]: text is <w> px wide, over 1400";
      "<where>.callouts[<j>]: from_ms and to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms";
      "<where>.callouts[<j>]: starts before the previous callout ends";
      "<where>.blackout: to_ms and fade_ms must be integers with in_ms < to_ms and to_ms + fade_ms <= out_ms, fade_ms >= 0";
      "<where>: exactly one of split, grid, design, table";
      "<where>.table: rows must be a list of 1 to 9 rows of 2 or 3 texts";
      "<where>.table: every row and the header must have the same number of cells";
      "<where>.table.rows[<r>][<c>]: <text> is <w> px wide, over <limit>" (header: ".table.header[<c>]");
      unknown keys as everywhere ("<where>: unknown key '<k>'")."""

def callout_svg(text):
    r"""\brief The 1536 x 200 transparent SVG of one callout: `text` 72 px bold sans, white fill
    over a 6 px black stroke, text-anchor middle at x 768, baseline y 160.
    \pre text passed load_lesson's callout check. Pure."""

def table_svg(table):
    r"""\brief The 1536 x 1080 black SVG of a table segment's "table", laid out as LESSON.md
    "Table segments" says (header at baseline 190, row r at 260 + 80 r, rules 52 px above each
    row, columns at x 96 / 760 / right edge 1440).
    \pre table passed load_lesson. Pure."""

def spoken_texts(lesson):
    r"""(existing Doxygen, with:) Empty list when lesson has "narration": false; a lesson
    without the key is narrated. A table segment is read like a split."""
```

`_segment_command` gains, in its Doxygen and its graph:
- a table segment's area is its PNG looped (`-loop 1`), at 60 fps, trimmed to the segment length, with silence;
- a split's `blackout` is a `fade=t=in` on the area chain before the pad;
- `callouts` are PNG overlays at (0, 300) after the marks, each enabled over its clock window.

The `main` render writes `table_<k>.png` and `callout_<k>_<j>.png` into the work directory next to the panels. `_segment_uses` lists no capture for a table segment, and `_played_ms` gives its `duration_ms`.

### Blast radius

Python only: `tools/capture/advent/lesson.py` (its tests and `//tools/capture/advent` targets), `LESSON.md`, five lesson files. No C++ target depends on it. Size: 8 files, one module, about 60 coder turns.

### Derived data

- Re-renders of 06–10 stay silent through the pinned `"narration": false`.
- Video 18 already sets the key and is unchanged.
- `lesson_test.py` cases that relied on the old default (no key, so no narration) need the key set; the tester updates them.
- No `generated/` output is invalidated.

## Acceptance criteria

- A lesson with a split carrying two callouts, a blackout and a table segment loads, and `--dry-run` prints an edit list whose table segment lasts `duration_ms + hold_ms`.
- `callout_svg("+2700 (900 x 3)")` contains the text, `text-anchor="middle"`, x 768, y 160, 72 px bold, white fill and a 6 px black stroke.
- `table_svg` of a 3-column, 6-row table places row 5's baseline at 660 and the last column's text anchored at the end (x 1440).
- `_segment_command` for a split with `blackout {to_ms: in+3000, fade_ms: 500}` contains `fade=t=in:st=3.0:d=0.5`. With callouts it contains one `overlay=x=0:y=300` per callout, each with its `enable` window, after the mark overlays and before the panel overlay.
- Each error message listed in the API sketch is produced for its violation (`lesson_test.py`).
- `spoken_texts` of a lesson without `"narration"` is non-empty (title, segments, summary); with `"narration": false` it is `[]`.
- `06`–`10/lesson.json` each end with `"narration": false`, and `python3 tools/capture/advent/lesson.py 06 --dry-run` prints the same edit list as before this plan.
- `LESSON.md` documents callouts, blackout, table segments (layout numbers above), the new drawing order (area with blackout, pad, spotlights, boxes, marks, callouts, panel) and the narration default.

## Test contract

- `load_lesson`:
  - callouts: 1 and 8 accepted, 0 and 9 refused; touching windows accepted, overlapping refused; `from_ms == in_ms` and `to_ms == out_ms` accepted, one ms outside refused; a text 1 px over 1400 refused (find one by `text_width`);
  - blackout: `fade_ms` 0 accepted; `to_ms == in_ms` refused; `to_ms + fade_ms == out_ms` accepted, + 1 refused;
  - table: 1 and 9 rows accepted, 0 and 10 refused; 2 and 3 columns accepted, 1 and 4 refused; mixed counts refused; a header of a different count refused; a cell over its width limit refused (each column limit); `marks` or `callouts` on a table refused as unknown keys;
  - callouts or blackout on a grid refused as unknown keys.
- `callout_svg`, `table_svg`: the documented attributes and positions (parse the SVG text; do not render).
- `_segment_command`: the filter strings named in the acceptance criteria; a table segment's command has one looped image input plus the panel and a silent audio source.
- `spoken_texts`: the default and `false`; a table segment's body is read; a `say` on a table overrides.
- Smoke: `lesson_smoke_test.py` renders a short lesson with one callout split (blackout included) and one table segment, if the smoke test can render with ffmpeg present (as its existing cases do); else the dry run.
- Do not test: pixel output, font rasterization, Kokoro synthesis.

## Playtest steps

None: video 19's render is judged by the art critic and the developer in piece 7. No step superseded.

## Sequencing

1. `load_lesson` checks for callouts, blackout and table, plus the narration default in `_check_say` and `spoken_texts`; add `"narration": false` to `06`–`10/lesson.json` in the same step so their checks and dry runs stay unchanged.
2. `callout_svg`, `table_svg`, the `_segment_command` graph changes, the work-file writes in `main`, `_segment_uses` / `_played_ms` for tables.
3. `LESSON.md`.

Python only; runs in parallel with runway pieces 1, 2 and 3.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering choices in Design; 9 rows: 260 + 8 × 80 = 900 ≤ 1040; callout baseline 300 + 160 = 460, 80 px above 540).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric or search premise (`fade=t=in` blacks frames before `st`: the ffmpeg fade filter's documented behaviour).
- [x] Playtest steps: none, with the reason.
- [x] No playtest or issue IDs; no "with tests" in coder steps.
- [x] No new dependency.
- [x] Blast radius filled in; Python only.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
