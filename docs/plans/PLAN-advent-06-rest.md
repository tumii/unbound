# PLAN-advent-06-rest: video 06 scenes 3–5, hover, ground effect and dash (scripts, tracks, captures)

Status: ready
Pair: normal (no C++; a shell script, camera tracks and notes, judged from stills)
Backlog source: `docs/plans/PLAN-RUNWAY-advent-learn.md`, piece L-06-rest and the storyboard "Video 06: jetting" (scenes 3, 4, 5, the rules under the points table, "Stage measurements").
Concept sources: `guidance/unbound - movement.csv` rows "only jet, apply force that cancels gravity (used to hover)" and "direction + 2x jet, dash in that direction (short burst, less energy-efficient but more punch)"; the dash cost is `guidance/under-playtest-dash-energy.md`, parked for playtesting (the suit table says 600 / 1400 / 3200, `unbound/common/suit/suits.hpp`). The video shows whatever the table says at render time; this plan does not change it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Waits for: `PLAN-advent-06-dir.md` merged (this plan sources its `tools/capture/advent/06/scene_lib.sh`, which needs the `keys` HUD set of `PLAN-advent-learn-keys-hud.md`).

## Goal

The footage of video 06's points 2–4, one scene each, with the keys overlay of the scene's agent 0:
- **Scene 3, hover:** a core heavy jumps off the south roof's inner edge, jets forward and up across the gap, lets go of everything but the jet and stops over the flag stand. A fixed side view shows the stop with the flag below; a push-in to an orbit then shows the thruster fan during the hover.
- **Scene 4, ground effect:** two mediums jet straight up at the same moment. The core medium starts on the roof; the deep medium has just jumped off the roof's edge, with nothing below for 9 m. One static shot shows how much higher the one near the surface climbs.
- **Scene 5, dash:** two mediums disc-jump side by side. At the apex one dashes forward and the other jets forward on exactly the energy the dash spends. A fixed camera that turns with the dasher shows the dash pulling ahead and the landing ranges.

`tools/capture/advent/06/rest.sh` runs the three scenes, checks them against the measured numbers and writes three captures.

## Scope

- In:
  - `tools/capture/advent/06/rest.sh`;
  - three tracks: `s3_orbit.track.ubd`, `s4_static.track.ubd`, `s5_look.track.ubd`;
  - sections for scenes 3–5 in `tools/capture/advent/06/SCENES.md`.
- Out:
  - `lesson.json` and the final render (L-06-asm);
  - scenes 1 and 2 and `scene_lib.sh` (`PLAN-advent-06-dir.md`), which this plan uses unchanged;
  - any C++, `config.sh` or tuning change.

## Current state

- **Helpers** (`tools/capture/advent/06/scene_lib.sh`, from `PLAN-advent-06-dir.md`):
  - `scene06_setup <script>`: repo root, build, config dirs `generated/advent/06/config` (advanced bindings) and `config_simple`;
  - `scene06_run <name> <args…>`: `scene_replay` with `--map katabatic_t2 --viewer 0` and the replay, digest and trace under `generated/advent/06/<name>.*`;
  - `scene06_expect <name> <line>`, `scene06_expect_trace <name> <line>`: on a miss they print `<script>: scene <name>: expected '<line>'` and exit 1;
  - `scene06_capture <name> <scene> <track> <from> <to> <hud> <size> <config>`.
- **Colours:** captures use the canonical scheme (`app/replay_capture.hpp:120–124`), so team 1 draws CORE and team 2 DEEP. Agents get their faction's player and effect colour (CORE 55CDEB / 35B6A4, DEEP F0783C / F2C14E, `world/team_palette.hpp`), as in the dir plan.
- **Modes:** `ctf` seeds the map's flags, so the team-1 flag stands on its stand; `tdm` has no flags (`tools/scene_replay/scene_replay_run.hpp`, trace note on `flag` lines).
- **Tracks** (`shell/camera_track.hpp:75–82, 136–166`):
  - `orbit @ms <id> radius <mm> height <mm> rate <deg/s> [phase <deg>] [fov]`: eye = centre + (r cos θ, r sin θ, height), θ = phase + rate · t, target = the agent's centre (feet + half its capsule height). Its eye is clipped against the map.
  - `look_at @ms <id> eye <x,y,z> [fov]`: a fixed eye aimed at the agent's centre, never clipped.
  - `pose`: a fixed eye and target.
  - `speed @ms <percent> [ramp ms]`: the ramp starts at the key (`05/feature_kill.track.ubd`: `speed @3250 25 ramp 100` slows over 3250–3350). A key may not start before the previous ramp ends.
