# PLAN-advent-16-reel: video 16, playtest highlights II (footage)

Status: ready
Pair: normal (scripts, camera tracks and an edit list; every key time, rig and window is written below, and the coder checks stills)
Backlog source: none. The developer's brief in a planning session (2026-12-16), as `PLAN-advent-15-reel.md` quotes it, and for this video: "16.4: add a sped up version how [imot] builds up that height with the bounces".
Concept sources: none (video tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Waits for

`PLAN-advent-reel-asm` for the last step only (the final render).

## Goal

Video 16 is about 54 s of playtest footage between the logo and the ad, from three maps. It has:
- a flag carrier's double midair around his own capture;
- imot's sped-up climb with three rubber grenade bounces to z 658 m, and Peero's 368 m hit on him on the way down;
- imot's 82 m disc.

The developer's cards and a shenanigans clip come later, as reel items. This plan makes `generated/advent/16/gameplay.mp4` and renders `generated/advent/final/16.mp4`.

## Scope

- In: `tools/capture/advent/16/`:
  - `gameplay.sh`;
  - the track files of the scene table;
  - `gameplay_edit.json`;
  - `README.md`.
- Out:
  - cards, the shenanigans clip, statistics;
  - videos 15 and 17;
  - any change to the game or the tools.

## Current state

- **Sources** (main checkout `replays/`, k_low, decoded completely by HEAD: probe `playtest-stats-1`, BASE `5974e0c`):
  - `R_DROP1` = `20261215-202700-ubd_drop-server-low.replay.ubd`: tumi 1, Busch 2, Katar 3, imot 4;
  - `R_ARX` = `20261215-204411-arx_novena_ta-server-low.replay.ubd`, second match: Katar 5, tumi 6, Busch 7, imot 8, vorpalkitty 9;
  - `R_DC` = `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`: Katar 5, tumi 6, Busch 7, imot 8, vorpalkitty 9, Peero 10.
- **Track grammar, capture, HUD sets, edit keys and the absent-agent rule:** as in `PLAN-advent-15-reel.md` "Current state" (`src/unbound/shell/camera_track.hpp`, `02/gameplay.sh`, `config.sh`, `tools/clip_edit/edit.py`), repeated here:
  - times are multiples of 10 ms;
  - speed is 5–400 % in steps of 5, and a ramp ends at or before the next speed key;
  - `chase <id>` rides the newest round of `<id>` spawned at or before the key;
  - a rig naming an absent agent falls back to the replay's own first person;
  - `pov` views draw enemies by the viewer side's knowledge, empty at the capture start;
  - captures need a display and the main checkout's `./play`.
- **Scene facts.**
  - Rounds come from probe `playtest-stats-2` (`probes/playtest-stats-2/output.txt`, BASE `4a6f906`; every row used here matched its round within 700 mm).
  - imot's climb comes from probe `playtest-stats-3` (c) (`probes/playtest-stats-3/output.txt`, BASE `1cba56b`, its sanity lines matched).
  - Flag events come from `playtest-stats-1` EVENT lines.
  - "last" is the victim's last 10 ms grid time in the world.
  - The Peero row is a hit, not a kill: imot stays in the world.

## Design

### Conventions

As `PLAN-advent-15-reel.md` "Conventions", repeated here.

- **Rigs.**
  - `RIDE(a)`: `chase @T a eye 0,-2500,600 at 0,4000,0 fov 70`;
  - `AFTER(a)`: `follow @T a eye 0,-4000,1500 at 0,12000,0 fov 70`.
- **HUD per capture.** First person is captured with `ego`, everything else with `killfeed`. A scene is split into consecutive captures at camera keys, with the same track. Splits lie outside speed ramps.
- **Instant replay.** A `<scene>_replay.track.ubd` starts with `speed @T <p>` and its camera key at T.
- **Edit.** `in_ms` 0; `out_ms` = ffprobe length floored to 10 ms, minus 20; `audio` true. Joins are hard cuts, except a map change, which gets `"xfade_ms": 200, "transition": "black"` on the new scene's first clip.
- **Lengths.** Rec ms × 100 / percent on constant stretches. Ramp factors: 100↔30 1.748, 100↔25 1.900, 100↔40 1.536, 100↔50 1.389, 40→400 0.761, 400↔100 0.475. A measured capture is right within ±8 %.
- **Knowledge.** If a `pov` still at the fire shows no victim, that scene's first `pov` key and `--capture-from` move 1000 ms earlier. The README records the change.

### Scenes

Order: s1 to s5. Maps: drop, arx novena, dangerous crossing, dangerous crossing, drop. That is three maps, with three map-change joins (s2, s3, s5).

| scene | what | players |
|---|---|---|
| s1 | drop: tumi at 35.6 m/s chips Busch with two pistol rounds from 64 m, then discs him at 48.2 m/s relative speed | tumi |
| s2 | arx novena: imot's shuriken launcher kills Busch twice, 10 s apart; the gap is fast-forwarded at 400 % | imot |
| s3 | dangerous crossing: Katar, carrying the flag, midairs Busch, caps 1.6 s later, then midairs imot | Katar |
| s4 | dangerous crossing: imot climbs straight up with three rubber grenade bounces (orbit, 400 % between the bounces), then Peero, standing, hits him with a disc from 368.4 m after 2.65 s of flight; bullet cam all the way | imot, Peero |
| s5 | drop: imot at 33.5 m/s discs tumi from 82.2 m; bullet cam and an instant replay | imot |

**s1**. R_DROP1; tumi 1:
- pistol rounds at 491660 and 491730 (ends 491730 and 491810);
- disc_launcher_s at 492600, end 492760, flight 28260; Busch 2 last 492790.

`s1.track.ubd`:
```
pov   @490400 1
speed @491460 50 ramp 200
speed @491900 100 ramp 200
speed @492300 30 ramp 200
speed @493060 100 ramp 300
```
- Capture `s1` [490400, 493900] ego: 1060 + 278 + 480 + 278 + 200 + 350 + 1867 + 524 + 540 = 5577.

**s2**. R_ARX; imot 8 against Busch 7:
- shuriken_launcher_m hit at 2774120→2774470;
- kill round 2775660→2775930; Busch last 2775940;
- hits at 2784600→2784910 and 2785360→2785660;
- kill round 2786080→2786310; Busch last 2786340.

`s2.track.ubd`:
```
pov   @2773600 8
speed @2775400 40 ramp 200
speed @2776100 400 ramp 300
speed @2784000 100 ramp 300
speed @2785900 40 ramp 200
speed @2786500 100 ramp 300
```
- Capture `s2` [2773600, 2787100] ego: 1800 + 307 + 1250 + 228 + 1900 + 143 + 1600 + 307 + 1000 + 461 + 300 = 9296.

**s3**. R_DC; Katar 5:
- took the flag from the stand at 297150;
- disc_launcher_s 318920→318980 kills Busch 7 (last 318990);
- captures at 320610;
- disc_launcher_s 324040→324100 kills imot 8 (last 324090).

`s3.track.ubd`:
```
pov   @317200 5
speed @318620 30 ramp 200
speed @319200 100 ramp 300
speed @323740 30 ramp 200
speed @324400 100 ramp 300
```
- Capture `s3` [317200, 325000] ego: 1420 + 350 + 1267 + 524 + 4240 + 350 + 1533 + 524 + 300 = 10508.

**s4, the climb**. R_DC; imot 8 stands at x −109.0 m, y −93.1 m, and his x and y do not change before 176000. Every kick is purely vertical:

| rubber grenade fired | kick | dv | z at the kick | apex after it |
|---|---|---|---|---|
| 130030 | 131300 | 74.6 m/s | 100.0 m (grounded) | about 226 m at 138000 |
| 141080 | 141950 | 130.7 m/s | 100.6 m | about 453 m at 152000 |
| 157950 | 158750 | 180.4 m/s | 101.8 m | about 658 m at 172000 |

`s4_climb.track.ubd`:
```
orbit @129700 8 radius 12000 height 4000 rate 10 fov 75
speed @131600 400 ramp 300
speed @140480 100 ramp 300
speed @142250 400 ramp 300
speed @157350 100 ramp 300
speed @159050 400 ramp 300
```
- Each bounce (from 300 ms before its grenade to 300 ms after its kick) plays at 100 %. The climbs and falls between them play at 400 %.
- Capture `s4_climb` [129700, 171000] killfeed: 1900 + 143 + 2145 + 143 + 1470 + 143 + 3700 + 143 + 1400 + 143 + 2913 = 14243.
- It ends near the last apex. The next clip, Peero's first person, starts 800 ms later.

**s4, the hit**. R_DC; Peero 10 fires 173400, disc_launcher_s (Peero at 0.0 m/s); the round ends 176050 at imot 8 (gap 136 mm, flight 368408); imot stays in the world. `s4.track.ubd`:
```
pov   @171800 10
speed @173100 30 ramp 200
chase @173420 10 eye 0,-2500,600 at 0,4000,0 fov 70
speed @173450 100 ramp 200
speed @175650 25 ramp 200
orbit @176040 8 radius 7000 height 1500 rate 40 fov 70
speed @176500 100 ramp 300
```
- Captures:
  - `s4_pov` [171800, 173420] ego: 1300 + 350 + 400 = 2050;
  - `s4_tp` [173420, 177300] killfeed: 100 + 350 + 2000 + 380 + 760 + 1840 + 570 + 500 = 6500.

**s5**. R_DROP1; imot 4 fires 353270, disc_launcher_m, end 353950, flight 82243; tumi 1 last 353940. `s5.track.ubd`:
```
pov    @351000 4
speed  @352970 30 ramp 200
chase  @353290 4 eye 0,-2500,600 at 0,4000,0 fov 70
speed  @353300 100 ramp 200
speed  @353600 25 ramp 200
follow @353940 4 eye 0,-4000,1500 at 0,12000,0 fov 70
speed  @353950 100 ramp 300
```
- Captures:
  - `s5_pov` [351000, 353290] ego: 1970 + 350 + 400 = 2720;
  - `s5_tp` [353290, 355000] killfeed: 33 + 350 + 100 + 380 + 560 + 40 + 570 + 750 = 2783.

`s5_replay.track.ubd`:
```
speed @353290 50
chase @353290 4 eye 0,-2500,600 at 0,4000,0 fov 70
```
- Capture `s5_replay` [353290, 353940] killfeed: 1300.
- It plays after `s5_tp`.

### Edit and length

Clip order: s1, s2, s3, s4_climb, s4_pov, s4_tp, s5_pov, s5_tp, s5_replay. The fades sit on s2, s3 and s5_pov.

Expected gameplay length: 5577 + 9296 + 10508 + 14243 + 8550 + 6803 − 3 · 200 = 54377 ms. Accepted range: 50000–58500.

Final: `assemble.py 16` gives 2000 + gameplay + 4000 − 600 ms.

### Stills

From each capture at the named recording time, written to `generated/advent/16/stills/`:
- `s1` at 492750: the disc at Busch;
- `s2` at 2775920: the round at Busch;
- `s2` at 2780000: inside the 400 % stretch, any frame;
- `s3` at 318970: the disc at Busch;
- `s3` at 320610: the capture, the flag at the stand;
- `s3` at 324090: the disc at imot;
- `s4_climb` at 131300, 141950 and 158750: imot on each bounce, the grenade's patch below him;
- `s4_climb` at 152000: imot at the second apex, the ground far below;
- `s4_tp` at 174700: the disc mid-flight, terrain below;
- `s4_tp` at 176100: imot in the orbit's frame;
- `s5_tp` at 353930: the disc ahead with tumi in the middle third;
- `s5_replay` at 353600: the disc mid-flight.

### Blast radius

- No code: 11 files under `tools/capture/advent/16/`.
- About 60–90 coder turns.

### Derived data

None.

## Acceptance criteria

- `tools/capture/advent/16/` holds:
  - `gameplay.sh`;
  - `s1`–`s3.track.ubd`, `s4_climb.track.ubd`, `s4.track.ubd`, `s5.track.ubd` and `s5_replay.track.ubd`, with exactly the keys above;
  - `gameplay_edit.json`;
  - `README.md`.
- `gameplay.sh` builds `//src/unbound/app:main`, writes the config with `advent_config`, makes the 9 captures with the HUD sets named, muxes, cuts `generated/advent/16/gameplay.mp4` and writes the stills.
- The README lists:
  - capture lines;
  - measured against expected length per capture;
  - the gameplay length (50000–58500);
  - each still with one line on what it shows;
  - any knowledge shift.
- The edit list has the clip order and the three fades above.
- After `PLAN-advent-reel-asm` is on `main`, `generated/advent/final/16.mp4` measures 2000 + gameplay + 4000 − 600 ms ± 50.

## Test contract

No public functions and no code: nothing for the tester.

## Playtest steps

- P-REP-102 Advent video 16, "highlights II". From the main checkout, with a display: run `tools/capture/advent/16/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 16`; watch `generated/advent/final/16.mp4` at 1080p.
  - Correct:
    - five scenes on three maps;
    - s2's fast-forward reads as one quick jump between two kills, not as a glitch;
    - in s3 the flag carrier's capture plays at normal speed between two slowed midairs;
    - imot's three bounces play at normal speed and the climbs between them fast, each bounce reaching higher;
    - s4's bullet ride shows the disc crossing the map for about 2 s before it slows at imot;
    - s5's instant replay follows at once.
  - Wrong: a cut lands on an unrelated first-person view; a victim is invisible at the fire; s2's 400 % stretch drags longer than about 2 s.

Supersedes nothing.

## Sequencing

1. Tracks and the README scene section.
2. `gameplay.sh`, `gameplay_edit.json`; run, measure, view stills; adjust only the knowledge shift.
3. README lengths and stills.
4. After `PLAN-advent-reel-asm`: render the final.

Parallel with the 15 and 17 plans.

## Open questions

None.

## Out of scope / follow-ups

- Cards and the shenanigans clip (later plan).
