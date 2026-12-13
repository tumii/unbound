# PLAN-lesson-spotlight: lesson splits gray out everything but one rectangle

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-improve-08.md` ("We also need to make the press more visible => can we gray out the scene EXCEPT the border and its context?"); developer's decision in planning: the part that stays in colour is the F badge plus a margin, not the whole keys block.
Concept sources: none (tooling for the advent videos).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A lesson split can gray out and darken its video area except for one rectangle, over a span of the capture's clock. Video 08 uses it to make the viewer look at the lit F badge while the gun fires.
This plan is the first of five plans that rework video 08 from the developer's review. The later ones set the rectangles in `08/lesson.json`; this one adds only the mechanism.

## Scope

- In:
  - the optional split key `spotlights` in `tools/capture/advent/lesson.py`: its load checks and its drawing in `_segment_command`;
  - the docstrings of `load_lesson` and `_segment_command`, and the matching subsection in `tools/capture/advent/LESSON.md`.
- Out:
  - any change to `08/lesson.json` (later plans set it);
  - a dark rim on boxes (ISSUE 26-12-13-04 stays open);
  - spotlights on grid and design segments;
  - a soft edge or feathering. The edge is hard.

## Current state

- `tools/capture/advent/lesson.py`:
  - `_check_segment` (line ~394) lists a split's optional keys `("note", "hold_ms", "marks", "pointers", "boxes")`, and lists every key any kind takes for the "exactly one of" message.
  - `_check_boxes` (line 279) is the model for the checks. It refuses a non-list or a bad length, then per entry: not an object, unknown or missing key, a non-integer, a rectangle outside `VIDEO_W` × `FRAME_H` (1536 × 1080) or smaller than `BOX["min"]` (8), and the time window.
  - `_check_marks` refuses an entry that starts before the previous one ends: "starts before the previous mark ends".
  - `_segment_command` (line 958) pads the area to `[base]`, chains each box as a `drawbox` with `enable='gte(t,S)*lt(t,E)'`, where S and E are `(from_ms - in_ms) / 1000`, then the marks, then the panel overlay at x 1536.
  - The `load_lesson` docstring (line ~490–570) lists every refusal message.
- `LESSON.md` "The lesson file" lists the split keys, with a "### Boxes" subsection.
- Tests: `//tools/capture/advent:lesson_test` (unit) and `:lesson_smoke_test` (manual + smoke tags; renders for real; skips without ffmpeg). `rdeps(//..., //tools/capture/advent:lesson)` is 4 targets.

## Design

### Lesson file key

`"spotlights": [{"x", "y", "w", "h", "from_ms", "to_ms"}]`, on a split only, optional.
- It holds 1 to `SPOTLIGHT["limit"]` = 4 entries, in increasing time, with no overlap: each `from_ms` is at least the previous entry's `to_ms`.
- The rectangle and time rules are the boxes' rules: integers; x ≥ 0, y ≥ 0, w ≥ 8, h ≥ 8, x + w ≤ 1536, y + h ≤ 1080; `in_ms <= from_ms < to_ms <= out_ms`.
- The overlap ban exists because two dims in the same frame would gray the first one's lit rectangle.

### Drawing

While the segment clock t is in `[S, E)`, every pixel of the 1920 × 1080 base outside the rectangle is replaced by gray at `SPOTLIGHT["dim"]` = 0.4 of its Rec.601 luma: R = G = B = 0.4 · (0.299 R + 0.587 G + 0.114 B). The rectangle keeps the source pixels.
- The panel is overlaid afterwards, so it never dims. The padding is already black.
- Order in the chain: area padded to `[base]` → spotlights → boxes → marks → panel. A box drawn around the lit badge therefore stays green.
- `0.4` is an engineering choice: dark enough that the colour HUD badge stands out, light enough that the scene stays readable.

Filter for spotlight j (S and E as for boxes; the coefficients are `SPOTLIGHT["dim"]` times `LUMA` = (0.299, 0.587, 0.114), formatted `.4f`, so every output row is the same `0.1196:0.2348:0.0456` triple):

```
{base}split=3[sp{j}o][sp{j}g][sp{j}c];
[sp{j}g]colorchannelmixer=rr=A:rg=B:rb=C:gr=A:gg=B:gb=C:br=A:bg=B:bb=C[sp{j}d];
[sp{j}c]crop=w={w}:h={h}:x={x}:y={y}[sp{j}r];
[sp{j}d][sp{j}r]overlay=x={x}:y={y}[sp{j}l];
[sp{j}o][sp{j}l]overlay=x=0:y=0:enable='gte(t,{S})*lt(t,{E})'[spot{j}]
```

`base` becomes `[spot{j}]` after each one, and the box loop starts from that label.

### Public API sketch

No new function. These are the changed contracts.

`load_lesson` docstring, a new paragraph after "Boxes":

```
Spotlights (split only, optional, after boxes): "spotlights" a list of 1..4 (else "<where>:
spotlights must be a list of 1 to 4 spotlights"); per spotlight, where
"<where>.spotlights[<j>]": must be an object; keys "x", "y", "w", "h", "from_ms", "to_ms",
each "<name> must be an integer"; "must lie inside the 1536x1080 video area with w and h at
least 8" unless x >= 0, y >= 0, w >= 8, h >= 8, x + w <= 1536, y + h <= 1080; "from_ms and
to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"; "starts before the previous
spotlight ends" when from_ms < the previous entry's to_ms (touching is allowed).
A grid or design segment with "spotlights" gives "<where>: unknown key 'spotlights'".
```

