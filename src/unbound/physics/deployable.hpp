#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"

namespace unbound {

/// \brief The solid half extents each kind is created with: mine {300, 300, 50} mm (a 30 cm disc
///   10 cm thick), protector {500, 500, 500} mm (50 cm tower + 50 cm hemisphere, 1 m cube),
///   marker {150, 150, 100} mm (a flat 30 x 30 x 20 cm box; its emitter ball sits on top and is
///   not part of the solid), box {0, 0, 0} (the caller decides).
///   Pure.
[[nodiscard]] constexpr Vec3<ExactLength> deployableHalfExtents(DeployableKind kind) {
    switch (kind) {
        case DeployableKind::k_mine:
            return Vec3<ExactLength>{exactLengthFromMm(300), exactLengthFromMm(300),
                                     exactLengthFromMm(50)};
        case DeployableKind::k_protector_turret:
            return Vec3<ExactLength>{exactLengthFromMm(500), exactLengthFromMm(500),
                                     exactLengthFromMm(500)};
        case DeployableKind::k_marker_turret:
            return Vec3<ExactLength>{exactLengthFromMm(150), exactLengthFromMm(150),
                                     exactLengthFromMm(100)};
        case DeployableKind::k_box:
            return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                                     exactLengthFromMm(0)};
    }
    return Vec3<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0), exactLengthFromMm(0)};
}

/// \brief One placed, static, destructible object: the element type of WorldState::deployables --
///   today's plain box (`k_box`), a mine (`k_mine`), the protector turret (`k_protector_turret`)
///   or the marker turret (`k_marker_turret`).
/// \detail Fixed-point like PlayerState: `center` is an exact-mm affine point, `half_extents`
///   exact mm (> 0 on every axis), `yaw` a quantized turn (core/angle.hpp, 65536 units per
///   circle) about world +z. `hitpoints` never regenerates; `shield` regenerates toward
///   `shield_max` on the agents' own gate/rate (physics/deployable_step.hpp). `shield_max == 0`
///   means "no shield at all" -- `shield` stays 0 and never regenerates. `team_id` follows
///   world/game_mode.hpp (0 = no team) for `k_protector_turret`, `k_marker_turret` and `k_box`,
///   taking the placer's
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
    /// Whether this mine settled from a flying, hovering chassis (`ContactRule::hovers`,
    /// physics/projectile.hpp) rather than being placed directly as a ground mine -- k_mine only,
    /// false for every other kind. A pure render hint: `stepMine` and every other sim rule ignore
    /// it (PLAN-night6-hover-mine-model). `mineFromProjectile` sets it from the settling
    /// projectile's own `contactRule(...).hovers`; `placedDeployable` always leaves it at
    /// its default `false`. Selects, in both renderers, the two-spinning-disc figure
    /// (`render/hover_mine_pose.hpp`'s `hoverMinePose`) instead of the single flat disc a ground
    /// mine keeps.
    bool mine_hovers = false;
    /// The turret's barrel yaw, quantized (core/angle.hpp) -- k_protector_turret and
    /// k_marker_turret.
    std::uint16_t aim_yaw = 0;
    /// The turret's barrel pitch, quantized, clamped to `+/- k_pitch_quarter_turn_units` --
    /// k_protector_turret and k_marker_turret.
    std::int16_t aim_pitch = 0;
    /// The turret's current YAW turn rate, signed quantized angle units/second
    /// (`core/angle.hpp`'s `angleUnitsPerSecondFromRadians`, the same unit family `aim_yaw`
    /// itself is quantized in) -- k_protector_turret and k_marker_turret; magnitude never exceeds
    /// `angleUnitsPerSecondFromRadians(turn_rate_max_rad_per_s)` of the kind's extension
    /// (`Protector`, `Marker`). Only yaw is turn-rate/turn-acceleration limited; `aim_pitch` still
    /// tracks its target instantly. See `stepProtector`, `stepMarker`.
    std::int32_t aim_yaw_rate = 0;
    /// Countdown to the turret's next round -- k_protector_turret only; see `stepProtector`.
    NanosecondI64 fire_cooldown_remaining_ns = 0 * ns;
    /// The turret's own per-deployable round counter, fed into `deployableProjectileId` -- k_
    /// protector_turret only; never reset, monotonic for the deployable's lifetime.
    std::uint32_t rounds_fired = 0;
    /// Rounds still owed at the last hittable point (the current `aim_yaw`/`aim_pitch`) after the
    /// turret's live target disappeared -- k_protector_turret only; topped up to
    /// `Protector::burst_shots_after_target_lost` every tick a live target exists, decremented by
    /// one each tick a burst round fires with none, 0 once the burst is spent. See `stepProtector`.
    std::uint8_t burst_remaining = 0;
    /// The hostile agent the marker's beam rests on this tick, empty when the beam's first hit is
    /// no hostile agent -- k_marker_turret only; see `stepMarker`.
    std::optional<std::uint64_t> marked_agent;
    /// The hostile agent the marker turns toward this tick (`stepMarker` step 2's target), empty
    /// when no hostile agent is a candidate -- k_marker_turret only (empty for every other kind);
    /// drives whether the marker's beam is drawn.
    std::optional<std::uint64_t> tracked_agent;
};

