#include "src/unbound/render/pack_ridge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <variant>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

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

/// \brief A chest orb's cavity in the body frame: its centre and `R + k_pack_orb_gap_mm` (mm).
struct ChestCavity {
    Vec3<double> center;
    double radius = 0.0;
};

/// \brief The anvil of a suit with a socket off the ridge's top: half width `X`, top `U` and
///   front `G` (mm), as `spineRidgeOutsideMm` defines them.
struct AnvilBox {
    double half_width = 0.0;
    double top = 0.0;
    double front = 0.0;
};

/// \brief A shoulder arm: the bar from the top extension's corner to `end` (mm, right side),
///   radius `k_spine_arm_radius_mm`.
struct ArmBar {
    std::array<double, 3> end{};
};

/// \brief The ridge's top extension of one suit: the shoulder corner `corner` (right side) and
///   its solid: the anvil, an arm, or none (an arm the columns leave no room for).
struct TopExtension {
    std::array<double, 3> corner{};
    std::variant<std::monostate, AnvilBox, ArmBar> shape;
};

/// \brief What the spine ridge and the pack panel's fall of one suit read from their rows, in mm.
/// \detail `pedestal_half_width` is the socket boss's half width on the ridge, empty without a
///   socket root on it; `panel_half_width` is the bottom half width of `packSpinePart(suit)`;
///   `top` is the ridge's top extension, as `spineShoulderArm` documents.
struct SpineModel {
    double floor_up = 0.0;
    double top_up = 0.0;
    double top_half_width = 0.0;
    double back_at_top = 0.0;
    double back_at_floor = 0.0;
    double rear = 0.0;
    double fall_height = 0.0;
    std::optional<double> pedestal_half_width;
    std::vector<ExhaustRay> rays;
    double panel_half_width = 0.0;
    std::vector<ChestCavity> cavities;
    TopExtension top;
};

/// \brief The double value of a millimetre quantity.
double mmOf(MilliMeterI32 value) { return static_cast<double>(value.numerical_value_in(mm)); }

/// \brief `a + s (b - a)`.
std::array<double, 3> along(std::array<double, 3> const& a, std::array<double, 3> const& b,
                            double s) {
    return {a[0] + (s * (b[0] - a[0])), a[1] + (s * (b[1] - a[1])), a[2] + (s * (b[2] - a[2]))};
}

/// \brief The top extension of `suit` from its partly read `model` (rows, rays) and its anvil,
///   empty without a socket off the ridge's top, as `spineShoulderArm` documents.
TopExtension buildTopExtension(SpineModel const& model, suit::SuitType suit,
                               std::optional<AnvilBox> const& anvil) {
    double const t = k_pack_shell_mm;
    if (anvil.has_value()) {
        return TopExtension{.corner = {anvil->half_width - (2.0 * t), model.rear + (3.0 * t),
                                       anvil->top - (2.0 * t)},
                            .shape = *anvil};
    }
    double const front_top = model.back_at_top + k_spine_ridge_sink_mm;
    std::array<double, 3> const corner{model.top_half_width - (2.0 * t),
                                       (model.rear + front_top) / 2.0, model.top_up - (2.0 * t)};
    ThrusterGeometry const& pod =
        *std::ranges::find_if(suitThrusters(suit), [](ThrusterGeometry const& each) {
            return each.role == ThrusterRole::k_shoulder && each.side == ThrusterSide::k_right;
        });
    std::array<double, 3> const orb{mmOf(pod.center.right), mmOf(pod.center.forward),
                                    mmOf(pod.center.up)};
    BodyPart const& joint = *std::ranges::find_if(suitBody(suit), [](BodyPart const& part) {
        return part.kind == BodyPartKind::k_shoulder_joint && part.side == BodySide::k_right;
    });
    double const reach = k_spine_arm_reach_share * std::fabs(mmOf(joint.a.right));
    double const s_share = std::max(0.0, (reach - corner[0]) / (orb[0] - corner[0]));
    constexpr double k_step = 0.002;
    double s_clear = 0.0;
    for (int i = 0; static_cast<double>(i) * k_step <= s_share; ++i) {
        double const s = static_cast<double>(i) * k_step;
        std::array<double, 3> const p = along(corner, orb, s);
        if (exhaustCarveMm(model.rays, Vec3<double>{std::fabs(p[0]), p[1], p[2]}) >
            -(k_pack_cell_mm + k_spine_arm_radius_mm)) {
            break;
        }
        s_clear = s;
    }
    double const s = std::min(s_share, s_clear);
    if (s <= 0.0) return TopExtension{.corner = corner, .shape = std::monostate{}};
    return TopExtension{.corner = corner, .shape = ArmBar{.end = along(corner, orb, s)}};
}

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
        .fall_height = 0.0,
        .pedestal_half_width = std::nullopt,
        .rays = suitExhaustRays(suit),
    };
    model.fall_height = k_spine_ridge_fall_share * (model.back_at_floor - model.rear);
    BodyPart const spine = packSpinePart(suit);
    model.panel_half_width = spine.taper_bottom_half_right > 0 * mm
                                 ? mmOf(spine.taper_bottom_half_right)
                                 : mmOf(spine.half_extents.right);
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        model.cavities.push_back(ChestCavity{
            .center = {mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)},
            .radius = mmOf(pod.radius) + k_pack_orb_gap_mm});
    }
    std::optional<AnvilBox> anvil;
    for (ArmSocket const& socket : armSockets(suit)) {
        double const j = socket.joint_radius_mm;
        if (std::fabs(socket.root[0]) >= model.top_half_width) {
            AnvilBox const box{
                .half_width = std::fabs(socket.root[0]) + (k_arm_pad_radius_share * j) +
                              (2.0 * k_pack_shell_mm),
                .top = socket.root[2] - (k_socket_depth_share[0] * j) + k_pack_shell_mm,
                .front = socket.root[1] + k_socket_sink_mm + (k_arm_pad_radius_share * j) +
                         k_pack_shell_mm};
            AnvilBox const kept = anvil.value_or(box);
            anvil = AnvilBox{.half_width = std::max(kept.half_width, box.half_width),
                             .top = std::max(kept.top, box.top),
                             .front = std::max(kept.front, box.front)};
            continue;
        }
        double const half_width = (k_socket_radius_share[2] * socket.joint_radius_mm) +
                                  k_socket_radius_extra_mm[2] + k_pack_shell_mm;
        model.pedestal_half_width = std::max(model.pedestal_half_width.value_or(0.0), half_width);
    }
    model.top = buildTopExtension(model, suit, anvil);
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

