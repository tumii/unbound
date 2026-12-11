# PLAN-advent-07-asm: video 07 "skiing", the lesson file and the render

Status: ready
Pair: low (one JSON file and a notes section; every text, window, mark and order is written below)
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md`: piece L-07-asm, the learning-video template, and the video 07 storyboard (points table, summary rows, finale placement).
Concept sources: as `PLAN-advent-07-valley.md` and the merged scene 4 work (`tools/capture/advent/07/SCENES.md`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Waits for: nothing in code (valley, wall, finale and outro are merged). Step 1 needs the main checkout's captures; see Sequencing.

## Goal

Video 07 teaches skiing in four points: omni ski, carving, boosting and wall skiing. It ends on the "... and shenanigans" finale.
- `lesson.py 07` renders it from `tools/capture/advent/07/lesson.json` and the 07 captures.
- This plan writes that lesson file and checks that it renders.

## Scope

- In:
  - `tools/capture/advent/07/lesson.json`;
  - a "Lesson" section at the end of `tools/capture/advent/07/SCENES.md`: the segment list, the expected length, the render command and the stills viewed.
- Out:
  - Changes to `lesson.py`, `series.json`, the scene scripts, tracks or captures.
  - The main checkout's `generated/advent/final/07.mp4`: the orchestrator renders it from `main` after the merge, as for 06.

## Current state

- **Lesson format** (`tools/capture/advent/LESSON.md`, `load_lesson` in `lesson.py`):
  - Keys: `logo_from`, `kicker`, `title`, `points`, `segments` (split with optional `marks` and `hold_ms`, or grid), `summary_ms`, `summary`, and an optional `outro` `{title, clips: 1..4 × {file, in_ms, out_ms}}`.
  - A listed body or note line wider than 328 px is refused (body 30 px, note 26 px).
  - Summary keys: at most 19 characters and 520 px (48 px bold). Summary bodies: at most 52 characters and 1000 px (38 px).
  - Marks: `in_ms <= from_ms < to_ms <= out_ms`, in order, `kind` `fast`|`slow`, label at most 6 characters.
- **Timing** (`series.json`): logo 2000, title 1500, ad 4000, fade 300.
  - `length = logo + title + Σ segments + summary + ad − (runs + 3)·fade`;
  - with an outro, add `title_ms + Σ clips − 2·fade`.
- **Merged 06 lesson** (`tools/capture/advent/06/lesson.json`): bodies and notes as lists of lines, split windows starting at `in_ms` 100 (issue 26-12-06-01), `summary_ms` 6000.
- **Captures and raw lengths:** `tools/capture/advent/07/SCENES.md` (ffprobe), all in `generated/advent/07/`.

  | capture | raw | speed spans (raw) |
  |---|---|---|
  | `s1_ride` | 5033 | 200 % from 3123 (ramp 2990–3123) |
  | `s1_top_path` | 7017 | 100 %; second valley-floor crossing at raw 6500 (scene 10950) |
  | `s2_fwd`, `s2_left`, `s2_right` | 3017, 1150, 1400 | 100 % |
  | `s2_curve`, `s3_boost` | 4017 each | 100 % |
  | `s3_top_path` | 6017 | 100 % |
  | `s4_fast` | 5233 | ramp 2510–2643, 200 % 2643–3543, ramp 3543–3677 |
  | `s4_steer` | 2617 | 100 % |
  | `s4_slow` | 6717 | ramp 1900–2100 to 400 %, 400 % to 3500, ramp to 200 % to 3600, 200 % to 5450, ramp to 100 % to 5650 (edges ±70 ms, `SCENES.md`) |
  | `finale_pov` | 3017 | 100 % |
  | `finale_stay` | 3017 | usable raw 0–1200 only |

- **Missing captures:** today the main checkout's `generated/advent/07/` holds only the valley captures (`s1_*`, `s2_*`, `s3_*`). `s4_*` come from `wall.sh` and `finale_*` from `finale.sh`.
  - Both need a display.
  - `finale.sh` reads `replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd` from the main checkout. That file is present.

## Design

### Header

- `logo_from`: `"merc.player"` (runway series table);
- `kicker`: `"today we learn about"`;
- `title`: `"skiing"`;
- `points`: `["omni ski", "carving", "boosting", "wall skiing"]`;
- `summary_ms`: 8200;
- `summary` (the runway's rows):

  | key | body |
  |---|---|
  | `omni ski` | `only ski: minimal friction in all directions` |
  | `carving` | `ski + direction: no friction along your heading` |
  | `boosting` | `ski + direction + jet: thrust adds speed` |
  | `wall skiing` | `ski + forward at a wall: ride it level` |

### Segments (all splits; no `hold_ms`)

Each `out_ms` is the measured raw length minus one frame (17 ms). The cut that differs is `s1_top_path`, which ends at 6600, just after the second crossing. Bodies and notes are lists, one string per line, as written with ` / ` between lines below.

| # | file | in–out | point | body | note | marks |
|---|---|---|---|---|---|---|
| 1 | `s1_ride.mp4` | 100–5016 | 1 | `only ski: / minimal friction / in all directions` | `the slope swings you / side to side` | fast `x2` 2990–5016 |
| 2 | `s1_top_path.mp4` | 100–6600 | 1 | as 1 | `from above` | none |
| 3 | `s2_fwd.mp4` | 100–3000 | 2 | `ski + direction: / no friction / along your heading` | `forward: nearly straight` | none |
| 4 | `s2_left.mp4` | 100–1133 | 2 | as 3 | `carve left` | none |
| 5 | `s2_right.mp4` | 100–1383 | 2 | as 3 | `carve right` | none |
| 6 | `s2_curve.mp4` | 100–4000 | 2 | as 3 | `view along the curve` | none |
| 7 | `s3_boost.mp4` | 100–4000 | 3 | `ski + direction + jet: / your thrusters / add speed` | `same curve, jet on` | none |
| 8 | `s3_top_path.mp4` | 100–6000 | 3 | as 7 | `left: omni / middle: carve / right: boost` | none |
| 9 | `s4_fast.mp4` | 100–5216 | 4 | `ski + forward at a wall: / you attach and / ride it level` | `jump off to leave` | fast `x2` 2510–3610 |
| 10 | `s4_steer.mp4` | 100–2600 | 4 | as 9 | `left and right: / climb or descend` | none |
| 11 | `s4_slow.mp4` | 100–6700 | 4 | as 9 | `slow: jets hold you / until energy runs out` | fast `x4` 1900–3550, fast `x2` 3550–5550 |

- A single-line note is still written as a one-element list, as 06 does for its listed notes.
- Mark edges cover the ramps: a mark starts where its ramp starts and ends halfway through the ramp out.

### Outro

```json
"outro": {"title": "... and shenanigans",
          "clips": [{"file": "finale_pov.mp4", "in_ms": 100, "out_ms": 3000},
                    {"file": "finale_stay.mp4", "in_ms": 100, "out_ms": 1200}]}
