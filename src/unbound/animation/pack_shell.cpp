#include "src/unbound/animation/pack_shell.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>

#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
V pointOf(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief `v` as an array.
std::array<double, 3> toArray(V const& v) { return {v.x, v.y, v.z}; }

/// \brief `a` as a vector.
V fromArray(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

/// \brief Whether `role` is one of the four main roles.
bool isMainRole(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

/// \brief An axis-aligned box `[low, high]` in the body frame.
struct Box {
    V low;
    V high;
};

/// \brief The exact signed distance from `p` to `box` with its edges rounded by `rounding`.
double roundedBoxOutsideMm(Box const& box, double rounding, V const& p) {
    V const center = (box.low + box.high) * 0.5;
    V const inner = ((box.high - box.low) * 0.5) - V{rounding, rounding, rounding};
    V const q{std::fabs(p.x - center.x) - inner.x, std::fabs(p.y - center.y) - inner.y,
              std::fabs(p.z - center.z) - inner.z};
    V const out{std::max(q.x, 0.0), std::max(q.y, 0.0), std::max(q.z, 0.0)};
    double const in = std::min(std::max({q.x, q.y, q.z}), 0.0);
    return std::sqrt(dot(out, out)) + in - rounding;
}

/// \brief The polynomial smooth minimum of `a` and `b` of width `k > 0`.
double smoothMin(double a, double b, double k) {
    double const h = std::max(k - std::fabs(a - b), 0.0);
    return std::min(a, b) - ((h * h) / (4.0 * k));
}

/// \brief The distance from `p` to the segment `a`-`b` minus `radius`.
double capsuleOutsideMm(V const& p, V const& a, V const& b, double radius) {
    V const edge = b - a;
    double const along = std::clamp(dot(p - a, edge) / dot(edge, edge), 0.0, 1.0);
    V const rest = p - (a + (edge * along));
    return std::sqrt(dot(rest, rest)) - radius;
}

/// \brief One allowed jet of a chest orb: the half line from `origin` along unit `direction`, the
///   pack body's cut radius `column_mm` and the brackets' `flame_mm` about it.
struct JetRay {
    V origin;
    V direction;
    double column_mm = 0.0;
    double flame_mm = 0.0;
};

/// \brief The squared distance from `p` to `ray`; with `open_behind` `+infinity` for every `p`
///   behind the plane through the ray's origin normal to it (the cut is a cylinder that starts
///   flat at the outlet).
double rayDistanceSquared(JetRay const& ray, V const& p, bool open_behind) {
    V const w = p - ray.origin;
    if (open_behind && dot(w, ray.direction) < 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    double const along = std::max(dot(w, ray.direction), 0.0);
    V const rest = w - (ray.direction * along);
    return dot(rest, rest);
}

/// \brief `max(floor, max over rays of (radius(ray) - dist(p, ray)))` (`dist` as
///   `rayDistanceSquared` with `open_behind`), skipping the square root for every ray that cannot
///   raise the running maximum.
template <typename Radius>
double carvedMm(double floor, std::span<JetRay const> rays, V const& p, Radius radius,
                bool open_behind) {
    double value = floor;
    for (JetRay const& ray : rays) {
        double const reach = radius(ray) - value;
        if (reach <= 0.0) continue;
        double const squared = rayDistanceSquared(ray, p, open_behind);
        if (squared < reach * reach) value = radius(ray) - std::sqrt(squared);
    }
    return value;
}

/// \brief A chest orb's cavity: its centre and `R + k_pack_orb_gap_mm`.
struct Cavity {
    V center;
    double radius_mm = 0.0;
};

/// \brief Everything the shell of one suit is evaluated from.
struct PackModel {
    BodyPart spine{};
    std::vector<Box> cowls;
    std::vector<Box> bosses;
    std::vector<Cavity> cavities;
    std::vector<JetRay> rays;
    std::vector<PackBracket> brackets;
    double body_cut_max = 0.0;
    double bracket_cut_max = 0.0;
    PackBounds bounds;
};

/// \brief The index in `parts` of the part `kind` on `side`.
std::size_t partIndex(std::span<BodyPart const> parts, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].kind == kind && parts[i].side == side) return i;
    }
    return 0;
}

/// \brief The cowls of `suit` in pod order (see `packBodyOutsideMm`).
std::vector<Box> buildCowls(suit::SuitType suit, BodyPart const& spine) {
    double const t = k_pack_shell_mm;
    double const floor = mmOf(suitGeometry(suit).stow_floor_up);
    double const spine_bottom_half = spine.taper_bottom_half_right > 0 * mm
                                         ? mmOf(spine.taper_bottom_half_right)
                                         : mmOf(spine.half_extents.right);
    std::vector<Box> cowls;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest || !isMainRole(pod.role)) continue;
        V const c = pointOf(pod.center);
        double const reach = mmOf(pod.radius) + k_pack_orb_gap_mm + t;
        double const top = std::min(c.z + reach, floor);
        if (top - c.z < t) continue;
        double const sigma = c.x < 0.0 ? -1.0 : 1.0;
        double const inner = std::min(std::fabs(c.x) - reach, spine_bottom_half - t);
        double const outer = std::fabs(c.x) + reach;
        cowls.push_back(Box{.low = {sigma > 0.0 ? inner : -outer, c.y, c.z},
                            .high = {sigma > 0.0 ? outer : -inner, mmOf(spine.a.forward), top}});
    }
    return cowls;
}