/// \brief `s(τ) = τ² (3 - 2 τ)`, `τ` clamped to `[0, 1]`.
double smoothStep(double tau) {
    double const x = std::clamp(tau, 0.0, 1.0);
    return x * x * (3.0 - (2.0 * x));
}

/// \brief `spineRidgeRearMm`'s `I(up)`: how far forward of `L.backpack_rear` the rear plane lies at
///   height `up` with inset `rear_inset_mm`; 0 at inset 0.
double insetAt(SpineModel const& model, double up, double rear_inset_mm) {
    if (rear_inset_mm == 0.0) return 0.0;
    double const holds_from =
        model.top_up - (k_spine_ridge_inset_share * (model.top_up - model.floor_up));
    double const fall = k_spine_ridge_fall_share * rear_inset_mm;
    return rear_inset_mm * smoothStep((up - (holds_from - fall)) / fall);
}

/// \brief `spineRidgeRearMm` at height `up` with inset `rear_inset_mm`.
double spineRear(SpineModel const& model, double up, double rear_inset_mm) {
    double const fall = std::clamp((model.floor_up - up) / model.fall_height, 0.0, 1.0);
    double const plane = model.rear + insetAt(model, std::max(up, model.floor_up), rear_inset_mm);
    return plane + ((model.back_at_floor - plane) * fall * fall * (3.0 - (2.0 * fall)));
}

/// \brief The height `c` where `model`'s crown starts, `spineRidgeOutsideMm`'s `T - h`; nullopt on
///   a ridge with a socket on it, which has no crown.
std::optional<double> crownFootMm(SpineModel const& model) {
    if (model.pedestal_half_width.has_value()) return std::nullopt;
    return model.top_up - (k_spine_ridge_crown_share * model.top_half_width);
}

}  // namespace

double spineRidgeHalfWidthMm(suit::SuitType suit, double up) {
    SpineModel const& model = cachedSpineModel(suit);
    return spineHalfWidth(model, spineShare(model, up));
}

double spineRidgeWholeSectionTopMm(suit::SuitType suit) {
    SpineModel const& model = cachedSpineModel(suit);
    double top = crownFootMm(model).value_or(model.top_up - (3.0 * k_pack_shell_mm));
    if (ArmBar const* const arm = std::get_if<ArmBar>(&model.top.shape)) {
        top = std::min(top, std::min(model.top.corner[2], arm->end[2]) - k_spine_arm_radius_mm -
                                (2.0 * k_pack_shell_mm));
    }
    return top;
}

