/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/spine_foot.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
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
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render3d {

namespace {

using mp_units::si::unit_symbols::mm;

/// \brief One main trunk's neck, body frame, mm: `lead` where the trunk's drawn tube starts
///   beside its root, `root` the root's point, `tip` the point `k_spine_foot_fillet_length_mm`
///   along the root's tangent.
struct FootNeck {
    Vec3<double> lead{};
    Vec3<double> root{};
    Vec3<double> tip{};
};

/// \brief One tube slot row's root box (`tubeRootSockets`' box, whatever the inset) and its
///   root height `up` (body frame, mm), which decides whether the row has a socket at an inset.
struct RootBox {
    TubeRootSocket box;
    double up;
};

/// \brief What the drawn ridge of one suit adds to the ridge: the necks of its main pods in
///   the order of `suitThrusters` (left twin, then right twin, pair by pair), its rest exhaust
///   columns, the pack's rear plane `rear` (body-frame `forward`, mm), which the stows lie
///   behind, the ridge's bottom `bottom` (`spineRidgeBottomMm`), and the root boxes of its tube
///   slot rows in `k_tube_rows` slot order.
struct FootFillets {
    std::vector<FootNeck> necks;
    std::vector<ExhaustRay> rays;
    double rear;
    double bottom;
    std::vector<RootBox> root_boxes;
};

/// \brief The root box of every tube slot row of `suit`, in `k_tube_rows` slot order, with the
///   pack's rear plane at `rear` (body-frame `forward`, mm).
std::vector<RootBox> buildRootBoxes(suit::SuitType suit, double rear) {
    double const margin = 2.0 * k_pack_shell_mm;
    std::vector<RootBox> boxes;
    for (std::optional<TubeSlotRow> const& row :
         k_tube_rows[static_cast<std::size_t>(suit)].slots) {
        if (!row) continue;
        TubeArmGeometry const& tube = row->right_tube;
        double const x = static_cast<double>(tube.base.right.numerical_value_in(mm));
        double const f = static_cast<double>(tube.base.forward.numerical_value_in(mm));
        double const u = static_cast<double>(tube.base.up.numerical_value_in(mm));
        double const reach = static_cast<double>(tube.radius.numerical_value_in(mm)) + margin;
        boxes.push_back(RootBox{.box = TubeRootSocket{.low = {-(x + reach), rear, u - reach},
                                                      .high = {x + reach, f + reach, u + reach}},
                                .up = u});
    }
    return boxes;
}

/// \brief Whether the tube slot row with its root at height `up` has a socket on `suit`'s ridge
///   at `rear_inset_mm`: the ridge's rear there lies more than 0.5 mm in front of the inset-0
///   rear.
bool rootIsInset(suit::SuitType suit, double up, double rear_inset_mm) {
    return spineRidgeRearMm(suit, up, rear_inset_mm) > spineRidgeRearMm(suit, up, 0.0) + 0.5;
}

/// \brief `from` moved `distance` along `direction`.
Vec3<double> movedAlong(Vec3<double> const& from, Vec3<double> const& direction, double distance) {
    return Vec3<double>{from.x + (distance * direction.x), from.y + (distance * direction.y),
                        from.z + (distance * direction.z)};
}

/// \brief The fillets of `suit`: one neck per main pod of `thrusterRoots(suit)`.
FootFillets buildFootFillets(suit::SuitType suit) {
    FootFillets fillets{
        .necks = {},
        .rays = suitExhaustRays(suit),
        .rear = static_cast<double>(bodyLandmarks(suitGeometry(suit).body_proportions)
                                        .backpack_rear.numerical_value_in(mm)),
        .bottom = spineRidgeBottomMm(suit),
        .root_boxes = {}};
    fillets.root_boxes = buildRootBoxes(suit, fillets.rear);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::span<render::ThrusterRoot const> const roots = render::thrusterRoots(suit);
    for (std::size_t i = 0; i < pods.size() && i < roots.size(); ++i) {
        if (!isMainThruster(pods[i].role)) continue;
        render::ThrusterRoot const& root = roots[i];
        Vec3<double> const point{static_cast<double>(root.point.right.numerical_value_in(mm)),
                                 static_cast<double>(root.point.forward.numerical_value_in(mm)),
                                 static_cast<double>(root.point.up.numerical_value_in(mm))};
        Vec3<double> const lead_direction = render::thrusterLeadDirection(
            root.tangent, Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 1.0, 0.0});
        fillets.necks.push_back(
            FootNeck{.lead = movedAlong(point, lead_direction, render::k_thruster_lead_in_mm),
                     .root = point,
                     .tip = movedAlong(point, root.tangent, k_spine_foot_fillet_length_mm)});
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

/// \brief The exact signed distance (mm) from `p` to the round cone about the segment `from`-`to`:
///   the hull of the sphere of `from_radius` on `from` and the sphere of `to_radius` on `to`.
/// \pre `|to - from| > |from_radius - to_radius|` (neither sphere holds the other).
double roundConeOutsideMm(Vec3<double> const& p, Vec3<double> const& from, Vec3<double> const& to,
                          double from_radius, double to_radius) {
    Vec3<double> const along{to.x - from.x, to.y - from.y, to.z - from.z};
    Vec3<double> const offset{p.x - from.x, p.y - from.y, p.z - from.z};
    double const length_squared = (along.x * along.x) + (along.y * along.y) + (along.z * along.z);
    double const taper = from_radius - to_radius;
    double const slant_squared = length_squared - (taper * taper);
    double const forward = (offset.x * along.x) + (offset.y * along.y) + (offset.z * along.z);
    double const past = forward - length_squared;
    Vec3<double> const across{(offset.x * length_squared) - (along.x * forward),
                              (offset.y * length_squared) - (along.y * forward),
                              (offset.z * length_squared) - (along.z * forward)};
    double const across_squared =
        (across.x * across.x) + (across.y * across.y) + (across.z * across.z);
    double const forward_squared = forward * forward * length_squared;
    double const past_squared = past * past * length_squared;
    double const edge = std::copysign(taper * taper * across_squared, taper);
    if (std::copysign(slant_squared * past_squared, past) > edge) {
        return (std::sqrt(across_squared + past_squared) / length_squared) - to_radius;
    }
    if (std::copysign(slant_squared * forward_squared, forward) < edge) {
        return (std::sqrt(across_squared + forward_squared) / length_squared) - from_radius;
    }
    return ((std::sqrt(across_squared * slant_squared / length_squared) + (forward * taper)) /
            length_squared) -
           from_radius;
}

/// \brief One neck's exact signed distance (mm) at `p`: the nearer of the capsule of
///   `k_spine_foot_neck_radius_mm` about `lead`-`root` and the round cone from that radius on
///   `root` to `k_spine_foot_fillet_radius_mm` on `tip`.
double neckOutsideMm(FootNeck const& neck, Vec3<double> const& p) {
    return std::min(roundConeOutsideMm(p, neck.lead, neck.root, k_spine_foot_neck_radius_mm,
                                       k_spine_foot_neck_radius_mm),
                    roundConeOutsideMm(p, neck.root, neck.tip, k_spine_foot_neck_radius_mm,
                                       k_spine_foot_fillet_radius_mm));
}

/// \brief The necks' union at `p`: each mirror pair by `smin_k`, the pairs folded by `smin_k` in
///   order, `k = k_spine_foot_fillet_blend_mm`.
/// \pre `necks` non-empty, of even size, twins adjacent.
double necksOutsideMm(std::span<FootNeck const> necks, Vec3<double> const& p) {
    double const k = k_spine_foot_fillet_blend_mm;
    auto const pair = [&](std::size_t first) {
        return smoothMin(neckOutsideMm(necks[first], p), neckOutsideMm(necks[first + 1], p), k);
    };
    double united = pair(0);
    for (std::size_t first = 2; first + 1 < necks.size(); first += 2) {
        united = smoothMin(united, pair(first), k);
    }
    return united;
}

/// \brief The exact signed distance (mm) from `p` to `socket`'s box with its edges rounded by
///   `rho`.
/// \pre `0 <= rho <= (high[i] - low[i]) / 2` on every axis.
double roundedBoxOutsideMm(std::array<double, 3> const& p, TubeRootSocket const& socket,
                           double rho) {
    double outer = 0.0;
    double inner = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < 3; ++i) {
        double const centre = (socket.low[i] + socket.high[i]) / 2.0;
        double const half = (socket.high[i] - socket.low[i]) / 2.0;
        double const q = std::fabs(p[i] - centre) - (half - rho);
        outer += std::max(q, 0.0) * std::max(q, 0.0);
        inner = std::max(inner, q);
    }
    return std::sqrt(outer) + std::min(inner, 0.0) - rho;
}

}  // namespace

std::vector<TubeRootSocket> tubeRootSockets(suit::SuitType suit, double rear_inset_mm) {
    std::vector<TubeRootSocket> sockets;
    for (RootBox const& root : cachedFootFillets(suit).root_boxes) {
        if (rootIsInset(suit, root.up, rear_inset_mm)) sockets.push_back(root.box);
    }
    return sockets;
}

double spineRidgeDrawnOutsideMm(suit::SuitType suit, double r, double f, double u,
                                double rear_inset_mm) {
    FootFillets const& fillets = cachedFootFillets(suit);
    double const round = 2.0 * k_pack_shell_mm;
    std::optional<double> carve_at;
    auto const carve = [&] {
        if (!carve_at) {
            carve_at =
                exhaustCarveMm(fillets.rays, Vec3<double>{std::fabs(r), f, u}) + k_pack_cell_mm;
        }
        return *carve_at;
    };
    double ridge = spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm);
    for (RootBox const& root : fillets.root_boxes) {
        double const box = roundedBoxOutsideMm({r, f, u}, root.box, round);
        if (box >= ridge + round || !rootIsInset(suit, root.up, rear_inset_mm)) continue;
        ridge = smoothMin(ridge, smoothMax(box, carve(), round), round);
    }
    if (fillets.necks.empty()) return ridge;
    double const k = k_spine_foot_fillet_blend_mm;
    double const necks = necksOutsideMm(fillets.necks, Vec3<double>{r, f, u});
    if (necks >= ridge + k) return ridge;
    double const carved = smoothMax(necks, carve(), round);
    return std::max(smoothMin(ridge, carved, k),
                    std::min(ridge, std::max({carve(), fillets.rear - f, fillets.bottom - u})));
}

PackBounds spineRidgeDrawnBounds(suit::SuitType suit) {
    PackBounds bounds = spineRidgeBounds(suit);
    double const reach = k_spine_foot_neck_radius_mm + (2.0 * k_spine_foot_fillet_blend_mm);
    for (FootNeck const& neck : cachedFootFillets(suit).necks) {
        for (Vec3<double> const& end : {neck.lead, neck.root, neck.tip}) {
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
