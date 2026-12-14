# PLAN-advent-10-compose: 2 × 2 and 4 × 4 lesson grids with still tiles

Status: ready
Pair: low (one Python module and its doc; every key, message and layout number is written below)
Backlog source: `docs/backlog/advent-learning-weapon-slots.md`, refined in `docs/plans/PLAN-RUNWAY-advent-learn.md`, "Video 10: weapons" (piece L-10-compose). The draft's scenes:
- "4 mainlines: ... each scene is in a 2x2 grid, one after the other plays (all freeze frame at the start and once they did their playtime)";
- "+ variants shows the 2x 2grid with disc next to shuriken and imploder next to impaler; each pair plays synced, once one pair is done, the other is unfrozen";
- "mainline x categories: 4x4 grid, top left shows only unbound U ... all play simultaneously".

Concept sources: none (tooling for the learning videos).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 10 shows its weapon lines in a 2 × 2 grid whose tiles play one after another while the others hold a still frame, and the sizes in a 4 × 4 grid that plays all at once. `lesson.py` knows only 3 × 3 grids that all play. This plan adds grids of 4 and 16 tiles and a `still` tile, so the video can be built from `lesson.json` alone.

## Scope

- In:
  - a grid has 4, 9 or 16 tiles, laid out 2 × 2, 3 × 3 or 4 × 4 over the video area;
  - a file tile may carry `"still": true`: it shows one frame, the one at its `in_ms`, for the whole segment;
  - a grid's audio comes from its first file tile that is not a still (row-major), or is silence;
  - the public helper `grid_tile_rects(count)`;
  - `LESSON.md`, `load_lesson`'s and `main`'s docstrings updated to match.
- Out:
  - ISSUE 26-12-11-04 (grid rows start out of step). Probe `learn10-grid-1` found no offset in the composer (Current state). The issue stays open and is not linked from the new code.
  - Row labels beside a grid (the developer decided against them), `marks`, `pointers`, `boxes` or `spotlights` on grids, and `still` on design sides.
  - Video 10's `lesson.json`, scenes and captures (L-10-asm and the scene pieces).

## Current state

- `tools/capture/advent/lesson.py` (py_library `//tools/capture/advent:lesson`):
  - `_check_segment`, grid branch (about line 440): `grid` must be "a list of exactly 9 tiles"; a tile is `"U"` or an object with exactly the keys `file` and `in_ms` (`_keys(tile, tile_where, ("file", "in_ms"))`).
  - `TILE = {"cell_w": 512, "cell_h": 360, "w": 508, "h": 356}`. `_segment_command`'s grid branch (about line 1024) fits each tile to `w × h`, pads it to the cell and places tile i at `(cell_w · (i mod 3), cell_h · (i div 3))` with `xstack=inputs=9`. A file tile's chain is `trim=start=in_ms/1000:duration=played, setpts=PTS-STARTPTS, fps=60`, then the fit, the cell pad and the hold pad `tpad=stop_mode=clone:stop_duration={hold + 1}, trim=duration={length}`. A `"U"` tile loops `u_tile.png` and crops it with `U_CROP`.
  - `_segment_uses` gives each file tile the use `(file, in_ms + duration_ms)`; `main` checks every capture is at least as long as its uses (exit 3) and picks a grid's audio from its first file tile row-major (about line 1377).
  - `_check_clip_ref` checks a design segment's `left`/`right` "as a grid tile".
- `tools/capture/advent/LESSON.md`: "The lesson file" (`grid`: "exactly 9 tiles") and "Layout" ("Grid: tile i in cell (i mod 3, i div 3) at (512 · column, 360 · row), its content fitted to 508 × 356 and centred").
- Tests: `lesson_test.py` (`test_grid_must_have_exactly_nine_tiles` and other grid cases) and `lesson_smoke_test.py` (a 3 × 3 grid with a U, rendered for real).
- **Probe `learn10-grid-1`** (BASE `33a6ec0`, `probes/learn10-grid-1/output.txt`, ffmpeg only):
  - nine generated 60 fps clips that turn white at source frame 60, composed by `_segment_command` at `in_ms` 100, turn white at output frame 54 in every tile (sanity: 60 − 6);
  - they do the same when three of them start 50 ms late (stream start 0.05 s);
  - every video-06 grid capture starts at pts 0 (60 fps, 73 frames), and per-tile matches on that footage stay within ±1 frame, which is noise on low-contrast frames.
  - So the composer starts tiles in step, and the still tiles below can rely on the same chain.

