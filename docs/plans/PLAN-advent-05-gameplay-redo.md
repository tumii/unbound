# PLAN-advent-05-gameplay-redo: "protect a friend" as the arx novena duel with a heavy's protector

Status: ready
Pair: normal (no C++; a shell script, tracks, JSON and a README, judged from stills)
Backlog source: none; the developer's request in the planning session (12-08): "protect a friend: we do the same scene, BUT: a heavy walks out of the lights building and places a protector, then moves on to the other building (has medium spinfusor equipped). scene ends with light switching to spinfusor (instead of reloading) and exploding the medium."
The developer decided in the same session:
- the heavy carries the disc launcher M;
- the real drop cut stays as the alternative;
- the shots are a side view, then a fixed eye beside the protector, then the light's first person, then the side view for the blast;
- the heavy "starts from behind light (offscreen), moves forward, places the protector next to the light, moves casually backwards again (into the building below the light, off screen) … not visible for the further shots".
Runway `docs/plans/PLAN-RUNWAY-advent-videos.md` piece V5-redo-game.
Concept sources: `guidance/unbound - weapons - public summary.csv` row ",,(protector),"has beam gun, shoots down incoming projectiles within certain range/frequency"" (no rule change; the scene relies on it).
Owner of the plan: planner + developer.

Runs on `main`, not on `feature/advent-videos`. This is the developer's decision (12-08): the scripted scene uses no replay. Probe `advent05v2-4` re-ran the scene on `main` (`af22807`), and every check below passed.

## Goal

Replace the scripted `ubd_drop` protector scene, `generated/advent/05/gameplay_scripted.mp4`, with the feature's arx novena duel plus a friend's protector.
- A DEEP heavy steps up beside the light, plants a protector and backs away.
- The turret shoots down all four of the medium's impaler bolts.
- The light, instead of reloading, switches to its disc launcher S and blows the medium up.

## Scope

- In, all in `tools/capture/advent/05/`:
  - `gameplay.sh`: the new scripted scene and its checks, four captures and the cut.
  - New tracks `gameplay_scripted_side.track`, `gameplay_scripted_turret.track`, `gameplay_scripted_light.track` and `gameplay_scripted_blast.track`.
  - `gameplay_scripted.track` deleted.
  - `gameplay_scripted_edit.json` and `GAMEPLAY.md`.
  - The real cut leaves `main`'s script: `gameplay.sh` drops its two real captures, and `gameplay_real_1.track`, `gameplay_real_2.track` and `gameplay_real_edit.json` are deleted.
    - Why: its source, `replays/20261202-212413-ubd_drop-client-low.ubreplay`, is snapshot 84, which a `main` binary no longer opens.
    - The rendered `gameplay_real.mp4` in the main checkout stays the alternative, and the branch `feature/advent-videos` keeps the scripts that rebuild it.
- Out:
  - `series.json`: it keeps `gameplay_scripted.mp4` selected.
  - The feature section (`PLAN-advent-05-feature-redo.md`, which runs in parallel, disjoint files, and owns the "Assembly" steps).
  - `src/`, `scene_replay` and the capture tools.

## Current state

- `tools/capture/advent/05/gameplay.sh` and `GAMEPLAY.md` today:
  - The scripted scene is on `ubd_drop`: a core heavy's protector shoots down three discs aimed at a core medium.
  - The real cut is two captures of the 12-02 drop replay, read from the main checkout's `replays/`.
  - `capture <name> <replay> <from> <to>` uses `gameplay_<name>.track` and the `killfeed` HUD; `expect` checks a digest line prefix.
- Protector (`unbound/common/weapon/protector.hpp`, `src/unbound/physics/deployable_step.cpp` `stepProtector`):
  - it tracks hostile non-small projectiles within `track_radius` 10000 mm (bullets and rail slugs are small, `src/unbound/physics/projectile.hpp` `isSmall`; impaler bolts are not);
  - it turns at most 720 deg/s and fires chaingun S rounds.
