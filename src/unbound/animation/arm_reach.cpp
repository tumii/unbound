#include "src/unbound/animation/arm_reach.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace detail {

std::array<Vec3<Length>, 4> armReachJoints(Vec3<Length> const& root, Vec3<Length> const& target,
                                           std::array<Length, 3> const& lengths,
                                           Vec3<double> const& hint) {
    TwoBonePosture const solved =
        solveTwoBone(root, target, lengths[0] + lengths[1], lengths[2], hint);
    return {root, root + (solved.joint - root) * 0.5, solved.joint, solved.effector};
}

std::array<Vec3<Length>, 4> flagReachJoints(Vec3<Length> const& root, Vec3<Length> const& grip,
                                            std::array<Length, 3> const& lengths,
                                            BoneFrame const& chest) {
    double const floor_rad = detail::armRadians(k_flag_reach_hand_floor_deg);
    Vec3<Length> const joint1 = root + chest.up * lengths[0];
    Vec3<Length> const elbow = joint1 + chest.up * lengths[1];
    if (magnitude(grip - elbow).numerical_value_in(mm) <= 1e-9) {
        return {root, joint1, elbow, elbow - chest.forward * lengths[2]};
    }
    Vec3<double> const toward = normalized(grip - elbow);
    double const rise = dot(toward, chest.up);
    Vec3<double> const level = toward - chest.up * rise;
    double const level_length = magnitude(level);
    Vec3<double> hand = toward;
    if (level_length > 1e-9) {
        Vec3<double> const h = level * (1.0 / level_length);
        double const floor = floor_rad * std::max(0.0, dot(h, chest.forward));
        if (rise < std::sin(floor)) hand = h * std::cos(floor) + chest.up * std::sin(floor);
    }
    return {root, joint1, elbow, elbow + hand * lengths[2]};
}

