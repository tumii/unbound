# PLAN-advent-06-reshoot: video 06 reshoot — longer shots, end holds, new choreography and texts

Status: ready
Pair: normal (no C++; scene scripts, camera tracks and the lesson file, judged from stills and the render)
Backlog source: the developer's notes on video 06 in the planning session of 2026-12-11 (no backlog file). Quoted:
- "we can basically double to tripple the amount of time in each scene"; refined in the session: "same actions (except where I specified more), we can hold the last frame for half a second always … the spin around the hover is just extended … first light jumping up is extended by the jump itself and can just fly for half a second longer … I do not think we should use slowmo here … we do not HAVE to fill the minute"
- "directional jetting shots: the light (and the others) shall look forward after the initial disc jump"
- "very first shot: we can shot the disc explosion, to make it clear that we dj-ed up"; on its 2x climb: "as recommended [blast at normal speed, climb at 2x], add forward spooling symbol and (x2)"
- texts: "jet + direction:" "apply force" "in that direction"; "simplified controls:" "one key for" "jump, jet and up"; "advanced controls:" "individual keys for" "jet, up and down"
- "hover shot: let the heavy run and jump and only press rmb on the apex; the subtext with the flag may be gone: "energy burn depends" "on required force""
- "ground effect … let both jump at the same time and both fire at the same time (its okay if it is shortly after the apex …); text: "jet into a surface:" "reflected jets push""
- "dash: text: "jet (x2) + direction" "a burst of speed" "but at a cost" ; "cyan shell shows" "overcharged state" "(more about that later)" ; … the deep medium shall jet for as long as the core is blinking"
- "summary slide: … text: "near a surface: get pushed back""
- Decided in the session:
  - grids keep their 1.0 s flights and cameras (the longer flights shrank a shared grid camera's agents to half);
  - the dash jetter jets from the first tap until the blink ends; it overtakes, and the clip ends and freezes after the overtake, before its landing, without backing the camera far off;
  - the dash shot keeps its 2x rise and half-speed taps, with speed marks.
Concept sources: `guidance/unbound - movement.csv` rows "only jet, apply force that cancels gravity (used to hover)" and "direction + 2x jet, dash in that direction (short burst, less energy-efficient but more punch)". The dash cost is `guidance/under-playtest-dash-energy.md`, parked for playtesting; the video shows the table at render time and changes nothing. A dash's overcharge lasts `dashOverchargeNs` = cost / regen (`unbound/kinematics/suit.hpp:143`; medium 1400 / 750 per s = 1866.7 ms, `unbound/common/suit/suits.hpp:61–63`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Waits for: `PLAN-lesson-cards-holds.md` merged. This plan uses its line lists, `hold_ms`, `marks` and the new tagline and summary heading.

This is part 2 of 2. Part 1 is `PLAN-lesson-cards-holds.md`.

## Goal

Video 06 "jetting" reads at a comfortable pace:
- every shot ends on a held frame long enough to read its three-line texts;
- the first shot shows the disc jump's blast;
- the disc-jumpers look ahead instead of at the roof;
- the hover, ground-effect and dash shots show fair comparisons: the hover from a plain jump, both ground-effect suits in the same state, and the dash jetter paying the dash's full price including the lost regeneration.

## Scope

- In (all in `tools/capture/advent/06/`):
  - `dir.sh`:
    - a forward aim after every disc jump;
    - two new scenes `s1_big` and `s2_big` with 1500 ms jets for the big shots, and their checks;
    - the big captures retimed.
  - `rest.sh`: scenes 3, 4 and 5 rewritten, their checks, the captures retimed. The `# ISSUE 26-12-11-05` line is removed.
  - Tracks:
    - `s1_big.track.ubd` (speed keys);
    - `s2_big.track.ubd` (new pose);
    - `s3_orbit.track.ubd` (orbit start);
    - `s4_static.track.ubd` (new pose);
    - `s5_look.track.ubd` (follow radius 28 m).
  - `lesson.json`: windows, holds, marks, the new texts, the summary row.
  - `SCENES.md`: every changed scene, check, capture, camera, window, fact and still.
  - Delete `docs/issues/low-26-12-11-05-lesson06-dash-note-claims-more-than-shown.md`. The developer wrote the new dash note, which meets its "developer accepts" criterion, and its one code link goes with the `rest.sh` line.
- Out:
  - any C++, `config.sh`, `scene_lib.sh` or `lesson.py` change;
  - grid tile scenes' timing and the grid cameras (`s1_grid`, `s2_grid`);
  - `s1_static` (unused, left as is);
  - ISSUE 26-12-11-04 (grid rows start out of step) and ISSUE 26-12-10-03.

## Current state

- `dir.sh` (read for this plan):
  - opener `look:90,0@0 jump@0 look:90,-89@380 aim_point:<roof centre>@380 fire@400 look:90,0@440`;
  - tiles `tile_keys <tile> <A>` hold 1000 ms;
  - `s1_big` captures scene `s1_fu` through `s1_big.track.ubd` (`follow @0 0 eye 1500,-6000,2500 at 0,5000,-1500 fov 70`, `speed @0 200`, `speed @3740 100 ramp 500`) over 0–5300, with `config_simple`;
  - `s2_big` captures `s2_rd` over 1850–3200 with a fixed pose.
- `aim_point` is level and latest-wins and stays active after the shot (`tools/scene_viewer/scene_script.hpp:202–205`, `aimPointForTick` 829–834). The drawn arm aims at `aim_target`: still `s1_big_2700.png` shows the light's launcher arm pointing back down at the roof while it jets. No action clears an aim point; a later `aim_point` replaces it.
- `rest.sh`, its tracks, `lesson.json` and `SCENES.md` are as described in `SCENES.md` today: scene 3 is a jet-climb to a stop over the flag, scene 4 has staggered jumps, scene 5 has a 1520 ms jetter. The ISSUE 26-12-11-05 link is in `rest.sh` above the `s5_dash` capture.
- Helpers (`scene_lib.sh`): `scene06_run NAME ARGS…`, `scene06_expect`, `scene06_expect_trace`, `scene06_capture NAME SCENE TRACK FROM TO HUD SIZE CONFIG`. A capture and a scene may share a name (replays are `<scene>.replay.ubd`, captures `cap_<name>`/`<name>.mp4`).
- Track grammar (`shell/camera_track.hpp:75–82, 136–166`, quoted in `PLAN-advent-06-rest.md`'s history): `pose`, `follow @ms <id> eye <r,f,u> at <r,f,u> [fov]`, `orbit @ms [smooth ms] <id> radius height rate [phase] [fov]`, `speed @ms <percent> [ramp ms]`. A ramp runs over scene time from its key.

## Design

All numbers come from probes `advent06-reshoot-1` (BASE `742da9c`) and `advent06-reshoot-2` (BASE `7583604`, cumulative patch), output in `probes/advent06-reshoot-<n>/output.txt`. Every sanity line passed:
- `dir.sh`'s `s1_fu` and `s2_rd` lines, `rest.sh`'s scene 3–5 lines and the round-1 hover lines reproduced exactly;
- `s1_fu` with the forward aim reproduced its line, so the aim moves no body;
- the dasher's landing line is unchanged by the new aims and the longer jet;
- the scene 5 follow-camera geometry reproduced probe `learn06-stage-10` within 0.01.

Times are scene ms on the trace's 10 ms grid. Every production command below is the probe's command.

### Forward aim after the disc jump

Append to `dir.sh`'s `opener`: `--do aim_point:-183034,9512623,150000@440`. That is a point 10 km straight ahead (yaw 90 is +y) of the south roof, so the aim is within 0.5° of level forward for the whole flight; latest-wins replaces the roof aim from 440. Scene 5 gets the same for both agents (yaw 0 is +x): `--do aim_point:9809000,-492377,130000@440 --do 1:aim_point:9809000,-482377,130000@440`.

All 26 tile checks of `dir.sh` stay as they are: the aim changes no physics (sanity above). If one fails, stop and report; do not re-measure.

### Scene `s1_big` (new, `dir.sh`)

The `s1_fu` command with the forward aim and `tile_keys fu 4240` at 1500 ms instead of 1000, `--until 5900`. Check:
```
scene06_expect_trace s1_big "agent 0 0 -187875 -476633 191188 -949 14304 361 $s1_tail_big"
```
with `s1_tail_big='500 0 105 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0'` (trace at 5740, the jet end; round 1 row `S1 fu at5740`).

`s1_big.track.ubd`: normal speed through the jump and the blast (fire 400), 2x for the climb, normal from the apex:
```
# s1_big.track.ubd: scene 1, the merc light's disc jump (blast at normal speed) and its forward-up jet, from
# behind and above; the climb at double speed, back to normal speed at the apex (4240).
follow  @0 0 eye 1500,-6000,2500 at 0,5000,-1500 fov 70
speed   @800 200 ramp 200
speed   @3740 100 ramp 500
```
Capture `s1_big`: scene `s1_big`, track `s1_big`, 0–5840, `keys`, 1536x1080, `config_simple`.

Expected raw length, from the ramp rule the scene 5 capture confirmed (a ramp lasts its scene span over the mean speed):

| scene span | speed | raw ms |
|---|---|---|
| 0–800 | 100 % | 800 |
| 800–1000 | ramp up | 133 |
| 1000–3740 | 200 % | 1370 |
| 3740–4240 | ramp down | 333 |
| 4240–5840 | 100 % | 1600 |
| plus one frame | | about 4252 |

The fast span is raw 800–2640 (rounded to 10 ms).

### Scene `s2_big` (new, `dir.sh`)

The `s2_rd` command with the forward aim and `tile_keys rd 2150` at 1500 ms, `--until 4300`.
- It touches the roof at 3430 (A + 1280) and slides to a stop. It takes 182 armour of impact (1377 → 1195); the damage flash is part of the shot.
- Check (trace at 3650; round 1 row `S2 rd at3650`):
  ```
  scene06_expect_trace s2_big "agent 0 2 -173270 -488348 113031 13419 -339 -279 1195 0 507 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0"
  ```
- `s2_big.track.ubd`: the old eye direction (azimuth 251.6°, 13.6° below the target), refit to the longer path (round 1 `FIT S2BIG`, every point 1850–3700 inside ±0.8 horizontally and −0.6..+0.8 vertically, agents 63–75 px at 1080). The old pose fails: points reach −1.02, under the key caps.
  ```
  # s2_big.track.ubd: scene 2, the deep medium's down-right jet from a fixed eye behind-left of the dive and
  # below it, through its landing on the roof.
  pose    @1850 eye -187595,-516908,114548 at -177990,-488086,121870 fov 70
  ```
- Capture `s2_big`: scene `s2_big`, 1850–3650, `keys`, 1536x1080, `config`. Raw about 1816.

### Scene 3, hover (`rest.sh`, `s3`)

```
--mode ctf --ego-team 1 --suit heavy --name "core heavy" --body-color 55CDEB --effect-color 35B6A4
--spawn-xy -177553,-486000 --until 6400
--do look:90,0@0 --do move:f:1730@0 --do jump@1270 --do jet:8000@1730
```
- The heavy runs 9.6 m toward the inner edge. Run-only, it leaves the roof at 1370 (y −475305). So it jumps at 1270, 100 ms before the edge.
- At the apex 1730 (1.05 m above the roof, y −471518, over the gap) it lets go of forward and holds jet alone.
- The hover brakes it: 9.9 m/s at 1730, 0.24 m/s at 3730. It stops at 4130, 1.14 m above roof height and 1.0 m from the flag stand (ctf puts the flag there).
- It hangs still, with no drift, until its energy is empty at 6040, then starts to fall.
- Energy: 3990 at 1730, 2026 at 3730 (about 980/s while braking), then 1587 at 4230 to 267 at 5730 (880/s still).

Checks:
```
s3 at 4130: agent 0 1 -177553 -462357 114174 0 48 12 3500 500 1676 4 mortar 5 grenade 0 0 0 0 0 0 0
s3 at 6040: agent 0 1 -177553 -462357 114174 0 0 0 3500 500 0 4 mortar 5 grenade 0 0 0 0 0 0 0
s3 digest:  final agent="core heavy" alive=1 armor=3500
```

`s3_orbit.track.ubd`:
- The `pose` stays. Round 1 `OLDPOSE S3SIDE_486000 ok=1`: every point 0–6540 is inside ±0.8 and −0.6..+0.8, agents 74–75 px.
- The orbit starts at 3730, as the heavy comes to rest, and runs through the whole still hover (about 2.3 s, about 105° at −45°/s), so the hover fan shows.
```
# s3_orbit.track.ubd: scene 3, from east of the gap, 10 deg down: the core heavy's run, jump and braking glide
# to a stop over the flag stand; as it comes to rest, a push-in to an orbit 8 m out and 4.6 m up that swings
# toward its back through the whole hover.
pose    @0 eye -144315,-470671,114511 at -177553,-470671,108651 fov 70
orbit   @3730 smooth 800 0 radius 8000 height 4600 rate -45 phase 0 fov 70
```
Capture `s3_hover`: 0–6050. Raw about 6066.

### Scene 4, ground effect (`rest.sh`, `s4`)

```
--mode tdm --ego-team 1 --suit medium --slot 3 --name "core medium" --body-color 55CDEB --effect-color 35B6A4
--spawn-xy -172072,-439369 --until 3260
--agent "suit=medium,team=2,x=-163353,y=-439369,yaw=0,slot=3,name=deep medium,body=F0783C,effect=F2C14E"
--do look:0,0@0 --do jump@0 --do 1:jump@0 --do 1:move:f:300@0
--do jet:2000@560 --do thrust_z:u:2000@560 --do 1:jet:2000@560 --do 1:thrust_z:u:2000@560
```
- Both jump at 0 and reach their apex together at 460, 1.055 m above the roof.
- J = 560 is 100 ms after the apex. Both are then 1.00 m above roof height with the same vertical speed, and the deep medium is 1.25 m past the roof's +x edge (the porch roof 9 m below).
- Both jet + up for 2000 ms. Climb from J:

  | after J | 0.5 s | 1 s | 1.5 s | 2 s |
  |---|---|---|---|---|
  | core medium (over the roof) | 0.6 m | 2.7 m | 5.5 m | 9.1 m |
  | deep medium (past the edge) | 0.0 m | 0.8 m | 2.3 m | 4.7 m |

Checks (at 2560):
```
s4 at 2560: agent 0 1 -172072 -439369 123158 0 0 7876 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s4 at 2560: agent 1 2 -154101 -439369 118748 3640 0 5412 1500 500 7 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s4 digest:  final agent="core medium" alive=1 armor=1500
s4 digest:  final agent="deep medium" alive=1 armor=1500
```
`s4_static.track.ubd`: same direction as before (azimuth 270, 12° down, fov 60), refit to the new paths plus the roof centre and edge. Round 1 `FIT S4_J560`: 23.0 m, agents 103–124 px. The old pose fails, with points at −0.70, under the caps.
```
# s4_static.track.ubd: scene 4, from south of the north roof, 12 deg down: the core medium over the roof
# (left) and the deep medium past its edge (right) jump together and jet straight up together.
pose    @0 eye -163104,-461866,123839 at -163104,-439369,119057 fov 60
```
Capture `s4_ground`: 0–2600. Raw about 2616.

### Scene 5, dash (`rest.sh`, `s5`)

The current command with two changes:
- the forward aims above;
- the jetter's `--do 1:jet:1520@2150` becomes `--do 1:jet:2020@2150`: from its first tap until the dasher's overcharge ends at 2300 + 1866.7 = 4166.7, rounded up to 4170.

The `--do` order: the current list with the two aim actions after each agent's `look:0,0@440`.

Measured (round 1 and 2):
- The jetter is empty at 4140, so the blink outlasts its energy by about 27 ms.
- The dasher leads by 4.8 m at A + 500, 8.7 m at A + 1000 and 9.4 m at A + 1500. It lands 43.3 m out at 4810, unchanged.
- The jetter passes the dasher's x between 5000 and 5050, is 3.2 m ahead at 5350 and 0.5 m above the ground there, and lands at 5440, 56.7 m out.

Checks:
```
s5 at 4810: agent 0 1 -148230 -491497 94487 17753 -348 457 1188 0 988 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s5 at 5350: agent 1 2 -136932 -478135 92351 23431 6171 -6414 1209 0 847 3 disc_launcher_m 4 grenade 0 0 0 0 0 0 0
s5 digest:  hits source="core medium" target="core medium" count=2 damage=812
s5 digest:  hits source="deep medium" target="deep medium" count=2 damage=791
s5 digest:  final agent="core medium" alive=1 armor=1188
s5 digest:  final agent="deep medium" alive=1 armor=1209
```
`s5_look.track.ubd`:
- The follow eye moves out from 24 m to 28 m, keeping the 20° angle (up = 28000 · tan 20° = 10191). This is the smallest of 24/28 m that keeps both agents inside ±0.8 and −0.6..+0.8 from 2150 to 5350 (round 2 `FRAME r=28000 window=2150..5350 ok=1`).
- At 5350 the landed dasher is at x −0.74.
- The speed keys stay.
```
# s5_look.track.ubd: scene 5, the camera travels beside the jetter (deep medium, far lane) from the
# south, so the dasher (core medium, near lane) pulls away to the right and the jetter later passes it;
# the disc jump at double speed, the two jet taps at half speed, the race at normal speed.
follow  @0 1 eye 28000,3000,10191 at 5000,4000,1000 fov 60
speed   @0 200
speed   @1650 100 ramp 200
speed   @2050 50 ramp 100
speed   @2550 100 ramp 100
```
Capture `s5_dash`: 0–5350. Raw about 4956: the measured 4716 for 0–5110, plus 240 at 100 %.

Speed spans in raw ms (the breakdown in `SCENES.md`):
- fast 0–958, covered from `in_ms` 100: 100–960;
- slow 1158–2224, rounded: 1160–2220.

### `lesson.json`

Every segment keeps its kind, file and `point`. `in_ms` stays 100. Splits' `out_ms` is the capture's measured raw length (floored ms, recorded in `SCENES.md`).

| # | segment | hold_ms | body | note | marks |
|---|---|---|---|---|---|
| 1 | split `s1_big.mp4` | 1500 | `["jet + direction:", "apply force", "in that direction"]` | `["simplified controls:", "one key for", "jump, jet and up"]` | fast 800–2640 `"x2"` |
| 2 | grid up | 1000 | as #1 | `"nine ways up"` | — |
| 3 | split `s2_big.mp4` | 1500 | as #1 | `["advanced controls:", "individual keys for", "jet, up and down"]` | — |
| 4 | grid sideways | 1000 | as #1 | `"eight ways sideways"` | — |
| 5 | grid down | 1000 | as #1 | `"nine ways down"` | — |
| 6 | split `s3_hover.mp4` | 1000 | `"only jet, no direction: you brake to a stop and hover"` | `["energy burn depends", "on required force"]` | — |
| 7 | split `s4_ground.mp4` | 1500 | `["jet into a surface:", "reflected jets push"]` | none | — |
| 8 | split `s5_dash.mp4` | 1500 | `["jet (x2) + direction", "a burst of speed", "but at a cost"]` | `["cyan shell shows", "overcharged state", "(more about that later)"]` | fast 100–960 `"x2"`, slow 1160–2220 `"x0.5"` |

- Grids keep `duration_ms` 1000.
- Summary: the ground-effect row's body becomes `"near a surface: get pushed back"` (31 characters, 569 px at 38 px, within 52 and 1000). The other rows are unchanged.
- `summary_ms` 6000, `kicker`, `title`, `points` and `logo_from` are unchanged.
- Text fit (measured with `lesson.text_width`): the widest body line is "reflected jets push", 260 px; the widest note line is "(more about that later)", 279 px; both within 328. The longest panel (segment 1: keyword 2 lines, body 3, note 3) ends at baseline 532, within 1040.
- Expected segment lengths in ms: 1: about 4152 + 1500; 2, 4, 5: 2000 each; 3: about 1716 + 1500; 6: about 5966 + 1000; 7: 2516 + 1500; 8: about 4856 + 1500. In total about 32 s of scenes, against 19.5 s today.

### Blast radius

- No Bazel target and no header.
- 10 files in `tools/capture/advent/06/`: `dir.sh`, `rest.sh`, five tracks, `lesson.json`, `SCENES.md`. Plus one deleted issue file.
- About 60 coder turns. The captures need a display.

### Derived data

- The captures and `generated/advent/final/06.mp4` are regenerated; they are untracked.
- The scene checks pin today's kernel: a movement change stops `dir.sh`/`rest.sh` with an `expected` line.
- Playtest steps P-REP-67, 68 and 69 describe the old footage; P-REP-71 below replaces them (the orchestrator retires them).

## Acceptance criteria

- `dir.sh`:
  - the opener ends with the forward `aim_point` at 440;
  - scenes `s1_big` and `s2_big` run with the commands above and pass their checks;
  - all old tile checks pass unchanged;
  - `s1_big` and `s2_big` capture from the new scenes with the windows above.
- `rest.sh`: scenes 3–5 run the commands above and pass every check listed before the first capture; the captures use the windows above; no `ISSUE 26-12-11-05` line.
- The five tracks hold exactly the key lines above.
- `lesson.json`:
  - matches the table;
  - `python3 tools/capture/advent/lesson.py 06 --dry-run` exits 0;
  - the render exits 0 and its printed length equals `expected_length_ms`.
- `SCENES.md`:
  - scenes, checks, captures with their measured raw lengths, cameras, lesson windows, holds and marks;
  - facts: hover stop 1.0 m from the stand and still for 1.9 s; climbs 9.1 m against 4.7 m; the dash leads by up to 9.4 m, the same-price jet passes after about 2.9 s and lands 56.7 m out against 43.3 m;
  - the stills below, each with what it shows.
- Stills from the captures (`ffmpeg -ss`; raw ms):
  - `s1_big` 450: the disc blast at the light's feet on the roof;
  - `s1_big` 3500: the light's launcher arm pointing ahead, not down;
  - `s2_big` 1500: the landing on the roof, the agent above the key caps;
  - `s3_hover` 1900: the heavy over the gap after its jump;
  - `s3_hover` 3500: almost still over the flag stand, JET lit alone;
  - `s3_hover` 5500: the orbit behind it with the hover fan;
  - `s4_ground` 600: both just above roof height, JET and UP lit;
  - `s4_ground` 2500: the left one clearly higher;
  - `s5_dash` 1350: half-speed tap;
  - `s5_dash` 3000: the dasher ahead;
  - `s5_dash` 4900: the jetter just past the landed dasher, both in frame.
- Stills from the render (`generated/advent/final/06.mp4`):
  - the title card;
  - one held end frame of a grid (nine tiles still);
  - segment 1 with the "x2" mark during the climb;
  - segment 8 with "x0.5" during the taps;
  - the summary card.
- **Framing fallback** (no question needed): if the `s1_big` 450 still shows no blast in frame, record it in `SCENES.md` and leave the track as specified. The critic and the playtest decide; the blast's framing was not measured.
- No file outside `tools/capture/advent/06/` changes, except the deleted issue file. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills and the render are the review material.

## Playtest steps

P-REP-71 (video 06 reshoot): with a display, from the repo root run `tools/capture/advent/06/dir.sh`, `tools/capture/advent/06/rest.sh`, then `python3 tools/capture/advent/lesson.py 06`. Watch `generated/advent/final/06.mp4` at 1080p.
- **Correct:**
  - the first shot shows the disc blast under the light, then the climb with "x2" top-right;
  - the light's arm points ahead;
  - every shot ends on a still frame long enough to read its panel; the three grids freeze with all nine outcomes visible;
  - the heavy runs, jumps, coasts over the gap, brakes to a stop over the flag and hangs there while the camera circles it and the fan shows;
  - in the ground-effect shot both jump and jet together, and the one over the roof rises about twice as high;
  - in the dash shot the dasher pulls ahead, then the jetter passes it as it comes down and the picture freezes before the jetter lands; "x2" shows during the rise and "x0.5" during the double tap;
  - the title reads "in Unbound" under the end of "today we learn about".
- **Wrong:**
  - the arm still pointing at the roof;
  - a hold that cuts before a text can be read;
  - the deep medium in scene 4 rising as high as the core one;
  - a speed mark showing at normal speed.
- **Over-corrected:** holds so long that the video stalls (any hold over 2 s).

## Sequencing

1. `dir.sh`:
   - the forward aim;
   - scenes `s1_big` and `s2_big` and their checks;
   - the capture lines;
   - `s1_big.track.ubd`, `s2_big.track.ubd`.

   Run `dir.sh`: all checks pass, captures written.
2. `rest.sh` scenes 3–5, checks, captures and the three tracks; drop the ISSUE line and delete the issue file. Run `rest.sh`.
3. Measure the raw lengths (ffprobe), then `lesson.json`. Render with `lesson.py 06`.
4. `SCENES.md` and the stills.

Each step leaves the tree green (no target). Starts after part 1 merges; it shares no file with it.

## Out of scope / follow-ups

- ISSUE 26-12-11-04 (grid rows start out of step): the held grid ends show every tile's own last frame, so the comparison holds; the moving start offset remains that issue.
- The scene 1 blast framing is unmeasured (see the fallback).

## Open questions

None.

## Ready checklist (planner)

- [x] No public function.
- [x] Every number has a source: probes `advent06-reshoot-1`/`-2` (sanity MATCH in every row), `dashOverchargeNs` and the medium row, `lesson.text_width` for the text fit, the ramp rule checked against the measured `s5_dash` length.
- [x] Current state cited from `dir.sh`, `rest.sh`, the tracks, `scene_script.hpp` and the stills.
- [x] Every manoeuvre and camera premise carries a probe result. The exception is the blast framing in `s1_big`, which has a recorded fallback.
- [x] P-REP-71 is free (P-REP-70 is part 1); all times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge; no Bazel target.
- [x] Blast radius filled in; 10 files, one directory.
- [x] No simulation change.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
