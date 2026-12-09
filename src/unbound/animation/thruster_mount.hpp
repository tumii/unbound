/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

// The mesh-mode thruster mounts: every orb's stalk, the arm sockets and the chest-and-pack solid,
// as exact solids in the body frame at rest (`(right, forward, up)`, mm, origin at the feet).
// Mounts are drawn only in mesh mode. Stalks, sockets and the pack body are never obstacles of the
// firing rule (animation/thruster_firing.hpp); stalks and sockets are no obstacle of any layout
// check, and the pack body is only measured against the flames (animation/pack_shell.hpp). Pure;
// presentation only.
namespace unbound {

/// \brief One orb's stalk at rest in the body frame (mm, `(right, forward, up)`): a tube of radius
///   `radius_mm` from `from` (the orb centre) to `to` (its anchor inside the host). `pod` is the
///   orb's index in `suitThrusters` order. Drawn in mesh mode only; never an obstacle.
struct ThrusterStalk {
    std::size_t pod = 0;
    std::array<double, 3> from{};
    std::array<double, 3> to{};
    double radius_mm = 0.0;
};

/// \brief One stalk per orb of `suitThrusters(suit)`, in that order: `pod` its index, `from` the
///   orb centre, `radius_mm = k_thruster_stalk_radius_share * radius` (the orb's ball radius), `to`
///   by role: the four main roles and `k_waist` `(0, 0, centre.up)` (the body axis at the orb's
///   height); `k_shoulder` `(σ shoulder_half_width, 0, shoulder_up)` (the drawn shoulder joint
///   centre of its side); the heel roles `(σ hip_half_width, foot_forward, inflation +
///   foot_half.up)` (the core foot box's centre on the orb's side, inside the drawn foot); `σ` the
///   sign of the orb's `right`, proportions the suit row's `body_proportions`. Mirror pairs give
///   mirrored stalks (`right` negated, the rest equal). Every `to` lies strictly inside the drawn
///   body (`bodyPartOutsideMm < 0` for some part of `suitBody(suit)`). Pure.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-10-03 Thruster layout: heavy backpedal, shoulder stalk
/// length, lean shots
[[nodiscard]] std::vector<ThrusterStalk> thrusterStalks(suit::SuitType suit);

/// \brief One arm socket: the root `root` (body frame, mm) of an arm on the yoke and the arm's
///   joint radius `joint_radius_mm` (`segment_radius * k_arm_elbow_joint_radius_scale`).
struct ArmSocket {
    std::array<double, 3> root{};
    double joint_radius_mm = 0.0;
};

/// \brief The arm sockets of `suit`: the utility arm's root `suitGeometry(suit).arm.root` with its
///   `segment_radius`, then on a suit with a large arm (`carriers.large_arm.segment_count > 0`)
///   `carriers.large_arm.root` (the utility root's mirror twin) with its `segment_radius`. They
///   follow `arm.root` when it moves. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ArmSocket> armSockets(suit::SuitType suit);

/// \brief How far body-frame point `(r, f, u)` lies outside the cup under `socket`: the solid of
///   revolution about the vertical line through `socket.root` moved `k_socket_sink_mm` forward
///   (toward the body; on every suit the cup's bottom, the deepest axis point below, lies inside
///   the drawn `k_yoke`, `integratedPackPart(suit)` or the pack body (`packBodyOutsideMm`,
///   animation/pack_shell.hpp; the boss holds the light's and the medium's)) whose profile is the
///   polygon through the axis point `k_socket_depth_share[0] j` below the root, the circles `k` (`k
///   = 0, 1, 2`) `k_socket_depth_share[k] j` below the root of radius `k_socket_radius_share[k] j +
///   k_socket_radius_extra_mm[k]`, and the axis point `k_socket_depth_share[2] j` below the root
///   (`j = socket.joint_radius_mm`): exact signed distance, negative inside. Pure.
/// \pre `socket.joint_radius_mm > 0`.
[[nodiscard]] double armSocketOutsideMm(ArmSocket const& socket, double r, double f, double u);

/// \brief The integrated pack of proportions `body`: the pack part (`buildBody(body)`'s
///   `k_backpack`) with its front face moved forward by `δ`, the smallest even whole millimetre
///   count at least `drawnInflation(k_chest, body.inflation) + 1` (so the box stays in whole
///   millimetres): `a.forward + δ / 2`, `half_extents.forward + δ / 2`, every other field
///   unchanged; so the back face is unchanged. Pure.
[[nodiscard]] BodyPart integratedPackPart(BodyProportions const& body);

/// \brief `integratedPackPart(suitGeometry(suit).body_proportions)`. \pre `suit` valid.
[[nodiscard]] BodyPart integratedPackPart(suit::SuitType suit);

/// \brief The fillet depth (mm) of `chestBaseOutsideMm`: `k_pack_blend_share *
///   drawnInflation(k_chest, inflation)` of the suit's row. Pure. \pre `suit` valid.
[[nodiscard]] double packBlendMm(suit::SuitType suit);

/// \brief The mesh-mode chest-and-pack solid of `suit` with the pack of proportions `body`:
///   `smin(f, g, k) = min(f, g) - max(k - |f - g|, 0)^2 / (4 k)` with `f = undersuitOutsideMm(suit,
///   chest, ·)` (the `k_chest` part's index), `g = bodyPartOutsideMm(integratedPackPart(body), ·)`,
///   `k = packBlendMm(suit)`. Negative inside. Every point inside (or on) the integrated pack or
///   the chest undersuit is inside (`<= 0`); the value is never below `min(f, g) - k / 4`. Pure.
/// \pre `suit` valid; `body` differs from the row's only in the pack fields.
[[nodiscard]] double chestBaseOutsideMm(suit::SuitType suit, BodyProportions const& body, double r,
                                        double f, double u);

/// \brief `chestBaseOutsideMm(suit, suitGeometry(suit).body_proportions, r, f, u)`.
/// \pre `suit` valid.
[[nodiscard]] double chestBaseOutsideMm(suit::SuitType suit, double r, double f, double u);

}  // namespace unbound
