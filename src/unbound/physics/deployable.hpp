#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/weapon/payload_type.hpp"

namespace unbound {

/// \brief What a deployable is: `k_box` (a plain destructible block, the tutorial's), `k_mine`
///   (a settled hover mine or a placed ground mine: explodes with the grenade yield), or
///   `k_protector_turret` (tracks and shoots hostile large projectiles within 10 m).
enum class DeployableKind : std::uint8_t { k_box, k_mine, k_protector_turret };

/// \brief Number of `DeployableKind` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_deployable_kind_count = 3;

/// \brief A 30cm-radius, 10cm-thick disc for a mine (engineering choice): CSV "model es 30cm
///   Radius disc".
inline constexpr MilliMeterF64 k_mine_radius_mm = 300.0 * mm;
/// \brief Half the mine disc's thickness -- see `k_mine_radius_mm`.
inline constexpr MilliMeterF64 k_mine_half_thickness_mm = 50.0 * mm;
/// \brief The protector turret's tower/hemisphere radius: CSV "50cm radius ... tower".
inline constexpr MilliMeterF64 k_protector_radius_mm = 500.0 * mm;
/// \brief The protector turret's tower height (the hemisphere on top adds another
///   `k_protector_radius_mm`, so the solid the kernel sees is a 1 m cube): CSV "50cm height
///   tower".
inline constexpr MilliMeterF64 k_protector_tower_height_mm = 500.0 * mm;

/// \brief The mine's capture radius, as a percent of the grenade blast radius (draft: "once they
///   were in 80% of its blast radius"). PLAN-mine-behaviour: arming is now purely timed
///   (`k_mine_arm_delay_ns`), so this fraction no longer gates arming itself -- it gates
///   `DeployableState::mine_alert` and the retreat-detonate rule instead (see `stepMine`).
inline constexpr int k_mine_arm_fraction_percent = 80;
/// \brief Time from creation (placement or settling) until an armed mine's timer expires -- draft
///   "arm after 3s (blink red once, beep once)". See `stepMine`.
inline constexpr NanosecondI64 k_mine_arm_delay_ns = 3'000'000'000 * ns;
/// \brief The protector's target-tracking radius (draft: "within 10m radius").
inline constexpr MilliMeterF64 k_protector_track_radius_mm = 10000.0 * mm;
/// \brief The protector's muzzle offset from its centre: outside the 1m cube's 866mm half-diagonal
///   plus the chaingun round's 60mm radius, so a round never spawns inside its own turret
///   (engineering choice).
inline constexpr MilliMeterF64 k_protector_muzzle_mm = 1100.0 * mm;

/// \brief The protector turret's maximum yaw turn rate, radians/second -- an educated choice
///   (2026-09-07 developer playtest: "add a maximum turn rate plus maximum turn acceleration to
///   the gun, ... such that it still hits all projectiles fired from the same side by one player
///   but starts to struggle when besieged from multiple directions"). Computed from the disc
///   launcher's own fire_cooldown (CSV "medium+/high-/high dps at equal rate of fire": every
///   size fires every ~0.667s): a single player at 8m (well inside `k_protector_track_radius_mm`)
///   strafing at the shared run top speed (10 m/s, suit.hpp's
///   `k_shared_run_top_speed_mm_per_second`) between two shots displaces the turret's own bearing
///   by `atan(10 * 0.667 / 8)` ~= 40 degrees, "a few tens of degrees". With
///   `k_protector_turn_accel_max` below, the turret reaches this full rate in `rate_max /
///   accel_max` = 0.5s, covering `0.5 * accel_max * 0.5^2` = 45 degrees during the ramp alone,
///   plus a further `(0.667 - 0.5) * rate_max` ~= 30 degrees cruising at the top rate for the
///   window's remainder -- comfortably ahead of the ~40 degrees a single strafing player ever
///   asks for inside one fire_cooldown window, so a lone attacker is "always tracked in time".
///   Two players 120 degrees apart, alternating, demand a full reversal (decelerate through zero,
///   then accelerate the other way) every ~0.667s; the ramp-limited turret's own ~75-degree reach
///   in that same window falls well short of the 120 degree swing, so it "starts to struggle" and
///   drops shots when besieged from multiple directions.
inline constexpr double k_protector_turn_rate_max = 4.0 * std::numbers::pi;  // 180 deg/s
/// \brief The protector turret's maximum yaw turn acceleration, radians/second^2 -- see
///   `k_protector_turn_rate_max`'s own doc for the reasoning; reaches full turn rate in 0.5s.
inline constexpr double k_protector_turn_accel_max = 8.0 * std::numbers::pi;  // 360 deg/s^2
/// \brief The half-angle (radians) of the cone `stepProtector` fires within: as soon as the lead
///   solution sits within this many radians of the turret's CURRENT aim yaw, it fires -- 2026-09-07
///   developer playtest: "let the turret fire as soon as a projectile is within a pi/4 cone".
inline constexpr double k_protector_fire_cone_rad = std::numbers::pi / 4.0;
/// \brief How many extra rounds `stepProtector` keeps firing at the last hittable point once its
///   target is destroyed or leaves range, before it goes idle -- 2026-09-07 developer playtest:
///   "keep it firing even once the projectile is destroyed for like 3 shots... so the next 1 or 2
///   projectiles can still pass through" is what this closes.
inline constexpr std::uint8_t k_protector_burst_shots_after_target_lost = 3;
/// \brief The protector's hitpoints: the medium suit's armor number (engineering choice, csvs/
///   unbound - numbers - armors.csv "armor [hitpoints] 500/1500/3500").
inline constexpr std::int32_t k_protector_hitpoints = 1500;
/// \brief The protector's shield: the medium suit's shield number (engineering choice, same CSV
///   row, "shield [hitpoints] 500/500/500").
inline constexpr std::int32_t k_protector_shield = 500;
/// \brief A mine's hitpoints: CSV "explodes on ... damage" -- any hit destroys it.
inline constexpr std::int32_t k_mine_hitpoints = 1;
/// \brief High bit of a deployable-minted projectile id (`deployableProjectileId`), keeping that
///   id space disjoint from every agent-minted `(agent_id << 32) | n` id (agent ids stay `< 2^31`
///   in practice).
inline constexpr std::uint64_t k_deployable_projectile_id_flag = 1ull << 63;

/// \brief The solid half extents each kind is created with: mine {300, 300, 50} mm (a 30 cm disc
///   10 cm thick), protector {500, 500, 500} mm (50 cm tower + 50 cm hemisphere, 1 m cube),
///   box {0, 0, 0} (the caller decides). Pure.
[[nodiscard]] constexpr Vec3<ExactLength> deployableHalfExtents(DeployableKind kind) {
    switch (kind) {
        case DeployableKind::k_mine:
            return Vec3<ExactLength>{exactLengthFromMm(300), exactLengthFromMm(300),
                                     exactLengthFromMm(50)};
        case DeployableKind::k_protector_turret:
            return Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500),
                                     exactLengthFromMm(500)};
        case DeployableKind::k_box:
            return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                                     exactLengthFromMm(0)};
    }
    return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0), exactLengthFromMm(0)};
}