- **Keys overlay** (`PLAN-advent-learn-keys-hud.md`, `PLAN-advent-learn-keys-data.md`): the caps light from the recorded input of the followed agent (the viewer, agent 0). One-tick edges (jump, dash, fire, reload) are held 150 ms; held levels such as jet are shown as they are, never held.
- **Stage** (runway "Stage", `maps/katabatic_t2_source/gen_katabatic_t2.py` base frame = world axes at the stand):
  - flag stand (−177553, −463373), plate z 96036;
  - roof tops z 113036; south roof centre (−183034, −487377); north roof centre (−172072, −439369);
  - the north roof's +x face is vertical at x −162553, with a porch roof 9 m below it.
- **Disc launcher M** splash radius 4500 mm (`unbound/common/weapon/explosion.hpp:48–49`).

## Design

All numbers are from probes `learn06-stage-5` (scene 3 jet length, scene 4 jet start), `learn06-stage-6` (scene 3 in ctf, scene 4 on one roof, camera fit S4) and `learn06-stage-7` (scene 5 on one roof, its camera). BASE `75d464d` for all; output in `probes/learn06-stage-<n>/output.txt`. Probe `learn06-stage-8` re-ran rounds 6 and 7 unchanged at BASE `11f3053` (after the guided toggle), and both outputs are byte-identical.
- Every production run below is the probe's run with the same arguments.
- Every sanity line passed:
  - round 6 reproduced round 5's scene 3 and scene 4 rows exactly;
  - rounds 6 and 7 reproduced round 5's scene 5 landings (2650 / 43125, 2620 / 35511).

### Scene 3: hover over the flag (`s3`, ctf)

```
--mode ctf --ego-team 1 --suit heavy --name "core heavy" --body-color 55CDEB --effect-color 35B6A4
--spawn-xy -177553,-478000 --until 7960
--do look:90,0@0 --do jump@0 --do jet:960@0 --do move:f:960@0 --do thrust_z:u:960@0 --do jet:7000@960
```

- The heavy starts 1.6 m inside the south roof's inner edge, facing the north roof (yaw 90).
- It jumps and jets forward + up for T = 960 ms, then holds jet alone, which is the hover.
- T = 960 is the jet length that stops nearest the stand, from a scan of T 900..1100 in 20 ms steps (round 5). T 940 stops 0.6 m short and T 980 0.4 m past.
- Measured:
  - it stops at 2680 ms, 0.11 m short of the stand, 23.0 m above the plate (6.0 m above the roofs);
  - it holds that height without sinking until its energy is empty at 4270 (it drifts 26 mm).

Checks (trace lines; digest prefix):
```
s3 at 960:  agent 0 1 -177553 -470874 116963 0 10985 3133 3500 500 3030 4 mortar 5 grenade 0 0 0 0 0 0 0
s3 at 2680: agent 0 1 -177553 -463483 119066 0 146 42 3500 500 1395 4 mortar 5 grenade 0 0 0 0 0 0 0
s3 at 4270: agent 0 1 -177553 -463457 119066 0 0 0 3500 500 0 4 mortar 5 grenade 0 0 0 0 0 0 0
s3 digest:  final agent="core heavy" alive=1 armor=3500
```

Track `s3_orbit.track.ubd`, a fixed side view for the move and the stop, then a push-in to an orbit for the hover:
```
# s3_orbit.track.ubd: scene 3, from east of the gap, 10 deg down: the core heavy's jump, glide and stop
# over the flag stand (in frame below it); then a smooth push-in to an orbit 8 m out and 4.6 m up
# that swings toward its back while it hovers.
pose    @0 eye -144315,-470671,114511 at -177553,-470671,108651 fov 70
orbit   @2680 smooth 800 0 radius 8000 height 4600 rate -45 phase 0 fov 70
```

Why a fixed eye first:
- A camera centred on the agent hides the stop, which is the point of the scene. The critic found that on `PLAN-advent-06-dir.md`'s follow shot, where the dive did not read.
- The `pose` is probe `learn06-stage-9`'s fit (BASE `c6178bf`; its sanity line reproduced round 6's stop line), at azimuth 0, 10° down, fov 70, 33.8 m from the target.
- Every feet and head point of the heavy from 0 to 3400, plus the flag stand and 1.5 m above it, stays inside 80 % of the frame. The heavy is 74–79 px tall at 1080.
- The ground under the eye is 24.9 m down (the terrain east of the plate, z 89587).
- Seen from there the heavy moves to the right (+y) and the flag stand sits below its stop.

