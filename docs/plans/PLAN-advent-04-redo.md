# PLAN-advent-04-redo: video 04 spotting HUD and aim, a slower first-person rail kill, the rubber catapult shots

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-advent-videos-2-4.md, "video 04" (spotting, rail, shenanigans)
Concept sources: none (capture scripts and camera tracks only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 5 of the advent 02–04 redo (see `PLAN-advent-ad-card.md` for the list). **Waits for `PLAN-advent-02-redo.md`**, which adds `tools/capture/advent/config.sh` and the `ego` and `spot` HUD sets this plan uses, **and for `PLAN-replay-follow-hud-debris.md`**, without which a replay POV draws no minimap and no compass (probe `advent-redo-3`: the gate saw `slice_view=1`).

## Goal

Video 4 ("spot an enemy", "rail a friend", "... and shenanigans") gets the developer's fixes:
- **Spotting:** the heavy's first-person shots show a HUD with the minimap ping. The heavy first looks down the valley, then turns onto the light's marker after the ping.
- **Rail:** the kill stays in the shooter's first person and is slowed further, so the hit reads.
- **Shenanigans:** after today's ground shot of the high bounce come two new shots. The first is imot's first person through a rubber-grenade throw that catapults him forward. The second is a ground eye on that catapult.

## Scope

- In:
  - `tools/capture/advent/04/feature.sh`, `feature_laser_pov.track`, `feature_turret_pov.track`, `FEATURE.md`.
  - `tools/capture/advent/04/gameplay.sh` (the moving render only changes), `gameplay_moving.track`, `gameplay_moving_edit.json`, `GAMEPLAY.md`.
  - `tools/capture/advent/04/shenanigans.track`, a new `shenanigans_pov.track` and `shenanigans_ground.track`, a new `shenanigans_edit.json`.
  - `tools/capture/advent/shenanigans.sh`: section 04 becomes three captures joined by `clip_edit`.
  - `SHENANIGANS.md`.
  - All 04 scripts take their config from `config.sh`.
- Out:
  - The long and arx rail renders: they keep their tracks and `killfeed` HUD; only the moving render is in the video.
  - Issue 26-12-07-08 (laser spotter clip cuts the medium off).
  - The spotter clips (`laser_spot`, `turret_spot`).
  - Re-assembling `final/04.mp4` (runway step).
  - Any scene_replay or sim change.

## Current state

- Files and numbers are read from the scripts listed in the Scope.
- `04/feature.sh`:
  - Runs two scenes on katabatic_ta: laser, until 48000, mark 45030; turret, until 20000, mark 14430.
  - The heavy, agent 1 (`suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=2,name=deep heavy`), has the action `1:aim_at:0@0`, so it aims at the light throughout.
  - It writes `spot.hud.cfg`: the video set without score and announce, plus chat (element 4) and crosshair (element 5) in both layouts. It captures every clip with `--capture-hud spot`.
  - The POV tracks are `pov @44700 1` and `pov @14100 1`.
  - The digest checks are listed in `FEATURE.md` ("Checks").
- `04/gameplay.sh`:
  - The moving render is arx_novena_ta replay 202000, agent 0's railgun kill on tumi (agent 1) at 513400, captured 510800–514500 with `--capture-hud killfeed`.
  - `gameplay_moving.track`:

    ```
    pov @510800 0
    speed @512900 25 ramp 300
    pose @513200 ...
    speed @514000 100 ramp 300
    ```
  - The edit list keeps 100–4100.
- `series.json` picks `gameplay_moving.mp4` for 04.
- `shenanigans.sh`, section 04:
  - One capture of drop replay 214646 (roster imot = 0, tumi = 1, hendrik = 2), 164400–176400, `--capture-hud no`, 4.56 s.
  - `04/shenanigans.track`:

    ```
    speed @164400 100
    look_at @164400 0 eye 73000,-179000,8000 fov 70
    speed @166400 400 ramp 400
    follow @172000 smooth 1000 ...
    ```
- The minimap ping: `src/unbound/app/main.cpp` builds `hud_state.spot_pings` with `shell::spotPingsFrom(*view->chat, ...)` on every frame, the capture frames included (`frame.epoch_now_ns` is the capture clock there). The minimap element draws them (`docs/status/presentation.md`, Minimap), but only once `PLAN-replay-follow-hud-debris.md` has landed: at BASE `92763ec` the minimap and compass gates are closed in every replay POV (`slice_view=1`, `generated/probe/advent-redo-3/cap_turret.log`).
- Lengths today: `final/04.mp4` is 23.43 s; the sections are feature 7.93 s, gameplay (moving) 4.00 s and shenanigans 4.60 s.

## Design

### Spotting (feature)

- `feature.sh` sources `tools/capture/advent/config.sh` and calls `advent_config "$config"` in place of its own config and `spot.hud.cfg` lines. The `spot` set comes from there.
- The heavy's actions change in both scenes from `1:aim_at:0@0` to two keys:
  - `1:look:<yaw>,<pitch>@0` toward the valley point V;
  - `1:aim_lead:0:300@<mark + 300>`, which puts the crosshair on the light 300 ms after the ping with a 300 ms lag (`SceneAction::k_aim_lead`, `tools/scene_viewer/scene_script.hpp`).
  - Laser: `aim_lead` at 45330. Turret: `aim_lead` at 14730.
- V is the light's position 2000 ms before the mark (laser 43030, turret 12430), read from the scene's own trace.
  - The trace clock is the digest clock plus 3020 ms. That offset is the same on katabatic_ta, raindance_t1 and dangerous_crossing_t2 (probe `generated/probe/advent03-feature-3`, BASE `31ab1fc`; probe `advent-redo-2`).
  - Read V from the lines `agent 0 <..> x y z` after the `tick` whose ms − 3020 equals the time, as `03/feature.sh` `look_keys` does.
  - Yaw and pitch go from the heavy's eye (179083, 208751, z_feet + 1700), where z_feet is the heavy's trace z at that time.
- `feature.sh` stops with `feature: <scene>: expected the light's position at digest <t>` when the trace has no such row.
- Sanity check in the script: the light's position at the laser mark (45030) read this way lies within 2000 mm of (116681, −62925, 10201). That is the point the laser spotter eye was aimed at, 900 mm under its look-at (`FEATURE.md`). Otherwise it stops with `feature: laser: trace offset check failed`.
- The heavy's look changes nothing in the sim that the checks see. All `FEATURE.md` checks stay and must pass unchanged. If one fails, the coder stops and reports the digest line; it is not a tuning knob.
- POV tracks unchanged. Captures unchanged except that the `spot` set now carries the player HUD (minimap, bars, weapons, compass, crosshair, chat, kill feed). See `PLAN-advent-02-redo.md` for the exact set.

### Rail (gameplay, moving render)

- `gameplay.sh` sources `config.sh`. The moving capture uses `--capture-hud ego`. The long and arx captures keep `--capture-hud killfeed`.
- `gameplay_moving.track` becomes:

  ```
  # arx_novena_ta replay 12-02 20:20, agent 0's railgun kill on agent 1: kill 513400.
  # Agent 0's first person throughout; slowed to 15 % from 300 ms before the kill to 500 ms after it.
  pov     @510800 0
  speed   @513100 15 ramp 200
  speed   @513900 100 ramp 300
  ```

- Length of the raw capture 510800–514500, by the `speed` rule of `SHENANIGANS.md` (a ramp averages the two speeds):
  - 2300 ms at 100 %;
  - 200 ms recording at an average of 57.5 %, giving 348 ms;
  - 600 ms recording (513300–513900) at 15 %, giving 4000 ms;
  - 300 ms recording at 57.5 %, giving 522 ms;
  - 300 ms at 100 %.
  - The total is 7470 ms.
- `gameplay_moving_edit.json`: `in_ms` 1300, `out_ms` the measured raw length (`ffprobe`, floor to 10 ms). The section is about 6.17 s.

### Shenanigans 04 (three shots)

- Shot 1, unchanged view: today's `04/shenanigans.track` minus its `follow` key, captured 164400–172000. By the speed rule:
  - 2000 ms at 100 %;
  - 400 ms at an average of 250 %, giving 160 ms;
  - 166800–172000 at 400 %, giving 1300 ms.
  - The shot is 3460 ms.
- Shot 2, imot's first person, from the probe:
  - imot throws a rubber grenade at 86760 (`throw t_ms=86760 weapon=grenade_impact_rubber`, projectile first seen at (33.2, 16.3, 51.7) m);
  - its patch kicks him at 87380 at (35.5, 17.7, 6.8) m;
  - his velocity goes from (42.4, 21.7, −21.3) to (67.0, 33.9, 18.2) m/s, and his horizontal speed peaks at 75.1 m/s within 3 s (160 m covered);
  - it is the largest forward kick of imot in the three drop replays;
  - source: probe `generated/probe/advent-redo-1/`, BASE `8b42bd0`, sanity rows held.
  - New `04/shenanigans_pov.track`:

    ```
    # Drop replay 12-02 21:46, imot (agent 0) throws a rubber grenade at 86760; its patch catapults him forward at 87380, to 75 m/s.
    # imot's first person from 800 ms before the throw until he is flying forward.
    pov     @85960 0
    ```

  - Captured 85960–88200 with `--capture-hud ego`, 2.24 s.
- Shot 3, a ground eye on the catapult:
  - New `04/shenanigans_ground.track`: `look_at @87000 0 eye <E> fov 70`, captured 87000–89000 with `--capture-hud no`, 2.00 s.
  - E_xy = K + 40 m · n + 20 m · d, with:
    - K = (35500, 17700) mm, the kick point;
    - d = the unit vector of (67.0, 33.9), the horizontal direction after the kick, = (0.892, 0.451);
    - n = (−0.451, 0.892), its left normal.
  - So E_xy = (35300, 62400) mm.
  - E_z = ground(E_xy) + 2500 mm. The ground is measured as in `GAMEPLAY.md` "Eye fallbacks": the trace z of a medium spawned without z at E_xy, `scene_replay --map drop --until 200 --trace`. Write the measurement into `SHENANIGANS.md`.
  - If the still at 87380 shows imot hidden by terrain or a structure, move E by 20 m along d (ahead), not up. Record the move and the reason in `SHENANIGANS.md`.
- New `04/shenanigans_edit.json` (60 fps, crf 18, hard cuts):
  - shot 1 `in_ms` 0 to its measured length;
  - shot 2 `in_ms` 0 to its measured length;
  - shot 3 `in_ms` 0 to its measured length.
  - The audio of every clip is kept.
- `shenanigans.sh 04` captures `cap_shenanigans_1..3`, muxes them to `shenanigans_04_1..3.mp4` in `generated/advent/04/`, and runs `clip_edit` to `shenanigans.mp4`. Sections 02, 03 and 05 are unchanged apart from `config.sh`.
- Section length is about 3.46 + 2.24 + 2.00 = 7.70 s.

### Length check (whole video, re-assembled by the runway step)

- 04 = logo 2000 + 3 × title 1500 + ad 4000 (from `PLAN-advent-ad-card.md`) + feature 7930 + gameplay 6170 + shenanigans 7700 − 7 × fade 300 = 30200 ms.
- That is inside the developer's 28–32 s band.

### Blast radius

- Shell scripts, tracks, JSON and Markdown under `tools/capture/advent/`. No Bazel target depends on them (no BUILD rule lists them).
- About 13 files, all small. One directory.
- About 60–100 coder turns, dominated by renders and stills.

### Derived data

- `generated/advent/04/*` is re-rendered by the coder: `feature.mp4`, `gameplay_moving.mp4`, `shenanigans.mp4`.
- `final/04.mp4` waits for the runway step.
- No kernel, snapshot or map data.

## Acceptance criteria

- `tools/capture/advent/04/feature.sh` runs to the end from a clean `generated/advent/04/`. Every `FEATURE.md` check passes, as does the new offset check.
- In `feature_laser_pov_raw.mp4` and `feature_turret_pov_raw.mp4`:
  - the frames before the mark show the heavy looking down the valley, with the light not under the crosshair;
  - the frames from mark + 150 ms on show the minimap ping ring on the light's symbol, the chat callout and the knowledge marker;
  - by mark + 900 ms the crosshair is on the marker.
  - Stills at mark − 500, mark + 150 and mark + 900 ms (recording) are written to `generated/advent/04/stills/` and named in `FEATURE.md`.
- `gameplay.sh` writes `gameplay_moving.mp4`. Its frames are first person throughout, with the ego HUD. A still 100 ms (recording) after 513400 shows the beam on the victim. `GAMEPLAY.md` gives the measured length and the still's frame number.
- `shenanigans.sh 04` writes `generated/advent/04/shenanigans.mp4` from three captures, in this order:
  - shot 1: the ground eye on the high bounce;
  - shot 2: imot's first person with the ego HUD, showing the throw, the impact and the forward flight;
  - shot 3: a fixed ground eye with imot in frame at the kick (87380).
  - `SHENANIGANS.md` lists the three capture lines, the measured ground height, the lengths, and stills at 86760, 87380 (shot 2) and 87380 (shot 3).
- The 04 scripts contain no inline HUD `sed` lines; they call `advent_config`.
- The predicted length of `final/04.mp4` from the measured section lengths (the formula in "Length check") lies in [28000, 32000] ms. It is written into `SHENANIGANS.md` or `GAMEPLAY.md`.

## Test contract

- No public function changes. The checks are the scripts' own `expect` lines and the stills the art-critic reads.
- Not tested: camera angles, eye positions, speed values.

## Playtest steps

- P-REP-52 Advent 04 redo. Watch `generated/advent/04/feature.mp4`, `gameplay_moving.mp4` and `shenanigans.mp4`.
  - Correct:
    - in both spotter POVs the heavy looks down the valley, the minimap ping and chat arrive, then the view swings onto the marker;
    - the rail kill reads as a hit in first person;
    - shenanigans shows the high bounce, then imot's own view of the throw and launch, then the launch from the ground.
  - Wrong: no ping on the minimap; the swing before the ping; the rail victim gone before the slow part; imot out of frame in the ground shot.
  - Over-corrected: slow motion so long that the rail clip drags past about 6 s.

## Sequencing

1. After `PLAN-advent-02-redo.md` and `PLAN-replay-follow-hud-debris.md` have landed: switch all three 04 scripts and `shenanigans.sh` to `advent_config`. Re-run `feature.sh` to confirm the checks are unchanged.
2. Spotting: V from the trace, the offset check, the two heavy keys, the captures and stills, `FEATURE.md`.
3. Rail: the moving track, the `ego` HUD, the edit list, `GAMEPLAY.md`.
4. Shenanigans 04: measure the ground at E, add the two tracks and the edit list, change `shenanigans.sh`, render, take stills, update `SHENANIGANS.md`.

Each step leaves the scripts runnable. The plan runs in parallel with the 03 redo, whose files are disjoint except `shenanigans.sh` (which the 03 redo does not touch).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no API).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (lengths by the speed rule).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The manoeuvre premise (the forward catapult) carries probe `advent-redo-1`. The trace offset of 3020 is checked by `advent-redo-2`. The minimap was closed in every replay POV at BASE (probe `advent-redo-3`), so the plan waits for `PLAN-replay-follow-hud-debris.md`; its acceptance stills are the check that the ping draws.
- [x] Playtest ID P-REP-52 is free; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria cover every "In" scope line.
- [x] Open questions empty.
