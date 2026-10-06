#include "src/unbound/animation/thruster_layout_check.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <string_view>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief The step (mm) between the samples along a connector axis or a strut.
constexpr double k_axis_sample_step_mm = 2.0;

/// \brief The polar step (degrees) and the azimuth count of a pan's mid-shell samples.
constexpr double k_pan_polar_step_deg = 3.0;
constexpr int k_pan_azimuths = 120;

/// \brief Distance below which a separating-axis candidate (a cross product of box axes) is
///   degenerate.
constexpr double k_axis_degenerate = 1e-9;

/// \brief How far one view's horizontal reach (mm) puts the check aim's target.
constexpr double k_check_target_mm = 10'000.0;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
V pointOf(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief `v` in millimetres.
V mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `a` as a vector.
V toV(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

/// \brief `ceil(max(0, x))` as whole millimetres.
I64 ceilPositive(double x) { return x > 0.0 ? static_cast<I64>(std::ceil(x - 1e-9)) : 0; }

/// \brief The pods of `layout`: its first `thrusterEntries` orbs.
struct Pods {
    std::array<ThrusterGeometry, k_max_thrusters> all;
    std::size_t count;
    [[nodiscard]] std::span<ThrusterGeometry const> span() const { return {all.data(), count}; }
};

/// \brief The pods of `layout` (`derivedThrusters`, `thrusterEntries` of them).
Pods podsOf(ThrusterLayout const& layout) {
    return Pods{.all = derivedThrusters(layout), .count = thrusterEntries(layout)};
}

/// \brief The index in `parts` of the part `kind` on `side`.
std::size_t partIndex(std::span<BodyPart const> parts, BodyPartKind kind, BodySide side) {
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].kind == kind && parts[i].side == side) return i;
    }
    return 0;
}

/// \brief The point of segment `a`-`b` nearest `p`.
V nearestOnSegment(V const& a, V const& b, V const& p) {
    V const ab = b - a;
    double const length_sq = dot(ab, ab);
    if (length_sq <= 0.0) return a;
    double const t = std::clamp(dot(p - a, ab) / length_sq, 0.0, 1.0);
    return a + ab * t;
}

/// \brief The bounding sphere `(centre, radius)` of `part`'s solid.
std::pair<V, double> partBound(BodyPart const& part) {
    V const a = pointOf(part.a);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return {a, mmOf(part.radius)};
        case BodyPartShape::k_capsule: {
            V const b = pointOf(part.b);
            return {(a + b) * 0.5,
                    (magnitude(b - a) / 2.0) + std::max(mmOf(part.radius), mmOf(part.end_radius))};
        }
        case BodyPartShape::k_ellipsoid:
            return {a, magnitude(pointOf(part.half_extents))};
        case BodyPartShape::k_box: {
            V half = pointOf(part.half_extents);
            half.x = std::max(half.x, mmOf(part.taper_bottom_half_right));
            return {a, magnitude(half)};
        }
    }
    return {a, 0.0};
}

/// \brief The bounding sphere of `box`.
std::pair<V, double> boxBound(WeaponBoxPose const& box) {
    return {mmOf(box.center), magnitude(mmOf(box.half_extents))};
}

/// \brief One obstacle of the fired-flame check, at rest in its bone's frame, with a bounding
///   sphere; `owner` the pod whose own flame skips it (`k_no_skip` for none).
struct Obstacle {
    Bone bone;
    FiredObstacle kind;
    std::size_t obstacle;
    V center;
    double bound;
    std::size_t skip_pod;
    std::function<double(V const&)> outside;
};

constexpr std::size_t k_no_skip = static_cast<std::size_t>(-1);

/// \brief The point of world `p` in bone `bone`'s rest frame (body frame at rest).
V toRest(SkeletonPose const& torso, Skeleton const& skeleton, Bone bone, V const& p) {
    BoneFrame const& frame = torso.bones[toUnderlying(bone)];
    V const rel = p - mmOf(frame.origin);
    return pointOf(skeleton.joint[toUnderlying(bone)]) +
           V{dot(rel, frame.right), dot(rel, frame.forward), dot(rel, frame.up)};
}

/// \brief World direction `d` in bone `bone`'s axes.
V dirToRest(SkeletonPose const& torso, Bone bone, V const& d) {
    BoneFrame const& frame = torso.bones[toUnderlying(bone)];
    return {dot(d, frame.right), dot(d, frame.forward), dot(d, frame.up)};
}

