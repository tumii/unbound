# PLAN-advent-learn-compose: lesson.py builds a learning video from a lesson file

Status: ready
Pair: normal
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md` piece L-compose (template section); the developer's brief and answers of 2026-12-10.
Concept sources: none (offline video tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The six learning videos (06–11) share one shape, which `assemble.py` and `clip_edit` cannot produce:
- logo;
- a three-line title card;
- scenes in a split view (video left, an info column right);
- 3 × 3 grids of captures;
- a full-screen summary card with one row per point;
- the ad card.

`lesson.py NN` renders that from `tools/capture/advent/NN/lesson.json` and the section captures, so each video needs only its captures and a lesson file, and its texts can change without code.

## Scope

- In:
  - `make_title.py --kicker TEXT` (the "today we learn about" line);
  - `tools/capture/advent/lesson.py` (validation, info panels, summary card, split and grid segments, the timeline through `clip_edit`);
  - `tools/capture/advent/LESSON.md`;
  - BUILD targets.
- Out:
  - Video 06's own `lesson.json` and captures (pieces L-06-*).
  - Changes to `series.json`'s schema or to `assemble.py`'s behaviour.
  - Music; transitions other than cut and fade through black; speed changes (captures are slowed by their tracks).
  - A real text-measuring font engine.

## Current state

- **`make_title.py`** (`tools/logo/make_title.py`):
  - `title_layout(title, tagline, width, height)` places the title centred at `PX_PER_UNIT_AT_1080 * height / 1080` px per unit and the tagline at `TAGLINE_SCALE` (0.45), right-aligned under it, `LINE_GAP` (`make_logo.STROKE`) units apart. The block is centred vertically; a line over `MAX_WIDTH_SHARE` (0.9) of the width is refused.
  - `title_svg(title, tagline, width, height)` draws both; the CLI is `TEXT OUT.png [--tagline TEXT] [--size WxH] [--svg OUT.svg]`, exit 2 on bad text, 1 on a missing or failed `rsvg-convert`.
  - `alphabet.check_text` accepts lowercase a–z, digits, `-`, `.`, space and the logo's capital `U` (`tools/logo/alphabet.py:218–231`), so `U` alone is a valid title.
  - `make_ad.py` imports from `make_title.py`; tests are in `tools/logo/make_title_test.py` (`//tools/logo:make_title_test`, which also lists `make_ad_test`'s sources).
- **`assemble.py`** (`tools/capture/advent/assemble.py`):
  - Public `SERIES_PATH`, `LOGO_FROM`, `OUTPUT`, `SeriesError`, `load_series` (timing `logo_ms` 2000, `logo_hold_ms` 300, `logo_fade_ms` 1000, `title_ms` 1500, `ad_ms` 4000, `fade_ms` 300; the ad text) and `main`.
  - It renders the logo stills with `make_logo_anim.py --still OUT [--color TOKEN]`, the ad with `make_ad.py`, and the timeline through `tools/clip_edit/edit.py` (image clips with `duration_ms`, video clips with `in_ms`/`out_ms`/`audio`, joins by `xfade_ms` + `transition` `fade` or `black`; with 0 crossfade no `transition`).
  - Every tool runs as `[sys.executable, <repo>/tools/...]` through `subprocess.run` without a shell.
  - Default dirs: sections `<main>/generated/advent/NN`, work `<checkout>/generated/advent/NN/asm`, out `<main>/generated/advent/final/NN.mp4`.
  - Its smoke test skips without ffmpeg, ffprobe or rsvg-convert (`assemble_smoke_test.py:31`).
