#include "src/unbound/physics/grapple_step.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"

namespace unbound {

namespace {

constexpr weapon::Grapple const& k_grapple_spec =
    *extension<weapon::Grapple>(weapon::WeaponType::k_grapple);

constexpr MilliMeterF64 k_hook_radius_mm =
    weapon::describe(weapon::ProjectileType::k_grapple_hook).radius;

// State<->math boundary conversions, same local per-TU copy convention as every other physics TU
// (grapple.cpp/physics_world.cpp/projectile.cpp/explosion.cpp keep their own).
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {static_cast<std::int64_t>(std::llround(v.x.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.y.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.z.numerical_value_in(mm))) * mm};
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    auto const round_component = [](Speed component) {
        return static_cast<std::int64_t>(std::llround(component.numerical_value_in(mm / s))) *
               (mm / s);
    };
    return {round_component(v.x), round_component(v.y), round_component(v.z)};
}

// tetherImpulse's own boundary: the constraint algebra (an impulse split by inverse mass, the
// hard-stop's Baumgarte bias) mixes velocity, momentum and inverse-mass in ways this project's
// named mp-units aliases don't cover (no PerKilogramF64/MomentumF64-with-metres alias exists), so
// the kernel works in raw SI-base-unit doubles (metre, kilogram, second, newton -- exactly the
// units every relevant mp-units alias already canonicalizes to) and only the typed TetherEnd/
// TetherImpulse boundary carries mp-units types.
Vec3d toRawMeters(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(m), v.y.numerical_value_in(m), v.z.numerical_value_in(m)};
}

Vec3d toRawMetersPerSecond(Vec3<Speed> const& v) {
    return {v.x.numerical_value_in(m / s), v.y.numerical_value_in(m / s),
            v.z.numerical_value_in(m / s)};
}

Vec3<Speed> fromRawMetersPerSecond(Vec3d const& v) {
    return {v.x * (m / s), v.y * (m / s), v.z * (m / s)};
}

Vec3<Length> agentCenter(PlayerState const& agent) {
    return toLengthVec(agent.live.body.position) +
           Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(agent.spawn.suit_type).height * 0.5};
}

PlayerState* findAgentById(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.spawn.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

void detach(PlayerState& owner) {
    owner.live.grapple.target = GrappleTargetKind::k_none;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.rest_length_mm = 0;
    owner.live.grapple.remaining_ns = 0 * ns;
    owner.live.grapple.bends = {};
    owner.live.grapple.bend_count = 0;
}

// queryStructureContacts/capsuleStructureOverlap only ever report a contact for STRICT
// penetration (dist < radius; see collision.cpp's capsuleBoxOverlap: "if (!inside && dist >=
// radius_mm) return false"), so a probe at exactly the query radius from a surface -- precisely
// where updateGrappleBends places every bend it inserts (contact.point + normal *
// k_hook_radius_mm, an exact tangent, zero penetration by construction) -- is reported as
// NOT touching anything. solidsNotTouching below must therefore probe with a strictly LARGER
// radius than the sweep itself uses, or it would never exclude the very bend point it is meant to
// exclude. The margin only has to clear rounding noise (grapple.bends is stored rounded to whole
// mm), so a small fixed pad is enough; solids are never packed closer than that around a live
// bend in practice.
inline constexpr MilliMeterF64 k_touch_probe_pad_mm = 1.0 * mm;

// `solids` with every element currently touching (within k_hook_radius_mm of) `point`
// removed -- every updateGrappleBends sweep below starts at a point (far_end or an existing bend)
// that is ITSELF already resting exactly one hook radius off the surface of the solid it is
// attached to/wraps around (grappleCast's own anchor rule; this function's own inserted bend
// points). Sweeping the full solids span from that exact point would immediately re-detect that
// SAME solid as a spurious contact at (or within rounding of) hit_t == 0 -- not a new obstruction
// found "along the way" but the tangent point the rope already rests at. Excluding whatever is
// already touching the start point (by index, from a static query padded past the sweep's own
// radius, see k_touch_probe_pad_mm) before sweeping keeps a genuinely different solid anywhere
// along the segment detectable while never re-triggering on the one the rope already rests
// against.
std::vector<StructurePrimitive> solidsNotTouching(std::span<StructurePrimitive const> solids,
                                                  Vec3<Length> const& point) {
    std::vector<SurfaceContact> const touching =
        queryStructureContacts(solids, point, point, k_hook_radius_mm + k_touch_probe_pad_mm);
    if (touching.empty()) return {solids.begin(), solids.end()};
    std::vector<StructurePrimitive> out;
    out.reserve(solids.size());
    for (std::size_t i = 0; i < solids.size(); ++i) {
        bool const touched =
            std::any_of(touching.begin(), touching.end(),
                        [i](SurfaceContact const& c) { return c.solid_index == i; });
        if (!touched) out.push_back(solids[i]);
    }
    return out;
}

// True when a k_hook_radius_mm sphere swept from `from` to `to` finds no solid in the
// way (excluding whatever `from` already rests against) -- shared by updateGrappleBends's own
// unwrap and wrap checks below.
bool sweepIsClear(std::span<StructurePrimitive const> solids, Vec3<Length> const& from,
                  Vec3<Length> const& to) {
    std::vector<StructurePrimitive> const others = solidsNotTouching(solids, from);
    double hit_t = 0.0;
    std::vector<SurfaceContact> const contacts =
        sweptStructureContacts(others, from, from, to, to, k_hook_radius_mm, &hit_t);
    return contacts.empty();
}

/// \brief The flag projectile of `k_flying` flag `flag_index` of `world`
///   (`flagProjectileId(flag_index, launches)`), or null when the flag is not flying or its
///   projectile is missing.
ProjectileState const* flagProjectileOf(WorldState const& world, std::size_t flag_index) {
    FlagState const& flag = world.flags[flag_index];
    if (flag.live.phase != FlagPhase::k_flying) return nullptr;
    std::uint64_t const id = flagProjectileId(flag_index, flag.live.launches);
    auto const it = std::ranges::find_if(
        world.projectiles, [id](ProjectileState const& p) { return p.spawn.id == id; });
    return it != world.projectiles.end() ? &*it : nullptr;
}

}  // namespace

