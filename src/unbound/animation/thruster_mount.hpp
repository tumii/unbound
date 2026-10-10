#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

// The mesh-mode thruster mounts: every orb's strut and Y-yoke
// or pan and boss, the arm sockets and the chest-and-pack solid, as exact solids in the body frame
// at rest (`(right, forward, up)`, mm, origin at the feet), for the table's layout or a candidate
// layout of `tools/thruster_layout`. Mounts are drawn only in mesh mode and are no obstacles of the
// firing rule (animation/thruster_firing.hpp): the layout keeps every fired flame off them
// (animation/thruster_layout_check.hpp). Pure; presentation and tooling only.
namespace unbound {

/// \brief A layout under test: body proportions (`packFollowingInnerMains` of the row's body: only
///   `backpack_bottom_up` and `backpack_bottom_half_right` differ from the row), orb layout (the
///   role set and radius of the suit's row) and pan row.
struct ThrusterCandidate {
    BodyProportions body;
    ThrusterLayout layout;
    ThrusterMountRow mounts;
};

/// \brief The table's own candidate: the row's `body_proportions`, its input `.thrusters` layout
///   (`k_suit_geometry_inputs`) and `k_thruster_mount_rows[suit]`. Pure.
/// \pre `suit` valid.
[[nodiscard]] ThrusterCandidate suitThrusterCandidate(suit::SuitType suit);

/// \brief One orb's mount at rest in the body frame (mm, `(right, forward, up)`): `kind`
///   (`thrusterMountKind` of the pod's role), `pod` its index in `derivedThrusters` order, `center`
///   the orb's centre, `axis` (`s`, unit, from the orb toward its support), `anchor` (`A`, where
///   the connector ends in its host), the pan (the spherical shell zone of inner radius
///   `pan_inner_mm`, thickness `pan_thickness_mm` and angular radius `pan_deg` degrees about
///   `axis`; `pan_deg == 0` means no pan, always so for `k_yoked`), the connector (a strut for
///   `k_yoked`, a boss for `k_pan_only`, from `connector[0]` to `connector[1]`, radius
///   `connector_radius_mm`; absent only for a pan-only orb whose pan reaches its host or whose
///   centre is inside it, then `connector_radius_mm` is 0), and for `k_yoked` the fork radius
///   `fork_radius_mm` (`R_f`) and tube radius `fork_tube_mm` (`w_f`), both 0 for `k_pan_only`;
///   `host_kind` the body part the anchor sits in (the pack, the chest or the yoke for a strut, the
///   pack or the shin for a pan-only orb): on every row the anchor, which is the connector's host
///   end `connector[1]`, lies strictly inside that part of `buildBody(c.body)` (the shin of the
///   pod's side), `bodyPartOutsideMm < 0`.
struct ThrusterMount {
    ThrusterMountKind kind = ThrusterMountKind::k_pan_only;
    std::size_t pod = 0;
    std::array<double, 3> center{};
    std::array<double, 3> axis{};
    std::array<double, 3> anchor{};
    double pan_inner_mm = 0.0;
    double pan_thickness_mm = 0.0;
    double pan_deg = 0.0;
    std::optional<std::array<std::array<double, 3>, 2>> connector;
    double connector_radius_mm = 0.0;
    double fork_radius_mm = 0.0;
    double fork_tube_mm = 0.0;
    BodyPartKind host_kind = BodyPartKind::k_backpack;
};

/// \brief The firing jet directions `J_i` of pod `index` at rest, unit, in its bone's axes
///   (`(right, forward, up)` of the body frame at rest): every `thrusterJetDirection(k, side)` of
///   the pod's side whose bit `k` is clear in `thrusterForbiddenMask(role)` and for which
///   `flameObstaclePart(parts, center, radius, d, length)` is empty (centre in mm), ascending in
///   `k`. Other orbs are not obstacles here. With no parts, every allowed jet direction. Pure.
/// \pre `index < pods.size()`; `length >= 0`; the pod's radius > 0.
[[nodiscard]] std::vector<Vec3<double>> thrusterFiringJetDirections(
    std::span<BodyPart const> parts, std::span<ThrusterGeometry const> pods, std::size_t index,
    MilliMeterF64 length);

/// \brief The mounts of candidate `c` on `suit`, one per pod in `derivedThrusters(c.layout)` order,
///   with hosts from `buildBody(c.body)`, pan sizes
///   `c.mounts` and flame length `length` (the drawn flame, render's `k_thruster_flame_length_mm`,
///   which animation cannot name).
/// \pre `c.layout` has the role set and radius of `suit`'s row; every twin `right > 0`;
///   `thrusterMountRowHolds(c.mounts, suit)`; `c.body` keeps R7 (`bodyLandmarks(c.body)
///   .backpack_bottom < backpack_top`); `length >= 0`.
/// \detail For a right pod (centre `c_i`, orb radius `r`, pair `q`), with `t =
///   armorLayout(suit).plate_thickness`, `g1 = k_mount_orb_gap_mm`, `w_f = k_mount_fork_tube_mm`,
///   `L = bodyLandmarks(c.body)`, `n_H(x)` the outward unit gradient of `bodyPartOutsideMm(H, ·)`
///   at `x` (central difference, step 0.5 mm) and `J_i = thrusterFiringJetDirections(
///   buildBody(c.body), derivedThrusters(c.layout) (its first thrusterEntries), i, length)`:
///   - `k_yoked` (`thrusterMountKind(role)`): no pan (`pan_deg`, `pan_inner_mm`,
///     `pan_thickness_mm` 0); `R_f = r + g1 + w_f`, `w_s = k_mount_strut_share * r`.
///     - `k_shoulder` (down and inward, raised toward horizontal inward until
///       no fired shoulder flame meets it): the ray from `c_i` along `d_k = unit(-cos φ, 0.05 k,
///       -sin φ)`, `φ = c.mounts.strut_deg[q]` degrees below horizontal inward in the back view,
///       sampled every 1 mm from `R_f + w_f` (the fork apex, so the anchor never sits on the
///       centre) up to 600 mm, for the smallest `k = 0..80` that meets the pack, the chest or the
///       yoke of `buildBody(c.body)` (`bodyPartOutsideMm <= 0`); with `P` that first point and
///       `H` the part it met, `anchor = P + w_s d_k` (one strut radius into the host). When no ray
///       meets one (not the case on any row) the shoulder takes the edge rule below.
///     - `k_waist` (and a shoulder whose rays all miss), the edge rule: `H` the pack part
///       (`k_backpack` of `buildBody(c.body)`); `E` the pack's right side edge, the segment from
///       `(backpack_bottom_half_right, L.backpack_forward, L.backpack_bottom)` to
///       `(backpack_top_half_right, L.backpack_forward, L.backpack_top)`; samples `P_k = E(k /
///       64)`, `k = 0..64`; the chosen `P` maximises `min over d in J_i of angle(unit(P_k - c_i),
///       d)`; ties within 1e-9 rad go to the smaller `|P_k - c_i|`, then the smaller `k`; an empty
///       `J_i` takes the `P_k` nearest `c_i` (ties to the smaller `k`); `anchor = P - w_s n_H(P)`.
///     Either way `axis = unit(anchor - c_i)`; the strut from the fork apex `c_i + axis (R_f +
///     w_f)` (`connector[0]`) to `anchor` (`connector[1]`), radius `w_s`; `fork_radius_mm = R_f`,
///     `fork_tube_mm = w_f`; `host_kind` the kind of `H`.
///   - `k_pan_only`: `H` the pack part for the main roles, the drawn `k_shin` of the pod's side for
///     the foot roles; `d = bodyPartOutsideMm(H, c_i)`; `axis = -n_H(c_i)`; `anchor = c_i + axis
///     (d + 2)`; `pan_inner_mm = R_p = r + k_mount_pan_only_gap_mm`, `pan_thickness_mm = t`,
///     `pan_deg = c.mounts.pan_deg[q]`. Boss (radius `k_mount_boss_share * r`), none when `d <= 0`;
///     else with a pan (`pan_deg > 0`) from `c_i + axis (R_p + t / 2)` to `anchor` exactly when
///     `|anchor - c_i| > R_p + t - 2`; without a pan always, from `c_i + axis r / 2` to `anchor`;
///     `host_kind` the kind of `H`.
///   A left pod's mount is its right twin's with `pod` its own index and every point and the axis
///   mirrored across `right == 0`. Contracts: `axis` unit; an edge-rule anchor within
///   `connector_radius_mm` (1e-6) of the chosen `E` point; a shoulder anchor `w_s` past the ray's
///   first point in its host; a pan-only anchor 2 mm inside its host
///   along its nearest-point direction (1e-3). Pure, deterministic.
/// \todo ISSUE 26-09-29-04 Fix thruster pod, strut and back layout
/// \todo ISSUE 26-10-01-15 Thruster pods/flames pass through arms and guns
/// \todo ISSUE 26-10-05-01 Thruster/pack/carrier measured residuals
[[nodiscard]] std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit,
                                                        ThrusterCandidate const& c,
                                                        MilliMeterF64 length);