/// \brief The bosses of `suit` in socket order (see `packBodyOutsideMm`).
std::vector<Box> buildBosses(suit::SuitType suit) {
    double const t = k_pack_shell_mm;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    BodyLandmarks const landmarks = bodyLandmarks(p);
    std::span<BodyPart const> const body = suitBody(suit);
    BodyPart const& yoke = body[partIndex(body, BodyPartKind::k_yoke, BodySide::k_center)];
    BodyPart const pack = integratedPackPart(suit);
    double const yoke_back = mmOf(p.yoke_forward - p.yoke_half.forward -
                                  drawnInflation(BodyPartKind::k_yoke, p.inflation));
    std::vector<Box> bosses;
    for (ArmSocket const& socket : armSockets(suit)) {
        double const j = socket.joint_radius_mm;
        V const root = fromArray(socket.root);
        V const bottom{root.x, root.y + k_socket_sink_mm, root.z - (k_socket_depth_share[0] * j)};
        if (bodyPartOutsideMm(yoke, bottom.x, bottom.y, bottom.z) < 0.0 ||
            bodyPartOutsideMm(pack, bottom.x, bottom.y, bottom.z) < 0.0) {
            continue;
        }
        double const w = (k_socket_radius_share[2] * j) + k_socket_radius_extra_mm[2] + t;
        bosses.push_back(
            Box{.low = {root.x - w, root.y + k_socket_sink_mm - (k_socket_radius_share[0] * j) - t,
                        mmOf(landmarks.backpack_top)},
                .high = {root.x + w, yoke_back + t, root.z - (k_socket_depth_share[1] * j)}});
    }
    return bosses;
}

/// \brief The allowed jets of every chest orb of `suit`, in pod then jet order.
std::vector<JetRay> buildRays(suit::SuitType suit) {
    double const extra = k_pack_carve_extra_mm;
    std::vector<JetRay> rays;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        U32 const forbidden = thrusterForbiddenMask(suit, pod.role);
        double const radius = mmOf(pod.radius);
        double const sigma = pod.side == ThrusterSide::k_left ? -1.0 : 1.0;
        V const center = pointOf(pod.center);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if ((forbidden & (U32{1} << k)) != 0) continue;
            JetDirection const& g = k_jet_directions[k];
            V const direction =
                normalized(V{sigma * static_cast<double>(g.out), static_cast<double>(g.forward),
                             static_cast<double>(g.up)});
            double const flame = k_pod_outlet_radius_share * radius;
            rays.push_back(
                JetRay{.origin = center + (direction * (k_pod_outlet_depth_share * radius)),
                       .direction = direction,
                       .column_mm = flame + mmOf(k_thruster_exhaust_margin) + extra,
                       .flame_mm = flame + extra});
        }
    }
    return rays;
}

/// \brief `bounds` grown to hold `box` grown by `grow`.
void include(PackBounds& bounds, Box const& box, double grow) {
    std::array<double, 3> const low = toArray(box.low);
    std::array<double, 3> const high = toArray(box.high);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = std::min(bounds.low[axis], low[axis] - grow);
        bounds.high[axis] = std::max(bounds.high[axis], high[axis] + grow);
    }
}