/// \brief Whether the flame from rest-frame outlet `outlet` along unit `axis` (orb radius
///   `radius`, flame length `length`) comes within `f_j + margin` of `outside` at a sample
///   (`flameObstaclePart`'s sampling), culled by the bounding sphere `(center, bound)`.
bool flameMeets(V const& outlet, V const& axis, MilliMeterI32 radius, double length,
                V const& center, double bound, std::function<double(V const&)> const& outside) {
    double const step = unbound::detail::k_exhaust_sample_step_mm;
    double const margin = k_thruster_clearance_margin_mm;
    double const widest = thrusterFlameRadiusMm(radius, 0.0, length);
    double const reach = bound + widest + margin + 1.0;
    V const to_center = center - outlet;
    double const along = dot(to_center, axis);
    double const across_sq = dot(to_center, to_center) - (along * along);
    if (across_sq > reach * reach) return false;
    double const half = std::sqrt((reach * reach) - across_sq);
    double const low = std::max(0.0, along - half);
    double const high = std::min(length, along + half);
    if (low > high) return false;
    auto const last = static_cast<std::int64_t>(std::ceil(length / step));
    std::int64_t const first =
        std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(low / step)) - 1);
    std::int64_t const final_sample =
        std::min(last, static_cast<std::int64_t>(std::ceil(high / step)) + 1);
    for (std::int64_t k = first; k <= final_sample; ++k) {
        double const a = std::min(step * static_cast<double>(k), length);
        if (outside(outlet + (axis * a)) < thrusterFlameRadiusMm(radius, a, length) + margin) {
            return true;
        }
    }
    return false;
}

/// \brief The projection half width of `box` onto unit `n`.
double projectedRadius(WeaponBoxPose const& box, V const& n) {
    V const h = mmOf(box.half_extents);
    return (std::fabs(dot(box.right, n)) * h.x) + (std::fabs(dot(box.up, n)) * h.y) +
           (std::fabs(dot(box.forward, n)) * h.z);
}

/// \brief How far (mm, >= 0) `a` must move down along `(0, 0, 1)` to lie below `b`: the moves `t`
///   along up for which the two boxes overlap form an interval `(low, high)` (the intersection of
///   the 15 separating axes' overlap intervals; empty when an axis without an up component already
///   separates them), and the result is `max(0, -low)` (0 for an empty interval). So it is 0 when
///   `a` already lies below `b` or beside it, and positive when it overlaps `b` or lies above it.
double downSeparation(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    std::array<V, 3> const axes_a{a.right, a.up, a.forward};
    std::array<V, 3> const axes_b{b.right, b.up, b.forward};
    std::vector<V> axes(axes_a.begin(), axes_a.end());
    axes.insert(axes.end(), axes_b.begin(), axes_b.end());
    for (V const& x : axes_a) {
        for (V const& y : axes_b) {
            V const n = cross(x, y);
            if (magnitude(n) > k_axis_degenerate) axes.push_back(normalized(n));
        }
    }
    V const up{0.0, 0.0, 1.0};
    V const ca = mmOf(a.center);
    V const cb = mmOf(b.center);
    double low = -std::numeric_limits<double>::infinity();
    double high = std::numeric_limits<double>::infinity();
    for (V const& n : axes) {
        double const pa = dot(ca, n);
        double const pb = dot(cb, n);
        double const ra = projectedRadius(a, n);
        double const rb = projectedRadius(b, n);
        double const shift = dot(up, n);
        if (std::fabs(shift) <= k_axis_degenerate) {
            if (pa + ra <= pb - rb || pa - ra >= pb + rb) return 0.0;
            continue;
        }
        double const first = ((pb - rb) - (pa + ra)) / shift;
        double const second = ((pb + rb) - (pa - ra)) / shift;
        low = std::max(low, std::min(first, second));
        high = std::min(high, std::max(first, second));
    }
    if (low >= high) return 0.0;
    return std::max(0.0, -low);
}

/// \brief The smallest distance from `p` to a solid of `stows`.
double stowDistance(std::span<ArmLayoutStow const> stows, V const& p) {
    double best = std::numeric_limits<double>::infinity();
    for (ArmLayoutStow const& stow : stows) {
        for (std::size_t s = 0; s < stow.solid_count; ++s) {
            best = std::min(best, weaponBoxOutsideMm(stow.solids[s], p));
        }
    }
    return best;
}

/// \brief Two unit vectors orthogonal to unit `axis` and to each other.
std::pair<V, V> perpendicularPair(V const& axis) {
    V const ref = std::fabs(axis.z) < 0.9 ? V{0.0, 0.0, 1.0} : V{1.0, 0.0, 0.0};
    V const first = normalized(cross(axis, ref));
    return {first, cross(axis, first)};
}

