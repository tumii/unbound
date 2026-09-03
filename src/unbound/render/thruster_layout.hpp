#pragma once

#include <cstdint>
#include <span>

#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/suit.hpp"

// Per-suit thruster placement/flame-count/off-axis table (PLAN-jetpack-blast.md Phase B): pure
// data plus the one small geometric predicate (thrusterFires) that reads it, apart from the
// submission code in entity_effects.cpp -- a neutral consumer can name the layout without pulling
// in EntityRenderer.
namespace unbound::render {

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
    unbound::Vec3<double> offset_fraction;
    double radius_fraction = 0.0;
    int flames = 0;
    ThrusterSide side = ThrusterSide::k_none;
};

/// \brief The thrusters of `suit`, in the plan's table order (back first, then shoulder left/
///   right, then -- medium and heavy only -- boot left/right).
/// \detail Counts: light 3, medium 5, heavy 5. The sum of `flames` over the returned span is
///   `2 * thrusterCount()` of that suit's own CSV thruster count (4/8/16 flames for the CSV's
///   2/4/8 thrusters). The first entry is always the back thruster (`side == k_none`).
[[nodiscard]] std::span<ThrusterSpec const> thrusterLayout(unbound::SuitType suit);

/// \brief Whether a thruster mounted on `side` fires for world thrust direction `t` (unit vector),
///   given the agent's own world-space `right` (unit vector, the ego frame's x axis).
/// \detail `k_none` always fires. `k_left` is off exactly when `dot(-right, t) > 0`; `k_right` is
///   off exactly when `dot(right, t) > 0` -- i.e. the shoulder thruster mounted on the side the
///   agent is thrusting toward turns off, the opposite one turns and fires. `k_down` (boots) is
///   off exactly when `t.z < 0` (thrusting down would need the boot to blow the wrong way). Pure.
[[nodiscard]] bool thrusterFires(ThrusterSide side, unbound::Vec3<double> const& t,
                                 unbound::Vec3<double> const& right);

}  // namespace unbound::render