namespace {

/// \brief `value` as untyped mm.
double flagLeanMm(MilliMeterI32 value) { return static_cast<double>(value.numerical_value_in(mm)); }

/// \brief The dot product of `a` and `b`.
double flagLeanDot(std::array<double, 3> const& a, std::array<double, 3> const& b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

/// \brief `point` in `e`'s unit-sphere coordinates: `dot(point - centre, axes_i) / semi_i` (mm).
std::array<double, 3> flagLeanPoint(LeanEllipsoid const& e, Vec3<Length> const& point) {
    Vec3<Length> const offset = point - e.centre;
    return {dot(offset, e.axes[0]).numerical_value_in(mm) / e.semi_axes_mm[0],
            dot(offset, e.axes[1]).numerical_value_in(mm) / e.semi_axes_mm[1],
            dot(offset, e.axes[2]).numerical_value_in(mm) / e.semi_axes_mm[2]};
}

/// \brief `direction` in `e`'s unit-sphere coordinates: `dot(direction, axes_i) / semi_i`.
std::array<double, 3> flagLeanDirection(LeanEllipsoid const& e, Vec3<double> const& direction) {
    return {dot(direction, e.axes[0]) / e.semi_axes_mm[0],
            dot(direction, e.axes[1]) / e.semi_axes_mm[1],
            dot(direction, e.axes[2]) / e.semi_axes_mm[2]};
}

/// \brief `v cos x + w sin x`.
Vec3<double> flagReachRotate(Vec3<double> const& v, Vec3<double> const& w, double x) {
    return (v * std::cos(x)) + (w * std::sin(x));
}

/// \brief `t` when it does not point below the plane normal to `up`, else its unit projection on
///   that plane.
Vec3<double> flagReachLevel(Vec3<double> const& t, Vec3<double> const& up) {
    double const rise = dot(t, up);
    if (rise >= 0.0) return t;
    return normalized(t - (up * rise));
}

/// \brief The segment 1 and 2 direction of a side tilt `sigma` toward `side` `chest.right`
///   followed by a forward swing `omega`.
Vec3<double> flagLeanAxis(BoneFrame const& chest, double side, double sigma, double omega) {
    Vec3<double> const tilted = chest.up * std::cos(sigma) + chest.right * (side * std::sin(sigma));
    return tilted * std::cos(omega) + chest.forward * std::sin(omega);
}

}  // namespace

LeanEllipsoid flagLeanHead(PlayerState const& state, SkeletonPose const& torso) {
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    BodyProportions const& p = geometry.body_proportions;
    BoneFrame const& head = torso.bones[toUnderlying(Bone::k_head)];
    double const grow = flagLeanMm(p.inflation) + flagLeanMm(geometry.arm.segment_radius) +
                        toMillimetersF64(k_flag_reach_head_margin_mm);
    return LeanEllipsoid{.centre = restPointOn(state.spawn.suit_type, torso, Bone::k_head,
                                               bodyLandmarks(p).head_center),
                         .axes = {head.right, head.forward, head.up},
                         .semi_axes_mm = {flagLeanMm(p.helmet_half.right) + grow,
                                          flagLeanMm(p.helmet_half.forward) + grow,
                                          flagLeanMm(p.helmet_half.up) + grow}};
}

std::optional<LeanArc> flagLeanBlockedArc(LeanEllipsoid const& e, Vec3<Length> const& from,
                                          Vec3<double> const& v, Vec3<double> const& w) {
    double const half_pi = std::numbers::pi / 2.0;
    std::array<double, 3> const p0 = flagLeanPoint(e, from);
    std::array<double, 3> const qv = flagLeanDirection(e, v);
    std::array<double, 3> const qw = flagLeanDirection(e, w);
    double const a = flagLeanDot(p0, qv);
    double const b = flagLeanDot(p0, qw);
    double const gamma = flagLeanDot(p0, p0) - 1.0;
    if (gamma <= 0.0) return LeanArc{.lo = -half_pi, .hi = half_pi};
    double const c2 = (b * b) - (gamma * flagLeanDot(qw, qw));
    double const c1 = 2.0 * ((a * b) - (gamma * flagLeanDot(qv, qw)));
    double const c0 = (a * a) - (gamma * flagLeanDot(qv, qv));
    auto const blocked = [&](double tau) {
        return (((c2 * tau) + c1) * tau) + c0 > 0.0 && a + (b * tau) < 0.0;
    };
    double const inf = std::numeric_limits<double>::infinity();
    std::array<double, 5> cuts{-inf, inf, inf, inf, inf};
    std::size_t count = 1;
    if (std::abs(c2) > 1e-15) {
        double const disc = (c1 * c1) - (4.0 * c2 * c0);
        if (disc >= 0.0) {
            double const root = std::sqrt(disc);
            cuts[count++] = (-c1 - root) / (2.0 * c2);
            cuts[count++] = (-c1 + root) / (2.0 * c2);
        }
    } else if (std::abs(c1) > 1e-15) {
        cuts[count++] = -c0 / c1;
    }
    if (std::abs(b) > 1e-15) cuts[count++] = -a / b;
    cuts[count++] = inf;
    std::sort(cuts.begin(), cuts.begin() + static_cast<std::ptrdiff_t>(count));
    double lo = inf;
    double hi = -inf;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        double const start = cuts[i];
        double const end = cuts[i + 1];
        if (!(end > start)) continue;
        double const probe = std::isinf(start) ? end - 1.0 - (1e3 * std::abs(end))
                             : std::isinf(end) ? start + 1.0 + (1e3 * std::abs(start))
                                               : 0.5 * (start + end);
        if (!blocked(probe)) continue;
        lo = std::min(lo, start);
        hi = std::max(hi, end);
    }
    if (lo > hi) return std::nullopt;
    return LeanArc{.lo = std::atan(lo), .hi = std::atan(hi)};
}

double flagLeanLimit(double want, std::optional<LeanArc> const& arc) {
    if (!arc.has_value() || arc->hi <= 0.0 || arc->lo >= want) return want;
    return std::max(0.0, arc->lo);
}

LeanEllipsoid flagLeanFitted(LeanEllipsoid head, Vec3<Length> const& from,
                             Vec3<double> const& along) {
    std::array<double, 3> const p0 = flagLeanPoint(head, from);
    std::array<double, 3> const q = flagLeanDirection(head, along);
    double const pq = flagLeanDot(p0, q);
    double const g = flagLeanDot(p0, p0) - (pq * pq / flagLeanDot(q, q));
    if (g < 1.0) {
        double const scale = std::sqrt(std::max(g, 0.0)) * (1.0 - 1e-9);
        for (double& semi : head.semi_axes_mm) semi *= scale;
    }
    return head;
}

