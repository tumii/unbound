# PLAN-advent-05-feature: "protect yourself", pistol against buckler on the arx novena roofs

Status: ready
Pair: normal (no C++; a shell script, tracks and JSON, judged from stills)
Backlog source: `docs/backlog/short-videos.md`, 5th video: "Feature: "Protect yourself" (light and medium on low health on arx novena stand (one standing on left one on right of flag house), light pistol fires on medium, who protects themself with the buckler, once the light reloads, medium switches back to its medium impaler and kills the light)"; runway `docs/plans/PLAN-RUNWAY-advent-videos.md` piece V5-feat.
Concept sources: none (video tooling; no game rule changes).
Owner of the plan: planner + developer.

## Goal

The first section of advent video 5, `generated/advent/05/feature.mp4`, a scripted scene on the `arx_novena_ta` team-1 flag stand.
- A DEEP light on one side-house roof empties its pistol magazine at a CORE medium on the other roof.
- The medium, low on armour, takes the first rounds while its buckler comes up, then blocks until the buckler's energy gives out on the 15th round.
- While the light reloads, the medium's impaler M kills it with two bolts.

The choreography and the low-energy break are the developer's decision. The roofs were chosen from the stills of probe `advent05-5`.

## Scope

- In:
  - `tools/capture/advent/05/feature.sh`: records the scene, checks it, then makes four captures and cuts them.
  - Four track files and `feature_edit.json`.
  - `tools/capture/advent/05/FEATURE.md`.
- Out:
  - The gameplay section (`PLAN-advent-05-gameplay.md`, which also owns the `series.json` edit).
  - `assemble.py 05`: the orchestrator runs it once both sections exist (runway row V3..5-asm).
  - Any change to `src/`, `scene_replay` or the capture tools.

## Current state

- `tools/capture/advent/04/feature.sh` is the model:
  - it records a `scene_replay` scene with `--digest`/`--trace`;
  - `expect` checks a digest line prefix and `expect_trace` a trace substring, stopping with `feature: <scene>: expected '<line>'` before any capture;
  - it then captures with `./play --config-dir ... --replay ... --capture ... --capture-track ... --capture-from ... --capture-to ... --capture-hud ...`, muxes with `tools/capture/mux.py` and cuts with `tools/clip_edit/edit.py`.
- `advent_config` (`tools/capture/advent/config.sh`) writes the HUD sets `no`, `killfeed` (kill feed only) and `ego` (the player HUD of the first person: bars, weapons, crosshair).
- Track grammar (`src/unbound/shell/camera_track.hpp` `parseCameraTrack`): `pose`, `pov @<ms> [<id>]` and `speed @<ms> <percent> [ramp <ms>]`, times multiples of 10 ms.
- Digest ms equal capture recording ms (`04/FEATURE.md`). Every edit list starts at `in_ms` 100 (ISSUE 26-12-06-01).
- `scene_replay` takes only catalogue map stems (`scene_replay_args.cpp`; `--map flat` is refused). `scene_viewer` has no `--mode`.
- Buckler rules (`unbound/game/buckler.hpp`, `unbound/kinematics/buckler.hpp`):
  - the melee key raises it from any slot (`physics/melee_step.cpp`: `melee_held`), so the medium keeps the impaler M in hand;
  - it blocks 200 ms after the raise and covers only its front half;
  - each absorbed hitpoint costs 2 energy, and the raised buckler drains 20 energy/s;
  - it drops when the wielder fires or runs out of energy.

## Design

### The scene (probes `generated/probe/advent05-7/` and `-8/`, BASE `885d17e`, variant e14)

Geometry (probe `advent05-3` map dump, `advent05-5` stills):
- Team-1 stand S = (168957, −311091, 49000).
- The flag sits in a courtyard on the roof of a long hall, between two side houses.
- The side-house roofs are centred at rel x ±20443, half extents 12800 × 14050, top at z 59600.
- The light stands on the +x roof at (184957, −311091), the medium on the −x roof at (152957, −311091): 32.0 m apart, both at z 59600.
- Seen from the courtyard's +y end, the light is on the left and the medium on the right, as the draft asks.

```sh
bazel-bin/tools/scene_replay/scene_replay --out generated/advent/05/feature_scene.ubreplay \
    --digest generated/advent/05/feature_scene.digest --trace generated/advent/05/feature_scene.trace \
    --mode tdm --map arx_novena_ta --viewer 0 --spawn-xy 184957,-311091 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 1 --armor 10 --name "deep light" --until 4500 \
    --agent 'suit=medium,team=1,x=152957,y=-311091,yaw=0,weapons=buckler;impaler_m,slot=1,armor=4,energy=14,name=core medium' \
    --do '0:aim_at:1@0,0:fire_hold:1100@500,0:reload@1600,1:aim_at:0@0,1:melee_hold:1000@600,1:fire_hold:500@1600'
```