The orbit:
- Its θ = phase + rate · (t − 2680) starts at 0, the heavy's +x side, which is the same side as the fixed eye. So the 800 ms smooth blend is a straight push-in from 33.8 m to 8 m.
- It then swings −45°/s toward the heavy's right-rear (about 301° at 4000), so the thruster fan on its back turns toward the camera during the hover.
- While hovering, the orbit eye is 11 m above the roof tops, and orbit eyes are clipped against the map anyway.

### Scene 4: ground effect (`s4`, tdm, one roof)

Storyboard deviation: both mediums use the **north roof**, not one roof each.
- The roofs are 48 m apart, so a static camera holding both would show agents under 50 px tall.
- On one roof the camera fit is 25.5 m away, with 86–88 px agents at 1080.
- Both roofs gave identical runs (runway "Stage"). The core medium's rise from the north roof centre equals round 5's from the south roof, exactly (round 6).

```
--mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" --body-color 55CDEB --effect-color 35B6A4
--spawn-xy -172072,-439369 --until 3200
--agent "suit=medium,team=2,x=-163353,y=-439369,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E"
--do look:0,0@0 --do jet:2000@600 --do thrust_z:u:2000@600
--do 1:jump@0 --do 1:move:f:300@0 --do 1:jet:2000@600 --do 1:thrust_z:u:2000@600
```

- Agent 0, the core medium, stands on the north roof centre.
- Agent 1, the deep medium, starts 0.8 m inside the roof's vertical +x edge, facing +x. It jumps with 300 ms of forward and is 1.4 m past the edge at J = 600. That puts it beyond any ground-effect cast against the edge, with the porch roof 9 m below.
- Both jet straight up (`jet` + `thrust_z:u`) for 2000 ms from J, as the storyboard asks.
- Measured climb after J:

  | after J | 0.5 s | 1 s | 1.5 s | 2 s |
  |---|---|---|---|---|
  | core medium (roof) | 1.7 m | 5.0 m | 9.1 m | 13.9 m |
  | deep medium (past the edge) | −0.2 m | 0.4 m | 1.7 m | 3.9 m |

  - The deep medium is still falling from its jump at J.
  - At 2600 the core is 13.9 m above the roof and the deep medium 4.9 m above it: 9.0 m apart.
  - Both are empty at the end (energy 7). The deep medium drifts 7.2 m outward.

Checks:
```
s4 at 2600: agent 0 1 -172072 -439369 126946 0 0 10319 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s4 at 2600: agent 1 2 -153957 -439369 117914 3640 0 5020 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s4 digest:  final agent="core medium" alive=1 armor=1500
s4 digest:  final agent="deep medium" alive=1 armor=1500
```

Track `s4_static.track.ubd`: the probe fit S4. Azimuth 270 (the eye south of the roof, looking +y), 12° down, fov 60. Every feet and head point of both agents from 0 to 2600, plus the roof centre and its edge, stays inside 80 % of the frame. The ground below the eye is 30 m down.
```
# s4_static.track.ubd: scene 4, from south of the north roof, 12 deg down: the core medium on the roof
# (left) and the deep medium past its edge (right) jet straight up together.
pose    @0 eye -163014,-464311,126242 at -163014,-439369,120941 fov 60
```
Seen from there, +x is to the right: the core medium is on the left and the deep medium on the right.

### Scene 5: dash against a same-energy jet (`s5`, tdm, one roof)

