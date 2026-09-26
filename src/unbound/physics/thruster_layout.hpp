#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suits.hpp"

// Data leaf: per-suit thruster placement/flame-count/off-axis table (PLAN-jetpack-blast.md Phase
// B), moved here from render/ (PLAN-visual-fidelity-weapons-arm) so physics/weapon_pose.hpp can
// read the back thruster's own placement without render/ depending on physics -- the wrong
// direction. Pure data plus the one small geometric predicate (thrusterFires) that reads it, apart
// from the submission code in render/entity_effects.cpp -- a neutral consumer can name the layout
// without pulling in EntityRenderer. Constexpr throughout, so a consumer (weapon_pose.hpp) can use
// it in a constant expression.
namespace unbound {

/// \brief Which world-space axis, if any, can turn a thruster off for a given world thrust
///   direction (`thrusterFires`): `k_none` never turns off (the back thruster "always turns and
///   always fires"), `k_left`/`k_right` are the shoulder pair's own mounted side, `k_down` is a
///   boot.
enum class ThrusterSide : std::uint8_t { k_none, k_left, k_right, k_down };

/// \brief One thruster's placement and firing rule, in the suit's own capsule-relative ego frame
///   (x = right, y = forward, z = up).
/// \detail `offset_fraction` is the thruster centre relative to the capsule centre: x and y in
///   fractions of the capsule radius, z in fractions of the capsule's half segment length -- the
///   medium/heavy boot rows bake in that suit's own radius/half-height ratio so the fraction,
///   multiplied by that suit's own half segment length, reproduces the plan's literal mixed r/h
///   offset (`-h - 0.6r`) exactly. `radius_fraction` is the thruster body sphere's radius, in
///   fractions of the capsule radius. `flames` is the cone count drawn while jetting and this
///   thruster fires. `side` feeds `thrusterFires`.
struct ThrusterSpec {
    Vec3<double> offset_fraction;
    double radius_fraction = 0.0;
    int flames = 0;
    ThrusterSide side = ThrusterSide::k_none;
};

namespace detail {

/// \brief Boot z fraction (of the capsule's half segment length h) that reproduces the plan's
///   literal `-h - 0.6r` mm offset for `suit`'s own radius r and height (`suit::describe`):
///   `(-h - 0.6 r) / h` with `h = (height - 2 r) / 2`.
/// \detail Computed once per suit from the suit table itself (never duplicated as a literal) so
///   light/medium/heavy stay in sync with any future retuning of the suit dimensions.
/// \pre `suit` valid (see suit::describe).
constexpr double bootZFraction(suit::SuitType suit) {
    suit::SuitDescription const& row = suit::describe(suit);
    double const r = row.radius.numerical_value_in(mm);
    double const h = (row.height.numerical_value_in(mm) - 2.0 * r) / 2.0;
    return (-h - 0.6 * r) / h;
}

inline constexpr std::array<ThrusterSpec, 3> k_light_thrusters{{
    {{0.0, -0.8, -0.2}, 0.40, 2, ThrusterSide::k_none},
    {{-0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_left},
    {{0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_right},
}};

inline constexpr std::array<ThrusterSpec, 5> k_medium_thrusters{[]() constexpr {
    double const boot_z = bootZFraction(suit::SuitType::k_medium);
    return std::array<ThrusterSpec, 5>{{
        {{0.0, -0.8, -0.2}, 0.45, 4, ThrusterSide::k_none},
        {{-0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_left},
        {{0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_right},
        {{-0.5, 0.0, boot_z}, 0.22, 1, ThrusterSide::k_down},
        {{0.5, 0.0, boot_z}, 0.22, 1, ThrusterSide::k_down},
    }};
}()};

inline constexpr std::array<ThrusterSpec, 5> k_heavy_thrusters{[]() constexpr {
    double const boot_z = bootZFraction(suit::SuitType::k_heavy);
    return std::array<ThrusterSpec, 5>{{
        {{0.0, -0.8, -0.2}, 0.50, 4, ThrusterSide::k_none},
        {{-0.95, -0.3, 0.85}, 0.26, 2, ThrusterSide::k_left},
        {{0.95, -0.3, 0.85}, 0.26, 2, ThrusterSide::k_right},
        {{-0.5, 0.0, boot_z}, 0.28, 4, ThrusterSide::k_down},
        {{0.5, 0.0, boot_z}, 0.28, 4, ThrusterSide::k_down},
    }};
}()};

}  // namespace detail

/// \brief The thrusters of `suit`, in the plan's table order (back first, then shoulder left/
///   right, then -- medium and heavy only -- boot left/right).
/// \detail Counts: light 3, medium 5, heavy 5. The sum of `flames` over the returned span is
///   `2 * suit::describe(suit).thruster_count` (4/8/16 flames for the CSV's 2/4/8 thrusters). The
///   first entry is always the back thruster (`side == k_none`). `k_count` falls back to the light
///   table. Constexpr over `inline constexpr std::array` tables.
[[nodiscard]] constexpr std::span<ThrusterSpec const> thrusterLayout(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
        case suit::SuitType::k_count:
            return detail::k_light_thrusters;
        case suit::SuitType::k_medium:
            return detail::k_medium_thrusters;
        case suit::SuitType::k_heavy:
            return detail::k_heavy_thrusters;
    }
    return detail::k_light_thrusters;
}

/// \brief Whether a thruster mounted on `side` fires for world thrust direction `t` (unit vector),
///   given the agent's own world-space `right` (unit vector, the ego frame's x axis).
/// \detail `k_none` always fires. `k_left` is off exactly when `dot(-right, t) > 0`; `k_right` is
///   off exactly when `dot(right, t) > 0` -- i.e. the shoulder thruster mounted on the side the
///   agent is thrusting toward turns off, the opposite one turns and fires. `k_down` (boots) is
///   off exactly when `t.z < 0` (thrusting down would need the boot to blow the wrong way). Pure.
[[nodiscard]] constexpr bool thrusterFires(ThrusterSide side, Vec3<double> const& t,
                                           Vec3<double> const& right) {
    switch (side) {
        case ThrusterSide::k_none:
            return true;
        case ThrusterSide::k_left:
            return !(dot(right * -1.0, t) > 0.0);
        case ThrusterSide::k_right:
            return !(dot(right, t) > 0.0);
        case ThrusterSide::k_down:
            return !(t.z < 0.0);
    }
    return true;
}

}  // namespace unbound
