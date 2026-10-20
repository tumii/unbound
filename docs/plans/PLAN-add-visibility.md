# PLAN-add-visibility: enemy information gathered by sensors, vision and lasers, shown as corner markers, minimap glyphs and health bars

Status: ready
High pair: no (one new pure package, one new state leaf, HUD gating in the 3D overlays and the overview; no sim, wire or snapshot change)
Backlog source: none; the developer's draft, given in the planning session and quoted under "Draft" below.
Concept sources: `guidance/unbound - hud.csv` ",minimap,"freely scaleble, same view as spectator top-view but ofc. only known objects are shown.""; `guidance/unbound - gunplay.csv` ",idea,"marking enemies helps your team in positioning, focus fire etc. (marked enemies are visible on minimap for like 2[s])""; `guidance/unbound - gameplay.csv` ",routes,"... since the game features high visibility, sight-blocking elements are to be placed generously. ... if one skiis on the bottom half one is easily spotted, if one however manages to travers that part on the top side spotting would be much harder."". No `guidance/deviation-*.md` touches these rows. The draft's 3 s laser tracking replaces the CSV's approximate "like 2[s]" (developer's word; see "Developer decisions").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Draft (developer, verbatim)

> Currently, all friends an foes feature their health bar at all times.
> This plan shall introduce a concept of visibility and information.
> Information statuses:
> No information: target not visible in minimap, no outline, no bar
> Full information: target on minimap, four corner outline, health bar
> Tracked: full info + predicted trajectory
> Sparse information: minimap: only circle without type marker, outline filling (see below), no health bar
> How to gather information:
> The own flagstand has 100m full detection range and 250m sparse detection range, meaning: all enemies in the inner sphere are fully detected for all of the home team, in the outer sphere, sparse info is provided in 3 rings (50m apart)
> Any enemy that is directly hit with any targeting laser is tracked for 3s, then information decays as usual.
> Information gathering by player vision: for .5s within clear view of the player, a quarter of information is gathered, it takes the same amount of time outside vision to loose this quarter. Full information is given at 4/4 quarter
> How is it visualized? The enemy gets an box edge marker (compare flag indicator), starting top left, then bottom left (filling counterclockwise) in its teams effect color.
> All flags are always fully tracked off stand.
> For this first plan, the visibility can be handled purely locally, but mid-term it should be a server side decision.
> We need to figure out how to determine detection in the most compute-cost-efficient way without detection through walls etc.
> To start with, let's have every player also have 10m/25m detection (as the home stand), and then derive some criterion for "what is seen" by the player.
> Side task: the "shield" overlay over the health bar shall be in the enemies effect color (like their shield)

## Developer decisions (2026-10-19)

- V1 **Team-shared knowledge.** One knowledge record per side and enemy. Every sensor of a numbered team (its flag stands, every teammate's sphere, vision and laser) feeds that team's record. In a teamless game (team 0) each player is their own side.
- V2 **Spheres sense through walls.** The stand and player detection spheres check distance only, never line of sight. Only player vision needs a clear line of sight.
- V3 **Flags only, no flight path.** "All flags are always fully tracked off stand" means the flag objects are never hidden by knowledge: the minimap pennants and the CAPTURE/RETURN markers stay exactly as today. A flag carrier follows the normal information rules. No flag flight prediction.
- V4 **Enemy names only at full.** An enemy's name shows only together with its health bar (full information or tracked). Teammates are unchanged: always name, health bar and minimap glyph, and no corner marker.
- V5 **Laser tracking lasts 3 s** (draft), not the gunplay CSV's approximate "like 2[s]".

## Planner decisions

- D1 **One number per enemy: gathered time.** Knowledge of one enemy is `gathered_ns` in `[0, 4 × 500 ms]` plus an optional `tracked_until`. Quarters = `floor(gathered_ns / 500 ms)`: 0 none, 1 to 3 sparse, 4 full. Tracked = `tracked_until > now`, and it always reads as 4 quarters. Every source works on this one number, so "decays as usual" is the same rule after vision, after a sphere and after tracking.
- D2 **Per update, in this order, for each enemy:**
  1. `floor` = the most quarters any of the side's spheres gives it, times 500 ms.
  2. If one of the side's lasers rests on it this update, `tracked_until = now + 3 s`.
  3. Tracked: `gathered = 2 s`. Else, if seen: `gathered = min(2 s, gathered + dt)`. Else: `gathered = max(0, gathered − dt)`.
  4. `gathered = max(gathered, floor)`.

  So leaving a sphere ring or the end of a track starts a decay of one quarter per 500 ms. Vision adds on top of a ring's floor.
- D3 **Sphere quarters.** Distance `d` from the sensor point to the enemy's capsule centre: `d ≤ full` gives 4. `full < d ≤ sparse` gives `4 − ceil((d − full) / ring)` with `ring = (sparse − full) / 3`. `d > sparse` gives 0. Stand: full 100 m, sparse 250 m (rings 50 m). Player: full 10 m, sparse 25 m (rings 5 m). The stand's sensor point is `FlagSpawn::stand` of every flag of the side's team, whether or not its flag is home. A player's sensor point is its capsule centre (feet + suit height / 2). Sensors are the side's agents with `armor > 0`.
- D4 **"What is seen" (the vision criterion).** An enemy is seen when some sensor agent of the side (`armor > 0`) passes all three gates, cheapest first, for at least one of two target points: the enemy's capsule centre, then its `eyePoint`.
  - (a) Range: `|P − eye| ≤ 250 m`.
  - (b) View cone: the angle between `aimDirFromViewAngles(sensor)` and `P − eye` is at most 45°.
  - (c) Line of sight: `clearanceAlong(map, eye, unit(P − eye), |P − eye|, 500 mm, 500 mm)` finds no solid sample.

  `eye = eyePoint(sensor)`. Numbers:
  - 250 m: the stand's sparse range, so one horizon number. It bounds the ray length.
  - 45°: half the default `fov_deg` 90. It is a fixed sim-side constant because a server cannot know a client's FOV.
  - 500 mm: half the laser's resolution. That halves the samples of `castLaserRay`'s 250 mm, and walls thinner than 0.5 m can leak at grazing angles (as with issue 26-09-28-20).

  Deployables and other agents never block vision (as for the laser). Spawn-held agents sense and are sensed like anyone with `armor > 0`.
- D5 **Cost bound (the "compute-cost-efficient" answer).** Spheres are distance checks only, O(sensors × enemies) per update. Vision is the only ray work, and it is bounded five ways:
  - The step runs every 100 ms (10 ticks), not every tick or frame. That is a fifth of a quarter, so gathering lags at most 100 ms.
  - Vision is skipped for an enemy whose result cannot change: one that is tracked, or one whose sphere floor is already 4 quarters.
  - For each enemy, the sensors that pass gates (a) and (b) are tried nearest first. The first clear ray ends the search.
  - Every update casts at most 32 rays (`k_vision_ray_budget`). Enemies are visited round-robin from a cursor kept in the knowledge. An enemy the budget did not finish keeps its previous verdict.
  - Every ray stops at its first solid sample.

  Worst case per update: 32 rays × 2 points × 500 samples. In practice it is a handful of rays.

  The 32 is an engineering choice: 8 enemies × 4 candidate rays. At 10 Hz that is at most 320 rays per side per second, whatever the player count, which is what a server running every team later needs.

  An exact segment-versus-primitive test (no sampling, no thin-wall leak) is a follow-up.
- D6 **Lasers that track.** A laser of the side that ends on an enemy with `armor > 0`, judged at the update:
  - (a) Every side agent with `laserShown(agent)` (`kinematics/wrist_laser.hpp`, the wrist laser and the large carrier's laser after warm-up). Its ray is `castLaserRay(world.agents, map, agent_id, eyePoint(agent), aimDirFromViewAngles(agent), k_marker_laser_range_mm, k_marker_laser_solid_step_mm)`, the same ray the V preview draws.
  - (b) Every live marker turret (`hitpoints > 0`) of the side with `marked_agent` set. The turret belongs to the side when `turret.spawn.team_id == side.team_id` for a numbered side, or `turret.spawn.owner == side.agent_id` for a teamless side. This is today's `markerMarkVisibleTo` rule, which moves here.

  Lasers are not budgeted: there are few, and the V preview already casts the same rays every frame.
- D7 **Where it runs: locally, at sim time, shaped for the server.** The data (`TeamKnowledge`) is a pure datum in `//unbound/state`. The rules and constants are in `//unbound/game`. The read-only lookups are in `//unbound/kinematics`. The sensing and the step are in a new package, `src/unbound/visibility`, which depends on `physics` for `castLaserRay`; render must never reach it. The client runs the step for the local side only, from the published `SessionView`, in `main.cpp` before `stepShell`. Later the server runs the same `stepKnowledge` once per team and withholds what a team does not know. That needs only a codec, not a rewrite.
- D8 **Local side.** `knowledgeSideFor(has_body, agent_id, server_team)` gives the side:
  - A numbered team (1 to `k_max_teams`) gives that team, with or without a body. A dead player keeps the team's sensors.
  - Team 0 with a body gives the teamless side of its own agent id.
  - Otherwise (spectator, team 0 without a body) there is none.

  A replay (`SessionView::replay_playback.active`) has none either. No side means no knowledge: everything draws as today.
- D9 **Who is subject to knowledge.** Only enemies of the side: another team for a numbered side, or every other agent for a teamless side. Teammates and the viewer are never subject (V4).
- D10 **Drawing (3D):**
  - The corner marker is drawn around the enemy's drawn capsule, from its feet to feet + capsule height. It uses the flag marker's box rule (half width `max(12 px, 0.35 × projected height)`, 10 px corners, 2 px thick).
  - Corners fill in quarter order: top-left, bottom-left, bottom-right, top-right (counterclockwise from top-left, draft).
  - The marker colour is the agent's resolved effect colour (`RenderAgent::colors.effect`, opaque). In a team game that is its team's effect colour (the colour its shield and thrusters draw in). In a teamless game it is the player's own effect colour, since there is no team colour to use.
  - Name and health bar are drawn exactly at 4 quarters (full or tracked). Corners are drawn at 1 to 4 quarters. Nothing is drawn at 0.
- D11 **Minimap and every overview drawer:**
  - An enemy with 0 quarters is left out of the `OverviewFrame`.
  - An enemy with 1 to 3 quarters is `OverviewAgent::sparse`, drawn as the disc and team ring without the suit glyph.
  - At 4 quarters it draws as today.
  - The HUD minimap, the 3D map-select symbols and the 2D bird's-eye all read the same frame, so they agree.
  - The browser watch view and replays build without knowledge (unchanged).
- D12 **Tracked path tubes.** The marker part of `PreviewOverlayCache` stops drawing "marked agent" tubes and draws one tube per tracked enemy instead. A marked enemy is tracked, so marks keep their tube, and V-lasered and recently lasered enemies get one too. Details:
  - Same `predictTrajectory` with `inferHeldControls`, start tick, solids, ticks and sampling as today's marker tube.
  - Same trimming of the leading centres inside the body.
  - Colour: the tracked agent's effect colour (`sceneAgentColors(...).effect`) at `k_trajectory_tube_alpha`, matching its corners.
  - The ego's own live-laser tube (2) is unchanged, keeps its rule and colour, and still suppresses the tracked tube of the same agent (`lasered_agent`).
- D13 **2D slice view (test bench).** It keeps every name and bar; only the side task applies there. Its bird's-eye map follows D11 through the shared overview.
- D14 **Side task: shield overlay colour.** The translucent shield overlay over an agent's health bar uses that agent's effect colour RGB at alpha 130 (`k_shield_bar_color`'s alpha), in both backends: `drawNameplate3d` and 2D `drawCapsuleStatusBars`. Deployable bars keep `k_shield_bar_color`. This fixes item (a) of issue 26-10-18-01.

## Goal

Enemies stop wearing health bars at all times. What a team knows about an enemy is earned through its flag stand, the players' short-range senses, sight and targeting lasers, and it decays when contact is lost. Sight-blocking terrain and structures, which the gameplay CSV asks maps to place generously, start to matter. The minimap shows "only known objects" as the HUD CSV asks. The model is shaped to move to the server later, where it also saves bandwidth and removes wallhack information.

## Scope

- In:
  - `//unbound/game:knowledge`: rule constants and the pure quarter rules (D1, D3).
  - `//unbound/state:knowledge`: `KnowledgeSide`, `AgentKnowledge`, `TeamKnowledge`, `AgentInfo`.
  - `//unbound/kinematics:knowledge`: `knowledgeSideFor`, `isKnowledgeSubject`, `infoFor`.
  - `src/unbound/visibility:knowledge`: `sphereQuarters`, `visionRayClear`, `visionCandidate`, `laserTrackedAgents`, `stepKnowledge`, `KnowledgeTracker`.
  - Overview filtering (`OverviewSource::knowledge`, `OverviewAgent::sparse`) and the glyph-less symbol.
  - `RenderAgent::info`, filled by `buildFrameScene` from `FrameSceneInput::knowledge`.
  - The 3D overlay drawing per D10: the corner marker and gated nameplates.
  - Tracked tubes per D12; `markerMarkVisibleTo` removed.
  - `main.cpp` wiring: tracker update before `stepShell`, reset on map change, `FrameInputs::knowledge`.
  - `scene_viewer --knowledge` (agents[0]'s side), so screenshots show the feature.
  - Side task D14.
- Out (non-goals and follow-ups):
  - Server-side knowledge, its codec and withholding enemy state from clients.
  - Exact (non-sampled) line of sight.
  - Flag flight prediction (V3).
  - Cloak or any information denial.
  - A config key that turns knowledge off.
  - Knowledge in the 2D slice view's overhead bars (D13).
  - Compass, scoreboard, kill feed or spectator rows: unchanged.
  - Sounds for detection.
  - Hiding the enemy body itself: the world draws every agent as today. Only HUD information is gated.
  - Issue 26-10-18-04 (nameplate legibility and occlusion) stays open.

## Current state

- Nameplates (3D): `src/unbound/render/hud_overlays_3d.hpp/.cpp` `drawNameplate3d(camera, w, h, state, name, name_color)`. It draws the name, a health bar and a shield overlay in `render::k_shield_bar_color` (ImU32 in `render/entity_visual_tuning.hpp`, from `unbound::k_shield_bar_color{70,140,255,130}` in `render/visuals.hpp`) and carries `// ISSUE 26-10-18-01`. It is called in `render/renderer3d_impl.cpp` (~line 523) for every `s.agents` entry not inside the follow camera, plus the ego outside first person.
- Flag marker (3D): `drawFlagMarker3d(camera, w, h, base_mm, top_mm, color, label)` in the same file (~line 411). Its box rule and corner drawing are inline locals (`k_corner_len_px` 10, thickness 2, `k_half_width_min_px` 12, `k_half_width_frac` 0.35). Which flags get a marker is decided by `ui/flag_highlight.hpp` `flagHighlights`.
- 2D bars: `render/renderer.cpp` `drawHealthShieldBar(..., has_shield, shield_frac)` (shared with deployables) and `drawCapsuleStatusBars(renderer, camera, center_s, capsule_top_z, radius_mm, state, name, name_color)`.
- Overview: `src/unbound/overview/overview.hpp`. `OverviewSource` holds spans plus `viewer_agent_id`, and `buildOverviewFrame` copies every agent. It is built in `shell/frame_assembly.cpp` (~line 311) from the ego + `bots`, in `app/session.cpp` (browser watch, no viewer), in `serve/config_server.cpp` (replay overview) and in `tools/scene_viewer/scene_viewer.cpp`. The symbol is drawn by `render/hud.hpp` `drawOverviewAgentSymbol(draw_list, center, radius_px, scale, suit, team_effect, is_viewer, heading_dx, heading_dy)`, called from `hud.cpp` `drawMinimapAgent`, from `renderer3d_impl.cpp` `drawOverviewSymbols3d` and from `renderer.cpp` (2D bird's-eye).
- Scene agents: `render/renderer_api.hpp` `RenderAgent {state, presentation, colors, name}`, built in `shell/frame_scene.cpp` `buildFrameScene` from `FrameSceneInput::bots`.
- Previews: `app/preview_overlays.hpp`.
  - `buildMarkerPart` builds the marker tubes for marked agents of turrets that `markerMarkVisibleTo(turret, viewer_team, viewer_id)`.
  - `PreviewOverlayCache::update(PreviewFrame, scene, palette)` is called in `main.cpp` (~line 1853) after `stepShell` and `buildAssembledScene`.
  - `PreviewFrame` carries tick, map, ego, others, deployables, flags, held, viewer and presentation. `previewWorld(frame)` rebuilds a `WorldState` from them.
- Rays: `physics/laser_ray.hpp` `castLaserRay`, `k_marker_laser_range_mm` (1 km), `k_marker_laser_solid_step_mm` (250 mm). `world/jet_clearance.hpp` `clearanceAlong(map, start_mm, dir, range_mm, step_mm, probe_mm)`.
- Kinematics: `eyePoint`, `aimDirFromViewAngles` (`kinematics/weapon_pose.hpp`), `laserShown` (`kinematics/wrist_laser.hpp`). Marker turret marks: `DeployableState::live.marked_agent` (`physics/deployable_step.hpp` `stepMarker`).
- Frame flow in `main.cpp`: pump (`FrameInputs frame`, ~line 1305) → `stepShell` (~line 1362) → `buildHudState` / `buildAssembledScene` → previews → draw. `map_changed` is known in the pump.
- Issues: 26-10-18-01 (fixed colours vs team palette). Item (a) is the shield overlay and is closed by D14; items (b) and (c) stay open. 26-10-18-04 (nameplates) is related and stays open.

## Design

### Modules and dependency edges

| Where | What | New edge |
|---|---|---|
| `unbound/game/knowledge.hpp` (`//unbound/game:knowledge`) | constants, `DetectionSphere`, `detectionQuarters`, `quartersOfGathered` | none (game -> common) |
| `unbound/state/knowledge.hpp` (`//unbound/state:knowledge`) | `KnowledgeSide`, `AgentKnowledge`, `TeamKnowledge`, `AgentInfo` | none (state -> common) |
| `unbound/kinematics/knowledge.hpp` (`//unbound/kinematics:knowledge`) | `knowledgeSideFor`, `isKnowledgeSubject`, `infoFor` | none (kinematics -> state, game) |
| `src/unbound/visibility/knowledge.hpp/.cpp` (`//src/unbound/visibility:knowledge`) | sensing, `stepKnowledge`, `KnowledgeTracker` | **`visibility -> physics`, `visibility -> world`, `visibility -> kinematics`, `visibility -> state`, `visibility -> game`** (new package) |
| `src/unbound/render/knowledge_marker.hpp/.cpp` (`//src/unbound/render:knowledge_marker`, pure, no ImGui) | `MarkerBox`, `markerBox`, `BoxCorner`, `knowledgeCorners` | `render:knowledge_marker -> common` only |
| `overview` | `OverviewSource::knowledge`, `OverviewAgent::sparse` | none (overview -> kinematics, state) |
| `render:api`, `render:hud`, `render:backend_3d`, `render:backend_2d` | `RenderAgent::info`, glyph flag, corners, shield colour | `render:backend_3d -> render:knowledge_marker` |
| `shell` | `FrameInputs::knowledge`, `FrameSceneInput::knowledge`, overview filter | none |
| `app` | tracker in `main.cpp`, `PreviewFrame::knowledge` | `app -> *` |
| `tools/scene_viewer` | `--knowledge` | **`tools/scene_viewer -> visibility`** |

- Add the bold edges to `scripts/dependency_rules.txt`, under a comment naming why visibility reaches physics (`castLaserRay`).
- `render` and `overview` never depend on `visibility`. The pure lookup they need (`infoFor`) lives in kinematics. `check_structural_deps.sh` assertion 11 (render never physics) must stay green.
- No thread change: the tracker lives on the main (frame) thread, beside `PreviewOverlayCache`. It reads the same published view.
- No config key, binding (KEYS.md unchanged), wire, snapshot or map-format change. `k_snapshot_format_version` and `k_kernel_identity_hash` are unchanged.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_info_quarters` | 4 | draft "Full information is given at 4/4 quarter" | game/knowledge |
| `k_info_quarter_duration` | 500 ms | draft ".5s ... a quarter" | game/knowledge |
| `k_info_gathered_max` | 4 × 500 ms | derived | game/knowledge |
| `k_laser_track_duration` | 3 s | draft, V5 | game/knowledge |
| `k_flag_stand_detection` | full 100 m, sparse 250 m | draft | game/knowledge |
| `k_agent_detection` | full 10 m, sparse 25 m | draft | game/knowledge |
| `k_detection_sparse_rings` | 3 | draft "3 rings" | game/knowledge |
| `k_knowledge_period` | 100 ms (10 ticks) | D5, engineering | visibility/knowledge |
| `k_vision_range` | 250 m | D4, engineering | visibility/knowledge |
| `k_vision_half_angle_rad` | 45° | D4, half of default `fov_deg` 90 | visibility/knowledge |
| `k_vision_los_step_mm` | 500 | D4, engineering | visibility/knowledge |
| `k_vision_ray_budget` | 32 | D5, engineering | visibility/knowledge |
| `k_knowledge_max_step` | 500 ms | engineering: a stalled frame credits at most one quarter | visibility/knowledge |
| shield overlay alpha | 130 | `k_shield_bar_color.a` (unchanged look) | render/visuals.hpp `k_shield_bar_overlay_alpha` |
| corner geometry | 10 px, 2 px, 12 px, 0.35 | today's flag marker | render/knowledge_marker |

### Public API sketch

`unbound/game/knowledge.hpp`:

```cpp
namespace unbound {
inline namespace game {

/// \brief Quarters of information that make full information.
inline constexpr int k_info_quarters = 4;
/// \brief How long an enemy must stay in view to gain one quarter, and how long out of view to
///   lose one.
inline constexpr NanosecondI64 k_info_quarter_duration = 500'000'000 * ns;
/// \brief The most gathered time a side can hold on one enemy: `k_info_quarters` quarters.
inline constexpr NanosecondI64 k_info_gathered_max = k_info_quarters * k_info_quarter_duration;
/// \brief How long an enemy stays tracked after a laser of the side last rested on it.
inline constexpr NanosecondI64 k_laser_track_duration = 3'000'000'000 * ns;
/// \brief How many equal sparse rings lie between a sphere's full and sparse range.
inline constexpr int k_detection_sparse_rings = 3;

/// \brief A detection sphere: full information within `full_range`, sparse rings out to
///   `sparse_range`.
struct DetectionSphere {
    MilliMeterF64 full_range = 0.0 * mm;
    MilliMeterF64 sparse_range = 0.0 * mm;
};
/// \brief A flag stand's sphere, sensing for the stand's team.
inline constexpr DetectionSphere k_flag_stand_detection{100'000.0 * mm, 250'000.0 * mm};
/// \brief Every agent's own sphere, sensing for its side.
inline constexpr DetectionSphere k_agent_detection{10'000.0 * mm, 25'000.0 * mm};

/// \brief Quarters a sphere gives a target at `distance` from its centre.
/// \pre `0 <= sphere.full_range < sphere.sparse_range`; `distance >= 0`.
/// \detail `distance <= full_range` -> `k_info_quarters`. `full_range < distance <= sparse_range`
///   -> `k_info_quarters - ceil((distance - full_range) / ring)` with `ring = (sparse_range -
///   full_range) / k_detection_sparse_rings`, i.e. 3, 2, 1 from the inner ring outward, each
///   ring's outer edge inclusive. `distance > sparse_range` -> 0. Pure.
[[nodiscard]] constexpr int detectionQuarters(DetectionSphere sphere, MilliMeterF64 distance);

/// \brief Whole quarters in `gathered`: `gathered / k_info_quarter_duration` rounded down,
///   clamped to `[0, k_info_quarters]` (negative counts as 0). Pure.
[[nodiscard]] constexpr int quartersOfGathered(NanosecondI64 gathered);

}  // namespace game
}  // namespace unbound
```

`unbound/state/knowledge.hpp`:

```cpp
namespace unbound {

/// \brief Whose knowledge: a numbered team (`team_id` in 1..k_max_teams, `agent_id` the local
///   player, unused by the rules), or a teamless player (`team_id == 0`, `agent_id` is the side).
struct KnowledgeSide {
    std::uint8_t team_id = 0;
    std::uint64_t agent_id = 0;
    friend bool operator==(KnowledgeSide const&, KnowledgeSide const&) = default;
};

/// \brief What a side knows of one enemy.
/// \detail `gathered` in `[0, k_info_gathered_max]`. `tracked_until`: the enemy reads as tracked
///   while it is later than the knowledge's `updated_at`. `seen`: the last vision verdict, kept
///   when the ray budget skipped this enemy.
struct AgentKnowledge {
    std::uint64_t agent_id = 0;
    NanosecondI64 gathered = 0 * ns;
    std::optional<TickPoint> tracked_until;
    bool seen = false;
    friend bool operator==(AgentKnowledge const&, AgentKnowledge const&) = default;
};

/// \brief A side's knowledge of every enemy, as of `updated_at`.
/// \detail `agents` is sorted by `agent_id`, one entry per enemy present at the last update.
///   `vision_cursor`: the agent id after which the next update's vision round-robin starts (0 =
///   from the lowest id).
struct TeamKnowledge {
    KnowledgeSide side;
    TickPoint updated_at = tickFromNanos(0);
    std::vector<AgentKnowledge> agents;
    std::uint64_t vision_cursor = 0;
    friend bool operator==(TeamKnowledge const&, TeamKnowledge const&) = default;
};

/// \brief What the HUD shows of one enemy: `quarters` in `[0, k_info_quarters]`; `tracked`
///   implies `quarters == k_info_quarters`.
struct AgentInfo {
    std::uint8_t quarters = 0;
    bool tracked = false;
    friend bool operator==(AgentInfo const&, AgentInfo const&) = default;
};

}  // namespace unbound
```

`unbound/kinematics/knowledge.hpp`:

```cpp
/// \brief The side a local viewer gathers for.
/// \detail `server_team` in 1..k_max_teams -> `{server_team, agent_id}` whatever `has_body`.
///   `server_team == 0` with `has_body` -> `{0, agent_id}`. Any other case (team 0 without a
///   body, `k_spectator_team`, any other value) -> nullopt. Pure.
[[nodiscard]] std::optional<KnowledgeSide> knowledgeSideFor(bool has_body, std::uint64_t agent_id,
                                                            std::uint8_t server_team);

/// \brief Whether `agent` is an enemy whose HUD information `side` must gather.
/// \detail Numbered side: `agent.spawn.team_id != side.team_id`. Teamless side (`team_id == 0`):
///   `agent.spawn.agent_id != side.agent_id`. Pure.
[[nodiscard]] bool isKnowledgeSubject(KnowledgeSide side, PlayerState const& agent);

/// \brief What `knowledge` shows of `agent`.
/// \detail nullopt when `!isKnowledgeSubject(knowledge.side, agent)` (teammate or self: draw
///   unrestricted). Otherwise the entry with `agent.spawn.agent_id`: `tracked = tracked_until`
///   set and `> knowledge.updated_at`; `quarters = tracked ? k_info_quarters :
///   quartersOfGathered(gathered)`. A subject with no entry -> `{0, false}`. Pure.
[[nodiscard]] std::optional<AgentInfo> infoFor(TeamKnowledge const& knowledge,
                                               PlayerState const& agent);
```

`src/unbound/visibility/knowledge.hpp`:

```cpp
inline constexpr NanosecondI64 k_knowledge_period = 100'000'000 * ns;
inline constexpr NanosecondI64 k_knowledge_max_step = 500'000'000 * ns;
inline constexpr double k_vision_range_mm = 250'000.0;
inline constexpr double k_vision_half_angle_rad = std::numbers::pi / 4.0;
inline constexpr double k_vision_los_step_mm = 500.0;
inline constexpr int k_vision_ray_budget = 32;

/// \brief The most quarters any sphere of `side` gives `target` in `world`.
/// \detail Spheres: (a) for a numbered side, `k_flag_stand_detection` centred on
///   `flag.spawn.stand` of every `world.flags` entry with `spawn.team_id == side.team_id`
///   (whatever the flag's phase); (b) `k_agent_detection` centred on the capsule centre (feet +
///   suit height / 2) of every agent of `world.agents` with `armor > 0` that is not a subject
///   (`!isKnowledgeSubject(side, agent)`). Distance to `target`'s capsule centre, 3D Euclidean.
///   0 when there is no sphere. Pure.
[[nodiscard]] int sphereQuarters(WorldState const& world, KnowledgeSide side,
                                 PlayerState const& target);

/// \brief Whether `sensor` passes the cheap vision gates for point `point_mm`: distance from
///   `eyePoint(sensor)` in `(0, k_vision_range_mm]` and angle to `aimDirFromViewAngles(sensor)`
///   at most `k_vision_half_angle_rad` (boundaries inclusive). Pure, no map.
[[nodiscard]] bool visionCandidate(PlayerState const& sensor, Vec3<double> const& point_mm);

/// \brief Whether the straight segment `from_mm` -> `to_mm` meets no solid map sample:
///   `!clearanceAlong(map, from_mm, unit, |to - from|, k_vision_los_step_mm,
///   k_vision_los_step_mm).hit`. Deployables and agents never block.
/// \pre `from_mm != to_mm`.
[[nodiscard]] bool visionRayClear(GameMap const& map, Vec3<double> const& from_mm,
                                  Vec3<double> const& to_mm);

/// \brief Ids of the enemies a laser of `side` rests on in `world`, ascending, no duplicates.
/// \detail (a) every non-subject agent with `armor > 0` and `laserShown(agent)`: the
///   `castLaserRay(world.agents, map, agent_id, eyePoint(agent), aimDirFromViewAngles(agent),
///   k_marker_laser_range_mm, k_marker_laser_solid_step_mm)` hit's agent; (b) every
///   `k_marker_turret` deployable with `hitpoints > 0`, `marked_agent` set and belonging to the
///   side (numbered side: `spawn.team_id == side.team_id`; teamless side: `spawn.owner ==
///   side.agent_id`): its `marked_agent`. An id counts only when it names an agent of
///   `world.agents` with `armor > 0` that is a subject of `side`. Pure.
[[nodiscard]] std::vector<std::uint64_t> laserTrackedAgents(WorldState const& world,
                                                            GameMap const& map,
                                                            KnowledgeSide side);

/// \brief One knowledge update of `prev.side` at `world.tick`.
/// \pre `world.tick >= prev.updated_at`.
/// \detail `dt = min(world.tick - prev.updated_at, k_knowledge_max_step)`. Result: `side` and
///   `vision_cursor` as below, `updated_at = world.tick`, one entry per subject of `world.agents`
///   with `armor > 0`, ascending id (an absent or dead enemy's entry is dropped; a new one starts
///   from `{gathered 0, no track, seen false}`). Per entry, with `floor = sphereQuarters(...) *
///   k_info_quarter_duration`:
///   1. id in `laserTrackedAgents(world, map, side)` -> `tracked_until = world.tick +
///      k_laser_track_duration`;
///   2. tracked (`tracked_until > world.tick`) -> `gathered = k_info_gathered_max`;
///      else `seen` -> `min(max, gathered + dt)`; else `max(0, gathered - dt)`;
///   3. `gathered = max(gathered, floor)`.
///   Vision (the `seen` verdict) is evaluated only for entries that are not tracked after step 1
///   and whose floor is below `k_info_gathered_max`; the others keep their `seen` unchanged and
///   it does not affect them. Those entries are visited in ascending id starting with the first id
///   greater than `prev.vision_cursor`, wrapping once. For each, the candidate rays are the
///   (sensor, point) pairs with sensor = a non-subject agent with `armor > 0`, point in order
///   (capsule centre, `eyePoint(target)`), `visionCandidate(sensor, point)` true; sensors in
///   ascending eye-to-capsule-centre distance, ties by lower agent id, both points of a sensor
///   before the next sensor. Rays (`visionRayClear(map, eyePoint(sensor), point)`) are cast in
///   that order until one is clear (`seen = true`) or the candidates run out (`seen = false`; no
///   candidate at all: `seen = false` with no ray). At most `k_vision_ray_budget` rays are cast
///   per call in total: an entry whose candidates were not all cast when the budget ran out, and
///   every entry after it, keeps its previous `seen`. `vision_cursor` = the id of the last entry
///   that got a fresh verdict, else `prev.vision_cursor`. Pure; deterministic for equal inputs.
[[nodiscard]] TeamKnowledge stepKnowledge(TeamKnowledge const& prev, WorldState const& world,
                                          GameMap const& map);

/// \brief The frame-side driver: steps a side's knowledge every `k_knowledge_period` of world
///   time.
/// \detail `update(world, map, side)`: starts over (`TeamKnowledge{side, world.tick}` with no
///   entries, stepped once immediately with dt 0) when there is no knowledge yet, after `reset()`,
///   when `side` differs from the held side, or when `world.tick` is earlier than the held
///   `updated_at`; otherwise steps (`stepKnowledge`) exactly when `world.tick - updated_at >=
///   k_knowledge_period`, else returns the held knowledge unchanged. `steps()` counts
///   `stepKnowledge` calls since construction (kept across `reset`).
class KnowledgeTracker {
   public:
    TeamKnowledge const& update(WorldState const& world, GameMap const& map, KnowledgeSide side);
    void reset();
    [[nodiscard]] std::uint64_t steps() const;
};
```

`src/unbound/render/knowledge_marker.hpp` (pure, ImGui-free):

```cpp
/// \brief A box corner, in quarter fill order: top-left, bottom-left, bottom-right, top-right.
enum class BoxCorner : std::uint8_t { k_top_left, k_bottom_left, k_bottom_right, k_top_right };

/// \brief The corners a marker with `quarters` draws: the first `clamp(quarters, 0, 4)` of
///   k_top_left, k_bottom_left, k_bottom_right, k_top_right, in that order. Pure.
[[nodiscard]] std::vector<BoxCorner> knowledgeCorners(int quarters);

/// \brief A screen box: `min_x < max_x`, `min_y <= max_y` (pixels, y down).
struct MarkerBox { float min_x, min_y, max_x, max_y; };

/// \brief The marker box around the projected segment `base`..`top` (screen pixels): centred on
///   the segment's midpoint x, spanning its y range, half width `max(k_marker_half_width_min_px,
///   k_marker_half_width_frac * |top - base|)`. Pure.
[[nodiscard]] MarkerBox markerBox(float base_x, float base_y, float top_x, float top_y);
```

`drawFlagMarker3d` uses `markerBox` (same look). New in `render/hud_overlays_3d.hpp`:

```cpp
/// \brief Draws the knowledge corners (`knowledgeCorners(quarters)`) of `markerBox` around the
///   projected segment `base_mm`..`top_mm` in `color`, each corner two 10 px, 2 px lines along the
///   box edges from that box corner. Nothing when either point is behind or `quarters <= 0`.
void drawKnowledgeMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, unbound::render3d::Vec3 const& base_mm,
                           unbound::render3d::Vec3 const& top_mm, SDL_FColor color, int quarters);
```

Changed declarations:

- `drawNameplate3d(..., char const* name, SDL_FColor name_color, SDL_FColor effect_color)`: the shield overlay is `effect_color`'s RGB at `k_shield_bar_overlay_alpha` (130).
- 2D `drawCapsuleStatusBars(..., SDL_FColor const& name_color, SDL_FColor const& effect_color)`: same rule. `drawHealthShieldBar` takes the overlay `SDL_Color` from its caller, and the deployable caller passes `k_shield_bar_color`.
- `render/visuals.hpp`: `inline constexpr std::uint8_t k_shield_bar_overlay_alpha = 130;`.
- `overview.hpp`:
  - `OverviewAgent::sparse` (bool, default false; part of `==`).
  - `OverviewSource::knowledge` (`TeamKnowledge const*`, default null). `buildOverviewFrame`'s `\detail` gains: "With `knowledge` non-null, an agent with `infoFor(*knowledge, agent)` = `{0, *}` is left out (it gets no row), and one with quarters 1..3 gets `sparse = true`. Agents with nullopt info, flags, shots and blasts are unaffected." The `WorldState` convenience overload passes null.
- `render/hud.hpp` `drawOverviewAgentSymbol(..., bool is_viewer, float heading_dx, float heading_dy, bool glyph)`: without `glyph`, no suit glyph. All three callers pass `!agent.sparse`.
- `render/renderer_api.hpp` `RenderAgent::info` (`std::optional<AgentInfo>`). nullopt = unrestricted (today's drawing).
- `shell/frame_scene.hpp` `FrameSceneInput::knowledge` (`TeamKnowledge const*`, default null). `buildFrameScene` sets each `RenderAgent::info = infoFor(*knowledge, other)` when non-null, else nullopt.
- `shell/frame_inputs.hpp` `FrameInputs::knowledge` (`TeamKnowledge const*`, default null). `frame_assembly.cpp` passes it to `OverviewSource::knowledge` and `FrameSceneInput::knowledge`.
- `app/preview_overlays.hpp`:
  - `PreviewOverlayInputs::knowledge` and `PreviewFrame::knowledge` (`TeamKnowledge const*`, default null).
  - `markerMarkVisibleTo` is deleted.
  - The marker tubes in `buildPreviewOverlays`' and the cache's `\detail` are rewritten to: "Tracked tubes, appended after (1) and (2): with `knowledge` non-null, for each agent of `world->agents` in order with `infoFor(*knowledge, agent)->tracked`, its `predictTrajectory` with `inferHeldControls` (same tick, constraint, solids, ticks and sampling as tube (2)), in `sceneAgentColors(scene, palette, id, team).effect`'s RGB at `k_trajectory_tube_alpha`, leading centres trimmed as before (no tube with fewer than 2 left), none for `lasered_agent`."
  - Turret beams are unchanged. The marker part's rebuild rule is unchanged: tick or palette.

### Drawing rules in `renderer3d_impl.cpp` (D10)

In the nameplate loop, per `RenderAgent agent` (not inside the follow camera):

- `info` nullopt: `drawNameplate3d(..., toFColor(agent.colors.player), toFColor(agent.colors.effect))`.
- `info->quarters == 4`: the same nameplate, then `drawKnowledgeMarker3d(cam, w, h, feet, feet + (0, 0, capsule height), opaque(effect), 4)`.
- `info->quarters` 1..3: `drawKnowledgeMarker3d` only, with that quarter count.
- 0: nothing.

Feet is the drawn (interpolated) `agent.state.live.body.position`. The capsule height is `capsuleDimsForSuit`'s `cylinder + 2 × radius`, the height the nameplate anchors on. The ego's own nameplate passes `player_effect_color`.

### Wiring in `main.cpp`

- One `unbound::visibility::KnowledgeTracker knowledge_tracker;` beside `preview_cache`.
- In the pump step, before `stepShell`:
  1. `side = view->replay_playback.active ? nullopt : knowledgeSideFor(view->local.has_body, local agent id, view->local.server_team)`. The local agent id is `shell.funnel.local_agent_id`, as the preview frame uses.
  2. With a side: build the world with `app::previewWorld` from the view's tick, local state, others, deployables and flags, call `knowledge_tracker.update(world, map, *side)` and set `frame.knowledge` to the result.
  3. Without a side: `frame.knowledge = nullptr`.
  4. `map_changed` calls `knowledge_tracker.reset()`.
- The preview frame gets the same pointer.

### Scene viewer

`--knowledge` (bool flag, `SceneScript::knowledge`, default false; documented in `scene_script.hpp` like `--hud`). With it, a `KnowledgeTracker` follows `knowledgeSideFor(true, agents[0] id, agents[0] team)` over the stepped world. Each tick calls `update`, and the result is passed to the frame scene and the overview. Without it, nothing changes.

## Acceptance criteria

1. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` are green. `k_snapshot_format_version` and `k_kernel_identity_hash` are unchanged.
2. `game/knowledge.hpp`, `state/knowledge.hpp`, `kinematics/knowledge.hpp` and `visibility/knowledge.hpp` exist as sketched, with the Doxygen above. No `render` or `overview` target depends on `//src/unbound/visibility`.
3. `stepKnowledge` follows D2 to D6 exactly, as its `\detail` states. That covers sphere floors from stands and teammates, vision gain and decay per `dt`, laser tracking for 3 s with full information, decay after tracking ends, and the ray budget with round-robin.
4. Vision never credits an enemy whose every candidate ray meets a solid sample. Range beyond 250 m, an angle beyond 45° and a dead sensor all give no vision.
5. With knowledge, an enemy with 0 quarters draws no name, bar or corners, and has no minimap row. At 1 to 3 quarters it draws that many corners in the order TL, BL, BR, TR, has a glyph-less minimap symbol, and no name or bar. At 4 quarters (or tracked) it draws name, bar, 4 corners and the glyph. A tracked enemy also has a path tube in its effect colour.
6. Teammates, the viewer, every agent for a spectator or in a replay, and the browser watch view draw exactly as before. Flags (pennants, markers) are never filtered.
7. The shield overlay of every agent's bar is its effect colour at alpha 130 in both backends. Deployable bars are unchanged. The `// ISSUE 26-10-18-01` link in `hud_overlays_3d.cpp` is removed (item (a) is fixed; the orchestrator rewrites the issue file).
8. The flag marker looks as before: `markerBox` reproduces its box exactly.
9. Marker turret marks of the local side still get a path tube: the marked enemy is tracked. `markerMarkVisibleTo` is gone and nothing references it.
10. In `main.cpp` the tracker steps at most once per 100 ms of world time (`steps()`), whatever the frame rate.
11. `scene_viewer --knowledge` draws the corners for agents placed at 12 m, 17 m and 22 m from the ego (3, 2 and 1 corners, out of the ego's view cone).

## Test contract

Unit tests beside the code (gtest, `*_test.cc`). The tester writes from the headers' Doxygen only. Do not test the values of the tuning constants (period, range, angle, step, budget, ring widths). Name relations, for example "just inside the full range gives `k_info_quarters`".

- `detectionQuarters`:
  - Classes: inside full; each sparse ring; beyond sparse.
  - Boundaries: exactly `full_range` (4), just above it (3), each ring's outer edge (inclusive, the inner ring's value), exactly `sparse_range` (1), just above it (0), distance 0.
  - Both shipped spheres give 4/3/2/1/0 at their own ring midpoints.
- `quartersOfGathered`: 0, one quarter minus 1 ns (0), exactly one quarter (1), `k_info_gathered_max` (4), above max (4), negative (0).
- `knowledgeSideFor`: team 1 and team `k_max_teams` with and without a body (side of that team); team 0 with a body (teamless own id) and without (nullopt); `k_spectator_team` (nullopt).
- `isKnowledgeSubject`: numbered side vs. own team, other team and team 0 agent; teamless side vs. self and another team-0 agent.
- `infoFor`:
  - Non-subject gives nullopt.
  - A subject without an entry gives `{0, false}`.
  - Quarters follow `quartersOfGathered`.
  - `tracked_until` later than `updated_at` gives `{4, true}`; equal gives not tracked.
- `sphereQuarters`:
  - The side's stand within the full range gives 4; another team's stand gives nothing.
  - A teammate's sphere counts; a dead teammate's (`armor == 0`) does not.
  - Takes the maximum over sensors. The stand counts while its flag is carried away.
  - A teamless side has no stand sphere.
- `visionCandidate`: in front within range (true); behind (false); at exactly the half angle (true); beyond the range (false); a point at the eye (distance 0, false).
- `visionRayClear`: on `testing::flatFloor` above ground (clear); through a `map_fixtures` box structure between the points (blocked); a segment grazing below the floor (blocked).
- `laserTrackedAgents`:
  - A side agent with the laser shown on an enemy gives that enemy. The same ray on a teammate gives nothing.
  - The laser not shown (warm-up not reached) gives nothing.
  - A side marker turret with `marked_agent` gives that agent. An enemy turret's mark gives nothing. A destroyed turret gives nothing.
  - The output is sorted with no duplicates.
- `stepKnowledge` (build worlds with `map_fixtures`; place agents explicitly; set view angles):
  - An enemy in view and line of sight gains one quarter after `k_info_quarter_duration` of steps and reaches 4 after four quarters.
  - Out of view it loses one quarter per quarter duration, down to 0.
  - The same enemy behind a box never gains.
  - An enemy inside a sphere ring holds at least the ring's quarters while out of view, and decays below it only after leaving the sphere.
  - A lasered enemy is tracked: `infoFor` reads `{4, true}`. After the laser leaves, tracking holds until `k_laser_track_duration` has passed, then decays one quarter per quarter duration.
  - `dt` is clamped to `k_knowledge_max_step`.
  - An enemy that disappears from `world.agents` loses its entry. A new one starts at 0.
  - Budget: with more candidate rays than `k_vision_ray_budget` (many sensors, all rays blocked), some entry keeps its previous `seen`, and successive steps advance `vision_cursor` so every entry gets a fresh verdict within a few steps.
  - Equal inputs give equal outputs.
  - Precondition violation (`world.tick < prev.updated_at`): undefined, do not test.
- `KnowledgeTracker`:
  - The first update steps once.
  - Updates within `k_knowledge_period` of world time do not step (`steps()` unchanged, same result).
  - Reaching the period steps.
  - A different side, an earlier tick or `reset()` starts over.
- `knowledgeCorners`: 0 (empty), 1 to 4 (the prefix in TL, BL, BR, TR order), negative (empty), above 4 (all four).
- `markerBox`: a vertical segment (half width from the fraction), a short segment (minimum half width), base above top on screen (y range still min to max).
- `buildOverviewFrame` with knowledge:
  - A 0-quarter enemy has no row.
  - A 1 to 3 quarter enemy has `sparse`.
  - Full and tracked enemies are not sparse.
  - A teammate and the viewer are unaffected.
  - Null knowledge gives today's frame.
- `buildFrameScene`: `RenderAgent::info` equals `infoFor` per agent with knowledge, nullopt without.
- `buildPreviewOverlays`:
  - A tracked enemy gets a tube in its effect colour.
  - An untracked enemy, a teammate, or no knowledge gets none.
  - The `lasered_agent` keeps only tube (2).
  - Existing tests that used `markerMarkVisibleTo` or marked-agent tubes are rewritten to the tracked rule (coder: only as needed to follow the API change).
- Smoke (`//:smoke`, `manual` + `smoke`, a wall-clock probe in the style of the existing probes): eight sensors facing eight enemies at about 240 m on a flat floor, each enemy behind a box just in front of it, so every ray runs nearly its full length. Report the mean `stepKnowledge` time over 100 steps, and fail above 2 ms on the dev machine. This is the documented cost bound of D5.

## Playtest steps

The orchestrator copies these into PLAYTEST.md as `P-VIS-<NN>`.

1. **Sparse rings from the stand.** `./play --host`, `game_mode = ctf`, map `katabatic_t2` (any map with two flag stands works), `bots = 2`, `bot_team = 2`, you on team 1. Wait in your base while a bot approaches from 300 m.
   - Correct: the enemy shows 1, then 2, then 3 corners as it crosses 250, 200 and 150 m from your stand, then name, bar, 4 corners and the minimap glyph inside 100 m. Before 250 m it is absent from the minimap.
   - Wrong: corners pop in random order, or a bar shows at 1 to 3 corners.
   - Over-corrected: the enemy disappears from view entirely (only HUD information may hide).
2. **Vision gathering and decay.** Same setup, far from both stands. Look straight at a bot in the open for about 2 s, then turn away.
   - Correct: one corner every half second while looking, then one lost every half second after turning away. The minimap symbol switches from glyph-less to full and back.
   - Wrong: gain while the bot is behind a hill or structure.
3. **Through walls.** Stand behind a structure with an enemy just behind it, 12 to 25 m away.
   - Correct: the sphere's ring corners show without line of sight (V2).
   - At 30 m behind the wall: nothing.
4. **Laser tracking.** Hold V on an enemy for a moment, then release.
   - Correct: full information and a path tube in the enemy's effect colour at once. Both stay 3 s after release, then the corners decay. A teammate's marker turret mark does the same.
5. **Teamless.** `game_mode = roam`, two bots.
   - Correct: bots near you (10/25 m) or looked at show corners and bars; others show nothing.
   - Spectating (F8): every bot shows a bar, as before.
6. **Shield overlay colour.** CTF, one CORE and one DEEP agent with shield.
   - Correct: each bar's shield overlay is tinted in its owner's effect colour, CORE teal and DEEP gold, and no DEEP bar reads teal (issue 26-10-18-01 (a)). Check in 3D and in the 2D slice view.

## Sequencing

1. `//unbound/game:knowledge`, `//unbound/state:knowledge`, `//unbound/kinematics:knowledge` (headers, BUILD targets). Builds alone.
2. `src/unbound/visibility` (BUILD, `knowledge.hpp/.cpp`), the dependency rules lines. Builds alone; nothing uses it yet.
3. `render:knowledge_marker` (pure). `drawFlagMarker3d` moves onto `markerBox` with no visible change.
4. Side task D14: `k_shield_bar_overlay_alpha`, the colour parameters of `drawNameplate3d` / `drawCapsuleStatusBars` / `drawHealthShieldBar`, the callers, and removal of the issue link. Independent of steps 1 to 3.
5. Overview: `OverviewAgent::sparse`, `OverviewSource::knowledge`, `drawOverviewAgentSymbol(..., glyph)` and its three callers.
6. `RenderAgent::info`, `FrameSceneInput::knowledge`, `FrameInputs::knowledge`, the frame-assembly pass-through, then the 3D drawing rules (`drawKnowledgeMarker3d`, gated nameplates).
7. Previews: `knowledge` pointers, tracked tubes, delete `markerMarkVisibleTo`.
8. `main.cpp` tracker wiring.
9. `scene_viewer --knowledge`.

Each step builds and leaves the tree green. Steps 5 and 6 are inert until step 8 passes a non-null pointer. The plan touches `render/hud*.cpp`, `renderer*.cpp`, `shell/frame_*`, `app/preview_overlays.*` and `main.cpp`, so it cannot run in parallel with another plan that edits the nameplate loop, the minimap or the preview cache.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (render/overview read kinematics only; visibility sits beside preview, above physics).
- [x] Simulation invariants in GUIDELINES.md hold (no `stepWorld` change; knowledge is a pure function of world, map and its own previous state; affine time only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
