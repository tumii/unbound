# PLAN-advent-10-asm: video 10 "weapons", the lesson file and the render

Status: ready
Pair: low (one JSON file and a notes section; every text, window, tile and mark is written below)
Backlog source: `docs/backlog/advent-learning-weapon-slots.md`, refined in `docs/plans/PLAN-RUNWAY-advent.md` ("Video 10: weapons"): piece L-10-asm, the storyboard table, "Rules fixed for the scene plans" (bullet widths, summary rows, length).
Concept sources: as the 10 scene plans (`tools/capture/advent/10/SCENES.md`; runway "Concept sources").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Waits for

Nothing. The three 10 footage pieces (cats, lines, orbits) are on `main` (at `6d4e8d3`).

## Goal

Video 10 teaches weapons in five points:
1. categories;
2. main lines;
3. in every size;
4. unique weapons;
5. slots per suit.

After the points come the summary and the ad. `lesson.py 10` renders the video from `tools/capture/advent/10/lesson.json` and the 10 captures; this plan writes that file and checks the render.

## Scope

- In:
  - `tools/capture/advent/10/lesson.json`;
  - a "Lesson" section at the end of `tools/capture/advent/10/SCENES.md`: the segment list, the expected and measured length, the render command and the stills viewed.
- Out:
  - changes to `lesson.py`, `series.json`, the scene scripts, the tracks or the captures;
  - the main checkout's `generated/advent/final/10.mp4`: the orchestrator renders it from `main` after the merge, as for 09.

## Current state

- **Lesson format** (`tools/capture/advent/LESSON.md`, `load_lesson` in `lesson.py`):
  - splits carry `point`, `body`, `note` (lists of 1–6 lines, each at most 328 px: body 30 px, note 26 px) and optional `marks` (`kind` `fast`|`slow`, label ≤ 6 characters, `in_ms <= from_ms < to_ms <= out_ms`);
  - grids carry 4/9/16 tiles, `"U"` or `{"file", "in_ms", "still"?}`, one `duration_ms` for every playing tile, `point`, `body`, `note`, and no marks;
  - a `still` tile shows the frame at its `in_ms` for the whole segment. To continue a tile that played in the previous segment, its still's `in_ms` is the previous `in_ms + duration_ms − 17`;
  - a grid takes the audio of its first non-still file tile, row-major;
  - segments of the same point join by a cut; a point change fades;
  - `length = logo_ms + title_ms + Σ segments + summary_ms + ad_ms − (runs + 3) · fade_ms`, where runs counts the first segment and every point change.
- **Timing** (`series.json`): logo 2000, title 1500, ad 4000, fade 300. `10` need not be in `series.json`.
- **Captures and played spans** (`10/SCENES.md`; raw lengths by ffprobe):

  | capture | raw ms | usable span (capture ms) |
  |---|---|---|
  | `c1a` | 4417 | |
  | `c1b` | 3817 | |
  | `c1c` | about 2567 (expected; the window was shortened to end on the kill and its length is not yet measured) | |
  | `c1d` | 3200 (slowed) | 10 % from about raw 1483 (after the ramp in from raw 1350) to about raw 2150; ramp back to 100 % ends at about raw 2250 |
  | `c2_<w>` (6) | 2417 | disc, shuriken 300–1100; grenade 300–1500; chaingun, imploder 300–2300; impaler 300–950 |
  | `c3_<w>` (15) | 3917 | disc row 300–1300; grenade row (thumper, GL S/M/L) 300–1600; chaingun row (pistol, CG S/M/L) and imploder row (XS/S/M/L) 300–3800 |
  | `c4a` | 3617 | |
  | `c4b`, `c4c` | 4517 | |
  | `c5a`, `c5b`, `c5c` | 3017 | |

  The spans' reasons are in `SCENES.md` ("Played spans for L-10-asm"): after them the target has left the frame, or the shooter turns or fires at its own feet.