/// \brief The stow-depth term of `mount` against `stows` (`thrusterLayoutExcess`).
double mountStowDepth(ThrusterMount const& mount, std::span<ArmLayoutStow const> stows) {
    double depth = 0.0;
    if (mount.connector.has_value()) {
        V const a = toV((*mount.connector)[0]);
        V const b = toV((*mount.connector)[1]);
        double const length = magnitude(b - a);
        for (double s = 0.0;; s += k_axis_sample_step_mm) {
            double const at = std::min(s, length);
            V const x = length > 0.0 ? a + (b - a) * (at / length) : a;
            depth = std::max(depth, mount.connector_radius_mm - stowDistance(stows, x));
            if (at >= length) break;
        }
    }
    if (mount.pan_deg > 0.0) {
        V const c = toV(mount.center);
        V const s = toV(mount.axis);
        auto const [e1, e2] = perpendicularPair(s);
        double const radius = mount.pan_inner_mm + (mount.pan_thickness_mm / 2.0);
        double const w = mount.pan_thickness_mm / 2.0;
        for (double polar = 0.0; polar <= mount.pan_deg + 1e-9; polar += k_pan_polar_step_deg) {
            double const theta = polar * std::numbers::pi / 180.0;
            for (int k = 0; k < k_pan_azimuths; ++k) {
                double const phi = 2.0 * std::numbers::pi * k / k_pan_azimuths;
                V const dir = (s * std::cos(theta)) +
                              (((e1 * std::cos(phi)) + (e2 * std::sin(phi))) * std::sin(theta));
                depth = std::max(depth, w - stowDistance(stows, c + (dir * radius)));
                if (polar == 0.0) break;
            }
        }
    }
    return depth;
}

/// \brief The strut-body depth of the `k_yoked` `mount` over `parts` (pack excluded).
double strutBodyDepth(ThrusterMount const& mount, std::span<BodyPart const> parts) {
    if (!mount.connector.has_value()) return 0.0;
    V const a = toV((*mount.connector)[0]);
    V const b = toV((*mount.connector)[1]);
    double const length = magnitude(b - a);
    double const w = mount.connector_radius_mm;
    double const end = length - (2.0 * w);
    double depth = 0.0;
    for (double s = 0.0; s <= end + 1e-9; s += k_axis_sample_step_mm) {
        V const x = a + (b - a) * (s / length);
        for (BodyPart const& part : parts) {
            if (!isThrusterObstacle(part.kind) || part.kind == BodyPartKind::k_backpack ||
                part.kind == mount.host_kind) {
                continue;
            }
            depth = std::max(depth, w - bodyPartOutsideMm(part, x.x, x.y, x.z));
        }
    }
    return depth;
}

/// \brief The distance (mm; 0 inside) from `x` to the part of `mount`'s connector outside the
///   ball of radius `ball` about the mount's centre: the connector's axis runs along `mount.axis`
///   through the centre, so in the half plane `(u, v)` (along the axis, off it) the region is the
///   connector's stadium less the disc of radius `ball`, and its nearest point is the stadium's
///   nearest boundary point when that lies outside the ball, the radial projection onto the circle
///   when that lies in the stadium, or a point where the circle crosses the stadium's boundary.
double connectorOutsideBallMm(ThrusterMount const& mount, double ball, V const& x) {
    if (!mount.connector.has_value()) return std::numeric_limits<double>::infinity();
    V const c = toV(mount.center);
    V const s = toV(mount.axis);
    V const rel = x - c;
    double const u = dot(rel, s);
    double const v = std::sqrt(std::max(0.0, dot(rel, rel) - (u * u)));
    double const u0 = dot(toV((*mount.connector)[0]) - c, s);
    double const u1 = dot(toV((*mount.connector)[1]) - c, s);
    double const w = mount.connector_radius_mm;
    double const along = std::clamp(u, u0, u1);
    double const axis_distance = std::hypot(u - along, v);
    double const radial = std::hypot(u, v);
    if (axis_distance <= w && radial >= ball) return 0.0;
    auto const in_stadium = [&](double pu, double pv) {
        return std::hypot(pu - std::clamp(pu, u0, u1), pv) <= w + 1e-9;
    };
    double best = std::numeric_limits<double>::infinity();
    if (axis_distance > w) {
        double const scale = w / axis_distance;
        double const pu = along + ((u - along) * scale);
        double const pv = v * scale;
        if (std::hypot(pu, pv) >= ball) best = axis_distance - w;
    }
    if (radial > 0.0) {
        double const pu = u * ball / radial;
        double const pv = v * ball / radial;
        if (in_stadium(pu, pv)) best = std::min(best, std::fabs(radial - ball));
    }
    std::vector<std::array<double, 2>> crossings;
    if (w < ball) {
        double const cu = std::sqrt((ball * ball) - (w * w));
        if (cu >= u0 && cu <= u1) crossings.push_back({cu, w});
    }
    for (double const end : {u0, u1}) {
        if (end <= 0.0) continue;
        double const cu = ((ball * ball) - (w * w) + (end * end)) / (2.0 * end);
        double const cv_sq = (ball * ball) - (cu * cu);
        if (cv_sq < 0.0) continue;
        bool const outer_side = end == u0 ? cu <= u0 : cu >= u1;
        if (outer_side) crossings.push_back({cu, std::sqrt(cv_sq)});
    }
    for (std::array<double, 2> const& p : crossings) {
        best = std::min(best, std::hypot(u - p[0], v - p[1]));
    }
    return best;
}

