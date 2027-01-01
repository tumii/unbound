/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_viewer/scene_aim_lead.hpp"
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
///   no `k_aim_at` action applies. Rounds converge on this point and cross the look ray there, so
///   in a scene picture taken past 10 m a right-hand gun's rounds sit a fixed angle left of the
///   frame centre (and above it, for a muzzle below the eye); `fireLaunchBasis` states the rule.
inline constexpr double k_aim_distance_mm = 10'000.0;

/// \brief The directory scene tools read config from: `UNBOUND_CONFIG_DIR` when set and non-empty,
///   else the runtime `configs/`.
[[nodiscard]] std::string sceneConfigDir();

/// \brief The config a scene runs with; never writes a file and never mints a player uid.
/// \pre `installLoadoutChoices()` ran.
/// \detail Reads the `default` set of `sceneConfigDir()` via `loadGameConfigNamedSet`, so
///   `active.cfg` and personal sets are ignored; a missing domain file falls to schema defaults.
///   When some agent has `loadout_index != 0` that whole set is the result. Otherwise the result
///   is `GameConfig{}` with only the set's colour keys (every `color_` key: `color_scheme` and
///   each override colour and percent) copied over.
[[nodiscard]] GameConfig loadSceneConfig(SceneScript const& script);

/// \brief The palette a scene draws with: `buildColorPalette(shell::colorSettingsFromConfig(
///   config), viewer)`, the viewer being the ego (`world.agents.front()`'s agent id and team), or
///   `ColorViewer{nullopt, k_spectator_team}` for a world without agents.
/// \detail So a scene's rounds, agents and team marks resolve as the ego sees them under the
///   config's colour scheme and overrides; with default colour settings every colour equals the
///   spectator palette's.
[[nodiscard]] ColorPalette scenePalette(GameConfig const& config, WorldState const& world);

/// \brief The loadout agent 0 spawns with: `script.agents[0]` read like any other agent's spec.
/// \detail The base is `defaultLoadout(suit)` for `loadout_index` 0, else the saved loadout of
///   `config` (its own suit field wins over `suit`). `weapons`, then `arm_item`, then `grenade`
///   replace the base loadout, then `sanitizeLoadout`. `arm_item` nullopt keeps the base
///   loadout's own arm item (`armItem` of it before `weapons`). `grenade` nullopt keeps the base
///   loadout's own throwable (its arm weapon when that is a throwable,
///   `weapon::k_default_arm_throw` otherwise). The top-level `SceneScript::weapons`, `arm_item` and
///   `grenade` are not read.
/// \pre `script.agents` is non-empty.
[[nodiscard]] Loadout resolveLoadout(SceneScript const& script, GameConfig const& config);

/// \brief `state` with its feet on the highest surface over its xy, structures included
///   (`spawnSurfaceHeight`), rounded to whole mm. Never fails to place `state`.
/// \detail A spot under a roof lands on the roof; an exact z is `--spawn-xy x,y,z` or `--agent z=`.
[[nodiscard]] PlayerState spawnOnSurface(GameMap const& map, PlayerState state);

/// \brief The `PlayerControls::aim_target` a scripted agent aims at when no `k_aim_at` action
///   names a live target: the point `k_aim_distance_mm` out from `eyePoint(agent)` along the ray
///   `view_yaw`/`view_pitch` describe (`aimDirFromYawPitch` of the decoded angles), rounded to
///   whole mm per axis.
/// \detail Mirrors the game's own {ego, screen pick} aim pair, with the screen pick replaced by
///   the script's look state.
[[nodiscard]] Vec3Point<ExactLength> aimTargetFor(PlayerState const& agent, std::uint16_t view_yaw,
                                                  std::int16_t view_pitch);

/// \brief What a scene starts from: the (possibly `--box`-extended) map and the tick-0 world.
struct SceneSetup {
    GameMap map;
    WorldState world;
};

