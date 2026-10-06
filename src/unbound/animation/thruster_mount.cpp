#include "src/unbound/animation/thruster_mount.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief The central-difference step (mm) of a host's gradient.
constexpr double k_gradient_step_mm = 0.5;

/// \brief How far (mm) a pan-only anchor lies inside its host.
constexpr double k_anchor_depth_mm = 2.0;

/// \brief A pan-only orb's pan reaches its host when the anchor is at most this much (mm) beyond
///   the pan's outer sphere; past it the orb gets a boss.
constexpr double k_boss_reach_mm = 2.0;

/// \brief The samples of the pack's side edge a strut may start from: `k / k_edge_steps`, `k = 0
///   .. k_edge_steps`.
constexpr int k_edge_steps = 64;

/// \brief Two strut directions whose smallest angles to the firing jets differ by less than this
///   (radians) tie.
constexpr double k_angle_tie_rad = 1e-9;

/// \brief Below this sine of the angle between the mount axis and the orb axis the yoke's pivot
///   falls back to the bone axes (5 degrees).
double const k_pivot_fallback_sine = std::sin(5.0 * std::numbers::pi / 180.0);

/// \brief The fork's pivot ball radius as a share of the fork tube's.
constexpr double k_pivot_ball_share = 1.5;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
V pointOf(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief `a` as a vector.
V toV(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

/// \brief `v` as an array.
std::array<double, 3> toArray(V const& v) { return {v.x, v.y, v.z}; }

/// \brief `v` mirrored across `right == 0`.
std::array<double, 3> mirrored(std::array<double, 3> v) {
    v[0] = -v[0];
    return v;
}

/// \brief The value of `part`'s solid at `p`.
double partOutside(BodyPart const& part, V const& p) {
    return bodyPartOutsideMm(part, p.x, p.y, p.z);
}

/// \brief The outward unit gradient of `part`'s solid at `p` (central difference).
V outwardNormal(BodyPart const& part, V const& p) {
    double const h = k_gradient_step_mm;
    V const g{partOutside(part, p + V{h, 0.0, 0.0}) - partOutside(part, p - V{h, 0.0, 0.0}),
              partOutside(part, p + V{0.0, h, 0.0}) - partOutside(part, p - V{0.0, h, 0.0}),
              partOutside(part, p + V{0.0, 0.0, h}) - partOutside(part, p - V{0.0, 0.0, h})};
    return normalized(g);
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

/// \brief The angle (radians) between unit `a` and unit `b`.
double angleBetween(V const& a, V const& b) { return std::acos(std::clamp(dot(a, b), -1.0, 1.0)); }

/// \brief The point of the pack's right side edge a `k_yoked` orb at `c` with firing jets `jets`
///   hangs from (`thrusterMounts`' rule).
V strutEdgePoint(BodyProportions const& p, V const& c, std::span<V const> jets) {
    BodyLandmarks const land = bodyLandmarks(p);
    V const bottom{mmOf(p.backpack_bottom_half_right), mmOf(land.backpack_forward),
                   mmOf(land.backpack_bottom)};
    V const top{mmOf(p.backpack_top_half_right), mmOf(land.backpack_forward),
                mmOf(land.backpack_top)};
    V best = bottom;
    double best_angle = -1.0;
    double best_distance = std::numeric_limits<double>::infinity();
    for (int k = 0; k <= k_edge_steps; ++k) {
        V const point = bottom + (top - bottom) * (static_cast<double>(k) / k_edge_steps);
        double const distance = magnitude(point - c);
        double angle = 0.0;
        if (!jets.empty()) {
            V const s = normalized(point - c);
            angle = std::numbers::pi;
            for (V const& d : jets) angle = std::min(angle, angleBetween(s, d));
        }
        bool const wider = angle > best_angle + k_angle_tie_rad;
        bool const tie = std::fabs(angle - best_angle) <= k_angle_tie_rad;
        if (wider || (tie && distance < best_distance)) {
            best = point;
            best_angle = angle;
            best_distance = distance;
        }
    }
    return best;
}

/// \brief The largest forward share of a shoulder strut's direction, its step, the ray's step and
///   its longest reach (mm) (`thrusterMounts`' shoulder rule).
constexpr double k_strut_forward_max = 4.0;
constexpr double k_strut_forward_step = 0.05;
constexpr double k_strut_ray_step_mm = 1.0;
constexpr double k_strut_ray_reach_mm = 600.0;

/// \brief Where the right shoulder orb at `c`'s strut, `angle_deg` below horizontal inward in the
///   back view, first meets the pack, the chest or the yoke of `body` (`thrusterMounts`), or
///   `nullopt` when no forward share up to `k_strut_forward_max` reaches one.
struct StrutHit {
    V point;
    V direction;
    BodyPartKind host;
};

std::optional<StrutHit> shoulderStrutHit(std::span<BodyPart const> body, V const& c,
                                         double angle_deg, double start_mm) {
    double const angle = angle_deg * std::numbers::pi / 180.0;
    std::array<BodyPart const*, 3> const hosts{
        &body[partIndex(body, BodyPartKind::k_backpack, BodySide::k_center)],
        &body[partIndex(body, BodyPartKind::k_chest, BodySide::k_center)],
        &body[partIndex(body, BodyPartKind::k_yoke, BodySide::k_center)]};
    int const steps = static_cast<int>(std::lround(k_strut_forward_max / k_strut_forward_step));
    for (int k = 0; k <= steps; ++k) {
        V const d = normalized(V{-std::cos(angle), k * k_strut_forward_step, -std::sin(angle)});
        for (double t = start_mm; t <= k_strut_ray_reach_mm; t += k_strut_ray_step_mm) {
            V const p = c + (d * t);
            for (BodyPart const* host : hosts) {
                if (partOutside(*host, p) <= 0.0) {
                    return StrutHit{.point = p, .direction = d, .host = host->kind};
                }
            }
        }
    }
    return std::nullopt;
}

/// \brief The mount of right pod `index` of `pods` on `suit` for candidate `c` (parts `body`).
ThrusterMount rightMount(suit::SuitType suit, ThrusterCandidate const& c,
                         std::span<BodyPart const> body, std::span<ThrusterGeometry const> pods,
                         std::size_t index, MilliMeterF64 length) {
    ThrusterGeometry const& pod = pods[index];
    double const r = mmOf(pod.radius);
    double const t = mmOf(armorLayout(suit).plate_thickness);
    V const center = pointOf(pod.center);
    BodyPart const& pack = body[partIndex(body, BodyPartKind::k_backpack, BodySide::k_center)];
    ThrusterMount mount{
        .kind = thrusterMountKind(pod.role), .pod = index, .center = toArray(center)};
    if (mount.kind == ThrusterMountKind::k_yoked) {
        double const strut = k_mount_strut_share * r;
        double const fork = r + k_mount_orb_gap_mm + k_mount_fork_tube_mm;
        std::optional<StrutHit> const hit =
            pod.role == ThrusterRole::k_shoulder
                ? shoulderStrutHit(body, center, static_cast<double>(c.mounts.strut_deg[index / 2]),
                                   fork + k_mount_fork_tube_mm)
                : std::nullopt;
        V anchor{};
        mount.host_kind = BodyPartKind::k_backpack;
        if (hit.has_value()) {
            anchor = hit->point + (hit->direction * strut);
            mount.host_kind = hit->host;
        } else {
            std::vector<V> const jets = thrusterFiringJetDirections(body, pods, index, length);
            V const edge = strutEdgePoint(c.body, center, jets);
            anchor = edge - (outwardNormal(pack, edge) * strut);
        }
        V const axis = normalized(anchor - center);
        mount.axis = toArray(axis);
        mount.anchor = toArray(anchor);
        mount.connector = {
            {toArray(center + (axis * (fork + k_mount_fork_tube_mm))), toArray(anchor)}};
        mount.connector_radius_mm = strut;
        mount.fork_radius_mm = fork;
        mount.fork_tube_mm = k_mount_fork_tube_mm;
        return mount;
    }
    bool const ankle =
        pod.role == ThrusterRole::k_ankle_outer || pod.role == ThrusterRole::k_ankle_inner;
    BodyPart const& host =
        ankle ? body[partIndex(body, BodyPartKind::k_shin, BodySide::k_right)] : pack;
    mount.host_kind = host.kind;
    double const outside = partOutside(host, center);
    V const axis = outwardNormal(host, center) * -1.0;
    V const anchor = center + (axis * (outside + k_anchor_depth_mm));
    std::size_t const pair = index / 2;
    mount.axis = toArray(axis);
    mount.anchor = toArray(anchor);
    mount.pan_inner_mm = r + k_mount_pan_only_gap_mm;
    mount.pan_thickness_mm = t;
    mount.pan_deg = static_cast<double>(c.mounts.pan_deg[pair]);
    if (outside <= 0.0) return mount;
    double const reach = outside + k_anchor_depth_mm;
    if (mount.pan_deg > 0.0) {
        if (reach > mount.pan_inner_mm + t - k_boss_reach_mm) {
            mount.connector = {
                {toArray(center + (axis * (mount.pan_inner_mm + (t / 2.0)))), toArray(anchor)}};
            mount.connector_radius_mm = k_mount_boss_share * r;
        }
        return mount;
    }
    mount.connector = {{toArray(center + (axis * (r / 2.0))), toArray(anchor)}};
    mount.connector_radius_mm = k_mount_boss_share * r;
    return mount;
}

/// \brief The exact signed distance from the point at distance `rho` from the pan's centre and
///   angle `alpha` (radians, in [0, pi]) from its axis to the shell zone of radii `inner`,
///   `outer` and angular radius `beta`.
double shellZoneDistance(double rho, double alpha, double inner, double outer, double beta) {
    auto const arc = [&](double radius) {
        if (alpha <= beta) return std::fabs(rho - radius);
        return std::sqrt(std::max(
            0.0, (rho * rho) + (radius * radius) - (2.0 * rho * radius * std::cos(alpha - beta))));
    };
    double const along = rho * std::cos(alpha - beta);
    double const across = rho * std::sin(alpha - beta);
    double const rim_along = std::clamp(along, inner, outer);
    double const rim = std::hypot(along - rim_along, across);
    double const unsigned_distance = std::min({arc(inner), arc(outer), rim});
    bool const inside = alpha <= beta && rho >= inner && rho <= outer;
    return inside ? -unsigned_distance : unsigned_distance;
}

/// \brief The signed distance of `p` to the pan of `mount` (infinite without one).
double panOutside(ThrusterMount const& mount, V const& p) {
    if (mount.pan_deg <= 0.0) return std::numeric_limits<double>::infinity();
    V const rel = p - toV(mount.center);
    double const rho = magnitude(rel);
    double const cosine = rho > 0.0 ? std::clamp(dot(rel, toV(mount.axis)) / rho, -1.0, 1.0) : 1.0;
    return shellZoneDistance(rho, std::acos(cosine), mount.pan_inner_mm,
                             mount.pan_inner_mm + mount.pan_thickness_mm,
                             mount.pan_deg * std::numbers::pi / 180.0);
}

/// \brief The signed distance of `p` to the connector of `mount` (infinite without one).
double connectorOutside(ThrusterMount const& mount, V const& p) {
    if (!mount.connector.has_value()) return std::numeric_limits<double>::infinity();
    V const a = toV((*mount.connector)[0]);
    V const b = toV((*mount.connector)[1]);
    return magnitude(p - nearestOnSegment(a, b, p)) - mount.connector_radius_mm;
}

/// \brief The exact signed distance from 2D point `q` (`q[0] >= 0`) to the solid of revolution
///   about the `x = 0` axis whose half profile is the simple polygon `polygon`: edges lying on the
///   axis bound the profile but are not surface.
template <std::size_t N>
double polygonDistance(std::array<std::array<double, 2>, N> const& polygon,
                       std::array<double, 2> const& q) {
    double best = std::numeric_limits<double>::infinity();
    bool inside = false;
    for (std::size_t i = 0, j = N - 1; i < N; j = i++) {
        std::array<double, 2> const& a = polygon[j];
        std::array<double, 2> const& b = polygon[i];
        double const ex = b[0] - a[0];
        double const ey = b[1] - a[1];
        double const wx = q[0] - a[0];
        double const wy = q[1] - a[1];
        double const t = std::clamp(((wx * ex) + (wy * ey)) / ((ex * ex) + (ey * ey)), 0.0, 1.0);
        if (a[0] != 0.0 || b[0] != 0.0) {
            best = std::min(best, std::hypot(wx - (ex * t), wy - (ey * t)));
        }
        bool const crosses = (a[1] > q[1]) != (b[1] > q[1]);
        if (crosses && q[0] < a[0] + ((q[1] - a[1]) * ex / ey)) inside = !inside;
    }
    return inside ? -best : best;
}

}  // namespace

ThrusterCandidate suitThrusterCandidate(suit::SuitType suit) {
    SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(suit)];
    return ThrusterCandidate{.body = in.body_proportions,
                             .layout = in.thrusters,
                             .mounts = k_thruster_mount_rows[toUnderlying(suit)]};
}

std::vector<Vec3<double>> thrusterFiringJetDirections(std::span<BodyPart const> parts,
                                                      std::span<ThrusterGeometry const> pods,
                                                      std::size_t index, MilliMeterF64 length) {
    ThrusterGeometry const& pod = pods[index];
    U32 const forbidden = thrusterForbiddenMask(pod.role);
    V const center = pointOf(pod.center);
    std::vector<V> jets;
    for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
        if ((forbidden & (U32{1} << k)) != 0) continue;
        V const d = thrusterJetDirection(k, pod.side);
        if (flameObstaclePart(parts, center, pod.radius, d, length).has_value()) continue;
        jets.push_back(d);
    }
    return jets;
}