`--until` is 4500 rather than the probe's 4000, so the scene covers the last capture (to 4300). Nothing is scripted after 2100, and the digest's lines describe the kill at 2040, so they are the probe's.

Measured timeline (digest ms = recording ms):

| time | event |
|---|---|
| 500, 570, …, 1550 | the light's 16 pistol rounds (70 ms apart); each lands 30 ms after it is fired |
| 530, 600, 670, 740 | rounds 1–4 hit the medium for 33 each: shield 500 → 368, armour stays 60 |
| 600 | the medium raises the buckler (`melee` event) |
| 810 … 1440 | rounds 5–14 blocked, 33 each; energy falls about 66 per block |
| 1510 | round 15: 14 blocked, 19 through; energy bottoms at 1 and the buckler breaks (trace `buckler_block … 1`) |
| 1580 | round 16 hits in full |
| 1600 | the light starts its reload (650 ms, ends 2250); the medium releases the buckler and fires the impaler M at 1600, 1750, 1900, 2050 |
| 1890 | first bolt hits the light: 402 (shield 500 → 98) |
| 2040 | second bolt: 148, the light dies, 210 ms before its reload ends |

Final: the medium alive at armour 60, shield 316.

`feature.sh` stops before any capture with `feature: scene: expected '<line>'` unless the digest has each line below (from the probe's `raw/e14.digest`) and the trace has the line `event buckler_block 0 1 14 pistol 152957 -311091 60600 1`.

```
kill t_ms=2040 killer="core medium" victim="deep light" weapon=impaler_m
hits source="deep light" target="core medium" count=6 damage=184
hits source="core medium" target="deep light" count=2 damage=550
final agent="deep light" alive=0 armor=0
final agent="core medium" alive=1 armor=60
```

### Four captures (all `--replay generated/advent/05/feature_scene.ubreplay`, config `generated/advent/05/config`)

| capture | from–to | track | HUD | shows |
|---|---|---|---|---|
| `wide` | 0–1100 | `feature_wide.track` | `no` | both roofs, the first four hits, the buckler going up, the first blocks |
| `buckler` | 900–1700 | `feature_buckler.track` | `no` | close on the medium: blocks flaring on the dome, the break at 1510, the hit at 1580 |
| `pov` | 1450–2100 | `feature_pov.track` | `ego` | the medium's first person: energy empty, buckler gone, impaler fire, the light falling |
| `kill` | 1700–4300 | `feature_kill.track` | `killfeed` | beyond the light looking back at the medium: both bolts arrive, the light dies and crumples |

Tracks:

```
# feature_wide.track: arx_novena_ta team-1 stand, from the courtyard's +y end, 30 m out and 10.4 m
# above the side-house roofs; the light (184957, -311091) on the left, the medium (152957, -311091)
# on the right, each 28 degrees off centre.
pose    @0 eye 168957,-281091,70000 at 168957,-311091,60500 fov 70
speed   @400 50 ramp 100
```

```
# feature_buckler.track: 6 m in front of the medium toward the light, 4 m to its +y side and 2.5 m
# above its roof, looking at its chest: the buckler's front half faces the camera's side.
pose    @900 eye 158957,-307091,62100 at 152957,-311091,60600 fov 60
speed   @900 40
```

```
# feature_pov.track: the medium's first person (agent 1) at half speed.
pov     @1450 1
speed   @1450 50
```

```
# feature_kill.track: 6 m beyond the light along the shot (+x), 2 m to its +y side, 2.5 m above
# its roof, looking at it; the medium far behind it; quarter speed over both bolt hits.
pose    @1700 eye 190957,-309091,62100 at 184957,-311091,60500 fov 60
speed   @1800 25 ramp 100
speed   @2150 100 ramp 100
```

Eye checks against the map dump:
- `buckler`'s eye x 158957 lies on the −x roof (x 135714 to 161271), y within ±14050 of the roof centre.
- `kill`'s eye x 190957 lies on the +x roof (x 176600 to 202200).
- The tower at rel (19843, −10509) (half 5120) spans y −326720 to −316480, clear of the `kill` eye (y −309091) and of the light.

Raw lengths by the 04 rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms), and the clips (`in_ms` 100):

| capture | raw | clip |
|---|---|---|
| wide | 400 + 133 + 1200 = 1733 | 1630 (`out_ms` 1730) |
| buckler | 800 / 0.4 = 2000 | 1900 |
| pov | 650 / 0.5 = 1300 | 1200 |
| kill | 100 + 160 + 1000 + 160 + 2050 = 3470 | 3370 (`out_ms` 3470) |
| section | | about 8100 ms |