/// \brief Builds the scene's map copy and initial world from `script`.
/// \detail One `PlayerState` per `script.agents` entry (index `i` gets `agent_id == i`, `team_id
///   == team`, `view_yaw` from `yaw_deg`, `view_pitch` from `pitch_deg`, the loadout from its spec
///   by the rule of `resolveLoadout`), placed
///   at `(x_mm, y_mm)` via `makeSpawnState` (a flying start, `k_spawn_height_above_ground_mm` above
///   the ground) then, unless `z_mm` is given (an exact override) or this is `script.agents[0]`
///   under `script.spawn == SceneSpawn::k_air` (which keeps the flying start), reset to the surface
///   via `spawnOnSurface`; `slot` applies after spawn: a slot that is empty in the agent's resolved
///   loadout keeps `defaultSpawnSlot`. `world.rules.constraint = freeHeading()`. Then the top-level
///   seeding:
///   `--flags` forces `agents[0].arm_item = k_flag`/`arm.items_ready = 1` and appends a team-2 home
///   flag 4m ahead/2.5m right of the ego plus a second team-2 flag it carries; `--flag-dropped`
///   (with `--flags`) additionally appends a team-1 `k_dropped` flag 6m ahead/2.5m left,
///   `return_remaining_ns` 42s; `--flag-ahead <mm>` appends a team-2 `k_home` flag on a stand that
///   many mm (rounded to whole mm) along +x from the ego's spawn, at its height, the ego not
///   carrying it, or with `--zone-owner <t>` the same flag as zone 0's (`spawn.team_id` 0,
///   `spawn.zone_index` 0, `live.owner_team` t); `--box` appends one 2m-cube
///   `StructurePrimitive` to (a copy of) `map.structures`, ahead of the ego along its own
///   +x/view_yaw-0 facing, styled per `script.box_style`, and `--pole` one
///   upright `k_frustum` cylinder (`script.pole`'s radius, from the ego's spawn height up to its
///   height) centred its distance ahead the same way, in the map's own structure style
///   -- hence this function returns the map too. Each `script.structures` entry is appended to the
///   map before the agents are placed, so `makeSpawnState` and `spawnOnSurface` see them, in
///   order, in the map's own `structure_style`, its `yaw_deg` converted to `yaw_rad`; `--pole` and
///   `--box`, placed from the ego's spawn, are not seen by any agent's placement and sit in the
///   map's structure list ahead of the `script.structures` entries (base structures, `--pole`,
///   `--box`, then `script.structures`). Right after its spawn
///   state is made (before the surface clamp), an agent with `armor_pct` gets `live.vitals.armor =
///   llround(full × armor_pct / 100)`, with `energy_pct` `live.vitals.energy = llround(full ×
///   energy_pct / 100)`, and with `shield_pct` `live.vitals.shield = llround(full × shield_pct /
///   100)` and `live.vitals.last_damage = world.tick`, `full` being its spawned value; without
///   them the three stay full and `last_damage` stays nullopt. Every agent is made with
///   `makeSpawnState`'s spawn hold `spawnHoldFromDelay(hold_ms / 1000)` from its `hold_ms`
///   (`hold=`), or no hold (0) without it; the ego (`agents[0]`) never has one. Finally, one
///   carried flag per agent whose `flag_team != 0`: `arm_item` becomes `k_flag` (a release restores
///   `armItemForWeapon(arm_weapon)`), `arm.items_ready = 1`, and a `FlagState{k_carried, holder =
///   agent_id, position = stand = the agent's own spawn position}` is appended to `world.flags`.
///   Last, one `RubberPatch{center = the point rounded to whole mm, source_weapon =
///   k_grenade_impact_rubber, spawn_tick = world.tick}` per `script.rubber_patches` entry, in
///   order, is appended to `world.rubber_patches`.
/// \pre `script.agents` is non-empty (`parseSceneArgs` guarantees it).
[[nodiscard]] SceneSetup buildSceneSetup(SceneScript const& script, GameMap const& base_map,
                                         GameConfig const& config);

/// \brief Pitch half-band, in angle quanta (10 degrees), inside which a held aim keeps its pitch.
///   Engineering choice.
inline constexpr std::int16_t k_scene_aim_hold_pitch_band = 1820;
/// \brief Time constant, ms, of a held aim's pitch easing toward the band. Engineering choice.
inline constexpr std::int64_t k_scene_aim_hold_level_ms = 300;