- **The main checkout's `generated/advent/10/`** holds only the six orbit captures (`c4a`–`c5c`). The cats and lines captures were made in worktrees that no longer exist. `cats.sh` and `lines.sh` need a display and `./play`, an untracked symlink that worktrees lack.
- **Panel text widths**, measured now with `lesson.text_width`:
  - keywords at 40 px bold: "categories" 210, "main lines" 205, "in every size" 246, "unique weapons" 328 (at the limit, one line), "slots per suit" 258;
  - every body line at 30 px: at most 320 ("medium: disc launcher");
  - notes at 26 px: "slugs regrow" 159, "shuriken: no splash" 237, "impaler: no splash" 224;
  - summary keys at 48 px bold: at most 394 (limit 520);
  - summary bodies at 38 px: at most 780 (limit 1000), at most 42 characters (limit 52).

## Design

### Header

- `logo_from`: `"deep.effect"` (the runway's series table);
- `kicker`: `"today we learn about"`; `title`: `"weapons"`;
- `points`: `["categories", "main lines", "in every size", "unique weapons", "slots per suit"]`;
- `summary_ms`: 7000;
- `summary` (six rows, the runway's):

  | key | body |
  |---|---|
  | `categories` | `side arm, small, medium, large` |
  | `main lines` | `disc, grenade launcher, chaingun, imploder` |
  | `unique weapons` | `railgun, many side arms and large weapons` |
  | `light suit` | `side arm and small` |
  | `medium suit` | `side arm, small and medium` |
  | `heavy suit` | `side arm, small, medium and large` |

### Bodies

The body is a growing list within a point; the newest line is not highlighted. A "+" means the previous segment's list plus these lines.

| segments | body (list) | note |
|---|---|---|
| 1 | `large: mortar` | |
| 2 | + `medium: disc launcher` | |
| 3 | + `small: impaler` | |
| 4 | + `side arm: shotgun` | |
| 5 | `disc: all-rounder` | |
| 6 | + `grenades: area denial` | |
| 7 | + `chaingun: sustain` | |
| 8 | + `imploder: burst` | |
| 9 | the four lines of segment 8 | `shuriken: no splash` |
| 10, 11 | the four lines of segment 8 | `impaler: no splash` |
| 12, 13, 14 | `disc: damage`, `grenades: damage`, `chaingun: fire rate`, `imploder: magazine` | |
| 15 | `railgun: arm only` | `slugs regrow` |
| 16 | + `revolver: side arm`, `shotgun: side arm` | |
| 17 | + `mortar: large`, `boom blaster: large` | |
| 18 | `light: side arm, small` | |
| 19 | + `medium: + medium` | |
| 20 | + `heavy: + large` | |

A segment without a note has no `note` key.

Panel fit, at its tallest (segment 17): keyword baseline 190, five body lines at 254–422. Segment 9: four lines to 380, note at 452. Both are under 1040.

### Segments

Splits first (no `hold_ms`, boxes, pointers or spotlights):

| # | split | in–out | point | marks |
|---|---|---|---|---|
| 1 | `c1a.mp4` | 100–4400 | 1 | |
| 2 | `c1b.mp4` | 100–3800 | 1 | |
| 3 | `c1c.mp4` | 100–(raw − 17) | 1 | |
| 4 | `c1d.mp4` | 100–3183 | 1 | slow `x0.1` 1350–2200 |
| 15 | `c4a.mp4` | 100–3600 | 4 | |
| 16 | `c4b.mp4` | 100–4500 | 4 | |
| 17 | `c4c.mp4` | 100–4500 | 4 | |
| 18 | `c5a.mp4` | 100–3000 | 5 | |
| 19 | `c5b.mp4` | 100–3000 | 5 | |
| 20 | `c5c.mp4` | 100–3000 | 5 | |

- Each window ends at most at the raw length minus 17 ms, as in 09.
- Segment 3's `out_ms` is `c1c`'s measured raw length minus 17, about 2550; the capture ends on the kill.
- Segment 4's mark uses 09's rule: it starts where the ramp in starts (raw 1350) and ends halfway through the ramp out (about raw 2150–2250, so 2200).

Grids. Tiles are listed row-major. "P a–b" is a playing tile `{"file", "in_ms": a}` that plays to b = `in_ms + duration_ms`. "S a" is `{"file", "in_ms": a, "still": true}`. Every file is `c2_<w>.mp4` or `c3_<w>.mp4`.

**Point 2a** (segments 5–8, 2 × 2: disc M, grenade launcher M / chaingun M, imploder M). Each tile plays in turn:

| # | duration_ms | `disc_launcher_m` | `grenade_launcher_m` | `chaingun_m` | `imploder_m` |
|---|---|---|---|---|---|
| 5 | 800 | P 300–1100 | S 300 | S 300 | S 300 |
| 6 | 1200 | S 1083 | P 300–1500 | S 300 | S 300 |
| 7 | 2000 | S 1083 | S 1483 | P 300–2300 | S 300 |
| 8 | 2000 | S 1083 | S 1483 | S 2283 | P 300–2300 |

**Point 2b** (segments 9–11, 2 × 2: disc M, shuriken M / imploder M, impaler M). The pairs play in sync.
- The impaler's span ends at 950, but the imploder's runs to 2300. So the bottom pair takes two segments: both play for 650 ms, then the impaler holds its last frame while the imploder plays on.

| # | duration_ms | `disc_launcher_m` | `shuriken_launcher_m` | `imploder_m` | `impaler_m` |
|---|---|---|---|---|---|
| 9 | 800 | P 300–1100 | P 300–1100 | S 300 | S 300 |
| 10 | 650 | S 1083 | S 1083 | P 300–950 | P 300–950 |
| 11 | 1350 | S 1083 | S 1083 | P 950–2300 | S 933 |

**Point 3** (segments 12–14, 4 × 4). Tile 0 is `"U"`. The rows are:
- disc: `disc_launcher_s`, `disc_launcher_m`, `disc_launcher_l`;
- grenades: `thumper`, `grenade_launcher_s`, `grenade_launcher_m`, `grenade_launcher_l`;
- chaingun: `pistol`, `chaingun_s`, `chaingun_m`, `chaingun_l`;
- imploder: `imploder_xs`, `imploder_s`, `imploder_m`, `imploder_l`.

All 15 tiles start together. Each row holds its last frame when its span ends:

| # | duration_ms | disc row (3) | grenade row (4) | chaingun and imploder rows (8) |
|---|---|---|---|---|
| 12 | 1000 | P 300–1300 | P 300–1300 | P 300–1300 |
| 13 | 300 | S 1283 | P 1300–1600 | P 1300–1600 |
| 14 | 2200 | S 1283 | S 1583 | P 1600–3800 |

Every played span lies inside its capture's usable span above.

### Length

- Point 1: 4300 + 3700 + c (about 2450) + 3083 = 13533 at c = 2450.
- Point 2: 800 + 1200 + 2000 + 2000 + 800 + 650 + 1350 = 8800.
- Point 3: 1000 + 300 + 2200 = 3500.
- Point 4: 3500 + 4400 + 4400 = 12300.
- Point 5: 3 × 2900 = 8700.
- Σ = 46833; runs = 5.
- **Expected length:** 2000 + 1500 + 46833 + 7000 + 4000 − 8 · 300 = 58933 ms (58.9 s), plus (c − 2450).

The runway guessed about 75 s; the measured spans are shorter.

## Blast radius

No target and no code change: 2 files in `tools/capture/advent/10/`, about 20–30 coder turns, most of them on the render and the stills.

## Derived data

None in the tree. The final mp4 is rendered from `main` after the merge.

## Acceptance criteria

- `tools/capture/advent/10/lesson.json` holds exactly the header, the 20 segments and the summary above, and no `outro` or `coda`. That covers each segment's order, kind, files, windows, tiles, stills, durations, points, bodies, notes and the mark.
- `python3 tools/capture/advent/lesson.py 10 --dry-run` exits 0 against the main checkout's `generated/advent/10`.
- A full render exits 0: run it in the worktree with `--out generated/advent/final/10.mp4` and `--sections` left at its default (the main checkout's `generated/advent/10`).
  - Its length (ffprobe) is the expected length within one frame per join, using the measured `c1c`.
  - The Lesson section of `SCENES.md` records it.
- Stills of the render, each named in `SCENES.md` with what it shows:
  - the title card ("today we learn about / weapons / in unbound");
  - segment 1: "1 / 5", "categories", "large: mortar";
  - segment 4 during its `x0.1` mark, the shotgun half drawn;
  - segment 6 (the grenade tile playing, the disc tile frozen on its last frame, the bottom two on their first);
  - segment 11 (the imploder playing, the impaler frozen), with "impaler: no splash";
  - segment 12 (the 4 × 4 grid with the U top left, all 15 tiles in motion);
  - segment 14 (disc and grenade rows frozen);
  - segment 17: five body lines inside the panel;
  - segment 20: three lines;
  - the summary, six rows inside the margins.
- No other file changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: there is no code. `lesson.py --dry-run` (`load_lesson`) validates the file.

## Playtest steps

P-REP-96 (video 10, "weapons", the whole video). It supersedes the footage step P-REP-94; the orchestrator deletes P-REP-94 at merge.
1. From the main checkout, with a display, run `tools/capture/advent/10/cats.sh`, `lines.sh` and `orbits.sh`, then `python3 tools/capture/advent/lesson.py 10`.
2. Watch `generated/advent/final/10.mp4` (59 s) at 1080p.
   - Correct:
     - the logo from the DEEP effect colour to green, then "today we learn about / weapons / in unbound";
     - point 1: four shots of the heavy, the list growing by one category per shot, the shotgun draw under `x0.1`;
     - point 2: a 2 × 2 grid whose tiles play one after another, then a second 2 × 2 grid whose pairs play together;
     - point 3: a 4 × 4 grid with the U top left, all tiles starting together, the top two rows freezing early;
     - point 4: three orbits with a weapon fired in each;
     - point 5: three orbits round the back;
     - the summary with six rows;
     - the ad.
   - Wrong:
     - a grid tile jumping (not a still) when its turn ends;
     - a line past the column's right edge;
     - a fade between shots of the same point.
   - Texts: edit `lesson.json` and re-run the last command; that needs no plan.

## Sequencing

1. Captures. The main checkout's `generated/advent/10/` must hold all 31 files the segments name; today it holds the six orbit files.
   - Run `cats.sh` and `lines.sh` from the main checkout with a display. The orchestrator runs them before spawning the coder if the coder has no display.
   - Measure `c1c`'s raw length and set segment 3's `out_ms` to it minus 17.
   - Compare every other raw length with the Current-state table. If one differs by more than 17 ms, stop and report; do not re-time the spans.
2. Write `lesson.json`, then run the dry run.
3. Render into the worktree, view the stills, and write the Lesson section of `SCENES.md`.

## Out of scope / follow-ups

- Recaptures for the open art issues from the footage pieces (boom blaster shot, weapon box readability, hit feedback, breakup lag, grid framing): each goes through its own issue. The re-render after one lands needs no plan.
- **Trims**, if the developer finds 59 s too long: drop segment 9 (−0.8 s), or shorten the 2a chaingun and imploder turns.

## Open questions

None.

## Ready checklist (planner)

- [x] No function; the file follows `load_lesson`'s contract (`LESSON.md`).
- [x] Every number has a source: timing from `series.json`; raw lengths, spans and the slow stretch from `10/SCENES.md`; text widths measured now with `lesson.text_width`.
- [x] Still `in_ms` values follow `LESSON.md`'s continuation rule (previous end − 17); every played span lies inside its usable span; mark inside its window.
- [x] Panel heights checked; length recomputed from the windows and durations.
- [x] P-REP-96 is free (`docs/PLAYTEST.md` holds up to P-REP-94; P-REP-95 is named by `PLAN-advent-11-invite.md`). No coder step says "with tests".
- [x] No dependency edge, no target, 2 files.
- [x] Open questions empty.