/// \brief The obstacles of the fired-flame check for candidate `c` (Design §Fired flames).
std::vector<Obstacle> checkObstacles(suit::SuitType suit, ThrusterCandidate const& c,
                                     std::span<BodyPart const> body,
                                     std::span<ThrusterGeometry const> pods,
                                     std::vector<ThrusterMount> const& mounts,
                                     std::vector<ArmLayoutStow> const& stows) {
    std::vector<Obstacle> obstacles;
    for (std::size_t j = 0; j < body.size(); ++j) {
        BodyPart const& part = body[j];
        if (!isThrusterObstacle(part.kind)) continue;
        auto const [center, bound] = partBound(part);
        obstacles.push_back(Obstacle{
            .bone = bodyPartBones(part.kind, part.side).bone,
            .kind = FiredObstacle::k_body_part,
            .obstacle = j,
            .center = center,
            .bound = bound,
            .skip_pod = k_no_skip,
            .outside = [part](V const& p) { return bodyPartOutsideMm(part, p.x, p.y, p.z); }});
    }
    for (std::size_t s = 0; s < stows.size(); ++s) {
        for (std::size_t k = 0; k < stows[s].solid_count; ++k) {
            WeaponBoxPose const box = stows[s].solids[k];
            auto const [center, bound] = boxBound(box);
            obstacles.push_back(
                Obstacle{.bone = Bone::k_chest,
                         .kind = FiredObstacle::k_stow,
                         .obstacle = s,
                         .center = center,
                         .bound = bound,
                         .skip_pod = k_no_skip,
                         .outside = [box](V const& p) { return weaponBoxOutsideMm(box, p); }});
        }
    }
    for (ThrusterMount const& mount : mounts) {
        Bone const bone = thrusterBone(pods[mount.pod]);
        V const center = toV(mount.center);
        if (mount.pan_deg > 0.0) {
            ThrusterMount pan = mount;
            pan.connector.reset();
            obstacles.push_back(Obstacle{
                .bone = bone,
                .kind = FiredObstacle::k_pan,
                .obstacle = mount.pod,
                .center = center,
                .bound = mount.pan_inner_mm + mount.pan_thickness_mm,
                .skip_pod = k_no_skip,
                .outside = [pan](V const& p) { return mountOutsideMm(pan, p.x, p.y, p.z); }});
        }
        if (mount.connector.has_value()) {
            ThrusterMount connector = mount;
            connector.pan_deg = 0.0;
            V const a = toV((*mount.connector)[0]);
            V const b = toV((*mount.connector)[1]);
            obstacles.push_back(
                Obstacle{.bone = bone,
                         .kind = FiredObstacle::k_connector,
                         .obstacle = mount.pod,
                         .center = (a + b) * 0.5,
                         .bound = (magnitude(b - a) / 2.0) + mount.connector_radius_mm,
                         .skip_pod = k_no_skip,
                         .outside = [connector](V const& p) {
                             return mountOutsideMm(connector, p.x, p.y, p.z);
                         }});
        }
        if (mount.kind == ThrusterMountKind::k_yoked) {
            double const yoke = yokeBoundMm(mount);
            obstacles.push_back(Obstacle{
                .bone = bone,
                .kind = FiredObstacle::k_yoke,
                .obstacle = mount.pod,
                .center = center,
                .bound = yoke,
                .skip_pod = mount.pod,
                .outside = [center, yoke](V const& p) { return magnitude(p - center) - yoke; }});
        }
    }
    BodyPart const pack = integratedPackPart(c.body);
    auto const [pack_center, pack_bound] = partBound(pack);
    std::span<BodyPart const> const core = suitCoreBody(suit);
    BodyPart const& core_chest = core[partIndex(core, BodyPartKind::k_chest, BodySide::k_center)];
    auto const [chest_center, chest_bound] = partBound(core_chest);
    V const base_center = (chest_center + pack_center) * 0.5;
    double const base_bound = std::max(magnitude(chest_center - base_center) + chest_bound,
                                       magnitude(pack_center - base_center) + pack_bound) +
                              packBlendMm(suit) + mmOf(c.body.inflation);
    BodyProportions const proportions = c.body;
    obstacles.push_back(Obstacle{.bone = Bone::k_chest,
                                 .kind = FiredObstacle::k_chest_base,
                                 .obstacle = 0,
                                 .center = base_center,
                                 .bound = base_bound,
                                 .skip_pod = k_no_skip,
                                 .outside = [suit, proportions](V const& p) {
                                     return chestBaseOutsideMm(suit, proportions, p.x, p.y, p.z);
                                 }});
    std::vector<ArmSocket> const sockets = armSockets(suit);
    for (std::size_t s = 0; s < sockets.size(); ++s) {
        ArmSocket const socket = sockets[s];
        double const j = socket.joint_radius_mm;
        obstacles.push_back(Obstacle{
            .bone = Bone::k_chest,
            .kind = FiredObstacle::k_socket,
            .obstacle = s,
            .center = toV(socket.root),
            .bound = (k_socket_depth_share[0] * j) + (k_socket_radius_share[2] * j) +
                     k_socket_radius_extra_mm[2],
            .skip_pod = k_no_skip,
            .outside = [socket](V const& p) { return armSocketOutsideMm(socket, p.x, p.y, p.z); }});
    }
    if (armorLayout(suit).strap_band_rows > 0) {
        BodyPart const harness = envelopePart(core_chest, c.body.inflation);
        auto const [center, bound] = partBound(harness);
        obstacles.push_back(Obstacle{.bone = Bone::k_chest,
                                     .kind = FiredObstacle::k_harness,
                                     .obstacle = 0,
                                     .center = center,
                                     .bound = bound,
                                     .skip_pod = k_no_skip,
                                     .outside = [harness](V const& p) {
                                         return bodyPartOutsideMm(harness, p.x, p.y, p.z);
                                     }});
    }
    return obstacles;
}

}  // namespace