/// \brief `thrusterMounts(suit, suitThrusterCandidate(suit), length)`.
/// \pre `suit` valid; `length >= 0`.
[[nodiscard]] std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit, MilliMeterF64 length);

/// \brief Signed exact distance (mm, negative inside) from body-frame point `(r, f, u)` to the
///   static solids of `mount`: the minimum over the pan (none when `pan_deg == 0`), the shell zone
///   `{x : pan_inner <= |x - center| <= pan_inner + pan_thickness, angle(x - center, axis) <=
///   pan_deg}` (0 on its inner and outer sphere and on its rim cone), and the connector, the
///   capsule of `connector_radius_mm` about its segment (segment distance minus radius); +infinity
///   when it has neither. The yoke is not static (`yokeOutsideMm`). Mirroring `mount` and the
///   point across `right == 0` keeps the value. Pure.
/// \pre `mount` from `thrusterMounts`.
[[nodiscard]] double mountOutsideMm(ThrusterMount const& mount, double r, double f, double u);

/// \brief The exact Euclidean distance (mm) from body-frame point `(r, f, up)` to the part of
///   `mount`'s connector capsule that lies outside the ball of radius `ball` about `mount.center`
///   (the closed set `{x in the capsule : |x - center| >= ball}`): 0 at or inside that set,
///   +infinity without a connector. The connector's axis runs along `mount.axis` through the
///   centre (every connector of `thrusterMounts` does), so the set is a solid of revolution whose
///   half profile is the capsule's stadium less the disc of radius `ball`; its nearest point to a
///   point outside it is the stadium's nearest boundary point when that lies outside the ball, the
///   radial projection onto the ball's circle when that lies in the stadium, or a point where the
///   circle crosses the stadium's boundary, whichever is nearest. Used for a firing orb's own
///   connector with `ball` its orb radius (`thrusterFiredFlameHits`). Mirror-invariant. Pure.
/// \pre `mount` from `thrusterMounts`; `ball > 0`.
[[nodiscard]] double connectorOutsideBallMm(ThrusterMount const& mount, double ball, double r,
                                            double f, double up);