```

`finale_stay` ends at 1200, the usable span recorded in `SCENES.md`: the rider is a speck by raw 1500.

### Fit (computed with `lesson.py`'s `ADVANCE_REGULAR`/`ADVANCE_BOLD` and `text_width`)

The computation was checked against the 06 plan's value: "directional jetting" at 48 px bold comes to 432 px, as recorded there.
- **Body lines at 30 px** (limit 328): the widest is "ski + forward at a wall:" at 314.8. The others:
  - "along your heading" 275.2;
  - "ski + direction + jet:" 272.3;
  - all the rest are under 223.
- **Note lines at 26 px** (limit 328): the widest is "forward: nearly straight" at 289.0; the next is "until energy runs out" at 257.1.
- **Keywords at 40 px bold:** "wall skiing" is the widest at 212.5, so every keyword fits on one line.
- **Panels:** at most 3 body lines and 3 note lines, so the last baseline is at most 190 + 64 + 2·42 + 72 + 2·36 = 482 (limit 1040).
- **Summary keys** (limit 520 px, 19 characters): 203.0, 178.3, 211.2 and 255.0 px; 8, 7, 8 and 11 characters.
- **Summary bodies** (limit 1000 px, 52 characters): 716.5, 810.0, 677.0 and 604.0 px; 44, 47, 40 and 38 characters.
- Every text is printable ASCII, and `title` and `outro.title` are in the logo alphabet.

### Reading rule (as 06: new space-separated tokens on screen ÷ visible time ≤ 5 per second; a faded join costs 300 ms at that end)

| shot | new tokens | visible s | per s |
|---|---|---|---|
| 1 | 7 + 7 | 4.62 | 3.0 |
| 2 | 2 | 6.50 | 0.3 |
| 3 | 8 + 3 | 2.60 | 4.2 |
| 4 | 2 | 1.03 | 1.9 |
| 5 | 2 | 1.28 | 1.6 |
| 6 | 4 | 3.60 | 1.1 |
| 7 | 8 + 4 | 3.60 | 3.3 |
| 8 | 6 | 5.60 | 1.1 |
| 9 | 12 + 4 | 4.82 | 3.3 |
| 10 | 6 | 2.50 | 2.4 |
| 11 | 8 | 6.30 | 1.3 |
| summary | 6 + 32 | 7.60 | 5.0 |

The summary's 38 tokens set `summary_ms` at 8200: (8200 − 600) / 1000 × 5 = 38.

### Length

- runs = 4 (segments 1–2, 3–6, 7–8, 9–11).
- Segments: 4916 + 6500 + 2900 + 1033 + 1283 + 3900 + 3900 + 5900 + 5116 + 2500 + 6600 = 44548 ms.
- Body: 2000 + 1500 + 44548 + 8200 + 4000 − 7·300 = 58148 ms.
- Outro: + 1500 + (2900 + 1100) − 2·300 = 4900 ms.
- **Expected length: 63048 ms (63.0 s).**

The runway's 52–57 s estimate assumed a 2 s summary and 6 s of finale. This plan keeps every shot, as the runway requires. The trims are listed under follow-ups.

## Blast radius

No target and no code change: 2 files in `tools/capture/advent/07/`, about 25 coder turns. Most of them go to the render and its stills; the captures need a display.

## Derived data

None in the tree. The final mp4 is rendered from `main` after the merge.

## Acceptance criteria

- `tools/capture/advent/07/lesson.json` holds exactly:
  - the header, the eleven segments (order, files, windows, points, body and note lines, marks), the summary and the outro above;
  - no `hold_ms`, no grid.
- `python3 tools/capture/advent/lesson.py 07 --dry-run` exits 0 against the main checkout's `generated/advent/07`.
- A full render with `--out generated/advent/final/07.mp4` (in the worktree) exits 0. Its length (ffprobe) equals 63048 ms within one frame per clip join; `SCENES.md`'s Lesson section records it.
- Stills of the render (`ffmpeg -ss`), each named in `SCENES.md` with what it shows:
  - the title card ("today we learn about / skiing / in unbound");
  - segment 1 during its mark (the `x2` mark top right, "1 / 4", "omni ski");
  - segment 8 (three coloured lines; the note's three lines);
  - segment 11 during the `x4` mark;
  - the summary card (four rows inside the margins);
  - the outro title card;
  - `finale_stay`'s clip with the rider visible.
- No other file changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no code. `lesson.py --dry-run` (`load_lesson`) validates the file.

## Playtest steps

P-REP-75 (video 07, skiing, whole video):
1. From the main checkout with a display, run these in order:
   - `tools/capture/advent/07/valley.sh`;
   - `tools/capture/advent/07/wall.sh`;
   - `tools/capture/advent/07/finale.sh`;
   - `python3 tools/capture/advent/lesson.py 07`.
2. Watch `generated/advent/final/07.mp4` at 1080p.
   - **Correct:**
     - logo from MERC player colour to green, then "today we learn about / skiing / in unbound";
     - point 1: the ride with `x2` top right during the weave, then the overhead line, cut together;
     - point 2: four shots cut together; point 3: two shots; point 4: three shots, with `x2`, `x4` then `x2` in the slow wall run;
     - the summary with four rows, then "... and shenanigans", the tube ride and the stay camera, then the ad.
   - **Wrong:**
     - a speed mark showing while the shot plays at 100 %;
     - text past the column's right edge;
     - a fade between shots of the same point.
   - **Texts:** to change them, edit `lesson.json` and re-run the last command; that needs no plan.

## Sequencing

1. Check that the main checkout's `generated/advent/07/` holds all 13 files of the segment and outro tables. Today `s4_*` and `finale_*` are missing.
   - `wall.sh` and `finale.sh` make them; run them from the main checkout, with a display.
   - The orchestrator runs them before spawning the coder if the coder has no display.
   - Compare each raw length with the table above. If one differs by more than 17 ms, set that `out_ms` to the new length minus 17 and recompute the length line.
2. Write `lesson.json`; run the dry run.
3. Render into the worktree, view the stills, write the Lesson section of `SCENES.md`.

## Open questions

None.

## Out of scope / follow-ups

- The length (63 s) is above the runway's 52–57 s. Three trims would each bring it down, if the developer wants that after watching:
  - end `s4_slow` at raw 6000 (−0.7 s);
  - shorten summary bodies to cut `summary_ms` (−0.2 s per token);
  - start `s1_top_path` later. Not recommended: the line would start mid-run.

## Ready checklist (planner)

- [x] No function; the file follows `load_lesson`'s contract (`LESSON.md`).
- [x] Every number has a source: timing from `series.json`, raw lengths and speed spans from `SCENES.md`, widths from `lesson.py`'s tables (sanity: 432 px for 06's key).
- [x] "Current state" was read from `LESSON.md`, `lesson.py`, `series.json`, 06's `lesson.json`, `SCENES.md` and `ls generated/advent/07`.
- [x] No geometric premise of its own.
- [x] P-REP-75 is free (74 is the valley plan's); no "with tests" in coder steps.
- [x] No dependency edge; no target; 2 files.
- [x] No simulation change.
- [x] Acceptance criteria cover every "In" line; length recomputed from the windows.
- [x] Open questions empty.
