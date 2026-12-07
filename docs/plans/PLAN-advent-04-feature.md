# PLAN-advent-04-feature: "Spot an enemy", laser spot and marker-turret spot for advent video 4

Status: ready
Pair: normal
Backlog source: `docs/backlog/short-videos.md`, 4th video: `Feature: "Spot and enemy" (heavy and medium bot on one team on katabatic, light bot doing a side route, once it is spotted by wrist laser by the medium in mid field, once by a spotter turret placed on its route, both times a short pov of from the heavy showing the ping and full information that is relayed)`
Concept sources: none changed. The scenes use the knowledge rules as they are (`unbound/game/knowledge.hpp`, `src/unbound/visibility/knowledge.hpp`). No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 4's first section shows the information game. An enemy light skis across katabatic_ta, and team 2 knows nothing of it. A medium's wrist laser spots it once, and a marker turret spots it once. Each time the heavy at its flag sees, in first person, the light's knowledge marker and nameplate appear and the spot callout arrive in chat.

The developer decided (planning session) that the light runs the existing V2/V3 route `routes/katabatic_ta.json` instead of a new side route, with the medium and the turret placed beside it.

## Scope

- In: `tools/capture/advent/04/feature.sh`, four camera tracks, `feature_edit.json` and `FEATURE.md`. Together they produce `generated/advent/04/feature.mp4`, two scenes of two shots each, about 8.3 s.
- Out:
  - any change to game, scene or replay code;
  - the minimap and compass in a replay follow (ISSUE 26-12-06-19: not drawn, so they are not part of the shot);
  - the gameplay section (`PLAN-advent-04-gameplay-rail.md`);
  - running `assemble.py 04`.

## Current state

- `tools/capture/advent/03/feature.sh` and `FEATURE.md` are the template:
  - `run` and `expect` shell functions over `scene_replay --digest`;
  - a config dir with `self_view = high`;
  - `./play --replay … --capture … --capture-track … --capture-from/--capture-to`, `mux.py`, `clip_edit/edit.py`.
- **Knowledge in a replay.** A camera that follows an agent in first person (`pov <id>`) draws enemies by that agent's side's knowledge.
  - The knowledge is gathered from nothing when the side changes, and third-person and pose shots see everything (`docs/status/presentation.md`, enemy information).
  - With full information (4 quarters, or tracked) the renderer draws the enemy's nameplate. With 1 to 4 quarters it draws the box-corner knowledge marker (`src/unbound/render/renderer3d_impl.cpp` ~622-643).
  - Both are ImGui overlays projected from world positions, with no occlusion or distance cut (`src/unbound/render/hud_overlays_3d.hpp`). The marker box is at least 24 px wide (`k_marker_half_width_min_px`, `src/unbound/render/knowledge_marker.hpp`).
  - They are drawn only when the capture's HUD layout has an enabled element.
- **Tracking.** A laser of the side resting on an enemy, or a marker turret of the side marking it, makes it tracked for `k_laser_track_duration` = 3 s, and tracked means full information (`stepKnowledge`, `src/unbound/visibility/knowledge.hpp`). A marker turret marks hostile agents within `Marker::range` = 100 m in line of sight (`unbound/common/weapon/marker.hpp`).
- **Spot callout.** A newly marked enemy posts a team chat line from the spotter, "Spotted [speed] [damage] <suit> [role] <area>" (`docs/status/network.md`).
  - `GameHost` sends it to the record feed, so a `scene_replay` recording holds it (`src/unbound/server/game_host.hpp` ~254).
  - Replay playback publishes every `k_chat_line` (`src/unbound/session/session_feed.cpp` ~286).
  - The chat window is drawn by `src/unbound/app/main.cpp` ~1922-1960 from the layout's first enabled `type=chat` element. Its lines fade with age on the session's steady clock.