/// \brief The pivot axis of a yoke for orb axis `orb_axis`: `unit(cross(axis, orb_axis))`; when
///   that cross product is shorter than `sin 5°`, `unit(cross(axis, bone_up))`, or
///   `unit(cross(axis, bone_right))` when `axis` is within 5° of `bone_up` or of `-bone_up`. Unit
///   and orthogonal to `axis` in every case. Pure.
/// \pre `axis`, `orb_axis`, `bone_up`, `bone_right` unit; `bone_up ⊥ bone_right`.
[[nodiscard]] Vec3<double> yokePivotAxis(Vec3<double> const& axis, Vec3<double> const& orb_axis,
                                         Vec3<double> const& bone_up,
                                         Vec3<double> const& bone_right);

/// \brief How far body-frame point `(r, f, u)` (mm) lies outside the yoke of the `k_yoked`
///   `mount` posed with unit pivot axis `pivot` (orthogonal to `mount.axis`): the minimum of the
///   half-ring tube `{c + R_f (cos θ pivot + sin θ axis) : θ ∈ [0, π]}` of radius `w_f` (exact:
///   the distance to that arc minus `w_f`) and the two pivot balls of radius `3 w_f / 2` about `c
///   ± R_f pivot` (`c = mount.center`, `R_f = mount.fork_radius_mm`, `w_f =
///   mount.fork_tube_mm`). Negative inside. Pure.
/// \pre `mount.kind == k_yoked`; `pivot` unit and orthogonal to `mount.axis`.
[[nodiscard]] double yokeOutsideMm(ThrusterMount const& mount, Vec3<double> const& pivot, double r,
                                   double f, double u);

/// \brief The radius (mm) of the ball about a yoked orb's centre that holds its yoke at every
///   pivot: `mount.fork_radius_mm + 1.5 mount.fork_tube_mm` (`R_f + 1.5 w_f`). Pure.
/// \pre `mount.kind == k_yoked`.
[[nodiscard]] double yokeBoundMm(ThrusterMount const& mount);

/// \brief One arm socket: the root `root` (body frame, mm) of an arm on the pack and the arm's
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
///   (into the pack; so on every row the cup's bottom, the axis point below, lies strictly inside
///   `integratedPackPart(suit)`) whose profile is the polygon through
///   the axis point `k_socket_depth_share[0] j` below the root, the circles `k` (`k = 0, 1, 2`)
///   `k_socket_depth_share[k] j` below the root of radius `k_socket_radius_share[k] j +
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
