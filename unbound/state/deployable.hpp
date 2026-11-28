#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/game/deployable.hpp"

// One placed deployable as pure data.
namespace unbound {

/// \brief What a deployable is from its placement on: identity, owner, team, solid, maxima, kind
///   and payload; never changed by a step, except `center`, which follows the flight while
///   `live.falling` (stepDeployableFall, physics/deployable_fall.hpp).
struct DeployableSpawn {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint8_t team_id = 0;
    /// The box centre; never changed by a step, except while `live.falling`, when it follows the
    /// flight (stepDeployableFall, physics/deployable_fall.hpp).
    Vec3Point<ExactLength> center;
    Vec3<ExactLength> half_extents;
    std::uint16_t yaw = 0;
    std::int32_t hitpoints_max = 1;
    std::int32_t shield_max = 0;
    DeployableKind kind = DeployableKind::k_box;
    /// The mine's blast payload -- k_mine only, copied from the placer's/thrower's own arm weapon
    /// at creation; one of `armThrowPayloads()` (explosive, impulse, shock, rubber), the only
    /// values the wire decoder accepts. When the mine explodes, `stepWorld` reads its push and
    /// payload from the HOVER mine row of this payload (`weapon::armThrowWeapon(k_hover,
    /// payload)`), for a placed ground mine too; that row is also the `ExplosionEvent::weapon` and,
    /// for `k_rubber`, the `RubberPatch::source_weapon` of the patch its burst leaves. A payload
    /// outside that set reads the explosive hover mine's row.
    /// \todo ISSUE 26-09-19-14 Single source of truth for projectile and payload numbers
    weapon::PayloadType payload = weapon::PayloadType::k_explosive;
    /// Whether this mine settled from a flying, hovering chassis (`ContactRule::hovers`,
    /// physics/projectile.hpp) rather than being placed directly as a ground mine -- k_mine only,
    /// false for every other kind. A pure render hint: `stepMine` and every other sim rule ignore
    /// it. `mineFromProjectile` sets it from the settling projectile's own
    /// `contactRule(...).hovers`; `placedDeployable` always leaves it at its default `false`.
    /// Selects, in both renderers, the two-spinning-disc figure (`render/hover_mine_pose.hpp`'s
    /// `hoverMinePose`) instead of the single flat disc a ground mine keeps.
    bool mine_hovers = false;
};

/// \brief What the step advances for a deployable every tick: hitpoints, shield and the per-kind
///   mine and turret state.
struct DeployableLive {
    std::int32_t hitpoints = 1;
    std::int32_t shield = 0;
    std::optional<TickPoint> last_damage;
    /// Whether the mine is currently armed (its `mine_arm_remaining_ns` timer has reached 0) --
    /// k_mine only; see `stepMine`.
    bool mine_armed = false;
    /// The nearest agent distance (mm) while `mine_alert`, 0 otherwise -- k_mine only, valid only
    /// while `mine_armed`; see `stepMine`.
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
    /// The turret's barrel yaw, quantized (common/angle.hpp) -- k_protector_turret and
    /// k_marker_turret.
    std::uint16_t aim_yaw = 0;
    /// The turret's barrel pitch, quantized, clamped to `+/- k_pitch_quarter_turn_units` --
    /// k_protector_turret and k_marker_turret.
    std::int16_t aim_pitch = 0;
    /// The turret's current YAW turn rate, signed quantized angle units/second
    /// (`common/angle.hpp`'s `angleUnitsPerSecondFromRadians`, the same unit family `aim_yaw`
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
    /// Whether the deployable is still in flight after its placement; see stepDeployableFall
    /// (physics/deployable_fall.hpp). A falling turret does not track, fire or mark; a falling mine
    /// is stepped by stepMine as on the ground.
    bool falling = false;
    /// The flight velocity while `falling`, zero otherwise.
    Vec3<ExactSpeed> fall_velocity{};
};

/// \brief One placed, static, destructible object: the element type of WorldState::deployables --
///   today's plain box (`k_box`), a mine (`k_mine`), the protector turret (`k_protector_turret`)
///   or the marker turret (`k_marker_turret`).
/// \detail Fixed-point like PlayerState: `center` is an exact-mm affine point, `half_extents`
///   exact mm (> 0 on every axis), `yaw` a quantized turn (common/angle.hpp, 65536 units per
///   circle) about world +z. `hitpoints` never regenerates; `shield` regenerates toward
///   `shield_max` on the agents' own gate/rate (physics/deployable_step.hpp). `shield_max == 0`
///   means "no shield at all" -- `shield` stays 0 and never regenerates. `team_id` follows
///   game/game_mode.hpp (0 = no team) for `k_protector_turret`, `k_marker_turret` and `k_box`,
///   taking the placer's
///   team; a `k_mine` is always team 0 regardless of the placer's own team (a mine is team-less, so
///   `physics_world.hpp`'s `damageLands` lets any team's shot damage it and any agent's contact
///   arm/detonate it, see `stepMine`). `owner` is the agent that placed it, 0 for a world-owned
///   one. `id` is server-minted (GameServer::addDeployable) or minted from
///   `WorldState::next_deployable_id` by `stepWorld`, stable, never 0 inside a world. The fields
///   below `last_damage` up to `tracked_agent` are meaningful only for the kind named in their own
///   comment; every other kind leaves them at their default. `falling` and `fall_velocity` apply to
///   every kind. `center` moves only while `live.falling`.
/// \todo ISSUE 26-09-26-03 State grapple/turret invariants and tidy constants
struct DeployableState {
    DeployableSpawn spawn;
    DeployableLive live;
};

}  // namespace unbound
