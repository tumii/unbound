# PLAN-spawn-funnel: one-click spawn pick, reserved spawn positions, spawn-in-the-orb

Status: ready
Backlog source: docs/backlog/improve-spawning.md
Concept sources: csvs/unbound - gameplay.csv rows "spawn-where-you-want: after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout", "spawn protection: nobody likes to get spawn-camped, ergo there will be a short spawn invulnerability; ..."; csvs/unbound - gametypes.csv row "general: in contrast to most arena-type shooters here you will spawn in your chosen loadout"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The spawn funnel's last step becomes one gesture (click, or click-drag-release for the heading), and the countdown becomes real: the body exists in the world from the moment of confirm, frozen and invulnerable inside its shell, looking around in the player's usual view until the timer runs out. Spawn positions become server-known reservations that keep teammates a configurable distance apart, replacing the body-clearance heuristics. This removes the client-side "preview" state that races the view switch (ISSUES "The spawn countdown/preview races the view switch") and gives the spawn shell the meaning ISSUES "Spawn separation is mitigation, not a cure" asked for.

Draft, quoted in full (docs/backlog/improve-spawning.md):

> - selecting spawn position shall only require a single click, default orientation is towards mid of map.
> - you can click (mousedown and drag for setting the orientation, then the spawn is selected on mouseup)
> - spawn positions are permanent (known to server with spawnrequest etc) and prohibit any other teammate to set their spawn position within a configurable distance (5m default). There is no further "spawn protection".
> - while spawning, player goes into their last view (if it was 3d 1st person, that it stays). They start in the spawning orb, in their armor and can already look around until timer ran out.
> - i.e, they can already aim and/or change view, but shooting is blocked and also the spawning orb is invulnerable (so they cannot be damaged)

## Scope

- In:
  1. Map screen pick = mouse-down places the point; drag sets the heading; mouse-up confirms. A release without a drag (below a pixel threshold) faces the map centre (world origin). `AppMode::k_birds_eye_select_direction` is deleted.
  2. Spawn reservations: the server's spawn-marker table IS the reservation table, filled from the spawn request itself (no separate `k_spawn_marker` message any more). A pick within `spawn_reservation_distance_m` (config, `server` domain, default 5.0) of a same-team reservation is refused client-side (prompt says so, exclusion rings drawn on the map screen) and relocated server-side by the existing deterministic ring walk. Body-based clearance (`k_min_body_overlap_mm`, `minEnemyClearanceMm`) is deleted.
  3. Spawn-on-confirm with a sim-side hold: `PlayerState::spawn_hold_remaining_ns` is set at spawn to `respawn_delay_s`; while positive the body is frozen in place, takes no damage, cannot fire/melee/throw/jet/jump/dash/move, but may switch weapon slot. Applies to every spawn (humans, bots, duel promotions). `stepWorld` counts it down.
  4. The client leaves the map screen for its last view (`view_mode` untouched) at confirm; the countdown text reads the authoritative hold; the shell + translucent capsule draw around every held agent (own and peers) in both backends; the 3D preview camera path (`FrameScene::spawn_preview*`) and the marker ghost (`SpawnMarker::spawning`, `SpawnMarkerData::spawning_now`) are deleted.
- Out (non-goals and follow-ups):
  - No post-hold invulnerability or first-self-damage immunity ("no further spawn protection"). The developer reconciles the gameplay.csv "spawn protection" row's self-damage sentence with the draft; until then the CSV row is superseded by the draft.
  - No enemy-aware spawn selection (ISSUES "Spawn separation is mitigation" — the orb supersedes it; the orchestrator closes that entry).
  - `k_spawn_height_above_ground_mm` (10 m) stays: a held body hangs 10 m up and drops when the orb pops. Playtest judges it; retune is a follow-up.
  - The `respawn_delay_s` live-edit desync (ISSUES "A live edit to `respawn_delay_s` desyncs") is untouched; the hold is set by whoever builds the spawn state, so the host's value wins for every joiner automatically, which narrows the issue to local play.
  - No change to K/M semantics, the loadout step, the team step, spectating.

## Current state