double weaponBoxOutsideMm(WeaponBoxPose const& box, Vec3<double> const& p) {
    V const rel = p - mmOf(box.center);
    V const h = mmOf(box.half_extents);
    V const q{std::fabs(dot(rel, box.right)) - h.x, std::fabs(dot(rel, box.up)) - h.y,
              std::fabs(dot(rel, box.forward)) - h.z};
    V const outer{std::max(q.x, 0.0), std::max(q.y, 0.0), std::max(q.z, 0.0)};
    return magnitude(outer) + std::min(std::max({q.x, q.y, q.z}), 0.0);
}

double thrusterOrbGapMm(std::span<BodyPart const> parts, ThrusterGeometry const& pod) {
    V const c = pointOf(pod.center);
    double best = std::numeric_limits<double>::infinity();
    for (BodyPart const& part : parts) {
        if (!isThrusterObstacle(part.kind)) continue;
        best = std::min(best, bodyPartOutsideMm(part, c.x, c.y, c.z));
    }
    return best - mmOf(pod.radius);
}

double thrusterOrbGapMinMm(ThrusterRole role) {
    if (thrusterMountKind(role) == ThrusterMountKind::k_pan_only) return 0.0;
    return k_mount_orb_gap_mm + (2.5 * k_mount_fork_tube_mm);
}

double thrusterShoulderRestUpMm(BodyProportions const& body, MilliMeterI32 radius) {
    return mmOf(body.shoulder_up + body.shoulder_joint_radius +
                drawnInflation(BodyPartKind::k_shoulder_joint, body.inflation) + radius);
}

double thrusterOrbGapMaxMm(ThrusterRole role, MilliMeterI32 radius, BodyProportions const& body) {
    if (role != ThrusterRole::k_shoulder) return mmOf(radius);
    return mmOf(body.shoulder_joint_radius +
                drawnInflation(BodyPartKind::k_shoulder_joint, body.inflation) + radius);
}

bool stowFitDeferred(suit::SuitType suit) { return suit == suit::SuitType::k_heavy; }

I64 thrusterCapsulePokeMm(suit::SuitType suit, ThrusterGeometry const& pod) {
    I64 const right = pod.center.right.numerical_value_in(mm);
    I64 const forward = pod.center.forward.numerical_value_in(mm);
    auto const horizontal = static_cast<I64>(
        std::ceil(std::sqrt(static_cast<double>((right * right) + (forward * forward))) - 1e-12));
    I64 const poke = horizontal + pod.radius.numerical_value_in(mm) -
                     suit::describe(suit).radius.numerical_value_in(mm);
    return std::max<I64>(0, poke);
}

std::vector<ThrusterCheckPose> thrusterCheckPoses() {
    std::vector<ThrusterCheckPose> poses;
    poses.push_back({"rest", BodyMotion{}, 0.0, false});
    for (double const sign : {1.0, -1.0}) {
        BodyMotion pitch;
        pitch.root_pitch = sign * k_air_lean_max;
        poses.push_back({sign > 0 ? "root_pitch+" : "root_pitch-", pitch, 0.0, false});
        BodyMotion roll;
        roll.root_roll = sign * k_air_lean_max;
        poses.push_back({sign > 0 ? "root_roll+" : "root_roll-", roll, 0.0, false});
        poses.push_back(
            {sign > 0 ? "stand_view+60" : "stand_view-60", BodyMotion{}, sign * 60.0, true});
    }
    poses.push_back({"stand_view-89", BodyMotion{}, -89.0, true});
    poses.push_back({"stand_view+89", BodyMotion{}, 89.0, true});
    return poses;
}