Length grappleMaxLength(Length rest) {
    Length const min_stretch = k_grapple_spec.min_stretch;
    Length const stretch = std::max(rest * k_grapple_spec.stretch_ratio, min_stretch);
    return rest + stretch;
}

TetherImpulse tetherImpulse(TetherEnd const& a, TetherEnd const& b, Length rest, Length max,
                            SecondF64 dt) {
    Vec3d const pa = toRawMeters(a.center);
    Vec3d const pb = toRawMeters(b.center);
    Vec3d const d = pb - pa;
    double const l = std::sqrt(dot(d, d));
    if (l < 0.001) return {};

    double const w_a = a.mass.has_value() ? 1.0 / a.mass->numerical_value_in(kg) : 0.0;
    double const w_b = b.mass.has_value() ? 1.0 / b.mass->numerical_value_in(kg) : 0.0;
    double const w = w_a + w_b;
    if (w <= 0.0) return {};

    double const rest_m = rest.numerical_value_in(m);
    if (l <= rest_m) return {};

    Vec3d const n = normalized(d);
    double const max_m = max.numerical_value_in(m);
    double const stretch_fraction = std::clamp((l - rest_m) / (max_m - rest_m), 0.0, 1.0);
    double const force_n =
        k_grapple_spec.full_stretch_force.numerical_value_in(N) * stretch_fraction;
    double const dt_s = dt.numerical_value_in(s);
    double const spring_impulse = force_n * dt_s;

    Vec3d const va = toRawMetersPerSecond(a.velocity);
    Vec3d const vb = toRawMetersPerSecond(b.velocity);

    Vec3d delta_a = n * (spring_impulse * w_a);
    Vec3d delta_b = n * (-(spring_impulse * w_b));

    if (l >= max_m) {
        Vec3d const post_a = va + delta_a;
        Vec3d const post_b = vb + delta_b;
        double const v_sep = dot(post_b - post_a, n);
        double const bias = k_grapple_spec.constraint_bias * (l - max_m) / dt_s;
        double const total = v_sep + bias;
        if (total > 0.0) {
            double const j = total / w;
            delta_a = delta_a + n * (j * w_a);
            delta_b = delta_b + n * (-(j * w_b));
        }
    }

    return {fromRawMetersPerSecond(delta_a), fromRawMetersPerSecond(delta_b)};
}