- Flow (app/main.cpp): `k_birds_eye_select_spawn` → left click (`pick_world`, `accept_spawn_pick` = `spawnPickAllowed`) → `k_birds_eye_select_direction` → second click → `confirm_respawn(point, direction)`; Enter / "Spawn Here" reuse `remembered_spawn`. `confirm_respawn` announces a marker (`announce_spawn_marker`, `spawning=true`), arms `respawn_fire_at_ns` (`ui::respawnFireNs`), sets `spawn_preview_point/heading`, and on the 3D backend flips `app_mode` to `k_playing` so `FrameScene::spawn_preview` drives a third-person preview camera + own ghost (render/renderer3d_impl.cpp `drawWorld`, `spawn_preview` branch). `do_respawn` fires when the timer elapses: publishes `RespawnRequest{makeSpawnState(...)}`, `awaiting_respawn`, `app_mode = k_playing`. `simInputLive(app_mode, spawn_countdown_active, ...)` (app/sim_input_gate.hpp) mutes input during the countdown. ISSUES "The spawn countdown/preview races the view switch" is this design.
- Server (server/game_host.cpp `k_spawn_request`, `respawnLocal`, `spawnPromoted`): `selectSpawn(map, team, x, y, occupiedSpawnPoints(...))` clamps to extent/zone and relocates against live bodies; `m_spawn_factory(loadout, x, y)` → `GameServer::addAgent/resetAgent`. Markers arrive separately (`k_spawn_marker` → `Joiner::spawn_marker`, `setLocalSpawnMarker`) and are broadcast as `k_spawn_markers` (`SpawnMarkerEntryData{agent_id, SpawnMarkerData{x,y,dir,suit,spawning_now}}`); app/session.cpp filters the local agent out before publishing `SpawnMarkerTag`s.
- Sim: `applyDamage`/`applyArmorDamage` (physics/physics_world.cpp) are the only damage sites; `step()` reads every command from `PlayerInputState`; `PlayerState` has no hold field. `k_snapshot_format_version = 14` (sync/serialization.hpp).
- Local play (app/session.cpp `runPhysicsThread`) rebuilds the whole `GameServer` from `RespawnRequest::initial_state`; `makeSpawnState(map, x, y, loadout)` is the one spawn-state builder (callers: session.cpp factory + local path, main.cpp preview + peer ghost, tutorial_director.cpp, session_test.cc).
- STATUS sections: "Team spawn selection is server-side", "Spawn clearance is two rules, not one", "The spawn shell encloses a preview capsule", "Spawn flow", "Session info announcement". ISSUES: "Simplify spawn selection" (this plan), "The spawn countdown/preview races the view switch" (closed by design), "Spawn separation is mitigation" (superseded), "`spawn_select`'s ring search banks clearance off the slice a CLAMPED session" (search stays, occupancy semantics change; leave open, reword).

## Design

### Modules touched (dependency direction unchanged; no new package edge)

| Module | Change |
|---|---|
| `physics:types` `state.hpp` | `PlayerState::spawn_hold_remaining_ns` (NanosecondI64, default 0), wire field. |
| `physics:sim` `physics_world.{hpp,cpp}` | `applyDamage`/`applyArmorDamage` no-op while held; `step()` freezes a held body and ignores its commands except `desired_slot`; new pure `heldInput(input)`. |
| `sync` `serialization.{hpp,cpp}` | encode/decode the field; `k_snapshot_format_version` 14 → 15; decode rejects a negative hold. |
| `net` `messages.{hpp,cpp}` | `SpawnRequestData` gains direction + `reserve_only`; `SpawnMarkerData` loses `spawning_now`; `SpawnMarkerEntryData` gains `team_id`; `SessionInfoData` gains `spawn_reservation_distance_m`; `k_spawn_marker` (17) and `encodeSpawnMarker/decodeSpawnMarker` deleted. |
| `server` `spawn_select.{hpp,cpp}` | `SpawnPoint` = reservation; `selectSpawn(map, team, x, y, reservations, min_separation_mm)`; `spawnPickAllowed(map, team, x, y, reservations, min_separation_mm)`; new `reservationBlocks(...)`; `k_min_body_overlap_mm`, `minEnemyClearanceMm` deleted (ring step becomes `k_reservation_search_step_mm`). |
| `server` `game_host.{hpp,cpp}` | reservation table from requests; `reserve_only` handling; `setSpawnReservationDistance`; `SpawnFactory` unchanged. `occupiedSpawnPoints` → `reservationsExcept(agent_id)`. |
| `config` | `spawn_reservation_distance_m` (`server` section, double, [0, 50], default 5.0). |
| `app` `session.{hpp,cpp}` | `makeSpawnState(..., NanosecondI64 spawn_hold)`; `SpawnMarkerRequest` + `spawn_marker_buffer` deleted; `RespawnRequest` carries direction + `reserve_only`; `SpawnMarkerTag` gains `team_id`, own agent no longer filtered; `SessionInfo` gains the distance; factories pass the hold. |
| `app` `sim_input_gate.hpp` | `simInputLive` loses `spawn_countdown_active`. |
| `app` `main.cpp` | drag pick; confirm = spawn now; countdown from snapshot; preview state deleted. |
| `ui` `spawn_marker.hpp` | `respawnFireNs` deleted; new `spawnDirectionFromDrag`, `directionTowardMapCentre`; `join_prompt.hpp` refusal reason. |
| `render:api` `renderer_api.hpp` | `FrameScene::spawn_preview*` deleted; `SpawnMarker` loses `spawning/ghost_feet_mm/suit_type`, gains `exclusion_radius_mm`. |
| `render:backend_3d` / `backend_2d` | shell + translucent capsule for every `RenderAgent`/ego whose hold > 0; exclusion rings on the map screen. |
| `docs/KEYS.md` | "Confirm spawn: Enter" stays; the funnel paragraph gets the click/drag sentence (orchestrator). |

### Threads and ownership