double spineRidgeRearMm(suit::SuitType suit, double up, double rear_inset_mm) {
    SpineModel const& model = cachedSpineModel(suit);
    return spineRear(model, up, rear_inset_mm);
}

double spineRidgeBottomMm(suit::SuitType suit) {
    SpineModel const& model = cachedSpineModel(suit);
    return model.floor_up - model.fall_height;
}

namespace {

/// \brief The section of `spineRidgeOutsideMm` without the foot: the half-ellipse down the back,
///   crown or boss, cut at the ridge's bottom, carved by every firable column plus one cell.
double sectionOutsideMm(SpineModel const& model, suit::SuitType suit, double r, double f, double u,
                        double rear_inset_mm) {
    double const t = k_pack_shell_mm;
    double const side = std::fabs(r);
    double const x = spineShare(model, u);
    double const half_width = spineHalfWidth(model, x);
    double const front =
        model.back_at_top + ((model.back_at_floor - model.back_at_top) * x) + k_spine_ridge_sink_mm;
    double const depth = front - spineRear(model, u, rear_inset_mm);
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
    double const value = smoothMax(solid, (model.floor_up - model.fall_height) - u, 2.0 * t);
    if (value >= 2.0 * k_pack_cell_mm) return value;
    return smoothMax(value, exhaustCarveMm(model.rays, Vec3<double>{side, f, u}) + k_pack_cell_mm,
                     2.0 * t);
}

/// \brief How the fall below the stow floor is shaped beyond the plain fall: `flare_mm` is how much
///   wider its half width is at the ridge's bottom than at the floor (linear between), and
///   `corner_radius_mm` the radius of the quarter circle that rounds its lower outer edge (0: a
///   square edge).
struct FootShape {
    double flare_mm;
    double corner_radius_mm;
};

/// \brief The half width (mm) of a fall of half width `half_width` at the floor and shape `shape`
///   at height `u`: `half_width + shape.flare_mm s`, `s = clamp((F - u) / H, 0, 1)` (`F` the
///   floor, `H` the fall's height), less `R - sqrt(R^2 - d^2)` with `R = shape.corner_radius_mm`
///   and `d = clamp(B + R - u, 0, R)` (`B = F - H`). Exactly `half_width` for the shape `{0, 0}`.
double fallHalfWidthMm(SpineModel const& model, double half_width, FootShape shape, double u) {
    double const below_floor = std::clamp((model.floor_up - u) / model.fall_height, 0.0, 1.0);
    double const flared = half_width + (shape.flare_mm * below_floor);
    double const radius = shape.corner_radius_mm;
    if (radius <= 0.0) return flared;
    double const bottom = model.floor_up - model.fall_height;
    double const into_corner = std::clamp((bottom + radius) - u, 0.0, radius);
    return flared - (radius - std::sqrt((radius * radius) - (into_corner * into_corner)));
}

/// \brief The fall below the stow floor at half width `fallHalfWidthMm(model, half_width, shape,
///   u)` (mm): rear on the ridge's rear curve at inset 0, front `k_spine_ridge_sink_mm` inside the
///   core back at the floor, its top blended at the floor, cut at the ridge's bottom, carved as
///   the section.
double fallOutsideMm(SpineModel const& model, double half_width, FootShape shape, double r,
                     double f, double u) {
    double const t = k_pack_shell_mm;
    double const side = std::fabs(r);
    double const slope = spineRear(model, u + 0.5, 0.0) - spineRear(model, u - 0.5, 0.0);
    double const behind = (spineRear(model, u, 0.0) - f) / std::sqrt(1.0 + (slope * slope));
    double const front = model.back_at_floor + k_spine_ridge_sink_mm;
    double const half = fallHalfWidthMm(model, half_width, shape, u);
    double foot = smoothMax(side - half, behind, 2.0 * t);
    foot = smoothMax(foot, u - model.floor_up, t);
    foot = std::max({foot, (model.floor_up - model.fall_height) - u, f - front});
    if (foot >= 2.0 * k_pack_cell_mm) return foot;
    return smoothMax(foot, exhaustCarveMm(model.rays, Vec3<double>{side, f, u}) + k_pack_cell_mm,
                     2.0 * t);
}

/// \brief How deep `(r, f, u)` lies inside the nearest chest orb's cavity: the largest `radius -
///   distance` over every cavity, `-infinity` when there is none.
double cavityDepthMm(SpineModel const& model, double r, double f, double u) {
    double hole = -std::numeric_limits<double>::infinity();
    for (ChestCavity const& cavity : model.cavities) {
        double const distance =
            std::hypot(r - cavity.center.x, f - cavity.center.y, u - cavity.center.z);
        hole = std::max(hole, cavity.radius - distance);
    }
    return hole;
}

/// \brief The pack panel's fall: `fallOutsideMm` at the panel's bottom half width, also carved by
///   every chest orb's cavity where the fall's value is below two cells.
double panelFallOutsideMm(SpineModel const& model, double r, double f, double u) {
    double const value =
        fallOutsideMm(model, model.panel_half_width,
                      FootShape{.flare_mm = 0.0, .corner_radius_mm = 0.0}, r, f, u);
    if (value >= 2.0 * k_pack_cell_mm || model.cavities.empty()) return value;
    return smoothMax(value, cavityDepthMm(model, r, f, u), 2.0 * k_pack_shell_mm);
}

/// \brief Exact signed distance (mm) from `p` to the box `[lo, hi]` with its edges rounded by
///   `rho`.
/// \pre `0 <= rho <= (hi[i] - lo[i]) / 2` for every axis.
double roundedBoxMm(std::array<double, 3> const& p, std::array<double, 3> const& lo,
                    std::array<double, 3> const& hi, double rho) {
    double outer = 0.0;
    double inner = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < 3; ++i) {
        double const centre = (lo[i] + hi[i]) / 2.0;
        double const half = (hi[i] - lo[i]) / 2.0;
        double const q = std::fabs(p[i] - centre) - (half - rho);
        outer += std::max(q, 0.0) * std::max(q, 0.0);
        inner = std::max(inner, q);
    }
    return std::sqrt(outer) + std::min(inner, 0.0) - rho;
}