std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit, ThrusterCandidate const& c,
                                          MilliMeterF64 length) {
    std::array<BodyPart, k_body_part_max> const body = buildBody(c.body);
    std::array<ThrusterGeometry, k_max_thrusters> const all = derivedThrusters(c.layout);
    std::span<ThrusterGeometry const> const pods(all.data(), thrusterEntries(c.layout));
    std::vector<ThrusterMount> mounts(pods.size());
    for (std::size_t q = 0; (2 * q) + 1 < pods.size(); ++q) {
        ThrusterMount const right = rightMount(suit, c, body, pods, (2 * q) + 1, length);
        ThrusterMount left = right;
        left.pod = 2 * q;
        left.center = mirrored(right.center);
        left.axis = mirrored(right.axis);
        left.anchor = mirrored(right.anchor);
        if (right.connector.has_value()) {
            left.connector = {{mirrored((*right.connector)[0]), mirrored((*right.connector)[1])}};
        }
        mounts[2 * q] = left;
        mounts[(2 * q) + 1] = right;
    }
    return mounts;
}

std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit, MilliMeterF64 length) {
    return thrusterMounts(suit, suitThrusterCandidate(suit), length);
}

double mountOutsideMm(ThrusterMount const& mount, double r, double f, double u) {
    V const p{r, f, u};
    return std::min(panOutside(mount, p), connectorOutside(mount, p));
}

