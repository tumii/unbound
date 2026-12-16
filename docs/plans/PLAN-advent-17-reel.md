# PLAN-advent-17-reel: video 17, playtest highlights III (footage)

Status: ready
Pair: normal (scripts, camera tracks and an edit list; every key time, rig and window is written below, and the coder checks stills)
Backlog source: none; the developer's brief in a planning session (2026-12-16), as `PLAN-advent-15-reel.md` quotes it.
Concept sources: none (video tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Waits for

`PLAN-advent-reel-asm` for the last step only (the final render).

## Goal

Video 17 is about 36 s of playtest footage between the logo and the ad, from three maps:
- two impaler bursts;
- vorpalkitty at 100 m/s;
- a kill seconds before the killer's own death;
- tumi's 3.66 s flag pass to Busch for the capture;
- Busch's 65.7 m midair mortar.

This plan makes `generated/advent/17/gameplay.mp4` and renders `generated/advent/final/17.mp4`.

## Scope

- In: `tools/capture/advent/17/`:
  - `gameplay.sh`;
  - the track files of the scene table;
  - `gameplay_edit.json`;
  - `README.md`.
- Out:
  - cards, the shenanigans clip, statistics;
  - videos 15 and 16;
  - any change to the game or the tools.

## Current state

- **Sources** (main checkout `replays/`, k_low, decoded completely by HEAD: probe `playtest-stats-1`, BASE `5974e0c`):
  - `R_DROP1` = `20261215-202700-ubd_drop-server-low.replay.ubd`: tumi 1, Busch 2, Katar 3, imot 4;
  - `R_ARX` = `20261215-204411-arx_novena_ta-server-low.replay.ubd`, second match: Katar 5, tumi 6, Busch 7, imot 8, vorpalkitty 9;
  - `R_DC` = `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`: Katar 5, tumi 6, Busch 7, imot 8, vorpalkitty 9, Peero 10.
- **Track grammar, capture, HUD sets, edit keys and the absent-agent rule:** as in `PLAN-advent-15-reel.md` "Current state", repeated here:
  - times are multiples of 10 ms;
  - speed is 5–400 % in steps of 5, and a ramp ends at or before the next speed key;
  - `chase <id>` rides the newest round of `<id>` spawned at or before the key;
  - a rig naming an absent agent falls back to the replay's own first person;
  - `pov` views draw enemies by the viewer side's knowledge, empty at the capture start;
  - captures need a display and the main checkout's `./play`.
- **Scene facts.**
  - Rounds come from probe `playtest-stats-2` (`probes/playtest-stats-2/output.txt`, BASE `4a6f906`, every row used matched within 700 mm).
  - Flag events come from `playtest-stats-1` EVENT lines.
  - vorpalkitty's top speed of 100.5 m/s at 3673100 comes from `playtest-stats-1`'s world scan (AGENT line, 50 ms grid).
  - "last" is the victim's last 10 ms grid time in the world.
  - In R_DC Busch is out of the world by 807120 (`killer_alive_at_t+1500=0`), so no key names him after 806400.

## Design

### Conventions

As `PLAN-advent-15-reel.md` "Conventions", repeated here.

- **Rigs.**
  - `RIDE(a)`: `chase @T a eye 0,-2500,600 at 0,4000,0 fov 70`;
  - `AFTER(a)`: `follow @T a eye 0,-4000,1500 at 0,12000,0 fov 70`;
  - `RUN(a)`: `follow @T a eye 0,-5000,1800 at 0,8000,0 fov 75`.
- **HUD per capture.** First person is captured with `ego`, everything else with `killfeed`. Scenes are split at camera keys, with the same track. Splits lie outside speed ramps.
- **Instant replay.** A `<scene>_replay.track.ubd` starts with `speed @T <p>` and its camera key at T.
- **Edit.** `in_ms` 0; `out_ms` = ffprobe length floored to 10 ms, minus 20; `audio` true. Joins are hard cuts, except a map change, which gets `"xfade_ms": 200, "transition": "black"` on the new scene's first clip.
- **Lengths.** Rec ms × 100 / percent on constant stretches. Ramp factors: 100↔30 1.748, 100↔25 1.900, 100↔40 1.536, 100↔50 1.389. A measured capture is right within ±8 %.
- **Knowledge.** If a `pov` still at the fire shows no victim, that scene's first `pov` key and `--capture-from` move 1000 ms earlier. The README records the change.

### Scenes

Order: s1 to s6. Maps: drop, arx novena, dangerous crossing, arx novena, arx novena, drop. That is three maps, with four map-change joins (s2, s3, s4, s6).

| scene | what | players |
|---|---|---|
| s1 | drop: imot at 35.3 m/s puts two impaler M rounds into tumi from about 40 m | imot |
| s2 | arx novena: vorpalkitty in first person through his 100.5 m/s peak (362 km/h), slowed to half at the peak | vorpalkitty |
| s3 | dangerous crossing: Busch and Katar both at about 32 m/s; Busch's disc kills Katar from 37.5 m, Busch is dead himself about a second later; a short bullet cam | Busch |
| s4 | arx novena: tumi's impaler S pair stops vorpalkitty's 30 m/s run | tumi |
| s5 | arx novena: tumi throws the flag, it hangs 3.66 s (the night's longest pass), and Busch catches it and caps 2.2 s later | tumi, Busch |
| s6 | drop: Busch's mortar shell hits tumi in the air from 65.7 m; bullet cam on the shell and an instant replay | Busch |

**s1**. R_DROP1; imot 4 fires impaler_m rounds at 934220 (end 934540, flight 44810, gap 0) and 934370 (end 934650, flight 39618, gap −73); tumi 1 last 934640. `s1.track.ubd`:
```
pov   @932400 4
speed @933920 30 ramp 200
speed @934950 100 ramp 300
```
- Capture `s1` [932400, 935800] ego: 1520 + 350 + 2767 + 524 + 550 = 5711.

**s2**. R_ARX; vorpalkitty 9. `s2.track.ubd`:
```
pov   @3670600 9
speed @3672700 50 ramp 300
speed @3673500 100 ramp 300
```
- Capture `s2` [3670600, 3674800] ego: 2100 + 417 + 1000 + 417 + 1000 = 4934.
- The HUD's speed bars show the speed. If the still at 3673100 shows vorpalkitty dead or spawn-held, the scene is dropped. The README says so, and the expected length falls by 4934.

**s3**. R_DC; Busch 7 fires 805370, disc_launcher_s (Busch 31.2 m/s, Katar 5 32.8 m/s), end 805620, flight 37466; Katar last 805640. `s3.track.ubd`:
```
pov   @803600 7
speed @805070 30 ramp 200
chase @805390 7 eye 0,-2500,600 at 0,4000,0 fov 70
pov   @805620 7
speed @805620 100 ramp 300
```
- Captures:
  - `s3_pov1` [803600, 805390] ego: 1470 + 350 + 400 = 2220;
  - `s3_ride` [805390, 805620] killfeed: 767;
  - `s3_pov2` [805620, 806400] ego: 524 + 480 = 1004.

**s4**. R_ARX; tumi 6 fires impaler_s at 4065380 (end 4065560, gap −84) and 4065530 (end 4065680, flight 16621); vorpalkitty 9 last 4065690 (29.7 m/s at the first fire). `s4.track.ubd`:
```
pov   @4063600 6
speed @4065080 30 ramp 200
speed @4065980 100 ramp 300
```
- Capture `s4` [4063600, 4066800] ego: 1480 + 350 + 2333 + 524 + 520 = 5207.

**s5**. R_ARX:
- tumi 6 throws the flag at 3606870 (flag_dropped detail 1);
- Busch 7 catches it in the air at 3610530 (flag_taken detail 2, 20278 mm from the throw, at 4.4 m/s);
- Busch captures at 3612690.
- The match summary's longest_pass is tumi's, 3.66 s, receiver Busch.

`s5.track.ubd`:
```
follow @3605400 6 eye 0,-5000,1800 at 0,8000,0 fov 75
speed  @3606570 40 ramp 200
speed  @3607300 100 ramp 300
pov    @3608800 7
speed  @3610130 40 ramp 200
speed  @3610900 100 ramp 300
```
- Captures:
  - `s5_throw` [3605400, 3608800] killfeed: 1170 + 307 + 1325 + 461 + 1200 = 4463;
  - `s5_catch` [3608800, 3613300] ego: 1330 + 307 + 1425 + 461 + 2100 = 5623.

**s6**. R_DROP1; Busch 2 fires 662820, mortar (Busch 8.3 m/s), the shell ends 663540 at tumi 1 (gap 231 mm, flight 65657); tumi last 663540. `s6.track.ubd`:
```
pov    @660600 2
speed  @662520 30 ramp 200
chase  @662840 2 eye 0,-3000,800 at 0,4000,0 fov 70
speed  @662850 100 ramp 200
speed  @663140 25 ramp 200
follow @663530 2 eye 0,-4000,1500 at 0,12000,0 fov 70
speed  @663540 100 ramp 300
```
- The chase eye sits 3 m behind the shell rather than RIDE's 2.5 m, because the mortar's arc tilts the shell's forward axis.
- Captures:
  - `s6_pov` [660600, 662840] ego: 1920 + 350 + 400 = 2670;
  - `s6_tp` [662840, 664700] killfeed: 33 + 350 + 90 + 380 + 760 + 40 + 570 + 860 = 3083.

`s6_replay.track.ubd`:
```
speed @662840 50
chase @662840 2 eye 0,-3000,800 at 0,4000,0 fov 70
```
- Capture `s6_replay` [662840, 663530] killfeed: 1380.
- It plays after `s6_tp`.

### Edit and length

Clip order: s1, s2, s3_pov1, s3_ride, s3_pov2, s4, s5_throw, s5_catch, s6_pov, s6_tp, s6_replay. The fades sit on s2, s3_pov1, s4 and s6_pov.

Expected gameplay length: 5711 + 4934 + 3991 + 5207 + 10086 + 7133 − 4 · 200 = 36262 ms. Accepted range: 33000–39500 (28000–34500 if s2 is dropped).

Final: `assemble.py 17` gives 2000 + gameplay + 4000 − 600 ms.

### Stills

From each capture at the named recording time, written to `generated/advent/17/stills/`:
- `s1` at 934630: the second impaler round at tumi;
- `s2` at 3673100: the speed bars at their peak;
- `s3_ride` at 805600: the disc ahead with Katar in the middle third;
- `s4` at 4065670: the round at vorpalkitty;
- `s5_throw` at 3606900: tumi and the flag leaving his hand;
- `s5_catch` at 3610520: the flag in front of Busch;
- `s5_catch` at 3612690: the capture;
- `s6_tp` at 663500: the shell ahead with tumi in the middle third;
- `s6_replay` at 663200: the shell mid-arc.

### Blast radius

- No code: 11 files under `tools/capture/advent/17/`.
- About 60–90 coder turns.

### Derived data

None.

## Acceptance criteria

- `tools/capture/advent/17/` holds:
  - `gameplay.sh`;
  - `s1`–`s6.track.ubd` and `s6_replay.track.ubd`, with exactly the keys above;
  - `gameplay_edit.json`;
  - `README.md`.
- `gameplay.sh` builds `//src/unbound/app:main`, writes the config with `advent_config`, makes the 11 captures with the HUD sets named, muxes, cuts `generated/advent/17/gameplay.mp4` and writes the stills.
- The README lists:
  - capture lines;
  - measured against expected length per capture;
  - the gameplay length in range;
  - each still with one line on what it shows;
  - any knowledge shift, and whether s2 was kept.
- The edit list has the clip order and the four fades above.
- After `PLAN-advent-reel-asm` is on `main`, `generated/advent/final/17.mp4` measures 2000 + gameplay + 4000 − 600 ms ± 50.

## Test contract

No public functions and no code: nothing for the tester.

## Playtest steps

- P-REP-103 Advent video 17, "highlights III". From the main checkout, with a display: run `tools/capture/advent/17/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 17`; watch `generated/advent/final/17.mp4` at 1080p.
  - Correct:
    - six scenes (five if s2 was dropped, as the README says) on three maps;
    - in s5 the flag is visible in the air from Busch's first person before the catch, and the capture follows within about 2 s at normal speed;
    - the mortar ride ends on tumi without the camera jumping to another player.
  - Wrong: a cut lands on an unrelated first-person view; the flag is never on screen in s5; the slowed stretches drag past the hit.

Supersedes nothing.

## Sequencing

1. Tracks and the README scene section.
2. `gameplay.sh`, `gameplay_edit.json`; run, measure, view stills; adjust only the knowledge shift and the s2 decision.
3. README lengths and stills.
4. After `PLAN-advent-reel-asm`: render the final.

Parallel with the 15 and 16 plans.

## Open questions

None.

## Out of scope / follow-ups

- Cards and the shenanigans clip (later plan).
