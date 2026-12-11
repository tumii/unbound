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
| 07 | skiing | `merc.player` | later session |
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
| L-06-s5cam | Scene 5's camera becomes a `follow` on the jetter, so the dash lead reads on screen; one track line, a `rest.sh` re-run, `SCENES.md` scene 5 parts (`PLAN-advent-06-s5cam.md`, P-REP-69); Pair low | L-06-rest | plan ready |
| L-06-asm | `tools/capture/advent/06/lesson.json` (texts, eight segments, summary), a dry run and a worktree render; the main-checkout `final/06.mp4` is rendered from `main` after merge (`PLAN-advent-06-asm.md`, P-REP-68); Pair low | L-compose, L-06-dir, L-06-rest, L-06-s5cam | plan ready |

Videos 07–11 get their storyboards in later planner sessions and add rows here. L-keys and L-compose serve them unchanged.

## Known issues the pieces will meet

- 26-12-06-01: the first capture frame misses the match strip; clips start at `in_ms` 100.
- 26-12-06-06: the follow camera can sit inside walls; the roof scenes use `pose`/`orbit` keys where a wall is near.
- 26-12-08-03: the still-frame rule runs short on slowed captures; event stills are measured.
- 26-11-10-21: compass and keymap glyphs are about 6 px at 720p. The big shots are 1080 tall, so not hit.

## Open decisions for the developer

- Info and summary texts above are drafts; they live in each video's `lesson.json` and can be changed there without a plan.
