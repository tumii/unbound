#include "src/unbound/render/spine_foot.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound::render3d {

namespace {

using mp_units::si::unit_symbols::mm;

/// \brief A fillet capsule's axis: from a main root's point `from` to `to`, body frame, mm.
struct FilletAxis {
    Vec3<double> from{};
    Vec3<double> to{};
};

/// \brief What the drawn ridge of one suit adds to the ridge: the fillet axes of its main pods in
///   the order of `suitThrusters` (left twin, then right twin, pair by pair), its rest exhaust
///   columns, the pack's rear plane `rear` (body-frame `forward`, mm), which the stows lie
///   behind, and the ridge's bottom `bottom` (`spineRidgeBottomMm`).
struct FootFillets {
    std::vector<FilletAxis> axes;
    std::vector<ExhaustRay> rays;
    double rear;
    double bottom;
};

/// \brief The fillets of `suit`: one axis per main pod of `thrusterRoots(suit)`.
FootFillets buildFootFillets(suit::SuitType suit) {
    FootFillets fillets{
        .axes = {},
        .rays = suitExhaustRays(suit),
        .rear = static_cast<double>(bodyLandmarks(suitGeometry(suit).body_proportions)
                                        .backpack_rear.numerical_value_in(mm)),
        .bottom = spineRidgeBottomMm(suit)};
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::span<render::ThrusterRoot const> const roots = render::thrusterRoots(suit);
    for (std::size_t i = 0; i < pods.size() && i < roots.size(); ++i) {
        if (!isMainThruster(pods[i].role)) continue;
        render::ThrusterRoot const& root = roots[i];
        Vec3<double> const from{static_cast<double>(root.point.right.numerical_value_in(mm)),
                                static_cast<double>(root.point.forward.numerical_value_in(mm)),
                                static_cast<double>(root.point.up.numerical_value_in(mm))};
        fillets.axes.push_back(FilletAxis{
            .from = from,
            .to = Vec3<double>{from.x + (k_spine_foot_fillet_length_mm * root.tangent.x),
                               from.y + (k_spine_foot_fillet_length_mm * root.tangent.y),
                               from.z + (k_spine_foot_fillet_length_mm * root.tangent.z)}});
    }
    return fillets;
}

/// \brief The fillets of `suit`, built once.
FootFillets const& cachedFootFillets(suit::SuitType suit) {
    static std::array<FootFillets, static_cast<std::size_t>(suit::SuitType::k_count)> const
        k_fillets{buildFootFillets(suit::SuitType::k_light),
                  buildFootFillets(suit::SuitType::k_medium),
                  buildFootFillets(suit::SuitType::k_heavy)};
    return k_fillets[static_cast<std::size_t>(suit)];
}

/// \brief `smin_k(a, b)` as render/pack_ridge.hpp; `k > 0`.
double smoothMin(double a, double b, double k) {
    double const blend = std::max(k - std::fabs(a - b), 0.0);
    return std::min(a, b) - ((blend * blend) / (4.0 * k));
}

/// \brief `smax_k(a, b) = -smin_k(-a, -b)`; `k > 0`.
double smoothMax(double a, double b, double k) { return -smoothMin(-a, -b, k); }

/// \brief The exact signed distance (mm) from `(r, f, u)` to the capsule of radius
///   `k_spine_foot_fillet_radius_mm` about `axis`.
double capsuleOutsideMm(FilletAxis const& axis, double r, double f, double u) {
    double const along_r = axis.to.x - axis.from.x;
    double const along_f = axis.to.y - axis.from.y;
    double const along_u = axis.to.z - axis.from.z;
    double const from_r = r - axis.from.x;
    double const from_f = f - axis.from.y;
    double const from_u = u - axis.from.z;
    double const length_squared = (along_r * along_r) + (along_f * along_f) + (along_u * along_u);
    double const share = std::clamp(
        ((from_r * along_r) + (from_f * along_f) + (from_u * along_u)) / length_squared, 0.0, 1.0);
    return std::hypot(from_r - (share * along_r), from_f - (share * along_f),
                      from_u - (share * along_u)) -
           k_spine_foot_fillet_radius_mm;
}

/// \brief The fillet capsules' union at `(r, f, u)`: each mirror pair by `smin_k`, the pairs
///   folded by `smin_k` in order, `k = k_spine_foot_fillet_blend_mm`.
/// \pre `axes` non-empty, of even size, twins adjacent.
double capsulesOutsideMm(std::span<FilletAxis const> axes, double r, double f, double u) {
    double const k = k_spine_foot_fillet_blend_mm;
    auto const pair = [&](std::size_t first) {
        return smoothMin(capsuleOutsideMm(axes[first], r, f, u),
                         capsuleOutsideMm(axes[first + 1], r, f, u), k);
    };
    double capsules = pair(0);
    for (std::size_t first = 2; first + 1 < axes.size(); first += 2) {
        capsules = smoothMin(capsules, pair(first), k);
    }
    return capsules;
}

}  // namespace

double spineRidgeDrawnOutsideMm(suit::SuitType suit, double r, double f, double u,
                                double rear_inset_mm) {
    double const ridge = spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm);
    FootFillets const& fillets = cachedFootFillets(suit);
    if (fillets.axes.empty()) return ridge;
    double const k = k_spine_foot_fillet_blend_mm;
    double const capsules = capsulesOutsideMm(fillets.axes, r, f, u);
    if (capsules >= ridge + k) return ridge;
    double const carve =
        exhaustCarveMm(fillets.rays, Vec3<double>{std::fabs(r), f, u}) + k_pack_cell_mm;
    double const carved = smoothMax(capsules, carve, 2.0 * k_pack_shell_mm);
    return std::max(smoothMin(ridge, carved, k),
                    std::min(ridge, std::max({carve, fillets.rear - f, fillets.bottom - u})));
}

PackBounds spineRidgeDrawnBounds(suit::SuitType suit) {
    PackBounds bounds = spineRidgeBounds(suit);
    double const reach = k_spine_foot_fillet_radius_mm + (2.0 * k_spine_foot_fillet_blend_mm);
    for (FilletAxis const& axis : cachedFootFillets(suit).axes) {
        for (Vec3<double> const& end : {axis.from, axis.to}) {
            std::array<double, 3> const point{end.x, end.y, end.z};
            for (std::size_t i = 0; i < 3; ++i) {
                bounds.low[i] = std::min(bounds.low[i], point[i] - reach);
                bounds.high[i] = std::max(bounds.high[i], point[i] + reach);
            }
        }
    }
    return bounds;
}

EntityMeshData buildDrawnSpineRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint,
                                        double rear_inset_mm) {
    PackBounds bounds = spineRidgeDrawnBounds(suit);
    bounds.low[2] = std::min(bounds.low[2], spineRidgeBottomMm(suit) - (2.0 * k_pack_cell_mm));
    return buildPackSurfaceMesh(
        bounds,
        [suit, rear_inset_mm](double r, double f, double u) {
            return spineRidgeDrawnOutsideMm(suit, r, f, u, rear_inset_mm);
        },
        chest_joint);
}

}  // namespace unbound::render3d
