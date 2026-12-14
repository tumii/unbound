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
| 08 | arm slot | `core.effect` | below, decided; stage measured |
| 09 | throwables | `core.player` | below, decided; the three scene plans are ready, and the asm plan waits for their footage |
| 10 | weapons | `deep.effect` | below, decided; L-10-compose plan ready, stage not measured |
| 11 | spawning, roles and VGS | `deep.player` | later session |

The batch-1 runway's "video 06 Nikolaus" no longer holds number 06 (developer). Throwables took 09 from the target laser, which left the series (developer, 2026-12-14); it comes back as 12 or later only if the developer asks.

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

## Video 08: arm slot (storyboard, decided; stage measured)

Backlog source: `docs/backlog/advent-learning-arm-slot.md` (the developer's draft; quoted where the texts come from).

Concept sources:
- `guidance/unbound - gunplay.csv`:
  - row "the arm slot": "your armor is equipped with a multi-function arm, usually used to toss grenades";
  - row "(vff) i have the flag": "when you are grabbing the flag, you loose the ability to throw something other than the flag";
  - row "(vft) take the flag from me": "you can throw the flag like a grenade, making (e)-sport passes possible".
- `guidance/unbound - loadout.csv` row "very special: the arm slot" / "general": "the default arm is very multifunctional since it can not only toss grenades/deploy deployables but also carry the flag or return it. there are alternatives for very specialized roles that can, however, not effectively play the usual objective: the flag."
- `guidance/unbound - weapons - public summary.csv`:
  - "arm slot weapons" / "general": "... flag grabbing/retrieval is done with arm, i.e. without arm, no grabbing. returning is possible but then takes some time; arm slot weapons are always aimed by the targeting laser";
  - rows "grappling hook" ("as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage") and "railgun" ("as many shots as grenade slots").
- `guidance/under-playtest-grapple-shot-count.md`: 3/4/5 grapple shots, the pouch count. The video shows what the game does.

Game rules the scenes rely on (code, read for this runway):
- **Arm key, utility arm** (grenade, protector, marker): pressing commits a charge; releasing launches on the first tick with the key up and the charge at or past spin-up, 0.5 s (`k_arm_spinup_ns`, `unbound/game/arm.hpp`).
  - So a tap launches when the spin-up completes, and a held key never launches (`physics/arm_step.hpp`, caller-side throw sequence).
  - The same key places the protector or marker and throws a carried flag (`docs/KEYS.md`, `bind_throw`).
  - A mine is the `ground_mine` grenade chassis.
- **Flag touches** (`physics/flag_step.hpp` `resolveFlagTouches`, capture > grab > return):
  - grab and return need `armCanHandleFlag`, true only for grenade, protector and marker arms (`unbound/game/flag.hpp`). A weapon or grapple arm can neither grab nor return;
  - an agent whose arm holds a flag cannot return its own: `k_flag` is not a handling arm. That is "not both at once";
  - a thrown flag cannot be caught back by its thrower for `k_flag_owner_catch_grace_ns` (1.1 s);
  - a grab turns the arm into `k_flag`, and the grenades are lost.
  - The CSV's "returning is possible but then takes some time" for armless suits is not implemented; the video teaches the game (no flag play without the utility arm).
- **Flag reach:** the arm reaches for a flag in reach (`animation/` flag reach, `docs/status/animation.md`).
- **Weapon arm:**
  - takes any small-category weapon (`fitsArmSlot`, `unbound/game/loadout.hpp`); the railgun is arm-only;
  - with a weapon arm the arm key selects the arm slot (`input/keymap.hpp`);
  - the arm weapon is a guided carrier: the laser key toggles guided, and a guided gravity round lands on the laser mark (`physics/ballistic_aim.hpp`);
  - the crosshair tilts with the drop, and a mark out of reach shows an X (`render/crosshair_tilt.hpp`);
  - railgun slugs refill one per 30 s (`k_railgun_reload_ns`) like a grenade pouch.
- **Grapple arm:**
  - the arm key casts on release, and pressing it again releases the rope (`docs/KEYS.md`);
  - the aim help draws the flight and a red X when it would not attach (`render/entity_effects.hpp` grapple aim help, `render/grapple_aim_mark.hpp`);
  - the hook attaches to the world, agents and dropped or flying flags (`physics/grapple.hpp`). A hooked flag is pulled along the rope and relaunched as it drags (`physics/grapple_step.hpp` `applyGrappleTethers`). That is the coda's "shenanigans": the grappler cannot carry the flag but can tow it.
- **Keys:**
  - the arm key's cap is the F badge of the `weapons` element's arm row. It lights from `HudKeyLevels::arm` after L-08-keys; the `keymap` element gets no arm cap (developer).
  - The replay holds neither the throw level nor a slot selection, so scripts hold `throw_hold:150` for a tap, and write `switch:5@T` plus `throw_hold:150@T` for a weapon-arm select (`PLAN-advent-08-keys.md`).
- **Tutorial map** (`ubd_tutorial`, `tutorial/steps.hpp`):
  - leg B is the disc blast jump to pillar B;
  - leg D the rubber-grenade bounce to pillar D;
  - leg E the grapple swing from pillar D's centre to the orb north of it and over the roof (`gen_tutorial.py` `leg_e_orbs`).
  - The draft's "D leg (I think)" for the grapple is leg **E**.

Points (N = 4, developer) and the design notes. Per-scene info bodies follow the draft's slide text; the final text lives in `08/lesson.json`.

| scene | point | shots (stage) | info body (draft) |
|---|---|---|---|
| a | 1 throw & place | `dangerous_crossing_t1`, beside the flag building. "Clear" medium (`default.loadouts.cfg` loadout 8: GL-M, sticky explosive grenade), first person with keys: GL-M shots banked off the inside wall into the flag stand; then one tap of the arm key, and the grenade flies as soon as the spin-up completes. Repeat in third person, to show the arm works apart from the hand-held weapon. The F badge is framed (`boxes`) | "arm key: wind up, throw on release"; "a tap throws after the minimum wind-up" |
| b | 1 | the Clear walks round the stand to the other side holding the arm key, releases, and the grenade flies at once from the other side; first then third person. a+b together: a heavy (HoF loadout, reduced armour) on the stand backs out of the volley from the first side and is killed by the one grenade from the other | "can be held as long as you like" |
| c | 1 | a light, a medium and a heavy place a mine, a marker and a protector on the bridge in front of the base | "also places deployables" |
| d | 1 | a light carrying the enemy flag throws it out of the stand's upper door toward the bowl (mid map); first then third person | "also throws the flag" |
| a | 2 grab & return | a low-health medium picks up the flag just thrown, coming in from the side so the arm's stretch reads; first and third person, slowed at the grab (`marks` slow) | "reaches for the flag by itself"; pointer at the weapons element's flag row: "flag replaces equipped" |
| b | 2 | a home-team light comes in from its pagoda, kills the medium with a disc and returns the flag | "can return your own flag" |
| c | 2 | as b, but the chaser is the home team's own flag runner coming back from the other side: it shoots the medium with the revolver on the way in and lands on the flag, which it cannot return. It throws the enemy flag aside, returns its own, and picks the enemy flag up again after the 1.1 s grace | "not both at once" |
| a | 3 weapon arm | suits of different factions with different small weapons on their arms, standing along the bridge and all firing to the side; the camera flies slowly past along the bridge | "arm key: select weapon"; "any light weapon" |
| b | 3 | first person, the Clear with its arm set to weapon = `grenade_launcher_s` (developer) on the mid island, aiming at the bridge: laser on, shots at low, mid and high range with the crosshair tilting, then aiming too far (X) and the last grenade falling short | "with ballistic guidance" |
| c | 3 | as 2b, but the chaser has the railgun arm: it shoots the medium, swoops in and cannot pick up the flag | "unique weapon: rail"; pointer at the rail row: "slugs regenerate like grenades" (two lines; 377 px at 26 px is wider than the 328 px column) |
| — | 4 grapple arm | `ubd_tutorial` leg E: the bot aims first next to the orb (aim help shows no attach), then onto it; casts, attaches, swings over, releases above the roof | "arm key: wind up, fire on release"; "visual guidance"; "tap to sever" |
| note 1 | design note (before the summary) | top: "arm holds all advanced mobility + flagplay options" / "- no flag play without utility arm configuration => no grapple cap" / "- not an option on outbound routes: impulse grenades, rubber grenades". Bottom left: `ubd_tutorial` leg B, a light's impulse jump with an impact impulse grenade, clearing B's catch tube (round 26); bottom right: leg D, a light's rubber-grenade bounce | — |
| coda | design note (after the summary, `coda`) | the same card, with "... except shenanigans" in green after "no grapple cap". Bottom left first person, right third person: a light swoops in from behind after scene 1d's throw and grapples the flying flag, then skis down the bowl and jets up the central hill towing it; fade to black, then the ad | — |

Rules fixed for the scene plans:
- **Scenes on `dangerous_crossing_t1`** (classic port, team 1 base side; the draft's "on the side of the flag building"). Mode `ctf` so both flags are drawn. "Spawning" agents such as the chaser start out of frame at tick 0, because a scene spawns every agent at once.
- **The F badge** carries the attention box (`boxes`, L-08-compose) in 1a, 1b, 3a and the grapple scene. Its rectangle is measured on a capture still by the scene plan.
- **Pointers** sit at the measured centre of the weapons element's flag row (2a) and rail row (3c) in a 1536 × 1080 capture.
- **Summary rows (4):**
  - "throw & place": "arm key: hold to wind up, release to throw";
  - "grab & return": "the arm grabs or returns a flag, not both";
  - "weapon arm": "any light weapon or the rail, laser-guided";
  - "grapple arm": "release to fire, press again to let go".
- **Length:** about 85–95 s, estimated as logo 2 + title 1.5 + point 1 about 26 s, point 2 about 18 s, point 3 about 16 s, point 4 about 6 s + note 5 + summary 2 + coda 6 + ad 4, less fades. That is longer than 07; the scene plans trim with speed marks and by cutting the third-person repeats short. The developer decides at L-08-asm whether a point drops a shot.

### Stage measurements (L-08-stage)

Probe `learn08-stage-1`, BASE `8472790`, output in `probes/learn08-stage-1/output.txt`. The sanity row passed: the katabatic_t2 south roof reads z 113036, as `learn06-stage-2` measured.
- **Frame:** world (x, y) = manifest (−x, −y) (`rotate_quarter_turns` 2). The team-1 stand is at (−168800, −163656), z 119486; the team-2 stand at (53724, 152791), z 124272. World yaw = manifest yaw + 180°.
- **Team-1 flag building** (manifest box 0, world centre (−168375, −163277), world yaw 60.84°):
  - It is a frustum: base 36 × 37.5 m at z 97.5 m, top 8.2 × 16 m at z 151.5 m (`top_inset_mm` 13924 / 10750). Its long axis is local +y = world (−0.8732, 0.4873).
  - Inside: the lower tunnel (6 m wide and high, floor = the stand at z 119.49 m) and the upper tunnel (floor z 140.49 m) both run along local y. A 6 × 8 m shaft joins them over the stand.
  - At the upper floor the sloped faces are at about ±10.2 m along the axis, so the upper doors are there. 15 m out the surface is the face itself, at z 116.37 m: an agent placed at z 140485 falls (row C).
  - The upper doors face world yaw 150.8° and −29.2°. Mid-map (≈ yaw 52° from the building) lies across them, not out of either.
- **A flag tap** pressed at 300 ms leaves the hand at 860 ms (a light; release 560 ms after the press).
- **Surface map** (highest surface, 20 m grid, rows G):
  - A central plateau, z 95–107 m, at about x −60…−20 m, y −20…+20 m. Both bridges land on it: team 1's deck (z ≈ 100 m) runs from (−122, −113) to (−56, −20), team 2's from (−28, 21) to (25, 122).
  - A west basin under team 1's bridge, lowest z 48.8 m at (−120, 0).
  - East lows: z 50–60 m at (100…140, −40…0), and a trough of z 39–40 m at (60…80, −180…−200).
- The throw rows (T) started outside the building and do not count; round 2 repeats them from 3 m inside each upper door (axis offset ±7000 mm).
- Round 2: `learn08-stage-2`, BASE `587822e`. Its sanity row passed: a medium placed on the stand at z 119486 stays there.
  - **Upper floor:** a light placed 7 m from the centre along the axis, at z 140486, stands (both ends).
  - **1d throw (decided by the round's rule):** the +axis upper door, start (−174488, −159866, 140486), `look:110.84,20` (40° off the door's outward yaw 150.84, toward the bowl), `throw_hold:150@300`.
    - The flag leaves the hand at 860 ms, peaks at about z 143.5 m and comes to rest at 4280 ms at (−188190, −125507, 106810), 42.7 m from the building centre, on the slope below it.
    - Every one of the 18 throws (both doors, three yaws, pitches 0/20/35) lands 37–44 m out. None gets near the bowl (≥ 143 m short), so "toward the bowl" is a direction, not a landing.
  - **Lower doors:** at floor height the sloped faces are at ±14.4 m along the axis. Along the axis outside, the surface falls to z 102.0 m (+18 m) and 105.0 m (−18 m), then climbs to 115.9 / 117.1 m at ±40 m. Each lower door is therefore an opening 14–17 m up a face too steep to stand on.
  - **1a bank, first set-up (failed):** a medium at ±22 m outside fired GL-M at the tunnel's inner side walls. It stood 12–15 m below the door, and all 24 rounds rose and burst in the air on the 2 s fuse (2510 ms), 56–86 m above the stand. Standing outside a lower door is not a set-up for 1a.
- Round 3: `learn08-stage-3`, BASE `1913ceb`. Its sanity row passed (stand z 119486).
  - **Set-up (developer):** the Clear stands on the ground a few metres to the side of a lower door and fires up and sideways into the opening. Swept: positions 18/22/26 m out along the axis, 6/10/14 m to either side, both doors; GL-M aimed at the far inner side wall 2–8 m inside the door, 1 or 2.5 m over the floor; 234 shots.
  - **1a GL shot (decided by the round's rule):** −axis door. Shooter at axis −26 m, lateral −10 m, on the ground at z 117442, `look:107.13,8.89`, aim point on the +lateral wall 2 m inside the door, 2.5 m up.
    - It bursts at 1800 ms (1300 ms after the shot) at (−168718, −163770, 119526), 0.14 m from the stand.
    - The same position with the aim 1 m up (`look:107.13,4.39`) bursts 0.28 m away. The +axis side's best is 0.59 m (axis +26 m, lateral −14 m, `look:14.84,10.60`).
    - Neighbouring aims miss by 3–5 m, so a volley repeats the same aim; the run is deterministic.
  - **Arm sticky taps from the ground** (aim pitch plus 0–20°) all stick about 14 m from the stand, on the sloped face around the door. None reaches the tunnel, so 1b's arm throw is measured against the retreated heavy, not the stand (round 4).
- Round 4: `learn08-stage-4`, BASE `1913ceb`. Both sanity rows passed: the stand z, and round 3's shot with no heavy present bursting exactly at round 3's point.
  - **Heavy:** a team-1 heavy spawns with armour 3500 and shield 500.
  - **1a against the heavy** (the round-3 shot, heavy at axis +r):
    - one shot deals 155 at r = 0 and 2 m, 104 at 4 m, 2 at 6 m and 0 from 8 m;
    - a 4-shot volley (fire 500/1000/1500/2000) deals 616 at r = 0: the shield is gone and armour reads 3384.
    - **Retreat distance R = 6 m** toward the +axis door (the round's rule: ≤ 10 % of the r = 0 damage).
  - **1b sticky against the retreated heavy** (Clear on the ground beside the +axis door, `throw_hold:150@300`):
    - a sticky that lands on the heavy deals 300–301;
    - at r = 6 one throw hits: axis +30 m, lateral −6 m, `look:-15.13,13.78`, damage at 1450 ms (the round's pick);
    - hits are commoner further back: 5 at r = 8, 13 at r = 10, 28 at r = 12. The same spot (axis +30 m, lateral −6/−10/−14 m, aim pitch + 5°) hits at r = 10 and 12.
  - **Shield regeneration breaks the one-run story:** after 3 s without damage an empty shield refills in about 3.5 s (`guidance/deviation-shield-regen-slope.md`). The Clear's walk round the building takes far longer than 3 s, so the heavy's shield is full again and absorbs the 301-point sticky.
- **Second spammer (developer's decision):** a team-2 teammate keeps chipping the retreated heavy, so its shield stays down until the Clear's sticky arrives. The heavy starts at 10 % armour.
- Rounds 5–6: `learn08-stage-5` (void: the script tracked the ego instead of the heavy) and `learn08-stage-6`, BASE `1913ceb`. Sanity rows passed.
  - **Heavy retreat:** `move:b:700@3400` from the stand ends at axis +6.26 m, lateral −0.53 m, z 119486. The retreat speed is about 8.4 m/s.
  - **Spammer against the heavy at the retreat point** (one shot, heavy standing there): best is 158, from the ground at axis −30 m, lateral −6 m, `look:126.17,4.77`, aim point 4 m inside the −axis door, 1 m up. Eight more set-ups deal 155–157.
  - **Clear's walk round:**
    - the planned route was −axis side → (−24, −24) → (+24, −24) → (+30, −6), timed open-loop from the measured run speed of 7.9 m/s;
    - it takes 10.6 s and ends 8 m off target, at axis +32.8 m, lateral +1.8 m.
  - **Full run fails:** at release (13010 ms) the heavy reads armour 234, shield 500. The spammer's chips did not keep the shield down, and the sticky did no damage.
- Round 7: `learn08-stage-7`, BASE `1913ceb`, a dump of round 6's full run.
  - The volley takes the heavy to armour 234, shield 0 by 3300 ms. The shield starts back at about 9000 ms and is full by 10500.
  - The spammer fires every 500 ms from 3810 ms. Every one of its grenades bursts 50 ms after firing at one point, (−202202, −152640, 118941), 57 m from the spammer, and does no damage.
    - In round 6's single-shot test, the same spammer set-up, with only the heavy and the spammer in the run, hit the heavy.
    - Not explained. Scene plans do not rely on a teammate firing while the ego walks.
  - The Clear's sticky, released at 13080 ms off its open-loop walk, bursts 8.2 m from the heavy.
  - **Consequence (planner):** 1b becomes a run of its own that the edit cuts to after 1a. The heavy starts at its retreat point with 10 % armour. The spammer's 4 shots strip its shield, and the Clear, already on the ground beside the +axis door, taps the sticky within the 3 s before the shield regenerates. The 10.6 s walk would not fit the video anyway.
- Round 8: `learn08-stage-8`, BASE `d3f7438`. Sanity rows passed (stand z; the spammer's single shot deals 158 again).
  - **The 1b run** (ego = Clear, agent 1 = heavy, agent 2 = spammer):
    - heavy: `suit=heavy,team=1,armor=10` at (−174103, −160687, 119486), facing the −axis door;
    - spammer: medium, team 2, GL-M current, on the ground at axis −30 m, lateral −6 m, `2:look:126.17,4.77@0`, aim point 4 m inside the −axis door on the +lateral wall at 1 m, `2:fire` at 500/1000/1500/2000;
    - Clear: on the ground at axis +30 m, lateral −8 m (z 116429), `look:-11.70,8.09@0`, `throw_hold:150@1640`, releasing at 2200 ms.
  - **Result:** the spammer deals 625 (shield 0, armour 225). The sticky deals 225 and kills; `event death 0 <heavy>` at 4740–4820 ms. That is about 2.5 s after the release, from the sticky's fuse, and inside the 3 s regeneration delay after the last spammer burst at about 2580 ms.
  - **Margin:** 48 of 189 set-ups kill, and a sticky either lands for the kill or does 0.
    - Aim pitch +4° and +6° over the line to the heavy succeed at every press time (releases 2200/2600/3000) for axis +30/+32 m, lateral −4/−6/−8 m.
    - The pick (+2°) succeeds only at the earliest press. The scene plan takes `look` at +4° at the same spot (`look_to` + 4°) for margin and pins the kill with a scene_trace check.
- Round 9: `learn08-stage-9`, BASE `1066543`. The sanity row passed.
  - **Team-1 bridge deck:** z 99963 at every point from 8 to 26 m along the line (−122000, −113000) → (−56000, −20000), at lateral −3/0/+3 m; agents stand still there.
  - **1c placement:**
    - Every placement rests 2.0 m ahead of its owner on the line it faces, at any pitch from −15° to −60°:
      - mine z 100013 (armed at once, hp 1);
      - marker z 100063 (hp 100);
      - protector z 100463 (hp 1500).
    - Pick: ego light (`--arm-item grenade --grenade ground_mine:explosive`) at 8 m along the bridge, a medium (`arm=marker`) at 12 m, a heavy (`arm=protector`) at 16 m. All face along the bridge toward the plateau (`yaw_of` the line direction), `look:…,-30`, and tap with `throw_hold:150@300`.
    - Resting points: mine (−116213, −104845, 100013), marker (−113898, −101583, 100063), protector (−111583, −98321, 100463).
  - **Agent-thrown flag:** the 1d throw made by an agent instead of the ego rests at exactly round 2's point. `scene_replay --mode ctf` trace times run 3010 ms ahead of the script's `--do` times: release at 3870, rest at 7290.
  - The coda part made no runs (the lookup ignored that offset); it is re-run in round 10.
- Rounds 10–14: `learn08-stage-10` … `-14`, BASE `1066543`; the coda grapple. All sanity rows passed.
  - **Round 10:** the grappler stood behind the thrower in the upper tunnel; 90 casts, none hooked. A cast hits agents before flags, and the thrower stood in the line.
  - **Round 11:** the trace has no hook. The grapple is `AgentLive::grapple`, not a projectile; a cast shows only as `items_ready` dropping by one.
  - **Round 12:** a probe-only `grapple <id> <phase> <target> <target_id> x y z` trace line was added. The grappler stood on the ground beside the flight path and aimed straight at the flag's future point. 180 casts: none on the flag, 35 on the world, closest 0.75 m. The hook drops in flight.
  - **Round 14** (round 13 crashed on an off-grid lead) refined the four nearest set-ups with +0…3° pitch, ±0.5° yaw and leads 0–450 ms. Each set-up hooked 15–24 of 147 casts.
  - **Coda grapple pick:**
    - Thrower: agent 1 = `suit=light,team=2,x=-174488,y=-159866,z=140486,flag=1`, `1:look:110.84,20@0`, `1:throw_hold:150@300`.
    - Grappler: ego = team-2 light, `--arm-item grapple`, on the ground 12 m along the flight path (start (−174488, −159866) → rest (−188190, −125507)) and 7 m to its left.
    - The grappler's cast: `look:50.68,77.47@1140`, `throw_hold:150@1240`, released at 1800 ms. The look is the line to the flag's position 300 ms after release, plus 1° pitch.
    - The hook attaches to the flag at 2180 ms and holds to the end of the run.
    - The flag ends 10.5 m from its no-grapple rest, at (−187751, −135544, 103680).
    - Margin: pitch +0.5/1.0/1.5° with yaw −0.5/0/+0.5° all hook at that lead.
  - Not yet measured: the grappler's ski down the bowl and jet up the central hill with the flag in tow. The scene plan measures that route, starting from this hook.
  - **Trace gap:** `appendTrace` prints no grapple state. A scene plan that asserts a hook in a trace check adds that line in `tools/scene_viewer/scene_runner.cpp`, with its `scene_expect` field list.
- Round 15: `learn08-stage-15`, BASE `1066543`. Sanity rows passed.
  - **2a grab** (team-2 medium at `--armor 10`, `move:f:2500@4300` onto the resting flag):
    - it grabs at 4850–5270 ms from 1.43–1.49 m away (the arm's reach), from any side;
    - pick: from the left of the flight path, 8 m out, grab at 5250 ms with a reach of 1.47 m.
  - **2b kill:** a team-1 light (`--agent loadout=1,team=1,slot=2`) 20 m from the flag toward the team-1 pagoda kills the medium with `2:aim_lead:0@5250` and discs every 800 ms from 5450; the medium dies at 6430 ms. The flag drops near (−180115, −122705, 107223).
  - **2b return:** an open-loop walk onto the drop point did not return the flag. Round 16 dumps that.
- Rounds 16–17: `learn08-stage-16`, `-17`, BASE `1066543`.
  - **2b:** the defender's later discs knocked the dropped flag away (`flying` again at 7220). With two discs only, `2:fire@5450` and `2:fire@6250`:
    - the medium dies at 6430 and the flag rests at (−180115, −122705, 107223) from 6460;
    - the light, with `2:look` toward the drop point and `2:move:f:4000@6630`, returns it at 9920 ms (phase `home`);
    - it passes within 1.53 m of the flag; walks of 4–8 s all return.
  - **3b from the plateau spot (−45000, −5000):** every GL-S round, guided or not, first bounces 3 m in front of the shooter (the ground rises into the line). That spot is unusable; round 18 shoots from the bridge's island end. The GL-S bursts on its 2 s fuse after bouncing, so scene checks measure the round's path, not the burst point.
- Round 18: `learn08-stage-18`, BASE `1066543`. Sanity rows passed; the shooter stands on the deck at z 99963.
  - **Set-up:** the Clear on the team-1 bridge deck at 112 m along the line, (−57180, −21663). `switch:5@0`, `throw_hold:150@0`, `laser:100@300`, `look` at the deck point, `fire@1500`; targets 10–110 m back along the flat deck.
  - **The guided GL-S does not land on its mark:**
    - the round's first touchdown is at about 58 % of the mark's distance at every range: 5.8 m for a 10 m mark, 17.3/30, 34.6/60, 51.8/90;
    - it then skips along the deck and passes within 0.2–0.8 m of marks out to 90 m (1.7 m at 100 m, 5.6 m at 110 m);
    - unguided, the rounds touch down at 14–20 m whatever the aim.
  - **Not a game bug (round 19, `learn08-stage-19`, BASE `bf0460f`):**
    - the probe's `look_to` helper adds a 1.6 m eye height, and round 18 passed the shooter's z + 1.6 m on top of it, so every view ray pointed 3.2 m below the target and met the deck at about 58 % of the distance;
    - the guided round lands where the laser ray ends, as `ballisticAimTarget` promises;
    - the touchdowns imply a medium eye height of about 1.87 m over the feet.
- Round 20: `learn08-stage-20`, BASE `bf0460f`; round 18's sweep with the view ray on the target (eye 1.87 m). Sanity rows passed.
  - **Guided GL-S works as the game promises:** the first touchdown misses the mark by 0.13 / 0.29 / 0.49 / 0.69 / 0.68 / 1.01 m at 10–60 m. From 70 to 110 m the round passes within 1.2–1.5 m of the mark without an earlier touchdown.
  - **Unguided**, the same looks touch down 4–78 m short (from 20 m on).
  - **3b picks** (shooter on the deck at (−57180, −21663, 99963), arm GL-S current via `switch:5@0`, `laser:100@300`, `fire` 1.2 s after the look):
    - low `look:-125.36,-3.57`, 30 m, touchdown 0.49 m off;
    - mid `look:-125.36,-2.14`, 50 m, 0.68 m;
    - high `look:-125.36,-1.79`, 60 m, 1.01 m.
  - **"Too far" (the X):** no deck point within 110 m is out of reach. The GL-S's 3 s lifetime caps the reach at roughly 190 m, so the scene plan measures a mark beyond that, across the map, with its own scene_trace check.
- Round 21: `learn08-stage-21`, BASE `d72fd65`; 2c and 3c on 2a's set-up (medium grabs at 5250). Sanity rows passed (stand z, K17 death at 6430).
  - **3c pick** (rail chaser):
    - agent 2 = `suit=light,team=1,x=-190967,y=-145313,yaw=…,weapons=speed_lance;pistol;disc_launcher_s;none;none;railgun,arm=weapon,slot=5` (20 m from the flag rest toward the team-1 pagoda); the railgun is current from spawn, with 3 slugs; no switch needed;
    - `2:aim_lead:0@5250`, `2:fire` at 5450, 7050, 8650. The first two slugs miss; the third kills at 8660, and the flag rests at (−176099, −121563, 108013) from 8680. The scene plan may aim the first slug better, but this is the measured, killing sequence;
    - `2:look:57.95,0@8860`, `2:move:f:5000@8860`: the chaser walks over the flag (closest 0.07 m at 12780). There is no grab and the flag stays `dropped`. A stop at 3920 ms leaves it 1.36 m off, also without a grab.
  - **2c:** the revolver runner (team-1 light carrying the team-2 flag, starting 30/40/50 m out on the side away from the pagoda, `aim_lead:0`, 10 shots 300 ms apart) never kills the medium. The revolver is current.
  - **Why (round 22, `learn08-stage-22`, BASE `d72fd65`):**
    - the bullets leave and hit (8–9 of 9 when moving in, and from 15 m), for about 65 each;
    - the medium at `--armor 10` still has its full 500 shield on top of 150 armour, so a kill takes about 11 hits;
    - the revolver holds 6 rounds and reloads in 0.5 s;
    - carrying the flag changes nothing.

    A standing runner at 30 m misses everything (closest 16 m). Round 23 retries with 16 shots, and with the medium at 1 % armour as a fallback.
- Round 23: `learn08-stage-23`, BASE `d72fd65`. Sanity rows passed. Pillars A, B, C, D and the East roof all read feet z 36000; pad 1 reads 2150.
  - **2c kill:** 16 revolver shots, 300 ms apart from 5450, with the medium at armour 10.
    - Runner 20 m out: the kill lands at 8460 (11 shots).
    - Runner 30 m out: the kill lands at 8760 (12 shots). At 40 m it does not kill.
    - At the death the runner stands 0.8–0.9 m from the drop, so it is already on the flag (no walk needed). Round 24 measures the throw and regrab from there.
  - **Leg E cast:** from D's centre, `look:98.28,49.46@0` with `throw_hold:150@200` hooks the orb at 1210 ms. Every pitch +0…4° and yaw ±1° hooks too.
    - With `move:f:3000@1500` and no release, the swing peaks at about y −38 m, z 49–51 m (3.5 s), short of the roof edge at y −15 m.
    - Round 24 sweeps the release time.
  - **Leg B (impulse jump), clip only; it does not reach B:**
    - a light on A's centre with `--arm-item grenade --grenade impact:impulse`: `look:180,-89@0`, `throw_hold:150@0` (bursts at 580 at its feet), `jump@540`, `look:180,0@900`, `move:f:6000@700`, `jet:6000@700`;
    - it rises to z 41.6 m and is 41 m out at 3 s, against 38 m for the same jump without the grenade;
    - it falls into the valley; the clip ends before that;
    - the burst costs the light armour (251 of 500 left at the end, against 421 without the grenade).
  - **Leg D:** throws at −45/−50° burst on C's own edge; at −40° the grenade lands 4.3 m past pad 1. Without jet the light lands at x 75.7 m, just short of pad 1. Round 24 refines both.
- Round 24: `learn08-stage-24`, BASE `d72fd65`. Sanity rows passed.
  - **Leg E pick:**
    - the light on D's centre (`--suit light --arm-item grapple --spawn-xy 158000,-70000`): `look:98.28,49.46@0`, `throw_hold:150@200` (hooks the orb at 1210), `move:f:3000@1500`;
    - the rope is let go with `throw_hold:150@3600`, at the swing's peak (z 49.0 m, y −37.2 m);
    - it lands on the East roof at 5260 at (147988, −8728, 36036) and stays there; the end is (147429, −5246, 36000);
    - margin: every release from 2600 to 4600 lands on the roof. Releases at 2000–2400 fall short, below the roof edge;
    - the forward key must end by 4500: with `move:f:7000@1500` the light walks off the roof's north side after landing.
  - **Leg D:** at pitch −41 the grenade bursts at (81604, −69218, 2220), 2.7 m from pad 1's centre.
    - With `jet:400@700` plus `jet:4000@3500` and `thrust_z:u:4000@3500`, the light lands on the patch at 3900 (vz −20.2 → +20.1 m/s). It rises to 53 m but overshoots D to x 193 m.
    - Without the second jet it misses the pad. Round 25 shortens the second jet and the forward key.
  - **2c:** 0.5 s after the kill the runner stands 2.0–2.3 m from the flag and 1 m below it. Round 25 steps it back onto the flag before the throw.
- Round 25: `learn08-stage-25`, BASE `d72fd65`. All sanity rows passed, including round 24's leg-D bounce at 3900.
  - **2c pick:**
    - medium: 2a's medium (`--armor 10`, grab at 5250).
    - Runner, agent 2:
      - `suit=light,team=1,x=-185412,y=-105700,yaw=<toward the flag rest>,weapons=speed_lance;revolver;disc_launcher_s;none;none;none,slot=1,arm=grenade,flag=2`. That is 20 m from the flag rest, on the side away from the team-1 pagoda;
      - `2:look:<same yaw>,0@0`, `2:move:f:4910@3750`, `2:aim_lead:0@5250`;
      - `2:fire` 11 times, 300 ms apart from 5450.
    - The medium dies at 8460; the team-1 flag rests at (−176351, −121805, 107901) from 8470.
    - The runner cannot return it while it carries the enemy flag (the flag stays `dropped`):
      - it steps onto the flag with `2:look:76.57,0@8660` and `2:move:f:400@8660`;
      - it then stands 0.48 m from the flag.
    - Throw aside: `2:look:-13.43,-30@9360`, `2:throw_hold:150@9360`.
      - The enemy flag leaves at 9920, and the team-1 flag returns `home` on the same tick.
      - The arm reads `grenade` with 0 ready.
      - The thrown flag rests 3.1 m away, at (−173260, −122198, 107893), from 10130.
    - Regrab: `2:look:-16.18,0@11020`, `2:move:f:4000@11020` grabs the enemy flag at 11320; the own flag stays `home`.
    - Margin: 9 of the 10 throws (both runner distances, both sides, pitches −30/0/20) regrab between 11320 and 13240. The pitch −30 throws rest 2.3–3.8 m away and the pitch 20 throws 11–17 m away; one pitch-20 throw never regrabs.
  - **Leg D pick:**
    - the light on C's east edge, `--suit light --arm-item grenade --grenade impact:rubber --spawn-xy 48000,-70000`;
    - `look:0,-41.0@0`, `throw_hold:150@0`, `look:0,0@700`, `jump@700`, `move:f:5000@700`, `jet:400@700`, then `jet:1200@3500` with `thrust_z:u:1200@3500`;
    - the grenade bursts at 1650 on pad 1 (2.7 m from its centre);
    - the light lands on the patch at 3900 (−20.2 → +20.1 m/s) and peaks at 38.3 m at 6650, x 141.9 m;
    - it ends on pillar D at (160915, −70000, 36000) with full armour;
    - **the margin is thin.** A second jet of 900 ms falls short (x 149 m, into the lowland) and 1800 ms overshoots. The forward key's length (5000/6500 ms) makes no difference. The scene plan keeps exactly 1200 and checks the landing with scene_trace.
- **Developer, after round 25:**
  - the 2c medium must die within one revolver magazine (6 rounds);
  - the 3c medium must die on the second rail slug;
  - leg B must be a real impulse jump that clears B's catch tube (jump, jet forward, grenade bursting just below). The scripted controller must be able to do correct impulse jumps for routes too; worst case, the clip is cut, or the developer records a demo.
- Round 26: `learn08-stage-26`, BASE `7634e70`. All sanity rows passed, including the new key's check.
  - **Shield key (probe-only, in `probe.patch`):**
    - `--shield <pct>` (ego) and `shield=<pct>` (agent), 0..100 of the 500 shield;
    - applied by `scene_replay` when the agent is placed, together with `last_damage` = that tick, so regeneration waits the 3 s gate. A spawn shield below full without the gate refills within about 3.5 s (`stepShield`: a never-damaged agent's gate is open from tick 0), so `armor=` alone cannot make a low-health medium.
    - With `--shield 0` the medium reads shield 0 at 2900 ms and 4 at the first shot (5450). L-08-flag brings this key into the tree.
  - **Damage per hit on the medium:** revolver 63–66, rail slug 278–281. The shield absorbs first; each overflow loses the medium's armour reduction of 2.
  - **2c health pick: `--armor 20 --shield 0`** (300 armour). The 5th revolver shot kills at 6660 (fires from 5450 every 300 ms), leaving one round of the magazine. Armour 15 dies on the 4th shot. The drop is at (−178581, −122199, 107606) from 6680.
    - The runner then stands 3.1 m from the drop and 1.6 m below it. Straight steps of 100–690 ms end 1.9–3.1 m away, outside the 1.47 m reach. Round 27 solves the step.
  - **3c pick:**
    - medium `--armor 30 --shield 0`;
    - chaser as in round 21, but `2:fire@5450` and `2:fire@7050` only. Both slugs hit (278, then the kill). After the first it reads armour 176, shield 0. It dies at 7060.
    - The flag rests at (−176333, −121631, 107982) from 7080.
    - Walk-over: `2:look:58.29,0@7260`, `2:move:f:5000@7260`. Closest 0.06 m at 11150, never grabbed (the flag stays `dropped`).
    - Margin: armour 20 and 30 die on slug 2; 10 and below die on slug 1 (the 4-point shield leaves nothing to absorb); 40 and above survive both.
    - Without the shield key only armour 1 dies on slug 2 (515 against 560 dealt); armour 5 survives. That is too thin, so 3c uses the key as well.
    - Round 21's "first two slugs miss" no longer holds: at 20 m with `aim_lead`, slugs at 5450 and 7050 both hit, at every distance (15/20/30 m) and with `aim_at` too.
  - **Leg B, impulse jump: clears the catch tube.**
    - Round 23 failed for two reasons. It jetted without `thrust_z:u`, so there was no climb. And the grenade burst beside the feet while the light was still on the ground, so the push went sideways.
    - Light on A's centre, `--arm-item grenade --grenade impact:impulse`.
    - Tokens: `look:180,-89@0`, `throw_hold:150@0`, `jump@350`, `jet:6000@350`, `thrust_z:u:3000@350`, `move:f:6000@700`, `look:180,0@700`.
    - The light lifts at 380. The grenade leaves the hand straight down and bursts on A's top at 630, 2.0 m below the feet and 0.3 m to the side. The push is +20.1 m/s up.
    - Apex 126.1 m at 5180. Over B it is never below z 95.5 m: 25 m above the tube top at z 70 m.
    - It overshoots B and comes down far beyond (x −6.5 m at 9 s). Armour stays full.
    - No jet-alone baseline (the same keys without the grenade) clears the tube. 20 of 96 grenade runs do.
    - Neighbours that clear: the same with `move:f` from the jump, `thrust_z:u:1500` (75.2 m over B), and `jump@200`. Releasing 60 ms after lift-off (`jump@520`) never clears.
    - So the scripted controller does the jump when the script does it right: lift-off first, then the burst 1–2.5 m below the feet.
    - Not covered: the route follower (`route/route_follow`) has no impulse-jump step. Routes that need one are a separate draft.
- Round 27: `learn08-stage-27`, BASE `7634e70`. All sanity rows passed: round 26's kill, drop and straight-step distances reproduce.
  - **2c pick** (supersedes round 25's; the medium is 2a's at `--armor 20 --shield 0`):
    - runner as in round 25, but `2:move:f:3110@3750` and `2:fire` 5 times, 300 ms apart from 5450;
    - the medium dies at 6660; the team-1 flag rests at (−178581, −122199, 107606) from 6680;
    - step: `2:look:58.99,0@6860`, `2:move:f:500@6860`. That is 20° left of the direct line, because the drop is 1.6 m up the slope. The runner settles 0.43 m from the flag, and the flag stays `dropped`;
    - throw: `2:look:-31.01,-30@7660`, `2:throw_hold:150@7660`. The enemy flag leaves at 8220, and the team-1 flag goes `home` on the same tick. The thrown flag rests 3.6 m away at (−175283, −124536, 106775) from 8480;
    - regrab: `2:look:-33.14,0@9320`, `2:move:f:4000@9320` grabs at 9680; the own flag stays `home`.
  - **Margin:**
    - step: yaw offset +12° at 400–500 ms ends 1.2 m away, also on the flag. +20° at 400 ms ends 0.68 m away;
    - throw: 4 of 6 throws regrab (9680–11730).
- **Looks quoted in this runway:** every `look:` value is the literal value the run used and is valid as quoted. The derivations of rounds 4–18 ("line to X plus n°") used the double-eye-height helper (round 19), so a scene plan copies the values, not the derivation.
- **3b:** `aim_point` moves only the plain aim target, but the guided mark follows the view angles (`ballisticMark` in `physics/ballistic_aim.hpp`). So guided shots aimed with `aim_point` all flew to one point. Scenes aim guided shots with `look`.
- **Names (developer):** the "mid island" and the "central hill" are both the central plateau; the "bowl" is the west basin, around (−120, 0). Scene 1d throws out of whichever upper door's throw lands nearer the bowl, in the open and outside the building. The coda catches that throw.

**Stage premises: measured.** Rounds 1–25 above cover:
- the landmarks;
- 1a–1d;
- the coda's grapple onto the flying flag;
- 2a–2c;
- 3b's low, mid and high shots;
- 3c;
- tutorial legs E, B and D.

**Left to the scene plans**, each with its own scene_trace check:
- the coda's tow route, from round 14's hook (ski down the bowl, jet up the central plateau);
- 3b's out-of-reach X shot and its short grenade (a mark beyond about 190 m);
- 3a, which is set-up and camera only (suits on the bridge firing sideways).

## Video 09: throwables (storyboard decided; scene plans ready; the asm plan follows the footage)

Backlog source: `docs/backlog/advent-laerning-throwables.md` (the developer's draft; its slide text is quoted below).

Concept sources (no deviation or under-playtest file touches them):
- `guidance/unbound - weapons - public summary.csv`, "grenade slot weapons":
  - "general": "grenades are built from a chassis and a payload; all fly the same trajectory";
  - chassis "(impact)": "explodes on impact"; "(bouncy)": "explodes 2[s] after impact (or after max time), can be bounced from surfaces"; "(sticky)": "explodes 2[s] after impact (or after max time), sticks to first surface"; "(mine)": "stays where it is (does hover), no friend or foe detection, explodes on contact or damage";
  - payload "(default)": "does damage"; "(kinetic)": "half damage, same knockback; can force flagdrop on direct hit"; "(shock)": "overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)"; "(rubber)": "makes one patch of the environment bouncy (100% return of kinetic energy) for short time";
  - "deployables": "alternative to grenades, one takes all greande slots"; "(marker)": "has target laser, marks enemies (one at a time) within certain range"; "(protector)": "has beam gun, shoots down incoming projectiles within certain range/frequency".
- `guidance/unbound - loadout.csv` rows "grenades" ("built modular from a chasis and the payload") and "deployables" ("an alternative to grenades and take up all grenade slots").

Game rules the scenes rely on (code, read for this runway):
- **Chassis and payload:** five chassis (`impact`, `bouncy`, `sticky`, `mine`, `ground_mine`; `unbound/common/weapon/impact_behaviors.hpp`) times four payloads (`explosive`, `impulse`, `shock`, `rubber`); every pair is its own `WeaponType` (`unbound/common/weapon/weapon_type.hpp`). Scene scripts pick one with `--grenade <chassis>:<payload>` (ego) or `grenade=` (agent).
- **Mines** (`physics/deployable_step.hpp` `stepMine`, `mineFromProjectile`): a thrown `mine` flies and settles mid-air as a hovering mine; a `ground_mine` is placed 2.0 m ahead of the placer on the floor (`learn08-stage-9`). Both are team 0 (no friend or foe), arm `k_mine_arm_delay_ns` (3 s) after they settle, and give the placer no grace: a placer still inside the capture radius at arming sets it off by walking out. Armed, a mine bursts on contact (capsule surface within `k_mine_radius_mm`) or when the tracked nearest agent inside the capture radius (80 % of the blast radius) moves away again. An unarmed mine is inert.
- **Shock** (`unbound/game/shock.hpp`, `physics/flag_step.hpp`): a hit removes 25 % of the target's current energy (times the blast falloff) as hitpoints and overcharges it for `k_overcharge_ns` (1 s). An overcharged agent's arm is inert: it can neither grab nor return a flag (`resolveFlagTouches`), and a direct hit drops a carried flag.
- **Rubber** (`unbound/game/rubber_patch.hpp`): for `k_rubber_patch_lifetime_ns` (5 s) every surface within the splash that faces the burst returns a bounce at full speed; no damage or push.
- **Marker turret** (`stepMarker`): it marks the nearest hostile agent its emitter can see within `Marker::range`, only once its beam rests on it. A marked enemy's path tube shows to the marker's side through walls (`docs/status/combat.md`), and a replay POV draws enemies by the POV agent's side's knowledge (`docs/status/presentation.md`), so the HoF's POV shows the mark.
- **Protector turret** (`stepProtector`): it tracks and shoots the closest hostile large projectile within `Protector::track_radius`: discs, bolts, thrown grenades, the launchers' shells and the mortar shell; never bullets, the rail slug or a flying flag. Only heavies with 5 grenade slots may carry it (`validateLoadout`).
- **Placement:** the arm key taps place a marker, protector or ground mine 2.0 m ahead of the placer (`learn08-stage-9`, any pitch −15° to −60°); `throw_hold:150@T` is a tap (video 08).

**Stage (developer): `dangerous_crossing_t2`, the team-2 flag stand.** It is DEEP's stand in `ctf` (teams 1 and 2 draw as CORE and DEEP). The manifest's `"rotate_quarter_turns": 1` turns it so world (x, y) = manifest (−y, x) (`world/map_compile_lib.cpp` `rotatePointQuarterTurns`), world yaw = manifest yaw + 90°. The team-2 flag sits at world (129217, 217161), z 110772 by the manifest; the stand is a platform at z 110.8 m, entered only through two 8 m doorways on its v faces, each a corridor under a deck slab into the open centre. It has side bays at |u| 4–9.3 and a roof. Its local axes lie at world yaw 60° (manifest −30°). Geometry: "Stage measurements (L-09-stage)" below. The Clear throws from the ground off the v+ face (the developer's spot) through the v+ doorway; 1d/1e mine that same doorway; the rubber hill of 2d is the v+ side too.

Cast (developer): the **HoF** is a DEEP heavy (team 2, `default.loadouts.cfg` loadout 3, its grenade set per scene) defending its stand; the **Clear** is a CORE medium (team 1, loadout 8, the grenade launcher in hand); the **capper** of point 2 is a CORE light at low health and no shield (`--shield 0`, `scene_replay`'s shield key from L-08-flag).

Points (N = 3). The info column shows a **growing bullet list** within a point (developer: "one bullet point per chassis/payload"): each segment's `body` is the list of 1–6 lines so far (`LESSON.md`: a listed body line is never wrapped and must fit 328 px), and the green keyword names the current chassis or payload. No `lesson.py` change (developer: no highlight of the newest line).

| scene | point | shots (stage) | keyword / new bullet (draft; final text in `09/lesson.json`) |
|---|---|---|---|
| 1a | 1 choose your chassis | the HoF in the v+ corridor; the Clear on the ground below the v+ face throws an `impact:explosive` up through the doorway; it bursts on the corridor wall. One over-the-shoulder shot | "impact": "impact: bursts where it hits" |
| 1b | 1 | the same throw and camera with `bouncy:explosive`: it ricochets through the stand and bursts later in the far corridor | "bouncy": "bouncy: bounces, bursts on a timer" |
| 1c | 1 | the same with `sticky:explosive`: it sticks to the corridor wall and bursts 2 s later | "sticky": "sticky: sticks, bursts on a timer" |
| 1d | 1 | the HoF's POV: it throws a `mine` into the v+ doorway, where it hovers, and backs off; the Clear jets in from the hill and sets it off | "mine": "mine: hovers, bursts on contact" |
| 1e | 1 | the same with a `ground_mine` placed on the corridor floor | "ground mine": "ground mine: on the floor, same trigger" |
| 2a | 2 choose your payload | the HoF by the flag; the low-health, shieldless capper lands near the entrance; the HoF throws `impact:explosive` at it and it dies | "explosive": "explosive: damage" |
| 2b | 2 | the same landing; `impact:impulse`: the light is pushed off the stand | "impulse": "impulse: half damage, full push" |
| 2c | 2 | the same landing; `impact:shock`: the light is overcharged and skis through the flag without grabbing it | "shock": "shock: drains energy, locks the arm" |
| 2d | 2 | the Clear throws a `impact:rubber` onto the hill near the entrance, jets up, lands on the patch and bounces into the stand; first person, then third person | "rubber": "rubber: makes a surface bouncy" |
| 3a | 3 or take a deployable instead | the HoF places a marker on a doorway and hides in the stand; its POV sees the Clear marked through the wall | "marker": "marker: marks enemies it sees" |
| 3b | 3 | the HoF places a protector in the doorway; the Clear switches to its grenade launcher and fires at the HoF; the protector shoots the shells down, the hits shown slowed (`marks` slow) | "protector": "protector: shoots down projectiles" |

Rules fixed for the scene plans:
- **1a–1c share one set-up and one camera**, only the chassis changes, so the difference reads by comparison. The throw needs no kill (it deals the HoF 47).
- **Points 2 and 3 are staged** in `PLAN-advent-09-payload.md` and `PLAN-advent-09-deploy.md`.
- **2a–2c share the capper's landing and the HoF's throw**; only the payload changes.
  - The capper's armour differs (developer): 20 % in 2a, 40 % in 2b and 2c. On a light, the shock deals more than the explosive (140 against 100), so no single armour separates the two.
  - Impulse shoves the capper on along its run, past the flag and out of the far doorway.
  - The 2c ski through the flag without a grab is recorded from the probe; a grep cannot pin an absence.
- **Bullet texts (measured with `lesson.text_width`, limit 328 px at 30 px; notes at 26 px):**

  | scene | new bullet | px | note | px |
  |---|---|---|---|---|
  | 1a | `impact: bursts on hit` | 290 | `same arc for all` | 188 |
  | 1b | `bouncy: bounces, 2 s` | 294 | | |
  | 1c | `sticky: sticks, 2 s` | 227 | | |
  | 1d | `mine: hovers, on touch` | 323 | `armed after 3 s` | 186 |
  | 1e | `ground mine: on touch` | 324 | | |
  | 2a | `explosive: damage` | 263 | `capper: 20 % armour` | 255 |
  | 2b | `impulse: pushes` | 229 | `capper: 40 % armour` | 255 |
  | 2c | `shock: drains, no grab` | 312 | `capper: 40 % armour` | 255 |
  | 2d | `rubber: a bounce pad` | 304 | `lasts 5 s` | 96 |
  | 3a | `marker: spots enemies` | 322 | `seen through walls` | 232 |
  | 3b | `protector: kills shells` | 289 | `shells, discs, grenades` | 272 |

  - The 2a–2c notes state the armour openly, so the difference is not hidden.
  - The draft's longer forms ("impact: bursts where it hits", 383 px) do not fit.
  - The summary bodies of the three rows measure 794, 633 and 560 px at 38 px, under the 1000 px limit.
- **Mine scenes (1d, 1e)**: the HoF leaves the capture radius before the mine arms (3 s, no placer grace); the Clear arrives after arming. The trace pins the detonation.
- **Grenade sets per scene** go through `--grenade`/`grenade=`; the HoF carries `arm=marker` or `arm=protector` in point 3.
- **Factions:** DEEP heavy HoF, CORE medium Clear, CORE light capper; `ctf` gives the colours, both flags drawn.
- **Summary rows (3):**
  - "chassis": "impact, bouncy, sticky, mine or ground mine";
  - "payload": "explosive, impulse, shock or rubber";
  - "deployable": "a marker or a protector instead".
- **Length:** about 55 s: logo 2 + title 1.5 + point 1 five scenes of about 3.5 s + point 2 three of 3.5 s and rubber 6 s + point 3 about 5 and 6 s + summary 2 + ad 4, less fades.

### Stage measurements (L-09-stage)

- Round 1: `learn09-stage-1`, BASE `0412e9a`, output in `probes/learn09-stage-1/output.txt`. Both sanity rows passed: the katabatic_t2 south roof reads z 113036, and the team-2 flag sits at world (129217, 217161), z 110772, as the frame predicts.
  - **Local frame** used by every later round: origin the stand centre (129175, 217192); u along world (0.5, 0.8660), v along (−0.8660, 0.5). World yaw 150 faces +v, −30 faces −v; the flag is at about u 0, v 0.
  - **Platform:** z 110772, standing from v −14 to +14 m (at u 0) and u −10 to +10 m (at v 0), with a lower ledge at z 109572 at |u| 11–12 m. Past that an agent falls on every side.
  - **Entrances (corrected after round 6 from the manifest boxes, in the local frame):** solid corner blocks fill |u| 4–14 m, |v| 4–14 m from the floor to z 120.8 m; the u faces are closed by walls (|u| 10–14 m, |v| ≤ 4 m, to z 118.8 m). The only openings at platform level are **two doorways on the v faces, |u| ≤ 4 m, z 110.8–118.8 m**, each a corridor (4 ≤ |v| ≤ 14 m) under a deck slab (underside z 118.77 m) into the open centre (|u|, |v| ≤ 4 m) under the shaft. Round 1's "open on every side" read only whether an agent stood on the floor, not walls. On the v− side the ground is flat at z 89.9–91.8 m from v −16 m outward (about 19–21 m below the platform); on the v+ side it is 92–99 m at v +16 m and climbs to a hill (107 m at v +30, 113–119 m at v +40).
  - **Above the platform:** upper decks at z 119.6–120.8 m on both ±u sides (u 5–12 m), with a central shaft (|u| ≤ 4 m, |v| ≤ 5 m) open down to the platform; a roof at z 128.8 m over |u| ≤ 10, |v| ≤ 14 m; a top block to z 141.8 m over about |u| ≤ 6, |v| ≤ 6 m. The ±u outer faces step down 120.8 / 110.9 / 100.9 m at |u| 12 / 14 / 16 m, too steep to walk.
- Round 2: `learn09-stage-2`, BASE `0412e9a`. Both sanity rows passed (the roof; an agent placed at the stand centre at z 110772 stays there).
  - **Throws from close below fail:** 243 Clear throws (impact, bouncy, sticky; ground spots u −6/0/+6 m, v −18/−22/−26 m; pitch 20–60°; tap at 300) all hit the v− face below the platform edge, at v −14.1 m and z 93.5–113.4 m, except one (u 0, v −26 m, pitch 60°: z 118.7 m at v −9.8 m, under the upper deck). The HoF at (0, −3) took no damage. The Clear has to stand farther back or jump.
  - **Hover mine (1d):** the HoF on the platform at v0 = 8 m, `look:150,-15@0`, `throw_hold:150@300`: the mine is a deployable from 1790 ms, hovers at local (0.2, 11.4), z 111.97 m (just inside the v+ entrance, 1.2 m over the floor) and arms at 4780 ms. Pitches −30° and 0° hover at z 111.11 and 112.89 m at the same v; throws from v0 0 or 4 m stop at v 3–7.5 m.
  - **Ground mine (1e):** `ground_mine` placed from v0 = 10 m at pitch −30 rests at local (0.0, 12.0), z 110.82 m; from v0 = 8 m at v 10.0 m (armed at 3850 ms).
  - **Jet entry from below fails:** a medium starting on the ground at v +20 / +24 m (z 97.8 / 100.5 m) with jump, jet 800–1800 ms with `thrust_z:u` and forward peaks at z 102.4–108.0 m, hits the v+ wall and ends on the ground at v 14.5 m. The hill reaches platform height at about v +33 m (z 110–111.6 m), so the entry starts there (round 3).
- Round 3: `learn09-stage-3`, BASE `a45ac82`. Both sanity rows passed (the roof; round 2's hover mine reproduced exactly).
  - **The gap above the platform is short:** at u ≈ 0 an upper deck's underside at z 118.7 m spans v −6…−13 m, so the v− entrance is about 8 m tall. Of 220 impact throws (u 0/−3 m, v −28…−44 m, pitch 50–80°, with and without a jump at 400 ms), none bursts on the floor: steep ones hit the deck underside (z 118.7 m), the face above the opening (z 119–128 m) or the top block (z 135–140 m); flat ones hit the face below the edge. From v −28 m pitch 50° hits the face at z 109.4 m and 53° the deck underside at v −6.6 m, so the floor lies in a narrow band between (round 4). Pitches ≥ 71° from v −28 m leave no burst within 5 s.
  - **Entry from the hill:** a medium on the hill at v +32/+36/+40 m (z 110.0/112.7/114.0 m), `look:-30,0`, `jump`, `jet:J`, `thrust_z:u:J/2`, `move:f:3000` all from the same time, stands on the platform for J = 900/1200/1500. Without `thrust_z` it never makes it, nor does J = 600. From v +36, J = 900 it lands at 1940 ms and stops at v −0.3 m.
  - **Mine scenes (1d, 1e), picked:** the HoF (ego, team 2, heavy) on the platform; the Clear (agent 1, medium, team 1) on the hill at local (0, +36 m), `1:look:-30,0@0`, and at 5000 ms `1:jump`, `1:jet:900`, `1:thrust_z:u:450`, `1:move:f:3000`.
    - Hover mine: HoF at v0 8 m, `look:150,-15@0`, `throw_hold:150@300`, `look:150,0@900`, `move:b:2000@1000` (it ends at v −8.9 m). The mine settles at 1790 ms and arms at 4780; the Clear reaches the platform at 6930 and the mine bursts at 6890, 1.03 m from it.
    - Ground mine: HoF at v0 10 m, `look:150,-30@0`, the same tap, look and retreat (ends at v −6.9 m). Placed at 860, armed at 3850; it bursts at 6900, 1.80 m from the Clear.
    - Both: the HoF takes no damage; the Clear takes 300 and lives. The 1000 ms retreat gives the same bursts. A Clear start at 6000 ms shifts every time by exactly 1000 ms. J = 1200 and 1500 do not trigger the mine (the Clear passes it); from v +40 m it bursts 2.6–2.7 m away.
- Round 4: `learn09-stage-4`, BASE `a45ac82`. All three sanity rows passed (round 3's pitch-53 throw reproduced at 1710 ms, local (−0.53, −6.64, 118.70)). **No throw from below the v− face lands on the floor:** at 0.25° steps (v −26/−28/−30/−32 m) every impact clips the platform edge (v −14.07 m, z 109.1–110.8 m) or hits the deck underside (z 118.70 m); the switch between the two is a single step. So 1a–1c do not throw from below the v− face.
- **Throw spot (developer, from play):** the Clear stands on the ground off the v+ face, at world (97060, 219476), z 101.0 m (local u −14.1, v +29.0), looking about yaw −5° (the line to the stand centre is −4.1°), and throws into the stand's opening; the grenades land "on the wall, halfway deep inside, close to the ground" (screenshots `screenshots/screenshot_20261214_095116.png`, `…095127.png`).
- Round 5: `learn09-stage-5`, BASE `ecc4b1b`. Sanity rows passed; the spot's ground reads z 101001 (screenshot 101002). From that spot, yaw −12.1…+3.9°, pitch 2–33°: every impact bursts on the v+ face at v 14.07 m; at yaw −4.1 its z climbs steadily from 102.6 m (pitch 2) to 112.1 m (pitch 32), so the sweep stopped before the throws got in.
- Round 6: `learn09-stage-6`, BASE `e7e05a3`. Sanity rows passed. Pitch 32–60° at yaw −8.1…−0.1°: 508 of 513 throws hit the v+ face at v 14.07 m (at yaw −4.1 z rises to 128.5 m at pitch 60, u ≈ −6.5): that is the corner block beside the doorway, so aiming at the stand centre from the developer's spot misses the doorway. Round 7 aims at the doorway (u −3…+3 m at v 14 m) and accepts a low first contact on the corridor's wall or floor, as the developer saw.
- Round 7: `learn09-stage-7`, BASE `e7e05a3`. All sanity rows passed (rounds 5–6 reproduced; a heavy placed at the corridor point (0, 6) stands at z 110772). Aimed at doorway points u −3…+3 m, v 14 m from the developer's spot, pitch 25–45°: 39 of 287 throws make a low first contact (|u| ≤ 4.3, z ≤ 114 m), 36 of them pass with the HoF at (0, 6) too. Every one hits the corridor's +u side wall (u 3.93 m).
  - **1a–1c pick** (most passing neighbours, then most HoF damage): Clear (team 1, medium, Clear weapons, slot 3) at (97060, 219476), `look:11.2,26.0@0`, `throw_hold:150@300`; HoF (team 2, heavy) at (123979, 220192, 110772), yaw −30 (local (0, 6)).
    - impact bursts at 1580 ms on the corridor wall at (123384, 225074, 113290), local (3.93, 8.96, 113.29): 2.5 m up the wall, 5 m inside; HoF −47;
    - sticky sticks there and bursts at 3580 (2 s later), HoF −47;
    - bouncy ricochets through the centre and bursts at 2230 in the opposite corridor at (134350, 209666, 117952), local (−3.93, −8.24, 117.95); HoF −0.
    - Margin: pitch 25.5 / 26.5 at the same aim, and aim points u −2 / 0 m at pitch 26, all pass.
  - The probe formats `look` yaw with one decimal, so the measured yaw is 11.2 (the aim's exact bearing is 11.17).
- `learn09-chassis-1`, BASE `e7e05a3`: the five point-1 scenes under `scene_replay --mode ctf --viewer 0` reproduce every `scene_trace` burst exactly (times + 3010 ms pre-roll). The mine scenes' Clear may start at 3500 instead of 5000 (bursts at 5390 / 5400, same distances). In 1e the Clear grabs the DEEP flag 1040 ms after the burst. The camera eye ground at local (−6, 46) is z 112364.
- `learn09-payload-1`, BASE `35139f2` (sanity: 1d's mine burst at 5390 reproduced):
  - **Capper run:** a light (team 1, shield 0) from local (0, 44), `1:jump`, `1:jet:700`, `1:thrust_z:u:350`, `1:move:f:3000` at 1000, then `1:ski:4000` at 1700. It lands in the v+ corridor at 3280 (v 11.7) and grabs the flag at 4160.
  - **HoF throw:** the HoF (ego) at local (−3, −3), `look:137.0,-6`, `--grenade impact:<payload>`, `throw_hold:150@2880`. It hits the capper at 3750 (v 5.9).
  - **No single armour separates the payloads.** On a light, shock deals at least the explosive's damage, so at armour ≤ 20 % both kill. At 40 %:
    - explosive does not kill, and the capper grabs the flag;
    - impulse lifts it over the flag (1.6 m) and out of the far doorway, with no grab;
    - shock lets it pass 1.27 m from the flag, with no grab, and on out.
  - **Margin:** press 2780 kept the impulse capper on the stand, and 2980 only grazed it (30 damage). Round 2 measures the margin.
- `learn09-payload-2`, BASE `35139f2`. Sanity: round 1's explosive row at 2880 reproduced.
  - **Throw sweep at pitch −6:**
    - explosive at 20 % kills from press 2800 to 2920;
    - impulse at 40 % passes from 2800 to 2880;
    - shock at 40 % passes from 2860 to 2960.
    - Pitch −7 and −5 fail at press 2880.
  - **Pick:** press 2880, pitch −6, for 2a–2c. All three payloads hit the capper at 3750, 5.9 m into the corridor.
    - Explosive deals 100 and kills.
    - Impulse deals 61. It speeds the capper along its run from 12.7 to 22 m/s: 1.6 m past the flag with no grab, out of the far doorway, down onto the ground below at 6460 (15 fall damage, alive).
    - Shock deals 140 and leaves it at 15 m/s. It passes 1.27 m from the flag with no grab, then goes out and down at 6930 (21 fall damage, alive).
  - **Rubber (2d), first search:** 840 runs, none qualifies.
    - Patches at the foot of the v+ face bounce the Clear at about 15 m/s, about 14 m below the platform, and that cannot reach the doorway.
    - Patches on the hill (v 22–36) gave no bounce for a hop.
    - Round 3 tries a high vertical fall onto the hill top (v ≈ 35, about a 28° slope). By hand, a fall at 16–20 m/s leaves the patch at about 25° up and reaches the doorway at z 111–116.
- `learn09-payload-3` … `-7`, BASE `35139f2`, all sanity lines passed: the rubber bounce for 2d.
  - Round 3: a jump on the slope drifts 4–7 m toward the stand, so a patch thrown at the Clear's own feet is missed.
  - Round 4: the first bounces land on the hill top but leave at only 11 m/s, too slow for the doorway.
  - Round 5: the landings also drift sideways, to u −2 to −6 m, so a patch thrown along u = 0 misses them.
  - Round 6: aiming the throw's yaw at the landing gives bounces of up to 17.3 m/s at 32°. The landings at u ≈ −4.6 then carry the Clear into the corner block beside the doorway.
  - Round 7, the pick:
    - The Clear starts at local (2, 40), i.e. 2 m to the side. It throws `impact:rubber` at `look:-58,-34`, tap at 300. The patch bursts at 1020 at local (−0.98, 34.51).
    - It looks back to `look:-30,0` at 1100. At 1300 it does `jump`, `jet:1100` and `thrust_z:u:1100`.
    - At 5160 it hits the patch falling at 17.3 m/s and leaves at 17.4 m/s, 22° up.
    - At 6460 it crosses the doorway at u −1.9, z 112224 (1.45 m over the floor), lands in the corridor at 6630 and stops at (−2.3, 8.1).
    - Neighbours that also qualify: jets 1200 and 1300 with the same aim, and five other aim cells with jet 1100. A 1400 jet reaches the doorway at floor height.
- `learn09-deploy-1`, BASE `35139f2`. Sanity passed: 1d's mine reproduced, and a probe-only trace line showed each deployable's mark, target and rounds.
  - **3a, marker:**
    - The HoF stands in the corridor at local (0, 12), `--arm-item marker`, `look:150,-30`, and taps at 300. The marker lands at exactly (0, 14), the doorway.
    - The HoF looks to `look:150,0` at 900, does `move:b:1500` at 1000 and `move:r:800` at 2500, and ends hidden in the side bay at (6.83, −0.96).
    - The Clear starts on the hill at (0, 44) and walks down from 3500.
    - The marker marks the Clear from 860 to the end of the run.
    - A longer back-off (2000 or 2500) ends at (3.3, −5…−9), not in the bay. A longer strafe stops at u 9.3.
  - **3b, protector:**
    - The same HoF start, `--arm-item protector`, `move:b:1500`. The protector lands at (0, 14), z 111272.
    - The Clear stands on the hill at (0, 36), (0, 40) or (2, 32), aims at the flag 0–4 m above the floor, and fires four launcher shells at 3500, 4200, 4900 and 5600.
    - In every run with the protector, it fires 16 rounds and destroys all four shells at v 22–23, and the HoF takes no damage.
    - Without the protector, at aim height 0–2 m, all four shells hit the HoF for about 155 each.
- **Capper armour (developer):** 2a's capper starts at 20 % armour, 2b's and 2c's at 40 %. The landing and the throw are the same in all three.
- **Mine door (developer):** 1d/1e mine the v+ doorway, the one the Clear throws through, as round 3 measured ("the other entrance" of the draft is dropped).

## Video 10: weapons (storyboard decided; stage not measured)

Backlog source: `docs/backlog/advent-learning-weapon-slots.md` (the developer's draft; its slide text is quoted below).

Concept sources (no deviation or under-playtest file touches them, except `deviation-mortar-fuse.md` for the mortar's fuse: it arms 0.5 s after launch and bounces 1 s before it bursts):
- `guidance/unbound - weapons - public summary.csv`:
  - "default weapons" / "general": "here we have a handful of weapons available in three alternatives: small, medium and large; those should be the bread-and-butter weapon";
  - "chaingun": "... high rof, small spinup time, no reload, best at continuous damage"; "impaler": "... high rof but long reload; best at burst damage"; "shuriken launcher": "... best alround"; "grenade launcher": "... large splash ...; best at denial of area"; the S/M/L sub-rows of the disc and grenade launchers: "only dps increase with size";
  - "unique weapons" / "general": "armor specific weapons that can have special effects"; heavy "(large)" "mortar" and "boom blaster";
  - "arm slot weapons" / "railgun": "as many shots as grenade slots, shots special reeeealy fast projectile".
- `guidance/unbound - loadout.csv`: "general" ("Slots in comon: melee, sidearm and small weapon slots"), "light" ("comes with no additional slot"), "medium" ("comes with an additional medium slot"), "heavy" ("comes with a medium and a large slot"), "specific" ("a mortar ... is only available in 'large' and thus restricted to 'heavy armor'").

Game rules the scenes rely on (code, read for this runway):
- **Categories** (`unbound/common/weapon/weapon_categories.hpp`): side arm, small, medium, large (plus melee and arm). The video uses these names; light, medium and heavy stay the suits' names (developer). The draft's gist line "side arm, light, medium, heavy" becomes "side arm, small, medium, large".
- **Suit slots** (`unbound/common/suit/suits.hpp` `capacity`): light side arm + small; medium + medium; heavy + medium + large. A medium weapon may ride a heavy's large carrier (`capacityHolds`, `unbound/game/loadout.hpp`). Mortar and boom blaster are large, so heavy only.
- **Main lines and their sizes** (`unbound/common/weapon/weapons.hpp`, `magazine.hpp`, `explosion.hpp`, `spinup.hpp`). Each S/M/L line differs in one attribute, as the draft says:
  - disc launcher S/M/L: blast yield 250 / 312.5 / 375 (push 4.0 / 5.0 / 6.0 kg·m/s); shuriken (the disc variant, no splash) hits 635 / 795 / 950;
  - grenade launcher S/M/L: pure push, ×1.0 / 1.24 / 1.5 (its damage is the push part, `bluntHitpoints`);
  - chaingun S/M/L: a round every 66.7 / 50 / 40 ms; spin-up 250 / 500 / 750 ms;
  - imploder S/M/L (and impaler, the variant without explosive tips): magazine 2 / 4 / 6.
  - **The side-arm column:** the chaingun line's side arm is the **pistol** (the chaingun S bullet and rate, 16-round magazine); the grenade line's is the **thumper** (one impulse grenade, push as the GL L, 800 ms cooldown); the imploder's is the **imploder XS** (1 round). There is no side-arm disc, so that cell is the U.
- **Unique weapons:** railgun (arm only, `fitsArmSlot`; slugs refill one per 30 s, `k_railgun_reload_ns` in `unbound/game/arm.hpp`); side arms revolver and shotgun; large mortar and boom blaster. The ball launcher is the tutorial's teaching side arm (`unbound/game/weapon_rating.hpp`) and stays out.
- **Side-arm draw:** 50 ms (`k_sidearm_switch_divisor`, a third of the suit's 150 ms switch; `docs/status/animation.md`, side-arm link). At x0.25 that is 200 ms of video, so 1d slows to x0.1 around the draw (500 ms).
- **Factions:** team 1 draws CORE, team 2 DEEP, team 0 MERC (`render::factionOfTeam`; `scene_script.hpp` `team` 0..4); faction styles differ in helmet and mail (`render/faction_style.hpp`).

**Stage (developer): `ubd_stalactite_s`, the team-2 (DEEP) bastion** (the flag terrace; `gen_stalactite.py` `stalactite_s_layout()`, bastion rectangle [−37, 27] × [−290, −246] m with the flag at (0, −237) for the south half, the north half its 180° image). The "long side ramp" is the ramp from the west gangway's end down to the plateau (`stalactite_s` ramp row in the module docstring's contract table). Not measured yet (L-10-stage).

Points (N = 5) and shots. The info column shows a growing bullet list within a point where a point has several segments, as in 09. Bullet texts are drafts, measured below; the final text lives in `10/lesson.json`.

| scene | point | shots (stage) | body / new bullet (draft) |
|---|---|---|---|
| 1a | 1 categories | a DEEP heavy (loadout: shotgun, impaler S, disc M, mortar) on the bastion; two CORE lights come up the ramp; it fires the mortar and both die | "large: mortar" |
| 1b | 1 | a CORE medium comes up the ramp; the heavy switches to the disc M and knocks it off the ramp | "medium: disc launcher" |
| 1c | 1 | a CORE light disc-jumps up to the bastion's front; the heavy switches to the impaler S and hits it twice in mid-air; it dies | "small: impaler" |
| 1d | 1 | a CORE light (capper) comes in fast from the right; the heavy turns, draws the shotgun (slowed x0.1 over the draw, a `slow` mark) and kills it at near point-blank range | "side arm: shotgun" |
| 2a | 2 main lines | **2 × 2 grid, the tiles play in turn** (the others hold a still: the first frame before their turn, the last after it). A DEEP medium on the bastion fires at a CORE light standing near the edge: disc M (two discs kill), GL M (the second or third shell knocks it off), chaingun M (melts it), imploder M (one burst kills). One grid segment per playing tile, so the body grows by one line per tile | "disc: all-rounder", "grenades: area denial", "chaingun: sustain", "imploder: burst" (one per segment, growing) |
| 2b | 2 | **2 × 2 grid, pairs play in sync:** top row disc M beside shuriken M, bottom row imploder M beside impaler M; the top pair plays, then the bottom pair (two segments). Body: the four 2a lines | note "shuriken: no splash", then "impaler: no splash" |
| 3 | 3 in every size | **4 × 4 grid, all 15 tiles play at once.** Rows disc, grenades, chaingun, imploder; columns side arm, small, medium, large; the top-left (side-arm disc) is the U. No headings on the grid (developer: it shows the alternatives, not each one in detail). A DEEP heavy fires at a CORE medium from the 2a spot, one weapon per tile (side-arm column top to bottom: U, thumper, pistol, imploder XS). No kill required | body, one line per row, top to bottom: "disc: damage", "grenades: damage", "chaingun: fire rate", "imploder: magazine" |
| 4a | 4 unique weapons | three-quarter orbit (from behind left round the front to behind right) of one model drawing the railgun (arm) and firing once | "railgun: arm only"; note "slugs regrow" |
| 4b | 4 | the same orbit round two models side by side, a MERC and a CORE suit: one draws the revolver and fires, then the other the shotgun | + "revolver: side arm", + "shotgun: side arm" |
| 4c | 4 | the same orbit round a DEEP heavy: it fires the mortar, then the boom blaster | + "mortar: large", + "boom blaster: large" |
| 5a | 5 slots per suit | three-quarter orbit round the back of a MERC light, showing its mounted weapons (side arm, small) | "light: side arm, small" |
| 5b | 5 | the same round a CORE medium | + "medium: + medium" |
| 5c | 5 | the same round a DEEP heavy | + "heavy: + large" |

Rules fixed for the scene plans:
- **No row labels** on the 4 × 4 grid (developer); the row differences are the body list, top to bottom in row order.
- **Grid captures:** 2 × 2 tiles fill 768 × 540 cells, so they are captured at 1536 × 1080 and scaled to half; 4 × 4 tiles fill 384 × 270 cells and are captured at 1024 × 720, as 06's 3 × 3 tiles. Every grid tile has HUD `no`.
- **The 2a and 2b stills** are the same captures as their playing turns: a still before the turn shows the frame at the turn's `in_ms`, a still after it the frame at its last played time (L-10-compose's `still` tiles). Consecutive segments of one point join by a cut, so the grid continues without a fade.
- **Orbits** use the track's `orbit` key (`tools/capture/advent/06/s3_orbit.track.ubd`). Point 4 orbits run from behind left round the front to behind right (270°); point 5 orbits run round the back.
- **Factions:** CORE attackers (team 1), DEEP defenders (team 2) in `ctf`; the MERC models of points 4 and 5 are team 0 in a `roam` scene on the same map.
- **Keywords** at 40 px bold (limit 328): "categories" 210, "main lines" 205, "in every size" 246, "unique weapons" 328 (at the limit; "uniques" if a later font change moves it), "slots per suit" 258.
- **Bullet widths** at 30 px (limit 328), measured with `lesson.text_width`: 1a–1d 187, 320, 199, 256; 2a 228, 306, 249, 218; 3 186, 264, 260, 281; 4 241, 253, 256, 187, 276; 5 292, 276, 272. Notes at 26 px: "shuriken: no splash" 237, "impaler: no splash" 224. Replaced as too wide: "grenades: damage per shot" 390, "imploder: magazine size" 342, "railgun: arm, slugs regrow" 372, "side arms: revolver, shotgun" 401, "heavy: + medium, large" 330. Point 4's growing body reaches five lines (limit 6).
- **Grid sync (ISSUE 26-12-11-04):** probe `learn10-grid-1` (BASE `33a6ec0`, `probes/learn10-grid-1/output.txt`) found no composer offset. Nine generated clips that turn white at source frame 60 all turn white at output frame 54 (sanity), and so do they when three of them start 50 ms late. Every video-06 grid capture starts at pts 0, 60 fps, 73 frames. The per-tile matches on the real 06 footage stay within ±1 frame of noise (low contrast). The issue's cause is not in `_segment_command`; video 10's grids rely on the composer as measured, and L-10-compose pins the alignment in a test.
- **Summary rows (6):** the draft's four with the slots row split into three (developer: "add 3 lines, for l/m/h suit"). Measured at 48 px bold / 38 px (limits 520 / 1000 px):
  - "categories" (252) : "side arm, small, medium, large" (551);
  - "main lines" (246) : "disc, grenade launcher, chaingun, imploder" (775);
  - "unique weapons" (394) : "railgun, many side arms and large weapons" (780);
  - "light suit" (214) : "side arm and small" (338);
  - "medium suit" (301) : "side arm, small and medium" (507);
  - "heavy suit" (246) : "side arm, small, medium and large" (619).
- **Length:** about 75 s: logo 2 + title 1.5 + point 1 four scenes of about 4 s + point 2 four turns of about 3 s and two pair turns of about 3 s + point 3 about 4 s + point 4 three orbits of about 3.5 s + point 5 three of about 3 s + summary 7 + ad 4, less fades.
- **Developer's spots (from play on the team-1 side, screenshots `screenshots/screenshot_20261214_141727.png` … `141745.png`, no coordinates):** 1a the mortar is fired from the bastion's gangway end along the gangway toward the ramp head ("far but in mortar reach"); 1b the medium comes up the serpentine and is shot down; 1c the light disc-jumps up from the ramp side and comes into sight over the gangway lip beside the bastion; 1d the capper comes in from the heavy's right, behind, along the back wall. The DEEP scenes use their point images P(x, y) = (−x, −y): the ramp head is east of DEEP's bastion, the serpentine west.

### Stage measurements (L-10-stage)

- Round 1: `learn10-stage-1`, BASE `874c445`, output in `probes/learn10-stage-1/output.txt` (tables T1–T4: floor and ceiling of the north base from the layer PNGs). All sanity rows passed: the katabatic_t2 roof 113036; flags at (0, ±237000, 186670); `spawnOnSurface` equals the layer-0 PNG at 8 points (diff 0), pool (0, 0) 67000, plateau 70000.
  - **North (DEEP) base, world frame:**
    - The bastion terrace spans x −98…+37 m, y 246…290 m. Its floor rises from 183.33 m at the back (y ≥ 280) to 186.67 m from y ≤ 261 to the front edge at y ≈ 246, where the floor falls to 164 m (y 244) and below 100 m (y 238). The flag's overhang lies at x −21…+21, y 243…251, 1 m lower (185.67).
    - The gangway floor is 183.33 m along y = 285 over the whole width x −272…+290; its cave-side lip wanders at y ≈ 270–278 (x −236…−98 and +40…+58 dip to 177–181 m at y 275). East of the bastion (x ≥ 40) the floor falls from the lip to 142 m at y 260 and 101 m at y 240: the cliff 1c climbs.
    - The serpentine's top lies west of the bastion (x −98…−26, y 230–245, rising 135→169→186 m into the terrace).
    - Ceiling along y = 285: 211–222 m (28–39 m over the gangway), lowest 210.9 m at x 130.
  - **Mortar reach (1a):** the heavy (`--weapons buckler,shotgun,impaler_s,disc_launcher_m,mortar --slot 4`) fires at 1010 ms in every run.
    - From M1 (33000, 278000), z 183440, pitch 10–17.5° the shell bursts on the gangway floor 173–235 m away: x 206186 at pitch 10 (burst 3670 ms), x 268212 at yaw 3.42 pitch 17.5 (5410 ms, on the ramp head's flat beyond x 217).
    - From M2 (20000, 262000), z 186660, x 205793 at yaw 7.28 pitch 10 (3970 ms), 220632 at yaw 10.03 pitch 12.5 (4390 ms).
    - Ceiling clearance stays ≥ 2.1 m up to pitch 17.5; pitches 32.5–42.5 scrape the ceiling (≤ 0.2 m). So the 1a shot is flat, pitch 10–17.5, and the decision rule's first branch holds: the two lights are met near the gangway end (x ≈ 200–270 m), the shell flies 2.7–4.4 s.
- Round 2: `learn10-stage-2`, BASE `2af555a`, output in `probes/learn10-stage-2/output.txt`. Sanity passed (the katabatic roof; round 1's M1 pitch-10 burst reproduced exactly).
  - **1a lights' run:** two CORE lights start on the ramp's top arc, L1 at (245280, 273280), L2 4 m behind at (248975, 271750). Both `look:157.5,0@0` and `move:f:20000@0`, then turn to `look:180,0` at 3850 (L1) and 4440 (L2), the tick each reaches y ≥ 284000. They climb at about 7.6 m/s from z 175.5 m and run west along the gangway at y 284.5 m, z 183.33.
  - **1a pick** (most both-killed neighbours, 4 of 6, then the largest burst x): the heavy at M1, `--slot 4` (mortar), `look:3.75,11.25@0`, `fire@750`. The shell bursts at 3700 at (218461, 283591, 184191), at the gangway end as the lights top the ramp, and kills both (1000 damage each). 37 of 665 runs kill both; the fire times 1000 and 1250 at the same aim also kill both with 4 neighbours each (bursts 3910 and 4130, x 216.8 and 215.5 m).
  - **1b, first try failed:** the heavy at (−10000, 256000) on the terrace firing the disc M with `aim_lead:1` never hit the medium on strip 0 before it reached terrace level (44 of 46 runs: no damage). The terrace's front edge hides the strip from there. Unshot, the medium walks strip 0 at y 245 from (−91.6, 169.5) at 500 ms to the terrace at x −37 (7500 ms, 7.8 m/s) and walks off the front at x ≈ −22 (9500 ms); so `off` must be judged against this baseline. Round 3 moves the heavy to the terrace edge above the strip.
- Round 3: `learn10-stage-3`, BASE `2af555a`, output in `probes/learn10-stage-3/output.txt` (with a 1 m floor table of strip 0 and the terrace edge). Sanity passed (the katabatic roof; the unshot medium at 500 ms reproduced).
  - 12 heavy spots on the terrace edge (x −45/−55/−65 m, y 249–251 m, all at z 186670), one disc M with `aim_lead:1@0`, fire 1000–6000. A run qualifies when the disc hits west of x −40 m and the medium then falls ≥ 5 m below the unshot baseline or leaves strip 0. 8 of 252 runs qualify, all at fire 5000–6000, when the medium is 2–7 m from the heavy's x.
  - **1b pick** (the only run whose fire-time neighbours ±250 both qualify): heavy at (−55000, 251000), `--slot 3` (disc M), `aim_lead:1@0`, `fire@5250`. The disc hits at 5310 at x −53.9 m (1155 damage, the medium lives), and the medium leaves the strip at 7030 and falls down the cliff (z 35 m at the end).
  - **Margin is thin:** one spot, three fire times (5000, 5250, 5500). The scene plan re-checks it under `scene_replay --mode ctf` (3010 ms pre-roll) before cutting on it.
- **1c approach (developer, F3, played on the south side; screenshots `screenshot_20261214_151449/151454/151457.png`):** run forward, jump and jet forward, a thumper shot down for a boost, keep jet and forward, stop the jet before the ceiling. Mirrored to the north: start S = (199999, 156107), grounded at z 126495; in flight at (142788, 192155, 187765), v (−20600, 13487, 21712); then P3 = (57358, 241679, 197635), v (−28098, 15601, −12877), just before the terrace. The light carries speed lance, thumper, impaler S.
- Round 4: `learn10-stage-4`, BASE `2af555a`. Sanity passed (S's spawn z 126494, the developer's 126495). Of 504 scripted flights from S (yaw 145/149/153, jump 500/1000, jet 1500–4500, climb 0–2000, thumper shot 100/300/600 ms after the jump at pitch −89/−60 or none) none qualifies. The thumper shot pushes (384 of 432 runs differ from their no-thumper twin); the best ten all shoot 300 ms after the jump, straight down. The closest, yaw 153, jump 500, jet 4500, climb 1000, passes 4.4 m from P3 at 6140 ms, but its apex (z 210 m) touches the ceiling, and it arrives too low and hits the terrace's east face (ends at (42.6, 265.3, 154.3)); the light takes 366 from its own thumper and lives.
- Round 5: `learn10-stage-5`, BASE `2af555a`; sanity passed (round 4's best reproduced). A late turn `look:175,0@5000` takes that flight over the terrace edge; a late climb burst changes nothing. No run qualifies, because the apex contact comes at 4510, before any late input.
- Round 6: `learn10-stage-6`, BASE `2af555a`; sanity passed. Measured with the light's real 1.8 m head and the ceiling bilinear between samples, round 5's flight grazes the ceiling by 29 mm at 4510 (vz 3839 → −154 in one tick: a real hit), and its "landing" is the light reaching the gangway at (37.0, 273.4) only at 13930. Of 288 lower variants (climb 600–900, thumper pitch −89/−80, turn 170–180), 193 stay clear of the ceiling, but none passes within 10 m of P3 or lands on the terrace.
- **Decision (planner, from the draft's "midairs the offender twice, dead"):** the light dies in mid-air in front of the bastion, so 1c needs no landing. Round 7 drops it, keeps the ceiling rule and adds the heavy's two impaler S hits.
- Round 7: `learn10-stage-7`, BASE `2af555a`; sanity passed. 9 of 36 flights stay clear of the ceiling (all with climb 800). With the heavy at three terrace spots firing impaler S (`--slot 2`, `aim_lead:1@0`, two rounds), 113 runs show two hits (401 each) and a mid-air death, but the death time did not move with the fire time.
- Round 8: `learn10-stage-8`, BASE `2af555a`; sanity passed (round 7's pick reproduced). The damage log settles it:
  - At default armour the light has 500 armour and 500 shield; its own thumper costs 188 shield at 850. The two rounds leave it at 10 armour, and the crash into the terrace's front face (environment damage) kills it. So at default armour the heavy does not get the kill. Without the heavy no flight dies before 9000 at any armour (the crash costs 116–150).
  - At `armor=60` or `40` the second round kills on its own tick, in the air: 54 of 189 runs.
  - **1c pick** (most neighbours, then highest armour, then flight order, then the earliest fire time):
    - **light:** `suit=light,team=1,x=199999,y=156107,yaw=152,weapons=speed_lance;thumper;impaler_s,slot=1,armor=60`. Actions: `1:look:152,0@0`, `1:move:f:15000@0`, `1:jump@500`, `1:jet:4500@500`, `1:thrust_z:u:800@500`, `1:look:152,-89@780`, `1:fire@800`, `1:look:152,0@820`, `1:look:175,0@5000`.
    - **heavy:** at spot A (25000, 252000), z 186670, `--slot 2` (impaler S), `aim_lead:1@0`, `fire@5500`, `fire@5800`.
    - **result:** hits at 5850 (401) and 6080 (211, the kill). The light dies in the air at (41309, 228605, 192876), vz −13.3 m/s, 6 m above the terrace floor and 17 m in front of the bastion's front edge. Fire at 5250 and 5750 also qualifies.
  - The light's apex is z 202.5 m, 2.2 m under the ceiling. Its path at 500 ms steps: (112, 194, 200) at 4000 → (78, 210, 201) at 5000 → (60, 219, 198) at 5500 → (43, 227, 193) at 6000.
  - Armour 60 is a staging choice: at default armour the two rounds fall 10 short. **Developer: no note on screen** for it.
- **1d (developer):** the capper needs no proper route. It spawns at the wedge behind the flag (the north wedge's apex at about (0, 285 m) points at the flag), as fast as the script can make it. `--agent` has no velocity key, so speed comes from a dash and a forward jet at start (round 9).
- Round 9: `learn10-stage-9`, BASE `c76b531`; sanity passed. The capper (light, `weapons=speed_lance;pistol;disc_launcher_s`) at (−3000, 283000) on the gangway (z 183330), yaw −86.01 toward the flag, `move:f`, `dash@40`:
  - on the ground it runs at 8.0–8.3 m/s (the dash adds nothing); with `jet:1500@0` it peaks at 18 m/s for 400 ms, then drops to 8.1 m/s;
  - spawned at z 192000 with the jet, it holds about 18 m/s to 1000 ms and 13.4–14.4 m/s to 1600 ms, reaching (−1120, 257923) at 1600. This is the only fast approach.
  - The heavy (`switch:1` = shotgun, `aim_at:1`) puts up to 8 pellets of about 33 (≤ 262) into it at about 7 m, from the right-behind (relative bearing −90…−127° at the turn), but never kills: a light has 500 armour and 500 shield, and the shotgun's cooldown is 900 ms (`weapons.hpp`: 8 pellets × 31, `k_alpha`). Armour 60 changes nothing (the shield takes the blast).
  - Round 10 sets the capper to `shield=0` and armour 30/40 (no note on screen, as for 1c).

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
| L-07-asm | `tools/capture/advent/07/lesson.json`, dry run, worktree render; `final/07.mp4` from `main` after merge (`PLAN-advent-07-asm.md`, P-REP-75); Pair low | L-07-outro, L-07-valley, L-07-wall | merged |

Video 08, in order:
- L-08-keys and L-08-compose are independent of each other (C++ and Python, disjoint files);
- the L-08-stage probes can run at any time;
- the scene pieces need L-08-stage, and the three on `dangerous_crossing_t1` share 08's `scene_lib.sh`. L-08-throw writes it first; L-08-flag and L-08-weapon wait for it;
- then L-08-asm.

| id | piece | waits for | status |
|---|---|---|---|
| L-08-keys | The `weapons` element's arm-row key cap lights while the arm key is held (`HudKeyLevels::arm` from `k_throw`/`k_weapon_slot_arm` live, from `throw_held` or an arm `select_slot` in scripted input and replays) (`PLAN-advent-08-keys.md`); Pair low | nothing | merged |
| L-08-compose | `lesson.py`: `pointers` and `boxes` on splits, `design` segments (text top half, two clips bottom half), `coda` after the summary (`PLAN-advent-08-compose.md`, P-REP-76); Pair normal | nothing | merged |
| L-08-stage | Planner probes, no plan of their own: "Stage measurements (L-08-stage)", rounds 1–27 (`probes/learn08-stage-*`) | nothing | done |
| L-08-throw | Point 1, scenes 1a–1d: 08's `scene_lib.sh`, `throw.sh`, six tracks, eight captures, `SCENES.md`, the F badge rectangle; checks pinned by probe `learn08-throw-1` (`PLAN-advent-08-throw.md`, P-REP-77); Pair normal. F badge rectangle 1324,1038,22,20 in a 1536 × 1080 capture (`08/SCENES.md`). `c1d_tp`'s final camera: `pose eye -185000,-92000,155000 at -183000,-137000,128000 fov 70` frames the upper door, the flag's arc and its landing | L-08-keys, L-08-stage | merged |
| L-08-flag | Point 2 (2a–2c) and 3c: the `--shield`/`shield=` key of `scene_replay` and `scene_viewer` (round 26), `flag.sh`, six tracks, `SCENES.md` sections, flag and rail pointer rows; scene commands and checks pinned by probes `learn08-flag-1`/`-2` (BASE `dbeb6e7`): 2b now kills with one disc at 5600 at `--armor 20 --shield 0` and returns at 8430 with `2:look:85.77,0@5800` + `2:move:f:3000@5800` (only +6° off the direct line returns, of 27 walks) (`PLAN-advent-08-flag.md`, P-REP-78); Pair normal. Track `fov` is horizontal (`render/fov.hpp`): at 1536 × 1080 the half-angles are 35° horizontal and 26.2° vertical; every later track budget uses them. The flag and rail pointer rectangles are in `08/SCENES.md` (`c2a_pov` raw 1800, `c3c_pov` raw 400) | L-08-throw | merged |
| L-08-weapon | 3a and 3b: `weapon.sh`, tracks, `SCENES.md` sections. Probes `learn08-weapon-1` to `-3` (BASE `efa1214`): 3a is CORE + DEEP only (no mode has a third team; developer's decision), with `switch:5` to select the arm slot (the arm key selects it only in the client keymap) and `fire` taps for single-shot arm weapons; 3b's X is at pitch 1.4 (mark 163 m, `reaches` 0, air burst 35 m short) (`PLAN-advent-08-weapon.md`, P-REP-79); Pair low | L-08-throw | merged |
| L-08-grapple | Point 4 (leg E) and the design-note clips (legs B, D) on `ubd_tutorial`: `grapple.sh`, `notes.sh`, four tracks, `SCENES.md`; probes `learn08-grapple-1`/`-2` (BASE `199cf33`): `scene_replay` runs ctf by default, so the trace runs 3010 ms ahead here too; the X aim is +4° beside the orb; a second arm tap cuts the rope on the next tick (`PLAN-advent-08-grapple.md`, P-REP-80); Pair low | L-08-throw | plan ready |
| L-08-coda | The coda clips: a light jumps off the team-1 flag building's top (a real airborne swoop, developer's decision), hooks the flag thrown as in 1d in mid-air and tows it 36 m off its landing. The draft's ski-and-jet route is out: once on the ground the hooked flag almost anchors the light (developer: short tow). `coda.sh`, one track, `SCENES.md`; probes `learn08-coda-1` to `-4` (BASE `1b0b403`); no C++ (`PLAN-advent-08-coda.md`, P-REP-81); Pair low | L-08-throw | plan ready |
| L-08-asm | `tools/capture/advent/08/lesson.json`, dry run, worktree render; `final/08.mp4` from `main` after merge; Pair low | L-08-compose, L-08-flag, L-08-weapon, L-08-grapple, L-08-coda (all merged; the grapple aim follow fix too, `c4_pov` re-checked in probe `learn08-asm-1`) | plan ready (`PLAN-advent-08-asm.md`, 94.1 s, P-REP-82) |

Video 09, in order: the L-09-stage probes first; L-09-chassis writes 09's `scene_lib.sh`, so L-09-payload and L-09-deploy wait for it; then L-09-asm. No C++ and no `lesson.py` change is planned.

| id | piece | waits for | status |
|---|---|---|---|
| L-09-stage | Planner probes, no plan of their own: the team-2 stand, entrances, the Clear's throw spot, mine spots, the capper's landing, the rubber hill, the marker and protector doorways ("Stage measurements (L-09-stage)"; probes `learn09-stage-1…7`, `learn09-chassis-1`, `learn09-payload-1…8`, `learn09-deploy-1…2`) | nothing | done |
| L-09-chassis | Point 1, scenes 1a–1e: 09's `scene_lib.sh`, `chassis.sh`, two tracks (`pov`, over-the-shoulder `s1_tp`), five captures, `SCENES.md`; the throw from the developer's spot through the v+ doorway, mines on that doorway, Clear start 3500; checks pinned by probe `learn09-chassis-1` (BASE `e7e05a3`, every 1a–1c burst exact under `scene_replay` ctf) (`PLAN-advent-09-chassis.md`, P-REP-89); Pair normal | L-09-stage (point 1 done) | plan ready |
| L-09-payload | Point 2, scenes 2a–2d: `payload.sh`, three tracks (`s2_in` stand-centre camera, `s2d_tp`, `s2d_pov`), eight captures, `SCENES.md` sections. Capper armour 20 % (2a) / 40 % (2b, 2c), the throw at press 2880 and pitch −6, the rubber run from local (2, 40) with jet 1100. Twelve checks pinned by `learn09-payload-8` (BASE `35139f2`) (`PLAN-advent-09-payload.md`, P-REP-90); Pair normal | L-09-chassis | plan ready |
| L-09-deploy | Point 3, scenes 3a–3b: `deploy.sh`, three tracks (`s3a_pov`, `s3b_pov`, `s3b_tp`), three captures, `SCENES.md` sections. Marker in the v+ doorway, HoF hidden in the side bay (6.83, −0.96); protector shoots four launcher shells 9 m outside the doorway. Nine checks from `learn09-deploy-2` (BASE `35139f2`) (`PLAN-advent-09-deploy.md`, P-REP-91); Pair normal | L-09-chassis | plan ready |
| L-09-asm | `tools/capture/advent/09/lesson.json`: 14 splits, the growing bullet lists, `x2`/`x0.25` marks, 3 summary rows, 53.8 s; dry run, worktree render; `final/09.mp4` from `main` after merge (`PLAN-advent-09-asm.md`, P-REP-92); Pair low | L-09-chassis, L-09-payload, L-09-deploy (all merged) | plan ready |

Video 10, in order: L-10-compose (Python only) and the L-10-stage probes are independent; the scene pieces need L-10-stage, and the first one writes 10's `scene_lib.sh`; then L-10-asm, which needs L-10-compose.

| id | piece | waits for | status |
|---|---|---|---|
| L-10-compose | `lesson.py`: grids of 4, 9 or 16 tiles (2 × 2, 3 × 3, 4 × 4), `still` tiles, a grid's audio from its first playing tile (`PLAN-advent-10-compose.md`); Pair low | nothing | plan ready |
| L-10-stage | Planner probes on `ubd_stalactite_s`: the DEEP bastion and the ramp; 1a mortar on two lights, 1b disc M off the ramp, 1c impaler S midair twice, 1d shotgun capper; 2a's edge light (disc M two kills, GL M knock-off, chaingun M, imploder M burst); the 4 × 4 spot; orbit centres for points 4 and 5. Rounds 1–8 done (geometry, 1a mortar double kill, 1b disc knock-off, 1c thumper flight and impaler kill): "Stage measurements (L-10-stage)"; open: 1d, 2a, the 4 × 4 spot, orbit centres | nothing | open |
| L-10-cats | Point 1, scenes 1a–1d: 10's `scene_lib.sh`, script, tracks, captures, `SCENES.md` | L-10-stage | open |
| L-10-lines | Points 2 and 3: the 2a turns, the 2b pairs, the 15 4 × 4 tiles | L-10-cats | open |
| L-10-orbits | Points 4 and 5: six orbit captures | L-10-cats | open |
| L-10-asm | `10/lesson.json`, dry run, worktree render; `final/10.mp4` from `main` after merge | L-10-compose, L-10-cats, L-10-lines, L-10-orbits | open |

Video 11 gets its storyboard in a later planner session and adds rows here.

## Known issues the pieces will meet

- 26-12-06-01: the first capture frame misses the match strip; clips start at `in_ms` 100.
- 26-12-06-06: the follow camera can sit inside walls; the roof scenes use `pose`/`orbit` keys where a wall is near.
- 26-12-08-03: the still-frame rule runs short on slowed captures; event stills are measured.
- 26-11-10-21: compass and keymap glyphs are about 6 px at 720p. The big shots are 1080 tall, so not hit.
- 26-11-18-09: a wall lock pops where a curved face crosses the 60° contour. The leaky tube crosses it on every loop, so the finale may show the pop.
- 26-10-01-07: a held lock keeps its into-wall drift (item f), and with forward held through a lock the suit can glide against its ski axis (item c, unverified). Scene 4's entry and jump-off meet both.
- 26-10-01-05: the attach arrow flashes for one tick at a ramp lip. `ubdev_ski_school` has no lip, so only the tube may show it.
- 26-12-07-16: the weapon list's grey labels are hard to read over a bright first-person weapon. 08's pointers aim at that list, so 2a and 3c check their stills for it.
- 26-12-13-08: the arm (F) row's label reads dim when lit, and the row stays unlit while a flag is carried. That weakens the 2a flag-row and 3c rail-row pointers. L-08-asm decides whether to point at them as they are or to wait for the issue's fix, and asks the developer.
- 26-12-06-06 again for 08: the flag building's interior (1a, 1b, 1d) is where a follow camera sits inside walls; use `pose` keys there.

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
- Video 08: `guidance/unbound - weapons - public summary.csv` says a suit without the utility arm can still return a flag, slowly. The game refuses any return (`armCanHandleFlag`), and the video follows the game. Whether that becomes a `guidance/deviation-*.md` is the developer's call. It does not block 08.
- Video 08 runs about 85–95 s by the estimate above; the developer decides at L-08-asm what to trim.