- **Large-carrier laser.** A heavy with its large carrier current has an always-on laser (`docs/status/combat.md`). Aimed at the light, it spots it from 525 m (probe `advent04-2`), so the heavy here holds slot 2.
- **Probes.** All on BASE `9e9e213`, kernel `0xee984015f120775c`, in `generated/probe/advent04-1/`, `-2/` and `-3/`. The scene viewer's knowledge is emulated by running `visibility::KnowledgeTracker` for side team 2 over the recorded worlds.
  - Recording ms equal digest ms: the flag grab sits at 71400 in both (`advent04-1`).
  - The route bot alone: team 2 knows nothing of the light (q = 0) until 45900 ms, when the light comes within 250 m of team 2's stand at (184221, 209876, 32000) (`advent04-1`).
  - Scene L (`advent04-3`, variant `L44700`):
    - the medium's laser first rests on the light at 45030;
    - q = 0 and not tracked on every row before;
    - tracked with q = 4 from 45100;
    - chat at 45030 from agent 2: `Spotted fast full Light Flex Center`;
    - no chat from the heavy.
    - Starting the laser at 44400 lets the medium's own sight add a quarter at 44800, so 44700 is used.
  - Scene T (`advent04-2` and `-3`):
    - the turret lands at (6820, -392837, 65720) at 1050;
    - it first marks the light at 14430, with q = 0 and not tracked before;
    - tracked with q = 4 from 14500;
    - chat at 14430 from agent 2: `Spotted fast full Light Flex Center`.
  - Light positions: at 45030, (116681, -62925, 10201), 57.8 m from the medium and 280 m from the heavy; at 14430, (-9135, -399993, 68819), 17.8 m from the turret and 638 m from the heavy.

## Design

### Scenes

Both use `--map katabatic_ta --mode ctf --route-agent "0=routes/katabatic_ta.json" --viewer 0`.
The heavy in both is `--agent 'suit=heavy,team=2,x=179083,y=208751,yaw=248.2,slot=2'` with `--do '1:aim_at:0@0'`: it stands by its flag and keeps the light under its crosshair the whole run.

| scene | `--until` | medium (agent 2) | medium actions |
|---|---|---|---|
| laser | 48000 | `suit=medium,team=2,x=137196,y=-114576,yaw=0` | `2:look:0,0@0`, `2:aim_at:0@44700`, `2:laser:1500@44700` |
| turret | 20000 | `suit=medium,team=2,x=4820,y=-392837,yaw=0,arm=marker` | `2:look:0,0@0`, `2:throw@500`, `2:look:-32,0@1100`, `2:move:f:9000@1200` |

- In the laser scene the medium stands 40 m to the right of the light's descent, faces away until 44700, then turns onto it and lasers.
- In the turret scene the medium places the turret 2 m ahead (it lands at 1050) and walks off at −32° (away from the path), out of the light's way and its own view of it.
- Each `--do` element is its own argument, as the probes ran them.
- `feature.sh` records each with `--digest` and `--trace`, as `run <scene> <until> …` writing `generated/advent/04/feature_<scene>.ubreplay`, `.digest` and `.trace`.

**Checks (`feature.sh` exits 1 with `feature: <scene>: expected '<line>'`):**
- Each digest holds these lines (both scenes give the same four in the probes):
  - `hits source="bot_light" target="bot_light" count=1 damage=2`
  - `final agent="bot_light" alive=1 armor=498`
  - `final agent="bot_heavy" alive=1 armor=3500`
  - `final agent="bot_medium" alive=1 armor=1500`
