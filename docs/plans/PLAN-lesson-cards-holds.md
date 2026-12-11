# PLAN-lesson-cards-holds: lesson panel line breaks, end holds, speed marks, "in Unbound" tagline and summary heading

Status: ready
Pair: normal (Python tools with docstring contracts; the look of two cards is judged from stills)
Backlog source: the developer's notes on video 06 in the planning session of 2026-12-11 (no backlog file). Quoted:
- "we can hold the last frame for half a second always (so the user can see, e.g., the 9 different outcomes of 9 directions) … if we have time to burn, the holds can be some ms longer, so the time to read is there"
- "title: the "in unbound" shall be right aligned with the "today we learn about", U shall be capitalized for Unbound"
- "text: "jet + direction:" "apply force" "in that direction" (3 lines)"
- "summary slide: "jetting in Unbound" shall be set in unbound font, can be in white, why not."
- On the 2x climb of the first shot: "add forward spooling symbol and (x2) to some screen edge"; on the dash shot's 2x rise and half-speed taps: "add symbols for slow down and speed up for better visual clarity".
- Decided in the session: the capital U goes on every title card (`make_title`'s default), not only on learning videos.
Concept sources: none (offline video tooling; no game-design row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part 1 of 2. Part 2 (`PLAN-advent-06-reshoot.md`, ready, waits for this plan) reshoots video 06's scenes and rewrites its `lesson.json` with these features. This plan changes no capture and no `lesson.json`.

## Goal

The learning-video composer gets four things the video 06 rework needs:
- panel texts with author-chosen line breaks;
- an end hold that freezes a segment's last frame so the viewer can compare outcomes and read;
- the title card's tagline "in Unbound" right-aligned to the widest line above it;
- the summary heading set in the Unbound lettering;
- speed marks: a fast-forward symbol with "x2", or a slow symbol with "x0.5", in a corner of a split while its capture plays sped up or slowed down. Then the viewer knows the motion is not real time. The developer asked for them for video 06's first shot (the 2x climb) and its dash shot (2x rise, half-speed double tap).

## Scope

- In:
  - `tools/capture/advent/lesson.py`:
    - segment `body` and `note` may be a list of lines;
    - an optional segment `hold_ms`;
    - an optional split `marks` list (speed marks);
    - the summary heading `<title> in Unbound` drawn in the alphabet lettering, white;
    - `load_lesson` checks `kicker` and `title` against the alphabet.
  - `tools/logo/make_title.py`:
    - `DEFAULT_TAGLINE = "in Unbound"`;
    - the tagline's right edge at the widest of title and kicker;
    - `line_svg` takes a fill colour.
  - `tools/logo/BUILD.bazel`: a `py_library` `make_title` (srcs `alphabet.py`, `make_logo.py`, `make_title.py`). `tools/capture/advent/BUILD.bazel`: `:lesson` depends on it.
  - Docs: `tools/capture/advent/LESSON.md`, `tools/capture/advent/ASSEMBLY.md` line 91 ("in unbound" becomes "in Unbound"), `make_title.py`'s module docstring.
  - Two existing assertions that pin the old contract (listed in Sequencing step 3).
- Out:
  - `tools/capture/advent/06/*` (part 2), every other `NN/lesson.json`;
  - ISSUE 26-12-11-04 (grid rows start out of step) and ISSUE 26-12-10-03 (frame rounding): unchanged, see follow-ups;
  - `make_ad.py`: it already calls `line_svg` positionally. The new keyword has a default, so its output stays byte-identical;
  - re-rendering videos 02–06 (generated, not tracked).

## Current state

- `lesson.py`:
  - `_check_segment` (lines 172–212) requires `body` and an optional `note` to be texts (`_text`: printable ASCII, not only spaces).
  - `_panel_lines` (117–136) wraps body and note greedily at `PANEL_TEXT_W` 328 px through `wrap_text`.
  - `panel_svg` (305–317) draws the counter, then keyword, body and note at the pitches of `KEYWORD`, `BODY` and `NOTE` (lines 68–70).
- `summary_svg` (320–345) draws the heading as `<text>` "`<title> in unbound`" (56 px bold sans, white, centred at x 960, baseline 150, `SUMMARY_HEADING`). The rows start at baseline 300, and each row's rule sits `round(pitch * 7 / 18)` above its baseline (70 px for pitch 180, so the first rule is at y 230).
- Segment length:
  - `_segment_ms` (475–478): a split lasts `out_ms - in_ms`, a grid `duration_ms`;
  - `_segment_uses` (467–472) gives the capture span each use needs;
  - `expected_length_ms` and `build_edit` take per-segment lengths from `main`.
- `_segment_command` (486–536) renders one segment:
  - the split input is cut by `trim=start:end`, a grid tile by `trim=start=in_ms:duration=<length>`;
  - each video path ends in `tpad=stop_mode=clone:stop_duration=1,trim=duration=<length>`, so the last frame is cloned for up to 1 s;
  - the panel image is looped and overlaid with `shortest=1`;
  - audio is `apad,atrim=duration=<length>` (silence padded).
- `load_lesson` docstring (215–249) says titles and kicker are not checked against the alphabet, because `make_title` refuses at render time.
- `make_title.py`:
  - `DEFAULT_TAGLINE = "in unbound"` (line 37);
  - `title_layout` (78–153) puts the tagline's right edge at the title's right edge (`tagline_x = title_box["right"] - (tagline_total + STROKE/2) * small`, line 142), also when a kicker is drawn;
  - `line_svg(text, uid, box, scale, outline)` (171–206) fills its glow rect with `make_logo.GLOW` (`#8fd6a0`) through filter `title-glow`;
  - `make_ad.py` (lines 152–167) uses `line_svg` and `make_logo.glow_filter("title")` the same way.
- Measured (`python3 -B`, read-only, from `tools/logo/`): `title_layout("jetting", "in unbound", 1920, 1080, "today we learn about")` gives title right 1226.9, kicker right 1378.5 and tagline right 1226.9. Under this plan the tagline moves 151.6 px right. `alphabet.layout` widths: "jetting in Unbound" 629.0 units, "in Unbound" = "in unbound" = 371.4 units; `alphabet.check_text("in Unbound")` is None.
- Bazel: `lesson.py` is `py_library :lesson` (`imports = ["."]`, deps `:assemble`). `tools/logo` has no `py_library`; its tests list the sources directly. Python targets are not in `scripts/dependency_rules.txt` (the graph covers `cc_library`/`cc_binary` only, `scripts/depgraph.py` line 67).
- Callers of `make_title`: `lesson.py` (title card, `U` tile) and `assemble.py` line 388 (the shenanigans titles, default tagline).

## Design

### 1. Line lists for body and note

A segment's `body`, and `note` when present, is either:
- a text, wrapped greedily as today; or
- a list of 1 to 6 texts, each drawn as one line in list order and never wrapped. A line wider than 328 px (`text_width` at the field's size, regular) is refused.

The panel pitches, gaps and the 1040 bottom rule are unchanged; a list's lines take the places wrapped lines take today.

### 2. End hold

A segment may carry `hold_ms`, an integer of at least 0 (default 0).
- The segment plays as today (the split's `[in_ms, out_ms)`, every tile's `[in_ms, in_ms + duration_ms)`) and then shows its last played frame for `hold_ms` more. The panel stays and the audio is silence.
- A grid holds each tile's own last frame, so all nine end states are seen side by side.
- The segment's length is `played + hold_ms` everywhere a length is used: `expected_length_ms`, `build_edit`'s `out_ms`, the fade-length check. The capture needs (`_segment_uses`, the "shorter than" exit 3) do not grow with the hold.
- In `_segment_command`, cut the played part (split: `trim=start:end` as now; tile: `trim=start=in_ms:duration=<played>`) and end each video path in `tpad=stop_mode=clone:stop_duration=<hold + 1 s>,trim=duration=<played + hold>`. The `-t` and the audio `atrim` use `played + hold`.

### 3. Tagline

- `DEFAULT_TAGLINE = "in Unbound"`. The capital U is the logo's U, which the alphabet already draws.
- With a kicker drawn, the tagline's right edge is `max(title right, kicker right)`. Both lines are centred, so this is the wider line's right edge. Without a kicker it is the title's right edge, as now.
- Nothing else in `title_layout` moves: vertical block, gaps, scales and width checks stay. The tagline can only move right of the title's edge by up to half the difference between kicker and title widths, and it stays inside the kicker's span, so it never passes the kicker's 90 % width check.

### 3b. Speed marks

A split segment may carry `marks`: a list of `{"from_ms": int, "to_ms": int, "kind": "fast" | "slow", "label": text}`.
- Times are in the capture's own clock, the same as `in_ms`/`out_ms`, with `in_ms <= from_ms < to_ms <= out_ms`. Marks may not overlap: each mark's `from_ms` is at or after the previous mark's `to_ms`, in list order.
- The label is a text of at most 6 characters, e.g. `"x2"`, `"x0.5"`.
- While the played capture time is in `[from_ms, to_ms)`, the mark shows in the video area's top-right corner. The hold never shows a mark.
- The plan 2 author sets each mark to cover the track's non-100 % span, ramps included.
- Grids take no `marks` (an unknown key there).

Drawing (`mark_svg(kind, label)`, a 320x80 transparent SVG rendered by `rsvg-convert` to `mark_<k>_<j>.png` in the work dir, segment k 1-based, mark j 0-based):
- `fast`: two filled right-pointing triangles, each 40 px wide and 48 px tall, touching tip to base (the media fast-forward symbol).
- `slow`: one such triangle followed by a 12 x 48 px bar 8 px to its right (the step symbol).
- The symbol is followed by the label in 40 px bold sans, `#ffffff`.
- Symbol and label are `#ffffff` at opacity 0.85, vertically centred on y 40. The group is right-aligned so the label ends at x 300 (20 px inside the image's right edge).
- `text_width` gives the label width.
- The image is overlaid at x `VIDEO_W - 320 - 8`, y 24: inside the video area, right of the captures' HUD speed bar column, above the scene.
- `_segment_command` adds one looped image input per mark and one `overlay` with `enable='between(t,<from - in>,<to - in>)'` (seconds, on the segment's own clock) before the panel overlay.

Captures draw a minimap top-left and the HUD speed gauges at mid-height on both edges (stills `s1_big_2700.png`, `s1_static_0700.png`). The top-right 340 x 110 px of the video area is empty sky or terrain in every video 06 still seen.

### 4. Summary heading in the lettering

- The heading text is `f"{title} in Unbound"`.
- It is drawn by `make_title.line_svg` with outline `make_logo.SMALL_OUTLINE`, colour `#ffffff`, at scale `make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE` (1.08 px per letter unit at 1080 rows, the title card's kicker and tagline size).
- Its visible span is centred on x 960 and its baseline is y 150.
- The SVG's `<defs>` carries `make_logo.glow_filter("title")` and the line's defs, as `make_ad.py` does.
- Fit, from the numbers above:
  - The line box reaches `BOX_BOTTOM * 1.08` = 36.7 px below the baseline (to y 186.7); the first rule is at y 230.
  - The logo U reaches `(CAP_LEFT + STROKE) * 1.08` = 68.6 px above it (to y 81.4).
  - The widest title the title card accepts is about 712 units. With " in Unbound" that is under 1120 units, about 1210 px at 1.08, inside 1920.
  - No new width check.
- `load_lesson` now checks `kicker` and then `title` with `alphabet.check_text`, right after their text checks. A failure raises `LessonError("lesson: <key>: <check_text message>")`, e.g. `lesson: title: unsupported character ','`, so a bad title exits 2 before `summary_svg` runs.
- `lesson.py` reaches `tools/logo` by `sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "logo"))` before `import make_title` (the CLI path), plus the Bazel dep (the test path).

### Public API sketch

`tools/logo/make_title.py`:

```python
DEFAULT_TAGLINE = "in Unbound"

def title_layout(title, tagline, width, height, kicker=""):
    r"""... (unchanged text) ...
    Relations: (title left + title right) / 2 == width / 2; tagline right == title right when
    kicker is "", and == max(title right, kicker right) with a kicker; tagline top - title
    bottom == STROKE * s; (block top + block bottom) / 2 == height / 2, block = (kicker top, or
    title top without a kicker) to (tagline bottom, or title bottom without a tagline); with a
    kicker also (kicker left + kicker right) / 2 == width / 2 and title top - kicker bottom ==
    LINE_GAP * s. All +-1e-6 px. With kicker "" the result equals the result without the
    parameter. ... (errors unchanged) ..."""

def line_svg(text, uid, box, scale, outline, colour=make_logo.GLOW):
    r"""\brief One line of text as SVG (defs, body), drawn as make_logo.lettering draws, its glow
    rect filled `colour` (any SVG colour string; default make_logo.GLOW, so existing callers'
    output is unchanged byte for byte).
    \detail ... (unchanged) ... The glow filter referenced is "title-glow"; the document that
    holds the body must define it (make_logo.glow_filter("title"))."""
```

`tools/capture/advent/lesson.py`:

```python
def load_lesson(path, point_limit=POINT_LIMIT):
    r"""\brief The lesson file at `path`, checked, as a dict.
    \detail Format as before, with two changes per segment (split and grid alike):
      "body": text or lines, "note"?: text or lines, "hold_ms"?: int >= 0;
    lines = a list of 1..6 texts. Messages added:
      "<where>: <key> must be a text or a list of 1 to 6 lines" (body or note neither a text
      nor such a list; a list entry that is not a text counts as this);
      "<where>: <key> line <j> is wider than 328 px" (j 0-based; text_width at the field's
      size, regular);
      "<where>: hold_ms must be a non-negative integer";
      split only, "marks"?: list of {"from_ms", "to_ms", "kind", "label"} (no other key);
      "<where>.marks[<j>]: <key> is required" / "unknown key '<key>'";
      "<where>.marks[<j>]: kind must be fast or slow";
      "<where>.marks[<j>]: label must be a text of at most 6 characters";
      "<where>.marks[<j>]: from_ms and to_ms must be integers with in_ms <= from_ms < to_ms
      <= out_ms";
      "<where>.marks[<j>]: starts before the previous mark ends";
      "<where>: marks must be a list" (not a list; an empty list is allowed and draws nothing);
      a grid with "marks" gets the existing unknown-key message;
      "lesson: kicker: <alphabet.check_text message>", "lesson: title: <...>" (kicker and title
      checked against the unbound alphabet right after their text checks, kicker first).
    Order inside a segment: unknown keys, split/grid, required keys, the kind's values, point,
    body, note, hold_ms, then the panel fit. A list keeps its lines exactly; a text is wrapped
    by wrap_text as before. The panel fit (last baseline <= 1040) counts a list's lines like
    wrapped lines."""

def panel_svg(point, count, keyword, body, note):
    r"""\brief ... as before; `body` and `note` (note may be None) are each a text, wrapped at
    328 px, or a list of lines, drawn one <text> per entry in order at the body's or note's
    size, colour and pitch, never wrapped.
    \pre the texts passed load_lesson's checks. Pure."""

def summary_svg(title, rows):
    r"""\brief The 1920x1080 summary card as an SVG string: the heading "<title> in Unbound" in
    the unbound lettering and one row per {"key", "body"} of `rows`.
    \detail Black background. The heading is make_title.line_svg(f"{title} in Unbound", uid,
    box, scale, make_logo.SMALL_OUTLINE, "#ffffff") with scale = PX_PER_UNIT_AT_1080 *
    TAGLINE_SCALE (1.08), box = make_title.line_box(x, 150, scale, total) where total is
    alphabet.layout's width and x puts (box left + box right) / 2 at 960; the document's defs
    hold make_logo.glow_filter("title") and the line's defs. The heading is not a <text>
    element. Rows as before (baselines 300 + k * pitch, rules, keys, bodies as <text>).
    \pre 1 <= len(rows) <= 6; alphabet.check_text(title) is None; the row texts passed
    load_lesson's fit check. Pure."""

def expected_length_ms(timing, lesson, segment_ms):
    r"""\brief ... unchanged formula; segment_ms[k] is segment k's full length: played
    (split out_ms - in_ms, grid duration_ms) plus its hold_ms (0 when absent)."""
```

```python
def mark_svg(kind, label):
    r"""\brief A 320x80 speed mark as an SVG string with a transparent background: for "fast"
    two right-pointing triangles (each 40 wide, 48 tall, the second's base at the first's tip),
    for "slow" one triangle and a 12x48 bar 8 px after it; then `label` in 40 px bold
    sans-serif. Symbol and label are #ffffff at opacity 0.85, centred on y 40, the group
    right-aligned so the label ends at x 300 (label width by text_width, bold), with 12 px
    between symbol and label.
    \pre kind in ("fast", "slow"); label passed load_lesson's mark check. Pure."""
```

`main` documentation adds: each split mark renders `mark_<k>_<j>.png` (`rsvg-convert` of `mark_svg`, 320x80). It is overlaid at (`1536 - 328`, 24) while the segment's clock `t` is in `[(from_ms - in_ms) / 1000, (to_ms - in_ms) / 1000)`. An `rsvg-convert` failure is "lesson: rsvg-convert failed", exit 1.

`main` documentation also adds: a segment with `hold_ms` renders to `played + hold_ms` ms. Its last `hold_ms` show the last played frame (each tile's own for a grid) with the panel and silence. The capture-length check uses the played span only.

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `tools/capture/advent/lesson.py` | `//tools/capture/advent:lesson` | 4 (itself, `lesson_test`, `lesson_smoke_test`, the library) |
| `tools/logo/make_title.py` | `//tools/logo:make_title_test`, `:make_ad_test` (srcs) | 1 each |

- New: `//tools/logo:make_title` (py_library), used by `:lesson`.
- No C++ and no game target.
- Size: about 7 files (`lesson.py`, `make_title.py`, two BUILD files, `LESSON.md`, `ASSEMBLY.md`, two test assertions). Two directories, about 70 coder turns.

### Derived data

- Rendered videos in `generated/advent/final/` (02–06) and their work dirs are stale on their next render: the title tagline reads "in Unbound", and lesson summaries use the new heading. They are untracked; part 2 re-renders 06.
- `make_ad`'s output must stay byte-identical (the reviewer runs `make_ad_test`).

## Acceptance criteria

- `make_title.DEFAULT_TAGLINE == "in Unbound"`.
- `title_layout`:
  - with the video 06 texts at 1920x1080, the tagline's right edge equals the kicker's right edge (1378.5 ± 1e-6 by the measurement above);
  - with a kicker narrower than the title, it equals the title's;
  - without a kicker, every result is unchanged.
- `line_svg` without `colour` returns exactly today's strings; `make_ad_test` passes unchanged.
- `lesson.py`:
  - loads a segment whose `body` or `note` is a list of 1–6 texts;
  - refuses 0 or 7 lines, a non-text entry and an over-wide line with the messages above;
  - `panel_svg` draws each list entry as its own `<text>`, in order, at the field's pitch.
- `hold_ms`:
  - `load_lesson` accepts 0 and positive integers and refuses negatives, floats and bools;
  - `expected_length_ms` and `build_edit` count it;
  - `lesson.py --dry-run` on a lesson with `hold_ms` prints `out_ms = played + hold_ms` for that segment.
- `summary_svg("jetting", rows)` has no `<text>` with the heading. Its defs hold the glow filter `title-glow`, and its heading glyphs lie between y 81 and y 187 and are centred on x 960 (to 1 px).
- `load_lesson` refuses a `title` or `kicker` the alphabet refuses, with the `lesson: title: …` / `lesson: kicker: …` message.
- `marks`:
  - `load_lesson` accepts valid split marks, refuses each violation above and refuses `marks` on a grid;
  - `mark_svg` returns a 320x80 SVG per kind;
  - `--dry-run` output is unchanged by marks (marks do not change lengths).
- `LESSON.md` documents the list form, `hold_ms`, `marks` (fields, placement, symbol), the tagline "in Unbound" and the new heading. `ASSEMBLY.md` says "in Unbound".
- `bazel test //tools/capture/advent/... //tools/logo/...`, `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

`make_title.title_layout`:
- Classes:
  - no kicker;
  - kicker wider than the title (`"jetting"` / `"today we learn about"`);
  - kicker narrower (`"midair a friend"` / `"today"`);
  - kicker exactly as wide as the title is not constructible reliably, do not test it.
- Assert the relations of the docstring at 1920x1080 and 1280x720.
- The other relations (centring, gaps, vertical block) hold unchanged in all classes.

`make_title.line_svg`:
- Default colour: output equal to a call with `colour=make_logo.GLOW`.
- `colour="#ffffff"`: the glow rect's `fill` is `#ffffff`.
- Ids are unchanged by the colour.

`lesson.load_lesson`:
- `body`/`note` classes:
  - text (wrapped, as before);
  - list of 1 and of 6 lines (accepted);
  - lists of 0 and 7 (refused);
  - a list holding a number or an only-spaces string (refused, "must be a text or a list" message);
  - one line just over 328 px (refused, line index named) and one at or under it (accepted). Build the lines from `text_width`; no literal widths.
- `hold_ms`:
  - absent, 0, 1, 500 (accepted);
  - −1, 0.5, `true`, `"500"` (refused).
- `kicker`/`title`: a comma (refused, `lesson: kicker: …` before any title error); a capital `U` (accepted).
- Panel fit: a list long enough to push the last baseline past 1040 is refused with the existing message.

`lesson.panel_svg`:
- A list body yields one `<text>` per entry, in order, at x 28, baselines one body pitch apart, starting where a wrapped first line starts.
- Same for a list note.

`lesson.summary_svg`:
- No `<text>` element carries the heading.
- `title-glow` is defined.
- The heading's group is translated so its line box (from `make_title.line_box` with the documented scale) is centred on 960 at baseline 150.
- Row assertions as before.

`lesson.expected_length_ms` / `build_edit`:
- A lesson with holds on a split and on a grid: lengths include the holds.
- The clip `out_ms` equals `played + hold_ms`.

`lesson.load_lesson`, `marks` (split):
- Accepted:
  - absent;
  - `[]`;
  - one mark spanning exactly `[in_ms, out_ms]`;
  - two marks where the second starts at the first's `to_ms`.
- Refused, each with its message:
  - `from_ms == to_ms`;
  - `from_ms` one below `in_ms`;
  - `to_ms` one above `out_ms`;
  - overlap by 1 ms;
  - kind `"rewind"`;
  - a label of 7 characters (6 accepted);
  - an extra key;
  - `marks` on a grid.

`lesson.mark_svg`:
- Width and height attributes 320 and 80, no full-frame background rect.
- "fast" has two triangle paths and "slow" one plus a rect.
- The label `<text>` holds the label and ends at x 300 (`text-anchor="end"` at 300, or start x + `text_width` == 300 ± 1).

Smoke (extend `lesson_smoke_test`, manual/smoke tag):
- Render the two-point fixture with a split `hold_ms` 500 and a grid `hold_ms` 500.
- Give the split one `fast` mark over its first half.
- A frame inside the mark's span has bright pixels in the mark's box (x 1208–1528, y 24–104), and a frame after it has the box as in a render without marks (mean absolute difference ≤ 2).
- ffprobe length equals `expected_length_ms` within one frame.
- The split segment's last 500 ms are a still: two frames from that span, decoded, differ by at most 2 per channel on average in the video area.

Do not test:
- the 1.08 scale as a literal (use `make_title`'s constants);
- glyph paths;
- pixel colours of the rendered heading;
- exact panel px beyond the documented pitches.

## Playtest steps

P-REP-70 (lesson cards and holds, after part 1 lands, before part 2): with captures in `generated/advent/06/`, run `python3 tools/capture/advent/lesson.py 06` and open `generated/advent/06/lesson/title.png` and `summary.png`.
- **Correct:**
  - the title card's "in Unbound" ends flush right under the end of "today we learn about", with the logo U in "Unbound";
  - the summary heading "jetting in Unbound" is in the glowing hollow lettering, white, centred above the first rule.
- **Wrong:**
  - "in Unbound" still ending under "jetting";
  - the heading overlapping the first rule or cut at the top.
- **Over-corrected:** the tagline jutting past the kicker's end.

The speed marks are judged in part 2's playtest step, where video 06 first uses them.

## Sequencing

1. `tools/logo/BUILD.bazel`: `py_library(name = "make_title", srcs = ["alphabet.py", "make_logo.py", "make_title.py"], imports = ["."], visibility = ["//tools/capture/advent:__pkg__"])`. Then in `make_title.py`:
   - the `line_svg` colour keyword;
   - `DEFAULT_TAGLINE`;
   - the tagline rule;
   - the docstrings.

   Update the one `make_title_test.py` assertion the new rule changes: `KickerTest.check_relations` line 287 asserts `tg right == ti right`; it becomes `max(ti right, ki right)`. Also update `make_title.py`'s module docstring (the default tagline).

   `bazel test //tools/logo/...` green.
2. `lesson.py`:
   - line lists;
   - `hold_ms` (validation, `_segment_ms` with hold, `_segment_command`);
   - `marks` (validation, `mark_svg`, the mark PNG renders in `main`, the timed overlays in `_segment_command`);
   - the alphabet checks.

   `bazel test //tools/capture/advent:lesson_test` green.
3. `lesson.py` summary heading with the `:make_title` dep in `tools/capture/advent/BUILD.bazel` and the `sys.path` line. Update `lesson_test.py` line 469: it asserts the heading as the first `<text>`; the heading is no longer a `<text>`, so the first `<text>` is the first key. Green.
4. `LESSON.md`, `ASSEMBLY.md`. Run `lesson.py 06 --dry-run` (unchanged output: video 06's lesson has no list or hold yet). Run `lesson.py 06` once with a display and view `title.png` and `summary.png` for the reviewer's stills (`generated/advent/06/lesson/`).

Disjoint from every other open plan except part 2, which waits for this one.

## Out of scope / follow-ups

- Part 2, `PLAN-advent-06-reshoot.md`: video 06's scenes and `lesson.json` (longer flights, end holds, the new texts, the hover, ground-effect and dash choreography). It waits for this plan.
- ISSUE 26-12-11-04 (grid rows start out of step): with end holds each tile freezes on its own last frame, so the held comparison is correct even with the offset. The moving part stays off; fixing it remains that issue.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed function has `\brief` and its contract; preconditions stated.
- [x] Numbers have sources: tagline and kicker edges and alphabet widths measured from `title_layout`/`alphabet.layout` at HEAD; heading fit from `BOX_BOTTOM`, `CAP_LEFT`, `STROKE` and the row rule.
- [x] Current state cited from `lesson.py`, `make_title.py`, `make_ad.py`, BUILD files and tests read for this plan.
- [x] No geometry or manoeuvre premise; no probe needed (layout numbers computed by the production functions).
- [x] P-REP-70 is free (P-REP-69 is the last); no scene times; no "with tests" in coder steps.
- [x] No dependency rule covers Python; the new edge `:lesson -> //tools/logo:make_title` stays in tools.
- [x] Blast radius filled in; about 7 files, two directories.
- [x] No simulation change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