/// \brief The model of `suit`.
PackModel buildModel(suit::SuitType suit) {
    PackModel model;
    model.spine = packSpinePart(suit);
    model.cowls = buildCowls(suit, model.spine);
    model.bosses = buildBosses(suit);
    model.rays = buildRays(suit);
    model.brackets = packBrackets(suit);
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest) continue;
        model.cavities.push_back(Cavity{.center = pointOf(pod.center),
                                        .radius_mm = mmOf(pod.radius) + k_pack_orb_gap_mm});
        model.body_cut_max = std::max(model.body_cut_max, mmOf(pod.radius) + k_pack_orb_gap_mm);
    }
    for (JetRay const& ray : model.rays) {
        model.body_cut_max = std::max(model.body_cut_max, ray.column_mm);
        model.bracket_cut_max = std::max(model.bracket_cut_max, ray.flame_mm);
    }
    double constexpr k_infinity = std::numeric_limits<double>::infinity();
    model.bounds = PackBounds{.low = {k_infinity, k_infinity, k_infinity},
                              .high = {-k_infinity, -k_infinity, -k_infinity}};
    std::size_t const cowl_terms = model.cowls.empty() ? 0 : 1;
    double const fold_reach =
        static_cast<double>(cowl_terms + model.bosses.size()) * k_pack_shell_mm / 4.0;
    V const spine_center = pointOf(model.spine.a);
    V const spine_half{
        std::max(mmOf(model.spine.half_extents.right), mmOf(model.spine.taper_bottom_half_right)),
        std::max(mmOf(model.spine.half_extents.forward),
                 mmOf(model.spine.taper_bottom_half_forward)),
        mmOf(model.spine.half_extents.up)};
    include(model.bounds, Box{.low = spine_center - spine_half, .high = spine_center + spine_half},
            fold_reach);
    for (Box const& cowl : model.cowls) include(model.bounds, cowl, fold_reach);
    for (Box const& boss : model.bosses) include(model.bounds, boss, fold_reach);
    for (PackBracket const& bracket : model.brackets) {
        double const grow = bracket.radius_mm + (bracket.radius_mm / 8.0);
        for (std::array<double, 3> const& point : {bracket.orb, bracket.elbow, bracket.foot}) {
            include(model.bounds, Box{.low = fromArray(point), .high = fromArray(point)}, grow);
        }
    }
    for (std::size_t axis = 0; axis < 3; ++axis) {
        model.bounds.low[axis] -= k_pack_shell_mm / 4.0;
        model.bounds.high[axis] += k_pack_shell_mm / 4.0;
    }
    double const half_right = std::max(std::fabs(model.bounds.low[0]), model.bounds.high[0]);
    model.bounds.low[0] = -half_right;
    model.bounds.high[0] = half_right;
    return model;
}

/// \brief The model of `suit`, built once per suit.
PackModel const& cachedModel(suit::SuitType suit) {
    static std::array<PackModel, static_cast<std::size_t>(suit::SuitType::k_count)> const k_models{
        buildModel(suit::SuitType::k_light), buildModel(suit::SuitType::k_medium),
        buildModel(suit::SuitType::k_heavy)};
    return k_models[static_cast<std::size_t>(suit)];
}

/// \brief `packBodyOutsideMm` of `model` at `p` (`p.x >= 0`).
double bodyOutsideMm(PackModel const& model, V const& p) {
    double const t = k_pack_shell_mm;
    double united = bodyPartOutsideMm(model.spine, p.x, p.y, p.z);
    double cowls = std::numeric_limits<double>::infinity();
    for (Box const& cowl : model.cowls) {
        cowls = std::min(cowls, roundedBoxOutsideMm(cowl, t / 2.0, p));
    }
    if (!model.cowls.empty()) united = smoothMin(united, cowls, t);
    for (Box const& boss : model.bosses) {
        united = smoothMin(united, roundedBoxOutsideMm(boss, t / 2.0, p), t);
    }
    if (united >= model.body_cut_max + t) return united;
    double hollow = -std::numeric_limits<double>::infinity();
    for (Cavity const& cavity : model.cavities) {
        V const offset = p - cavity.center;
        hollow = std::max(hollow, cavity.radius_mm - std::sqrt(dot(offset, offset)));
    }
    double const value = -smoothMin(-united, -hollow, t);
    return carvedMm(value, model.rays, p, [](JetRay const& ray) { return ray.column_mm; }, false);
}

