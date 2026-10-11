#include "src/unbound/render/armor_fit.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/plate_mesh.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/muscle.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

Point plus(Point const& a, Point const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point minus(Point const& a, Point const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Point times(Point const& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dot(Point const& a, Point const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }
Point cross(Point const& a, Point const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}
double length(Point const& a) { return std::sqrt(dot(a, a)); }
Point unit(Point const& a) {
    double const len = length(a);
    return len > 0.0 ? times(a, 1.0 / len) : Point{};
}
Point mirrored(Point const& a) { return {-a[0], a[1], a[2]}; }

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
Point pointOf(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief The smallest step (mm) of a cast ray, and the bracket at which bisection stops.
constexpr double k_cast_min_step_mm = 0.25;
constexpr double k_cast_tolerance_mm = 0.01;
constexpr double k_cast_bracket_mm = 1e-9;
/// \brief The central-difference step (mm) of a cast normal.
constexpr double k_normal_step_mm = 0.05;
/// \brief The extra clearance (mm) an orb's keep-out keeps beyond its ball and a plate.
constexpr double k_orb_keep_out_extra_mm = 6.0;
/// \brief How far apart (mm) at most the spheres sampled along a stalk lie, and how much larger
///   than the stalk they are.
constexpr double k_stalk_sample_mm = 2.0;
constexpr double k_stalk_keep_out_extra_mm = 1.0;
/// \brief `cos 30°`: an axis closer than this to body forward takes body up as its zero angle.
constexpr double k_zero_switch_cos = 0.8660254037844386;

/// \brief The index in `suitCoreBody(suit)` of the part `kind` on `side`.
std::size_t partIndex(suit::SuitType suit, BodyPartKind kind, BodySide side) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind == kind && body[i].side == side) return i;
    }
    return 0;
}

/// \brief The centre part `kind`'s index.
std::size_t centreIndex(suit::SuitType suit, BodyPartKind kind) {
    return partIndex(suit, kind, BodySide::k_center);
}

/// \brief `undersuitOutsideMm` of part `i` at `p`.
double undersuitAt(suit::SuitType suit, std::size_t i, Point const& p) {
    return undersuitOutsideMm(suit, i, p[0], p[1], p[2]);
}

/// \brief The mail's reach `M` (mm): `4 scale_thickness` on a suit with scale mail, else 0.
double mailReachMm(suit::SuitType suit) {
    ArmorLayout const layout = armorLayout(suit);
    return layout.scale_mail ? 4.0 * mmOf(layout.scale_thickness) : 0.0;
}

/// \brief One row's lap `e` (mm): `scale_length * scale_overlap_percent / 100`.
double rowLapMm(suit::SuitType suit) {
    ArmorLayout const layout = armorLayout(suit);
    return mmOf(layout.scale_length) * layout.scale_overlap_percent / 100.0;
}

/// \brief Whether a part of `kind` wears mail.
bool mailed(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin:
            return true;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return false;
    }
    return false;
}

/// \brief The drawn radius plus flex ring (mm) of the core joint part `kind` on the right side.
double flexTrimMm(suit::SuitType suit, BodyPartKind kind) {
    BodyPart const& joint = suitCoreBody(suit)[partIndex(suit, kind, BodySide::k_right)];
    return (static_cast<double>(k_joint_draw_share) * mmOf(joint.radius)) + k_flex_ring_mm;
}

/// \brief The unit zero-angle direction of an axis `axis`.
Point zeroOf(Point const& axis) {
    Point const forward{0.0, 1.0, 0.0};
    Point const up{0.0, 0.0, 1.0};
    Point const reference = std::fabs(dot(axis, forward)) > k_zero_switch_cos ? up : forward;
    return unit(minus(reference, times(axis, dot(reference, axis))));
}

