#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// The shared library behind both scene_viewer (pixels) and scene_trace (a plain-text state trace):
// builds a GameMap + WorldState from a SceneScript, steps it through the real stepWorld one tick at
// a time, and formats what happened as text. Never links a render backend, SDL or net.
// scene_viewer.cpp keeps the rendering/camera/screenshot code; everything about WHAT the world
// contains and HOW it steps lives here so scene_trace (no GPU, sandbox-runnable) can share it.
namespace unbound::tools {

/// \brief How far from an agent's eye the synthesized aim_target sits on the scripted look ray when
///   no `k_aim_at` action applies.
inline constexpr double k_aim_distance_mm = 10'000.0;

/// \brief The loadout the EGO (`script.agents[0]`) spawns with: `defaultLoadout(script.suit)` for
///   `--loadout default` (0), or the matching SAVED loadout off `config` (its own suit field,
///   `--suit` is then advisory only) for `--loadout 1..9`. `config` is the one `GameConfig` the
///   caller resolved (`loadGameConfigFromDomains` off the runtime `configs/` directory, or a
///   scratch one via `UNBOUND_CONFIG_DIR`) exactly when `--loadout 1..9` is given, including its
///   first-run player-uid mint.
/// \detail `script.weapons`, when given, replaces the weapons array afterward (already validated
///   against the suit by `parseSceneArgs`); `script.arm_item` then replaces `arm_item` the same
///   way, and `sanitizeLoadout` repairs the result -- so `--arm-item weapon` alone (no explicit
///   railgun/pistol/... token in the sixth `--weapons` slot, or no `--weapons` at all) still
///   spawns with the railgun in the arm slot, and `--arm-item grenade|protector|marker|grapple`
///   clears any weapon `--loadout`'s own saved config had left there. `script.grenade`, when given
///   (the top-level `--grenade <chassis>:<payload>`), then replaces the loadout's arm throwable the
///   same way; `nullopt` (the default) keeps the loadout's own throwable (its arm weapon when that
///   is a throwable, `weapon::k_default_arm_throw` otherwise), so a saved config's own custom
///   grenade choice for `--loadout 1..9` is preserved. `script.agents[0].grenade` is NOT consulted
///   here (the ego's own per-scene grenade lives in `script.grenade`, not in `agents[0]`, unlike a
///   scripted non-ego agent's, which always comes from its own `grenade=` key).
[[nodiscard]] Loadout resolveLoadout(SceneScript const& script, GameConfig const& config);

/// \brief `state` with `position.z` reset to the surface it would land and rest on: `state`'s own
///   xy footprint (`suit::describe(state.spawn.suit_type).radius`), queried from
///   `state.live.body.position.z` (the height to fall from -- comfortably above any realistic map
///   geometry when `state` was just built by `makeSpawnState`).
/// \detail `AgentLive::body.position` is the capsule's FEET (its lowest point), so no suit-height
///   offset is added on top -- resting means the feet sit exactly at the bearing face's height,
///   same as `stepAgent`'s own ground clamp. The surface itself is found by
///   `classifyVolumeContact` -- the ACTUAL ground-contact code `stepAgent` resolves against --
///   which is volume-aware over every terrain layer, structure and region exactly like a real
///   fall from height would resolve; `classifyVolumeContact` documents `ground` as absent only for
///   an unbounded solid column (nothing to stand on at all), so this falls back to
///   `spawnSurfaceHeight` (layer-0 terrain, climbed to the top of its solid run when buried, or a
///   higher structure top) for that
///   vanishingly-unlikely case, and never fails to place `state` somewhere.
/// \todo ISSUE 26-09-03-17 Scene viewer: spawn slot, spawn placement, team-0 ego
[[nodiscard]] PlayerState spawnOnSurface(GameMap const& map, PlayerState state);

/// \brief The `PlayerControls::aim_target` a scripted agent aims at when no `k_aim_at` action
///   names a live target: the point `k_aim_distance_mm` out from `eyePoint(agent)` along the ray
///   `view_yaw`/`view_pitch` describe (`aimDirFromYawPitch` of the decoded angles), rounded to
///   whole mm per axis.
/// \detail Mirrors the game's own {ego, screen pick} aim pair, with the screen pick replaced by
///   the script's look state.
[[nodiscard]] Vec3Point<ExactLength> aimTargetFor(PlayerState const& agent, std::uint16_t view_yaw,
                                                  std::int16_t view_pitch);

/// \brief `agent`'s capsule centre: `position` plus half the suit's own height along +z -- the
///   same point `resolveProjectileCollisions`/`grapple_step.cpp`'s tether resolve as an agent's
///   collidable/grabbable centre.
[[nodiscard]] Vec3Point<ExactLength> agentCapsuleCentre(PlayerState const& agent);

/// \brief What a scene starts from: the (possibly `--box`-extended) map and the tick-0 world.
struct SceneSetup {
    GameMap map;
    WorldState world;
};

/// \brief Builds the scene's map copy and initial world from `script`.
/// \detail One `PlayerState` per `script.agents` entry (index `i` gets `agent_id == i`, `team_id
///   == team`, `view_yaw` from `yaw_deg`, `view_pitch` from `pitch_deg`, the loadout from
///   `loadout_index`/`weapons`/`arm_item` through `resolveLoadout` for `i == 0` or the analogous
///   per-agent resolution (also consulting `grenade`, then `sanitizeLoadout`) for `i >= 1`), placed
///   at `(x_mm, y_mm)` via `makeSpawnState` (a flying start, `k_spawn_height_above_ground_mm` above
///   the ground) then, unless `z_mm` is given (an exact override) or this is `script.agents[0]`
///   under `script.spawn == SceneSpawn::k_air` (which keeps the flying start), reset to the surface
///   via `spawnOnSurface`. `world.rules.constraint = freeHeading()`. Then the top-level seeding:
///   `--flags` forces `agents[0].arm_item = k_flag`/`arm.items_ready = 1` and appends a team-2 home
///   flag 4m ahead/2.5m right of the ego plus a second team-2 flag it carries; `--flag-dropped`
///   (with `--flags`) additionally appends a team-1 `k_dropped` flag 6m ahead/2.5m left,
///   `return_remaining_ns` 42s; `--flag-ahead <mm>` appends a team-2 `k_home` flag on a stand that
///   many mm (rounded to whole mm) along +x from the ego's spawn, at its height, the ego not
///   carrying it; `--box` appends one 2m-cube `StructurePrimitive` to (a copy of) `map.structures`,
///   ahead of the ego along its own +x/view_yaw-0 facing, styled per `script.box_style`, and
///   `--pole` one upright `k_frustum` cylinder (`script.pole`'s radius, from the ego's spawn height
///   up to its height) centred its distance ahead the same way, in the map's own structure style
///   -- hence this function returns the map too. Finally, one carried flag per agent whose
///   `flag_team != 0`: `arm_item` becomes `k_flag` (a release restores
///   `armItemForWeapon(arm_weapon)`), `arm.items_ready = 1`, and a `FlagState{k_carried, holder =
///   agent_id, position = stand = the agent's own spawn position}` is appended to `world.flags`.
///   Last, one `RubberPatch{center = the point rounded to whole mm, source_weapon =
///   k_grenade_impact_rubber, spawn_tick = world.tick}` per `script.rubber_patches` entry, in
///   order, is appended to `world.rubber_patches`.
/// \pre `script.agents` is non-empty (`parseSceneArgs` guarantees it).
[[nodiscard]] SceneSetup buildSceneSetup(SceneScript const& script, GameMap const& base_map,
                                         GameConfig const& config);

/// \brief The `WorldInput` for `tick`: `world.agents.size()` entries, entry `k` for the agent at
///   index `k` of `world.agents` (looked up by `agent_id` into `script.agents`; an agent id with
///   no spec -- never the case for a scene built by `buildSceneSetup` -- gets a default input).
/// \detail Each entry is `inputForTick(script, id, tick)` with `controls.aim_target` set to the
///   `k_aim_at` target's capsule centre (`agentCapsuleCentre`) and `view_yaw`/`view_pitch` set to
///   face it (from `eyePoint(agent)`, the acting agent as it is in `world`) when
///   `aimAtTargetForTick` names a LIVE agent (present in `world.agents`); otherwise `aim_target =
///   aimTargetFor(agent, view_yaw, view_pitch)` (the look-ray rule, `view_yaw`/`view_pitch` being
///   whatever `inputForTick` itself already resolved from a scripted `look`). The facing
///   convention, with `(dx, dy, dz)` the target point minus `eyePoint(agent)` (mm, as doubles):
///   `view_yaw = yawToQuantum(atan2(dy, dx))`, `view_pitch = pitchToQuantum(atan2(dz, hypot(dx,
///   dy)))` -- `common/angle.hpp`'s own quantization, the same pair
///   `aimDirFromViewAngles`/`aimBasis` decode on the other end. With `script.laser`, the ego's
///   entry (agent id 0) also holds `controls.laser_held` on every tick its current slot is not
///   carried by the large carrier
///   (`largeCarrierCurrent`), as the game's V key does (there the laser is always on and V would
///   flip the dumb-fire latch instead), so its laser shows after the warm-up.
/// \pre `world.agents` non-empty.
[[nodiscard]] WorldInput sceneInputsForTick(SceneScript const& script, WorldState const& world,
                                            std::int64_t tick);

/// \brief The free camera's pose for `world` (the state being rendered).
/// \detail For `script.camera != SceneCamera::k_free` returns nullopt. Otherwise the eye and
///   target are `script.camera_at`/`script.look_at`, for `SceneCameraFrame::k_body` mapped through
///   render::bodyFramePoint with the feet position (mm) and current view yaw
///   (`yawFromQuantum(live.look.view_yaw)`) of the agent whose `agent_id` is `script.camera_agent`
///   in `world.agents`, for `k_world` taken as world mm (`camera_agent` ignored), then
///   render::lookAtCameraPose. Returns nullopt when that agent is absent from `world` (k_body only)
///   or the two mapped points are less than 1 mm apart. Pure.
/// \pre `script` came from parseSceneArgs (so k_free has both points).
[[nodiscard]] std::optional<CameraPose> sceneFreeCameraPose(SceneScript const& script,
                                                            WorldState const& world);

/// \brief One stepped tick's result: the world `stepWorld` produced plus the events it emitted.
struct SceneTick {
    WorldState world;
    WorldStepEvents events;
};

/// \brief One stepped tick: `stepWorld(world, sceneInputsForTick(script, world, tick), map)` plus
///   its events.
[[nodiscard]] SceneTick stepScene(SceneScript const& script, WorldState const& world,
                                  GameMap const& map, std::int64_t tick);

/// \brief Appends the trace records for one stepped tick to `*out` (the format below): `tick <ns>`
///   first, then one `agent` line per `world.agents` entry (in `world.agents` order -- a
///   pruned/dead agent simply stops appearing; fields: id, team, x, y, z, vx, vy, vz, armor,
///   shield, energy, current slot, weapon token, arm items ready, arm item token, then
///   `body.skiing`, `ski_locked`, then the agent's `events.presentation` sample's (a default sample
///   when it has none) `ski_lock_assisting`, `ski_preparing` as 0/1 and `ski_axis` x, y, z in
///   thousandths, rounded), one `projectile` line per `world.projectiles` entry, one
///   `deployable` line per `world.deployables` entry, one `flag` line per `world.flags` entry, then
///   the tick's events in the order damage, deaths, fires, explosions, despawns, melee,
///   deployable_damage, deployable_destroyed, flag. Every line ends with `'\n'`; every field is a
///   plain integer (mm, mm/s, ns) or a lowercase token
///   (`weapon::name`/`armItemToken`/`weapon::name`), so the whole trace is `grep`/`awk`-parseable.
/// \detail Pure; `*out` is only ever appended to, never cleared.
/// \pre `out` non-null.
void appendTrace(std::string* out, WorldState const& world, WorldStepEvents const& events);

/// \brief Runs the scene from tick 0 to `last_tick` inclusive twice, each from a fresh
///   `buildSceneSetup`, and returns the first tick whose `worldSignature`
///   (`src/unbound/testing/net_test_util.hpp`) differs between the two runs, or `nullopt` when
///   both runs agree on every tick.
/// \pre `last_tick >= 0`.
[[nodiscard]] std::optional<std::int64_t> firstDivergingTick(SceneScript const& script,
                                                             GameMap const& base_map,
                                                             GameConfig const& config,
                                                             std::int64_t last_tick);

/// \brief The first index `i` (read as a tick number: `a`/`b` are one `worldSignature` per tick,
///   tick 0 first) at which `a[i] != b[i]`, or `nullopt` when the two are equal (same size, every
///   element equal) -- the comparison `firstDivergingTick` runs per tick, exposed on its own so a
///   test can drive it directly against two hand-built signature sequences.
/// \detail A size mismatch counts as diverging at the shorter sequence's own length (the tick past
///   its last entry). Pure.
[[nodiscard]] std::optional<std::int64_t> firstDivergingSignature(
    std::vector<std::vector<std::int64_t>> const& a,
    std::vector<std::vector<std::int64_t>> const& b);

/// \brief The shot times of `script` that fall in `tick`: every `m` in `script.shots_ms` with
///   `m / 10 == tick` (integer division, `m >= 0`), ascending. A shot `m` renders after the sim has
///   stepped `tick`, with render time `m` ms (the snapshot time stays the tick's; the poses are
///   drawn `m mod 10` ms into the tick, `pose_frac = (m mod 10) / 10`), to `<m>.png`.
///   Pure.
[[nodiscard]] std::vector<std::int64_t> sceneShotsInTick(SceneScript const& script,
                                                         std::int64_t tick);

/// \brief `max(script.until_ms, the last shots_ms entry, max over actions of at_ms +
///   duration_ms) / 10` -- the last tick index `scene_viewer`/`scene_trace` simulate when no
///   `--at` is given, `0` when everything is empty.
/// \detail Pure.
[[nodiscard]] std::int64_t lastSceneTick(SceneScript const& script);

}  // namespace unbound::tools