/// \brief The brackets of `model` at `p` before the flame cuts.
double uncutBracketsMm(PackModel const& model, V const& p) {
    double united = std::numeric_limits<double>::infinity();
    for (PackBracket const& bracket : model.brackets) {
        V const orb = fromArray(bracket.orb);
        V const elbow = fromArray(bracket.elbow);
        V const foot = fromArray(bracket.foot);
        double const r = bracket.radius_mm;
        united = std::min(united, smoothMin(capsuleOutsideMm(p, orb, elbow, r),
                                            capsuleOutsideMm(p, elbow, foot, r), r / 2.0));
    }
    return united;
}

/// \brief `value` with every allowed jet's flame cut of `model` (the brackets' cuts).
double flameCutMm(PackModel const& model, V const& p, double value) {
    if (value >= model.bracket_cut_max) return value;
    return carvedMm(value, model.rays, p, [](JetRay const& ray) { return ray.flame_mm; }, true);
}

/// \brief `packBracketsOutsideMm` of `model` at `p` (`p.x >= 0`).
double bracketsOutsideMm(PackModel const& model, V const& p) {
    return flameCutMm(model, p, uncutBracketsMm(model, p));
}

}  // namespace

BodyPart packSpinePart(suit::SuitType suit) {
    BodyLandmarks const landmarks = bodyLandmarks(suitGeometry(suit).body_proportions);
    MilliMeterI32 bottom = landmarks.backpack_bottom;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_chest || !isMainRole(pod.role)) continue;
        bottom = std::min(bottom, pod.center.up);
    }
    I32 lowered = (landmarks.backpack_bottom - bottom).numerical_value_in(mm);
    lowered += lowered % 2;
    BodyPart spine = integratedPackPart(suit);
    spine.a.up -= (lowered / 2) * mm;
    spine.half_extents.up += (lowered / 2) * mm;
    return spine;
}

std::vector<PackBracket> packBrackets(suit::SuitType suit) {
    SuitGeometry const& geometry = suitGeometry(suit);
    BodyProportions const& p = geometry.body_proportions;
    BodyLandmarks const landmarks = bodyLandmarks(p);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ArmSocket> const sockets = armSockets(suit);
    std::array<double, 2> const arm_radii{mmOf(geometry.arm.segment_radius),
                                          mmOf(geometry.carriers.large_arm.segment_radius)};
    std::vector<PackBracket> brackets;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (pods[i].role != ThrusterRole::k_shoulder) continue;
        V const c = pointOf(pods[i].center);
        double const sigma = c.x < 0.0 ? -1.0 : 1.0;
        double const radius = mmOf(pods[i].radius);
        double const r_s = k_thruster_stalk_radius_share * radius;
        double arm_x = 0.0;
        for (std::size_t s = 0; s < sockets.size() && s < arm_radii.size(); ++s) {
            double const root_right = sockets[s].root[0];
            if (sigma * root_right <= 0.0) continue;
            arm_x = std::max(arm_x, std::fabs(root_right) + arm_radii[s] + r_s + k_pack_clear_mm);
        }
        double const elbow_x = std::max(std::fabs(c.x) - (radius + r_s + k_pack_clear_mm), arm_x);
        brackets.push_back(PackBracket{.pod = i,
                                       .orb = toArray(c),
                                       .elbow = {sigma * elbow_x, c.y, c.z},
                                       .foot = {sigma * (mmOf(p.backpack_top_half_right) - r_s),
                                                mmOf(landmarks.backpack_rear) + (2.0 * r_s),
                                                mmOf(landmarks.backpack_top) - r_s},
                                       .radius_mm = r_s});
    }
    return brackets;
}

double packBodyOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return bodyOutsideMm(cachedModel(suit), V{std::fabs(r), f, u});
}

double packBracketsOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return bracketsOutsideMm(cachedModel(suit), V{std::fabs(r), f, u});
}

double packShellOutsideMm(suit::SuitType suit, double r, double f, double u) {
    PackModel const& model = cachedModel(suit);
    V const p{std::fabs(r), f, u};
    return flameCutMm(
        model, p, smoothMin(bodyOutsideMm(model, p), uncutBracketsMm(model, p), k_pack_shell_mm));
}

PackBounds packShellBounds(suit::SuitType suit) { return cachedModel(suit).bounds; }

}  // namespace unbound