/// \brief The mail surface of the centre or right part `i` (`mailSurface`, before mirroring).
std::optional<MailSurface> rightMailSurface(suit::SuitType suit, std::size_t i) {
    BodyPart const& part = suitCoreBody(suit)[i];
    BodyProportions const& body = suitGeometry(suit).body_proportions;
    Skeleton const& skeleton = suitSkeleton(suit);
    double const lap = rowLapMm(suit);
    auto const torso = [&](double top, double bottom) {
        double const forward = mmOf(part.a.forward);
        Point const from{0.0, forward, top};
        Point const to{0.0, forward, bottom};
        return MailSurface{.from = from,
                           .to = to,
                           .s_begin = 0.0,
                           .s_end = (top - bottom) + lap,
                           .part = i,
                           .zero = zeroOf(unit(minus(to, from)))};
    };
    auto const limb = [&](std::optional<BodyPartKind> near_joint,
                          std::optional<BodyPartKind> far_joint) {
        Point const from = pointOf(part.a);
        Point const to = pointOf(part.b);
        double const full = length(minus(to, from));
        return MailSurface{.from = from,
                           .to = to,
                           .s_begin = near_joint ? flexTrimMm(suit, *near_joint) : 0.0,
                           .s_end = full - (far_joint ? flexTrimMm(suit, *far_joint) : 0.0),
                           .part = i,
                           .zero = zeroOf(unit(minus(to, from)))};
    };
    switch (part.kind) {
        case BodyPartKind::k_yoke:
            return torso(mmOf(part.a.up) + mmOf(part.half_extents.up),
                         mmOf(part.a.up) - mmOf(part.half_extents.up));
        case BodyPartKind::k_chest:
            return torso(mmOf(body.shoulder_up), mmOf(body.chest_joint_up));
        case BodyPartKind::k_abdomen:
            return torso(mmOf(body.chest_joint_up), mmOf(body.abdomen_joint_up));
        case BodyPartKind::k_pelvis:
            return torso(mmOf(body.abdomen_joint_up), mmOf(body.crotch_up));
        case BodyPartKind::k_neck: {
            Point const from = pointOf(skeleton.joint[toUnderlying(Bone::k_head)]);
            Point const to = pointOf(skeleton.joint[toUnderlying(Bone::k_neck)]);
            return MailSurface{.from = from,
                               .to = to,
                               .s_begin = 0.0,
                               .s_end = length(minus(to, from)) + lap,
                               .part = i,
                               .zero = zeroOf(unit(minus(to, from)))};
        }
        case BodyPartKind::k_upper_arm:
            return limb(BodyPartKind::k_shoulder_joint, BodyPartKind::k_elbow_joint);
        case BodyPartKind::k_forearm:
            return limb(BodyPartKind::k_elbow_joint, std::nullopt);
        case BodyPartKind::k_thigh: {
            MailSurface surface = limb(std::nullopt, BodyPartKind::k_knee_joint);
            double const drop = surface.from[2] - surface.to[2];
            surface.s_begin = (surface.from[2] - mmOf(body.crotch_up)) *
                              length(minus(surface.to, surface.from)) / drop;
            return surface;
        }
        case BodyPartKind::k_shin:
            return limb(BodyPartKind::k_knee_joint, BodyPartKind::k_ankle_joint);
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            break;
    }
    return std::nullopt;
}

/// \brief The index of the right twin of part `i` (`i` itself for a centre or right part).
std::size_t rightTwin(suit::SuitType suit, std::size_t i) {
    BodyPart const& part = suitCoreBody(suit)[i];
    if (part.side != BodySide::k_left) return i;
    return partIndex(suit, part.kind, BodySide::k_right);
}

/// \brief The unit gradient of `field` at `p` by central differences of `k_normal_step_mm`.
template <typename Field>
Point gradientOf(Field const& field, Point const& p) {
    Point gradient{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        Point high = p;
        Point low = p;
        high[axis] += k_normal_step_mm;
        low[axis] -= k_normal_step_mm;
        gradient[axis] = (field(high) - field(low)) / (2.0 * k_normal_step_mm);
    }
    return unit(gradient);
}

