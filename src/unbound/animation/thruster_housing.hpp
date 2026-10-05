#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/core/vec3.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The solid that carries a suit's thruster pods (PLAN-thruster-housings): a recessed collar for
// every embedded pod, a gimbal yoke for every holder pod, as a signed-distance function in the
// body frame at rest (`(x, y, z) = (right, forward, up)`, mm). Read by `exhaustClearsBody`
// (thruster_firing.hpp: housings are obstacles on a flame's axis) and by render/suit_mesh.hpp
// (`buildThrusterHousing` meshes its zero set). Pure; never read by the simulation.
namespace unbound {

/// \brief How a pod is carried: `k_embedded` (half sunk in a recessed collar on its mount) for
///   `k_main`, `k_boot_shin`, `k_boot_ankle`; `k_holder` (a gimbal yoke from the pack) for
///   `k_shoulder`, `k_shoulder_top`, `k_shoulder_flank`.
enum class ThrusterHousingKind : U8 { k_embedded, k_holder };

/// \brief The housing kind of `role` (see `ThrusterHousingKind`). Total over `ThrusterRole`.
[[nodiscard]] ThrusterHousingKind thrusterHousingKind(ThrusterRole role);

/// \brief One pod's housing component, resolved from the suit's tables (body frame, rest pose,
///   mm): the pod's index in `suitThrusters(suit)`, its kind, centre `c`, ball radius `r`, idle
///   axis `n = thrusterIdleAxis(role, side)`, and for an embedded pod whose centre lies outside its
///   mount the bridge's inner end (`bridge_end`, empty otherwise).
struct ThrusterHousingComponent {
    std::size_t pod = 0;
    ThrusterHousingKind kind = ThrusterHousingKind::k_embedded;
    Vec3<double> center;
    double radius = 0.0;
    Vec3<double> axis;
    std::optional<Vec3<double>> bridge_end;
};

/// \brief A housing solid ready to evaluate: its components in suit order and an axis-aligned box
///   `[low, high]` (body frame, mm) outside which the solid has no point. With no component the
///   box is inverted (`low` > `high` on every axis).
struct ThrusterHousingSolid {
    std::vector<ThrusterHousingComponent> components;
    Vec3<double> low;
    Vec3<double> high;
};

/// \brief The housing solid of `suit`'s pods at rest: every pod of `suitThrusters(suit)` when
///   `bone` is `nullopt`, else the pods whose `thrusterBone` is `bone`; no component when no pod
///   rides `bone`.
/// \pre `suit` valid.
/// \detail Per pod (centre `c`, radius `r`, `n = thrusterIdleAxis(role, side)`), in suit order:
///   the kind `thrusterHousingKind(role)`; for `k_embedded`, `o = bodyPartOutsideMm(M, c)` with
///   `M` the part of `suitBody(suit)` on the pod's bone (`bodyPartBones(kind, side).bone ==
///   thrusterBone(pod)`) with the smallest `bodyPartOutsideMm(part, c)` (the first in body order
///   on a tie); when `o > 0`, `bridge_end = c + u * min(|q - c|, o + k_housing_mount_overlap_share
///   * r)` with `q` the point of `M`'s core closest to `c` (its segment `a`-`b` for a capsule or
///   cylinder, its centre `a` for a sphere, ellipsoid or box) and `u` the unit direction from `c`
///   to `q` (no bridge when `q == c`). The box: the union of each component's box (the collar's end
///   points `c` and `c - k_housing_collar_depth_share r n` grown by `k_housing_collar_share r`; the
///   bridge's end points grown by `k_housing_bridge_share r`; the yoke's bosses and base points
///   grown by `max(k_yoke_boss_share, k_yoke_arm_share) r`), each grown further by
///   `k_housing_blend_share r`.
///   Pure, deterministic.
[[nodiscard]] ThrusterHousingSolid thrusterHousingSolid(suit::SuitType suit,
                                                        std::optional<Bone> bone);

/// \brief Signed distance (mm, negative inside) of the body-frame point `p` from `solid`;
///   `+infinity` when `solid` has no component.
/// \pre `p` finite; `solid` is `thrusterHousingSolid(...)`'s result.
/// \detail Per component (centre `c`, radius `r`, axis `n`):
///   - `k_embedded`: `E = max(min(C, B), (p - c) . n)` with `C` the exact distance from the capped
///     cylinder about the segment from `c - k_housing_collar_depth_share r n` to `c` of radius
///     `k_housing_collar_share r`, and `B` the distance from the capsule of radius
///     `k_housing_bridge_share r` from `c` to `bridge_end` (`+infinity` without a bridge);
///   - `k_holder`, `a = (0, 1, 0)`, bosses `b+- = c +- k_yoke_reach_share r a`, base points
///     `q+- = b+- - k_yoke_base_share r n`: `Y` the minimum of the distances from the balls of
///     radius `k_yoke_boss_share r` about `b+` and `b-` and from the capsules of radius
///     `k_yoke_arm_share r` along `b+ q+`, `b- q-` and `q- q+`.
///   The components are smooth-unioned with `smin(d1, d2) = min(d1, d2) - h^2 k / 4`, `h =
///   max(k - |d1 - d2|, 0) / k`, `k = k_housing_blend_share r` (the `r` of the component being
///   added), folded in suit order, where a mirror pair (pods `2q` and `2q + 1`, both in the solid)
///   is first smooth-unioned with itself and then into the running result (so the fold is
///   mirror-symmetric). Last, every recess is removed: `d = max(d, k_housing_recess_share r_j -
///   |p - c_j|)` for every component `j`. A Lipschitz bound, not an exact distance near blends and
///   cuts: `|d(p) - d(q)| <= |p - q|`. `d(p) > 0` for every `p` outside `[solid.low,
///   solid.high]`. Pure, deterministic.
[[nodiscard]] double thrusterHousingDistance(ThrusterHousingSolid const& solid,
                                             Vec3<double> const& p);

/// \brief Signed distance (mm, negative inside) of the body-frame point `p` from the housing
///   solid of `suit`'s pods at rest: every pod when `bone` is `nullopt`, else the pods whose
///   `thrusterBone` is `bone`. `thrusterHousingDistance(thrusterHousingSolid(suit, bone), p)`;
///   `+infinity` when no pod rides `bone`.
/// \pre `suit` valid; `p` finite.
/// \detail The solid: per pod (centre `c`, radius `r`, `n = thrusterIdleAxis(role, side)`) the
///   embedded component (a collar about `c + t n`, `t` in `[-k_housing_collar_depth_share r, 0]`,
///   radius `k_housing_collar_share r`; plus, when the pod's centre is outside its mount, a bridge
///   capsule of radius `k_housing_bridge_share r` ending `k_housing_mount_overlap_share r` inside
///   the mount; all cut to `(p - c) . n <= 0`) or the yoke (bosses of radius `k_yoke_boss_share r`
///   at `c +- k_yoke_reach_share r (0, 1, 0)`, arms and base of radius `k_yoke_arm_share r` to
///   `k_yoke_base_share r` behind them along `-n`), smooth-unioned in suit order with width
///   `k_housing_blend_share r`, then every recess ball `|p - c| < k_housing_recess_share r` of
///   the same pod set removed. Consequences the tests may rely on: `> 0` (outside) for every
///   `p` within `k_housing_recess_share r` of a pod centre of the set; `> 0` for every `p` with
///   `(p - c) . n > 0` within `k_housing_collar_share r` of an embedded pod's axis line, unless
///   another component of the set is there (`< 0` on the lip ring of an isolated embedded pod,
///   e.g. at `c - 0.01 r n + 1.25 r u` for `u` perpendicular to `n`); `< 0` at an isolated holder
///   pod's boss centres `c +- k_yoke_reach_share r (0, 1, 0)`; `> 0` farther than
///   `(k_housing_collar_share + k_housing_collar_depth_share + k_housing_blend_share) r` plus the
///   bridge length from every pod centre of the set. A Lipschitz bound, not an exact distance,
///   near blends: `|d(p) - d(q)| <= |p - q|` holds. Mirror-symmetric: `d` at `p` equals `d` at
///   `p` with `right` negated (with `bone` mapped to its mirror shin). Pure, deterministic.
[[nodiscard]] double thrusterHousingDistance(suit::SuitType suit, Vec3<double> const& p,
                                             std::optional<Bone> bone);

}  // namespace unbound