LeanBand flagLeanBand(LeanEllipsoid const& head, Vec3<Length> const& root, BoneFrame const& chest) {
    double const pi = std::numbers::pi;
    Vec3<Length> const d = head.centre - root;
    double const cf = dot(d, chest.forward).numerical_value_in(mm);
    double const cr = dot(d, chest.right).numerical_value_in(mm);
    double s11 = 0.0;
    double s12 = 0.0;
    double s22 = 0.0;
    for (std::size_t i = 0; i < 3; ++i) {
        double const af = dot(head.axes[i], chest.forward);
        double const ar = dot(head.axes[i], chest.right);
        double const s2 = head.semi_axes_mm[i] * head.semi_axes_mm[i];
        s11 += s2 * af * af;
        s12 += s2 * af * ar;
        s22 += s2 * ar * ar;
    }
    double const l11 = std::sqrt(s11);
    double const l21 = s12 / l11;
    double const l22 = std::sqrt(std::max(s22 - (l21 * l21), 1e-12));
    double const c1 = cf / l11;
    double const c2 = (cr - (l21 * c1)) / l22;
    double const centre = std::atan2(cr, cf);
    double const n = std::hypot(c1, c2);
    if (n <= 1.0) {
        return LeanBand{.centre = centre, .lo = centre - (pi / 2.0), .hi = centre + (pi / 2.0)};
    }
    double const delta = std::asin(1.0 / n);
    double const beta = std::atan2(c2, c1);
    auto const edge = [&](double x) {
        double const azimuth =
            std::atan2((l21 * std::cos(x)) + (l22 * std::sin(x)), l11 * std::cos(x));
        return std::remainder(azimuth - centre, 2.0 * pi);
    };
    double const ra = edge(beta - delta);
    double const rb = edge(beta + delta);
    return LeanBand{
        .centre = centre, .lo = centre + std::min(ra, rb), .hi = centre + std::max(ra, rb)};
}

Vec3<double> flagReachSweep(LeanEllipsoid const& head, Vec3<Length> const& from,
                            Vec3<double> const& v, Vec3<double> const& t, double share) {
    double const c = std::clamp(dot(v, t), -1.0, 1.0);
    double const theta = std::acos(c);
    if (theta <= 1e-12) return v;
    Vec3<double> const perp = t - (v * c);
    if (magnitude(perp) <= 1e-12) return v;
    Vec3<double> const w = perp * (1.0 / magnitude(perp));
    double const half = 0.5 * share * theta;
    double const x1 = flagLeanLimit(half, flagLeanBlockedArc(head, from, v, w));
    if (x1 < half) return flagReachRotate(v, w, x1);
    Vec3<double> const v2 = flagReachRotate(v, w, half);
    Vec3<double> const w2 = flagReachRotate(w, v * -1.0, half);
    double const x2 = flagLeanLimit(half, flagLeanBlockedArc(head, from, v2, w2));
    return flagReachRotate(v2, w2, x2);
}

std::array<Vec3<Length>, 4> flagReachChain(Vec3<Length> const& root, Vec3<Length> const& grip,
                                           std::array<Length, 3> const& lengths,
                                           BoneFrame const& chest, LeanEllipsoid const& head,
                                           double share) {
    double const pi = std::numbers::pi;
    LeanEllipsoid const fitted = flagLeanFitted(head, root, chest.up);
    Vec3<Length> const toward = grip - root;
    double const f = dot(toward, chest.forward).numerical_value_in(mm);
    double const r = dot(toward, chest.right).numerical_value_in(mm);
    double const z = dot(toward, chest.up).numerical_value_in(mm);
    double const level = std::hypot(f, r);
    double const psi = level > 1e-9 ? std::atan2(r, f) : 0.0;
    LeanBand const band = flagLeanBand(fitted, root, chest);
    double const rel = std::remainder(psi - band.centre, 2.0 * pi);
    double phi = psi;
    double fade = 1.0;
    if (rel > band.lo - band.centre && rel < band.hi - band.centre) {
        phi = rel >= 0.0 ? band.hi : band.lo;
        fade = std::min(1.0, std::abs(rel) / detail::armRadians(k_flag_reach_fade_deg));
    }
    double const elevation = std::max(0.0, std::atan2(z, level));
    double const tau =
        share * fade *
        std::min(detail::armRadians(k_flag_reach_tilt_cap_deg), (pi / 2.0) - elevation);
    Vec3<double> const bearing = (chest.forward * std::cos(phi)) + (chest.right * std::sin(phi));
    Vec3<double> const a1 = flagReachRotate(chest.up, bearing, tau);
    Vec3<Length> const joint1 = root + (a1 * lengths[0]);
    Vec3<double> const a2 = flagReachSweep(
        fitted, joint1, a1, flagReachLevel(normalized(grip - joint1), chest.up), share);
    Vec3<Length> const joint2 = joint1 + (a2 * lengths[1]);
    Vec3<double> const a3_full = flagReachSweep(
        fitted, joint2, a2, flagReachLevel(normalized(grip - joint2), chest.up), 1.0);
    Vec3<double> const a3 = normalized((chest.forward * -(1.0 - share)) + (a3_full * share) +
                                       (chest.up * (2.0 * share * (1.0 - share))));
    return {root, joint1, joint2, joint2 + (a3 * lengths[2])};
}