`_segment_command` docstring, an added sentence before the boxes sentence:

```
A split's "spotlights" are drawn in order after the area is padded to 1920x1080 and before
the boxes: while the segment's clock is in [(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000)
every pixel outside (x, y, w, h) is gray at SPOTLIGHT["dim"] (0.4) times its Rec.601 luma
(0.299 R + 0.587 G + 0.114 B), and the rectangle keeps the source; outside the window the frame
is unchanged.
```

`LESSON.md`:
- add `spotlights` (split only, optional) to the key list after `boxes`;
- add a subsection "### Spotlights" after "### Boxes" with the example `"spotlights": [{"x": 1302, "y": 1018, "w": 66, "h": 60, "from_ms": 100, "to_ms": 700}]`, the rules above and the drawing order.

### Blast radius

`//tools/capture/advent:lesson`: 4 dependents (itself, `lesson_test`, `lesson_smoke_test`, `//:smoke`). Python only. Two files changed, one module, about 20–30 coder turns.

### Derived data

None. No lesson file uses the key yet, so the rendered 08 video is unchanged until a later plan sets it.

## Acceptance criteria

- `lesson.py` defines `SPOTLIGHT = {"limit": 4, "min": 8, "dim": 0.4}` and `LUMA = (0.299, 0.587, 0.114)` next to `BOX`.
- `_check_segment` accepts `spotlights` on a split only, and calls a `_check_spotlights(segment, where)` after `_check_boxes`.
- `_segment_command` emits the five filters above per spotlight, between `[base]` and the first box, and the boxes chain from the last spotlight's label.
- `load_lesson`'s and `_segment_command`'s docstrings and `LESSON.md` carry the texts above.
- `tools/capture/advent/08/lesson.json` still loads and renders unchanged: `python3 tools/capture/advent/lesson.py 08 --dry-run` prints the same `total_ms` (94146) as before.
- `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

`load_lesson` (through a lesson file in a temp dir, as the existing tests do):
- a split with one spotlight loads; with four spotlights loads; touching windows (`to_ms` of one = `from_ms` of the next) load;
- refused with the documented messages:
  - not a list, `[]`, five entries;
  - an entry that is not an object; an unknown key; a missing key; a non-integer;
  - rectangles one pixel too far at each limit: x −1, y −1, w 7, h 7, x + w = 1537, y + h = 1081. The values 0, 8 and exactly 1536 / 1080 load;
  - `from_ms = in_ms − 1`, `from_ms = to_ms`, `to_ms = out_ms + 1`;
  - the second entry's `from_ms` one below the first's `to_ms`;
- `spotlights` on a grid and on a design segment: "unknown key 'spotlights'".

`_segment_command`:
- the argv's filter graph contains `crop=w=W:h=H:x=X:y=Y` and `enable='gte(t,S)*lt(t,E)'` for each spotlight, with S and E from the clock rule;
- every spotlight filter comes before the first `drawbox`.

Smoke (`lesson_smoke_test`, same skips as today):
- Render a split whose capture is a solid saturated colour (for example `color=c=0xd02020`) with one spotlight and one box inside it.
- At a frame inside the window:
  - a pixel at least 8 px outside the rectangle is gray (channels within 10 of each other) and its luma is at most half the source's luma;
  - a pixel at least 8 px inside the rectangle (and off the box outline) keeps the source colour, each channel within 16;
  - the panel's pixels are unchanged.
- At a frame outside the window, the outside pixel keeps the source colour.
- The 8 px margins absorb the 4:2:0 chroma subsampling and the encoder.

Do not test: the exact coefficients, the 0.4 factor beyond the half-luma relation, or the filter labels' names.

## Playtest steps

None. The smoke test asserts the pixels, and the look on real footage is judged with video 08's render (P-REP-82) once a later plan sets the rectangles.

## Sequencing

1. Constants, `_check_spotlights` and its call; the `load_lesson` docstring.
2. The filters in `_segment_command` and its docstring.
3. `LESSON.md`.

The tree is green after each step. The files are disjoint from the other 08 rework plans, except that `PLAN-advent-08-redo-p12` uses the key in `08/lesson.json` and must land after this one.

## Out of scope / follow-ups

- The video 08 rework, in order: `PLAN-advent-08-redo-p12` (scenes 1a, 1b, 2a and the 1d cut), `PLAN-advent-08-redo-p3` (drop 3a's first person, the 3b sweep), `PLAN-advent-08-redo-rail` (scene 3c), `PLAN-advent-08-redo-p4` (point 4, the design card, the coda).
- ISSUE 26-12-13-04 (a box needs a dark rim): unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] No new public function; every changed contract is written out with its messages.
- [x] Numbers: limit 4, min 8 (the boxes'), dim 0.4 (engineering choice), Rec.601 luma.
- [x] Current state cited from `lesson.py` (`_check_boxes`, `_check_marks`, `_segment_command`) and `LESSON.md`. `colorchannelmixer`, `crop`, `split` and `overlay` with `enable` are standard ffmpeg filters, the last as the marks already use it.
- [x] No geometry premise; no derived data.
- [x] No playtest step (pixel-asserted).
- [x] No new dependency edge.
- [x] Blast radius 4 Python targets.
- [x] Open questions empty.