ThrusterCheckScene thrusterCheckScene(suit::SuitType suit, ThrusterCheckPose const& pose) {
    ThrusterCheckScene scene;
    scene.state.suit_type = suit;
    scene.state.body.grounded = pose.standing_target;
    scene.state.body.jetting = true;
    double const pitch = pose.view_pitch_deg * std::numbers::pi / 180.0;
    V const frame{0.0, std::cos(pitch), std::sin(pitch)};
    scene.aim = WeaponAim{.frame = frame,
                          .target = Vec3<Length>{0.0 * mm, frame.y * k_check_target_mm * mm,
                                                 frame.z * k_check_target_mm * mm}};
    scene.motion = pose.standing_target ? bodyMotionTarget(scene.state, scene.aim) : pose.motion;
    scene.torso = torsoSkeletonPose(scene.state, scene.aim.frame, scene.motion);
    return scene;
}

ThrusterCheckFiring thrusterCheckFiring(suit::SuitType suit, ThrusterCandidate const& c,
                                        ThrusterClearance const& clearance,
                                        ThrusterCheckScene const& scene, std::size_t exhaust,
                                        MilliMeterF64 length) {
    Pods const pods = podsOf(c.layout);
    ThrusterCheckFiring firing;
    firing.count = pods.count;
    std::array<ThrusterPodInput, k_max_thrusters> inputs{};
    for (std::size_t i = 0; i < pods.count; ++i) {
        Bone const bone = thrusterBone(pods.all[i]);
        BoneFrame const& frame = scene.torso.bones[toUnderlying(bone)];
        firing.centers[i] = mmOf(restPointOn(suit, scene.torso, bone, pods.all[i].center));
        inputs[i] = {.center_mm = firing.centers[i],
                     .right = frame.right,
                     .forward = frame.forward,
                     .up = frame.up};
    }
    JetDirection const g = k_jet_directions[exhaust];
    V const w = normalized(
        V{static_cast<double>(g.out), static_cast<double>(g.forward), static_cast<double>(g.up)});
    firing.fires = thrusterFiring(suit, clearance,
                                  std::span<ThrusterPodInput const>(inputs.data(), pods.count),
                                  V{0.0, 1.0, 0.0}, w, true, length);
    return firing;
}

std::vector<FiredFlameHit> thrusterFiredFlameHits(suit::SuitType suit, ThrusterCandidate const& c,
                                                  MilliMeterF64 length) {
    std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
    Pods const pods = podsOf(c.layout);
    ThrusterClearance const clearance = buildThrusterClearance(body, pods.span(), length);
    std::vector<ThrusterMount> const mounts = thrusterMounts(suit, c, length);
    std::vector<ArmLayoutStow> const stows =
        armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout));
    std::vector<Obstacle> const obstacles =
        checkObstacles(suit, c, body, pods.span(), mounts, stows);
    Skeleton const& skeleton = suitSkeleton(suit);
    double const reach = length.numerical_value_in(mm);
    std::vector<ThrusterCheckPose> const poses = thrusterCheckPoses();
    std::vector<FiredFlameHit> hits;
    for (std::size_t p = 0; p < poses.size(); ++p) {
        ThrusterCheckScene const scene = thrusterCheckScene(suit, poses[p]);
        for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
            ThrusterCheckFiring const firing =
                thrusterCheckFiring(suit, c, clearance, scene, e, length);
            for (std::size_t i = 0; i < pods.count; ++i) {
                if (!firing.fires[i].firing) continue;
                ThrusterGeometry const& pod = pods.all[i];
                V const axis = firing.fires[i].axis;
                V const outlet =
                    firing.centers[i] + (axis * (k_pod_outlet_depth_share * mmOf(pod.radius)));
                auto const meets = [&](Bone bone, V const& center, double bound,
                                       std::function<double(V const&)> const& outside) {
                    return flameMeets(toRest(scene.torso, skeleton, bone, outlet),
                                      dirToRest(scene.torso, bone, axis), pod.radius, reach, center,
                                      bound, outside);
                };
                ThrusterMount const& own = mounts[i];
                double const own_radius = mmOf(pod.radius);
                for (Obstacle const& o : obstacles) {
                    if (o.skip_pod == i) continue;
                    bool const own_connector =
                        o.kind == FiredObstacle::k_connector && o.obstacle == i;
                    bool const met =
                        own_connector ? meets(o.bone, o.center, o.bound,
                                              [&own, own_radius](V const& x) {
                                                  return connectorOutsideBallMm(own, own_radius, x);
                                              })
                                      : meets(o.bone, o.center, o.bound, o.outside);
                    if (met) hits.push_back({p, e, i, o.kind, o.obstacle});
                }
                if (own.kind != ThrusterMountKind::k_yoked) continue;
                Bone const bone = thrusterBone(pod);
                V const pivot = yokePivotAxis(toV(own.axis), dirToRest(scene.torso, bone, axis),
                                              V{0.0, 0.0, 1.0}, V{1.0, 0.0, 0.0});
                bool const yoke_hit = meets(
                    bone, toV(own.center), yokeBoundMm(own),
                    [&own, pivot](V const& x) { return yokeOutsideMm(own, pivot, x.x, x.y, x.z); });
                if (yoke_hit) hits.push_back({p, e, i, FiredObstacle::k_yoke, i});
            }
        }
    }
    std::ranges::sort(hits);
    auto const [first, last] = std::ranges::unique(hits);
    hits.erase(first, last);
    return hits;
}