Unchanged: the hold is sim state (physics thread / server), the render thread reads it from the published `LocalPlayerView`/`RenderAgent` states. The reservation table lives on the host thread (`GameHost`) and reaches the render thread through the existing `spawn_markers_buffer`.

### Wire / format

- `k_snapshot_format_version` 15. No back-compat readers (GUIDELINES).
- `SpawnRequestData{ Loadout loadout; int64 x_mm, y_mm; int32 dir_x_milli = 1000, dir_y_milli = 0; bool reserve_only = false; }`. `reserve_only` is the M-while-alive re-pick: reservation updated, no body touched.
- `SpawnMarkerData{ x_mm, y_mm, dir_x_milli, dir_y_milli, suit }` (`spawning_now` gone). `SpawnMarkerEntryData{ agent_id, team_id, marker }`.
- `SessionInfoData{ constraint, respawn_delay_s, spawn_reservation_distance_m = 5.0, map_name }`.
- `MessageType::k_spawn_marker = 17` removed; the value stays unused (do not renumber).

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `spawn_reservation_distance_m` default | 5.0 m, range [0, 50] | draft "configurable distance (5m default)" | `config/game_config.hpp` + fields table |
| `k_reservation_search_step_mm` | 1000 mm | engineering: fine enough that a 5 m ring walk finds a point inside a 7.3 m testbed zone; replaces the 2 m overlap step | `server/spawn_select.hpp` |
| `k_spawn_drag_threshold_px` | 6 px | engineering: below a typical click jitter | `ui/spawn_marker.hpp` |
| hold duration | `respawn_delay_s` (config, `server` domain, [0, 10]) converted `llround(s * 1e9) * ns` | existing config field; draft "until timer ran out" | set by the spawn factories (`app/session.cpp`) |
| map centre | world (0, 0) | `selectSpawn` doc: "grids are centered on world (0, 0)" | `ui/spawn_marker.hpp` `directionTowardMapCentre` |
| exclusion ring alpha | reuse `k_spawn_ghost_sphere_alpha` | existing tuning | `render/view_tuning.hpp` |

### Algorithms

**Held body in `step()`** (physics/physics_world.cpp, at the top of the templated `step`): if `prev.spawn_hold_remaining_ns > 0`: `out = prev` carried through exactly like a normal tick for the bookkeeping fields (`timestamp`, `prev_position = position`, cooldown timers keep counting, shield regen keeps running), `velocity = 0`, position unchanged, `jetting=false`, `skiing=false`, `grounded` unchanged, and the input is replaced by `heldInput(input)` (only `desired_slot`, `timestamp`, `aim_target`, `view_yaw/pitch` survive) so the existing slot-switch branch runs and every fire/melee/throw/jet/jump/dash branch sees "no command". `spawn_hold_remaining_ns = max(0, prev - k_tick_duration)`. The weapon-slot switch and its `slot_switch_ticks` animation run as usual. Implemented as an early path that reuses the existing slot-switch code (extract it into `stepSlotSelection(prev, input) -> (slot, previous_slot, switch_ticks)` if it is not already separable), never a copy of the movement code.

**Invulnerability**: `applyDamage` and `applyArmorDamage` return 0 and touch nothing (including `last_damage`) when `state.spawn_hold_remaining_ns > 0`. Explosion impulse still writes `velocity` in `applyExplosionForce`; the next `step()` zeroes it before integrating, so a held body never moves. Suicide (`GameServer::killAgent`) sets `armor = 0` directly and the death check in `world_step.cpp` is not a damage site, so K still kills a held body.

**Reservations** (`server/spawn_select.cpp`): `reservationBlocks(candidate, team, reservations, min_mm)` is true when any reservation `r` with `sameSide(team, r.team_id)` lies within `min_mm` (plan-view Euclidean, `<` strictly; `min_mm <= 0` never blocks). `sameSide(a, b)`: `a == 0 || b == 0 || a == b` (a teamless mode has no enemies to ignore, matching the previous teamless rule). `selectSpawn`: clamp → zone rule (unchanged) → if `reservationBlocks` then the existing concentric-square ring walk with step `k_reservation_search_step_mm`, first legal (same zone footprint / extent) point that is not blocked; exhaustion returns the legal visited point with the largest distance to the nearest same-side reservation (the previous farthest-from-enemy fallback, re-targeted). The walk's radius bound: `ceil(min_mm / step) + 1` rings beyond the first unblocked ring is enough; keep the current bound logic.

**Host reservation table**: on `k_spawn_request` the host computes `point = selectSpawn(map, team, x, y, reservationsExcept(joiner id), m_reservation_mm)`, stores `joiner->spawn_marker = {point, dir, loadout.suit}`, marks markers dirty, and — unless `reserve_only` — spawns as today. `respawnLocal(PlayerState, dir, reserve_only)` does the same for the ego (`m_local_spawn_marker`). `spawnPromoted` replays `last_spawn_request` through the same path (never `reserve_only`). Reservations persist across death (the draft's "permanent"); they are dropped with the joiner on disconnect (today's marker behaviour).

