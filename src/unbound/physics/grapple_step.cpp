#include "src/unbound/physics/grapple_step.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/suit.hpp"

namespace unbound {

namespace {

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
// TetherImpulse boundary carries mp-units types. See the plan's own note: "not verified... the
// coder may need numerical_value_in".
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

// Runtime SuitType -> mass, same local per-call-site dispatch every other physics TU keeps its own
// copy of (physics_world.cpp/projectile.cpp/explosion.cpp).
KilogramF64 massForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::mass();
        case SuitType::k_medium:
            return MediumSuit::mass();
        case SuitType::k_heavy:
            return HeavySuit::mass();
    }
    return LightSuit::mass();
}

Vec3<Length> agentCenter(PlayerState const& agent) {
    return toLengthVec(agent.position) +
           Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(agent.suit_type) * 0.5};
}

PlayerState* findAgentById(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

void detach(PlayerState& owner) {
    owner.grapple_target = GrappleTargetKind::k_none;
    owner.grapple_target_id = 0;
    owner.grapple_rest_length_mm = 0;
    owner.grapple_remaining_ns = 0 * ns;
}

}  // namespace

Length grappleMaxLength(Length rest) {
    Length const min_stretch = k_grapple_min_stretch_mm;
    Length const stretch = std::max(rest * k_grapple_stretch_ratio, min_stretch);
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
    double const force_n = k_grapple_full_stretch_force.numerical_value_in(N) * stretch_fraction;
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
        double const bias = k_grapple_constraint_bias * (l - max_m) / dt_s;
        double const total = v_sep + bias;
        if (total > 0.0) {
            double const j = total / w;
            delta_a = delta_a + n * (j * w_a);
            delta_b = delta_b + n * (-(j * w_b));
        }
    }

    return {fromRawMetersPerSecond(delta_a), fromRawMetersPerSecond(delta_b)};
}

void applyGrappleTethers(WorldState* next, SecondF64 dt) {
    for (PlayerState& owner : next->agents) {
        if (owner.grapple_target == GrappleTargetKind::k_none) continue;

        Vec3<Length> far_center{};
        std::optional<KilogramF64> far_mass;
        Vec3<Speed> far_velocity{};

        if (owner.grapple_target == GrappleTargetKind::k_world) {
            far_center = toLengthVec(owner.grapple_anchor);
        } else if (owner.grapple_target == GrappleTargetKind::k_agent) {
            PlayerState* target = findAgentById(next->agents, owner.grapple_target_id);
            if (target == nullptr || target->spawn_hold_remaining_ns > 0 * ns ||
                target->armor <= 0) {
                detach(owner);
                continue;
            }
            far_center = agentCenter(*target);
            far_velocity = Vec3<Speed>{target->velocity};
            far_mass = massForSuitType(target->suit_type);
        } else {
            std::size_t const flag_index = static_cast<std::size_t>(owner.grapple_target_id);
            if (flag_index >= next->flags.size()) {
                detach(owner);
                continue;
            }
            FlagState& flag = next->flags[flag_index];
            if (flag.phase != FlagPhase::k_dropped && flag.phase != FlagPhase::k_flying) {
                detach(owner);
                continue;
            }
            far_center = toLengthVec(flag.position) +
                         Vec3<Length>{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm * 0.5};
            far_velocity = Vec3<Speed>{flag.velocity};
            far_mass = k_flag_mass_kg;
        }

        Length const rest = static_cast<double>(owner.grapple_rest_length_mm) * mm;
        Length const max_length = grappleMaxLength(rest);

        TetherEnd const owner_end{agentCenter(owner), Vec3<Speed>{owner.velocity},
                                  massForSuitType(owner.suit_type)};
        TetherEnd const far_end{far_center, far_velocity, far_mass};
        TetherImpulse const impulse = tetherImpulse(owner_end, far_end, rest, max_length, dt);

        owner.velocity = toExactSpeedVec(Vec3<Speed>{owner.velocity} + impulse.delta_a);

        if (owner.grapple_target == GrappleTargetKind::k_agent) {
            PlayerState* target = findAgentById(next->agents, owner.grapple_target_id);
            target->velocity = toExactSpeedVec(Vec3<Speed>{target->velocity} + impulse.delta_b);
        } else if (owner.grapple_target == GrappleTargetKind::k_flag) {
            std::size_t const flag_index = static_cast<std::size_t>(owner.grapple_target_id);
            FlagState& flag = next->flags[flag_index];
            Vec3<Speed> const new_velocity = Vec3<Speed>{flag.velocity} + impulse.delta_b;
            flag.velocity = toExactSpeedVec(new_velocity);
            bool const pulled = magnitude(impulse.delta_b) > 0.0 * (m / s);
            if (flag.phase == FlagPhase::k_dropped && pulled) flag.phase = FlagPhase::k_flying;
        }

        owner.grapple_anchor = toExactLengthPoint(far_center);
    }
}

}  // namespace unbound