/// \brief The outermost point of `field` on the ray `origin + direction t`, `t` from `reach` down
///   to 0 (`castSurface`).
template <typename Field>
std::optional<SurfacePoint> traceInward(Field const& field, Point const& origin,
                                        Point const& direction, double reach) {
    auto const at = [&](double t) { return plus(origin, times(direction, t)); };
    double outside_t = reach;
    double value = field(at(outside_t));
    if (value <= 0.0) return std::nullopt;
    double inside_t = 0.0;
    bool entered = false;
    while (outside_t > 0.0) {
        double const next = outside_t - std::max(value, k_cast_min_step_mm);
        if (next <= 0.0) break;
        double const next_value = field(at(next));
        if (next_value <= 0.0) {
            inside_t = next;
            entered = true;
            break;
        }
        outside_t = next;
        value = next_value;
    }
    if (!entered) {
        if (field(at(0.0)) > 0.0) return std::nullopt;
        inside_t = 0.0;
    }
    while (value > k_cast_tolerance_mm && outside_t - inside_t > k_cast_bracket_mm) {
        double const middle = (outside_t + inside_t) / 2.0;
        double const middle_value = field(at(middle));
        if (middle_value <= 0.0) {
            inside_t = middle;
        } else {
            outside_t = middle;
            value = middle_value;
        }
    }
    Point const point = at(outside_t);
    return SurfacePoint{.point = point, .normal = gradientOf(field, point)};
}

/// \brief Every keep-out sphere of a suit (orbs, stalk samples) as centre and radius, and its arm
///   sockets.
struct KeepOuts {
    std::vector<std::pair<Point, double>> spheres;
    std::vector<ArmSocket> sockets;
};

KeepOuts buildKeepOuts(suit::SuitType suit) {
    KeepOuts keep_outs;
    double const plate = mmOf(armorLayout(suit).plate_thickness);
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        keep_outs.spheres.emplace_back(pointOf(pod.center),
                                       mmOf(pod.radius) + k_orb_keep_out_extra_mm + plate);
    }
    for (ThrusterStalk const& stalk : thrusterStalks(suit)) {
        Point const span = minus(stalk.to, stalk.from);
        int const steps =
            std::max(1, static_cast<int>(std::ceil(length(span) / k_stalk_sample_mm)));
        for (int k = 0; k <= steps; ++k) {
            keep_outs.spheres.emplace_back(
                plus(stalk.from, times(span, static_cast<double>(k) / steps)),
                stalk.radius_mm + k_stalk_keep_out_extra_mm);
        }
    }
    keep_outs.sockets = armSockets(suit);
    return keep_outs;
}

KeepOuts const& cachedKeepOuts(suit::SuitType suit) {
    static std::array<KeepOuts, static_cast<std::size_t>(suit::SuitType::k_count)> const
        k_keep_outs{buildKeepOuts(suit::SuitType::k_light), buildKeepOuts(suit::SuitType::k_medium),
                    buildKeepOuts(suit::SuitType::k_heavy)};
    return k_keep_outs[static_cast<std::size_t>(suit)];
}

/// \brief `bodyPartOutsideMm` of `part` at `p`.
double partAt(BodyPart const& part, Point const& p) {
    return bodyPartOutsideMm(part, p[0], p[1], p[2]);
}

/// \brief Angles of a cast perimeter, and the spacing (mm) of the coverage samples.
constexpr int k_perimeter_angles = 64;
constexpr double k_coverage_step_mm = 5.0;
/// \brief `sin 45°`: a coverage sample whose normal's `up` exceeds this faces up or down.
constexpr double k_side_normal_up_max = 0.7071067811865476;

/// \brief The mail rows of a range: their count, the scaled scale length `L'` and pitch `p'`.
struct MailRows {
    int count = 0;
    double scaled_length = 0.0;
    double scaled_pitch = 0.0;
};

/// \brief The rows of `surface` for `layout` (`mailScales`).
MailRows mailRows(MailSurface const& surface, ArmorLayout const& layout) {
    double const scale_length = mmOf(layout.scale_length);
    double const pitch = scale_length * (1.0 - (layout.scale_overlap_percent / 100.0));
    double const range = surface.s_end - surface.s_begin;
    if (range < scale_length)
        return {.count = 0, .scaled_length = scale_length, .scaled_pitch = pitch};
    int const steps = static_cast<int>(std::floor(((range - scale_length) / pitch) + 0.5));
    double const scale = range / (scale_length + (steps * pitch));
    return {
        .count = steps + 1, .scaled_length = scale * scale_length, .scaled_pitch = scale * pitch};
}