## Design

All in `tools/capture/advent/lesson.py` and `LESSON.md`. No BUILD change, no new dependency.

### Layout

A grid of `count` tiles has `n = 2, 3, 4` columns and rows for `count = 4, 9, 16`. Cell size is `cell_w = 1536 / n`, `cell_h = 1080 / n`: 768 × 540, 512 × 360 or 384 × 270, all integers. Tile i sits in cell `(i mod n, i div n)` at `(cell_w · column, cell_h · row)`. Its content is fitted (scale keeping aspect, then black pad, `_fit`) to `(cell_w − 4) × (cell_h − 4)` and centred in the cell, so a 2 px black border surrounds every tile, as today. The 3 × 3 numbers stay exactly today's. Replace `TILE` with a function of `count` (`grid_tile_rects`, below) and compute the `xstack` layout from it. A `"U"` tile is cropped with `U_CROP` as today and fitted to its cell's content box.

### Still tiles

A file tile may carry `"still"`, a JSON boolean (default false). A still tile shows the capture's frame at `in_ms` (the first frame the chain `trim=start=in_ms/1000` keeps) for the segment's whole length, played span and hold. Build its chain as a file tile's, with `trim=start={in_ms/1000}` followed by `setpts=PTS-STARTPTS,fps=60,trim=end_frame=1`, then the fit and cell pad. Instead of the hold pad, end it with `tpad=stop_mode=clone:stop_duration={length + 1},trim=duration={length}`.
- A still needs one frame of capture: its use is `(file, in_ms + 17)` in `_segment_uses` (17 ms covers one frame at 60 fps). A playing tile's use stays `in_ms + duration_ms`.
- To continue a tile that played in the previous segment, the lesson author gives its still `in_ms = previous in_ms + previous duration_ms − 17`. `LESSON.md` says so. The composer does not check it.

### Audio

A grid's audio source is its first file tile, row-major, whose `still` is not true. With no such tile, or when it has no audio stream, the segment is silent. Today's rule ("a grid's first file tile") is this rule on a grid without stills.

### Validation (`load_lesson`)

- `grid` must be a list of 4, 9 or 16 tiles. Otherwise: `"<where>: grid must be a list of 4, 9 or 16 tiles"`.
- A tile object allows the keys `file` and `in_ms` (required) and `still` (optional). Any other key gives the usual `"<where>.grid[<j>]: unknown key '<k>'"`.
- `still` that is not a bool: `"<where>.grid[<j>]: still must be true or false"`, checked after `in_ms`.
- A design side (`left`, `right`) keeps exactly `file` and `in_ms`: `still` there is an unknown key. `_check_clip_ref` must not inherit the tile's optional key.

### Public API sketch

