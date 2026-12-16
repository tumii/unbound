# PLAN-advent-15-reel: video 15, playtest highlights I (footage and shenanigans)

Status: ready
Pair: normal (scripts, camera tracks and an edit list; every key time, rig and window is written below, and the coder checks stills)
Backlog source: none. The developer's brief in a planning session (2026-12-16):
- three advent videos of the 2026-12-15 playtest highlights, each about a minute, each showing at least three maps;
- the same players' highlights not all in one video;
- primarily first-person views, with slow-downs and speed-ups at the right moments, and "a bullet cam here, a third person there";
- for this video:
  - "add a quick cut of vorpal getting midaired by tumi multiple times on his approach before his successful fast grab";
  - "use the imot tumi grapple where they speed with the lances out before the grapple is caught by a pillar as ... and shenanigans segment";
  - "The title card after the intro is just a text card: 'thanks for the playtest, guys!'".
Concept sources: none (video tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Waits for

`PLAN-advent-reel-asm` for the last step only (the final render: the reel kind, the message and title items, and the "!" glyph). Steps 1–3 do not wait.

## Goal

Video 15 is the first complete highlights video, about 62 s long:
1. logo;
2. the card "thanks for the playtest, guys!";
3. about 43 s of playtest footage from four maps and six players;
4. the card "... and shenanigans";
5. imot and tumi's grapple sprint into a pillar, about 10 s;
6. the ad.

This plan makes `generated/advent/15/gameplay.mp4` and `generated/advent/15/shenanigans.mp4`. Then it renders `generated/advent/final/15.mp4` with the reel entry that `PLAN-advent-reel-asm` commits.

## Scope

- In: `tools/capture/advent/15/`:
  - `gameplay.sh` and `shenanigans.sh`;
  - the track files of the scene table;
  - `gameplay_edit.json`;
  - `README.md`: scenes, capture lines, measured lengths, stills viewed.
- Out:
  - trivia cards and statistics;
  - videos 16 and 17;
  - any change to the game, `assemble.py`, `series.json`, `clip_edit` or `mux.py`.

## Current state

- **Sources.** The 2026-12-15 server recordings are in the main checkout's `replays/`. They are git-ignored and read by absolute path, as `tools/capture/advent/02/gameplay.sh` does via `git rev-parse --git-common-dir`.
  - `R_RABBIT` = `20261215-192925-ubd_rabbit_hole-server-low.replay.ubd`: agents tumi 1, Busch 2, Katar 3, imot 4;
  - `R_DROP2` = `20261215-215501-ubd_drop-server-low.replay.ubd`: Katar 5, tumi 6, Busch 7, imot 8, vorpalkitty 9, Peero 10;
  - `R_ARX` = `20261215-204411-arx_novena_ta-server-low.replay.ubd`: this plan uses only its second match, Katar 5, tumi 6, Busch 7, imot 8, vorpalkitty 9;
  - `R_DC` = `20261215-220625-dangerous_crossing_t1-server-low.replay.ubd`: as R_DROP2.

  All are k_low, a world every 50 ms. HEAD decodes every record (probe `playtest-stats-1`, BASE `5974e0c`: SAMPLES equals the world record count in every file, BAD_WORLDS 0).
- **Track grammar** (`src/unbound/shell/camera_track.hpp`, read for this plan). Keys `pose`, `follow`, `orbit`, `look_at`, `pov`, `chase` and `speed`:
  - times are multiples of 10 ms;
  - `speed @<ms> <percent> [ramp <ms>]` takes a percent from 5 to 400 in steps of 5, and a ramp must end at or before the next speed key;
  - `chase <id>` rides the newest round of `<id>` spawned at or before the key's time;
  - a rig whose agent is absent from the world gives no shot, and the frame falls back to the replay's own first person. So no key may name an agent after it leaves the world;
  - a `pov <id>` view draws enemies by that agent's side's knowledge, gathered from empty at the capture's start.
- **Capture** (`docs/status/network.md`, `02/gameplay.sh`):
  - The command is `./play --config-dir C --replay R --capture DIR --capture-from A --capture-to B --capture-track T --capture-hud <set>`.
  - It needs a display, and `./play` is the main checkout's untracked symlink.
  - `tools/capture/mux.py DIR OUT.mp4` makes the mp4 (60 fps).
  - `tools/capture/advent/config.sh` `advent_config` writes the HUD sets `ego` (the followed player's HUD with the kill feed) and `killfeed` (the event log only). `--capture-hud no` draws no HUD, as `SHENANIGANS.md`'s clips do.
- **Edit** (`tools/clip_edit/edit.py`): clip keys `file`, `in_ms`, `out_ms`, `audio`, `xfade_ms`, `transition`.
- **Scene facts.** Times are recording ms of the named file.
  - Fire, round end, weapon and the victim's last presence come from probe `playtest-stats-2` (`probes/playtest-stats-2/output.txt`, BASE `4a6f906`). That probe matched the round at the victim (gap ≤ 700 mm).
  - The montage rows and the grapple come from probe `playtest-stats-3` (`probes/playtest-stats-3/output.txt`, BASE `1cba56b`, all three sanity lines matched).
  - Flag events come from `playtest-stats-1`'s EVENT lines.
  - "last" is the last 10 ms grid time the victim's body is in the world. Every victim is gone 10–20 ms after its round's end, and back (respawned elsewhere) 50–210 ms later.

## Design

### Conventions (all three reel plans)

- **Rigs.** Copy the text exactly.
  - `RIDE(a)`: `chase @T a eye 0,-2500,600 at 0,4000,0 fov 70`, the bullet cam of `02/gameplay_b.track.ubd`.
  - `AFTER(a)`: `follow @T a eye 0,-4000,1500 at 0,12000,0 fov 70`, behind and above the shooter, looking down range.
  - `RUN(a)`: `follow @T a eye 0,-5000,1800 at 0,8000,0 fov 75`, the flag runner from behind.
  - `pov @T a`: first person.
- **HUD per capture.** First-person stretches are captured with `--capture-hud ego`, everything else with `--capture-hud killfeed`. A scene that changes between them is split into consecutive captures at the camera key's time, with the same track file. Every split time below lies outside a speed ramp.
- **Instant replay.** A `<scene>_replay.track.ubd` starts with `speed @T <p>` and its camera key at the same T. It is captured with `killfeed`.
- **Edit.** Every clip has `out_ms` = its ffprobe length floored to 10 ms, minus 20, and `audio` true. `in_ms` is 0, except for the montage clips (1000, see s4). Joins:
  - within a scene, and between consecutive scenes on the same map: hard cuts;
  - on a change of map: `"xfade_ms": 200, "transition": "black"` on the first clip of the new scene.
- **Expected lengths** are video ms at 60 fps. Constant stretches are rec ms × 100 / percent. A smoothstep ramp between two speeds costs rec ms × the factor below (Simpson over 1/speed):

  | ramp | factor |
  |---|---|
  | 100↔30 | 1.748 |
  | 100↔25 | 1.900 |
  | 100↔40 | 1.536 |
  | 40→25 | 3.135 |
  | 100↔50 | 1.389 |
  | 50↔300 | 0.770 |
  | 100↔400 | 0.475 |

  A measured capture within ±8 % of its row is right. Beyond that, the coder checks the track against the table before anything else.
- **Knowledge.** If a `pov` still at the fire shows no victim (the shooter's side does not know it yet), that scene's first `pov` key and `--capture-from` move 1000 ms earlier. For a montage clip, its `in_ms` grows by 1000 as well, so the shown part stays the same. The README records the change; a scene's length grows by 1000, a montage clip's does not.

### Scenes

Order of play: s1 to s6. Maps: rabbit hole, drop, arx novena, dangerous crossing, arx novena, rabbit hole. That is four maps, with five map-change joins.

| scene | what | players |
|---|---|---|
| s1 | rabbit hole: imot's disc meets tumi head-on, 28.0 m at 48.7 m/s relative speed | imot |
| s2 | drop: Katar at 33.6 m/s discs vorpalkitty out of the air from 40.3 m | Katar |
| s3 | arx novena: Busch, standing, hits Katar's 22.6 m/s flight from 50.8 m; bullet cam | Busch |
| s4 | dangerous crossing: three quick cuts of tumi midairing vorpalkitty on his runs in, then vorpalkitty grabs at 47.0 m/s (flag_taken value 46983) and caps 12.7 s later | tumi, vorpalkitty |
| s5 | arx novena: imot's shuriken kills tumi, and tumi's impaler round, already in the air, kills imot 170 ms later; then an instant replay | imot, tumi |
| s6 | rabbit hole: tumi's 131.6 m midair disc on Busch (0.85 s flight), the longest kill of the night; bullet cam and an instant replay | tumi |

**s1**. R_RABBIT; imot 4 fires 3259900, disc_launcher_s, round end 3260070, flight 28004 mm; tumi 1 last 3260090. Track `s1.track.ubd`:
```
pov   @3257600 4
speed @3259600 30 ramp 200
speed @3260370 100 ramp 300
```
- Capture `s1` [3257600, 3261200] ego. Expected 2000 + 350 + 1900 + 524 + 530 = 5304.

**s2**. R_DROP2; Katar 5 fires 56410, disc_launcher_s, end 56780, flight 40322; vorpalkitty 9 last 56790. `s2.track.ubd`:
```
pov   @54400 5
speed @56110 30 ramp 200
speed @57080 100 ramp 300
```
- Capture `s2` [54400, 57980] ego. Expected 1710 + 350 + 2567 + 524 + 600 = 5751.

**s3**. R_ARX; Busch 7 fires 2545490, disc_launcher_s, end 2545850, flight 50829; Katar 5 last 2545840. `s3.track.ubd`:
```
pov    @2543600 7
speed  @2545190 40 ramp 200
chase  @2545510 7 eye 0,-2500,600 at 0,4000,0 fov 70
speed  @2545550 25 ramp 200
follow @2545840 7 eye 0,-4000,1500 at 0,12000,0 fov 70
speed  @2545850 100 ramp 300
```
- Captures:
  - `s3_pov` [2543600, 2545510] ego: 1590 + 307 + 300 = 2197;
  - `s3_tp` [2545510, 2546900] killfeed: 100 + 627 + 400 + 570 + 750 = 2447.

**s4**. R_DC. Three montage clips, then the grab.

Montage: tumi 6's disc_launcher_s midairs on vorpalkitty 9 (`playtest-stats-3` (a); every row's round matched within 435 mm). The first two are hits, the third a kill.

| clip | fire | end | flight | tumi / vorpalkitty speed | track `s4_m<k>.track.ubd` | capture (ego) | shown |
|---|---|---|---|---|---|---|---|
| m1 | 151790 | 151890 | 17890 | 28.2 / 18.3 m/s | `pov @149590 6` | [149590, 152300] | 150590–152300 |
| m2 | 201920 | 202080 | 24448 | 7.7 / 32.9 m/s | `pov @199720 6` | [199720, 202500] | 200720–202500 |
| m3 | 284890 | 285000 | 16304 | 2.1 / 8.1 m/s | `pov @282690 6` | [282690, 285400] | 283690–285400 |

- Each track holds that one key and plays at 100 %, so these are quick cuts, not slow motion.
- Each capture starts 1000 ms before the part shown, so tumi's side has seen vorpalkitty by the fire. The edit drops those 1000 ms with `"in_ms": 1000`.
- The shown part runs from 1200 ms before the fire to 400 ms after the end (m3: vorpalkitty last 284990, so the cut runs 400 ms past the kill).
- Expected capture lengths: 2710, 2780 and 2710. Clips: 1690, 1760 and 1690 ms (capture − 1000 − 20).

The grab: vorpalkitty 9 takes the flag from the stand at 598430 and captures at 611130. `s4.track.ubd`:
```
follow @596900 9 eye 0,-5000,1800 at 0,8000,0 fov 75
speed  @597900 50 ramp 200
speed  @598700 300 ramp 300
pov    @599000 9
speed  @610300 50 ramp 300
follow @610800 9 eye 0,-5000,1800 at 0,8000,0 fov 75
speed  @611500 100 ramp 200
```
- Captures:
  - `s4_grab` [596900, 599000] killfeed: 1000 + 278 + 1200 + 231 = 2709;
  - `s4_pov` [599000, 610800] ego: 3767 + 231 + 400 = 4398;
  - `s4_cap` [610800, 612000] killfeed: 1400 + 278 + 300 = 1978.

**s5**. R_ARX.
- imot 8 fires a shuriken_launcher_m at 2875610, which kills tumi 6 at 2875800 (kill feed). Its round ends at 2875800, 1.9 m from tumi.
- tumi's impaler_s round, fired 2875700, ends at 2875970 at imot (gap 248 mm). imot last 2875990.

`s5.track.ubd`:
```
pov   @2873500 8
speed @2875100 25 ramp 200
```
- Capture `s5` [2873500, 2875980] ego: 1600 + 380 + 2720 = 4700. It ends 10 ms before imot leaves the world, so the cut lands on imot's death.

`s5_replay.track.ubd`:
```
speed @2875400 25
orbit @2875400 8 radius 8000 height 2000 rate 60 phase P fov 70
```
- Capture `s5_replay` [2875400, 2875980] killfeed: 2320.
- P is whichever of 0, 90, 180 and 270 has a still at recording 2875900 showing tumi's impaler round in the frame. The README records P.

**s6**. R_RABBIT; tumi 1 fires 2401370, disc_launcher_s, end 2402220, flight 131646; Busch 2 last 2402240. `s6.track.ubd`:
```
pov    @2399000 1
speed  @2401070 30 ramp 200
chase  @2401390 1 eye 0,-2500,600 at 0,4000,0 fov 70
speed  @2401400 100 ramp 200
speed  @2401900 25 ramp 200
follow @2402220 1 eye 0,-4000,1500 at 0,12000,0 fov 70
speed  @2402220 100 ramp 300
```
- Captures:
  - `s6_pov` [2399000, 2401390] ego: 2070 + 350 + 400 = 2820;
  - `s6_tp` [2401390, 2403400] killfeed: 33 + 350 + 300 + 380 + 480 + 570 + 880 = 2993.

`s6_replay.track.ubd`:
```
speed @2401390 50
chase @2401390 1 eye 0,-2500,600 at 0,4000,0 fov 70
```
- Capture `s6_replay` [2401390, 2402210] killfeed: 1640.
- In the edit it plays after `s6_tp`.

### Shenanigans

R_DROP2, imot 8 and tumi 6 (`playtest-stats-3` (d)):
- imot's grapple attaches to tumi at 243400 (pivot count 0);
- imot's speed lance is out from 246400, tumi's from 255500 on (both before that in shorter stretches);
- at 264550 the rope wraps a pillar (pivot count 1, imot at 35.1 m/s, tumi jerked to 6.4 m/s);
- the rope lets go by 265650.

Neither leaves the world in 238000–268000.

`shenanigans.track.ubd`:
```
follow @242800 8 eye 0,-6000,2500 at 0,12000,0 fov 75
speed  @243800 400 ramp 300
speed  @263300 100 ramp 300
speed  @264200 40 ramp 200
speed  @265200 100 ramp 300
```
- The camera sits behind and above imot, with tumi ahead on the rope. The attach plays at 100 %, the 19 s sprint at 400 %, and the pillar catch at 40 %.
- Capture `shenanigans` [242800, 266400] with `--capture-hud no`, as `SHENANIGANS.md`'s clips: 1000 + 143 + 4800 + 143 + 600 + 307 + 2000 + 461 + 900 = 10354.
- `shenanigans.sh` captures and muxes it to `generated/advent/15/shenanigans.mp4`, with no edit list.
- It writes its stills with the same helper as `gameplay.sh`.

### Edit and length

Clip order of `gameplay_edit.json`: s1, s2, s3_pov, s3_tp, m1, m2, m3, s4_grab, s4_pov, s4_cap, s5, s5_replay, s6_pov, s6_tp, s6_replay.

The map-change fades sit on s2, s3_pov, m1, s5 and s6_pov.

Expected gameplay length: 5304 + 5751 + 4644 + 5140 + 9085 + 7020 + 7453 − 5 · 200 = 43397 ms. Accepted range: 40000–47000.

Final: `python3 tools/capture/advent/assemble.py 15` runs the reel `[thanks card 2500, gameplay, "... and shenanigans" 1500, shenanigans]`. It gives 2000 + 2500 + gameplay + 1500 + shenanigans + 4000 − 5 · 300 = gameplay + shenanigans + 8500 ms, about 62250.

### Stills

One still per scene, from its capture's frame at the named recording time; the frame index comes from the measured video time. Each shows:
- `s1` at 3260060: the disc just in front of tumi, centre third;
- `s2` at 56770: the disc at vorpalkitty;
- `s3_tp` at 2545800: the disc ahead of the camera with Katar in the middle third;
- `m1` at 151880, `m2` at 202070, `m3` at 284990: the disc at vorpalkitty in tumi's view;
- `s4_grab` at 598430: vorpalkitty on the stand with the flag;
- `s5` at 2875960: tumi's round in imot's view;
- `s5_replay` at 2875900: imot and the incoming round;
- `s6_tp` at 2402200: the disc ahead with Busch in the middle third;
- `s6_replay` at 2401800: the disc mid-flight;
- `shenanigans` at 255600: both lances out, tumi ahead on the rope;
- `shenanigans` at 264600: the rope bent round the pillar.

The scripts write them to `generated/advent/15/stills/` with the `still()` helper of `SHENANIGANS.md`.

### Blast radius

- No Bazel target, header or code changes: 17 files under `tools/capture/advent/15/`:
  - two scripts;
  - 12 tracks;
  - the edit list;
  - the README.
- About 70–100 coder turns, mostly captures and stills.

### Derived data

None.

## Acceptance criteria

- `tools/capture/advent/15/` holds:
  - `gameplay.sh` and `shenanigans.sh`;
  - `s1`–`s6.track.ubd`, `s4_m1`–`s4_m3.track.ubd`, `s5_replay.track.ubd`, `s6_replay.track.ubd` and `shenanigans.track.ubd`, each with exactly the keys above (s5_replay's phase filled in);
  - `gameplay_edit.json`;
  - `README.md`.
- `gameplay.sh`:
  - builds `//src/unbound/app:main`;
  - writes the config with `advent_config`;
  - makes the 15 captures of the table with the HUD sets named, and muxes them;
  - cuts `generated/advent/15/gameplay.mp4`;
  - writes the stills.
- `shenanigans.sh` makes `generated/advent/15/shenanigans.mp4` and its two stills.
- The README lists:
  - every capture line;
  - each capture's measured length next to its expected one;
  - the gameplay length (40000–47000);
  - the stills, each with one line on what it shows;
  - P and any knowledge shift.
- The edit list has the clip order, the montage `in_ms` and the five fades above, and nothing else is cross-faded.
- After `PLAN-advent-reel-asm` is on `main`, `generated/advent/final/15.mp4` of the main checkout measures gameplay + shenanigans + 8500 ms ± 50, with both measured by ffprobe.

## Test contract

No public functions and no code: nothing for the tester. The stills are the reviewer's evidence and the art critic's batch.

## Playtest steps

- P-REP-101 Advent video 15, "highlights I". From the main checkout, with a display: run `tools/capture/advent/15/gameplay.sh` and `tools/capture/advent/15/shenanigans.sh`, then `python3 tools/capture/advent/assemble.py 15`. Watch `generated/advent/final/15.mp4` at 1080p.
  - Correct:
    - the card "thanks for the playtest, guys!" follows the logo, the "!" sits on the baseline like the other letters;
    - six scenes on four maps;
    - each kill's slow motion starts before the shot and is back to normal speed within half a second after the hit;
    - the three tumi cuts read as one quick sequence before vorpalkitty's grab;
    - the two bullet rides keep the round near the frame centre;
    - the instant replays follow their scene at once;
    - in the shenanigans clip the sprint is fast and the pillar catch plays slowed;
    - nothing stutters at a speed change.
  - Wrong:
    - a cut lands on a first-person view of an unrelated player (a key named an absent agent);
    - the victim is invisible at the fire;
    - a slow-motion stretch drags on after the hit.

Supersedes nothing.

## Sequencing

1. The track files and the `README.md` scene section.
2. `gameplay.sh`, `shenanigans.sh` and `gameplay_edit.json`. Run, measure and view the stills; adjust only P and the knowledge shift.
3. README lengths and stills.
4. After `PLAN-advent-reel-asm`: render the final.

Runs in parallel with the 16 and 17 plans (disjoint directories).

## Open questions

None.

## Out of scope / follow-ups

- Trivia cards (the developer places them later; each is one reel item).
- The forced flag drop on arx novena (`playtest-stats-3` (b)): tumi's impact impulse grenade knocks the flag off Katar at 1693780 (R_ARX, the round's end 1.9 m from him, Katar alive after). It is a candidate for a later card or video.
- Voice (VGS) calls are not recorded in any replay ("never fed to the record feed", `server/game_host.hpp`), so no voice exchange can be cut into these videos. Recording them is a backlog item for the developer.