/// \brief The length of the closed polyline through the casts of `surface` at `s` and
///   `k_perimeter_angles` equal angles; only consecutive successful casts add their distance.
double perimeterAt(suit::SuitType suit, MailSurface const& surface, double s) {
    std::array<std::optional<SurfacePoint>, k_perimeter_angles> casts{};
    for (int k = 0; k < k_perimeter_angles; ++k) {
        casts[static_cast<std::size_t>(k)] =
            castSurface(suit, surface, s, 2.0 * std::numbers::pi * k / k_perimeter_angles);
    }
    double perimeter = 0.0;
    for (std::size_t k = 0; k < casts.size(); ++k) {
        std::optional<SurfacePoint> const& here = casts[k];
        std::optional<SurfacePoint> const& next = casts[(k + 1) % casts.size()];
        if (here && next) perimeter += length(minus(next->point, here->point));
    }
    return perimeter;
}

/// \brief Whether `kind` is one of the torso boxes the hidden cut applies to.
bool torsoKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_yoke || kind == BodyPartKind::k_chest ||
           kind == BodyPartKind::k_abdomen || kind == BodyPartKind::k_pelvis;
}

/// \brief The joint kinds at the flex ends of a limb segment of `kind` (`mailSurface`).
std::vector<BodyPartKind> flexJoints(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_upper_arm:
            return {BodyPartKind::k_shoulder_joint, BodyPartKind::k_elbow_joint};
        case BodyPartKind::k_forearm:
            return {BodyPartKind::k_elbow_joint};
        case BodyPartKind::k_thigh:
            return {BodyPartKind::k_knee_joint};
        case BodyPartKind::k_shin:
            return {BodyPartKind::k_knee_joint, BodyPartKind::k_ankle_joint};
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            break;
    }
    return {};
}

/// \brief A vertex position as a body-frame point.
Point vertexPoint(EntityVertex const& vertex) {
    return {static_cast<double>(vertex.position[0]), static_cast<double>(vertex.position[1]),
            static_cast<double>(vertex.position[2])};
}

std::array<float, 3> toFloat3(Point const& p) {
    return {static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])};
}

Point toPoint(std::array<float, 3> const& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

/// \brief `chevron` mirrored across `right == 0`.
SurfaceChevron mirroredScale(SurfaceChevron chevron) {
    chevron.tip[0] = -chevron.tip[0];
    chevron.toward[0] = -chevron.toward[0];
    chevron.normal[0] = -chevron.normal[0];
    return chevron;
}

/// \brief Whether `scale` survives the cuts of `mailScales` on a part (`torso` its kind is one).
bool scaleKept(suit::SuitType suit, SurfaceChevron const& scale, bool torso) {
    EntityMeshData const mesh = buildSurfaceChevron(scale);
    bool hidden = torso;
    for (EntityVertex const& vertex : mesh.vertices) {
        Point const p = vertexPoint(vertex);
        if (armorKeepOutMm(suit, p) < 0.0) return false;
        if (hidden && chestBaseOutsideMm(suit, p[0], p[1], p[2]) >= 0.0) hidden = false;
    }
    return !hidden;
}

/// \brief A scale's frame for the coverage test (`mailGapsOf`).
struct ScaleFrame {
    Point tip;
    Point across;
    Point toward;
    Point normal;
    double half_width;
    double length;
    double depth;
};

ScaleFrame scaleFrame(SurfaceChevron const& scale) {
    Point const toward = toPoint(scale.toward);
    Point const normal = toPoint(scale.normal);
    double const length = scale.length;
    return {.tip = toPoint(scale.tip),
            .across = cross(normal, toward),
            .toward = toward,
            .normal = normal,
            .half_width = static_cast<double>(scale.width) / 2.0,
            .length = length,
            .depth = static_cast<double>(scale.point_share) * length};
}

/// \brief Whether sample `q` of normal `q_normal` lies under `frame` (`mailGapsOf`).
bool underScale(ScaleFrame const& frame, Point const& q, Point const& q_normal) {
    if (dot(q_normal, frame.normal) <= 0.0) return false;
    Point const rel = minus(q, frame.tip);
    double const a = dot(rel, frame.across);
    if (std::fabs(a) > frame.half_width) return false;
    double const y = dot(rel, frame.toward);
    double const dip = frame.depth * std::fabs(a) / frame.half_width;
    return y <= -dip && y >= -(frame.length - frame.depth) - dip;
}

}  // namespace