**Client pick** (app/main.cpp): mouse-down on `k_birds_eye_select_spawn` with `canRequestSpawn` → `pick_world` → `accept_spawn_pick(point)` (zone rule, then `reservationBlocks` over `spawn_markers_buffer` entries whose `agent_id != own`, with `session_reservation_distance_mm()`); on accept `drag_anchor = point`, `drag_anchor_px = (x, y)`, `have_live_pick = true`. Mouse-motion updates the live direction line (`spawnDirectionFromDrag`). Mouse-up with an anchor → `confirm_respawn(anchor, spawnDirectionFromDrag(anchor, pick_world(x, y), moved_px))`. Right-click during a drag clears the anchor and cancels as today. Enter / "Spawn Here" keep confirming `remembered_spawn` (which is now the own server marker when present, else the local memory).

**Confirm** (`confirm_respawn`): `map_edit_mode` → publish `RespawnRequest{reserve_only=true}` (no body change) and return to play. Otherwise publish `RespawnRequest{initial_state = makeSpawnState(map, x, y, loadout, hold), direction, reserve_only=false}`, `awaiting_respawn = true`, `app_mode = k_playing`, mouselook re-seeded from `direction` as `do_respawn` does today. There is no timer, no `respawn_fire_at_ns`, no `spawn_preview_*`. The countdown window shows `snapshot.spawn_hold_remaining_ns / 1e9` while `has_body && hold > 0` ("Spawning in %.1f s"), and "Spawning…" while `awaiting_respawn && !has_body`.

**Rendering**: 3D `drawWorld`: for the ego (when `ego_has_body` and hold > 0) and for every `RenderAgent` with hold > 0, draw the translucent capsule (`k_spawn_preview_capsule_alpha`) at the body's feet and `addGhostShell` centred at `feet + capsuleCenterUpMm(suit)` with `spawnGhostShellRadiusMm(suit, k_spawn_ghost_shell_margin_scale)` — the existing code, re-keyed from the state instead of `spawn_preview`/`m.spawning`. In first person the own capsule stays hidden as today; the shell draws (cull-none pipeline handles the eye inside it). 2D: a filled translucent circle of the same radius in the effect colour behind the capsule sprite for any held agent. Map screen (both backends): every `SpawnMarker` with `exclusion_radius_mm > 0` gets a thin ring of that world radius around its origin (3D: through the map camera's orthographic scale; 2D: the bird's-eye world→pixel scale that `pickSpawnWorld` inverts). `main.cpp` sets `exclusion_radius_mm = session_reservation_distance_mm()` for markers whose `team_id` is same-side with `picking_team()`, else 0.

### Public API sketch

