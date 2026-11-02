#include "src/unbound/render/pack_ridge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {

namespace {

/// \brief The stow floor of `suit`: the body-frame height the ridge is cut at (mm).
double ridgeFloorMm(suit::SuitType suit) {
    return static_cast<double>(suitGeometry(suit).stow_floor_up.numerical_value_in(mm));
}

/// \brief `smax_k(a, b) = -smin_k(-a, -b)`; `k > 0`.
double smoothMax(double a, double b, double k) {
    double const blend = std::max(k - std::fabs(a - b), 0.0);
    return std::max(a, b) + ((blend * blend) / (4.0 * k));
}

/// \brief `smin_k(a, b)` as animation/pack_shell.hpp; `k > 0`.
double smoothMin(double a, double b, double k) { return -smoothMax(-a, -b, k); }

/// \brief What the spine ridge of one suit reads from its rows, in mm.
/// \detail `pedestal_half_width` is the socket boss's half width on the ridge, empty without a
///   socket root on it.
struct SpineModel {
    double floor_up = 0.0;
    double top_up = 0.0;
    double top_half_width = 0.0;
    double back_at_top = 0.0;
    double back_at_floor = 0.0;
    double rear = 0.0;
    std::optional<double> pedestal_half_width;
    std::vector<ExhaustRay> rays;
};

/// \brief The double value of a millimetre quantity.
double mmOf(MilliMeterI32 value) { return static_cast<double>(value.numerical_value_in(mm)); }

/// \brief Reads the spine ridge's rows of `suit`.
SpineModel buildSpineModel(suit::SuitType suit) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    BodyLandmarks const l = bodyLandmarks(p);
    SpineModel model{
        .floor_up = ridgeFloorMm(suit),
        .top_up = mmOf(l.backpack_top),
        .top_half_width = k_spine_ridge_width_share * mmOf(bodySilhouette(p).chest),
        .back_at_top = -mmOf(torsoHalfForwardAt(p, l.backpack_top)),
        .back_at_floor = -mmOf(torsoHalfForwardAt(p, suitGeometry(suit).stow_floor_up)),
        .rear = mmOf(l.backpack_rear),
        .pedestal_half_width = std::nullopt,
        .rays = suitExhaustRays(suit),
    };
    for (ArmSocket const& socket : armSockets(suit)) {
        if (std::fabs(socket.root[0]) >= model.top_half_width) continue;
        double const half_width = (k_socket_radius_share[2] * socket.joint_radius_mm) +
                                  k_socket_radius_extra_mm[2] + k_pack_shell_mm;
        model.pedestal_half_width = std::max(model.pedestal_half_width.value_or(0.0), half_width);
    }
    return model;
}

/// \brief The spine model of `suit`, built once per suit.
SpineModel const& cachedSpineModel(suit::SuitType suit) {
    static std::array<SpineModel, static_cast<std::size_t>(suit::SuitType::k_count)> const k_models{
        buildSpineModel(suit::SuitType::k_light), buildSpineModel(suit::SuitType::k_medium),
        buildSpineModel(suit::SuitType::k_heavy)};
    return k_models[static_cast<std::size_t>(suit)];
}

/// \brief The share of the ridge's height above `up`: 0 at and above the top, 1 at and below the
///   floor.
double spineShare(SpineModel const& model, double up) {
    return std::clamp((model.top_up - up) / (model.top_up - model.floor_up), 0.0, 1.0);
}

/// \brief `spineRidgeHalfWidthMm` at share `x`.
double spineHalfWidth(SpineModel const& model, double x) {
    return model.top_half_width * (1.0 - (x / 2.0));
}

/// \brief `spineRidgeRearMm` at share `x`.
double spineRear(SpineModel const& model, double x) {
    double const eased =
        std::clamp((x - k_spine_ridge_knee_share) / (1.0 - k_spine_ridge_knee_share), 0.0, 1.0);
    return model.rear +
           ((model.back_at_floor - model.rear) * eased * eased * (3.0 - (2.0 * eased)));
}

}  // namespace

double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return smoothMax(packBodyOutsideMm(suit, r, f, u), ridgeFloorMm(suit) - u,
                     2.0 * k_pack_shell_mm);
}

EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint) {
    PackBounds bounds = packShellBounds(suit);
    bounds.low[2] = ridgeFloorMm(suit) - (2.0 * k_pack_cell_mm);
    return buildPackSurfaceMesh(
        bounds, [suit](double r, double f, double u) { return packRidgeOutsideMm(suit, r, f, u); },
        chest_joint);
}

double spineRidgeHalfWidthMm(suit::SuitType suit, double up) {
    SpineModel const& model = cachedSpineModel(suit);
    return spineHalfWidth(model, spineShare(model, up));
}

double spineRidgeRearMm(suit::SuitType suit, double up) {
    SpineModel const& model = cachedSpineModel(suit);
    return spineRear(model, spineShare(model, up));
}

double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u) {
    SpineModel const& model = cachedSpineModel(suit);
    double const t = k_pack_shell_mm;
    double const side = std::fabs(r);
    double const x = spineShare(model, u);
    double const half_width = spineHalfWidth(model, x);
    double const front =
        model.back_at_top + ((model.back_at_floor - model.back_at_top) * x) + k_spine_ridge_sink_mm;
    double const depth = front - spineRear(model, x);
    double solid = 0.0;
    if (!model.pedestal_half_width.has_value()) {
        double const crown_height = k_spine_ridge_crown_share * model.top_half_width;
        double const above = std::max(u - (model.top_up - crown_height), 0.0) / crown_height;
        double const ellipse = (std::hypot(side / half_width, (front - f) / depth, above) - 1.0) *
                               std::min({half_width, depth, crown_height});
        solid = smoothMax(ellipse, f - front, t);
    } else {
        double const ellipse = (std::hypot(side / half_width, (front - f) / depth) - 1.0) *
                               std::min(half_width, depth);
        solid = smoothMax(smoothMax(ellipse, f - front, t), u - model.top_up, 2.0 * t);
        double const clip =
            std::max(side - *model.pedestal_half_width, model.top_up - (2.0 * t) - u);
        solid = smoothMin(solid, smoothMax(packBodyOutsideMm(suit, side, f, u), clip, t), t);
    }
    double const value = smoothMax(solid, model.floor_up - u, 2.0 * t);
    if (value >= 2.0 * k_pack_cell_mm) return value;
    return smoothMax(value, exhaustCarveMm(model.rays, Vec3<double>{side, f, u}) + k_pack_cell_mm,
                     2.0 * t);
}

PackBounds spineRidgeBounds(suit::SuitType suit) {
    SpineModel const& model = cachedSpineModel(suit);
    double const t = k_pack_shell_mm;
    PackBounds bounds = packShellBounds(suit);
    bounds.low[0] = -(model.top_half_width + (2.0 * t));
    bounds.high[0] = model.top_half_width + (2.0 * t);
    bounds.high[1] = std::max(bounds.high[1], model.back_at_floor + k_spine_ridge_sink_mm + t);
    return bounds;
}

EntityMeshData buildSpineRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint) {
    PackBounds bounds = spineRidgeBounds(suit);
    bounds.low[2] = ridgeFloorMm(suit) - (2.0 * k_pack_cell_mm);
    return buildPackSurfaceMesh(
        bounds, [suit](double r, double f, double u) { return spineRidgeOutsideMm(suit, r, f, u); },
        chest_joint);
}

}  // namespace unbound::render3d