ThrusterMountRow thrusterShoulderStrutRow(suit::SuitType suit, ThrusterCandidate const& c,
                                          MilliMeterF64 length) {
    ThrusterMountRow row = c.mounts;
    std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
    Pods const pods = podsOf(c.layout);
    ThrusterClearance const clearance = buildThrusterClearance(body, pods.span(), length);
    Skeleton const& skeleton = suitSkeleton(suit);
    double const reach = length.numerical_value_in(mm);
    struct Flame {
        std::size_t pod;
        V outlet;
        V axis;
    };
    std::vector<Flame> flames;
    for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
        ThrusterCheckScene const scene = thrusterCheckScene(suit, pose);
        for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
            ThrusterCheckFiring const firing =
                thrusterCheckFiring(suit, c, clearance, scene, e, length);
            for (std::size_t i = 0; i < pods.count; ++i) {
                ThrusterGeometry const& pod = pods.all[i];
                if (!firing.fires[i].firing || pod.role != ThrusterRole::k_shoulder) continue;
                Bone const bone = thrusterBone(pod);
                V const axis = firing.fires[i].axis;
                V const outlet =
                    firing.centers[i] + (axis * (k_pod_outlet_depth_share * mmOf(pod.radius)));
                flames.push_back({i, toRest(scene.torso, skeleton, bone, outlet),
                                  dirToRest(scene.torso, bone, axis)});
            }
        }
    }
    for (std::size_t q = 0; q < c.layout.pair_count; ++q) {
        if (c.layout.right[q].role != ThrusterRole::k_shoulder) continue;
        for (int deg = k_shoulder_strut_max_deg; deg >= 0; --deg) {
            ThrusterCandidate trial = c;
            trial.mounts.strut_deg[q] = static_cast<U8>(deg);
            row.strut_deg[q] = static_cast<U8>(deg);
            std::vector<ThrusterMount> const mounts = thrusterMounts(suit, trial, length);
            bool clear = true;
            for (Flame const& flame : flames) {
                if (flame.pod / 2 != q) continue;
                ThrusterMount const& own = mounts[flame.pod];
                MilliMeterI32 const radius = pods.all[flame.pod].radius;
                double const own_radius = mmOf(radius);
                auto const [a, b] = *own.connector;
                bool const strut_hit =
                    flameMeets(flame.outlet, flame.axis, radius, reach, (toV(a) + toV(b)) * 0.5,
                               (magnitude(toV(b) - toV(a)) / 2.0) + own.connector_radius_mm,
                               [&own, own_radius](V const& x) {
                                   return connectorOutsideBallMm(own, own_radius, x);
                               });
                V const pivot =
                    yokePivotAxis(toV(own.axis), flame.axis, V{0.0, 0.0, 1.0}, V{1.0, 0.0, 0.0});
                bool const yoke_hit = flameMeets(
                    flame.outlet, flame.axis, radius, reach, toV(own.center), yokeBoundMm(own),
                    [&own, pivot](V const& x) { return yokeOutsideMm(own, pivot, x.x, x.y, x.z); });
                if (strut_hit || yoke_hit) {
                    clear = false;
                    break;
                }
            }
            if (clear) break;
            if (deg == 0) row.strut_deg[q] = 0;
        }
    }
    return row;
}

I64 stowFitDepthMm(suit::SuitType suit, ThrusterCandidate const& c) {
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    if (capacity.small == 0 || capacity.medium == 0) return 0;
    std::vector<ArmLayoutStow> const stows =
        armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout));
    I64 depth = 0;
    for (ArmLayoutStow const& small : stows) {
        if (small.carrier != weapon::WeaponCategoryType::k_small) continue;
        for (ArmLayoutStow const& medium : stows) {
            if (medium.carrier != weapon::WeaponCategoryType::k_medium) continue;
            for (std::size_t a = 0; a < small.solid_count; ++a) {
                for (std::size_t b = 0; b < medium.solid_count; ++b) {
                    depth += ceilPositive(downSeparation(small.solids[a], medium.solids[b]));
                }
            }
        }
    }
    return depth;
}

bool coverageExempt(suit::SuitType suit, ThrusterCheckPose const& pose, std::size_t exhaust) {
    (void)suit;
    std::string_view const name(pose.name);
    return (name == "root_pitch-" || name == "stand_view+89") &&
           k_jet_directions[exhaust] == JetDirection{.out = 0, .forward = 1, .up = 0};
}