```python
def grid_tile_rects(count):
    r"""\brief The content box (x, y, w, h) of every tile of a `count`-tile grid in the
    1920x1080 frame, row-major.
    \pre count is 4, 9 or 16; any other value (including a bool) raises ValueError.
    \detail n = 2, 3, 4 for count 4, 9, 16; cell_w = 1536 // n, cell_h = 1080 // n; tile i has
    x = cell_w * (i % n) + 2, y = cell_h * (i // n) + 2, w = cell_w - 4, h = cell_h - 4.
    So 4 -> 764 x 536 boxes, 9 -> 508 x 356 (the 3 x 3 layout of LESSON.md), 16 -> 380 x 266.
    The boxes lie inside the 1536 x 1080 video area, do not overlap, and are separated by 4 px
    of black (2 px each side of a cell edge). A tile's content is fitted into its box keeping
    its aspect and centred; the rest of the box is black."""


def load_lesson(path, point_limit=POINT_LIMIT):
    r"""(unchanged except:)
    ... or {"grid": list of 4, 9 or 16 entries, each "U" or {"file": file, "in_ms": int >= 0,
            "still"?: bool}, "duration_ms": int > 0, "point": ..., "body": ..., "note"?: ...,
            "hold_ms"?: ...}
    A grid that is not a list of 4, 9 or 16 tiles gives "<where>: grid must be a list of 4, 9
    or 16 tiles"; a tile's "still" that is not a bool gives "<where>.grid[<j>]: still must be
    true or false" (after in_ms). A design side with "still" gives "<where>.left: unknown key
    'still'" (or right)."""


def main(argv):
    r"""(unchanged except:)
    A grid tile's capture use is in_ms + duration_ms, or in_ms + 17 for a still tile (the exit-3
    short check). A grid takes its audio from its first file tile, row-major, that is not a
    still; silence when there is none or it has no audio stream. A still tile shows the frame
    at its in_ms for the segment's whole length (played span and hold); every other file tile
    plays [in_ms, in_ms + duration_ms) and holds its own last frame. A 4-tile grid is laid out
    2 x 2, a 9-tile grid 3 x 3, a 16-tile grid 4 x 4, each tile in its grid_tile_rects box."""
```

`LESSON.md` gets the same rules: the format example and bullet for `grid`, a `still` bullet with the continuation rule (`in_ms + duration_ms − 17` of the previous turn), the Layout paragraph for "Grid" written for n = 2, 3, 4, and the audio sentence. The "Order and length" section is unchanged, because a grid still lasts `duration_ms + hold_ms`.

### Blast radius

`//tools/capture/advent:lesson` has 4 reverse dependencies (`bazel query 'rdeps(//..., //tools/capture/advent:lesson)'`): itself, `:lesson_test`, `:lesson_smoke_test`, `//:smoke`. Two files change (`lesson.py`, `LESSON.md`), one module, about 30–50 coder turns.

### Derived data

None. Finished videos 06–09 do not change: their grids are 3 × 3 without stills, and their layout numbers and audio rule are unchanged. They are not re-rendered.

## Acceptance criteria