- A thrown protector lands about 2 m ahead of the thrower at the thrower's height, whatever its look pitch (probe `advent05v2-1`: every courtyard throw at pitch 35, 50 or 65 landed 2000 mm ahead, z 49500).
  - The courtyard floor is about 11 m below the line of fire, outside the track radius, so the turret must stand on the light's roof.
- Scene trace times start after a 3020 ms pre-roll; digest `t_ms` and capture recording ms are scene ms.
- `follow`/`pose`/`pov`/`speed` track keys as in `src/unbound/shell/camera_track.hpp`; every time a multiple of 10.
- Every clip starts at `in_ms` 100 (ISSUE 26-12-06-01). Known protector render defects that may show in the turret shot: ISSUE 26-12-08-01 (intercept tracer drawn after the blast) and 26-12-08-02 (dome flickers after a hit).

## Design

### The scene (probe `generated/probe/advent05v2-4/`, scene F, BASE `af22807`; found as F_W1200_y309091 in `advent05v2-3` on the branch; sanity lines passed)

The light and the medium play the feature's choreography (`PLAN-advent-05-feature-redo.md`) up to 3050. Then the light switches to the disc launcher S instead of reloading. Agent 2 is a DEEP heavy carrying the disc launcher M and the protector.

```sh
bazel-bin/tools/scene_replay/scene_replay --out "$scene.ubreplay" \
    --digest "$scene.digest" --trace "$scene.trace" \
    --mode tdm --map arx_novena_ta --viewer 0 --spawn-xy 184957,-311091 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 1 --armor 10 --name "deep light" --until 6000 \
    --agent 'suit=medium,team=1,x=152957,y=-311091,yaw=0,weapons=buckler;impaler_m,slot=1,armor=8,energy=0,name=core medium' \
    --agent 'suit=heavy,team=2,x=196957,y=-309091,yaw=180,weapons=sword;pistol;disc_launcher_m,slot=2,arm=protector,name=deep heavy' \
    --do '0:aim_at:1@0,0:fire_hold:1100@200,0:reload@1300,0:fire_hold:1100@2000,0:switch:2@3100,0:fire@3300,0:fire@3500,0:fire@3700,0:fire@3900,0:fire@4100,0:fire@4300,1:aim_at:0@0,1:melee_hold:1750@1350,1:fire_hold:500@3100,2:move:f:1200@0,2:throw@1300,2:move:b:2000@1700'
```

The disc launcher S fires on separate taps. In probe `advent05v2-2` a `fire_hold` started after the switch never fired.

Measured timeline (scene ms = recording ms):

