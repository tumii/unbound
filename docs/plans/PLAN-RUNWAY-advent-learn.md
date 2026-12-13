# PLAN-RUNWAY-advent-learn: the advent learning series (videos 06–11), setup, order and what is left

Status: runway (not implementable; no coder reads this as a task)
Backlog source: the developer's brief in the planning session of 2026-12-10 (no backlog file); this runway is its record.
Owner: planner + developer. The orchestrator may tick the "Pieces" table's status column; everything else is the planner's.

The handover between planner sessions for the learning videos. A planner reads it before writing a `PLAN-advent-learn-*` or `PLAN-advent-NN-*` plan for videos 06–11. A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as pieces land and is deleted when 11 is accepted.

## The series

Six short videos, one mechanic each, "learning nuggets" in the advent look. Numbers and logo start colours (developer: 06–11; colours continue the faction cycle of `tools/capture/advent/ASSEMBLY.md`, 02 `core.effect` … 05 `deep.player`):

| NN | topic | `logo_from` | storyboard |
|---|---|---|---|
| 06 | jetting | `merc.effect` | below, decided |
| 07 | skiing | `merc.player` | below, decided; stage measurements open |
| 08 | arm slot | `core.effect` | later session |
| 09 | target laser | `core.player` | later session |
| 10 | weapon slots | `deep.effect` | later session |
| 11 | spawning, roles and VGS | `deep.player` | later session |

The batch-1 runway's "video 06 Nikolaus" no longer holds number 06 (developer).

## Where the series runs

- On `main`, in the normal loop. The scenes are scripted `scene_replay` runs on the current kernel; no playtest replay is used, so the batch-1 branch rule (`PLAN-RUNWAY-advent-videos.md`, phase B) does not apply to 06–11.
- Each scene script checks its digest (and trace lines where a timing matters) before capturing and stops with `<script>: scene: expected '<line>'`, as `tools/capture/advent/05/feature.sh` does. A later sim change that moves a scene shows up there and is re-tuned in a plan of its own.
- Scripts and tracks: `tools/capture/advent/NN/`. Intermediates: `generated/advent/NN/` of the checkout. Finals: the main checkout's `generated/advent/final/NN.mp4`.

## The learning-video template (every video 06–11)

Order of clips; every join after the logo is a `fade_ms` fade through black, as in batch 1:
1. **Logo**: the still logo fading from `logo_from` to the unbound green (`make_logo_anim.py --still`, timing `logo_ms`/`logo_hold_ms`/`logo_fade_ms` of `series.json`).
2. **Title card**: three lines in the logo lettering (`tools/logo/make_title.py`, lowercase only):
   - kicker `today we learn about`: tagline size, centred, above the title. It is wider than a short title such as "jetting", so a left-aligned kicker would hang off-centre;
   - title (e.g. `jetting`): title size, centred;
   - tagline `in unbound`: right-aligned under the title, as in batch 1.
   The kicker is new in `make_title.py` (piece L-compose). Shown for `title_ms`.