std::size_t thrusterCoverageDeficit(suit::SuitType suit, ThrusterCandidate const& c,
                                    MilliMeterF64 length) {
    std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
    Pods const pods = podsOf(c.layout);
    ThrusterClearance const clearance = buildThrusterClearance(body, pods.span(), length);
    std::size_t deficit = 0;
    for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
        ThrusterCheckScene const scene = thrusterCheckScene(suit, pose);
        for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
            if (coverageExempt(suit, pose, e)) continue;
            ThrusterCheckFiring const firing =
                thrusterCheckFiring(suit, c, clearance, scene, e, length);
            std::size_t firing_count = 0;
            for (std::size_t i = 0; i < pods.count; ++i) {
                firing_count += firing.fires[i].firing ? 1 : 0;
            }
            if (firing_count < k_thruster_min_firing) {
                deficit += k_thruster_min_firing - firing_count;
            }
        }
    }
    return deficit;
}

I64 ThrusterExcessTerms::total() const {
    I64 sum = pack_cap + stow_fit + coverage;
    for (ThrusterTwinExcess const& t : twins) {
        sum += t.gap_high + t.gap_low + t.poke + t.stow_keep_out + t.mount_stow + t.strut_body +
               t.shoulder_rest + t.main_height;
    }
    return sum;
}

ThrusterExcessTerms thrusterExcessTerms(suit::SuitType suit, ThrusterCandidate const& c,
                                        MilliMeterF64 length) {
    std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
    Pods const pods = podsOf(c.layout);
    std::vector<ThrusterMount> const mounts = thrusterMounts(suit, c, length);
    std::vector<ArmLayoutStow> const stows =
        armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout));
    ThrusterExcessTerms terms{
        .pack_cap = ceilPositive(mmOf(c.body.backpack_bottom_up) -
                                 mmOf(k_pack_bottom_up_cap[toUnderlying(suit)])),
        .stow_fit = stowFitDeferred(suit) ? 0 : stowFitDepthMm(suit, c),
        .coverage = static_cast<I64>(thrusterCoverageDeficit(suit, c, length)),
        .twins = {}};
    for (std::size_t i = 1; i < pods.count; i += 2) {
        ThrusterGeometry const& pod = pods.all[i];
        ThrusterMount const& mount = mounts[i];
        double const r = mmOf(pod.radius);
        double const gap = thrusterOrbGapMm(body, pod);
        bool const yoked = mount.kind == ThrusterMountKind::k_yoked;
        double const rho = yoked ? yokeBoundMm(mount) : r;
        double const up = mmOf(pod.center.up);
        ThrusterTwinExcess twin{
            .role = pod.role,
            .gap_high = ceilPositive(gap - thrusterOrbGapMaxMm(pod.role, pod.radius, c.body)),
            .gap_low = ceilPositive(thrusterOrbGapMinMm(pod.role) - gap),
            .poke = thrusterCapsulePokeMm(suit, pod),
            .stow_keep_out = ceilPositive(rho - stowDistance(stows, pointOf(pod.center))),
            .mount_stow = ceilPositive(mountStowDepth(mount, stows)),
            .strut_body = yoked ? ceilPositive(strutBodyDepth(mount, body)) : 0,
            .shoulder_rest = 0,
            .main_height = 0};
        if (pod.role == ThrusterRole::k_shoulder) {
            double const rest = thrusterShoulderRestUpMm(c.body, pod.radius);
            twin.shoulder_rest =
                ceilPositive(rest - up) + ceilPositive(up - rest - k_shoulder_rest_margin_mm);
        }
        MilliMeterI32 const cap = k_main_thruster_up_cap[toUnderlying(suit)][i / 2];
        if (cap > 0 * mm) twin.main_height = ceilPositive(up - mmOf(cap));
        terms.twins.push_back(twin);
    }
    return terms;
}

I64 thrusterLayoutExcess(suit::SuitType suit, ThrusterCandidate const& c, MilliMeterF64 length) {
    return thrusterExcessTerms(suit, c, length).total();
}

ThrusterLayoutKeys thrusterLayoutKeys(suit::SuitType suit, ThrusterCandidate const& c,
                                      MilliMeterF64 length) {
    std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
    Pods const pods = podsOf(c.layout);
    ThrusterLayoutKeys keys{.excess = thrusterLayoutExcess(suit, c, length),
                            .mount_hits = 0,
                            .field_hits = thrusterFieldViolations(body, pods.span(), length).size(),
                            .score = 0};
    for (FiredFlameHit const& hit : thrusterFiredFlameHits(suit, c, length)) {
        if (isMountObstacle(hit.kind)) {
            ++keys.mount_hits;
        } else {
            ++keys.field_hits;
        }
    }
    for (std::size_t i = 1; i < pods.count; i += 2) {
        keys.score += ceilPositive(thrusterOrbGapMm(body, pods.all[i]));
    }
    return keys;
}

}  // namespace unbound