```cpp
// physics/state.hpp  (inside PlayerState, after `last_damage`)
/// Remaining spawn hold: while > 0 this body is materialising -- frozen in place, invulnerable,
/// every command but the weapon-slot selection ignored (physics_world.hpp step / applyDamage).
/// Set by the spawn factory from the session's respawn delay, counted down by step(), 0 for a
/// live body. Rides the wire (a predicting client must agree on when the hold ends).
NanosecondI64 spawn_hold_remaining_ns = 0 * ns;

// physics/physics_world.hpp
/// \brief The input a HELD body (spawn_hold_remaining_ns > 0) is stepped with: `desired_slot`,
///   `timestamp`, `aim_target`, `view_yaw` and `view_pitch` copied from `input`, every other
///   command at its default (no movement, jet, jump, dash, ski, attach, fire, melee or throw).
/// \detail Pure; step() calls it so the freeze is one rule and not a condition per branch.
[[nodiscard]] PlayerInputState heldInput(PlayerInputState const& input);

/// (changed \detail on step, both overloads)
/// \detail ... A body with `prev.spawn_hold_remaining_ns > 0` is stepped with heldInput(input):
///   position unchanged, velocity zeroed before integration (so an explosion impulse written between
///   ticks never moves it), jetting/skiing false, timers (cooldowns, melee, shield regen) advance as
///   usual, the slot switch runs as usual, and the hold is decremented by one tick, floored at 0.
///   The tick that brings it to 0 is still a held tick; the next one is live.

/// (changed \detail on applyDamage and applyArmorDamage)
/// \detail ... A no-op returning 0 -- shield, armor and `last_damage` untouched -- while
///   `state.spawn_hold_remaining_ns > 0` (the spawn orb is invulnerable). Suicide bypasses this by
///   writing armor directly (GameServer::killAgent).

// server/spawn_select.hpp
/// \brief A reserved spawn column in world millimetres plus the team that holds it; also the shape
///   of selectSpawn's return value (team_id meaningless there).
struct SpawnPoint { double x_mm = 0.0; double y_mm = 0.0; std::uint8_t team_id = 0; };

/// \brief Ring-walk step of selectSpawn's relocation (1 m).
inline constexpr double k_reservation_search_step_mm = 1000.0;

/// \brief Whether `team_id` and `other_team` share a side for the reservation rule: equal teams,
///   or either being 0 (a teamless mode keeps EVERY player apart).
[[nodiscard]] constexpr bool sameSide(std::uint8_t team_id, std::uint8_t other_team);

/// \brief True when a reservation on the same side (sameSide) lies strictly closer than
///   `min_separation_mm` (plan-view Euclidean) to (x, y).
/// \detail `min_separation_mm <= 0` never blocks; an empty span never blocks; reservations on the
///   other side are ignored entirely.
[[nodiscard]] bool reservationBlocks(std::uint8_t team_id, double x_mm, double y_mm,
                                     std::span<SpawnPoint const> reservations,
                                     double min_separation_mm);

/// \brief Where `team_id` actually spawns: the request clamped to the map extent, held to a zone
///   the team may use (kept when already inside one, else pulled to the nearest matching zone's
///   anchor), then relocated only if reservationBlocks it.
/// \detail Relocation is the deterministic outward walk of concentric square rings
///   (k_reservation_search_step_mm apart, fixed (dy, dx) row-major order, no RNG) around the
///   candidate, returning the FIRST point that is legal (inside the same zone footprint, or the
///   map extent when no zone applied) and not blocked. When no visited point is unblocked it
///   returns the legal visited point (candidate included) FARTHEST from the nearest same-side
///   reservation. Same inputs, same answer, bit for bit. Live bodies play no part any more: the
///   spawn orb (PlayerState::spawn_hold_remaining_ns) is what protects a fresh spawn.
/// \pre `reservations` has no default; pass an explicit empty span for "nobody else".
[[nodiscard]] SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id,
                                     double requested_x_mm, double requested_y_mm,
                                     std::span<SpawnPoint const> reservations,
                                     double min_separation_mm);

/// \brief The picker's refusal rule, the client half of selectSpawn: false when the point lies
///   outside every zone this team may use (when the map declares any), or when reservationBlocks
///   it. A point this accepts is returned unchanged by selectSpawn up to the extent clamp.
[[nodiscard]] bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id, double x_mm,
                                    double y_mm, std::span<SpawnPoint const> reservations,
                                    double min_separation_mm);

/// \brief Why spawnPickAllowed refused, for the on-screen prompt.
enum class SpawnPickRefusal : std::uint8_t { k_none, k_outside_zone, k_reserved_nearby };
/// \brief The refusal reason for (x, y): zone first (a point outside the zone is refused even if
///   also reserved), then reservation, else k_none. spawnPickAllowed == (this == k_none).
[[nodiscard]] SpawnPickRefusal spawnPickRefusal(GameMap const& map, std::uint8_t team_id,
                                                double x_mm, double y_mm,
                                                std::span<SpawnPoint const> reservations,
                                                double min_separation_mm);

// server/game_host.hpp
/// \brief The session's reservation distance (GameConfig::spawn_reservation_distance_m, metres),
///   captured once at host start like setRespawnDelay and announced in k_session_info.
void setSpawnReservationDistance(double metres);
/// \brief Server-authoritative (re)spawn or reservation of the host's own ego: places
///   `spawn`'s column through selectSpawn against every OTHER player's reservation, records the
///   result as the ego's reservation (with `direction`), and -- unless `reserve_only` -- resets the
///   ego's body to the (possibly relocated) spawn state.
/// \detail `spawn` must come from the host's own spawn factory (the hold is already set); a
///   relocated point is rebuilt through that factory. Reservation and last-spawn-request are
///   remembered even while the ego is a spectator (a later promotion replays them).
void respawnLocal(PlayerState spawn, Vec3d const& direction, bool reserve_only);
/// \brief Every known reservation (host ego + joiners that ever sent a spawn request), the
///   k_spawn_markers payload. Entries carry the holder's current team.
std::vector<SpawnMarkerEntryData> spawnMarkers() const;

// app/session.hpp
/// \brief A fresh body for `loadout` at column (spawn_x, spawn_y) mm: feet
///   k_spawn_height_above_ground_mm above the highest surface, full energy/armor, largest weapon
///   equipped, `spawn_hold_remaining_ns = spawn_hold`.
/// \pre `spawn_hold >= 0 ns`; a negative value is a programming error (assert).
PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y,
                           Loadout const& loadout, NanosecondI64 spawn_hold);

/// \brief GameConfig::respawn_delay_s as the hold every spawn factory stamps: llround(s * 1e9) ns,
///   0 for a non-positive delay.
[[nodiscard]] NanosecondI64 spawnHoldFromDelay(double respawn_delay_s);

struct RespawnRequest {
    std::uint64_t request_id = 0;
    PlayerState initial_state;       // hold already stamped
    Slice slice;                     // origin = spawn point, direction = facing (unit, horizontal)
    bool reserve_only = false;       // M-while-alive re-pick: update the reservation, keep the body
};
struct SpawnMarkerTag {              // one k_spawn_markers row, the local agent INCLUDED
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    Vec3d origin;
    Vec3d direction{1.0, 0.0, 0.0};
    SuitType suit = SuitType::k_light;
};
struct SessionInfo { bool unclamped; double respawn_delay_s; double spawn_reservation_distance_m = 5.0; std::string map_name; };

// app/sim_input_gate.hpp
/// \brief The sim receives input only while the app is PLAYING and no modal (config menu, chat
///   input, loadout screen) owns the keyboard/mouse. A spawn hold is not a gate: the held body
///   ignores commands in the sim itself (physics_world.hpp heldInput), and the slot keys must reach it.
[[nodiscard]] constexpr bool simInputLive(AppMode app_mode, bool config_menu_open,
                                          bool chat_input_open, bool loadout_screen_open);

// ui/spawn_marker.hpp
/// \brief Drag threshold below which a mouse-up counts as a plain click (6 px).
inline constexpr float k_spawn_drag_threshold_px = 6.0f;
/// \brief The unit horizontal direction from `point` toward the map centre (world origin);
///   {1, 0, 0} when `point` is within 1 mm of the origin.
[[nodiscard]] Vec3d directionTowardMapCentre(Vec3d const& point);
/// \brief The spawn facing for a press at `anchor_mm` released at `release_mm` after the cursor
///   moved `moved_px` pixels from the press: the unit horizontal anchor→release direction when
///   `moved_px >= k_spawn_drag_threshold_px` and the two points are at least 1 mm apart in plan
///   view, else directionTowardMapCentre(anchor_mm).
/// \detail z is ignored and returned as 0. `release_mm` absent (a pick past the map edge that the
///   backend could not resolve) means the centre default.
[[nodiscard]] Vec3d spawnDirectionFromDrag(Vec3d const& anchor_mm,
                                           std::optional<Vec3d> const& release_mm,
                                           float moved_px);

// ui/join_prompt.hpp
/// \brief The map/spawn screen prompt: the refusal (outranks the step) or the funnel's own step.
///   k_outside_zone -> "OUTSIDE YOUR TEAM'S ZONE" (text unchanged), k_reserved_nearby ->
///   "TOO CLOSE TO A TEAMMATE'S SPAWN" with k_spawn_reserved_refusal_text as the hint.
[[nodiscard]] constexpr JoinPrompt spawnPickPromptFor(JoinStage stage, bool has_teams,
                                                      SpawnPickRefusal refusal);

// render/renderer_api.hpp
struct SpawnMarker {
    Vec3d origin; Vec3d direction; RenderColor fill; RenderColor ring; std::string name;
    double exclusion_radius_mm = 0.0;  // > 0: draw the reservation ring on the map screen
};
// FrameScene: `spawn_preview`, `spawn_preview_point`, `spawn_preview_heading` removed;
// `have_live_pick`/`live_pick_point` keep their meaning (the drag anchor while the button is down).
```

