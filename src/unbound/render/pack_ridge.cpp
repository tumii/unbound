#include "src/unbound/render/pack_ridge.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "unbound/common/units.hpp"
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

}  // namespace unbound::render3d