- The turret trace holds a line containing `deployable 1 2 marker 6820 -392837 65720 ` (`scene_runner.cpp`'s `deployable <id> <owner> <kind> <x> <y> <z> <hp> <armed>`).

A kernel change that moves the route or the turret stops the script before the captures.

### Shots

There are four captures, two per recording: a spotter shot (third person, pose eye) and the heavy's first person. The edit list joins them with hard cuts: laser spotter, laser POV, turret spotter, turret POV.

The heavy's first person starts about 300 ms before the mark. Its knowledge starts from nothing at the capture's first frame, so the marker, nameplate and chat line appear on screen.

| capture | replay | from–to | track | view |
|---|---|---|---|---|
| `laser_spot` | `feature_laser` | 44300–45500 | `feature_laser_spot.track` | `--capture-view third` |
| `laser_pov` | `feature_laser` | 44700–47300 | `feature_laser_pov.track` | none (pov key) |
| `turret_spot` | `feature_turret` | 13900–14900 | `feature_turret_spot.track` | `--capture-view third` |
| `turret_pov` | `feature_turret` | 14100–16700 | `feature_turret_pov.track` | none (pov key) |

Tracks:

```
# feature_laser_spot.track
pose  @44300 eye 138488,-117828,28539 at 116681,-62925,11101 fov 70
speed @44800 50 ramp 100
# feature_laser_pov.track
pov   @44700 1
# feature_turret_spot.track
pose  @13900 eye 10468,-391201,70000 at -9135,-399993,69719 fov 70
speed @14200 50 ramp 100
# feature_turret_pov.track
pov   @14100 1
```

Each file starts with `#` comments naming the scene and the shot, as video 3's tracks do.

How the eyes were derived:
- **Laser eye:** 3.5 m behind the medium's feet (137196, -114576, 26039) on the line away from the light's position at the mark, and 2.5 m above them. It looks at the light at 45030 plus 0.9 m.
  - The medium sits about 10° below the centre, and the light's approach (at 44500, (108017, -81503, 18662)) about 19° to the side, both inside fov 70.
- **Turret eye:** 4 m behind the turret on the line away from the light at the mark, at z 70000 (4.3 m over the turret's centre). It looks at the light at 14430 plus 0.9 m.
- No probe rendered either eye. Sequencing step 2 checks them.

Raw lengths and clips (`in_ms` 100 everywhere, ISSUE 26-12-06-01):

| capture | raw length | clip | finished |
|---|---|---|---|
| `laser_spot` | 500 + 133 (ramp at 75 %) + 1200 (600 at 50 %) = 1833 ms | 100–1830 | 1730 ms |
| `laser_pov` | 2600 ms | 100–2600 | 2500 ms |
| `turret_spot` | 300 + 133 + 1200 = 1633 ms | 100–1630 | 1530 ms |
| `turret_pov` | 2600 ms | 100–2600 | 2500 ms |

Total: 8260 ms. The raw lengths are from the track keys; `out_ms` is cut to the measured raw length if `mux.py` gives a shorter file.

`feature_edit.json`: output 1920×1080, 60 fps, crf 18. Four clips in the order above, each `../../../../generated/advent/04/feature_<capture>_raw.mp4` with `audio: true`, hard cuts.

### HUD

`feature.sh` builds `generated/advent/04/config` as video 3 does (shipped defaults, `self_view = high`) and adds `spot.hud.cfg` there. It is `configs/video.hud.cfg` with:
- the `score` and `announce` elements emptied, by the same `sed` video 3 uses for `killfeed.hud.cfg`;
- two lines appended after the last `hud_element_*` and after the last `spectator_element_*`, each numbered one above the highest existing index of its kind:
  - `type=chat name=chat anchor=top-left offset=52,204 size=344,240`
  - `type=crosshair name=crosshair anchor=center offset=0,0 file=default`

  Both are copied from `configs/pov.hud.cfg`.

Every capture uses `--capture-hud spot`.

### Public API sketch

No C++ or Python API change. The contracts are the script's checks and messages above.

### Blast radius

No target's sources change. New files: 7 in `tools/capture/advent/04/` (`feature.sh`, four tracks, `feature_edit.json`, `FEATURE.md`). One module, about 40 to 70 coder turns including the still checks.

### Derived data

None in the tree. The scenes depend on kernel `0xee984015f120775c`, the route file and the knowledge rules. A change to any of these (for example `k_vision_range_mm`, the stand sphere or the marker range) can bring the first quarter before the mark, or move the mark itself.
- `feature.sh`'s digest and turret checks catch a route or placement change.
- A pure rule change is caught only by watching (P-REP-45).

## Acceptance criteria

- `tools/capture/advent/04/` holds `feature.sh` (executable), `feature_laser_spot.track`, `feature_laser_pov.track`, `feature_turret_spot.track`, `feature_turret_pov.track`, `feature_edit.json` and `FEATURE.md`.
- `feature.sh` runs both scenes with exactly the agents and actions of "Scenes".
  - It checks the four digest lines in each, and the turret line in the turret trace.
  - It stops with `feature: <scene>: expected '<line>'` on a miss, before any capture.
- The tracks hold the keys of "Shots"; all times are multiples of 10.
- The four captures use the windows and views of the capture table and `--capture-hud spot`.
- The `spot.hud.cfg` that `feature.sh` generates adds a chat and a crosshair element to both element sets of the video HUD, without score and announce.
- `feature_edit.json` holds the four clips in the order laser spot, laser POV, turret spot, turret POV, each with `in_ms` 100.
- `FEATURE.md` lists:
  - both scenes' arguments and checks;
  - the capture lines;
  - for each POV clip, the frame where the knowledge marker and nameplate first show and the frame where the chat line first shows (or "not drawn", see Sequencing step 3);
  - a still list: laser on the light, turret beam on the light, both pings;
  - the finished length.
- `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

No new tests: the plan adds scripts and data only.
Do not test the eyes, the times or the clip lengths: they are tuning.
Smoke: `tools/capture/advent/04/feature.sh` on a machine with a display writes `generated/advent/04/feature.mp4` (P-REP-45).

## Playtest steps

- P-REP-45 Advent 04 feature: from the main checkout run `tools/capture/advent/04/feature.sh` (needs a display) and watch `generated/advent/04/feature.mp4`, about 8.3 s.
  - Correct:
    - (1) from behind a medium, it turns and its wrist laser lands on the light skiing down the slope;
    - (2) the heavy's first person at its flag: a distant point under the crosshair gets four box corners and the light's nameplate, and "Spotted fast full Light Flex Center" appears in chat;
    - (3) a marker turret on a crest turns its beam onto the light as it comes over;
    - (4) the same ping in the heavy's view, from much further away.
  - Wrong:
    - corners already showing at the first frame of a POV shot;
    - no marker;
    - the heavy looking away from the light;
    - a spotter shot from inside the terrain.
  - Decide: whether the turret POV (light 640 m away, barely a dot) reads, or the heavy should stand nearer the field in a later round.

## Sequencing

1. `feature.sh` up to the two scenes and their checks (no capture yet). Run it: both checks must pass with the numbers of "Scenes".
2. The four tracks, the HUD file and the captures. Check stills:
   - `laser_spot` at recording 45030;
   - `turret_spot` at 14430;
   - each POV at its mark + 100 ms (45130, 14530).

   If a spotter still shows the camera in terrain, or the medium or turret out of frame, change only that eye: raise it 2000 mm in z, then, if still blocked, halve its distance behind the subject. Note the change in FEATURE.md.
3. If the POV still shows the marker and nameplate but no chat line, keep the shot. Write "chat line not drawn in replay capture" in FEATURE.md and file a `low` issue (area `replay`, locus `src/unbound/app/main.cpp` chat overlay) without fixing it. The marker and nameplate carry the scene.
4. `feature_edit.json` from the measured raw lengths, then `FEATURE.md`.

This plan's files are `04/feature*` and `04/FEATURE.md` (`spot.hud.cfg` is generated under `generated/`, not committed). It runs in parallel with `PLAN-advent-04-gameplay-rail.md` (`04/gameplay*`, `GAMEPLAY.md`, `series.json`).

## Out of scope / follow-ups

- A real flank route for the light (the draft's "side route"), if the developer wants it after watching.
- ISSUE 26-12-06-19 (no minimap in a replay follow): with it fixed, the minimap glyph would be a third channel of the relayed information.

## Open questions

None.