/// \brief The `WorldInput` for `tick`: `world.agents.size()` entries, entry `k` for the agent at
///   index `k` of `world.agents` (looked up by `agent_id` into `script.agents`; an agent id with
///   no spec -- never the case for a scene built by `buildSceneSetup` -- gets a default input).
/// \detail Each entry is `inputForTick(script, id, tick)` with `controls.aim_target` set to the
///   `k_aim_at` target's capsule centre (`agentCapsuleCentre`) and `view_yaw`/`view_pitch` set to
///   face it (from `eyePoint(agent)`, the acting agent as it is in `world`) when
///   `aimAtTargetForTick` names a LIVE agent (present in `world.agents`); otherwise `aim_target =
///   aimTargetFor(agent, view_yaw, view_pitch)` (the look-ray rule, `view_yaw`/`view_pitch` being
///   whatever `inputForTick` itself already resolved from a scripted `look`), unless
///   `aimPointForTick` has a value, which is consulted first: then `aim_target` is that point
///   rounded to whole mm, `view_yaw`/`view_pitch` as `inputForTick` gave them, whatever an earlier
///   `aim_at` names. The facing
///   convention, with `(dx, dy, dz)` the target point minus `eyePoint(agent)` (mm, as doubles):
///   `view_yaw = yawToQuantum(atan2(dy, dx))`, `view_pitch = pitchToQuantum(atan2(dz, hypot(dx,
///   dy)))` -- `common/angle.hpp`'s own quantization, the same pair
///   `aimDirFromViewAngles`/`aimBasis` decode on the other end. With `script.laser`, the ego's
///   entry (agent id 0) also holds `controls.laser_held` on every tick the slot it holds after
///   this tick's switch (the requested `select_slot` where one is pending, else its current slot)
///   is not a guided carrier (`guidedCarrierCurrent`), as the game's V key does (there the laser
///   follows the guided latch and V would toggle the latch instead), so a first-tick switch to a
///   guided carrier does not press the laser.
///   Before all of that, a winning `aim_lead` (`aimLeadForTick`) whose target is LIVE (found in
///   `world.agents` by `agent_id`, never by index) is resolved first: `slot` is the entry's
///   pending `select_slot` if any, else `agent.live.slots.current`; the solved aim is
///   `leadAim(agent, slot, target)`, or, when that is nullopt (melee, the arm slot, an empty slot,
///   a weapon that launches nothing), the `aim_at` facing of the target's capsule centre above;
///   the entry's `view_yaw`/`view_pitch`/`aim_target` are `laggedAim(agent, solved, lag_ms)`. When
///   `leadAim` had a value and `ballisticAimApplies(agent with slots.current = slot, slot,
///   world.rules.constraint)` holds, `controls.laser_held` is `!agent.live.look.laser_on`,
///   overriding a scripted `laser` hold and the `script.laser` rule: one press on the next tick
///   the key is up, which switches a guided agent to unguided (`AgentLook::guided` cleared) so the
///   game's ballistic aim no longer re-aims the round onto the laser mark; from then on the gate is
///   false and no more taps happen, and the latch outlives slot switches. Held aim: when the
///   winning aim action (`aimLeadForTick` or `aimAtTargetForTick` has a value) names an agent
///   absent from `world.agents` (dead and pruned, or never spawned), the entry keeps the acting
///   agent's own current view instead of the look ray of the scripted `look`: `view_yaw =
///   agent.live.look.view_yaw`; with `p0 = agent.live.look.view_pitch`, `b =
///   k_scene_aim_hold_pitch_band` and `α = 10 / (k_scene_aim_hold_level_ms + 10)`, `view_pitch =
///   p0 + llround(α (clamp(p0, -b, b) - p0))`, so a pitch with `|p0| <= b` is kept exactly and a
///   steeper one moves toward the nearer band edge by α of its excess per tick, never crossing
///   it; `aim_target = aimTargetFor(agent, view_yaw, view_pitch)`. A later scripted `look` does
///   not override a held aim, just as it never overrides a live `aim_at`. `controls.laser_held`
///   follows the `script.laser` rule only. An `aim_point` that wins is unaffected.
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