| time | event |
|---|---|
| 0–1300 | the heavy walks −x along y −309091, 2 m to the +y side of the line of fire, from x 196957 (outside the side view's frame) to x 187127 |
| 200 … 1280 | the light's first magazine lands on the medium (shield 0, armour 94) |
| 1300 | the heavy throws; the protector stands at (185405, −309091, 60100) from 1850 |
| 1350 | the medium raises the buckler |
| 1700–3700 | the heavy backs away along +x. It is past x 198535 by 3000, steps off the roof's back edge, and is at (209293, −309091, 53074) at 4500 |
| 2000 … 3050 | the second magazine; the buckler breaks at 2940; rounds 15 and 16 hit at 3010, 3080 |
| 3100 | the light switches to the disc launcher S; the medium fires bolts at 3100, 3250, 3400, 3550 |
| 3300 | the light's first disc; it bursts at 3400 mid-courtyard at (169733, −311022, 60877), the tick the second bolt dies |
| 3320, 3400, 3620, 3830 | the four bolts die (`despawn`), none touching the light; the turret fires 11 rounds from 3320 to 4040 |
| 4100 | the second disc |
| 4320 | it bursts at the medium (153576, −311080): the medium dies |

`gameplay.sh` stops before any capture unless each check below passes.
- The digest has a line starting with each of:

  ```
  kill t_ms=4320 killer="deep light" victim="core medium" weapon=disc_launcher_s
  hits source="deep light" target="core medium" count=20 damage=620
  final agent="deep light" alive=1 armor=50
  final agent="core medium" alive=0 armor=0
  final agent="deep heavy" alive=1 armor=3500
  ```
- The digest has no line starting `hits source="core medium"`. A failure prints `gameplay: scene: the medium hit the light`.
- The trace contains `deployable 1 2 protector 185405 -309091 60100 1500 0` (`grep -F`).
- The trace has the line `event buckler_block 0 1 31 pistol 152957 -311091 60600 1` (`grep -xF`).
- Any other failure prints `gameplay: scene: expected '<line>'`.

### Four captures (`--replay "$scene.ubreplay"`, config `generated/advent/05/config`)

The side eye is the feature's: (168957, −281091, 70000) → (168957, −311091, 60500), fov 70, about x 148 to 190 across the frame at the agents' depth. So the heavy walks in from the right edge at about 800 and leaves it at about 2050.

The turret eye stands on the +x roof, 4 m behind the protector and 5 m to its +y side, 2 m above the roof, looking down the line of fire toward the medium.
- Seen from there, the medium, the line of fire, the protector and the light lie 18°, 0°, 22° and 28° off the view axis, all inside the 35° half fov.
- The view meets the line of fire at about 29°, so barrel, round and burst stand apart. The drop scene's first cut showed that an eye on the line of fire hides them.

| capture | from–to | HUD | track | shows |
|---|---|---|---|---|
| `scripted_side` | 0–2200 | `killfeed` | `pose @0 eye 168957,-281091,70000 at 168957,-311091,60500 fov 70` | the light's first magazine landing, the heavy walking in, planting the protector beside the light and backing out, the buckler going up |
| `scripted_turret` | 3150–3900 | `killfeed` | `pose @3150 eye 189405,-304091,62100 at 178000,-310500,60600 fov 70`, `speed @3150 40` | the turret shooting down all four bolts; the first disc bursting mid-courtyard |
| `scripted_light` | 3800–4250 | `ego` | `pov @3800 0`, `speed @3800 50` | the light's first person, disc launcher S in hand, the second disc leaving at 4100 |
| `scripted_blast` | 4150–5800 | `killfeed` | the side pose `@4150`, `speed @4250 25 ramp 100`, `speed @4500 100 ramp 100` | the disc bursting on the medium at 4320, the medium dying, the kill feed |

Each track file starts with a `#` comment saying what it frames, as today's do.

Lengths by the speed rule; each clip is the raw length minus `in_ms` 100:

| capture | raw | clip |
|---|---|---|
| scripted_side | 2200 | 2100 |
| scripted_turret | 750 / 0.4 = 1875 | 1775 |
| scripted_light | 450 / 0.5 = 900 | 800 |
| scripted_blast | 100 + 160 + 600 + 160 + 1200 = 2220 | 2120 |
| `gameplay_scripted.mp4` | | 6795 |

`gameplay_scripted_edit.json` lists the four clips in that order, with hard cuts, `audio` true and `in_ms` 100. Each `out_ms` is the measured raw length floored to 10 ms; the rule values above are provisional. Series lengths are in `PLAN-advent-05-feature-redo.md` ("Length in the series").

### Framing fallbacks (after the stills, each named in `GAMEPLAY.md`)

- `scripted_turret`: if the light or the medium is cut at the frame edge, raise fov to 80. If the protector hides a burst, move the eye 2 m further +y (y −302091).
- `scripted_side`: if the heavy is never in frame, nothing changes in the scene. Report the frames in `GAMEPLAY.md` and leave the eye; the developer judges it at P-REP-58.

### Stills

`GAMEPLAY.md` lists ffmpeg commands (as today) for these frames of `gameplay_scripted.mp4`, measured rather than computed on slowed captures (ISSUE 26-12-08-03):
- side, the heavy beside the light (recording 1300);
- side, the protector standing (1900);
- turret, the first interception (3320);
- turret, the last interception (3830);
- light, the second disc leaving (4100);
- blast, the burst on the medium (4320);
- blast, the kill feed (5000).

### Blast radius

- No header or C++ target.
- Files, all in `tools/capture/advent/05/`: `gameplay.sh`, four new tracks, four deleted files (`gameplay_scripted.track`, two real tracks, `gameplay_real_edit.json`), `gameplay_scripted_edit.json`, `GAMEPLAY.md` (11 files).
- About 40–60 coder turns.

### Derived data

- None in sim, maps or snapshot.
- The scene's numbers belong to `main`'s kernel (snapshot 85).
- `gameplay_scene.*`, the scripted raw captures, `gameplay_scripted.mp4` and `final/05.mp4` in the main checkout's `generated/advent/05/` are replaced through the feature plan's "Assembly". `gameplay_real.mp4` stays.

## Acceptance criteria

1. `gameplay.sh` records the scripted scene exactly as in "The scene" and runs every check above before any `./play` call. A failure exits non-zero with the message given.
2. The four captures run with the from–to, HUD and track keys of the table, apart from the fallbacks that `GAMEPLAY.md` names. Every `@` time is a multiple of 10.
3. `gameplay.sh` no longer reads `replays/` or captures the real cut. `gameplay_scripted.track`, `gameplay_real_1.track`, `gameplay_real_2.track` and `gameplay_real_edit.json` are deleted, and nothing in the repo still names them (`git grep`).
4. `gameplay_scripted_edit.json` has the four clips in order, each with `in_ms` 100 and `out_ms` its measured raw length floored to 10 ms. `GAMEPLAY.md` gives the measured lengths.
5. `GAMEPLAY.md` covers:
   - the new scene (agents, keys, timeline, why the protector stands on the roof);
   - the captures, the lengths, the stills commands and the fallbacks used;
   - in "Real scene", only that `gameplay_real.mp4` is the alternative rendered from a snapshot-84 replay, that `main` cannot rebuild it, and that the branch `feature/advent-videos` holds its scripts;
   - "Picking one", kept.

   The header comment of `gameplay.sh` describes the new scene.
6. `tools/run_tests.sh` stays green.

## Test contract

No public function is added. The tester adds nothing. Do not pin times, eyes or lengths in tests.

## Playtest steps

P-REP-58 "Advent 05 gameplay redo":
- Watch `generated/advent/05/gameplay_scripted.mp4` at 1080p. Rebuild it with `tools/capture/advent/05/gameplay.sh` from the main checkout; it needs a display.
- Correct:
  - side: the heavy walks in from the right with a disc launcher in hand, plants the protector next to the light, and backs out of frame;
  - turret: each bolt dies in the air short of the light;
  - light: the disc launcher fires;
  - blast: the medium bursts and the kill feed shows the disc launcher S.
- Wrong: a bolt reaching the light; the heavy still in frame in the later shots; the first disc's mid-air burst read as the kill.
- Over-corrected: the turret shot so slow that the four interceptions drag.

## Sequencing

1. The four new tracks and `gameplay_scripted_edit.json` with the provisional `out_ms` (2200, 1870, 900, 2220). Delete `gameplay_scripted.track` and the three real-cut files.
2. `gameplay.sh`: the new scene, its checks and the four captures; the real part removed.
3. Run it, measure, set the `out_ms` values, take the stills, and apply the fallbacks a still calls for.
4. `GAMEPLAY.md`.

This plan runs in parallel with `PLAN-advent-05-feature-redo.md` (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the script's checks are listed.
- [x] Numbers from probes `advent05v2-1` to `-4`; lengths recomputed by the speed rule; the turret eye's angles recomputed from the positions.
- [x] Current state cited from `gameplay.sh`, `GAMEPLAY.md`, `protector.hpp`, `deployable_step.cpp`, `projectile.hpp` (`isSmall`) and `camera_track.hpp`.
- [x] Probe results with passed sanity lines.
- [x] Shot times are multiples of 10 ms; no "with tests"; P-REP-58 is free.
- [x] No dependency edge; no sim change.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