/// \brief The stable id of the `counter`-th round deployable `deployable_id` fires:
///   `k_deployable_projectile_id_flag | (deployable_id << 32) | counter`, disjoint from every
///   agent-minted `(agent_id << 32) | n` id.
/// \pre `deployable_id < 2^31`.
[[nodiscard]] constexpr std::uint64_t deployableProjectileId(std::uint64_t deployable_id,
                                                             std::uint32_t counter) {
    return k_deployable_projectile_id_flag | (deployable_id << 32) | counter;
}

/// \brief One placed, static, destructible object: the element type of WorldState::deployables --
///   today's plain box (`k_box`), a mine (`k_mine`), or the protector turret
///   (`k_protector_turret`).
/// \detail Fixed-point like PlayerState: `center` is an exact-mm affine point, `half_extents`
///   exact mm (> 0 on every axis), `yaw` a quantized turn (core/angle.hpp, 65536 units per
///   circle) about world +z. `hitpoints` never regenerates; `shield` regenerates toward
///   `shield_max` on the agents' own gate/rate (physics/deployable_step.hpp). `shield_max == 0`
///   means "no shield at all" -- `shield` stays 0 and never regenerates. `team_id` follows
///   world/game_mode.hpp (0 = no team) for `k_protector_turret` and `k_box`, taking the placer's
///   team; a `k_mine` is always team 0 regardless of the placer's own team (PLAN-night5-mines-
///   neutral: a mine is team-less, so `physics_world.hpp`'s `damageLands` lets any team's shot
///   damage it and any agent's contact arm/detonate it, see `stepMine`). `owner` is the agent that
///   placed it, 0 for a world-owned one. `id` is server-minted (GameServer::addDeployable) or
///   minted from
///   `WorldState::next_deployable_id` by `stepWorld`, stable, never 0 inside a world. The fields
///   below `last_damage` are meaningful only for the kind named in their own comment; every other
///   kind leaves them at their default.
struct DeployableState {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint8_t team_id = 0;
    Vec3Point<ExactLength> center;
    Vec3<ExactLength> half_extents;
    std::uint16_t yaw = 0;
    std::int32_t hitpoints = 1;
    std::int32_t hitpoints_max = 1;
    std::int32_t shield = 0;
    std::int32_t shield_max = 0;
    std::optional<TickPoint> last_damage;
    DeployableKind kind = DeployableKind::k_box;
    /// The mine's blast payload -- k_mine only, copied from the placer's/thrower's own arm weapon
    /// at creation; one of `armThrowPayloads()` (explosive, impulse, shock), the only values the
    /// wire decoder accepts. When the mine explodes, `stepWorld` reads its push and payload from
    /// the HOVER mine row of this payload (`weapon::armThrowWeapon(k_hover, payload)`), for a
    /// placed ground mine too; that row is also the `ExplosionEvent::weapon`. A payload outside
    /// that set reads the explosive hover mine's row.
    weapon::PayloadType payload = weapon::PayloadType::k_explosive;
    /// The mine's blast damage_percent -- k_mine only, `damagePercent(an arm throwable)`,
    /// halved for a `k_impulse` payload (see `placedDeployable`/`mineFromProjectile`).
    std::uint8_t damage_percent = 100;
    /// Whether the mine is currently armed (its `mine_arm_remaining_ns` timer has reached 0) --
    /// k_mine only; see `stepMine`.
    bool mine_armed = false;
    /// The nearest agent (ANY agent -- no friend-or-foe, PLAN-mine-behaviour) distance (mm) while
    /// `mine_alert`, 0 otherwise -- k_mine only, valid only while `mine_armed`; see `stepMine`.
    std::int32_t mine_nearest_mm = 0;
    /// Countdown to arming -- k_mine only; decremented by `dt` each `stepMine` tick, reaching 0
    /// arms the mine (`mine_armed = true`, `mine_armed_at = now`) and is thereafter held at 0.
    /// Seeded to `k_mine_arm_delay_ns` by `placedDeployable`/`mineFromProjectile`. See `stepMine`.
    NanosecondI64 mine_arm_remaining_ns = 0 * ns;
    /// The tick the mine armed -- k_mine only, meaningful only while `mine_armed`. Authoritative
    /// sim state (never wall-clock) that `render::mineDisplayColor`'s post-arm flash and alert
    /// blink phase, and the sound edge detector's own "already armed before I started watching"
    /// check, both derive from. See `stepMine`.
    TickPoint mine_armed_at = tickFromNanos(0);
    /// Whether an agent (ANY agent) is currently inside the mine's capture radius -- k_mine only,
    /// meaningful only while `mine_armed`; see `stepMine`.
    bool mine_alert = false;
    /// Whether this mine settled from a flying, hovering chassis (`ChassisProperties::hovers`,
    /// physics/projectile.hpp) rather than being placed directly as a ground mine -- k_mine only,
    /// false for every other kind. A pure render hint: `stepMine` and every other sim rule ignore
    /// it (PLAN-night6-hover-mine-model). `mineFromProjectile` sets it from the settling
    /// projectile's own `chassisProperties(chassis).hovers`; `placedDeployable` always leaves it at
    /// its default `false`. Selects, in both renderers, the two-spinning-disc figure
    /// (`render/hover_mine_pose.hpp`'s `hoverMinePose`) instead of the single flat disc a ground
    /// mine keeps.
    bool mine_hovers = false;
    /// The turret's barrel yaw, quantized (core/angle.hpp) -- k_protector_turret only.
    std::uint16_t aim_yaw = 0;
    /// The turret's barrel pitch, quantized, clamped to `+/- k_pitch_quarter_turn_units` --
    /// k_protector_turret only.
    std::int16_t aim_pitch = 0;
    /// The turret's current YAW turn rate, signed quantized angle units/second
    /// (`core/angle.hpp`'s `angleUnitsPerSecondFromRadians`, the same unit family `aim_yaw`
    /// itself is quantized in) -- k_protector_turret only; magnitude never exceeds
    /// `angleUnitsPerSecondFromRadians(k_protector_turn_rate_max)`. Only yaw is turn-rate/
    /// turn-acceleration limited; `aim_pitch` still tracks its target instantly. See
    /// `stepProtector`.
    std::int32_t aim_yaw_rate = 0;
    /// Countdown to the turret's next round -- k_protector_turret only; see `stepProtector`.
    NanosecondI64 fire_cooldown_remaining_ns = 0 * ns;
    /// The turret's own per-deployable round counter, fed into `deployableProjectileId` -- k_
    /// protector_turret only; never reset, monotonic for the deployable's lifetime.
    std::uint32_t rounds_fired = 0;
    /// Rounds still owed at the last hittable point (the current `aim_yaw`/`aim_pitch`) after the
    /// turret's live target disappeared -- k_protector_turret only; topped up to
    /// `k_protector_burst_shots_after_target_lost` every tick a live target exists, decremented by
    /// one each tick a burst round fires with none, 0 once the burst is spent. See `stepProtector`.
    std::uint8_t burst_remaining = 0;
};

