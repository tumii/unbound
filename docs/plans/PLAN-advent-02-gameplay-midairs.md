# PLAN-advent-02-gameplay-midairs: "Midair a friend" with three quick midair kills before the disc ride

Status: ready
Pair: art-ultra
Runway: `PLAN-RUNWAY-advent-videos.md`, piece V2-game-2 redo (phase A: runs on `main`).
Backlog source: `docs/backlog/short-videos.md`, video 2 gameplay ("Midair a friend"). Redo requested by the developer through the run log `docs/reports/2026-12-06-ready-plans.md` O4: "replace the impaler kill with more midair kills (mid to high distance, non-trivial relative velocity, shorter cuts fine)".

Developer decisions (this session):
- **Length.** The section grows to about 10 s (it was 7.00 s).
- **Quick kills.** Three: drop 21:11 at 331090 (48 m), raindance_ta 20:45 at 217390 (47 m), drop 21:46 at 1393190 (26 m, shooter at 33 m/s).
- **Shot.** Each quick kill is the shooter's first person through the fire, then a hard cut to a fixed camera near the victim showing the disc arrive and the blast.
- **Kept.** The 90 m disc bullet cam (lead-in, ride, orbit) stays.

Concept sources: none (video content).
Probe: `generated/probe/advent02-kills-1/` (BASE `983a11bf`, both sanity lines passed: the impaler kill's fire 102870 and end 104000, and the bullet cam's fire 210100 and end 210670, reproduced exactly; no fixes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Replace the 115 m impaler quick cut, which does not read (the critic found the target about 18 px tall at 720p, with no visible hit or death), with three short disc kills that do. Each shows the shot from the shooter's eyes, then the disc arriving and the blast from beside the victim. The 90 m bullet cam follows, with the critic's two camera notes fixed. Output: `generated/advent/02/gameplay.mp4`, 1920×1080, 60 fps, 9.67 s.

## Scope

- In, under `tools/capture/advent/02/`:
  - new `gameplay_q1.track`, `gameplay_q2.track`, `gameplay_q3.track`;
  - delete `gameplay_a.track`;
  - edit `gameplay_b.track` (orbit radius and height, held pose);
  - rewrite `gameplay.sh` (captures, muxes) and `gameplay_edit.json`;
  - README: gameplay file lines, capture lines, stills.
- Out:
  - the feature section and its raindance clip (`PLAN-advent-02-raindance-clip.md`);
  - code;
  - ISSUE 26-12-06-16 (stale and double-struck kill-feed lines): stays visible and open;
  - ISSUE 26-12-06-05 (slowed capture draws discs at whole ticks, blast late): clip B keeps its 30 fps / 30 % workaround;
  - ISSUE 26-12-06-17 (a track key on an agent that leaves the world falls back to first person): avoided with `pose` keys, not fixed.

## Current state

- **`gameplay.sh`** (read for this plan):
  - It captures clip A from `replay_a` (drop 21:46), and the lead-in and clip B from `replay_b` (drop 21:11).
  - Both replays are read from the main checkout's `replays/` through `git rev-parse --path-format=absolute --git-common-dir`.
  - Config dir `generated/advent/02/config`, `--capture-hud killfeed`; clip B at `--capture-fps 30`, muxed `--fps 30`.
- **`gameplay_b.track`:**
  ```
  speed   @210160 30
  chase   @210160 1 eye 0,-2500,600 at 0,4000,0 fov 70
  orbit   @210600 0 radius 5000 height 1000 rate 20 fov 70
  pose    @210690 eye -67908,40739,57209 at -72906,40582,56209 fov 70
  ```
  The pose is the orbit's eye at 210690: eye − at = (4998, 157, 1000), that is radius 5000 at θ = 20°/s × 0.09 s = 1.8°, height 1000.
- **`gameplay_edit.json`:**
  - clip A 0–2600;
  - lead-in 1093–2660 (1567 ms);
  - clip B 0–1933 and 2100–3000.
- **Critic notes on clip B** (run log O4):
  - The camera sits inside the blast for 22 frames. The disc's blast radius is 4500 mm (probe) and the orbit radius 5000 mm, with the camera 1000 mm above.
  - The orbit's target looks grounded: from 1 m above, the ground's far grid edge sits at the victim's feet.
- **Measured** (probe advent02-kills-1; recording ms; all three quick kills are shots by agent 1, the recording player, at agent 0, disc launcher S):

  | id | replay (`replays/`) | fire | round end | kill feed | flight | round present | victim leaves world |
  |---|---|---|---|---|---|---|---|
  | Q1 | `20261202-211148-ubd_drop-client-low.ubreplay` | 330710 | 331020 | 331090 | 48276 mm, 310 ms | 6/6 | by the next sample after the end |
  | Q2 | `20261202-204524-raindance_ta-client-low.ubreplay` | 216990 | 217310 | 217390 | 47015 mm, 320 ms | 7/7 | 217350 |
  | Q3 | `20261202-214646-ubd_drop-client-low.ubreplay` | 1392970 | 1393110 | 1393190 | 25322 mm, 140 ms | 3/3 | stays to 1396150 |
  | B | `20261202-211148-ubd_drop-client-low.ubreplay` | 210100 | 210670 | 210740 | 89988 mm, 570 ms | 12/12 | by the next sample after the end |

- **Victim-side eyes.** For each kill the probe tried, in order: distance 12 m then 18 m, then side angle 90°, −90°, 60°, −60°, 120°, −120° from the direction back to the muzzle, then height +3 m then +6 m above the hit. An eye counted as valid when it is not in solid, has clear lines to the hit and to the round's path 20 m before the hit (both with 500 mm margins), and lies more than blast radius + 2 m from the hit. All 24 eyes are valid for Q1–Q3. The first, used below, is 12 m at 90° and +3 m for each.
- **Why `pose` and not `look_at`:** the victim leaves the recorded world within 50 ms of the hit in Q1, Q2 and B. A `look_at` or `orbit` key on it would then fall back to first person (ISSUE 26-12-06-17). A `pose` aimed at the hit point holds.

## Design

All paths are under `tools/capture/advent/02/`. `gameplay.sh` keeps its structure:
- config dir and `killfeed` HUD set as today;
- replays from the main checkout's `replays/`;
- `bazel build //src/unbound/app:main`.

It defines:
- `replay_a` = the 21:46 drop file;
- `replay_b` = the 21:11 drop file;
- `replay_c` = `20261202-204524-raindance_ta-client-low.ubreplay`.

### Quick kills

Each quick track: agent 1's first person from 600 ms before the fire, then a hard cut to the fixed eye at the cut time, aimed at the hit, fov 60. All times are recording ms and multiples of 10.
- **Capture window:** fire − 600 to end + 1100, 60 fps, `--capture-hud killfeed`.
- **Cut time:** fire + min(100, flight / 2), rounded down to 10 ms. So the disc is seen leaving the barrel in first person and arriving from the side.

`gameplay_q3.track`:
```
# Drop replay 12-02 21:46, agent 1's 25.3 m midair disc kill on agent 0 at 33 m/s: fire 1392970, round end 1393110, kill 1393190.
# Agent 1's first person through the fire, then a fixed eye 12 m beside and 3 m above the hit.
pov     @1392370 1
pose    @1393040 eye -52650,-144486,9369 at -42386,-150703,6369 fov 60
```
Capture: `--replay "$replay_a" --capture "$out/cap_gameplay_q3" --capture-from 1392370 --capture-to 1394210 --capture-track "$here/gameplay_q3.track" --capture-hud killfeed`.

`gameplay_q2.track`:
```
# Raindance TA replay 12-02 20:45, agent 1's 47.0 m midair disc kill on agent 0: fire 216990, round end 217310, kill 217390.
# Agent 1's first person through the fire, then a fixed eye 12 m beside and 3 m above the hit.
pov     @216390 1
pose    @217090 eye 24790,612381,108568 at 24898,624381,105568 fov 60
```
Capture: `--replay "$replay_c" --capture "$out/cap_gameplay_q2" --capture-from 216390 --capture-to 218410 --capture-track "$here/gameplay_q2.track" --capture-hud killfeed`.

`gameplay_q1.track`:
```
# Drop replay 12-02 21:11, agent 1's 48.3 m midair disc kill on agent 0: fire 330710, round end 331020, kill 331090.
# Agent 1's first person through the fire, then a fixed eye 12 m beside and 3 m above the hit.
pov     @330110 1
pose    @330810 eye -48602,84548,20554 at -47854,72571,17554 fov 60
```
Capture: `--replay "$replay_b" --capture "$out/cap_gameplay_q1" --capture-from 330110 --capture-to 332120 --capture-track "$here/gameplay_q1.track" --capture-hud killfeed`.

Mux each with `python3 tools/capture/mux.py "$out/cap_gameplay_qN" "$out/gameplay_qN.mp4"` (60 fps).

### Bullet cam (unchanged lead-in, fixed clip B)

`gameplay_b_lead.track` and its capture and mux lines stay as they are. `gameplay_b.track` changes two lines:
- **Orbit:** `orbit   @210600 0 radius 7000 height -1500 rate 20 fov 70`. Radius 7000 is the 4500 mm blast plus 2500. The negative height puts the eye below the victim, so it is seen against the sky, not the ground.
- **Held pose:** `pose    @210690 eye -65910,40802,54709 at -72906,40582,56209 fov 70`. It is the new orbit's eye at 210690: at + (7000 cos 1.8°, 7000 sin 1.8°, −1500) with the merged pose's `at`, the victim centre at 210690.
- **Comment:** the comment block gains one line: "The orbit runs 7 m out and 1.5 m below the target: outside the 4.5 m blast, the victim against the sky."

The clip B capture line is unchanged.

### Edit list (`gameplay_edit.json`), 9670 ms

`output` 1920×1080, 60 fps, crf 18; hard cuts; `audio` true for every clip. Order: shortest to longest kill, then the bullet cam.

| # | file | in_ms | out_ms | length |
|---|---|---|---|---|
| 1 | `gameplay_q3.mp4` | 100 | 1740 | 1640 |
| 2 | `gameplay_q2.mp4` | 100 | 1920 | 1820 |
| 3 | `gameplay_q1.mp4` | 100 | 1910 | 1810 |
| 4 | `gameplay_b_lead.mp4` | 1093 | 2660 | 1567 |
| 5 | `gameplay_b.mp4` | 0 | 1933 | 1933 |
| 6 | `gameplay_b.mp4` | 2100 | 3000 | 900 |

- **Quick clips:** in = 500 ms before the fire; out = 1000 ms after the round's end (600 + flight + 1000 from the capture's start). The kill feed line comes 80 ms after the end.
- **Clips 4–6:** the merged values. The capture windows and tracks that set them are unchanged.