## Acceptance criteria

- `AppMode::k_birds_eye_select_direction`, `respawn_fire_at_ns`, `spawn_preview_*`, `ui::respawnFireNs`, `SpawnMarkerRequest`, `spawn_marker_buffer`, `MessageType::k_spawn_marker`, `encodeSpawnMarker/decodeSpawnMarker`, `SpawnMarkerData::spawning_now`, `SpawnMarker::spawning/ghost_feet_mm/suit_type`, `k_min_body_overlap_mm`, `minEnemyClearanceMm`, `occupiedSpawnPoints` no longer exist in the tree.
- On the map screen, mouse-down inside an allowed point + mouse-up without drag spawns facing the map centre; mouse-down + drag + mouse-up spawns facing anchor→release; a refused mouse-down places nothing and the prompt states the reason (zone or reservation).
- Confirm publishes a `RespawnRequest` immediately; the app returns to `k_playing` in the previous `view_mode` (side/third/first) on both backends; no camera other than the ordinary view is used during the hold.
- `PlayerState::spawn_hold_remaining_ns` rides the snapshot (`k_snapshot_format_version == 15`), is stamped from `respawn_delay_s` on every spawn path (local rebuild, listen host ego, joiner request, duel promotion, `spawnBots`, tutorial = 0), and reaches 0 after exactly `ceil(delay / 10 ms)` ticks.
- While held: `applyDamage`/`applyArmorDamage` remove nothing; position and velocity are unchanged after `stepWorld` even with an explosion or a projectile hit that tick; no projectile is fired, no melee/throw starts, no jet/jump/dash; `desired_slot` still switches the slot; K (suicide) still kills.
- `selectSpawn` relocates only against same-side reservations closer than the configured distance; enemy reservations and live bodies never move a pick; the host records the relocated point as the reservation and broadcasts it; a `reserve_only` request updates the reservation and leaves the body untouched.
- `SessionInfoData` carries `spawn_reservation_distance_m`; a joiner refuses with the announced value, never its own config.
- Both backends draw the shell + translucent capsule around every held agent (ego and peers) in play, and the reservation ring around same-side markers on the map screen.
- The countdown text reads the authoritative hold; "Spawning…" while the body is still in flight.
- `bazel test //...` green; `scripts/dependency-graph.sh --check` unchanged.
- KEYS.md funnel paragraph: "then a spawn point (press to place, drag to face, release to spawn; a plain click faces the map centre)".

