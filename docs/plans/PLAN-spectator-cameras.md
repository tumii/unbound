# PLAN-spectator-cameras: one graceful camera controller for spectators, replays and F5 (R3 of the replay series)

Status: ready
High pair: no
Backlog source: docs/backlog/add-replay-capabilities.md:
> in-game replay view: like spectator (if we add a feature here, it shall be added for spectators too)
> - selecting players, getting their hud, view from 1st, 3rd or freelook around them.
> - switch between players instantly, or via "fly to" which slerps the spectator view in a digestable manner (limited speed, turnrate, acceleration)
> - free fly mode with graceful controls (current F5 has ridiculous speeds)
> - top view (fixed camera from above), click one player to follow them (default 1st person), but slerp into them (digestable)
> [...]
> ... coming to think of it, review mode shall always have mouse for clicking the reviewer hud (and maybe pinpoint details for spectators if streaming etc.)
> - default keys:
>   - num_1, num_2 for next player in team 1/2, num4/5 for prev player in team 1/2, num_0 for overview cam
>   - if following player: num_deci for 1st person, num_3 for 3rd person, num_6 for freelook

Concept sources: `csvs/unbound - spectating.csv` "general: have tools available (hotkeys for players, places, flags; mini stats (see starcraft)) at launch!"; "in-game: [...] just fly around as "ghost""; `csvs/unbound - hud.csv` minimap "same view as spectator top-view".
Depends on: nothing hard. PLAN-replay-playback (R2) makes replays use the spectator path; if R2 lands first, its "first person follows the recorded look" rule moves into this controller (see Design).
Owner of the plan: planner + developer.

## Goal

Watching, as a live spectator or in a replay, gets calm, controllable cameras:
- free fly at human speeds;
- first-person, third-person and freelook views of any player;
- a top view of the whole map;
- rebindable numpad hotkeys;
- a "fly to" that glides to a player instead of cutting.