/// \brief The solid a deployable presents to the kernel: a StructureKind::k_box at `center`,
///   half extents and yaw (yawFromQuantum) copied over, every arc field left default.
/// \detail Pure, exact (int mm -> double mm). This is the ONLY bridge between a deployable and
///   the structure queries; nothing else in physics reads DeployableState's geometry.
[[nodiscard]] inline StructurePrimitive deployableSolid(DeployableState const& deployable) {
    StructurePrimitive solid;
    solid.kind = StructureKind::k_box;
    solid.center_x_mm = static_cast<double>(toMillimeters(deployable.center.x));
    solid.center_y_mm = static_cast<double>(toMillimeters(deployable.center.y));
    solid.center_z_mm = static_cast<double>(toMillimeters(deployable.center.z));
    solid.yaw_rad = yawFromQuantum(deployable.yaw);
    solid.half_x_mm = static_cast<double>(toMillimeters(deployable.half_extents.x));
    solid.half_y_mm = static_cast<double>(toMillimeters(deployable.half_extents.y));
    solid.half_z_mm = static_cast<double>(toMillimeters(deployable.half_extents.z));
    return solid;
}

/// \brief Count of live (`hitpoints > 0`) `DeployableKind::k_mine` deployables in `deployables`
///   owned by `owner`.
/// \detail Feeds two consumers off the one count: `physics_world.cpp`'s grenade-pouch refill cap
///   (2026-09-07 developer finding "do not regenerate mines that are placed but cross out those
///   fields") and the HUD arm row's own crossed-out pips (`app::HudStateInput::live_owned_mines`).
///   Saturates at 255 rather than wrapping, though no loadout's own carry capacity comes close.
///   Pure; header-only (`:types`, physics/BUILD.bazel) since it is a plain data query, not part of
///   the simulation kernel proper -- reviewer nit, 2026-09-07 art-critic fix round 1: the HUD's
///   own read of it no longer needs `:sim`'s object code just for this one function.
[[nodiscard]] inline std::uint8_t liveMineCountForOwner(
    std::vector<DeployableState> const& deployables, std::uint64_t owner) {
    std::size_t count = 0;
    for (DeployableState const& d : deployables) {
        if (d.kind == DeployableKind::k_mine && d.owner == owner && d.hitpoints > 0) ++count;
    }
    return static_cast<std::uint8_t>(std::min<std::size_t>(count, 255));
}

}  // namespace unbound