/// \brief Exact distance (mm) from `p` to the segment `a b`.
double segmentDistanceMm(std::array<double, 3> const& p, std::array<double, 3> const& a,
                         std::array<double, 3> const& b) {
    std::array<double, 3> const ab{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    std::array<double, 3> const ap{p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    double const length_sq = (ab[0] * ab[0]) + (ab[1] * ab[1]) + (ab[2] * ab[2]);
    double const s =
        length_sq > 0.0
            ? std::clamp(((ap[0] * ab[0]) + (ap[1] * ab[1]) + (ap[2] * ab[2])) / length_sq, 0.0,
                         1.0)
            : 0.0;
    std::array<double, 3> const q = along(a, b, s);
    return std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
}

/// \brief Signed value of the top extension of `suit` at `(r, f, u)` (mm), `+infinity` without
///   one.
/// \detail The anvil: the rounded box `|r| <= X`, `rear <= f <= G`, `top_up <= u <= U` (edges
///   `2t`); an arm: the capsule of radius `k_spine_arm_radius_mm` about the segment from the
///   corner to the arm's end at `|r|`. Either is carved near its surface by every firable column
///   plus one `k_pack_cell_mm` and by the helmet's sweep with the neck fillets' gap and rounding.
/// \todo ISSUE 26-11-25-06 DEEP's shoulder plate runs into the heavy's anvil
double topExtensionOutsideMm(SpineModel const& model, suit::SuitType suit, double r, double f,
                             double u) {
    double const t = k_pack_shell_mm;
    std::array<double, 3> const p{std::fabs(r), f, u};
    double value = std::numeric_limits<double>::infinity();
    if (AnvilBox const* const anvil = std::get_if<AnvilBox>(&model.top.shape)) {
        value = roundedBoxMm(p, {-anvil->half_width, model.rear, model.top_up},
                             {anvil->half_width, anvil->front, anvil->top}, 2.0 * t);
    } else if (ArmBar const* const arm = std::get_if<ArmBar>(&model.top.shape)) {
        value = segmentDistanceMm(p, model.top.corner, arm->end) - k_spine_arm_radius_mm;
    }
    if (value >= (2.0 * k_pack_cell_mm) + 20.0) return value;
    value = smoothMax(value, exhaustCarveMm(model.rays, Vec3<double>{p[0], f, u}) + k_pack_cell_mm,
                      2.0 * t);
    return smoothMax(value, k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, r, f, u),
                     k_neck_fillet_cut_round_mm);
}

/// \brief A box the top extension of `model` lies in, both sides: the arm's capsule grown by
///   `2t`; the anvil's box grown by `2t` in `|right|` and `up`, by `t` in front; nullopt without
///   one.
std::optional<PackBounds> topExtensionBounds(SpineModel const& model) {
    double const t = k_pack_shell_mm;
    if (AnvilBox const* const anvil = std::get_if<AnvilBox>(&model.top.shape)) {
        double const x = anvil->half_width + (2.0 * t);
        return PackBounds{.low = {-x, model.rear, model.top_up},
                          .high = {x, anvil->front + t, anvil->top + (2.0 * t)}};
    }
    ArmBar const* const arm = std::get_if<ArmBar>(&model.top.shape);
    if (arm == nullptr) return std::nullopt;
    double const grow = k_spine_arm_radius_mm + (2.0 * t);
    std::array<double, 3> const& a = model.top.corner;
    std::array<double, 3> const& b = arm->end;
    double const x = std::max(std::fabs(a[0]), std::fabs(b[0])) + grow;
    return PackBounds{.low = {-x, std::min(a[1], b[1]) - grow, std::min(a[2], b[2]) - grow},
                      .high = {x, std::max(a[1], b[1]) + grow, std::max(a[2], b[2]) + grow}};
}

/// \brief The hard rear cut near a shoulder arm at `(r, f, u)` (mm): `min(rear - f, 2t - (D -
///   k_spine_arm_radius_mm))`, `D` the distance from `(|r|, f, u)` to the arm's segment;
///   `-infinity` without an arm. So no point within `2t` of the arm's capsule lies behind the
///   pack's rear plane.
double armRearCutMm(SpineModel const& model, double r, double f, double u) {
    ArmBar const* const arm = std::get_if<ArmBar>(&model.top.shape);
    if (arm == nullptr) return -std::numeric_limits<double>::infinity();
    std::array<double, 3> const p{std::fabs(r), f, u};
    double const shell = segmentDistanceMm(p, model.top.corner, arm->end) - k_spine_arm_radius_mm;
    return std::min(model.rear - f, (2.0 * k_pack_shell_mm) - shell);
}

/// \brief Grows `bounds` to cover `box`.
void coverBox(PackBounds& bounds, PackBounds const& box) {
    for (std::size_t i = 0; i < 3; ++i) {
        bounds.low[i] = std::min(bounds.low[i], box.low[i]);
        bounds.high[i] = std::max(bounds.high[i], box.high[i]);
    }
}

}  // namespace