3. **Points**: one or more scenes per teaching point, each in the **split view**:
   - the video area is the left four fifths, 1536 × 1080, captured at that size (`--capture-size 1536x1080`; the capture flag takes any even size, `src/unbound/app/replay_capture.hpp`);
   - the info column is the right fifth, x 1536–1920, black, and shows **only the current point** (developer: per scene, not accumulated):
     - counter `n / N` (24 px, grey #808890);
     - keyword (40 px bold, unbound green `#8fd6a0`, `make_logo.GLOW`);
     - body (30 px, white), and an optional sub-note under it (26 px, #b0b8c0) naming what the viewer sees ("left: …, right: …");
     - plain font: `sans-serif` through fontconfig (Noto Sans on the developer's machine), drawn as SVG and rasterised with `rsvg-convert`, like the title cards. The logo lettering stays on the title card only (developer).
   - A **grid** fills the video area with 3 × 3 tiles of 512 × 360, the info column unchanged. Tiles are captured at 1024 × 720 with HUD `no` and scaled down. A tile can be the logo's capital `U` on black instead of a capture.
4. **Summary card**: full screen, 2 s (developer: too short to read everything, long enough to pause on). The heading `<topic> in unbound` sits centred at the top. Under it, **one row per point** (keyword left in green, body to its right in white, thin rules between rows). Rows, not columns: probe `learn-layout-1` rendered both, and the five-column version wrapped every body to 3–5 lines (`generated/probe/learn-layout-1/summary_rows.png`, `summary_columns.png`, BASE `c5a836c`). Body lines must end inside the 160 px side margins. The 38 px dash body overran the right margin at x 1848 against the 1760 limit, so row bodies are kept to about 50 characters.
5. **Ad card**: `make_ad.py` with the `series.json` text, for `ad_ms` (developer: yes, every learning video ends on it).

The per-scene column at 30 px holds a six-line body with room to spare (`content.png` of the same probe: text ends at y 610 of 1080).

### Keys overlay

The big shots show the `keymap` HUD element (the key caps UP, JUMP, DOWN, SKI, FWD, LEFT, BACK, RIGHT, JET, FIRE, RELOAD, MARK, `render/keycaps.hpp` `keymapCaps`) lit by **the followed agent's** inputs.
- In a replay the caps light from the followed agent's recorded inputs: `ReplayReader::inputsAt`, `SessionView::replay_inputs`, `app::followedReplayKeys`, `HudState::keymap_followed`. That works in first person, third person and under a capture track.
- One-tick edges (jump, dash, fire, reload) are held 150 ms; held levels such as jet are shown as recorded.
- Captures carry the element with the advent HUD set `keys` (`tools/capture/advent/config.sh`).
- Cap labels come from the capture config's bindings, so a scene can be captured under the simplified or the advanced scheme (`docs/KEYS.md`, first-start wizard; `PLAN-advent-06-dir.md` writes both config dirs).

## Video 06: jetting (storyboard, decided)

Concept source: `guidance/unbound - movement.csv` rows "direction + jet, apply force vector in that direction", "direction + 2x jet, dash in that direction (short burst, less energy-efficient but more punch)", "only jet, apply force that cancels gravity (used to hover)", and the remark "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions". Dash cost: `guidance/under-playtest-dash-energy.md`, still under tuning. The suit table now says 600 / 1400 / 3200, light / medium / heavy (`unbound/common/suit/suits.hpp`), and the video shows whatever the table says at render time.

Game rules the scenes rely on (code, read for this runway):
- A directed jet accelerates along the unit vector of (walk direction, `thrust_z`), at `thrustAccel(suit) * jetGroundEffectGain(d)` (`physics/agent_drive.hpp` `jetThrust`).
- Jet with no move key and no up/down is a hover: gravity cancelled, the rest of the thrust brakes the velocity to zero (`kinematics/jet_hover.hpp`). A still hover lasts about 2.0 s light, 2.65 s medium, 4.5 s heavy (`docs/status/simulation.md`).
- Ground effect: gain `1 + (1 - d/3000)^2` for clearance d < 3000 mm along the reversed thrust, so up to 2× at contact, 1 beyond 3 m (`unbound/kinematics/jet_ground_effect.hpp`). Walls count too: the cast runs against the thrust, whatever its direction.
- Dash: the jet key pressed again within 300 ms of its last press, with a direction held (`input/keymap.hpp` `dash_double_tap_window`). In a scene script, `dash@ms` sets `dash_pressed` directly and needs a held `move` (`tools/scene_viewer/scene_script.hpp` `k_dash`).
- Scene grammar: `jet:<ms>`, `thrust_z:u|d:<ms>`, `move:f|b|l|r:<ms>`, `jump`, `look:<yaw>,<pitch>`, `fire`, `dash`. Held kinds overlap, so `move:f` and `move:l` at once are a diagonal (`inputForTick` contract). `jet` alone is a hover.

**Stage:** `katabatic_t2`, the team-1 base. The generator (`maps/katabatic_t2_source/gen_katabatic_t2.py`) writes manifest coordinates, and the manifest's `"rotate_quarter_turns": 3` turns the baked map so that world (x, y) = manifest (y, −x) (`world/map_compile_lib.hpp` `rotatePointQuarterTurns`). Scene scripts take world mm. In world coordinates (measured, probe `learn06-stage-2`):
- flag stand (−177553, −463373), z 96036 (the base plate); base yaw 180.05°;
- south roof: flat top x −192.0..−174.0 m, y −498.4..−476.4 m, centre (−183034, −487377);
- north roof: flat top x −181.1..−163.1 m, y −450.4..−428.4 m, centre (−172072, −439369);
- both tops at z 113036, 17 m above the plate; their inner edges face the stand across about 26 m. The yaw from the south roof toward the north roof is 90 (yaw 0 = +x, left = yaw + 90°, confirmed by the runs).
- Both roofs behave identically: the same run from either roof, each facing the other, ends at the same point (difference 0, 0, 0). So "left" and "right" roof follow the static camera's background alone, chosen on a still in L-06-dir.

**Disc jump** (the opener of scenes 1, 2 and 5): jump at 0, then fire a disc at the roof point under the spawn: `look:<yaw>,-89` plus `aim_point:<spawn x>,<spawn y>,113036` at F − 20 ms, `fire@F` with F = 400, then `look:<yaw>,0@F+40`. The jet starts at the apex of the blast-boosted rise. A plain `look:<yaw>,-89` without the aim point lands the disc off-centre and drifts the jumper back and to the left: the medium by 8.8 m, the light by 57 m. Measured (`learn06-stage-3`, G rows):
- medium: apex 15.7 m above the roof at 2150 ms, drift 0.6 m, damage 670 (its shield and some armour);
- light: apex 75.3 m above the roof at 4240 ms, drift 4.2 m, damage 500 (its whole shield). The developer keeps this big jump for scene 1, with the static camera looking diagonally down so the ground stays in view behind the movement. Fire times after 820 ms throw the light sideways at 8–35 m/s instead of up, so no fire time gives it a low straight jump.

Points (N = 4; the info column's counter runs 1/4 … 4/4):

| scene | point | shots | info body (draft, final text lives in the video's lesson file) |
|---|---|---|---|
| 1 | 1 directional jetting | merc light on the left roof: the full disc jump, then 1 s of jet forward + up, third person with keys; the same second again from the static camera, elevated over the right roof. Then a 3 × 3 grid of the nine **up** directions | "jet + direction: push that way and up". Captured with the **simplified** scheme's bindings, so the UP and JET caps both name Mouse Right |
| 2 | 1 directional jetting | deep medium, the jump cut: one big shot of down + right with keys; then a 3 × 3 grid of the eight **horizontal** directions, centre tile the `U` on black; then a 3 × 3 grid of the nine **down** directions | "add up or down: all 26 directions, pure sideways and straight down too". Advanced bindings |
| 3 | 2 hover | core heavy jumps off the south roof's inner edge into the gap between the buildings, jets forward and up, then lets go of the keys and hovers to a stop over the flag stand; an orbit camera shows the thruster fan | "only jet: cancels gravity and brakes you to a stop" |
| 4 | 3 ground effect | core medium jets up from one roof; deep medium jumps off the other roof's edge so no surface is below and jets up the same way; one static shot shows the height difference | "jet close to a surface, ground or wall: it pushes back, so you climb higher" |
| 5 | 4 dash | two mediums disc-jump at the same moment from the two roofs; at the apex one jets horizontally, the other dashes in the same direction on a parallel lane; a static camera above shows the dash pulling ahead first and the landing ranges | "double-tap jet + direction: a burst of speed for a lot of energy" |

Rules fixed for the scene plans:
- **Grid tile order mirrors the keys:** top row forward (W), bottom row back (S), left column left (A), right column right (D), centre no horizontal key. Every tile uses the same static camera and the same scene times, from the jet start for about 1 s.
- **Grids show no keys overlay** (it does not read at 512 px). The big shots do.
- **Scene 5 is a same-energy comparison** (developer). The jetter burns exactly the energy the dasher spends, its two jet taps included. The body text states whatever the result is; it does not promise "similar".
- **Dash on the keys overlay:** the script presses jet twice as a player would (second press inside 300 ms) and sets `dash@` on the second press, so the JET cap blinks twice. The first tap's short thrust is real and is part of the dasher's spent energy.
- **Factions:** merc light, deep medium, core heavy, core medium. Teams 1 and 2 draw as CORE and DEEP in `tdm`. MERC is team 0, so ffa/roam or an `--agent body=`/`effect=` override. L-06-dir settles which, with the merc light's look checked on a still.
- **Summary rows (4):**
  - "directional jetting": "jet + direction (+ up or down): 26 directions";
  - "hover": "only jet: cancels gravity and brakes you to a stop";
  - "ground effect": "jet close to a surface: it pushes back";
  - "dash": "double-tap jet + direction: a costly burst of speed" (summary bodies hold at most 52 characters, `PLAN-advent-learn-compose.md`).
- **Length:** about 35 s, estimated as logo 2.0 + title 1.5 + scenes 5.5 / 4.5 / 6 / 4 / 4 + summary 2 + ad 4 − fades.

### Stage measurements (L-06-stage)

Probes `learn06-stage-1` … `-4`, all at BASE `3aab0e1`, run through `scene_replay --mode tdm --map katabatic_t2` traces, with a team-2 bystander standing at (−240000, −463373). Output is in `probes/learn06-stage-<n>/output.txt`. Round 1 used manifest coordinates and measured the wrong place, so none of its numbers count. Rounds 2–4 pass every sanity line: jump hang 920 ms, both roof centres at z 113036, and each later round reproducing an earlier round's row. A scene plan re-runs its own script and pins the lines it cuts on (`expect`/`expect_trace`), so these rows are the starting point, not the contract.

- **Directions** (`learn06-stage-4`, C2 rows): aimed disc jump at F = 400 on the south roof centre, yaw 90, `jet:1000` plus the keys from the apex. Every tile carries the apex's residual drift: about (−0.3, +0.2) m per second for the medium and (−0.6, +0.9) m for the light, in (fwd, left).
  - Medium, apex 15.7 m above the roof at 2150 ms. At 1000 ms:
    - pure horizontal tiles have moved 6.3–7.0 m and dropped 5.0 m;
    - straight down drops 11.7 m with 4.0 m of clearance left;
    - the diagonal down tiles drop 8.9–9.7 m.
    No tile reaches roof level before 1170 ms. Up-diagonals sink about 0.3–1.2 m: the medium's thrust split along a diagonal does not cancel gravity.
  - Light, apex 75.3 m above the roof at 4240 ms. At 1000 ms:
    - straight up has climbed 5.0 m;
    - the up-diagonals climb 2.1 m (one horizontal key held) or 0.8 m (two held);
    - horizontal travel is 6.4–10.9 m.
    No light tile comes within 60 m of the roof.
- **Hover over the flag (scene 3)** (`learn06-stage-4`, K rows). The heavy starts at (−177553, −478000), 1.6 m inside the south roof's inner edge, yaw 90. Script: `jump@0`; `jet`, `move:f` and `thrust_z:u` for T = 900 ms; then `jet:7000@900` alone.
  - It stops at 2530 ms, 1.55 m short of the stand along y, 22.8 m above the stand (5.8 m above the roof).
  - It hovers there without sinking for 1.77 s, until its energy runs out at 4300 ms.
  - Stop offsets bracket the stand: T = 700 stops 5.7 m short, T = 1100 stops 3.6 m past. A scene plan may tune T between 900 and 1100 and re-measure.
- **Mortar catapult: dropped** (developer rule: a catapult only with the heavy above the impact).
  - Fired straight up with `aim_point` 200 m above the heavy, the shell lands 1.3 m away after 12.6 s, and its 0.9 m proximity fuse blows it above the heavy's head. The best side-step and jump gives only 7.6 m/s up, 12 m/s sideways and a 3.8 m peak (`learn06-stage-3`, I rows).
  - Fired down at the feet, the shell bounces 8.8 m up, flies about 98 m away and blows on the plate after 3.8 s (`learn06-stage-4`, J rows).
- **Ground effect (scene 4)** (`learn06-stage-2`, E rows): medium, `jet` plus `thrust_z:u` from rest.
  - From standing on the south roof centre it rises 1.7 / 5.0 / 13.9 m after 0.5 / 1 / 2 s.
  - From open air at roof height (−183034, −468400), with 17 m below, it rises 0.4 / 1.6 / 6.5 m.
  - Both run dry at 1990 ms. The storyboard's edge jump (rather than a mid-air start) is not measured yet; L-06-rest measures it.
- **Dash against same-energy jet (scene 5)** (`learn06-stage-4`, F2 rows). Both mediums use the aimed disc jump F = 400, with apex at A = 2150 ms. Lanes run along +x (yaw 0), side by side, 48 m apart:
  - the dasher starts at (−191000, −487377) on the south roof;
  - the jetter starts at (−180000, −439369) on the north roof.
  Scripts: dasher `jet:60@A`, `jet:60@A+150` plus `dash@A+150`; jetter `jet:1520@A` (120 tap energy plus the medium's 1400 dash cost). Both hold `move:f:4000@A`.
  - Same energy: 540 against 543 left at A + 1600.
  - The dasher is ahead from A + 200 (1.1 m against 0.2 m).
  - The dasher lands 43.1 m out at A + 2650, at z 94803; the jetter lands 35.5 m out at A + 2620, at z 95442. Both come down off the roof at about plate height.
  - Lanes along y are rejected: from the south roof the jetter lands back on its roof while the dasher drops to the plate, so the two ranges are not comparable.
- **Settled in the scene plans** (probes `learn06-stage-5` … `-7`, BASE `75d464d`):
  - Scenes 1, 2 and 5 start on the south roof. The grid cameras sit at a rear three-quarter azimuth of 292.5°, 35° down, fitted over the real poses. This replaces "elevated over the right roof", because from there the forward jet would point at the camera.
  - Colours: captures force the canonical scheme, so team 0 in `roam` is MERC. Every agent gets its faction's player and effect colour.
  - Scene 3 runs in `ctf` so the flag is drawn; T = 960 stops 0.1 m from the stand.
  - Scene 4 uses the north roof alone: the core medium on its centre, the deep medium 1.4 m past its vertical edge at J = 600.
  - Scene 5 puts both lanes on the south roof, 10 m apart; the dash lands 43.3 m out against 34.3 m, on the same energy.

## Video 07: skiing (storyboard, decided; stage not measured)

Concept source: `guidance/unbound - movement.csv` rows "on ground: only ski, omnidirectional friciton minimization, not as effiecient as directional", "on ground: direction + ski, cancel friction in certain direction, i.e. you can steer at the cost of speed", "on wall: forward + ski, wallrun/-slide (accelerate up to normal run speed, slide above)". The leaky tube is `guidance/unbound - gametypes.csv` row "routes" ("a pipe with one bottom quarter missing … if one however manages to travers that part on the top side spotting would be much harder"). No deviation or under-playtest file touches these rows.

Game rules the scenes rely on (code, read for this runway):
- **Omni ski** (ski, no direction key): the ski layer carries the body over the surface, and the only friction is `skiOmnidirectionalAccel`, `k_ski_friction_coeff` = 1 % of the tangential speed per second (`unbound/kinematics/suit.hpp`). Air drag still applies. Gravity's slope part steers the body, so a run across a slope curves downhill.
- **Carve** (ski + direction): the heading turns toward the walk direction (view-relative, projected onto the surface) at most 2 rad/s (`k_ski_heading_max_rate`). There is no friction along the heading. Speed across the heading is removed at up to `skiEdgeCap` = g/2 × (1 + 2v / 20 m/s), so g/2 at rest and 1 g at 10 m/s (`physics/ski_field.hpp` `applySkiEdge`). That lost speed is the "cost of speed" of a turn. **Speed gate:** ski + direction below `k_ski_min_speed` (8 m/s) runs on the legs (`ski_step.hpp` rule 2). A carve that climbs and slows below 8 m/s turns into running, and every carve scene starts above that speed.
- **Boost** (ski + direction + jet): the jet pushes along the walk direction (horizontal without `thrust_z`, `physics/agent_drive.hpp` `jetThrust`). While jetting, the ski layer stops bearing gravity (`physics_world.hpp` rule 6, b = 0) and the approach field is off (rule 9b). Ground effect applies near the surface (up to 2×, `kinematics/jet_ground_effect.hpp`).
- **Wall lock** (ski + forward + attach, near a structured face of 60° or more, with the view's yaw within 60° of the face's level line): `skiTickStart` rule 4. The lock rides the level line in the view's direction. **The side key toward the face climbs and the key away descends** (`skiLockSteer`; `docs/KEYS.md`). The draft's "down/up" keys are these side keys; the overlay shows LEFT/RIGHT lit.
  - The climb tilt scales with speed along the line, so a stopped rider rides level. The descent is a fixed 30° (`k_ski_lock_steer_angle`).
  - The lock's automatic jets (`skiLockAssist`) make up only what the edge cannot hold. The edge alone holds a plumb wall from 10 m/s (cap 1 g). Below that the assist drains energy and blocks regen, and on an empty pool the rider slides down (`skiHold`). So the fast rider rides free, and the slow rider bleeds energy and drops off, as the storyboard wants.
  - A jump from the lock pushes off the face (`skiLockJump`); the same wall does not catch the rider again after a jump (`docs/KEYS.md`).
  - Scene scripts set `attach` directly (`scene_script.hpp` `k_attach`); in the game the default `hold` mode attaches with ski + forward.
- **Scene grammar** as for 06, plus `ski:<ms>` and `attach:<ms>`. A scene cannot spawn with a velocity, so all speed comes from running, a slope or the jets.
- **Bindings:** every 07 capture uses the advanced (default) bindings, `config` of `scene_lib.sh`. The simplified scheme's single key jets up as well, so ski + jet there is not a horizontal boost.

**Stage (developer): a new internal map, `ubdev_ski_school`**, generated like `ubdev_carve_slope` (`maps/ubdev_ski_school_source/gen_ski_school.py`, `--check` py_test, a line in `maps/internal_maps.txt`). It bakes through `AUTO_REGISTERED_MAPS` without a genrule and stays out of `:default`. It has no quarter turn, so world equals manifest coordinates. What it must hold (the L-07-map plan sets the numbers by probe):
- **Three identical parallel valleys** along world +x. The cross-section is U-shaped and the axis falls gently (about 3°), so that each holds the following:
  - a medium that runs diagonally up the valley side at run top speed (10 m/s) and then omni-skis completes one full weave inside about 8 s of game time without crossing the ridge: up the side, swung down, across the floor, up the other side and down again;
  - every carve stays above 8 m/s for its scene.
  The ridges between the valleys are higher than any weave climbs. Scenes 1 and 2 use the middle valley; the comparison uses all three at once (developer).
- **A floating wall:** a structured box with plumb faces, at least 150 m long and 10 m tall, its bottom well clear of the ground, and away from the valleys.
- **The launch run**: the 45 % head, which spans the whole map width, also feeds the wall; there is no separate ramp (see "Stage measurements").
- One spawn zone per team; no objectives.

Points (N = 4) and the finale:

| scene | point | shots | info body (draft, final text in the lesson file) |
|---|---|---|---|
| 1 | 1 omni ski | core medium slides in from the valley head (developer: a slide, not a run, because running tops out at 8.3 m/s, under the carve gate). A short carve at the foot sends it diagonally up the left side; then it holds ski alone: the path keeps climbing, is swung down by the slope, crosses the floor, climbs the other side and comes down. First person with keys, then third person. The scene may be sped up (speed mark `x2`). Then an overhead shot of the same run, **with the path drawn as a line** | "only ski: minimal friction in all directions; you slide down the slope" |
| 2 | 2 carving | same slide-in and diagonal, ski + forward with the view fixed along the axis: the path is nearly a straight line. Repeat with ski + left and ski + right, the view fixed along the axis each time, so the heading points clearly one way; each side shot lasts only while the carve stays above 8 m/s. Then ski + forward with the view turned into scene 1's natural curve. The "travels further" claim is dropped: measured, it gains only 2 m on omni | "ski + direction: no friction along your heading; steer, and turning costs speed" |
| 3 | 3 boosting | the last setup of scene 2 (forward, the view following the curve) plus jet: a clear speed gain. Then **one overhead shot of all three valleys at once**: core medium omni, deep medium carving with the curve, merc medium boosting, all starting on the same tick, each path drawn as a line in its faction colour | "ski + direction + jet: as above, but your thrusters add speed". Note "left: omni, middle: carve, right: boost" (the order the map's valleys give) |
| 4 | 4 wall skiing | a fast medium slides off the head, jets into the floating wall at a shallow angle and locks. It rides level (first person, then a cut to third person), jumps off and jets out of view. Short repeat: locked, it climbs and descends for a moment on the side keys. Repeat level with a slower medium: the lock assist drains its energy, and when the pool is empty it slides down and drops off the bottom edge | "ski + forward at a wall: attach and stay level; steer up or down; jets hold you if you are slow" |
| finale | "... and shenanigans" | `ubdev_rolling_hills`' leaky tube: a medium at high speed enters it and runs the trial on ski + forward + jet, looping round the spiral gaps. First person, then the camera stays inside the tube looking down its axis while the medium loops on away from it, seen from behind; fade to black, then the ad | none (full screen, no info column) |

The leaky tube on `ubdev_rolling_hills` (manifest, no quarter turn, so world coordinates), axis along +x at y 601 m, z 153 m, radius 3 m:
- a closed tube from x −330 to 70 m;
- 73 open segments of 10 m from x 70 to 800 m, each a 270° arc whose missing quarter turns 45° per segment (one turn per 80 m);
- a 400 m long wedge ramp at (−550, 650, 210) m and a 1130 m half pipe at y 699 m nearby.
How the medium reaches the tube mouth at speed is a stage measurement.

Rules fixed for the scene plans:
- **Path lines** are drawn after capture, not by the game (`PLAN-advent-07-trail.md`, `tools/capture/advent/PATHS.md` once merged).
  - A path shot's track is exactly one `pose @0 … fov <deg>` key with no speed keys, captured at 60 fps and 100 %.
  - "Straight down" clamps to a pitch of −89°, with yaw 0: +x is the top of the frame and +y its left.
  - Colours are hex; the scene plan takes each faction's value from the `--body-color` it uses.
- **Finale placement:** after the summary card, before the ad: a "... and shenanigans" title card, then the clips full screen. It is the lesson file's `outro` block (piece L-07-outro).
- **Factions:** core medium is the protagonist of scenes 1, 2 and 4. In the comparison: core omni, deep carve, merc boost. Colours as in 06 (canonical scheme, per-agent `body=`/`effect=` where the mode's team colours do not give them).
- **Summary rows (4):**
  - "omni ski": "only ski: minimal friction in all directions";
  - "carving": "ski + direction: no friction along your heading";
  - "boosting": "ski + direction + jet: thrust adds speed";
  - "wall skiing": "ski + forward at a wall: ride it level".
- **Length:** about 52–57 s: logo 2.0 + title 1.5 + scenes about 9 / 12 / 8 / 12 + summary 2 + outro card 1.5 + finale 6 + ad 4, less the fades. Longer than 06; the scene plans trim it with speed marks, not by cutting a shot.

### Stage measurements (valley and wall)

Probes `ski07-valley-1`, `-2` and `ski07-wall-1` … `-4` ran on a scratch map. Their BASE is `bc5de27`, except `-4` at `7b4046b`, which reproduces `-3`. Every round passed the video 06 s4 trace line, and every later round reproduced an earlier round's trigger times. `PLAN-advent-07-map.md` builds that scratch map as `ubdev_ski_school` unchanged. The head slope doubles as the wall's launch run, so there is no separate launch slope. All runs use a medium, `roam`, ego team 0, world mm.
- **Running start: rejected.** Running diagonally up the side reaches 8.3 m/s, and at ski start the speed falls to about 7 m/s. Side carves then run on the legs out of the valley (`-1`).
- **Slide-in** (`-2`): spawn (−220000, 0), `look:0,0@0`, `ski:14000@0`. Agent 0 passes x −185000 at 4430 ms at 14.6 m/s.
  - The diagonal "kick" is `look:35,0@4450` plus `move:f:400@4450`, so K = 4850.
- **Omni** (kick, then ski alone): max y 4.2 m, crossing the axis at 7810 and 10950 ms.
- **Side carves** (from K, view along the axis): ski + right holds 1270 ms above 8 m/s, ski + left 890 ms. That is the length of those shots.
- **Curve-following carve** (`look` every 50 ms along omni's velocity, from K): only 1.95 m further than omni at +8 s, against the 5 % rule (about 5.3 m), so the "further" claim is dropped.
- **Boost:** the curve-following carve plus `jet:500@K`. At +2 s it is 1.38 × the carve's speed, max |y| 15.4 m, inside the valley.
  - Its own curve needs self-following looks: two iterations leave 4.6° between look and velocity.
  - With `jet:1000` it leaves the valley.
- **Comparison shot:** three agents at y +40000 (omni), 0 (carve), −40000 (boost) give each the same path as its solo run (0 mm). Seen from above with +x up the frame, +y is on the left, so the note reads "left: omni, middle: carve, right: boost".
- **Fast wall rider** (`-2`/`-3`): spawn (−232000, −100000).
  - Script: `ski`, `attach`, `move:f` held; `jet:500@3610`; `look:-20,0@7220`; `jump`, `jet:1500` and `thrust_z:u:1500` at 8000; `look:0,0@L`.
  - Lock at L = 9840 at 37.5 m/s, feet at 7.4 m. It rides 4.5 s to the wall's end.
  - Side keys `move:r:300@L+1000` then `move:l:300@L+2200` climb 2.1 m and descend 1.8 m, locked throughout.
  - `jump@L+3000` with `look:40,0`, `jet:1500` and `thrust_z:u:1500` takes it more than 10 m off the face within 1.5 s.
  - 0.8 s windows carry it over the wall's top.
- **Slow wall rider** (`-4`): spawn (−40000, −112000).
  - Script: `look:-30,0@0`, `move:f:830@0`; at 830 `jump`, `jet:1200`, `thrust_z:u:1200`, `ski`, `attach`; `move:f` from 2030; `look:0,0@L`.
  - Lock at L = 2910 at 8.3 m/s, feet at 14.1 m, energy 1416. The assist runs on 3 of 4 locked ticks and drains about 120 energy per second.
  - It hangs until 14730 (energy 0), then slides down the face and drops off at 18300.
  - A shorter hang is not possible: at 40 % start energy the path is unchanged and it hangs 7.8 s, and below that the lift changes (`ski07-wall-5`, `-6`). Scene 4 shows the hang at 400 % (`PLAN-advent-07-wall.md`).

### Tube measurements (`ski07-tube-1`, `-2`, BASE `8eebf5e`, no tree change)

- **Inner radius:** a still medium settles with its feet at z 150000, so the inner radius is 3000 mm.
- **Gap side:** segment 0's gap lies on the +y side, so in the gap formula the angle (0 = straight down, positive toward +y) is −(−45° + 45°k) for segment k.
- **Checks:** segment 1's bottom is open and segment 4's is closed, as the manifest predicts.
- **No entry speed:** a medium that starts at rest in the closed part (x −320 m) and holds ski + forward + jet reaches only about 9 m/s (1 s of jet), or 13 m short of the open section after 20 s (2 s of jet). The 400 m closed tube is level, so it gives no speed.
- **Ski in the scripted runs:** the trace's `skiing` stays 0 on every tick of these scripted starts from rest, even with ski held alone. Played at speed, ski holds in the tube (`ski07-tube-3` below), so the finale does not depend on this; the cause in the scripted starts is not investigated.
- **Body across the axis:** a medium spawned with its body across the tube's axis line is lifted to the axis height and bounces there, in the closed part too (`probes/ski07-tube-1/a.trace`). This is an issue for the orchestrator to open; it does not touch a rider on the tube's floor.
- **Verdict** (developer's rule, two rounds): no scripted run. The finale comes from a run the developer plays and records.

### Finale recording (`ski07-tube-3`, BASE `0fd1cd0`, a read-only replay scan)

- **Source:** `replays/20261211-120631-ubdev_rolling_hills-server-low.replay.ubd` of the main checkout (git-ignored, read by path as `SHENANIGANS.md` does). Server, low fidelity, 39.9 s, one agent: id 0, team 2, suit 1 (medium), viewer 0 throughout. Times below are recording ms (the clock of `--capture-from` and camera tracks).
- **The run** (one tube window):
  - It enters the closed part at 5520 (x −330 m) at 39 m/s, skis its floor (with jet) up to 57 m/s and reaches the open part at about 14000 (x 67 m).
  - Through the open part it loops round the spiral: it skis the floor, crosses the tube through the air near the axis over each gap, and lands skiing on the far side. One turn takes about 2.5 s (about 110 m). In total it makes 7.8 turns, toward −y, at 40–59 m/s.
  - It leaves at the tube's end at 31020 (x 800 m) by stopping dead (v 50.8 → 15.7 m/s, vx negative). That end lies outside the finale.
  - Overall: ski is engaged on 70 % of the ticks and the lock on 9 %. Energy cycles between 0 and 2000.
- **Finale windows** (decided; the L-07-wall plan writes the tracks):
  - *First person* 12000–15000: the last of the closed tube at about 55 m/s, then the open part and the first crossing over a gap (14270).
  - *Stay camera* 15000–18000: the camera is fixed on the tube axis at x 80 m (y 601 m, z 153 m), looking +x. The rider loops away from it, seen from behind, from x 102 m to about 217 m. The lesson's standard `fade_ms` fade to black leads into the ad.
  - Total 6 s of clips after a "... and shenanigans" title card (`title_ms`), as in videos 02–05 (`PLAN-advent-07-outro.md`).
- **Look:** the crossings are hops through the air, not rides around the wall. The lock flickers on single ticks (issue 26-11-18-09). The developer judged the run "not very well, but salvageable"; the art critic judges the cut.

**Premises still open:** none for 07's stage. The pipe-axis bounce above is filed as issue 26-12-11-63.

## Pieces

Order: L-keys-data and L-compose in parallel (disjoint files), then L-keys-hud; the stage probes can run at any time; then L-06-dir and L-06-rest, then L-06-asm. Status: open / plan ready / merged.

| id | piece | waits for | status |
|---|---|---|---|
| L-keys-data | `ReplayReader::inputsAt` (each agent's applied input of the shown tick, short edges held 150 ms) and `SessionView::replay_inputs`, filled by `SpoolPublisher::publish` (`PLAN-advent-learn-keys-data.md`); Pair normal | nothing | merged |
| L-keys-hud | The `keymap` element lights the followed agent's recorded keys in a replay, in first person, third person and under a track (`HudState::keymap_followed`, `app::followedReplayKeys`), plus the advent HUD set `keys` (`PLAN-advent-learn-keys-hud.md`, P-REP-64); Pair low | L-keys-data | merged |
| L-compose | `tools/capture/advent/lesson.py NN` and `make_title.py --kicker` (`PLAN-advent-learn-compose.md`, P-REP-65). Builds logo, title card, split and grid segments, summary rows and ad card from `tools/capture/advent/NN/lesson.json`; Pair normal. Text fit is by per-glyph Noto Sans advances, not character counts (`LESSON.md`) | nothing | merged |
| L-06-stage | Planner probes, no plan of their own. Results are in "Stage measurements" above; the left/right roof choice and the merc colours move to L-06-dir | nothing | done |
| L-06-dir | Scenes 1 and 2: `tools/capture/advent/06/scene_lib.sh`, `dir.sh`, four tracks, `SCENES.md`; 26 scene runs checked against probe `learn06-stage-6`, 29 captures (`PLAN-advent-06-dir.md`, P-REP-66); Pair normal. Final cameras in `SCENES.md`: `s1_grid` at 12°, `s2_big` a fixed pose | L-keys-hud | merged |
| L-06-rest | Scenes 3, 4 and 5: `rest.sh`, three tracks, `SCENES.md` sections; scene 4 on the north roof alone, scene 5 with both lanes on the south roof (probes `learn06-stage-5` … `-7`) (`PLAN-advent-06-rest.md`, P-REP-67); Pair normal | L-06-dir | merged |
| L-06-s5cam | Scene 5's camera becomes a `follow` on the jetter, so the dash lead reads on screen; one track line, a `rest.sh` re-run, `SCENES.md` scene 5 parts (`PLAN-advent-06-s5cam.md`, P-REP-69); Pair low | L-06-rest | merged |
| L-06-asm | `tools/capture/advent/06/lesson.json` (texts, eight segments, summary), a dry run and a worktree render; the main-checkout `final/06.mp4` is rendered from `main` after merge (`PLAN-advent-06-asm.md`, P-REP-68); Pair low | L-compose, L-06-dir, L-06-rest, L-06-s5cam | merged |

Video 07, in order: L-07-map, L-07-trail, L-07-outro and the L-07-tube probe are independent of each other; L-07-wall needs L-07-map and L-07-tube; L-07-valley needs L-07-map, L-07-trail and L-07-wall (07's `scene_lib.sh`); then L-07-asm.

| id | piece | waits for | status |
|---|---|---|---|
| L-07-map | `ubdev_ski_school`: generator, manifest, heightmap, sky copy, `--check` py_test, `internal_maps.txt` line; geometry exactly the probes' scratch map (P-MAP-125); Pair normal | nothing | merged |
| L-07-tube | Planner probes, no plan of their own: the scripted leaky-tube run (two rounds, none found), then the developer's recording scanned (`ski07-tube-3`) | nothing | done |
| L-07-trail | Path overlay: `tools/path_project` (trace feet projected through a one-pose track with the renderer's own camera functions) and `path_overlay.py` (growing hex-coloured lines over the capture mp4) (`PLAN-advent-07-trail.md`, P-REP-72); Pair normal | nothing | merged |
| L-07-outro | `lesson.json` gains an optional `outro`: a title card and 1–4 full-screen clips after the summary and before the ad (`PLAN-advent-07-outro.md`, P-REP-71); Pair low | nothing | merged |
| L-07-stage | Planner probes on the scratch map, no plan of their own: the weave, the carves and the speed gate, the further claim, the boost, the wall entry and the slow rider's drain. Results are in "Stage measurements (valley and wall)". The scene plans re-run their scripts on the merged map and pin the lines they cut on | nothing | done |
| L-07-valley | Scenes 1–3: `valley.sh` (sourcing 07's `scene_lib.sh`), tracks, path overlays, `SCENES.md` (`PLAN-advent-07-valley.md`, P-REP-74); Pair normal | L-07-map, L-07-trail, L-07-wall | merged |
| L-07-wall | Scene 4 and the finale: 07's `scene_lib.sh`, `wall.sh`, `finale.sh`, five tracks, `SCENES.md`; checks pinned by probes `ski07-wall-5`/`-6` on the merged map (`PLAN-advent-07-wall.md`, P-REP-73); Pair normal | L-07-map, L-07-tube | merged |
| L-07-asm | `tools/capture/advent/07/lesson.json`, dry run, worktree render; `final/07.mp4` from `main` after merge (`PLAN-advent-07-asm.md`, P-REP-75); Pair low | L-07-outro, L-07-valley, L-07-wall | plan ready |

Videos 08–11 get their storyboards in later planner sessions and add rows here. L-keys and L-compose serve them unchanged.

## Known issues the pieces will meet

- 26-12-06-01: the first capture frame misses the match strip; clips start at `in_ms` 100.
- 26-12-06-06: the follow camera can sit inside walls; the roof scenes use `pose`/`orbit` keys where a wall is near.
- 26-12-08-03: the still-frame rule runs short on slowed captures; event stills are measured.
- 26-11-10-21: compass and keymap glyphs are about 6 px at 720p. The big shots are 1080 tall, so not hit.
- 26-11-18-09: a wall lock pops where a curved face crosses the 60° contour. The leaky tube crosses it on every loop, so the finale may show the pop.
- 26-10-01-07: a held lock keeps its into-wall drift (item f), and with forward held through a lock the suit can glide against its ski axis (item c, unverified). Scene 4's entry and jump-off meet both.
- 26-10-01-05: the attach arrow flashes for one tick at a ramp lip. `ubdev_ski_school` has no lip, so only the tube may show it.

## For the orchestrator: issue to open

The planner cannot write issue files. This one was found by `ski07-tube-1` (BASE `8eebf5e`); none of the pieces depends on it.

- **Filed as** `docs/issues/low-26-12-11-63-pipe-axis-hover.md`, area simulation (arc-structure collision, `physics/`).
- **Symptom:** a medium whose capsule straddles the axis line of a closed arc pipe does not fall to the pipe's floor. It hovers at the axis height. Each tick it sinks about 0.5 m, then is put back to the axis.
- **Expected:** it falls to the floor, where its feet rest at axis z − inner radius.
- **Repro** on `ubdev_rolling_hills`'s leaky tube (axis y 601000, z 153000, inner radius 3000 mm):
  - `scene_replay --map ubdev_rolling_hills --spawn-xy -300000,601000,152500` with no actions for 1.5 s.
  - The trace's feet z jumps to 153000 at the second tick, falls with vz growing to about −3000 mm/s down to about 152510, snaps back to 152979, and repeats. After 1.5 s it reads z 152859, vz −1610 (`probes/ski07-tube-1/a.trace`).
  - The same at x 85000 and 115000 in the open part (`c.trace`, `d.trace`).
  - Feet spawned at 150500 (below the axis) fall normally to 150000 (`ski07-tube-2`).
- **Reach in play:** a rider who crosses the axis at speed passes through (the developer's tube run crossed within 47 mm of it at 57 m/s with no stop, `ski07-tube-3`). Whether a slow or standing body can get there in play is untested, hence `low`.

## Open decisions for the developer

- Info and summary texts above are drafts; they live in each video's `lesson.json` and can be changed there without a plan.