FlagLean flagLean(Vec3<Length> const& root, Vec3<Length> const& grip, BoneFrame const& chest,
                  LeanEllipsoid const& head, double root_side) {
    double const cap = detail::armRadians(k_flag_reach_lean_cap_deg);
    LeanEllipsoid const fitted = flagLeanFitted(head, root, chest.up);
    Vec3<Length> const toward = grip - root;
    double const f = dot(toward, chest.forward).numerical_value_in(mm);
    double const r = dot(toward, chest.right).numerical_value_in(mm);
    double const level = std::hypot(f, r);
    double side = 1.0;
    double cos_psi = 0.0;
    double sin_psi = 0.0;
    if (level > 1e-9) {
        cos_psi = f / level;
        if (root_side == 0.0) {
            side = r >= 0.0 ? 1.0 : -1.0;
            sin_psi = std::abs(r) / level;
        } else {
            side = root_side;
            sin_psi = std::max(0.0, side * r) / level;
        }
    }
    double const sigma_want = std::atan2(std::sin(cap) * sin_psi, std::cos(cap));
    double const omega_want = std::asin(std::clamp(std::sin(cap) * cos_psi, -1.0, 1.0));
    Vec3<double> const outward = chest.right * side;
    double const sigma =
        flagLeanLimit(sigma_want, flagLeanBlockedArc(fitted, root, chest.up, outward));
    Vec3<double> const tilted = chest.up * std::cos(sigma) + outward * std::sin(sigma);
    double const omega =
        omega_want < 0.0 ? omega_want
        : root_side == 0.0
            ? 0.0
            : flagLeanLimit(omega_want, flagLeanBlockedArc(fitted, root, tilted, chest.forward));
    return FlagLean{.side = side, .sigma = sigma, .omega = omega};
}

std::array<Vec3<Length>, 4> flagLeanJoints(Vec3<Length> const& root, Vec3<Length> const& grip,
                                           std::array<Length, 3> const& lengths,
                                           BoneFrame const& chest, FlagLean const& lean,
                                           double share) {
    std::array<Vec3<Length>, 4> const reach = flagReachJoints(root, grip, lengths, chest);
    Vec3<double> const reach_hand = normalized(reach[3] - reach[2]);
    Vec3<double> const axis =
        flagLeanAxis(chest, lean.side, share * lean.sigma, share * lean.omega);
    Vec3<Length> const joint1 = root + axis * lengths[0];
    Vec3<Length> const elbow = joint1 + axis * lengths[1];
    Vec3<double> const hand = slerpUnit(chest.forward * -1.0, reach_hand, share, chest.right);
    return {root, joint1, elbow, elbow + hand * lengths[2]};
}

double flagPullInShare(TickPoint now, TickPoint grabbed_at) {
    NanosecondI64 const elapsed = now - grabbed_at;
    return std::clamp(
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(k_flag_pull_in_ns)),
        0.0, 1.0);
}

Vec3<Length> armMmToLength(Vec3<double> const& point_mm) {
    return Vec3<Length>{point_mm.x * mm, point_mm.y * mm, point_mm.z * mm};
}

Vec3<double> armPointMm(Vec3Point<ExactLength> const& point) {
    Vec3<Length> const length = toLength(point);
    return Vec3<double>{length.x.numerical_value_in(mm), length.y.numerical_value_in(mm),
                        length.z.numerical_value_in(mm)};
}

Vec3<Length> standingFlagGrip(Vec3Point<ExactLength> const& base) {
    return armMmToLength(flagGripPoint(flagPoseAt(armPointMm(base))));
}

std::optional<FlagReach> flagReach(PlayerState const& state, std::span<FlagState const> flags) {
    Vec3<Length> const body = toLength(state.live.body.position);
    double const outer_mm = toMillimetersF64(k_flag_grab_radius_mm + k_flag_reach_lead_mm);
    std::optional<FlagReach> best;
    double best_distance_mm = 0.0;
    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        if (!flagHandleable(flag, state.spawn.team_id)) continue;
        Vec3<Length> const offset = toLength(flag.live.position) - body;
        if (abs(offset.z) > k_flag_grab_half_height_mm) continue;
        double const distance_mm =
            magnitude(Vec3<Length>{offset.x, offset.y, 0.0 * mm}).numerical_value_in(mm);
        if (!(distance_mm < outer_mm)) continue;
        if (best.has_value() && !(distance_mm < best_distance_mm)) continue;
        best_distance_mm = distance_mm;
        best = FlagReach{
            .index = i,
            .weight = std::clamp((outer_mm - distance_mm) / toMillimetersF64(k_flag_reach_lead_mm),
                                 0.0, 1.0)};
    }
    return best;
}