double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u) {
    SpineModel const& model = cachedSpineModel(suit);
    double const t = k_pack_shell_mm;
    double const panel = smoothMax(packBodyOutsideMm(suit, r, f, u), model.floor_up - u, 2.0 * t);
    double value = smoothMin(panel, panelFallOutsideMm(model, r, f, u), 2.0 * t);
    if (!std::holds_alternative<std::monostate>(model.top.shape)) {
        value = smoothMin(value, topExtensionOutsideMm(model, suit, r, f, u), 2.0 * t);
        value = std::max(value, armRearCutMm(model, r, f, u));
    }
    double const cut = std::max(value, (model.floor_up - model.fall_height) - u);
    double const cap = model.floor_up + (2.0 * t) - u;
    double const cavity = std::max(cut, cavityDepthMm(model, r, f, u));
    if (cap <= cavity) return cavity;
    double kept = model.rear - f;
    if (kept < cap) {
        kept = std::max(kept, exhaustCarveMm(model.rays, Vec3<double>{std::fabs(r), f, u}));
    }
    return std::max(cavity, std::min(kept, cap));
}

EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint) {
    SpineModel const& model = cachedSpineModel(suit);
    double const t = k_pack_shell_mm;
    PackBounds bounds = packShellBounds(suit);
    bounds.low[2] = spineRidgeBottomMm(suit) - (2.0 * k_pack_cell_mm);
    bounds.high[1] = std::max(bounds.high[1], model.back_at_floor + k_spine_ridge_sink_mm + t);
    double const half_width = model.panel_half_width + (2.0 * t);
    bounds.low[0] = std::min(bounds.low[0], -half_width);
    bounds.high[0] = std::max(bounds.high[0], half_width);
    if (std::optional<PackBounds> const box = topExtensionBounds(model)) coverBox(bounds, *box);
    return buildPackSurfaceMesh(
        bounds, [suit](double r, double f, double u) { return packRidgeOutsideMm(suit, r, f, u); },
        chest_joint);
}