`feature_edit.json`: the four clips in that order, hard cuts, `audio` true, each `in_ms` 100. Each `out_ms` is its measured raw length (ffprobe of `feature_<capture>_raw.mp4`) floored to 10 ms. The rule values above are the provisional ones.

### Length in the series

`final/05.mp4` = 8400 + feature + gameplay + shenanigans 5500:
- with the scripted gameplay (about 6270): about 28270 ms;
- with the real one (about 6186): about 28186 ms;
- both inside 28000–32000.

If a measured feature is under 7920 ms, the coder extends the `kill` capture's end by the shortfall, rounded up to 10 ms, and says so in `FEATURE.md`.

### Framing fallbacks (applied after the stills below)

- If a still shows an eye inside a structure, raise only that eye by 1500 mm.
- If an agent is out of frame, move only that eye 3 m further from its target along the eye-to-target line.
- If the buckler's dome is hidden by the medium's body in `buckler`, mirror that eye to the medium's −y side (y −315091).

`FEATURE.md` names every fallback used.

### Stills

`FEATURE.md` lists ffmpeg commands (as `SHENANIGANS.md` does) for frames of `feature.mp4`, frame = round(clip ms × 60 / 1000):
- `wide` at recording 600 (buckler up);
- `buckler` at 1440 (a block) and 1510 (the break);
- `pov` at 1600 (the first bolt leaves);
- `kill` at 2040 (death).

`FEATURE.md` states each frame from the rule.

### Blast radius

No header or C++ target. Files: `feature.sh`, four tracks, `feature_edit.json`, `FEATURE.md` (7 files, all in `tools/capture/advent/05/`). About 30–50 coder turns.

### Derived data

- None in sim, maps or snapshot.
- The scene's numbers belong to the current kernel (`k_kernel_identity_hash` 0xee984015f120775c, snapshot 84). A sim change stops `feature.sh` at its checks (runway "Branch rule").

## Acceptance criteria

1. `tools/capture/advent/05/feature.sh` exists and is executable. Run from a checkout with a display, it writes `generated/advent/05/feature.mp4` (1920×1080, 60 fps).
2. Before any `./play` call, `feature.sh` records the scene exactly as in "The scene" and checks the five digest lines and the trace line. A failed check exits non-zero with `feature: scene: expected '<line>'`.
3. The four tracks are as listed, apart from fallbacks named in `FEATURE.md`. Every `@` time is a multiple of 10.
4. `feature_edit.json` has the four clips in order, each `in_ms` 100 and `out_ms` = its measured raw length floored to 10 ms. `FEATURE.md` gives the measured lengths, and their total is at least 7920 ms.
5. `FEATURE.md` names the scene (agents, positions, keys, timeline), the captures, eyes, lengths, stills commands and fallbacks used.
6. `tools/run_tests.sh` stays green.

## Test contract

No public function is added. The tester adds nothing. Do not pin times, eyes or lengths in tests.

## Playtest steps

Next free `P-REP-NN` after the gameplay plan's. "Advent 05 feature":
- Watch `generated/advent/05/feature.mp4` at 1080p (rebuild with `tools/capture/advent/05/feature.sh` from the main checkout; needs a display).
- Correct:
  - wide: the light (left roof) and the medium (right roof) face each other across the courtyard; the first rounds hit the medium, then its buckler dome goes up;
  - buckler: rounds flare on the dome until it breaks, then one more round hits;
  - pov: the medium's energy bar is empty and its shield lowered, its impaler fires, the light falls far ahead;
  - kill: two bolts come at the camera past the light, it dies at the second and crumples.
- Wrong: an agent out of frame, an eye inside a house, the dome never visible, the light still firing after the kill.
- Over-corrected: the wide eye so far out the agents are specks.

## Sequencing

1. The four tracks and `feature_edit.json` with the provisional `out_ms` (1730, 2000, 1300, 3470).
2. `feature.sh`: build, `advent_config`, scene, checks, captures, mux, edit.
3. Run it, measure, set the `out_ms` values, take the stills, apply fallbacks if a still calls for one.
4. `FEATURE.md`.

This plan runs in parallel with `PLAN-advent-05-gameplay.md` (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the script's checks are listed.
- [x] Numbers from probes advent05-3, -5, -7, -8; lengths recomputed by the 04 rule.
- [x] Current state cited from `04/feature.sh`, `config.sh`, `camera_track.hpp`, `scene_replay_args.cpp`, the buckler headers and `melee_step.cpp`.
- [x] Probe results with passed sanity lines.
- [x] Shot times are multiples of 10 ms; no "with tests".
- [x] No dependency edge; no sim change.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
