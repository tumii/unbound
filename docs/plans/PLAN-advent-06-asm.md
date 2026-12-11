# PLAN-advent-06-asm: video 06 "jetting", the lesson file and the render

Status: ready
Pair: low (one JSON file and a notes section; every text, window and order is written below)
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md`, piece L-06-asm, the learning-video template and the video 06 storyboard (points table, summary rows).
Concept sources: as `PLAN-advent-06-dir.md` and `PLAN-advent-06-rest.md`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Waits for: `PLAN-advent-06-dir.md` and `PLAN-advent-06-rest.md` merged (`lesson.py` is on `main`).

## Goal

Video 06 teaches jetting: directional jetting, hover, ground effect and dash. The compose plan's `lesson.py 06` renders it from `tools/capture/advent/06/lesson.json` and the captures of the two scene plans. This plan writes that lesson file and checks that it renders.

## Scope

- In:
  - `tools/capture/advent/06/lesson.json`;
  - a "Lesson" section in `tools/capture/advent/06/SCENES.md`: the segment list, the expected length, and the command that renders the video.
- Out:
  - Changes to `lesson.py`, the scene scripts, tracks or captures.
  - `series.json` (video 06 is not in it; `lesson.py` takes only the timing and the ad from it).
  - The main checkout's `generated/advent/final/06.mp4`: the orchestrator renders it from `main` after the merge (as videos 02–05, `docs/plans/PLAN-RUNWAY-advent-videos.md`).

## Current state

- **Lesson file format and rules:** `tools/capture/advent/LESSON.md` and `load_lesson` in `tools/capture/advent/lesson.py`.
  - Keys: `logo_from`, `kicker`, `title`, `points` (1..6), `segments` (split `{split, in_ms, out_ms, point, body, note?}` or grid `{grid: 9 × ("U" | {file, in_ms}), duration_ms, point, body, note?}`), `summary_ms`, `summary` (1..6 `{key, body}`).
  - Every text is printable ASCII and not only spaces.
  - A summary key is at most 19 characters and 520 px (48 px bold); a body is at most 52 characters and 1000 px (38 px regular).
  - Panel text wraps greedily by `text_width` (per-glyph Noto Sans advances `ADVANCE_REGULAR`/`ADVANCE_BOLD`) into the 328 px column: keyword 40 px bold, body 30 px, note 26 px. A panel's last baseline must be at most 1040 (`LESSON.md`, `lesson.py:60–72, 90–116`).
- **CLI:** `lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]`. Sections default to `<main>/generated/advent/NN`. `--dry-run` measures and prints the edit list without writing.
- **Timing** (`series.json`): `logo_ms` 2000, `title_ms` 1500, `ad_ms` 4000, `fade_ms` 300.
  - Length = logo + title + Σ segments + summary + ad − (runs + 3) · fade.
  - runs = the maximal runs of equal `point` among consecutive segments.
- **Captures:** the scene plans write them to `generated/advent/06/` of the checkout:
  - `s1_big`, `s1_static`, 9 `s1_<tile>`, `s2_big`, 17 `s2_<tile>` (`dir.sh`);
  - `s3_hover`, `s4_ground`, `s5_dash` (`rest.sh`).

  Their measured raw lengths and lesson windows are in `SCENES.md`. Tiles play `in_ms` 100 for `duration_ms` 1000, which is the jet second.

## Design

`lesson.json`, in this order (the texts are the runway drafts finished; the developer edits them later in the file without a plan):

- `logo_from`: `"merc.effect"` (runway series table);
- `kicker`: `"today we learn about"`;
- `title`: `"jetting"`;
- `points`: `["directional jetting", "hover", "ground effect", "dash"]`;
- `summary_ms`: 2000;
- `summary`:

  | key | body |
  |---|---|
  | `directional jetting` | `jet + direction (+ up or down): 26 directions` |
  | `hover` | `only jet: cancels gravity and brakes you to a stop` |
  | `ground effect` | `jet close to a surface: it pushes back` |
  | `dash` | `double-tap jet + direction: a costly burst of speed` |

**Segments.** A split's window is the one `SCENES.md` records under "Lesson windows" for its capture: `s1_big` 100–3283 and `s2_big` 100–1366, both measured. For `s3_hover`, `s4_ground` and `s5_dash` it is 100 to the raw length that the scenes 3–5 plan records.

| # | kind | file(s) | window | point | body | note |
|---|---|---|---|---|---|---|
| 1 | split | `s1_big.mp4` | 100 – 3283 | 1 | `jet + direction: you push that way, here forward and up` | `simplified keys: RMB jumps and jets up` |
| 2 | grid | `s1_flu s1_fu s1_fru / s1_lu s1_u s1_ru / s1_blu s1_bu s1_bru` | in 100, 1000 | 1 | `the nine up directions, laid out like the keys: forward on top, left on the left` | `diagonals up hold their height: the push splits between up and sideways` |
| 3 | split | `s2_big.mp4` | 100 – 1366 | 1 | `add up or down: all 26 directions, pure sideways and straight down too` | `advanced keys: LCtrl jets down` |
| 4 | grid | `s2_fl s2_f s2_fr / s2_l "U" s2_r / s2_bl s2_b s2_br` | in 100, 1000 | 1 | `the eight sideways directions, laid out like the keys: forward on top, back at the bottom` | `a medium sinks while it jets sideways` |
| 5 | grid | `s2_fld s2_fd s2_frd / s2_ld s2_d s2_rd / s2_bld s2_bd s2_brd` | in 100, 1000 | 1 | `the nine down directions` | `straight down drops 11.7 m in one second` |
| 6 | split | `s3_hover.mp4` | 100 – raw | 2 | `only jet, no direction: it cancels gravity and brakes you to a stop` | `the heavy stops over the flag and hangs there until its energy runs out` |
| 7 | split | `s4_ground.mp4` | 100 – raw | 3 | `jet close to a surface, ground or wall: it pushes back, so you climb higher` | `left: from the roof, 13.9 m in 2 s. right: jumped off the edge, 3.9 m` |
| 8 | split | `s5_dash.mp4` | 100 – raw | 4 | `double-tap jet + direction: a burst of speed for a lot of energy` | `near: dash, far: jet on the same energy. the dash lands 43 m out, the jet 34 m. the cyan glow: a dash overcharges you` |

- Grid files are written as `{"file": "<name>.mp4", "in_ms": 100}`, row-major; `duration_ms` is 1000.
- The numbers in the notes are the scene plans' measured facts (`SCENES.md`, "facts for the info texts").
- `s1_static.mp4` exists but is not used: the critic judged it adds little beside `s1_big`. The light's 75 m height does not read in the 12° grid, so segment 2's note says what the up tiles show instead: up-diagonals climb only 0.8–2.1 m in the second, against 5.0 m straight up (runway "Directions").

**Fit, computed with the merged `text_width` and `wrap_text` rule** (the advance tables of `lesson.py`, recomputed outside Python):
- Panels' last baselines for segments 1–8: 496, 574, 538, 580, 454, 482, 524, 596. All are under 1040.
- Segment 8's note names the cyan overcharge shell the dash puts on the dasher (`docs/KEYS.md`: "a dash overcharges you"). It blinks on the dasher for about 1.5 s after the dash and would otherwise read as more dashes or a shield (the critic's note on `PLAN-advent-06-rest.md`).
- Segment 7's note says "jumped off the edge" because the deep medium drifts 7 m outward from its jump while it jets up.
- The note texts name keys as the HUD's caps show them ("RMB", "LCtrl"). The `keys` set draws the short labels.
- Segments 2 and 4 name the grid layout in their bodies, because the grid cameras sit 22.5° off the forward axis and show forward and back as partly sideways drift (the critic's note on `PLAN-advent-06-dir.md`).
- Summary keys are 432, 138, 327 and 114 px wide (limit 520). Bodies are 764, 863, 639 and 871 px (limit 1000). They are 19, 5, 13 and 4 and 45, 50, 38 and 51 characters (limits 19 and 52).
- Every text is printable ASCII.

**Length:**
- runs = 4 (segments 1–5 are point 1; then 2, 3 and 4).
- The segments total about 18.6 s:
  - s1_big 3.18 s and s2_big 1.27 s (measured windows);
  - 3 grids at 1.0 s each;
  - s3 3.92 s, s4 2.62 s, s5 4.60 s (expected).
- So the video is about 2.0 + 1.5 + 18.6 + 2.0 + 4.0 − 7 · 0.3 = 26.0 s. `lesson.py` prints the exact value.

### Blast radius

- No target and no code change: 2 files in `tools/capture/advent/06/`. About 25 coder turns, most of them the two scene scripts' runs (a few minutes with a display) and the render.

### Derived data

None in the tree. The final mp4 is rendered from `main` after merge.

## Acceptance criteria

- `tools/capture/advent/06/lesson.json` holds exactly the keys, points, segments (order, files, windows, points, bodies, notes) and summary above. Each split's `out_ms` equals the window end `SCENES.md` records for that capture (3283 for `s1_big`, 1366 for `s2_big`).
- `python3 tools/capture/advent/lesson.py 06 --dry-run` exits 0. The default sections dir is the main checkout's `generated/advent/06`, where the scene scripts' captures already are.
- A full render with `--out generated/advent/final/06.mp4` (in the worktree) exits 0 and prints its length. `SCENES.md`'s Lesson section records that length, which equals `expected_length_ms` for the measured segments.
- Stills of the coder's render (`ffmpeg -ss`), named in `SCENES.md`:
  - the title card;
  - segment 1 (split with the green "directional jetting", body and note);
  - segment 2 (the up grid);
  - segment 7 (split);
  - the summary card.
- No other file changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no code. `lesson.py --dry-run` is the file's validation (`load_lesson`).

## Playtest steps

P-REP-68 (video 06, jetting, whole video):
1. From the main checkout with a display, run `tools/capture/advent/06/dir.sh`, `tools/capture/advent/06/rest.sh`, then `python3 tools/capture/advent/lesson.py 06`.
2. Watch `generated/advent/final/06.mp4` at 1080p.
   - **Correct:**
     - logo from MERC red to green;
     - "today we learn about / jetting / in unbound";
     - point 1 with two big shots and three grids, cut together without fades;
     - points 2–4 one scene each, faded between points;
     - the summary with four rows, then the ad.
     - Panels show "n / 4", the green keyword and the white text; the key caps light in the big shots.
   - **Wrong:** a grid tile in the wrong place (top row must move forward, left column left); text past the column's right edge; a fade between two segments of point 1.
   - **Texts:** change them in `lesson.json` and re-run step 1's last command; that needs no plan.

## Sequencing

1. Check that the main checkout's `generated/advent/06/` holds the 32 captures (29 from `dir.sh`, 3 from `rest.sh`), and read the windows from `SCENES.md`. If a capture is missing, run its script from the main checkout (needs a display); the orchestrator may do that for the coder.
2. Write `lesson.json`, then run the dry run.
3. Render into the worktree, view the stills, and write the Lesson section of `SCENES.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] No function; the lesson file follows the compose plan's `load_lesson` contract.
- [x] Every number has a source: timing from `series.json`, raw lengths from the scene plans, facts from probes `learn06-stage-4` … `-7` via the scene plans; the text fit was recomputed with the compose wrap rule.
- [x] "Current state" is cited from the compose and scene plans, which the dependencies merge first.
- [x] No geometric premise of its own.
- [x] P-REP-68 is free (66 and 67 are the scene plans); no "with tests" in coder steps.
- [x] No dependency edge; no target.
- [x] 2 files, one directory.
- [x] No simulation change.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