### Fallbacks, decided now

- **A quick clip does not show the disc arriving, or its blast, in the fixed eye.** Use the next valid eye of that pick in `generated/probe/advent02-kills-1/output.txt` (`EYE <pick>` lines, in printed order). Name it in the commit message.
- **Q3 shows no death** (its victim stays in the recorded world to 1396150). Replace Q3 with spare S4:
  - replay `20261202-212413-ubd_drop-client-low.ubreplay`;
  - agent 0 kills agent 1 (the recording player), fire 450310, end 450510, flight 200 ms;
  - eye: the first valid `EYE spare_4_drop_26m` line (12 m, 90°, +6 m): `pose @450410 eye 88040,-34742,12929 at 98079,-28167,6929 fov 60`, after `pov @449710 0`;
  - capture 449710 to 451610;
  - edit in 100, out 1800 (600 + 200 + 1000).

  The total becomes 9730 ms (1700 instead of 1640); say so in the commit message.
- **The orbit eye at 1.5 m below sits inside geometry in any frame.** Use `height 0` and recompute the pose the same way (eye z = at z).

### Stills

From `generated/advent/02/gameplay.mp4` with the README's `still` helper. Frame = round(ms × 60 / 1000) from the clip offsets of the edit list:
- for each quick clip: the fire (clip start + 500 ms), the first fixed-eye frame, and the round's end;
- the lead-in at the fire;
- the first ride frame;
- the hit;
- the section's last frame.