/// \brief The marker turret's laser emitter: the centre of its emitter ball, `center + (0, 0,
///   half_extents.z + k_marker_emitter_radius_mm)` (the ball rests on the top face). Pure.
[[nodiscard]] inline Vec3<Length> markerEmitterPoint(DeployableState const& turret) {
    return Vec3<Length>{turret.center.x, turret.center.y,
                        turret.center.z + turret.half_extents.z + k_marker_emitter_radius_mm};
}

/// \brief The unit direction of the turret's barrel: `(cos p cos y, cos p sin y, sin p)` with
///   `y = yawFromQuantum(aim_yaw)` and `p = pitchFromQuantum(aim_pitch)` (core/angle.hpp; + pitch
///   is up). Pure.
[[nodiscard]] inline Vec3<double> markerAimDirection(DeployableState const& turret) {
    double const yaw_rad = yawFromQuantum(turret.aim_yaw);
    double const pitch_rad = pitchFromQuantum(turret.aim_pitch);
    double const cos_pitch = std::cos(pitch_rad);
    return Vec3<double>{cos_pitch * std::cos(yaw_rad), cos_pitch * std::sin(yaw_rad),
                        std::sin(pitch_rad)};
}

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

/// \brief Count of live (`hitpoints > 0`) deployables of `kind` in `deployables` owned by
///   `owner`, saturating at 255 rather than wrapping.
/// \detail Feeds two consumers off the one count: `stepWorld`'s arm-pouch refill cap (the live
///   placed items the pouch is tied to: mines, marker turrets) and the HUD arm row's own
///   crossed-out pips (`app::HudStateInput::live_owned_placed`). Pure; header-only (`:types`) since
///   it is a plain data query, not part of the simulation kernel proper.
[[nodiscard]] inline std::uint8_t liveDeployableCountForOwner(
    std::span<DeployableState const> deployables, std::uint64_t owner, DeployableKind kind) {
    std::size_t count = 0;
    for (DeployableState const& d : deployables) {
        if (d.kind == kind && d.owner == owner && d.hitpoints > 0) ++count;
    }
    return static_cast<std::uint8_t>(std::min<std::size_t>(count, 255));
}

/// \brief `liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine)`: the live mines
///   `owner` placed (2026-09-07 developer finding "do not regenerate mines that are placed but
///   cross out those fields"). Pure.
[[nodiscard]] inline std::uint8_t liveMineCountForOwner(
    std::vector<DeployableState> const& deployables, std::uint64_t owner) {
    return liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine);
}

/// \brief The live placed items an arm of `owner` holding `item` with `arm_weapon` is tied to:
///   `liveDeployableCountForOwner(deployables, owner, k_mine)` while `armCarriesMines(item,
///   arm_weapon)`, `liveDeployableCountForOwner(deployables, owner, k_marker_turret)` while
///   `item == ArmItem::k_marker_turret`, else 0.
/// \pre `arm_weapon` is a valid `weapon::WeaponType` (below `k_count`): `armCarriesMines` reads
///   its catalogue row.
/// \detail The one count both the arm-pouch refill cap (`stepWorld` passes it to `step` as
///   `live_owned_placed_count`) and the HUD arm row's crossed-out pips
///   (`app::HudStateInput::live_owned_placed`) read. The protector is not tied: a new protector
///   destroys the owner's old one instead. Pure.
[[nodiscard]] inline std::uint8_t livePlacedCountForArm(
    std::span<DeployableState const> deployables, std::uint64_t owner, ArmItem item,
    weapon::WeaponType arm_weapon) {
    if (armCarriesMines(item, arm_weapon)) {
        return liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine);
    }
    if (item == ArmItem::k_marker_turret) {
        return liveDeployableCountForOwner(deployables, owner, DeployableKind::k_marker_turret);
    }
    return 0;
}

}  // namespace unbound