/// \brief The orbit camera's pose for `world`, or nullopt.
/// \detail Nullopt unless `script.camera` is front, back, side or top, or when no agent has id
///   `script.camera_agent`. The pivot is that agent's capsule centre and the yaw its current view
///   yaw. With `d = distance_mm`, the eye's (right, forward, up) offset from the pivot is: front
///   (0, d, 0); back (0, -d, 0); side (d, 0, 0); top (0, -d / tan(k_camera_pitch_limit_rad), d), so
///   top looks at the pivot at the pitch limit with the agent's forward up the frame, its eye `d`
///   above the pivot. The pose looks at the pivot (`lookAtCameraPose`). `distance_mm` has no upper
///   limit. Pure.
/// \pre `script` came from `parseSceneArgs`.
[[nodiscard]] std::optional<CameraPose> sceneOrbitCameraPose(SceneScript const& script,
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
///   deployable_damage, deployable_destroyed, flag, buckler_block. One line per entry of the
///   event's list, in its order, each `event <kind> <fields>`:
///   - `event damage <source_owner> <target_agent> <amount> <source>`: owner and target are agent
///     ids, `<amount>` the integer damage, `<source>` one of `projectile`, `explosion`, `melee`,
///     `environment` (the `DamageSource`); a `DamageSource::k_collision` event also prints
///     `environment`.
///   - `event death <killer> <victim>`: agent ids.
///   - `event fire <owner> <projectile_id> <weapon>`: `<weapon>` is
///   `weapon::name(weapon::projectile(weapon))` of the
///     event's weapon (the projectile's name, e.g. `bullet_light`, `disc`).
///   - `event explosion <owner> <projectile_id> <weapon> <x> <y> <z>`: `<weapon>` as for fire,
///     x/y/z the event's `position` in mm.
///   - `event despawn <owner> <projectile_id> <weapon>`: `<weapon>` as for fire.
///   - `event melee <owner>`: the swinging agent's id.
///   - `event deployable_damage <source_owner> <deployable_id> <amount>`: integer damage.
///   - `event deployable_destroyed <killer> <deployable_id>`.
///   - `event flag <kind> <agent> <flag_team> <agent_team> <zone>`: `<kind>` one of `grabbed`,
///     `dropped`, `thrown`, `returned`, `captured` (the `FlagEventKind`), teams as integers,
///     `<zone>` the event's `zone_index` (-1 for a flag without a zone).
///   - `event buckler_block <source_owner> <target_agent> <absorbed> <weapon> <x> <y> <z>
///     <dropped>`: `<weapon>` is `weapon::name(weapon)`, x/y/z are the event's `position` in mm,
///     `<dropped>` is 0 or 1.
///   Every line ends with `'\n'`; every field is a plain integer (mm, mm/s, ns) or a lowercase
///   token (`weapon::name`/`armItemToken`/the kind words above), so the whole trace is
///   `grep`/`awk`-parseable.
/// \detail Pure; `*out` is only ever appended to, never cleared.
/// \pre `out` non-null.
void appendTrace(std::string* out, WorldState const& world, WorldStepEvents const& events);

/// \brief Writes `trace` to stdout for `"-"`, else to `path`, creating parent directories. Returns
///   false, with a line on stderr naming `tag` and the path, when the file cannot be written; a
///   failed write or flush of stdout for `"-"` counts the same.
[[nodiscard]] bool writeSceneTrace(std::string const& tag, std::string const& path,
                                   std::string const& trace);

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
///   stepped `tick`, at the stepped world's own time: the snapshot time is its `world.tick` (one
///   tick past `tick`'s start, as in the game, so a switch stamped in that step is at or before
///   the render time) and the poses are drawn `m mod 10` ms into it (`pose_frac = (m mod 10) /
///   10`), to `<m>.png`.
///   Pure.
[[nodiscard]] std::vector<std::int64_t> sceneShotsInTick(SceneScript const& script,
                                                         std::int64_t tick);

/// \brief `max(script.until_ms, the last shots_ms entry, max over actions of at_ms +
///   duration_ms) / 10` -- the last tick index `scene_viewer`/`scene_trace` simulate when no
///   `--at` is given, `0` when everything is empty.
/// \detail Pure.
[[nodiscard]] std::int64_t lastSceneTick(SceneScript const& script);

}  // namespace unbound::tools