The README lists them with their frame numbers.

### Blast radius

No code:
- 3 new and 1 deleted track, plus `gameplay_b.track`, `gameplay.sh`, `gameplay_edit.json` and the README;
- no BUILD targets, no dependents.

About 30-40 coder turns; most of the time is five captures of 1-3 min each.

### Derived data

- `generated/advent/02/gameplay*.mp4`, the `cap_gameplay_*` directories and the stills are rebuilt.
- `gameplay_a.mp4` and `cap_gameplay_a` become unused (git-ignored; delete them in the script's `rm -rf` line).
- P-REP-34's gameplay sentence changes (orchestrator).

## Acceptance criteria

1. The three quick tracks equal the blocks above. `gameplay_b.track`'s orbit and pose lines equal the Design. The exceptions are fallbacks the commit message names.
2. `python3 tools/clip_edit/edit.py tools/capture/advent/02/gameplay_edit.json /dev/null --dry-run` exits 0 and prints a total of 9670 ms (or the recomputed total a named fallback gives).
3. `gameplay.sh` reads the three replays above from the main checkout's `replays/`, and no longer reads `gameplay_a.track`.
4. The commit message lists the `ffprobe` duration of `gameplay.mp4` (9.67 s ± 1 frame) and every fallback used.
5. The art critic passes the stills. Each quick clip shows:
   - agent 1's first-person disc launcher at the fire;
   - then from the side, the disc arriving at a victim visibly in the air and its blast;
   - then the kill feed line.

   Clip B's orbit frames show no frame with the camera inside the blast, and the victim against the sky.

## Test contract

No code, so no tests. The edit list is checked by `--dry-run`.

## Playtest steps

P-REP-34 stands. Its gameplay sentence becomes "three short disc midair kills, each from the shooter's eyes then from beside the victim with the blast, then a disc lead-in, a steady 90 m disc ride and an orbit from below at the hit that holds on the target as it dies". The orchestrator rewrites it on merge; its "Judge kill A" line goes.

## Sequencing

1. Quick tracks `gameplay_q1/q2/q3.track` and their capture and mux lines in `gameplay.sh`; delete `gameplay_a.track` and its lines.
2. `gameplay_b.track` orbit and pose lines.
3. Run `gameplay.sh` with the new `gameplay_edit.json`; apply fallbacks if the frames ask for them; build `gameplay.mp4`.
4. README (gameplay lines, capture lines, stills with frame numbers) and stills.

## Out of scope / follow-ups

- ISSUE 26-12-06-16: a kill feed without stale or double-struck lines would let the quick clips start later.
- ISSUE 26-12-06-05: a 60 fps clip B.
- Section timing inside the whole video: `PLAN-RUNWAY-advent-videos.md` V2-asm (about 30 s budget; this section takes 9.67 s).

## Open questions

None.

## Ready checklist (planner)

- [x] No API.
- [x] Every number has a source: probe rows (fire, end, hit, eyes, blast radius); window rules recomputed per clip (Q3: 600 + 140 + 1000 = 1740; Q2 1920; Q1 1910; total 5270 + 1567 + 1933 + 900 = 9670); pose recomputed from the merged pose's geometry.
- [x] Every "Current state" claim is cited from files and the probe.
- [x] Premises carry a probe result with passed sanity lines.
- [x] Track times are 10 ms multiples; P-REP-34 exists; issues 26-12-06-05, -16 and -17 exist.
- [x] No dependency edge; blast radius filled in; fits the size limit.
- [x] Acceptance criteria cover every "In" line; open questions are empty.