FlagState const* carriedFlag(PlayerState const& state, std::span<FlagState const> flags) {
    for (FlagState const& flag : flags) {
        if (flag.live.phase == FlagPhase::k_carried && flag.live.holder == state.spawn.agent_id)
            return &flag;
    }
    return nullptr;
}

}  // namespace detail

std::optional<Vec3<Length>> flagPullInGrip(PlayerState const& state, WeaponAim const& aim,
                                           TickPoint now, FlagState const& flag,
                                           FlagPresentation const& flag_presentation,
                                           BodyMotion const& motion) {
    if (flag.live.phase != FlagPhase::k_carried || flag.live.holder != state.spawn.agent_id)
        return std::nullopt;
    if (state.live.arm.item != ArmItem::k_flag || !flag_presentation.grabbed_at.has_value())
        return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_idle) return std::nullopt;
    NanosecondI64 const elapsed = now - *flag_presentation.grabbed_at;
    if (!(elapsed < k_flag_pull_in_ns)) return std::nullopt;
    double const share = detail::flagPullInShare(now, *flag_presentation.grabbed_at);
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    FrameOffsetMm const arm_root = suitGeometry(state.spawn.suit_type).arm.root;
    auto const carry_hand_from = [&](Vec3<Length> const& root, SkeletonPose const& torso) {
        return armForward(
            root, torso.bones[toUnderlying(Bone::k_chest)],
            armKeyframeDirections(ArmKeyframe::k_flag_carry, state.spawn.suit_type, 1.0),
            detail::armSegmentLengths(state.spawn.suit_type), 3)[3];
    };
    Vec3<Length> const upright_carry_hand = carry_hand_from(
        detail::bodyPoint(state, heading, arm_root), restSkeletonPose(state, aim.frame));
    Vec3<Length> carry_hand = upright_carry_hand;
    if (motion != BodyMotion{}) {
        SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
        carry_hand = carry_hand_from(
            restPointOn(state.spawn.suit_type, torso, Bone::k_chest, arm_root), torso);
    }
    Vec3<Length> const start = detail::standingFlagGrip(flag_presentation.grabbed_from);
    Vec3<Length> const feet = toLength(state.live.body.position);
    Vec3<Length> const from_feet = start - feet;
    double const clear_mm =
        toMillimetersF64(MilliMeterF64{suit::describe(state.spawn.suit_type).radius} +
                         k_flag_pole_radius_mm + k_flag_swing_clearance_mm);
    double const lateral_mm = dot(from_feet, heading.right).numerical_value_in(mm);
    double const ahead_mm = dot(from_feet, heading.horizontal).numerical_value_in(mm);
    double const side = std::clamp(
        1.0 + (2.0 * lateral_mm / toMillimetersF64(k_flag_swing_side_blend_mm)), -1.0, 1.0);
    double const front = std::clamp(ahead_mm / clear_mm, -1.0, 1.0);
    Vec3<Length> const lift = Vec3<Length>{0.0 * mm, 0.0 * mm, upright_carry_hand.z - feet.z};
    auto const beside = [&](double forward_share) {
        return feet + heading.right * ((side * clear_mm) * mm) +
               heading.horizontal * ((forward_share * clear_mm) * mm) + lift;
    };
    std::array<Vec3<Length>, 4> const path{start, beside(front), beside(-1.0), carry_hand};
    std::size_t const count = path.size();
    std::array<double, 3> legs{};
    double total_mm = 0.0;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        legs[i] = magnitude(path[i + 1] - path[i]).numerical_value_in(mm);
        total_mm += legs[i];
    }
    if (!(total_mm > 0.0)) return start;
    double remaining_mm = share * total_mm;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        if (legs[i] <= 0.0) continue;
        if (remaining_mm <= legs[i] || i + 2 == count) {
            double const t = std::clamp(remaining_mm / legs[i], 0.0, 1.0);
            return path[i] + (path[i + 1] - path[i]) * t;
        }
        remaining_mm -= legs[i];
    }
    return carry_hand;
}

}  // namespace unbound