bool updateGrappleBends(PlayerState* owner, Vec3<Length> const& owner_end,
                        Vec3<Length> const& far_end, std::span<StructurePrimitive const> solids) {
    if (owner->live.grapple.bend_count > 0) {
        Vec3<Length> const beyond_bend0 = owner->live.grapple.bend_count > 1
                                              ? toLengthVec(owner->live.grapple.bends[1])
                                              : far_end;
        if (sweepIsClear(solids, beyond_bend0, owner_end)) {
            if (owner->live.grapple.bend_count == 2)
                owner->live.grapple.bends[0] = owner->live.grapple.bends[1];
            owner->live.grapple.bends[owner->live.grapple.bend_count - 1] =
                Vec3Point<ExactLength>{};
            owner->live.grapple.bend_count -= 1;
        }
    }

    Vec3<Length> const wrap_from =
        owner->live.grapple.bend_count > 0 ? toLengthVec(owner->live.grapple.bends[0]) : far_end;
    std::vector<StructurePrimitive> const wrap_solids = solidsNotTouching(solids, wrap_from);
    double hit_t = 0.0;
    std::vector<SurfaceContact> const contacts = sweptStructureContacts(
        wrap_solids, wrap_from, wrap_from, owner_end, owner_end, k_hook_radius_mm, &hit_t);
    if (contacts.empty()) return false;

    Length const segment_length = magnitude(owner_end - wrap_from);
    Length const hit_distance = segment_length * hit_t;
    if (hit_distance >= segment_length - k_hook_radius_mm) return false;

    SurfaceContact const& contact = contacts.front();
    Vec3<Length> const bend_point = contact.point + contact.normal * k_hook_radius_mm;
    if (owner->live.grapple.bend_count >= k_grapple_max_bends) return true;

    if (owner->live.grapple.bend_count == 1)
        owner->live.grapple.bends[1] = owner->live.grapple.bends[0];
    owner->live.grapple.bends[0] = toExactLengthPoint(bend_point);
    owner->live.grapple.bend_count += 1;
    return false;
}

// The polyline length from `owner->grapple.bends[0]` through every further bend to `far_end` --
// applyGrappleTethers's own tail length, subtracted from the owner segment's rest/max. Requires
// owner.grapple.bend_count > 0.
Length bendTailLength(PlayerState const& owner, Vec3<Length> const& far_end) {
    Vec3<Length> prev = toLengthVec(owner.live.grapple.bends[0]);
    Length total = 0.0 * mm;
    for (std::uint8_t i = 1; i < owner.live.grapple.bend_count; ++i) {
        Vec3<Length> const next_point = toLengthVec(owner.live.grapple.bends[i]);
        total = total + magnitude(next_point - prev);
        prev = next_point;
    }
    return total + magnitude(far_end - prev);
}