Storyboard deviation: both lanes are on the **south roof**, 10 m apart, both starting at x −191000 and running +x.
- On two roofs the lanes were 48 m apart; the fitted top camera sat 96.5 m away and drew 8–19 px agents (round 6).
- Starting on the same line also makes the landing ranges comparable on screen.
- The two disc blasts land 10 m apart, beyond the 4.5 m splash radius: neither agent hits the other (round 7's digest has only self-hits).

```
--mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" --body-color 55CDEB --effect-color 35B6A4
--spawn-xy -191000,-492377 --until 9150
--agent "suit=medium,team=2,x=-191000,y=-482377,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E"
--do look:0,0@0 --do jump@0 --do look:0,-89@380 --do aim_point:-191000,-492377,113036@380 --do fire@400 --do look:0,0@440
--do move:f:4000@2150 --do jet:60@2150 --do jet:60@2300 --do dash@2300
--do 1:look:0,0@0 --do 1:jump@0 --do 1:look:0,-89@380 --do 1:aim_point:-191000,-482377,113036@380 --do 1:fire@400 --do 1:look:0,0@440
--do 1:move:f:4000@2150 --do 1:jet:1520@2150
```

- Agent 0, the core medium, dashes. It presses jet twice as a player would, the second press 150 ms after the first (inside the 300 ms double-tap window), with the dash on the second press. So the JET cap blinks twice.
- Agent 1, the deep medium, jets for 1520 ms: the 120 of the two taps plus the medium's 1400 dash cost.
- A = 2150 is the apex of the aimed disc jump F = 400, 15.7 m above the roof.
- Measured (round 7):
  - same energy: 540 against 543 left at A + 1600;
  - the dasher leads from A + 200 (0.85 m), by 4.8 m at A + 500, 8.7 m at A + 1000 and 9.4 m at A + 1500;
  - the dasher lands 43.3 m out at A + 2660 (z 94487, off the plate's edge);
  - the jetter lands 34.3 m out at A + 2560 (z 97002, on the plate's edge).

Checks:
```
s5 at 4810: agent 0 1 -148230 -491497 94487 17753 -348 457 1188 0 988 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s5 at 4710: agent 1 2 -157219 -481518 97002 18647 207 1223 1191 0 1215 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s5 digest:  hits source="core medium" target="core medium" count=2 damage=812
s5 digest:  hits source="deep medium" target="deep medium" count=2 damage=809
s5 digest:  final agent="core medium" alive=1 armor=1188
s5 digest:  final agent="deep medium" alive=1 armor=1191
```

Track `s5_look.track.ubd`. The eye is fixed 18 m south of the dasher's lane and 25° up, aimed at the dasher. The probe tried distances 18 to 50 m; 18 m is the nearest whose frame holds both agents (worst 0.74 of the half frame, agents 42–133 px at 1080) from A − 300 to 300 ms after the later landing. The ground below the eye is 28 m down.
```
# s5_look.track.ubd: scene 5, a fixed eye south of the lanes turning with the dasher (core medium, near
# lane); the disc jump at double speed, the two jet taps at half speed, the race at normal speed.
look_at @0 0 eye -170395,-510377,124488 fov 60
speed   @0 200
speed   @1650 100 ramp 200
speed   @2050 50 ramp 100
speed   @2550 100 ramp 100
```
- At half speed each 60 ms jet tap lights the JET cap for about 7 frames, with about 11 frames dark between them.
- The dasher is on the near lane, the jetter on the far one, 10 m behind it in depth.

### Captures

All are written to `generated/advent/06/<name>.mp4`, 1536x1080, HUD `keys`, config dir `config` (advanced bindings).

| name | scene | track | from–to | expected raw |
|---|---|---|---|---|
| `s3_hover` | `s3` | `s3_orbit` | 0–4000 | about 4016 ms |
| `s4_ground` | `s4` | `s4_static` | 0–2700 | about 2716 ms |
| `s5_dash` | `s5` | `s5_look` | 0–5110 | about 4700 ms |

`s5_dash`'s raw length breaks down as:
- 0–1650 at 200 %: 825 ms;
- the ramp 1650–1850: 133;
- 1850–2050: 200;
- the ramp 2050–2150: 133;
- 2150–2550 at 50 %: 800;
- the ramp 2550–2650: 133;
- 2650–5110: 2460;
- plus one frame.

The coder records the ffprobe values.

**Lesson windows** for L-06-asm, written in `SCENES.md`: each capture from `in_ms` 100 to its floored raw length.

**Facts for the info texts**, written in `SCENES.md`:
- scene 3: the stop is 0.1 m from the stand, the hover lasts 1.6 s until the heavy is empty;
- scene 4: left climbs 13.9 m, right 3.9 m in 2 s on the same keys;
- scene 5: same energy; the dash leads by up to 9.4 m and lands 43.3 m out against 34.3 m.

### `rest.sh`

- `set -euo pipefail`. Its header comment is in the style of `dir.sh` and `05/feature.sh`: what it builds, the checks, the captures, the display need.
- `cd "$(git rev-parse --show-toplevel)"`, `source tools/capture/advent/06/scene_lib.sh`, `scene06_setup rest`.
- Run the three scenes and all their checks before the first capture, then the three captures in table order.
- The `--do` order of each command is as written above.

### Blast radius

- No Bazel target and no C++ header changes.
- Size: 5 files in `tools/capture/advent/06/`: `rest.sh`, three tracks, and an edit to `SCENES.md`. About 40 coder turns.

### Derived data

None in the tree. The checks pin today's kernel, so a movement change stops `rest.sh` with its `expected` line.

## Acceptance criteria

- `rest.sh`, `s3_orbit.track.ubd`, `s4_static.track.ubd` and `s5_look.track.ubd` exist. The tracks hold the plan's key lines (comments free).
- `rest.sh` sources `scene_lib.sh`, runs the three scenes with the plan's commands, and checks every trace and digest line above before the first capture. It then makes the three captures of the table.
- `SCENES.md` gains sections for scenes 3–5:
  - the scene commands in words and the checks;
  - the captures with their measured raw lengths;
  - the lesson windows and the facts for the info texts;
  - the stills below with what each shows.
- Stills, extracted from the coder's captures with `ffmpeg -ss`:
  - `s3_hover` at raw 300, the jump off the edge;
  - `s3_hover` at raw 2600, the fixed view: the heavy almost stopped, the flag stand below it, JET lit alone;
  - `s3_hover` at raw 3800, the orbit (the blend ends at 3480): the heavy from its right-rear with its thruster fan;
  - `s4_ground` at raw 300, both on or by the roof;
  - `s4_ground` at raw 2500, the core medium clearly higher, with JET and UP lit (the jets end at scene 2600);
  - `s5_dash` at raw 1350 and 1650, the two half-speed taps with JET lit, and at raw 1500 with JET dark between them. At 50 % from raw 1291 (scene 2150), the taps cover raw 1291–1411 and 1591–1711;
  - `s5_dash` at raw 3500, the dasher ahead.

  In every still each named agent is inside the frame and not covered by the key caps.
- **Framing fallback** (no question needed):
  - When an `s3_hover` still from the orbit part shows the heavy under the key caps, raise the orbit height to 6000 and record it in `SCENES.md`.
  - The `pose` and `look_at` eyes are not changed: their framing is measured.
- No file outside `tools/capture/advent/06/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-67 (video 06, hover, ground effect and dash footage):
1. With a display, run `tools/capture/advent/06/rest.sh` from the repo root. It ends without an `expected` line.
2. Open `generated/advent/06/s3_hover.mp4`.
   - **Correct:** the core heavy jumps off the roof edge, glides forward and up across the gap, the caps drop to JET alone, and it slows to a stop over the flag (visible below it) and hangs there, all seen from a fixed side view. The camera then pushes in and swings toward its back, showing the thruster fan.
   - **Wrong:** the camera following the heavy during the glide, so that the stop does not read.
   - **Wrong:** it overshoots the flag by metres or sinks while JET is lit; the camera inside a wall.
3. Open `s4_ground.mp4`.
   - **Correct:** on the same keys (JET + UP) the medium on the roof (left) shoots up far higher than the one that just left the edge (right).
   - **Over-corrected:** the right one rising at all from the roof's surface (it must be past the edge).
4. Open `s5_dash.mp4`.
   - **Correct:** both rise on their discs; at the top JET blinks twice for the near medium (core, the followed agent), and it bursts ahead. The far one (deep: near-black with orange trim) jets steadily and lands clearly shorter.
   - **Wrong:** a single long JET blink; the two starting staggered.

## Sequencing

1. The three tracks.
2. `rest.sh`: the three runs and their checks. Run it with the captures not yet written: the checks pass.
3. `rest.sh`: the captures. Run the whole script and view the stills, applying the fallback if needed.
4. `SCENES.md` sections.

The repository stays green after every step (no target). Starts after `PLAN-advent-06-dir.md` merges, because it shares `scene_lib.sh` and `SCENES.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the script uses the dir plan's helpers as specified there.
- [x] Every number has a source: probes `learn06-stage-5`, `-6` and `-7` (BASE `75d464d`), the splash radius from `explosion.hpp`, the colours from `team_palette.hpp`.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results (camera fits over real poses with 80 % margins; drop clearances 24.9 m, 28 m and 30 m; scene 3's fixed eye from `learn06-stage-9`; the orbit checked against the stage geometry). The sanity lines passed in every round.
- [x] P-REP-67 is free (P-REP-66 is `PLAN-advent-06-dir.md`); all shot and track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge; no Bazel target.
- [x] Blast radius filled in; 5 files, one directory.
- [x] No simulation change.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