double mailCastOutsideMm(suit::SuitType suit, std::size_t i, std::array<double, 3> const& p) {
    BodyPart const& part = suitCoreBody(suit)[i];
    double const own = undersuitAt(suit, i, p);
    switch (part.kind) {
        case BodyPartKind::k_neck:
            return std::min(own, undersuitAt(suit, centreIndex(suit, BodyPartKind::k_yoke), p));
        case BodyPartKind::k_yoke:
            return std::min(own, chestBaseOutsideMm(suit, p[0], p[1], p[2]));
        case BodyPartKind::k_chest:
            return std::min(own, undersuitAt(suit, centreIndex(suit, BodyPartKind::k_abdomen), p));
        case BodyPartKind::k_abdomen:
            return std::min(own, undersuitAt(suit, centreIndex(suit, BodyPartKind::k_pelvis), p));
        case BodyPartKind::k_pelvis:
            return std::min(
                {own,
                 undersuitAt(suit, partIndex(suit, BodyPartKind::k_thigh, BodySide::k_right), p),
                 undersuitAt(suit, partIndex(suit, BodyPartKind::k_thigh, BodySide::k_left), p)});
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_shin:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            break;
    }
    return own;
}

std::optional<MailSurface> mailSurface(suit::SuitType suit, std::size_t i) {
    BodyPart const& part = suitCoreBody(suit)[i];
    if (!armorLayout(suit).scale_mail || !mailed(part.kind)) return std::nullopt;
    std::size_t const twin = rightTwin(suit, i);
    std::optional<MailSurface> surface = rightMailSurface(suit, twin);
    if (!surface || twin == i) return surface;
    surface->from = mirrored(surface->from);
    surface->to = mirrored(surface->to);
    surface->zero = mirrored(surface->zero);
    surface->part = i;
    return surface;
}

std::optional<SurfacePoint> castSurface(suit::SuitType suit, MailSurface const& surface, double s,
                                        double theta) {
    Point const axis = unit(minus(surface.to, surface.from));
    Point w = unit(cross(axis, surface.zero));
    bool const left = suitCoreBody(suit)[surface.part].side == BodySide::k_left;
    if (left ? w[0] > 0.0 : w[0] < 0.0) w = times(w, -1.0);
    Point const origin = plus(surface.from, times(axis, s));
    Point const direction = plus(times(surface.zero, std::cos(theta)), times(w, std::sin(theta)));
    auto const field = [&](Point const& p) { return mailCastOutsideMm(suit, surface.part, p); };
    return traceInward(field, origin, direction, k_mail_cast_reach_mm);
}

std::optional<SurfacePoint> castSheet(suit::SuitType suit, std::size_t i, double right, double up,
                                      int side) {
    auto const field = [&](Point const& p) { return mailCastOutsideMm(suit, i, p); };
    return traceInward(field, Point{right, 0.0, up}, Point{0.0, static_cast<double>(side), 0.0},
                       k_mail_cast_reach_mm);
}