- `load_lesson` accepts grids of 4, 9 and 16 tiles and refuses 0, 3, 8, 10, 15 and 17 with `"<where>: grid must be a list of 4, 9 or 16 tiles"`.
- A tile with `"still": true` or `false` loads. `"still": 1`, `"yes"` or `null` gives `"<where>.grid[<j>]: still must be true or false"`. `still` on a design side gives the unknown-key message.
- `grid_tile_rects(4)`, `(9)` and `(16)` return the boxes of the API sketch; `(9)` equals today's 3 × 3 layout; other counts raise `ValueError`.
- `lesson_test.py` and `lesson_smoke_test.py` pass, the smoke test through `tools/run_tests.sh` (`//:smoke`) on a machine with ffmpeg, ffprobe and rsvg-convert. The smoke cases are listed in the test contract.
- A dry run of the merged `08` and `09` lessons (`python3 tools/capture/advent/lesson.py 08 --dry-run`, `09`) prints the same edit list as on `main` before the change (the reviewer diffs the two outputs, given in the commit message or PR text).
- `LESSON.md` states the 2 × 2 / 3 × 3 / 4 × 4 layout, the `still` key with its continuation rule, and the audio rule. No ISSUE link to 26-12-11-04 is added.
- `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

Tests come from the docstrings above and `LESSON.md` (the tester does not read `_segment_command`).

- **`grid_tile_rects(count)`:**
  - classes: 4, 9, 16 → `count` boxes, row-major, as the formula;
  - relations to assert, not literals beyond the documented 3 × 3 boxes: every box inside (0, 0, 1536, 1080); no two boxes overlap; adjacent boxes in a row are 4 px apart (`x[i+1] − (x[i] + w) == 4`), and in a column too; the boxes of one grid all have the same size;
  - the 9-tile boxes equal LESSON.md's 3 × 3 layout (508 × 356 at 512 · column + 2, 360 · row + 2);
  - precondition: 0, 1, 3, 8, 10, 15, 17, 25, `True` → `ValueError`.
- **`load_lesson`, grids:**
  - counts: 4, 9 and 16 load; 3, 5, 8, 10, 15, 17 and an empty list give the grid-count message with the right `<where>`;
  - `still`: true and false load; non-bool values (1, 0, "true", null, []) give the still message with the tile's `<where>`; an unknown key next to `still` gives the unknown-key message; `still` on `left` or `right` of a design segment gives the unknown-key message there;
  - a 16-tile grid of U only, and a 4-tile grid whose tiles are all stills, load (validation does not need a playing tile).
- **`main` (exit 3 short check, in the unit test with mocked measurement as the existing cases do):** a still tile whose capture is exactly `in_ms + 17` ms long passes; one 1 ms shorter is reported short with `in_ms + 17` as the needed length. A playing tile still needs `in_ms + duration_ms`.
- **Smoke (`lesson_smoke_test.py`, real ffmpeg, generated captures).** One lesson with these grids (plus the silent 2 × 2 grid of the audio bullet):
  - a 2 × 2 grid: tile 1 plays, tiles 0, 2 and 3 are stills (one still before the white frame, one after);
  - a 4 × 4 grid: tile 0 `"U"`, tiles 1–15 play.
  - Captures are generated clips that stay black up to a known frame and then turn white, plus one clip with an audio tone and one without audio. Assert, through `grid_tile_rects` boxes and pixel samples of `segment_<k>.mp4`:
    - every playing tile turns white on the same output frame, the one its `in_ms` predicts;
    - a still tile's centre pixel is the same in the first and last frame of the segment, the hold included;
    - a still taken after a clip's white frame is white and one taken before is black;
    - audio: in the 2 × 2 grid, tile 0 (a still) is a clip with a tone and tile 1 (playing) a clip with a different tone. The segment's audio carries tile 1's tone, not tile 0's (tell them apart by frequency or by level, whichever the existing smoke helpers measure). A second 2 × 2 grid whose only toned clips are stills, with its playing tiles silent clips, renders silent (max volume at the floor, as the existing silence check).    - the rendered video's length matches `expected_length_ms`, as the existing case.
- **Do not test:** `U_CROP`, the crf, the exact ffmpeg filter strings, or pixel values beyond black/white and same/different.

## Playtest steps

None. Video 10's render step (L-10-asm) is where a human watches the grids. Nothing here supersedes an existing step.

## Sequencing

1. `grid_tile_rects`, and the grid branch of `_segment_command` rebuilt on it for any of the three counts (the 3 × 3 output unchanged). Validation accepts 4/9/16. The tree is green: existing lessons are 3 × 3.
2. `still`: validation (tile keys, bool check, design sides unchanged), `_segment_uses`, the still chain in `_segment_command`, the audio rule in `main`.
3. Docstrings (`load_lesson`, `main`, `_segment_command`, the module's public API line naming `grid_tile_rects`) and `LESSON.md`.
4. Dry runs of `08` and `09` against `main`'s output, for the commit message.

## Out of scope / follow-ups

- ISSUE 26-12-11-04 stays open. Probe `learn10-grid-1` places its cause outside the composer, so the next step is to look at the 06 captures' scene timing (the jet start per tile in `generated/advent/06/s1_*.trace`). That is a debt-critic or a later planner item, not this plan.
- Row labels beside a grid, should a later video want them (the developer decided against them for video 10).

## Open questions

None. Decided with the developer: no row labels on the 4 × 4 grid; the main-line turns are separate segments of a 2 × 2 grid with still tiles; the 4 × 4 grid plays all its tiles at once.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; `grid_tile_rects` has its `\pre`.
- [x] Every number has a source: cell sizes from 1536 × 1080 divided by n (integers for n = 2, 3, 4); the 4 px border from today's `TILE`; 17 ms as one frame at 60 fps.
- [x] Current state cited from `lesson.py`, `LESSON.md` and probe `learn10-grid-1` (BASE `33a6ec0`, sanity line passed).
- [x] No playtest step. No issue closed. No coder step says "with tests".
- [x] No new dependency edge.
- [x] Blast radius: 4 targets, 2 files, 1 module.
- [x] Acceptance criteria and test contract cover every In line (layout, still, audio, helper, docs).
- [x] Open questions empty.