The cursor stays free for clicking (R4's HUD, top-view picks); holding the right mouse button looks around. The player's F5 debug fly gets the same controller.

## Decisions taken with the developer (2026-09-29)

- **One controller** for live spectators, replays and the in-game F5 debug fly.
- **Free cursor** for spectators and replays; holding the right mouse button captures the mouse for looking (free fly, freelook). F5 for a player with a body keeps the captured mouse.
- **Numbers** (graphics config, live-tunable):
  - free fly: base 15 m/s, Shift ×4, ramp 0.5 s, wheel scales the base within 5..60 m/s;
  - fly-to: max 60 m/s, 30 m/s², 120°/s, arrives within 0.5 m and 2°.
- Planner decisions, reported with the plan:
  - numpad keys switch instantly, and Shift+numpad or a mouse click flies to the target;
  - a followed player who dies: the camera glides up to the map overview (top view), and glides back into them in the same follow view once they respawn (developer, 2026-09-29);
  - in teamless modes, both "team" key pairs cycle everyone.

## Scope

- In:
  1. `render/camera_pose.hpp` (in `render:api`): `CameraPose`, `Ray3d`. `FrameScene::camera_override`. `Renderer::cursorRay` (last frame's active camera). The 3D renderer's `m_fly`/`integrateFly` are removed; the override pose is used instead. `flyCameraPosition`/`flyCameraYaw` are removed.
  2. `ui/spectator_camera.hpp`: `FreeFly` (graceful free fly), `FlyTo` (bounded glide), `SpectatorCamera` (mode machine: free fly, top view, follow first/third/freelook, flying to), `nextInTeam`, `pickAgentAlongRay`, `topViewPose`.
  3. `main.cpp`: spectator and replay camera control through `SpectatorCamera`. F5 through `FreeFly`. Mouse ownership per the decision. Numpad and F6/F7 as rebindable keys. The first-person follow shows the followed player's own look (live and replay).
  4. `app/mouse_mode.hpp`: a `spectator_look_held` owner; spectators no longer capture the mouse while following.
  5. Graphics config fields (5) and input bindings (10); `docs/KEYS.md`.
- Out:
  - The spectator HUD and clicking in it (R4). R3 only provides `flyToAgent` for it to call.
  - Camera paths, bookmarks, "places" and flag hotkeys from the CSV's tool list (follow-up).
  - The 2D backend: it has no mouselook cameras, so spectating there stays as today.
  - Changing the map-select screen's camera.

## Current state

- `render/renderer3d_impl.cpp`:
  - camera choice at 349 (`map_select ? m_map_camera : follow_active ? (first ? m_first : m_third) : fly_active ? m_fly : view mode`);
  - `integrateFly` (523) reads `SDL_GetRelativeMouseState` and `SDL_GetKeyboardState` itself, at `render::k_fly_speed_mm_per_s` = 120 m/s, ×4 with LShift (`render/view_tuning.hpp:17-20`);
  - `aimWorldPosition(view_mode, fly_active, …)` picks `m_fly` when flying;
  - `flyCameraPosition`/`flyCameraYaw` feed the spectator's sound listener (`ui/spectate.hpp` `listenerPose`).
- `render/camera3d.hpp`: `Camera3D{position, yaw, pitch, vertical_fov, …}` (yaw about +z, pitch toward +z, radians, mm). `screenRay(camera, px, py, w, h)` and `worldToScreen` are exact inverses.
- `render/view_cameras.hpp`: `updateFirstPersonCamera`, `updateThirdPersonCamera` (the rig), `firstPersonEyeHeightMm(suit)`.
- `ui/spectate.hpp`: `SpectateState{following, target_id}`, `spectatable`, `nextSpectateTarget`, `followedAgent`, `listenerPose`.
- `app/main.cpp`: `spectate`, `spectate_view` (Z cycle for a follower, `app/view_cycle.hpp`), F5 (1924), F6/F7 (1941–1949) as raw scancodes. The follow camera's look is the spectator's own mouse look (`look_heading_yaw`), not the followed agent's.
- `app/mouse_mode.hpp` `wantsRelativeMouse`: `fly_active` or `spectate_following` captures the mouse.
- Graphics config: `config/game_config.hpp`; fields in `config/game_config_fields.cpp` (`DoubleField{member, min, max}`).

## Design

### Types and modules

- `render/camera_pose.hpp` (part of `render:api`, no new target): `CameraPose{Vec3d position_mm; double yaw_rad; double pitch_rad;}` with the `Camera3D` conventions, and `Ray3d{Vec3d origin_mm; Vec3d direction;}` (unit direction). `FrameScene` gains `std::optional<CameraPose> camera_override`. When it is set and the frame is playing (not map select), the 3D backend builds its free camera from it (perspective, this frame's FOV) and uses it where it used `m_fly`. `FrameScene::fly_active` stays and means "`camera_override` is set", for the HUD gates that read it. The shell sets both together.
- `Renderer::cursorRay(float x, float y) const -> std::optional<Ray3d>`: 3D, `screenRay` through last frame's active camera; 2D returns nullopt.
- `ui/spectator_camera.hpp` (new target `//src/unbound/ui:spectator_camera`; deps `render:api` (camera_pose), `physics:types`, `core`). Pure and SDL-free. The existing `ui -> render:api` edge covers it; no new rule.

### Free fly (`FreeFly`)

- **Velocity:** a velocity state in the camera's yaw frame (forward/right on the horizontal plane, up = world z). The target velocity is `input axes × speed`, with speed = `base × (boost ? boost_factor : 1)`.
- **Ramp:** each step moves the velocity toward the target by at most `speed / ramp_s × dt` per axis, so full speed is reached, and lost after release, in `ramp_s`.
- **Look:** yaw and pitch change only by the given look deltas; pitch is clamped to ±`render::k_fly_pitch_limit`.
- **Wheel:** multiplies `base` by 1.25 per notch, clamped to [5, 60] m/s. The base persists in the controller for the session.

### Fly-to (`FlyTo`)

Each step, given the current pose and a (moving) target pose:
- **Position:** speed `v` rises by `accel × dt`, capped at `max_speed` and at `sqrt(2 × accel × distance)`, so it brakes into the target. Position moves `v × dt` along the straight line to the target, never past it.
- **Orientation:** yaw along the shorter arc and pitch each turn by at most `turn_rate × dt`.
- **Arrival:** when the distance is at most 0.5 m and both angle differences are at most 2°. Then the controller hands over to the destination follow view (or stays at the pose when the destination is free fly or top view).

### Spectator modes (`SpectatorCamera`)

| Mode | Camera | Mouse (RMB held) | Wheel |
|---|---|---|---|
| `k_free_fly` | `camera_override` = FreeFly pose | look | fly speed |
| `k_top` | `camera_override` = `topViewPose(map, vfov, aspect)` (fixed) | – | – |
| `k_follow` + `k_first` | follow camera, first person, look = the followed agent's `look.view_yaw`/`view_pitch` | – | – |
| `k_follow` + `k_third` | follow camera, third person, orbit yaw/pitch = the followed agent's look | – | third-person distance (as today) |
| `k_follow` + `k_freelook` | follow camera, third person, orbit yaw/pitch = the spectator's own, which the mouse turns | orbit | distance |
| `k_flying_to` | `camera_override` = FlyTo pose toward the destination's pose | – | – |

- **Destination pose.** For `k_first`: the agent's eye (`position + firstPersonEyeHeightMm(suit)`) with its look. For `k_third`/`k_freelook`: the pose the renderer's third-person rig would produce for that agent and yaw/pitch. `main.cpp` computes it every frame with the pure `render/view_cameras.hpp` helpers (`updateThirdPersonCamera` on a scratch `Camera3D`) and hands it to `SpectatorCamera::step`, so the glide ends exactly where the follow camera takes over.
- **Top view pose.** Above the map centre, looking straight down (`pitch = −k_fly_pitch_limit`, yaw = +y up the screen). The height fits the whole map with 5 % margin: `max(half_width / tan(hfov/2), half_depth / tan(vfov/2)) × 1.05 + map max terrain height`.
- **Target dies or leaves.** When a followed agent (or the agent a flight is heading to) stops being spectatable, the camera starts a flight to the top-view pose. The target and its follow view are remembered as the *awaited* target. While awaited, the camera flies to or stays in `k_top`. When an agent with the awaited id is spectatable again, the camera flies to it in the remembered view, and arrival ends the wait. Any explicit operation (a key, a click, `freeFly`, `topView`) clears the wait.
- **Starting mode.** Free fly when there is no viewer. In a replay with a viewer: follow the viewer, first person (as R2).
- **Operations:**
  - `followInstant(id, view)`;
  - `flyToAgent(id, view)`: from the current pose to that agent;
  - `topView()`: instant;
  - `flyToTop()`;
  - `freeFly()`: keeps the current pose, zero velocity;
  - `setFollowView(view)`: instant while following; ignored otherwise;
  - `cycleNext(agents)`: F7, next spectatable agent by id, instant.

### Keys (input domain, read only while spectating or in a replay)

| Action | Field | Default | Draft |
|---|---|---|---|
| next player, team 1 | `bind_spec_next_team_1` | Keypad 1 | num_1 |
| next player, team 2 | `bind_spec_next_team_2` | Keypad 2 | num_2 |
| previous player, team 1 | `bind_spec_prev_team_1` | Keypad 4 | num4 |
| previous player, team 2 | `bind_spec_prev_team_2` | Keypad 5 | num5 |
| top view | `bind_spec_top_view` | Keypad 0 | num_0 |
| first person | `bind_spec_first_person` | Keypad . | num_deci |
| third person | `bind_spec_third_person` | Keypad 3 | num_3 |
| freelook | `bind_spec_freelook` | Keypad 6 | num_6 |
| follow ↔ free fly | `bind_spec_toggle_free` | F6 | today's F6 |
| next player (any) | `bind_spec_next` | F7 | today's F7 |

- **Next/previous in a team:** `nextInTeam(agents, team, current, ±1)` goes by agent id among spectatable agents with `team_id == team`, wrapping. In a mode with `team_count == 0`, team 1 and team 2 both cycle all spectatable agents. The new target is followed in the current follow view, or first person when not following.
- **Shift held** with any of the first five → `flyToAgent` / `flyToTop` instead of the instant switch.
- **Top view click:** a left click, when the cursor is not over ImGui (`!ImGui::GetIO().WantCaptureMouse`) and the mode is `k_top` or `k_free_fly`, casts `renderer->cursorRay(x, y)`. `pickAgentAlongRay` chooses an agent, and the camera flies to it in first person (draft: "default 1st person").
- The old hard-coded F6/F7 checks go; F5 stays hard-coded as today.

### F5 debug fly (player with a body)

Same `FreeFly`: WASD/Space/E up, C/Q down, LShift boost (today's keys, now read in `main.cpp` from `SDL_GetKeyboardState`), mouse captured. `camera_override` carries its pose. The 120 m/s glide is gone.

### Mouse ownership

`MouseOwners` gains `spectator_look_held`, and `spectate_following` is removed. `wantsRelativeMouse` returns true while playing without a modal when `fly_active && !spectating` (the player's F5), or `view_mode != k_side && has body`, or `spectator_look_held`. It returns false otherwise, so spectators and replays have a visible cursor.

### Sound listener

`listenerPose` takes the spectator camera's current pose (free fly, top, fly-to) instead of `flyCameraPosition`. While following, it uses the agent as today.

### Config (graphics domain)

| Key | Field | Default | Range | Source |
|---|---|---|---|---|
| `spectator_fly_speed_mps` | `DoubleField` | 15 | 1..200 | developer |
| `spectator_fly_boost` | `DoubleField` | 4 | 1..10 | developer |
| `spectator_flyto_max_speed_mps` | `DoubleField` | 60 | 5..300 | developer |
| `spectator_flyto_accel_mps2` | `DoubleField` | 30 | 1..500 | developer |
| `spectator_flyto_turn_dps` | `DoubleField` | 120 | 10..1080 | developer |

Constants in `ui/spectator_camera.hpp`, each with its source:
- `k_fly_ramp_s` = 0.5 (developer);
- `k_flyto_arrive_mm` = 500 and `k_flyto_arrive_rad` = 2° (developer);
- `k_fly_wheel_factor` = 1.25 (engineering: about 10 notches span 5..60 m/s);
- `k_fly_base_min_mps` = 5 and `k_fly_base_max_mps` = 60 (developer);
- `k_pick_radius_mm` = 2000 (engineering: about a capsule plus the aim slop of a click on a small figure);
- `k_top_view_margin` = 1.05 (engineering).

### Public API sketch

```cpp
// src/unbound/render/camera_pose.hpp  (render:api)
namespace unbound {
/// \brief A free camera: world mm position, yaw about +z and pitch toward +z in radians (the
///   render3d::Camera3D conventions).
struct CameraPose {
    Vec3d position_mm{};
    double yaw_rad = 0.0;
    double pitch_rad = 0.0;
};
/// \brief A world ray: origin in mm, unit direction.
struct Ray3d {
    Vec3d origin_mm{};
    Vec3d direction{1.0, 0.0, 0.0};
};
}
// FrameScene gains:  std::optional<CameraPose> camera_override;
// Renderer gains:
/// \brief The world ray under pixel (x, y) through last frame's active camera; nullopt on a
///   backend without 3D cameras (2D).
[[nodiscard]] virtual std::optional<Ray3d> cursorRay(float x, float y) const = 0;
// Renderer loses flyCameraPosition() and flyCameraYaw().
```

```cpp
// src/unbound/ui/spectator_camera.hpp  (//src/unbound/ui:spectator_camera)
namespace unbound::ui {

struct CameraTuning {
    double fly_speed_mps = 15.0;
    double fly_boost = 4.0;
    double flyto_max_speed_mps = 60.0;
    double flyto_accel_mps2 = 30.0;
    double flyto_turn_dps = 120.0;
};

/// \brief One frame's free-fly input: axes in {-1, 0, 1} (forward, right, up), boost, look deltas
///   in radians (already scaled by sensitivity; 0 when the mouse is not captured), wheel notches.
struct FlyInput {
    int forward = 0, right = 0, up = 0;
    bool boost = false;
    double look_yaw_rad = 0.0, look_pitch_rad = 0.0;
    double wheel_notches = 0.0;
};

/// \brief Graceful free fly (see PLAN-spectator-cameras "Free fly").
class FreeFly {
   public:
    /// \brief Advances `pose` by `dt_s`: yaw += look_yaw, pitch += look_pitch clamped to
    ///   ±render::k_fly_pitch_limit; base speed *= k_fly_wheel_factor^wheel clamped to
    ///   [k_fly_base_min_mps, k_fly_base_max_mps] (initially tuning.fly_speed_mps clamped the same
    ///   way); velocity moves toward axes * base * (boost ? fly_boost : 1) (forward/right in the
    ///   horizontal yaw frame, up = +z) by at most (that speed / k_fly_ramp_s) * dt per axis;
    ///   position += velocity * dt.
    /// \pre dt_s >= 0.
    [[nodiscard]] CameraPose step(CameraPose pose, FlyInput const& input, CameraTuning const& tuning,
                                  double dt_s);
    /// \brief Zero velocity (the base speed is kept).
    void stop();
    [[nodiscard]] double baseSpeedMps() const;
};

/// \brief A bounded glide toward a (possibly moving) target pose.
class FlyTo {
   public:
    /// \brief The next pose: speed rises by accel*dt, capped at max speed and at
    ///   sqrt(2*accel*distance); position moves that far along the line to `target` (never past
    ///   it); yaw (shorter arc) and pitch each turn by at most turn_rate*dt. `arrived` is true when
    ///   the new distance <= k_flyto_arrive_mm and both angle differences <= k_flyto_arrive_rad.
    /// \pre dt_s >= 0.
    struct Step {
        CameraPose pose;
        bool arrived = false;
    };
    [[nodiscard]] Step step(CameraPose const& current, CameraPose const& target,
                            CameraTuning const& tuning, double dt_s);
    /// \brief Speed back to 0 (a new flight).
    void reset();
};

enum class FollowView : std::uint8_t { k_first, k_third, k_freelook };
enum class SpectatorMode : std::uint8_t { k_free_fly, k_top, k_follow, k_flying_to };

/// \brief What the renderer should show this frame.
struct SpectatorFrame {
    std::optional<CameraPose> camera_override;  ///< set in free fly, top, flying to, target absent
    std::optional<std::uint64_t> follow_id;      ///< set when the follow camera draws an agent
    FollowView view = FollowView::k_first;
    double look_yaw_rad = 0.0;    ///< first/third: the agent's look; freelook: the spectator's orbit
    double look_pitch_rad = 0.0;
};

/// \brief The spectator's camera mode machine (see the mode table in PLAN-spectator-cameras).
class SpectatorCamera {
   public:
    explicit SpectatorCamera(CameraPose start);
    void followInstant(std::uint64_t agent_id, FollowView view);
    void flyToAgent(std::uint64_t agent_id, FollowView view);
    void topView();
    void flyToTop();
    /// \brief Free fly from the current pose, velocity zero.
    void freeFly();
    /// \brief While following (or flying to an agent): switch the view; otherwise ignored.
    void setFollowView(FollowView view);
    /// \brief Advances one frame.
    /// \detail `agent_destination` is this frame's pose of the agent a flight heads to (or that is
    ///   awaited), for its view, computed by the caller; `top_pose` is the top-view pose. `agents`
    ///   decides presence: when the followed or targeted agent is not `spectatable`, the camera
    ///   starts a flight to `top_pose` and awaits that agent (id and view kept, `awaiting()` true);
    ///   when the awaited agent is spectatable again, a flight to it starts, and its arrival
    ///   switches to k_follow in the remembered view and ends the wait. Every public operation
    ///   clears the wait. `input` moves free fly (and the freelook orbit through its look deltas).
    ///   Arrival switches k_flying_to to k_follow (agent destination) or k_top.
    [[nodiscard]] SpectatorFrame step(std::vector<PlayerState> const& agents,
                                      std::optional<CameraPose> const& agent_destination,
                                      CameraPose const& top_pose, FlyInput const& input,
                                      CameraTuning const& tuning, double dt_s);
    /// \brief Whether the camera is waiting for a dead or departed target to return.
    [[nodiscard]] bool awaiting() const;
    [[nodiscard]] SpectatorMode mode() const;
    [[nodiscard]] std::optional<std::uint64_t> target() const;
    [[nodiscard]] FollowView followView() const;
    /// \brief The pose the camera had at the end of the last step (for the sound listener).
    [[nodiscard]] CameraPose pose() const;
};

/// \brief The spectatable agent after (`direction` = +1) or before (-1) `current` in agent-id
///   order among those with `team_id == team`, wrapping; with `teamless` true every spectatable
///   agent qualifies regardless of team. An absent or unqualified `current` starts at the lowest
///   (+1) or highest (-1) id. nullopt when nobody qualifies.
/// \pre direction is +1 or -1.
[[nodiscard]] std::optional<std::uint64_t> nextInTeam(std::vector<PlayerState> const& agents,
                                                      std::uint8_t team, bool teamless,
                                                      std::optional<std::uint64_t> current,
                                                      int direction);

/// \brief The spectatable agent whose capsule centre lies within `radius_mm` of `ray` and in
///   front of its origin, nearest to the origin along the ray; nullopt when none.
[[nodiscard]] std::optional<std::uint64_t> pickAgentAlongRay(Ray3d const& ray,
                                                             std::vector<PlayerState> const& agents,
                                                             double radius_mm);

/// \brief The fixed top view: above the map centre, pitch = -render::k_fly_pitch_limit, yaw = +pi/2,
///   at height max(width/2 / tan(hfov/2), depth/2 / tan(vfov/2)) * k_top_view_margin +
///   `max_terrain_mm`.
/// \pre map extents, fovs and aspect positive.
[[nodiscard]] CameraPose topViewPose(double map_width_mm, double map_depth_mm,
                                     double max_terrain_mm, double vertical_fov_rad, double aspect);

}  // namespace unbound::ui
```

```cpp
// src/unbound/app/mouse_mode.hpp  (MouseOwners changes; wantsRelativeMouse rule)
/// \brief ... while playing with no modal open it is captured by the player's own fly camera
///   (`fly_active && !spectating`), a mouselook view of a player with a body, or a spectator
///   holding the look button (`spectator_look_held`); released otherwise.
```

## Acceptance criteria

1. Build, tests, `unused_deps.py --check`, `dependency-graph.sh --check` green; no new rule.
2. Free fly (spectator and F5) moves at the configured base speed, reaches it within `k_fly_ramp_s`, and stops within it after release. Shift gives × `spectator_fly_boost`. The wheel stays within 5..60 m/s.
3. Fly-to never exceeds the configured speed and turn rate, never overshoots, and ends exactly in the follow camera's pose (no visible cut at the hand-over), for every suit (light, medium, heavy) and for first person, third person and freelook.
4. Every key in the table does what the table says, in team modes and in teamless modes; Shift variants fly.
5. A left click in top view on a player flies into their first person. A click on nothing does nothing. A click on ImGui does not pick.
6. First-person follow shows the followed player's own look, live and in a replay. Third person orbits behind their look. Freelook orbits with the right mouse button held.
7. Spectators and replays show the cursor; holding the right mouse button captures it and releasing gives it back. A player with a body is unchanged.
8. A followed player who dies: the camera glides (within the fly-to limits) to the map overview; on respawn it glides back into them in the view it had. A key or click meanwhile cancels the wait.
9. The 3D renderer no longer reads SDL keyboard or mouse state for the camera (`integrateFly` is gone).
10. At 720p and 1080p the top view shows the whole map on every shipped map.

## Test contract

- **`FreeFly::step`**:
  - zero input keeps the pose;
  - velocity reaches the target speed after `k_fly_ramp_s` and not before (sample at ½ and 1 × ramp);
  - release decays to 0 in `k_fly_ramp_s`;
  - boost multiplies;
  - up moves along +z whatever the pitch;
  - the pitch clamp;
  - wheel clamps at both ends;
  - `stop` zeroes the velocity and keeps the base;
  - dt 0 changes nothing.
- **`FlyTo::step`**:
  - speed never exceeds max, nor `sqrt(2·a·d)`;
  - it never passes the target;
  - the turn per step is at most rate × dt, along the shorter arc across ±π;
  - `arrived` exactly at the tolerances (just inside / just outside);
  - a moving target is still reached when it moves slower than max speed;
  - `reset`.
- **`SpectatorCamera`**:
  - every operation's resulting mode and target;
  - `setFollowView` ignored when not following;
  - `step` in `k_first` returns `follow_id` and the agent's own look, in `k_third` the agent's look, in `k_freelook` the orbit moved by the look deltas;
  - the free modes return `camera_override`;
  - flying to an agent arrives and switches to `k_follow` with the requested view;
  - `flyToTop` arrives in `k_top`;
  - a dead target starts a flight to `top_pose` (`awaiting()` true, arriving in `k_top`); its reappearance starts a flight back that arrives in `k_follow` with the remembered view (`awaiting()` false); death during the flight back returns to the top-view flight; an explicit operation while awaiting clears the wait and the dead target's return then changes nothing.
- **`nextInTeam`**: forward and backward order, wrap, team filter, teamless, dead agents and spectators skipped, absent current, empty → nullopt.
- **`pickAgentAlongRay`**: the nearest along the ray wins over a nearer-to-the-ray one further away; behind the origin is ignored; outside the radius → nullopt; dead agents are ignored.
- **`topViewPose`**: the four corners of the map at ground height project inside the view (use `render3d::worldToScreen` on a `Camera3D` built from the pose) for square, wide and tall maps and both 16:9 and 4:3; pitch and yaw as stated.
- **`wantsRelativeMouse`**: the truth table of the new rule (spectator following → false; spectator look held → true; player F5 → true; modal → false).
- **Do not test:** config default values, key defaults, anything drawn.

## Playtest steps

1. Join a server with bots as spectator (F8). The cursor is visible. Hold the right mouse button: look around; release: cursor back.
2. Free fly (F6): WASD at a calm 15 m/s, Shift for 60 m/s; it starts and stops smoothly. The wheel changes the base speed. The in-game F5 as a player feels the same.
3. Keypad 1 / 2 / 4 / 5 step through each team's players instantly. Shift+Keypad 1 glides there: it never whips around faster than you can follow (turn ≤ 120°/s).
4. Keypad . / 3 / 6 while following: first person shows exactly where they look; third person sits behind their aim; freelook lets you orbit with RMB.
5. Keypad 0: the whole map from above. Click a player: the camera glides down into their eyes.
6. Follow someone until they die: the camera glides up to the map overview; when they respawn it glides back into them (same view as before). Is the up-and-down trip too long on big maps? Report it.
7. In a replay (R2): the same keys and behaviour.
8. Too slow, too fast, too twitchy? Tune the five `spectator_*` graphics settings live in the config menu and report the values you like.

## Sequencing

1. `render/camera_pose.hpp`, `FrameScene::camera_override`, `Renderer::cursorRay`. The 3D backend uses the override when set; `m_fly`/`integrateFly` stay until step 4, so behaviour is unchanged.
2. `ui:spectator_camera` (all pure types and functions) + tests.
3. Config fields and bindings + `docs/KEYS.md`.
4. `main.cpp`: F5 through `FreeFly` (sets `camera_override`); remove `integrateFly`, `m_fly` usage for input, `flyCameraPosition`/`flyCameraYaw`; the listener from the controller pose.
5. `main.cpp`: spectator path through `SpectatorCamera` (keys, Shift variants, click pick, destination pose computation, first-person look from the followed agent); `mouse_mode` rule.

Steps 4–5 touch `app/main.cpp` and must not run in parallel with R2 step 8 or R4. Steps 1–3 can run beside plans that do not touch `render/renderer_api.hpp`, `renderer3d_impl.cpp` or `config/`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source.
- [x] No new dependency edge (`ui -> render:api` exists); no cycle.
- [x] No simulation change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