## Test contract

Tests come from the headers + this contract only. Do not test: the 6 px threshold value, the 1 m ring step, the 5 m default, the shell radius/alpha, ImGui/draw output, exact relocation coordinates beyond "deterministic and legal", the wire byte layout.

- `heldInput` (physics_world_test): input with every field set → result has `desired_slot`, `timestamp`, `aim_target`, `view_yaw`, `view_pitch` equal, every bool false, `thrust_z == 0`. Default input → default input (idempotent).
- `step` / `stepWorld` held body (physics_world_test + replay_test):
  - hold = 30 ms, jet+forward+fire held every tick: after 3 ticks position and velocity equal the spawn's, `projectiles_spawned == 0`, `jetting == false`, hold == 0; tick 4 moves/fires normally.
  - hold = 10 ms and `desired_slot` pointing at a non-empty slot: slot switches on that tick.
  - boundary: hold = 5 ms (not a tick multiple) → held for 1 tick, 0 afterwards; hold = 0 → identical result to a state without the field (a fixture from before this plan).
  - explosion adjacent to a held body with `applyExplosionForce` in the same `stepWorld`: body position unchanged, armor/shield unchanged, no `DamageEvent` for it; the same explosion with hold = 0 damages and displaces (the existing explosion tests are the reference).
  - determinism: `replay_test`'s signature covers a world with one held agent (add the field to the fixture); a `PlayerState` round-trip through `serialization` preserves the hold; decode of a negative hold throws.