void applyGrappleTethers(WorldState* next, SecondF64 dt,
                         std::span<StructurePrimitive const> solids) {
    for (PlayerState& owner : next->agents) {
        if (owner.live.grapple.target == GrappleTargetKind::k_none) continue;

        Vec3<Length> far_center{};
        std::optional<KilogramF64> far_mass;
        Vec3<Speed> far_velocity{};

        if (owner.live.grapple.target == GrappleTargetKind::k_world) {
            far_center = toLengthVec(owner.live.grapple.anchor);
        } else if (owner.live.grapple.target == GrappleTargetKind::k_agent) {
            PlayerState* target = findAgentById(next->agents, owner.live.grapple.target_id);
            if (target == nullptr || target->live.vitals.spawn_hold_remaining_ns > 0 * ns ||
                target->live.vitals.armor <= 0) {
                detach(owner);
                continue;
            }
            far_center = agentCenter(*target);
            far_velocity = Vec3<Speed>{target->live.body.velocity};
            far_mass = suit::describe(target->spawn.suit_type).mass;
        } else {
            std::size_t const flag_index = static_cast<std::size_t>(owner.live.grapple.target_id);
            if (flag_index >= next->flags.size()) {
                detach(owner);
                continue;
            }
            FlagState& flag = next->flags[flag_index];
            if (flag.live.phase != FlagPhase::k_dropped && flag.live.phase != FlagPhase::k_flying) {
                detach(owner);
                continue;
            }
            Vec3<Length> pole_base = toLengthVec(flag.live.position);
            far_velocity = Vec3<Speed>{flag.live.velocity};
            if (ProjectileState const* const flying = flagProjectileOf(*next, flag_index)) {
                pole_base = toLengthVec(flying->live.position) -
                            Vec3<Length>{0.0 * mm, 0.0 * mm,
                                         weapon::describe(weapon::ProjectileType::k_flag).radius};
                far_velocity = Vec3<Speed>{flying->live.velocity};
            }
            far_center = pole_base + Vec3<Length>{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm * 0.5};
            far_mass = weapon::describe(weapon::ProjectileType::k_flag).mass;
        }

        Vec3<Length> const owner_center = agentCenter(owner);
        if (updateGrappleBends(&owner, owner_center, far_center, solids)) {
            detach(owner);
            owner.live.arm.charge_ns = 0 * ns;
            owner.live.arm.cooldown_remaining =
                std::max<NanosecondI64>(owner.live.arm.cooldown_remaining,
                                        weapon::describe(weapon::WeaponType::k_grapple).cooldown);
            continue;
        }

        double const rest_total_mm = static_cast<double>(owner.live.grapple.rest_length_mm);
        double const max_total_mm = grappleMaxLength(rest_total_mm * mm).numerical_value_in(mm);

        double owner_rest_mm = rest_total_mm;
        double owner_max_mm = max_total_mm;
        TetherEnd far_end{far_center, far_velocity, far_mass};
        if (owner.live.grapple.bend_count > 0) {
            double const tail_mm = bendTailLength(owner, far_center).numerical_value_in(mm);
            owner_rest_mm =
                static_cast<double>(std::llround(std::max(0.0, rest_total_mm - tail_mm)));
            owner_max_mm = std::max(max_total_mm - tail_mm, owner_rest_mm + 1.0);
            far_end =
                TetherEnd{toLengthVec(owner.live.grapple.bends[0]), Vec3<Speed>{}, std::nullopt};
        }

        TetherEnd const owner_end{owner_center, Vec3<Speed>{owner.live.body.velocity},
                                  suit::describe(owner.spawn.suit_type).mass};
        TetherImpulse const impulse =
            tetherImpulse(owner_end, far_end, owner_rest_mm * mm, owner_max_mm * mm, dt);

        owner.live.body.velocity =
            toExactSpeedVec(Vec3<Speed>{owner.live.body.velocity} + impulse.delta_a);

        if (owner.live.grapple.bend_count == 0) {
            if (owner.live.grapple.target == GrappleTargetKind::k_agent) {
                PlayerState* target = findAgentById(next->agents, owner.live.grapple.target_id);
                target->live.body.velocity =
                    toExactSpeedVec(Vec3<Speed>{target->live.body.velocity} + impulse.delta_b);
            } else if (owner.live.grapple.target == GrappleTargetKind::k_flag) {
                std::size_t const flag_index =
                    static_cast<std::size_t>(owner.live.grapple.target_id);
                FlagState& flag = next->flags[flag_index];
                Vec3<ExactSpeed> const new_velocity =
                    toExactSpeedVec(far_velocity + impulse.delta_b);
                bool const pulled = magnitude(impulse.delta_b) > 0.0 * (m / s);
                if (flag.live.phase == FlagPhase::k_dropped) {
                    if (pulled) {
                        launchFlagProjectile(next, flag_index, flag.live.position, new_velocity,
                                             owner.spawn.agent_id, /*keep_return_timer=*/true);
                    }
                } else {
                    flag.live.velocity = new_velocity;
                    auto const flying = std::ranges::find_if(
                        next->projectiles,
                        [id = flagProjectileId(flag_index, flag.live.launches)](
                            ProjectileState const& p) { return p.spawn.id == id; });
                    if (flying != next->projectiles.end()) flying->live.velocity = new_velocity;
                }
            }
        }

        owner.live.grapple.anchor = toExactLengthPoint(far_center);
    }
}

}  // namespace unbound