- **Fonts and colours:** `rsvg-convert` resolves `font-family="sans-serif"` through fontconfig (Noto Sans Regular on the developer's machine, probe `learn-layout-1`). The unbound green is `make_logo.GLOW` = `#8fd6a0` (`tools/logo/make_logo.py:130`).
- **Text width** (probe `learn-layout-1`, `generated/probe/learn-layout-1/`, BASE `c5a836c`, mock frames viewed):
  - regular Noto Sans averages 0.45–0.49 em per character ("higher for the same", 19 chars at 30 px, about 279 px; a 64-char line at 38 px, about 1088 px);
  - bold about 0.52 em ("ground effect", 13 chars at 40 px, about 271 px).
  - The plan's estimates (0.5 regular, 0.55 bold) sit above every measured value.

## Design

- **Files:**
  - `tools/logo/make_title.py` (kicker);
  - `tools/capture/advent/lesson.py` (new);
  - `tools/capture/advent/LESSON.md` (new);
  - `tools/capture/advent/BUILD.bazel`;
  - the tests the tester adds.
  - Two module subtrees of `tools/`, Python only.
- `lesson.py` imports `assemble` (for `load_series`, `SERIES_PATH`, `LOGO_FROM`, `OUTPUT`) and does not change it.
- **Frame:** 1920 × 1080, 60 fps (`assemble.OUTPUT`). The video area is x 0–1535 (1536 × 1080) and the info column x 1536–1919 (384 × 1080).
- **Info panel** (384 × 1080, black, `font-family="sans-serif"`, x positions inside the panel):
  - counter `"<point> / <N>"`: x 28, baseline 120, 24 px, `#808890`; N = number of points;
  - keyword (the point's entry in `points`): x 28, 40 px bold, `#8fd6a0`, wrapped to 14 characters per line (floor(328 / (40 · 0.55))), first baseline 190, 50 px pitch;
  - body: 30 px, `#ffffff`, wrapped to 21 characters (floor(328 / 15)), first baseline 64 below the last keyword baseline, 42 px pitch;
  - note (optional): 26 px, `#b0b8c0`, wrapped to 25 characters (floor(328 / 13)), first baseline 72 below the last body baseline, 36 px pitch;
  - the last baseline must be ≤ 1040.
- **Wrapping:** greedy over space-separated words. A line holds at most floor(width_px / (px · em)) characters, em 0.5 regular and 0.55 bold. A single word longer than that is an error.
- **Summary card** (1920 × 1080, black):
  - heading `"<title> in unbound"`: centred at x 960, baseline 150, 56 px bold, `#ffffff`;
  - n rows (1 ≤ n ≤ 6), row k (0-based) at baseline y_k = 300 + k · pitch, pitch 180 for n ≤ 4, else floor(660 / (n − 1));
  - rule above each row: rect x 160, y = y_k − round(pitch · 7 / 18), 1600 × 2, `#303840`;
  - key: x 200, 48 px bold, `#8fd6a0`, one line of at most 19 characters (floor(520 / 26.4));
  - body: x 760, 38 px, `#ffffff`, one line of at most 52 characters (floor(1000 / 19)).
  - These are the probe's row layout (`summary_rows.png`); the 52-character limit keeps a body inside x 1760, which the probe's 64-character dash line broke.
- **Split segment:** the capture, trimmed to [in_ms, out_ms), scaled to fit 1536 × 1080 keeping its aspect and centred on black. The panel sits at x 1536.
- **Grid segment:**
  - Nine tiles, row-major. Tile i sits in cell (column i mod 3, row i div 3) with top-left (512 · column, 360 · row) of the video area.
  - Its content is scaled to fit 508 × 356 keeping aspect, centred in the cell, so a 2 px black border separates the tiles.
  - A file tile plays [in_ms, in_ms + duration_ms) of its capture. A `"U"` tile is `make_title.py U <work>/u_tile.png --tagline "" --size 1024x720`, shown still.
  - The panel sits at x 1536.
- **Segment audio:** a split takes its capture's audio. A grid takes the audio of its first file tile in row-major order. Silence when that file has no audio stream or the grid has no file tile.
- **Joins and timeline:** a `clip_edit` list, in order:
  1. `logo_from.png` (`logo_hold_ms + logo_fade_ms`);
  2. `logo.png` (`logo_ms − logo_hold_ms`, `xfade_ms` `logo_fade_ms`, `fade`);
  3. `title.png` (`title_ms`);
  4. each segment as `segment_<k>.mp4` (`in_ms` 0, `out_ms` its length, `audio` true);
  5. `summary.png` (`summary_ms`);
  6. `ad.png` (`ad_ms`).
  - The title, the first segment, every segment whose `point` differs from the previous segment's, the summary and the ad join by a fade through black (`xfade_ms` `fade_ms`, `transition` `black`).
  - A segment with the same `point` as the previous one joins by a cut (`xfade_ms` 0, no `transition`).
  - With `fade_ms` 0 every join is a cut, as in `assemble.build_edit`.
  - So the length is `logo_ms + title_ms + Σ segment lengths + summary_ms + ad_ms − (runs + 3) · fade_ms`, runs being the number of maximal runs of equal `point` among consecutive segments.
- **Title card:**
  - `make_title.py <title> title.png --kicker <kicker>`, tagline default `in unbound`.
  - The kicker is drawn at `TAGLINE_SCALE`, **centred** horizontally, `LINE_GAP · s` above the title's box. The block from the kicker's top to the tagline's bottom is centred vertically.
  - Centred, not left-aligned to the title: "today we learn about" at tagline size is wider than a short title such as "jetting", and a left-aligned kicker would hang off-centre.

### Public API sketch

`tools/logo/make_title.py`:

```python
def title_layout(title, tagline, width, height, kicker=""):
    r"""\brief Where a card's lines go, in pixels.
    \detail As today, plus "kicker": the line box of `kicker` at scale s * TAGLINE_SCALE, or None
    when kicker is "". Relations (all +-1e-6 px):
    - (kicker left + kicker right) / 2 == width / 2;
    - title top - kicker bottom == LINE_GAP * s;
    - the block, from kicker top (title top without a kicker) to tagline bottom (title bottom
      without a tagline), is centred: (block top + block bottom) / 2 == height / 2;
    - every relation of the title and tagline holds unchanged.
    With kicker "" the result, the SVG and the PNG equal today's byte for byte.
    Errors, ValueError, in this order: size; title text; tagline text; kicker text ("kicker: " +
    the check_text message); title width; tagline width; kicker width ("kicker is <w> px wide,
    more than 90 % of the frame's <width> px")."""

def title_svg(title, tagline, width, height, kicker=""):
    r"""\brief The card as SVG; the kicker line drawn like the tagline (scale s * TAGLINE_SCALE,
    outline SMALL_OUTLINE) at title_layout's kicker box; ids unique. Pure."""
```

CLI: `make_title.py TEXT OUT.png [--tagline TEXT] [--kicker TEXT] [--size WxH] [--svg OUT.svg]`; `--kicker` defaults to "" (none); exit codes unchanged.

`tools/capture/advent/lesson.py` (public: `LESSON_ROOT`, `EM_REGULAR`, `EM_BOLD`, `LessonError`, `wrap_text`, `load_lesson`, `panel_svg`, `summary_svg`, `expected_length_ms`, `build_edit`, `main`):

```python
LESSON_ROOT = pathlib.Path(__file__).resolve().parent  # lesson files: LESSON_ROOT / NN / "lesson.json"
EM_REGULAR = 0.5   # chars per em estimate, regular sans (probe learn-layout-1 measured 0.45-0.49)
EM_BOLD = 0.55     # bold (measured about 0.52)

class LessonError(Exception):
    r"""\brief A bad lesson file or a text that does not fit; str() is the message."""

def wrap_text(text, px, width_px, em, where):
    r"""\brief `text` split into lines of at most floor(width_px / (px * em)) characters.
    \detail Greedy over words separated by single or repeated spaces; a line never ends or starts
    with a space; a word longer than the limit raises LessonError("<where>: word '<word>' is
    longer than <limit> characters"). An empty `text` gives []. Pure."""

def load_lesson(path, point_limit=6):
    r"""\brief The lesson file at `path`, checked, as a dict.
    \detail Format (no other key at any level; bool is not an int):
    {"logo_from": one of assemble.LOGO_FROM, "kicker": non-empty str, "title": non-empty str,
     "points": list of 1..6 non-empty str,
     "segments": non-empty list of
        {"split": file, "in_ms": int >= 0, "out_ms": int > in_ms, "point": int 1..len(points),
         "body": non-empty str, "note"?: non-empty str}
      or {"grid": list of exactly 9 entries, each "U" or {"file": file, "in_ms": int >= 0},
          "duration_ms": int > 0, "point": ..., "body": ..., "note"?: ...},
     "summary_ms": int > 0,
     "summary": list of 1..6 {"key": non-empty str, "body": non-empty str}}.
    A file is a non-empty str without "/" or "\\", ending in ".mp4". A segment has exactly one of
    "split" and "grid". Text fit, checked with the panel and summary rules of the plan: each
    segment's panel (its point's keyword, its body, its note) ends at a baseline <= 1040; each
    summary key fits one line of 19 characters and each body one line of 52.
    Raises LessonError on the first violation in document order, messages "<path>: cannot read
    (<reason>)", "<path>: invalid JSON (<detail>)", "<where>: unknown key '<key>'", "<where>:
    <key> is required", "<where>: <key> must be <what>", "<where>: exactly one of split, grid",
    the wrap_text message, "<where>: panel text runs past the column's bottom", "<where>: key is
    longer than 19 characters", "<where>: body is longer than 52 characters"; <where> is
    "lesson", "segments[<i>]", "segments[<i>].grid[<j>]" or "summary[<i>]" (0-based). Titles and
    kicker are not checked here (make_title refuses at render time)."""

def panel_svg(point, count, keyword, body, note):
    r"""\brief The 384x1080 info panel of one segment as an SVG string, by the plan's panel
    rule; `note` may be None. \pre the texts passed load_lesson's fit check. Pure."""

def summary_svg(title, rows):
    r"""\brief The 1920x1080 summary card as an SVG string: heading "<title> in unbound" and
    one row per {"key", "body"} of `rows` by the plan's summary rule. \pre 1 <= len(rows) <= 6
    and the texts passed load_lesson's fit check. Pure."""

def expected_length_ms(timing, lesson, segment_ms):
    r"""\brief logo_ms + title_ms + sum(segment_ms) + summary_ms + ad_ms - (runs + 3) * fade_ms,
    runs = the number of maximal runs of equal "point" in lesson["segments"].
    \pre segment_ms[k] is segment k's length in ms. Pure."""

def build_edit(timing, lesson, segment_ms, assets):
    r"""\brief The clip_edit list {"output": assemble.OUTPUT, "clips": [...]} of the plan's
    timeline. \pre assets maps "logo_from", "logo", "title", "summary", "ad" and
    "segment_<k>" (k from 1) to absolute paths. \detail Its clip_edit length equals
    expected_length_ms(timing, lesson, segment_ms). Pure."""

def main(argv):
    r"""\brief CLI: lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run].
    \detail Series: assemble.load_series(assemble.SERIES_PATH) (timing and ad only; NN need
    not be in its videos). Lesson: LESSON_ROOT / NN / "lesson.json". Dirs default as assemble.py's
    (sections <main>/generated/advent/NN, work <checkout>/generated/advent/NN/lesson, out
    <main>/generated/advent/final/NN.mp4). Segment and tile files are <sections>/<file>.
    Exit codes: 0 done (or the dry run printed the edit list); 1 an external tool failed
    (ffprobe, ffmpeg, rsvg-convert, make_logo_anim, make_title, make_ad, edit.py), "lesson: <tool>
    failed"; 2 a bad command line (usage line), a SeriesError, a LessonError ("lesson: " + its
    message), or no lesson file ("lesson: no lesson file <path>"); 3 files missing, one
    "lesson: missing <path>" per file in segment order (tiles row-major), or a capture shorter
    than its use ("lesson: <path> is <m> ms, shorter than <n> ms"), or a segment or summary_ms
    not longer than fade_ms ("lesson: segments[<i>] is <m> ms, not longer than fade_ms"), nothing
    rendered. All messages to stdout; a failed tool's own stderr passes through.
    Renders in order into work: logo_from.png, logo.png (make_logo_anim --still, with and
    without --color), title.png (make_title with --kicker), u_tile.png (only when a grid has a
    "U" tile), panel_<k>.png (rsvg-convert of panel_svg, 384x1080), summary.png, ad.png
    (make_ad, as assemble), segment_<k>.mp4 (ffmpeg, 1920x1080, 60 fps, H.264 yuv420p crf 18,
    AAC 48 kHz), assembly.json, then edit.py writes OUT; prints "lesson: wrote <out> (<ms> ms)"
    with expected_length_ms. The dry run measures, prints build_edit's list (json, indent 2) and
    writes nothing."""
```

### Blast radius

- `//tools/logo:make_title_test` and `//tools/logo:make_ad_test` build `make_title.py`; `bazel query 'rdeps(//..., //tools/logo:make_title)'` finds nothing outside those tests.
- `//tools/capture/advent:assemble` has 4 dependents, and `assemble.py` is not edited.
- No C++ target is touched.
- Size: 5 files (`make_title.py`, `lesson.py`, `LESSON.md`, `BUILD.bazel`, plus the tester's files); two `tools/` subtrees; about 90 coder turns, most of them ffmpeg filter work and the smoke render.

### Derived data

None. `series.json`, the batch-1 finals and the title cards of videos 02–05 do not change (no kicker means byte-identical output).

## Acceptance criteria

- `make_title.py --kicker "today we learn about" jetting OUT.png` writes a 1920 × 1080 card whose `title_layout` satisfies the kicker relations. Without `--kicker`, `title_svg` returns the same string as before the change, for every existing `make_title_test` input.
- `lesson.py` has the public API above with those docstrings. `LESSON.md` documents the lesson file, the command, the exit codes, the layout numbers and the length formula, the way `ASSEMBLY.md` does for `assemble.py`.
- `//tools/capture/advent:lesson_test` (unit) and `//tools/capture/advent:lesson_smoke_test` (tags `manual`, `smoke`; skips without ffmpeg, ffprobe or rsvg-convert, like `assemble_smoke_test`) exist.
  - The smoke render's length equals `expected_length_ms` within one frame (17 ms), and its frame size is 1920 × 1080.
- `assemble.py`, `series.json` and `tools/clip_edit/` are unchanged in the diff.
- `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

`title_layout` / `title_svg` with a kicker:
- relations hold for a short title ("jetting") with a wider kicker and for a long title with a narrower one;
- kicker "" equals the old result;
- the error order, a bad-character kicker and an over-wide kicker are as specified;
- CLI `--kicker` reaches the SVG (`--svg` output contains the kicker's lettering group, id prefix free to choose).

`wrap_text`:
- a text that fits gives one line;
- a split falls exactly at the limit (a line of `limit` characters stays, `limit + 1` wraps);
- repeated spaces;
- empty text gives [];
- a too-long word raises with the message.
- Relations, not literals: the limit is `floor(width_px / (px * em))`.

`load_lesson`:
- a minimal valid file (one point, one split, one summary row) loads;
- each required key missing; an unknown key at each level;
- both and neither of split/grid;
- a grid of 8 and of 10 entries;
- a tile that is neither "U" nor a `{file, in_ms}`;
- a file name with "/" or not ending ".mp4";
- `point` 0 and `len(points) + 1`;
- `out_ms == in_ms`;
- bool given for an int;
- 7 points; 7 summary rows;
- a summary key of 20 characters and a body of 53 (just past the limits) refused, 19 and 52 accepted;
- a panel whose body is long enough to pass baseline 1040 refused, one line shorter accepted.
- Error messages are checked by their `<where>:` prefix and the named key.

`panel_svg` / `summary_svg`:
- the SVG is 384 × 1080 (1920 × 1080), parses as XML, holds every text line of the wrap rule in order, the keyword(s) in `#8fd6a0`;
- a note None draws no note line;
- `summary_svg` with 1, 4, 5 and 6 rows puts the rows in increasing y, the last baseline ≤ 960.
- Do not pin pixel coordinates other than the frame sizes, and do not pin colours other than the green, which is the documented contract.

`expected_length_ms` / `build_edit`:
- one point, a split and a grid of the same point: one run, the second join is a cut;
- two points alternating over three segments: three runs;
- `fade_ms` 0: no `transition` key anywhere;
- `clip_edit.load_edit` on the result gives the same length as `expected_length_ms`.

`main`, with `subprocess.run` stubbed as `assemble_test` stubs it:
- usage errors exit 2;
- a missing lesson file exits 2 with its message;
- missing captures exit 3, listing every missing file in order and rendering nothing;
- a capture shorter than `out_ms` exits 3;
- a failing tool exits 1 and stops the renders after it;
- the dry run prints the list and writes nothing;
- the render order is as documented (`u_tile.png` only with a "U" tile).

Smoke:
- `ffmpeg -f lavfi testsrc` makes three 2 s captures at 1536 × 1080 and one at 1024 × 720.
- The lesson has two points: a split (point 1), a grid of the same point with eight file tiles and one "U", and a split (point 2), with summary_ms 2000.
- `lesson.main` runs into a temp dir, with the series pointed at a temp copy of `series.json`.
- ffprobe checks: duration = `expected_length_ms` ± 17 ms, 1920 × 1080, 60 fps, an audio stream.
- The output mp4 is copied to `$TEST_UNDECLARED_OUTPUTS_DIR/lesson.mp4` when that variable is set.

Do not test the em estimates' values, ffmpeg filter strings or encoder settings beyond size, rate and audio presence.

## Playtest steps

P-REP-61 (lesson layout):
1. Run `bazel test //tools/capture/advent:lesson_smoke_test --test_output=errors`.
2. Open `lesson.mp4` from `bazel-testlogs/tools/capture/advent/lesson_smoke_test/test.outputs/outputs.zip`.
3. Check:
   - the title card reads "today we learn about" small and centred above the big title, with "in unbound" right-aligned under it;
   - each split shows the test pattern on the left four fifths and a black column on the right with "1 / 2", the green keyword and the white body;
   - the grid shows nine tiles with thin black borders and the U tile in the logo glow;
   - the summary shows two rows, green key left and white body right;
   - joins fade through black where the point changes and cut inside a point.
   - **Wrong:** text touching the frame's right edge, a video stretched out of its aspect, tiles without borders, a summary in columns.
   - **Over-corrected:** a fade between two segments of the same point.

## Sequencing

1. `make_title.py`: `kicker` in `title_layout`, `title_svg` and the CLI, plus the docstrings. Builds and passes the existing tests alone.
2. `lesson.py`: `LessonError`, `wrap_text`, `load_lesson`, `panel_svg`, `summary_svg`, `expected_length_ms`, `build_edit` (pure part); BUILD `py_library` `lesson` (deps `:assemble`).
3. `lesson.py` `main`: measuring, renders, ffmpeg segments, `edit.py`.
4. `LESSON.md`; BUILD entries for `lesson_test` and `lesson_smoke_test` (the tester fills them).

Disjoint from both keys plans (no C++), so it can run in parallel with `PLAN-advent-learn-keys-data.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - layout numbers from probe `learn-layout-1`'s accepted mock;
  - character limits computed from the em estimates and column widths (328 px = 384 − 2 · 28; 520 px = 760 − 40 − 200; 1000 px = 1760 − 760);
  - timing from `series.json`.
- [x] Every "Current state" claim is cited from code read for this plan, or from the probe.
- [x] The text-width premise carries probe `learn-layout-1` (BASE `c5a836c`, sanity title card 1920 × 1080 passed).
- [x] P-REP-61 is free (P-REP-60 is taken by `PLAN-advent-learn-keys-hud.md`); no "with tests" in coder steps.
- [x] No new dependency edge outside `tools/`.
- [x] Blast radius filled in; 5 files, two `tools/` subtrees.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