- `applyDamage` / `applyArmorDamage`: hold > 0, damage 100 → returns 0, shield/armor/`last_damage` untouched; hold = 0 → previous behaviour (existing tests).
- `sameSide`: (1,1) true; (1,2) false; (0,x) and (x,0) true.
- `reservationBlocks`: empty span → false; same team at `min - 1` mm → true; same team at exactly `min` → false (strict); other team at 0 mm → false; team 0 vs team 2 at `min/2` → true; `min = 0` → false always.
- `selectSpawn` (rewrite spawn_select_test): keep every zone/extent test with an empty span; "teammate reservation inside the zone relocates to a legal unblocked point at least `min` away, deterministic across two calls"; "enemy reservation at the same point leaves the pick unchanged"; "zone smaller than `min` with a teammate reservation → farthest legal point, still inside the zone"; "no zones + reservation → relocated point inside the map extent".
- `spawnPickAllowed` / `spawnPickRefusal`: outside zone AND reserved → `k_outside_zone`; inside zone and reserved → `k_reserved_nearby`; inside and free → `k_none`; agreement `spawnPickAllowed == (refusal == k_none)`; a point `spawnPickAllowed` accepts is returned unchanged by `selectSpawn` (up to the clamp) with the same span.
- `GameHost` (net_session_test / a host test): a joiner's `k_spawn_request` with a direction → `spawnMarkers()` contains its entry with the (relocated) point, direction and team; `reserve_only = true` → marker updated, agent count and body unchanged; a second joiner on the same team requesting within `min` of the first → its marker is at least `min` away; on the other team → unchanged; `spawnPromoted` replays with the hold stamped by the factory; `k_session_info` decodes `spawn_reservation_distance_m` as set.
- `makeSpawnState`: hold argument lands in the field; `spawnHoldFromDelay(0)` and negative → 0 ns; `spawnHoldFromDelay(1.0)` → 1 000 000 000 ns; `spawnHoldFromDelay(0.0049)` → 4 900 000 ns (no tick rounding here — that is step's floor).
- `spawnBots`: every bot carries the hold passed in (add a `NanosecondI64 spawn_hold` parameter; `makeWorld` passes `spawnHoldFromDelay(config.respawn_delay_s)`).
- `simInputLive`: the four-argument form; playing + no modals → true; each modal → false; every non-playing `AppMode` → false.
- `directionTowardMapCentre`: (5000, 0) → (−1, 0, 0); (0, −3000) → (0, 1, 0); (0.5, 0) → (1, 0, 0) (within 1 mm); result unit length.
- `spawnDirectionFromDrag`: moved 0 px → centre default; moved 5.9 px → centre default; moved 6 px with release 1 m east → (1, 0, 0); moved 50 px with release == anchor (< 1 mm) → centre default; `nullopt` release → centre default; z of result 0.
- `spawnPickPromptFor`: `k_none` → `joinPromptFor(stage, has_teams)`; each refusal → its title, `step == 3`, `is_prompt == true`.
- Messages (messages_test): `SpawnRequestData` round-trip with direction and `reserve_only`; `SpawnMarkerEntryData` round-trip with team; `SessionInfoData` round-trip with the distance; decoding a datagram tagged 17 is rejected like any unknown type.
- Smoke (net_session_test): host + one joiner, `respawn_delay_s = 0.5`, joiner picks a team, loadout, sends a spawn request with a direction; within the next tick the joiner's snapshot shows a body with hold > 0 at the requested column; a mortar fired at it by the host's ego during the hold changes nothing; after 50 ticks the hold is 0 and the same shot damages; the joiner's marker is in the host's broadcast with the joiner's team.

## Playtest steps

Settings: `render_mode = 3d`, `view_mode = first`, `respawn_delay_s = 3`, `spawn_reservation_distance_m = 5`, map `testbed`, mode `tdm`, `bots = 2`. Run `./play --host` and a second instance `./play --connect 127.0.0.1` (same team as the host).

1. Die (K). On the map screen press and release without moving: you appear at that point within a frame, in FIRST person, facing the map centre, inside the shell; "Spawning in 3.0 s" counts down; mouse look works; LMB fires nothing; 1–9 switch the weapon in hand (HUD shows it); after 3 s the shell pops, you drop the 10 m to the ground and can fire. Wrong: a third-person preview camera, the map staying on screen, the view switching to third person, movement during the hold. Over-corrected: mouse look frozen or slot keys dead.
2. Die again, press, drag 100 px to the right, release: you face the drag direction. Drag 3 px: you face the map centre.
3. Second client (same team): open its map screen while the first is held; the first's marker shows a 5 m ring. Click inside the ring: refused, prompt "TOO CLOSE TO A TEAMMATE'S SPAWN"; click just outside: accepted. Switch the second client to the other team (F2): the ring disappears and a click on the first's point is accepted.
4. During the hold have the host stand at the spawn and hit the held body with the mortar and the chaingun: no damage, no knockback, no hit marker on the host; K during the hold kills you and reopens the map screen.
5. M while alive, pick a new point, release: no death, no countdown; the map screen of the other client shows the new ring position.
6. `render_mode = 2d`: repeat 1 — the countdown and a translucent circle around your capsule are visible on the slice view; you stay in the 2D view (no map screen) during the hold.
7. Bots: with `bots = 2`, at match start both bots sit in shells for 3 s and then move.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green.

1. `physics:types` + `sync`: add `spawn_hold_remaining_ns`, serialize it, bump the format version, round-trip test. (Parallel-safe with anything not touching state.hpp.)
2. `physics:sim`: `heldInput`, the held path in `step()`, the damage gates; tests from the contract; replay fixture updated.
3. `server/spawn_select`: new `SpawnPoint` semantics, `sameSide`, `reservationBlocks`, `selectSpawn`/`spawnPickAllowed` signatures + `spawnPickRefusal`; delete the body constants; rewrite spawn_select_test. Callers (`game_host.cpp`, `session.cpp` `spawnBots`, `main.cpp`) updated in the same commit with empty spans and a 0 distance so the tree builds (behaviour finished in 5–7).
4. `net/messages`: `SpawnRequestData` direction + `reserve_only`, `SpawnMarkerData`/`EntryData`, `SessionInfoData`, drop 17 and its codec; messages_test.
5. `config`: `spawn_reservation_distance_m` field + descriptor + `default.server.cfg` line; `default_config_files_test` expectation.
6. `server/game_host`: reservation table from requests, `reserve_only`, `setSpawnReservationDistance`, `respawnLocal(spawn, direction, reserve_only)`, session-info announce; delete the `k_spawn_marker` handler/`setLocalSpawnMarker`; host tests + smoke.
7. `app/session`: `makeSpawnState` hold param, `spawnHoldFromDelay`, factories stamp the hold, `spawnBots` hold param, `RespawnRequest`/`SpawnMarkerTag`/`SessionInfo` changes, drop `SpawnMarkerRequest` + buffer, publish the own marker too; session_test, tutorial_director caller (hold 0).
8. `ui`: `spawnDirectionFromDrag`, `directionTowardMapCentre`, prompt refusal enum; delete `respawnFireNs`; tests.
9. `app/sim_input_gate`: drop the parameter; test.
10. `render:api` + backends: remove `spawn_preview*`, re-key the shell on the hold for ego + agents (3D), add the 2D circle, exclusion rings on both map screens.
11. `app/main.cpp`: drag pick, confirm-now, countdown from snapshot, marker/exclusion wiring, delete the preview/timer state and `k_birds_eye_select_direction`.
12. Docs handled by the orchestrator: KEYS.md sentence, STATUS/ISSUES moves listed under "Current state".

Steps 1–2 and 3–5 can run in parallel; 6 needs 3–5; 7 needs 1, 3, 4, 6; 10–11 need everything before them. Do not run this plan in parallel with another plan touching `app/main.cpp` or `render/renderer3d_impl.cpp`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`app` → `server:spawn_select` already exists; `ui` gains no dep; `physics` gains none).
- [x] Simulation invariants hold: the hold is fixed-point sim state advanced only in `step()`; damage gate is pure; no wall clock (the client's timer was the wall-clock part and is deleted).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: the 3D map camera's orthographic scale helper for the exclusion ring was not read (`render/view_cameras.hpp` `orthoHalfHeightMmToFit` exists; the coder derives px/mm from it); the 2D bird's-eye inverse in `renderer.cpp` was not read.