double spineRidgeOutsideMm(suit::SuitType suit, double r, double f, double u,
                           double rear_inset_mm) {
    SpineModel const& model = cachedSpineModel(suit);
    double const t = k_pack_shell_mm;
    auto const index = static_cast<std::size_t>(suit);
    double const value = smoothMin(sectionOutsideMm(model, suit, r, f, u, rear_inset_mm),
                                   fallOutsideMm(model, k_spine_foot_half_width_mm[index],
                                                 FootShape{.flare_mm = k_spine_foot_flare_mm[index],
                                                           .corner_radius_mm = 2.0 * t},
                                                 r, f, u),
                                   2.0 * t);
    double const plain = std::max({value, (model.floor_up - model.fall_height) - u,
                                   std::min(model.rear - f, model.floor_up + (2.0 * t) - u)});
    if (std::holds_alternative<std::monostate>(model.top.shape)) return plain;
    double const united = smoothMin(plain, topExtensionOutsideMm(model, suit, r, f, u), 2.0 * t);
    return std::max(united, armRearCutMm(model, r, f, u));
}

PackBounds spineRidgeBounds(suit::SuitType suit) {
    SpineModel const& model = cachedSpineModel(suit);
    double const t = k_pack_shell_mm;
    PackBounds bounds = packShellBounds(suit);
    auto const index = static_cast<std::size_t>(suit);
    double const half_width = std::max(model.top_half_width, k_spine_foot_half_width_mm[index] +
                                                                 k_spine_foot_flare_mm[index]) +
                              (2.0 * t);
    bounds.low[0] = -half_width;
    bounds.high[0] = half_width;
    bounds.high[1] = std::max(bounds.high[1], model.back_at_floor + k_spine_ridge_sink_mm + t);
    bounds.low[2] = std::min(bounds.low[2], spineRidgeBottomMm(suit) - (2.0 * k_pack_shell_mm));
    if (std::optional<PackBounds> const box = topExtensionBounds(model)) coverBox(bounds, *box);
    return bounds;
}

std::optional<SpineAnvil> spineAnvil(suit::SuitType suit) {
    AnvilBox const* const anvil = std::get_if<AnvilBox>(&cachedSpineModel(suit).top.shape);
    if (anvil == nullptr) return std::nullopt;
    return SpineAnvil{.half_width = anvil->half_width, .front = anvil->front, .top = anvil->top};
}

SpineShoulderArm spineShoulderArm(suit::SuitType suit) {
    TopExtension const& top = cachedSpineModel(suit).top;
    ArmBar const* const arm = std::get_if<ArmBar>(&top.shape);
    return SpineShoulderArm{.corner = top.corner, .end = arm != nullptr ? arm->end : top.corner};
}

EntityMeshData buildSpineRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint,
                                   double rear_inset_mm) {
    PackBounds bounds = spineRidgeBounds(suit);
    bounds.low[2] = spineRidgeBottomMm(suit) - (2.0 * k_pack_cell_mm);
    return buildPackSurfaceMesh(
        bounds,
        [suit, rear_inset_mm](double r, double f, double u) {
            return spineRidgeOutsideMm(suit, r, f, u, rear_inset_mm);
        },
        chest_joint);
}

std::optional<SpineRidgeSeat> spineRidgeRearSeat(suit::SuitType suit, double r, double u,
                                                 double rear_inset_mm) {
    constexpr int k_bisections = 24;
    auto const outside = [&](double right, double forward, double up) {
        return spineRidgeOutsideMm(suit, right, forward, up, rear_inset_mm);
    };
    PackBounds const bounds = spineRidgeBounds(suit);
    double behind = bounds.low[1];
    double ahead = behind + k_spine_seat_step_mm;
    while (ahead <= bounds.high[1] && outside(r, ahead, u) >= 0.0) {
        behind = ahead;
        ahead += k_spine_seat_step_mm;
    }
    if (ahead > bounds.high[1]) return std::nullopt;
    for (int i = 0; i < k_bisections; ++i) {
        double const middle = (behind + ahead) / 2.0;
        (outside(r, middle, u) >= 0.0 ? behind : ahead) = middle;
    }
    double const f = ahead;
    double const dr = outside(r + 1.0, f, u) - outside(r - 1.0, f, u);
    double const df = outside(r, f + 1.0, u) - outside(r, f - 1.0, u);
    double const du = outside(r, f, u + 1.0) - outside(r, f, u - 1.0);
    double const length = std::hypot(dr, df, du);
    return SpineRidgeSeat{.point = {r, f, u}, .normal = {dr / length, df / length, du / length}};
}

}  // namespace unbound::render3d