std::vector<SurfaceChevron> mailScales(suit::SuitType suit, std::size_t i) {
    std::optional<MailSurface> const surface = mailSurface(suit, i);
    if (!surface) return {};
    std::size_t const twin = rightTwin(suit, i);
    if (twin != i) {
        std::vector<SurfaceChevron> scales = mailScales(suit, twin);
        for (SurfaceChevron& scale : scales) scale = mirroredScale(scale);
        return scales;
    }
    ArmorLayout const layout = armorLayout(suit);
    double const scale_thickness = mmOf(layout.scale_thickness);
    double const scale_width = mmOf(layout.scale_width);
    bool const torso = torsoKind(suitCoreBody(suit)[i].kind);
    MailRows const rows = mailRows(*surface, layout);
    std::vector<SurfaceChevron> scales;
    for (int row = 0; row < rows.count; ++row) {
        double const tip_at = surface->s_begin + rows.scaled_length + (row * rows.scaled_pitch);
        double const perimeter = perimeterAt(suit, *surface, tip_at - (rows.scaled_length / 2.0));
        double const rho = perimeter / (2.0 * std::numbers::pi);
        double const seated =
            rho > 0.0 ? std::ceil(std::numbers::pi / std::acos(rho / (rho + scale_thickness)))
                      : 3.0;
        int const columns =
            std::max({3, static_cast<int>(std::floor((perimeter / scale_width) + 0.5)),
                      static_cast<int>(seated)});
        double const width = (perimeter / columns) * (1.0 + (2.0 * k_surface_chevron_point_share));
        double const shift = row % 2 == 1 ? 0.5 : 0.0;
        for (int column = 0; column < columns; ++column) {
            double const theta = 2.0 * std::numbers::pi * (column + shift) / columns;
            std::optional<SurfacePoint> const tip = castSurface(suit, *surface, tip_at, theta);
            std::optional<SurfacePoint> const tail =
                castSurface(suit, *surface, tip_at - rows.scaled_length, theta);
            if (!tip || !tail) continue;
            Point const toward = unit(minus(tip->point, tail->point));
            Point const normal = unit(minus(tip->normal, times(toward, dot(tip->normal, toward))));
            SurfaceChevron const scale{
                .tip = toFloat3(tip->point),
                .toward = toFloat3(toward),
                .normal = toFloat3(normal),
                .width = static_cast<float>(width),
                .length = static_cast<float>(length(minus(tip->point, tail->point))),
                .thickness = static_cast<float>(scale_thickness),
                .lift = row > 0 ? static_cast<float>(2.0 * scale_thickness) : 0.0f,
                .tone = MeshTone::k_primary,
                .lip_tone = MeshTone::k_primary,
            };
            if (scaleKept(suit, scale, torso)) scales.push_back(scale);
        }
    }
    return scales;
}

std::vector<std::array<double, 3>> mailGapsOf(suit::SuitType suit, std::size_t i,
                                              std::span<SurfaceChevron const> scales) {
    std::optional<MailSurface> const surface = mailSurface(suit, i);
    if (!surface) return {};
    ArmorLayout const layout = armorLayout(suit);
    BodyPart const& part = suitCoreBody(suit)[i];
    bool const torso = torsoKind(part.kind);
    double const scale_length = mmOf(layout.scale_length);
    std::vector<std::pair<Point, double>> joints;
    for (BodyPartKind const joint : flexJoints(part.kind)) {
        joints.emplace_back(pointOf(suitCoreBody(suit)[partIndex(suit, joint, part.side)].a),
                            flexTrimMm(suit, joint));
    }
    std::vector<ScaleFrame> frames;
    frames.reserve(scales.size());
    for (SurfaceChevron const& scale : scales) frames.push_back(scaleFrame(scale));
    double const depth = k_surface_chevron_point_share * mailRows(*surface, layout).scaled_length;
    std::vector<std::array<double, 3>> gaps;
    for (int k = 0;; ++k) {
        double const s = surface->s_begin + depth + (k * k_coverage_step_mm);
        if (s > surface->s_end - depth) break;
        double const rho = perimeterAt(suit, *surface, s) / (2.0 * std::numbers::pi);
        if (!(rho > 0.0)) continue;
        double const step = k_coverage_step_mm / rho;
        for (int a = 0; a * step < 2.0 * std::numbers::pi; ++a) {
            std::optional<SurfacePoint> const sample = castSurface(suit, *surface, s, a * step);
            if (!sample) continue;
            Point const& q = sample->point;
            if (std::fabs(sample->normal[2]) > k_side_normal_up_max) continue;
            bool const near_joint = std::ranges::any_of(joints, [&](auto const& joint) {
                return length(minus(q, joint.first)) < joint.second;
            });
            if (near_joint) continue;
            if (torso && chestBaseOutsideMm(suit, q[0], q[1], q[2]) < -0.5) continue;
            if (armorKeepOutMm(suit, q) < scale_length) continue;
            bool const covered = std::ranges::any_of(frames, [&](ScaleFrame const& frame) {
                return underScale(frame, q, sample->normal);
            });
            if (!covered) gaps.push_back(q);
        }
    }
    return gaps;
}