double connectorOutsideBallMm(ThrusterMount const& mount, double ball, double r, double f,
                              double up) {
    V const x{r, f, up};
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

Vec3<double> yokePivotAxis(Vec3<double> const& axis, Vec3<double> const& orb_axis,
                           Vec3<double> const& bone_up, Vec3<double> const& bone_right) {
    V const across = cross(axis, orb_axis);
    if (magnitude(across) >= k_pivot_fallback_sine) return normalized(across);
    V const up_across = cross(axis, bone_up);
    if (magnitude(up_across) >= k_pivot_fallback_sine) return normalized(up_across);
    return normalized(cross(axis, bone_right));
}

double yokeOutsideMm(ThrusterMount const& mount, Vec3<double> const& pivot, double r, double f,
                     double u) {
    V const c = toV(mount.center);
    V const s = toV(mount.axis);
    V const rel = V{r, f, u} - c;
    double const x = dot(rel, pivot);
    double const y = dot(rel, s);
    double const z = dot(rel, cross(pivot, s));
    double const off_plane_sq = z * z;
    double const fork = mount.fork_radius_mm;
    double arc = 0.0;
    if (y >= 0.0) {
        double const in_plane = std::hypot(x, y) - fork;
        arc = std::sqrt((in_plane * in_plane) + off_plane_sq);
    } else {
        double const end_x = x >= 0.0 ? fork : -fork;
        arc = std::sqrt(((x - end_x) * (x - end_x)) + (y * y) + off_plane_sq);
    }
    double const ball = k_pivot_ball_share * mount.fork_tube_mm;
    double const balls = std::min(magnitude(rel - (pivot * fork)), magnitude(rel + (pivot * fork)));
    return std::min(arc - mount.fork_tube_mm, balls - ball);
}

double yokeBoundMm(ThrusterMount const& mount) {
    return mount.fork_radius_mm + (k_pivot_ball_share * mount.fork_tube_mm);
}

std::vector<ArmSocket> armSockets(suit::SuitType suit) {
    SuitGeometry const& geometry = suitGeometry(suit);
    std::vector<ArmSocket> sockets{ArmSocket{
        .root = toArray(pointOf(geometry.arm.root)),
        .joint_radius_mm = mmOf(geometry.arm.segment_radius) * k_arm_elbow_joint_radius_scale}};
    CarrierArmGeometry const& large = geometry.carriers.large_arm;
    if (large.segment_count > 0) {
        sockets.push_back(ArmSocket{
            .root = toArray(pointOf(large.root)),
            .joint_radius_mm = mmOf(large.segment_radius) * k_arm_elbow_joint_radius_scale});
    }
    return sockets;
}

double armSocketOutsideMm(ArmSocket const& socket, double r, double f, double u) {
    double const j = socket.joint_radius_mm;
    auto const depth = [&](std::size_t k) { return -k_socket_depth_share[k] * j; };
    auto const radius = [&](std::size_t k) {
        return (k_socket_radius_share[k] * j) + k_socket_radius_extra_mm[k];
    };
    std::array<std::array<double, 2>, 5> const profile{{
        {0.0, depth(0)},
        {radius(0), depth(0)},
        {radius(1), depth(1)},
        {radius(2), depth(2)},
        {0.0, depth(2)},
    }};
    double const radial = std::hypot(r - socket.root[0], f - (socket.root[1] + k_socket_sink_mm));
    return polygonDistance(profile, {radial, u - socket.root[2]});
}

BodyPart integratedPackPart(BodyProportions const& body) {
    std::array<BodyPart, k_body_part_max> const parts = buildBody(body);
    BodyPart pack = parts[partIndex(parts, BodyPartKind::k_backpack, BodySide::k_center)];
    MilliMeterI32 const wanted = drawnInflation(BodyPartKind::k_chest, body.inflation) + 1 * mm;
    MilliMeterI32 const half_move = (wanted + 1 * mm) / 2;
    pack.a.forward += half_move;
    pack.half_extents.forward += half_move;
    return pack;
}

BodyPart integratedPackPart(suit::SuitType suit) {
    return integratedPackPart(suitGeometry(suit).body_proportions);
}

double packBlendMm(suit::SuitType suit) {
    return k_pack_blend_share * mmOf(drawnInflation(BodyPartKind::k_chest,
                                                    suitGeometry(suit).body_proportions.inflation));
}

double chestBaseOutsideMm(suit::SuitType suit, BodyProportions const& body, double r, double f,
                          double u) {
    std::span<BodyPart const> const core = suitCoreBody(suit);
    double const chest = undersuitOutsideMm(
        suit, partIndex(core, BodyPartKind::k_chest, BodySide::k_center), r, f, u);
    double const pack = bodyPartOutsideMm(integratedPackPart(body), r, f, u);
    double const k = packBlendMm(suit);
    if (k <= 0.0) return std::min(chest, pack);
    double const h = std::max(k - std::fabs(chest - pack), 0.0);
    return std::min(chest, pack) - ((h * h) / (4.0 * k));
}

double chestBaseOutsideMm(suit::SuitType suit, double r, double f, double u) {
    return chestBaseOutsideMm(suit, suitGeometry(suit).body_proportions, r, f, u);
}

}  // namespace unbound