std::vector<std::array<double, 3>> mailGaps(suit::SuitType suit, std::size_t i) {
    std::vector<SurfaceChevron> const scales = mailScales(suit, i);
    return mailGapsOf(suit, i, scales);
}

double armorKeepOutMm(suit::SuitType suit, std::array<double, 3> const& p) {
    KeepOuts const& keep_outs = cachedKeepOuts(suit);
    double value = std::numeric_limits<double>::infinity();
    for (auto const& [center, radius] : keep_outs.spheres) {
        value = std::min(value, length(minus(p, center)) - radius);
    }
    for (ArmSocket const& socket : keep_outs.sockets) {
        value = std::min(value, armSocketOutsideMm(socket, p[0], p[1], p[2]));
    }
    return value;
}

MilliMeterI32 armorPieceThickness(suit::SuitType suit, ArmorPiece piece) {
    ArmorLayout const layout = armorLayout(suit);
    MilliMeterI32 const inflation = suitGeometry(suit).body_proportions.inflation;
    MilliMeterI32 const undersuit = drawnInflation(BodyPartKind::k_chest, inflation);
    MilliMeterI32 const mail = layout.scale_mail ? 4 * layout.scale_thickness : 0 * mm;
    MilliMeterI32 const plate = layout.plate_thickness;
    auto const fitted = [&](MilliMeterI32 seat, I32 laps, MilliMeterI32 cap) {
        I32 const room = (inflation - seat).numerical_value_in(mm);
        I32 const per_lap = room >= 0 ? room / laps : -((-room + laps - 1) / laps);
        return std::min(cap, per_lap * mm);
    };
    switch (piece) {
        case ArmorPiece::k_stack:
            return fitted(undersuit + mail, 3, (plate.numerical_value_in(mm) / 3) * mm);
        case ArmorPiece::k_pauldron:
            return fitted(0 * mm, 4, plate);
        case ArmorPiece::k_forearm_shell:
        case ArmorPiece::k_shin_shell:
            return fitted(undersuit + mail, 1, plate);
        case ArmorPiece::k_shin_chevrons:
            return fitted(mail, 4, plate);
        case ArmorPiece::k_harness:
            return fitted(undersuit, 3, plate);
    }
    return plate;
}

double armorBoundOutsideMm(suit::SuitType suit, std::size_t i, std::array<double, 3> const& p) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    BodyPart const& part = body[i];
    MilliMeterI32 const inflation = suitGeometry(suit).body_proportions.inflation;
    auto const host = [&](std::size_t index) {
        return partAt(envelopePart(body[index], inflation), p);
    };
    auto const pack = [&] { return partAt(integratedPackPart(suit), p) - mailReachMm(suit); };
    auto const centre = [&](BodyPartKind kind) { return host(centreIndex(suit, kind)); };
    auto const same_side = [&](BodyPartKind kind) {
        return host(partIndex(suit, kind, part.side));
    };
    switch (part.kind) {
        case BodyPartKind::k_head:
            return helmetEnvelopeOutsideMm(suit, p[0], p[1], p[2]);
        case BodyPartKind::k_neck:
            return std::min(host(i), centre(BodyPartKind::k_yoke));
        case BodyPartKind::k_yoke:
            return std::min({host(i), centre(BodyPartKind::k_chest), pack()});
        case BodyPartKind::k_chest:
            return std::min({host(i), centre(BodyPartKind::k_abdomen), pack()});
        case BodyPartKind::k_abdomen:
            return std::min({host(i), centre(BodyPartKind::k_pelvis), pack()});
        case BodyPartKind::k_pelvis:
            return std::min(
                {host(i), host(partIndex(suit, BodyPartKind::k_thigh, BodySide::k_right)),
                 host(partIndex(suit, BodyPartKind::k_thigh, BodySide::k_left)), pack()});
        case BodyPartKind::k_forearm:
            return std::min(host(i), same_side(BodyPartKind::k_elbow_joint));
        case BodyPartKind::k_shin:
            return std::min({host(i), same_side(BodyPartKind::k_knee_joint),
                             same_side(BodyPartKind::k_ankle_joint)});
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            break;
    }
    return host(i);
}

}  // namespace unbound::render3d
