/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/joint_limit_build.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <thread>
#include <unordered_map>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/joint_angles.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

namespace {

/// \brief Radians per degree.
constexpr double k_rad_per_deg = std::numbers::pi / 180.0;

/// \brief Half the capsule sample spacing: the axial reach of one sample (mm).
constexpr double k_sample_half_reach_mm = 2.5;

constexpr std::array<BodyPartKind, 3> k_arm_static{BodyPartKind::k_yoke, BodyPartKind::k_chest,
                                                   BodyPartKind::k_neck};
constexpr std::array<BodyPartKind, 1> k_leg_static{BodyPartKind::k_pelvis};
constexpr std::array<BodyPartKind, 4> k_arm_moving{BodyPartKind::k_head, BodyPartKind::k_jaw,
                                                   BodyPartKind::k_abdomen, BodyPartKind::k_pelvis};
constexpr std::array<BodyPartKind, 2> k_arm_static_moving_neck{BodyPartKind::k_yoke,
                                                               BodyPartKind::k_chest};
constexpr std::array<BodyPartKind, 5> k_arm_moving_with_neck{
    BodyPartKind::k_head, BodyPartKind::k_jaw, BodyPartKind::k_neck, BodyPartKind::k_abdomen,
    BodyPartKind::k_pelvis};
constexpr std::array<BodyPartKind, 6> k_leg_moving{BodyPartKind::k_abdomen, BodyPartKind::k_chest,
                                                   BodyPartKind::k_yoke,    BodyPartKind::k_neck,
                                                   BodyPartKind::k_head,    BodyPartKind::k_jaw};

/// \brief The limb parts each limb kind is built from, right side: the fixed ball, the upper
///   capsule, the middle ball, the lower capsule, and the part the end ball stands for.
struct LimbPartKinds {
    BodyPartKind root_ball;
    BodyPartKind upper;
    BodyPartKind middle_ball;
    BodyPartKind lower;
    BodyPartKind end;
};

/// \brief The limb parts of `kind`.
constexpr LimbPartKinds limbPartKinds(LimbKind kind) {
    if (kind == LimbKind::k_arm) {
        return {BodyPartKind::k_shoulder_joint, BodyPartKind::k_upper_arm,
                BodyPartKind::k_elbow_joint, BodyPartKind::k_forearm, BodyPartKind::k_hand};
    }
    return {BodyPartKind::k_hip_joint, BodyPartKind::k_thigh, BodyPartKind::k_knee_joint,
            BodyPartKind::k_shin, BodyPartKind::k_foot};
}

/// \brief Whether any limb part of `kind` is adjacent to a moving trunk part of `kind`.
constexpr bool movingAdjacent(LimbKind kind, std::span<BodyPartKind const> moving) {
    LimbPartKinds const limb = limbPartKinds(kind);
    for (BodyPartKind const trunk : moving) {
        for (BodyPartKind const part : {limb.root_ball, limb.upper, limb.middle_ball, limb.lower,
                                        limb.end, BodyPartKind::k_ankle_joint}) {
            if (partsAdjacent(part, BodySide::k_right, trunk, BodySide::k_center)) return true;
        }
    }
    return false;
}

static_assert(!movingAdjacent(LimbKind::k_arm, k_arm_moving),
              "one envelope field per limb kind needs no limb part adjacent to a moving part");
static_assert(!movingAdjacent(LimbKind::k_arm, k_arm_moving_with_neck),
              "one envelope field per limb kind needs no limb part adjacent to a moving part");
static_assert(!movingAdjacent(LimbKind::k_leg, k_leg_moving),
              "one envelope field per limb kind needs no limb part adjacent to a moving part");

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as a vector in mm.
Vec3<double> offsetMm(FrameOffsetMm o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

/// \brief The core part of `kind` on `side` of `suit`; aborts with a message when there is none.
BodyPart const& corePart(suit::SuitType suit, BodyPartKind kind, BodySide side) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (BodyPart const& part : body) {
        if (part.kind == kind && part.side == side) return part;
    }
    std::fprintf(stderr, "joint_limit_build: suit %d has no core part of kind %d on side %d\n",
                 static_cast<int>(suit), static_cast<int>(kind), static_cast<int>(side));
    std::abort();
}

/// \brief The axis-aligned rest bounds of `part`'s solid (body frame, mm), as in
///   `bodySelfOverlaps`.
std::array<Vec3<double>, 2> restBounds(BodyPart const& part) {
    Vec3<double> const a = offsetMm(part.a);
    auto const about = [&](Vec3<double> const& h) {
        return std::array<Vec3<double>, 2>{a - h, a + h};
    };
    double const radius = mmOf(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return about({radius, radius, radius});
        case BodyPartShape::k_ellipsoid:
            return about(offsetMm(part.half_extents));
        case BodyPartShape::k_capsule: {
            double const reach = std::max(radius, mmOf(part.end_radius));
            Vec3<double> const b = offsetMm(part.b);
            return {Vec3<double>{std::min(a.x, b.x) - reach, std::min(a.y, b.y) - reach,
                                 std::min(a.z, b.z) - reach},
                    Vec3<double>{std::max(a.x, b.x) + reach, std::max(a.y, b.y) + reach,
                                 std::max(a.z, b.z) + reach}};
        }
        case BodyPartShape::k_box:
            return about(
                {std::max(mmOf(part.half_extents.right), mmOf(part.taper_bottom_half_right)),
                 std::max(mmOf(part.half_extents.forward), mmOf(part.taper_bottom_half_forward)),
                 mmOf(part.half_extents.up)});
    }
    return about({radius, radius, radius});
}

/// \brief The eight corners of `bounds`.
std::array<Vec3<double>, 8> corners(std::array<Vec3<double>, 2> const& bounds) {
    std::array<Vec3<double>, 8> out{};
    for (std::size_t i = 0; i < 8; ++i) {
        out[i] = {(i & 1U) != 0 ? bounds[1].x : bounds[0].x,
                  (i & 2U) != 0 ? bounds[1].y : bounds[0].y,
                  (i & 4U) != 0 ? bounds[1].z : bounds[0].z};
    }
    return out;
}

/// \brief One trunk part placed in a parent frame: rest point `= a * x + b` for parent point `x`
///   (mm), its bounding sphere in parent coordinates, and its sweep (mm) over the sub-interval it
///   stands for.
struct PlacedPart {
    BodyPart part;
    std::array<double, 9> a;
    Vec3<double> b;
    Vec3<double> centre;
    double radius;
    double sweep;
};

/// \brief `bodyPartOutsideMm` of `placed` at parent point `x` (mm).
double outsideAt(PlacedPart const& placed, Vec3<double> const& x) {
    std::array<double, 9> const& a = placed.a;
    return bodyPartOutsideMm(placed.part, placed.b.x + (a[0] * x.x) + (a[1] * x.y) + (a[2] * x.z),
                             placed.b.y + (a[3] * x.x) + (a[4] * x.y) + (a[5] * x.z),
                             placed.b.z + (a[6] * x.x) + (a[7] * x.y) + (a[8] * x.z));
}

/// \brief The parent point of rest point `r` of `placed` (the inverse of its map).
Vec3<double> parentOf(PlacedPart const& placed, Vec3<double> const& r) {
    std::array<double, 9> const& a = placed.a;
    Vec3<double> const d = r - placed.b;
    return {(a[0] * d.x) + (a[3] * d.y) + (a[6] * d.z), (a[1] * d.x) + (a[4] * d.y) + (a[7] * d.z),
            (a[2] * d.x) + (a[5] * d.y) + (a[8] * d.z)};
}

/// \brief `v` in mm.
Vec3<double> mmVec(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The trunk of `suit` posed by `torsoSkeletonPose` at the given angles (degrees), for the
///   canonical state (feet at the origin, heading `(1, 0, 0)`).
SkeletonPose trunkPose(suit::SuitType suit, double torso_deg, double head_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    BodyMotion motion;
    motion.torso_pitch = torso_deg * k_rad_per_deg;
    motion.head_pitch = head_deg * k_rad_per_deg;
    motion.neck_pitch = lookNeckPitch(motion.head_pitch);
    return torsoSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0}, motion);
}

/// \brief The parent bone of `kind`.
Bone parentBone(LimbKind kind) { return kind == LimbKind::k_arm ? Bone::k_chest : Bone::k_pelvis; }

/// \brief `part` of `suit` placed on `pose` in `parent`'s frame with sweep `sweep`.
PlacedPart placePart(suit::SuitType suit, BodyPart const& part, SkeletonPose const& pose,
                     BoneFrame const& parent, double sweep) {
    Bone const bone = bodyPartBones(part.kind, part.side).bone;
    BoneFrame const& frame = pose.bones[toUnderlying(bone)];
    Vec3<double> const joint = offsetMm(suitSkeleton(suit).joint[toUnderlying(bone)]);
    std::array<Vec3<double>, 3> const f{frame.right, frame.forward, frame.up};
    std::array<Vec3<double>, 3> const p{parent.right, parent.forward, parent.up};
    PlacedPart placed{};
    placed.part = part;
    for (std::size_t k = 0; k < 3; ++k) {
        for (std::size_t m = 0; m < 3; ++m) placed.a[(3 * k) + m] = dot(f[k], p[m]);
    }
    Vec3<double> const shift = mmVec(parent.origin - frame.origin);
    placed.b = {joint.x + dot(shift, f[0]), joint.y + dot(shift, f[1]), joint.z + dot(shift, f[2])};
    std::array<Vec3<double>, 2> const bounds = restBounds(part);
    placed.centre = parentOf(placed, (bounds[0] + bounds[1]) * 0.5);
    placed.radius = magnitude(bounds[1] - bounds[0]) * 0.5;
    placed.sweep = sweep;
    return placed;
}

/// \brief One sub-interval of a trunk range: its centre (degrees) and half width (radians).
struct SubInterval {
    double centre_deg;
    double half_rad;
};

/// \brief `range` cut into sub-intervals of `step` degrees (the last may be shorter); one of zero
///   width when the range has none.
std::vector<SubInterval> subIntervals(AngleRange range, double step) {
    if (!(range.max > range.min)) return {{range.min, 0.0}};
    auto const count =
        static_cast<std::int64_t>(std::ceil(((range.max - range.min) / step) - 1e-9));
    std::vector<SubInterval> out;
    for (std::int64_t i = 0; i < count; ++i) {
        double const low = range.min + (static_cast<double>(i) * step);
        double const high = i + 1 == count ? range.max : std::min(range.max, low + step);
        out.push_back({0.5 * (low + high), 0.5 * (high - low) * k_rad_per_deg});
    }
    return out;
}

/// \brief The waist and neck pivot lines of `suit` in the rest body frame's `(forward, up)` plane:
///   the abdomen's bottom edges `A`, the chest's bottom edges `E` (front and back each), and the
///   neck joint `N` and the head joint `H`.
struct PivotLines {
    std::array<std::array<double, 2>, 2> abdomen;
    std::array<std::array<double, 2>, 2> chest;
    std::array<double, 2> head;
    std::array<double, 2> neck;
};

/// \brief The pivot lines of `suit`.
PivotLines pivotLines(suit::SuitType suit) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    double const a = mmOf(p.abdomen.half_forward);
    double const c = mmOf(p.chest.half_forward);
    double const abdomen_up = mmOf(p.abdomen_joint_up);
    double const chest_up = mmOf(p.chest_joint_up);
    return {{{{a, abdomen_up}, {-a, abdomen_up}}},
            {{{c, chest_up}, {-c, chest_up}}},
            {0.0, mmOf(p.head_joint_up)},
            {0.0, mmOf(p.neck_up)}};
}

/// \brief The distance between two points of the `(forward, up)` plane.
double planeDistance(std::array<double, 2> const& p, std::array<double, 2> const& q) {
    return std::hypot(p[0] - q[0], p[1] - q[1]);
}

/// \brief The largest distance from a corner of `part`'s rest bounds to any of `lines`.
double farthestFrom(BodyPart const& part, std::span<std::array<double, 2> const> lines) {
    double farthest = 0.0;
    for (Vec3<double> const& corner : corners(restBounds(part))) {
        for (std::array<double, 2> const& line : lines) {
            farthest = std::max(farthest, planeDistance({corner.y, corner.z}, line));
        }
    }
    return farthest;
}

/// \brief The largest distance between a line of `first` and a line of `second`.
double farthestBetween(std::span<std::array<double, 2> const> first,
                       std::span<std::array<double, 2> const> second) {
    double farthest = 0.0;
    for (std::array<double, 2> const& p : first) {
        for (std::array<double, 2> const& q : second) {
            farthest = std::max(farthest, planeDistance(p, q));
        }
    }
    return farthest;
}

/// \brief The speeds (mm per radian) of `part`'s fastest point in `kind`'s parent frame per unit
///   of torso pitch (`[0]`) and head pitch (`[1]`), for head pitches in `head_pitch` (degrees).
std::array<double, 2> partSpeeds(suit::SuitType suit, LimbKind kind, BodyPart const& part,
                                 AngleRange head_pitch) {
    PivotLines const lines = pivotLines(suit);
    std::array<std::array<double, 2>, 1> const head{lines.head};
    std::array<std::array<double, 2>, 1> const neck{lines.neck};
    double const share = k_waist_abdomen_share;
    double const neck_share = k_look_neck_share;
    double const swing = neck_share * std::max(0.0, -head_pitch.min) * k_rad_per_deg;
    double const hn = planeDistance(lines.head, lines.neck);
    double const d_a = farthestFrom(part, lines.abdomen);
    double const d_h = farthestFrom(part, head);
    double const d_n = farthestFrom(part, neck);
    bool const head_part = part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_jaw;
    bool const neck_part = part.kind == BodyPartKind::k_neck;
    double const d_e = farthestFrom(part, lines.chest) + (neck_part ? d_n * swing : 0.0);
    double const ae = farthestBetween(lines.abdomen, lines.chest);
    double const he = farthestBetween(head, lines.chest) + (hn * swing);
    if (kind == LimbKind::k_arm) {
        if (head_part) return {0.0, d_h + (neck_share * hn)};
        if (neck_part) return {0.0, neck_share * d_n};
        if (part.kind == BodyPartKind::k_abdomen) return {(1.0 - share) * d_e, 0.0};
        return {(share * d_a) + ((1.0 - share) * (d_a + ae)), 0.0};
    }
    if (part.kind == BodyPartKind::k_abdomen) return {share * d_a, 0.0};
    if (head_part) {
        return {((1.0 - share) * (d_h + he)) + (share * (d_h + he + ae)), d_h + (neck_share * hn)};
    }
    return {((1.0 - share) * d_e) + (share * (d_e + ae)), neck_part ? neck_share * d_n : 0.0};
}

/// \brief The placed copies of one moving part over a run of head sub-intervals at one torso
///   sub-interval, with a sphere holding all of them grown by their sweeps.
struct PartGroup {
    std::vector<PlacedPart> placed;
    Vec3<double> centre;
    double radius;
};

/// \brief Every moving part of `kind` placed at every sub-interval combination it moves with,
///   grouped by torso sub-interval.
std::vector<PartGroup> movingGroups(suit::SuitType suit, LimbKind kind, AngleRange torso_pitch,
                                    AngleRange head_pitch) {
    std::vector<SubInterval> const torso = subIntervals(torso_pitch, k_envelope_step_deg);
    std::vector<SubInterval> const head = subIntervals(
        head_pitch, kind == LimbKind::k_arm ? k_envelope_step_deg : k_leg_envelope_head_step_deg);
    std::vector<SubInterval> const still{{0.0, 0.0}};
    Bone const parent = parentBone(kind);
    std::vector<PartGroup> groups;
    for (BodyPartKind const part_kind : movingTrunkParts(kind)) {
        BodyPart const& part = corePart(suit, part_kind, BodySide::k_center);
        std::array<double, 2> const speed = partSpeeds(suit, kind, part, head_pitch);
        std::vector<SubInterval> const& torso_steps = speed[0] > 0.0 ? torso : still;
        std::vector<SubInterval> const& head_steps = speed[1] > 0.0 ? head : still;
        for (SubInterval const& t : torso_steps) {
            PartGroup group;
            for (SubInterval const& h : head_steps) {
                SkeletonPose const pose = trunkPose(suit, t.centre_deg, h.centre_deg);
                double const sweep = (speed[0] * t.half_rad) + (speed[1] * h.half_rad);
                group.placed.push_back(
                    placePart(suit, part, pose, pose.bones[toUnderlying(parent)], sweep));
            }
            group.centre = group.placed[group.placed.size() / 2].centre;
            group.radius = 0.0;
            for (PlacedPart const& placed : group.placed) {
                group.radius = std::max(group.radius, magnitude(placed.centre - group.centre) +
                                                          placed.radius + placed.sweep);
            }
            groups.push_back(std::move(group));
        }
    }
    return groups;
}

/// \brief The least of `bound` and, over every placed part of `groups`, its outside value at `x`
///   minus its sweep; a group or part is skipped when its sphere shows it cannot go below the
///   current least.
double leastClearance(std::vector<PartGroup> const& groups, Vec3<double> const& x, double bound) {
    double least = bound;
    for (PartGroup const& group : groups) {
        if (magnitude(x - group.centre) - group.radius >= least) continue;
        for (PlacedPart const& placed : group.placed) {
            if (magnitude(x - placed.centre) - placed.radius - placed.sweep >= least) continue;
            least = std::min(least, outsideAt(placed, x) - placed.sweep);
        }
    }
    return least;
}

/// \brief Runs `work(i)` for `i` in `[0, count)` on every hardware thread.
template <typename Work>
void parallelFor(std::int64_t count, Work const& work) {
    unsigned const threads = std::max(1U, std::thread::hardware_concurrency());
    std::atomic<std::int64_t> next{0};
    std::vector<std::thread> pool;
    pool.reserve(threads);
    for (unsigned t = 0; t < threads; ++t) {
        pool.emplace_back([&]() {
            for (std::int64_t i = next++; i < count; i = next++) work(i);
        });
    }
    for (std::thread& thread : pool) thread.join();
}

/// \brief Whether `x` lies in the box of `field`'s grid.
bool insideGrid(EnvelopeField const& field, Vec3<double> const& x) {
    std::array<double, 3> const p{x.x, x.y, x.z};
    for (std::size_t k = 0; k < 3; ++k) {
        double const top =
            field.origin_mm[k] + (static_cast<double>(field.count[k] - 1) * k_envelope_cell_mm);
        if (p[k] < field.origin_mm[k] || p[k] > top) return false;
    }
    return true;
}

/// \brief A static trunk part in parent coordinates (rest point `= x + offset`), and which limb
///   solids it is checked against: root ball, upper capsule, middle ball, lower capsule, end ball.
struct StaticPart {
    BodyPart part;
    Vec3<double> offset;
    std::array<bool, 5> checked_by;
};

/// \brief Which limb solid a point belongs to (an index into `StaticPart::checked_by`).
enum class LimbSolid : U8 { k_root_ball, k_upper, k_middle_ball, k_lower, k_end_ball };

/// \brief A sample along a capsule's axis: its distance from the capsule's start and the radius
///   of the ball about it that holds the capsule's points near it.
struct AxisSample {
    double along;
    double radius;
};

/// \brief The axis samples of a capsule of length `length` and radii `start`, `end`.
std::vector<AxisSample> axisSamples(double length, double start, double end) {
    auto const intervals = std::max<std::int64_t>(
        1, static_cast<std::int64_t>(std::ceil(length / k_capsule_sample_spacing_mm)));
    double const sin_beta = std::min(1.0, std::fabs(end - start) / length);
    double const cos_beta = std::sqrt(1.0 - (sin_beta * sin_beta));
    std::vector<AxisSample> samples;
    for (std::int64_t i = 0; i <= intervals; ++i) {
        double const along = length * static_cast<double>(i) / static_cast<double>(intervals);
        double const low = std::max(0.0, along - k_sample_half_reach_mm);
        double const high = std::min(length, along + k_sample_half_reach_mm);
        double const widest = std::max(start + ((end - start) * low / length),
                                       start + ((end - start) * high / length));
        samples.push_back({along, (widest / cos_beta) + k_sample_half_reach_mm});
    }
    return samples;
}

/// \brief Everything one limb kind's tree is evaluated against.
struct LimbModel {
    LimbKind kind;
    LimbDomain domain;
    Vec3<double> root;
    double upper_length;
    double lower_length;
    double root_radius;
    double middle_radius;
    double end_radius;
    std::vector<AxisSample> upper_samples;
    std::vector<AxisSample> lower_samples;
    std::array<double, 2> slack;
    double roll_rest;
    std::vector<StaticPart> statics;
    std::vector<PlacedPart> moving_at_rest;
    EnvelopeField field;
    std::vector<PartGroup> groups;
};

/// \brief The model of `kind` for `suit`.
LimbModel limbModel(suit::SuitType suit, LimbKind kind) {
    LimbPartKinds const kinds = limbPartKinds(kind);
    LimbBones const bones =
        limbBones(kind == LimbKind::k_arm ? Limb::k_right_arm : Limb::k_right_leg);
    Skeleton const& skeleton = suitSkeleton(suit);
    Vec3<double> const parent_joint = offsetMm(skeleton.joint[toUnderlying(bones.parent)]);
    Vec3<double> const first = offsetMm(skeleton.joint[toUnderlying(bones.first)]);
    Vec3<double> const second = offsetMm(skeleton.joint[toUnderlying(bones.second)]);
    Vec3<double> const end = offsetMm(skeleton.joint[toUnderlying(bones.end)]);
    LimbModel model{};
    model.kind = kind;
    model.domain = limbDomain(kind);
    model.root = first - parent_joint;
    model.upper_length = magnitude(second - first);
    model.lower_length = magnitude(end - second);
    BodyPart const& upper = corePart(suit, kinds.upper, BodySide::k_right);
    BodyPart const& lower = corePart(suit, kinds.lower, BodySide::k_right);
    model.root_radius = mmOf(corePart(suit, kinds.root_ball, BodySide::k_right).radius);
    model.middle_radius = mmOf(corePart(suit, kinds.middle_ball, BodySide::k_right).radius);
    model.end_radius = limbEndRadiusMm(suit, kind);
    model.upper_samples =
        axisSamples(model.upper_length, mmOf(upper.radius), mmOf(upper.end_radius));
    model.lower_samples =
        axisSamples(model.lower_length, mmOf(lower.radius), mmOf(lower.end_radius));
    model.slack = limbLengthSlackMm(suit, kind);
    std::array<double, 2> const u = lateralCoordinates(normalized(second - first));
    std::array<double, 2> const v = lateralCoordinates(normalized(end - second));
    model.roll_rest =
        limbBend(kind, {.theta_u = u[0], .alpha_u = u[1], .theta_v = v[0], .alpha_v = v[1]})
            .psi.value_or(0.0);
    for (BodyPartKind const trunk_kind : staticTrunkParts(kind)) {
        StaticPart part{};
        part.part = corePart(suit, trunk_kind, BodySide::k_center);
        part.offset = parent_joint;
        std::array<BodyPartKind, 5> const limb_kinds{kinds.root_ball, kinds.upper,
                                                     kinds.middle_ball, kinds.lower, kinds.end};
        for (std::size_t i = 0; i < limb_kinds.size(); ++i) {
            part.checked_by[i] =
                !partsAdjacent(limb_kinds[i], BodySide::k_right, trunk_kind, BodySide::k_center);
        }
        model.statics.push_back(part);
    }
    SkeletonPose const rest = trunkPose(suit, 0.0, 0.0);
    for (BodyPartKind const trunk_kind : movingTrunkParts(kind)) {
        model.moving_at_rest.push_back(
            placePart(suit, corePart(suit, trunk_kind, BodySide::k_center), rest,
                      rest.bones[toUnderlying(parentBone(kind))], 0.0));
    }
    model.field = buildEnvelopeField(suit, kind, k_torso_pitch_range, k_head_pitch_range);
    model.groups = movingGroups(suit, kind, k_torso_pitch_range, k_head_pitch_range);
    return model;
}

/// \brief The least exact outside value at parent point `x` over the static parts `solid` is
///   checked against.
double staticClearance(LimbModel const& model, LimbSolid solid, Vec3<double> const& x) {
    double least = std::numeric_limits<double>::infinity();
    for (StaticPart const& part : model.statics) {
        if (!part.checked_by[toUnderlying(solid)]) continue;
        Vec3<double> const r = x + part.offset;
        least = std::min(least, bodyPartOutsideMm(part.part, r.x, r.y, r.z));
    }
    return least;
}

/// \brief Whether parent point `x` of limb solid `solid` is farther than `needed` from every trunk
///   solid it is checked against, over the whole trunk range: the static parts exactly; the
///   moving parts through the envelope field inside its grid, and outside it through the grid's
///   box bound or, when that is not enough, exactly at every sub-interval minus its sweep.
bool clears(LimbModel const& model, LimbSolid solid, Vec3<double> const& x, double needed) {
    if (staticClearance(model, solid, x) <= needed) return false;
    if (envelopeLowerBoundMm(model.field, x) > needed) return true;
    if (insideGrid(model.field, x)) return false;
    return leastClearance(model.groups, x, needed + 1.0) > needed;
}

/// \brief Whether parent point `x` of limb solid `solid` lies inside a trunk solid (static, or
///   moving at rest) deeper than `movement`.
bool provenInside(LimbModel const& model, LimbSolid solid, Vec3<double> const& x, double movement) {
    if (-staticClearance(model, solid, x) > movement) return true;
    return std::ranges::any_of(model.moving_at_rest, [&](PlacedPart const& placed) {
        return -outsideAt(placed, x) > movement;
    });
}

/// \brief The verdict on one segment's solids for a node.
struct SegmentVerdict {
    bool blocked;
    bool clear;
};

/// \brief The half widths (radians) and largest `sin θ` of one direction's intervals in `box`.
double directionSpread(AngleRange theta, AngleRange alpha) {
    double const h_theta = 0.5 * (theta.max - theta.min) * k_rad_per_deg;
    double const h_alpha = 0.5 * (alpha.max - alpha.min) * k_rad_per_deg;
    double const largest_sin =
        theta.min <= 90.0 && theta.max >= 90.0
            ? 1.0
            : std::max(std::sin(theta.min * k_rad_per_deg), std::sin(theta.max * k_rad_per_deg));
    return h_theta + (h_alpha * largest_sin);
}

/// \brief The direction of `(theta, alpha)` in parent coordinates.
Vec3<double> localDirection(double theta, double alpha) {
    return lateralDirection(theta, alpha, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0});
}

/// \brief The centre of `range`.
double centreOf(AngleRange range) { return 0.5 * (range.min + range.max); }

/// \brief The upper segment's verdict for a node whose `u` intervals are those of `box`.
SegmentVerdict upperVerdict(LimbModel const& model, LimitNodeBox const& box, bool want_clear) {
    double const s_u = directionSpread(box.range[0], box.range[1]);
    Vec3<double> const u = localDirection(centreOf(box.range[0]), centreOf(box.range[1]));
    Vec3<double> const elbow = model.root + (u * model.upper_length);
    double const slack = model.slack[0];
    SegmentVerdict verdict{.blocked = false, .clear = want_clear};
    for (AxisSample const& sample : model.upper_samples) {
        Vec3<double> const x = model.root + (u * sample.along);
        double const movement = (sample.along * s_u) + slack;
        if (provenInside(model, LimbSolid::k_upper, x, movement)) return {true, false};
        if (verdict.clear && !clears(model, LimbSolid::k_upper, x, sample.radius + movement)) {
            verdict.clear = false;
        }
    }
    double const movement = (model.upper_length * s_u) + slack;
    if (provenInside(model, LimbSolid::k_middle_ball, elbow, movement)) return {true, false};
    if (verdict.clear &&
        !clears(model, LimbSolid::k_middle_ball, elbow, model.middle_radius + movement)) {
        verdict.clear = false;
    }
    return verdict;
}

/// \brief The lower segment's verdict for a node with box `box`.
SegmentVerdict lowerVerdict(LimbModel const& model, LimitNodeBox const& box, bool want_clear) {
    double const s_u = directionSpread(box.range[0], box.range[1]);
    double const s_v = directionSpread(box.range[2], box.range[3]);
    Vec3<double> const u = localDirection(centreOf(box.range[0]), centreOf(box.range[1]));
    Vec3<double> const v = localDirection(centreOf(box.range[2]), centreOf(box.range[3]));
    Vec3<double> const elbow = model.root + (u * model.upper_length);
    double const ride = (model.upper_length * s_u) + model.slack[0] + model.slack[1];
    SegmentVerdict verdict{.blocked = false, .clear = want_clear};
    for (AxisSample const& sample : model.lower_samples) {
        Vec3<double> const x = elbow + (v * sample.along);
        double const movement = ride + (sample.along * s_v);
        if (provenInside(model, LimbSolid::k_lower, x, movement)) return {true, false};
        if (verdict.clear && !clears(model, LimbSolid::k_lower, x, sample.radius + movement)) {
            verdict.clear = false;
        }
    }
    if (verdict.clear) {
        Vec3<double> const wrist = elbow + (v * model.lower_length);
        double const movement = ride + ((model.lower_length + model.end_radius) * s_v);
        if (!clears(model, LimbSolid::k_end_ball, wrist, model.end_radius + movement)) {
            verdict.clear = false;
        }
    }
    return verdict;
}

/// \brief The anatomy verdict for a node: proven outside, or proven inside the domain.
struct AnatomyVerdict {
    bool outside;
    bool inside;
};

/// \brief `x` taken into `(-180, 180]`.
double wrapSigned(double x) {
    double wrapped = x - (360.0 * std::floor((x + 180.0) / 360.0));
    if (wrapped <= -180.0) wrapped += 360.0;
    return wrapped;
}

/// \brief Whether no angle of `[low, high]` lies in `[window_low, window_high]` modulo 360.
/// \pre `high - low < 360`; `low`, `high` within 360 of the window.
bool cyclicMiss(double low, double high, double window_low, double window_high) {
    for (double const shift : {-360.0, 0.0, 360.0}) {
        if (low <= window_high + shift && high >= window_low + shift) return false;
    }
    return true;
}

/// \brief `beta_max` of `buildLimbLimitTree`'s roll bound (radians): `min(pi, angle(u0, u_c) +
///   s_u)` with `u0` the roll reference of `kind` and `u_c` the upper direction of `centre`.
double referenceAngleMax(LimbKind kind, LimbDirections const& centre, double s_u) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    Vec3<double> const forward{0.0, 1.0, 0.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    SphericalDirection const reference = rollReference(kind);
    Vec3<double> const u0 = lateralDirection(reference.theta, reference.alpha, right, forward, up);
    Vec3<double> const u_c = lateralDirection(centre.theta_u, centre.alpha_u, right, forward, up);
    double const angle = std::acos(std::clamp(dot(u0, u_c), -1.0, 1.0));
    return std::min(std::numbers::pi, angle + s_u);
}

/// \brief The anatomy verdict for `box`.
AnatomyVerdict anatomyVerdict(LimbModel const& model, LimitNodeBox const& box) {
    double const s_u = directionSpread(box.range[0], box.range[1]);
    double const s_v = directionSpread(box.range[2], box.range[3]);
    double const spread = s_u + s_v;
    double const spread_deg = spread / k_rad_per_deg;
    LimbDirections const centre{.theta_u = centreOf(box.range[0]),
                                .alpha_u = centreOf(box.range[1]),
                                .theta_v = centreOf(box.range[2]),
                                .alpha_v = centreOf(box.range[3])};
    LimbBend const bend = limbBend(model.kind, centre);
    double const phi_low = std::max(0.0, bend.phi - spread_deg);
    double const phi_high = std::min(180.0, bend.phi + spread_deg);
    AngleRange const bend_range = model.domain.bend;
    if (phi_low > bend_range.max || phi_high < bend_range.min) return {true, false};
    bool const bend_inside = phi_low >= bend_range.min && phi_high <= bend_range.max;
    double const rule_bend = rollRuleMinBend(model.kind);
    if (phi_high < rule_bend) {
        return {false, bend_inside && limbWithinAnatomy(model.kind, centre, model.roll_rest)};
    }
    double const rule_low = std::max(phi_low, rule_bend);
    double const sin_min =
        std::min(std::sin(rule_low * k_rad_per_deg), std::sin(phi_high * k_rad_per_deg));
    if (!bend.psi || spread >= sin_min) return {false, false};
    double const beta_max = referenceAngleMax(model.kind, centre, s_u);
    if (beta_max >= k_roll_bound_cutoff_deg * k_rad_per_deg) return {false, false};
    double const roll_spread =
        (std::asin(spread / sin_min) + (s_u / std::cos(0.5 * beta_max))) / k_rad_per_deg;
    double const offset = wrapSigned(*bend.psi - model.roll_rest);
    double const low = offset - roll_spread;
    double const high = offset + roll_spread;
    double const window_low = -model.domain.roll_half_window.min;
    double const window_high = model.domain.roll_half_window.max;
    bool const roll_inside = low >= window_low && high <= window_high;
    if (phi_low >= rule_bend && cyclicMiss(low, high, window_low, window_high)) {
        return {true, false};
    }
    return {false,
            bend_inside && roll_inside && limbWithinAnatomy(model.kind, centre, model.roll_rest)};
}

/// \brief The upper-segment verdicts of one root's `u` cell, memoized by depth and position.
class UpperCache {
   public:
    /// \brief The verdict for `box` at `depth` (computed once per distinct `u` box).
    SegmentVerdict get(LimbModel const& model, LimitNodeBox const& box, int depth,
                       LimitNodeBox const& root) {
        double const scale = std::ldexp(1.0, depth);
        auto const theta_index =
            static_cast<std::int64_t>(std::llround((box.range[0].min - root.range[0].min) * scale /
                                                   (root.range[0].max - root.range[0].min)));
        auto const alpha_index =
            static_cast<std::int64_t>(std::llround((box.range[1].min - root.range[1].min) * scale /
                                                   (root.range[1].max - root.range[1].min)));
        std::int64_t const key =
            (static_cast<std::int64_t>(depth) << 40) | (theta_index << 20) | alpha_index;
        auto const found = m_verdicts.find(key);
        if (found != m_verdicts.end()) return found->second;
        SegmentVerdict const verdict = upperVerdict(model, box, true);
        m_verdicts.emplace(key, verdict);
        return verdict;
    }

   private:
    std::unordered_map<std::int64_t, SegmentVerdict> m_verdicts;
};

/// \brief The state of one node.
LimitNodeState nodeState(LimbModel const& model, UpperCache& cache, LimitNodeBox const& box,
                         int depth, int max_depth, LimitNodeBox const& root) {
    AnatomyVerdict const anatomy = anatomyVerdict(model, box);
    if (anatomy.outside) return LimitNodeState::k_blocked;
    if (!anatomy.inside && depth >= max_depth) return LimitNodeState::k_blocked;
    SegmentVerdict const upper = cache.get(model, box, depth, root);
    if (upper.blocked) return LimitNodeState::k_blocked;
    bool const want_clear = anatomy.inside && upper.clear;
    SegmentVerdict const lower = lowerVerdict(model, box, want_clear);
    if (lower.blocked) return LimitNodeState::k_blocked;
    if (want_clear && lower.clear) return LimitNodeState::k_allowed;
    return depth < max_depth ? LimitNodeState::k_split : LimitNodeState::k_blocked;
}

/// \brief A node being built: its state and, when split, its 16 children.
struct BuiltNode {
    LimitNodeState state;
    std::vector<BuiltNode> children;
};

/// \brief The node with box `box` at `depth` and its descendants; a split node whose 16 children
///   are all leaves of one state becomes a leaf of that state.
BuiltNode buildNode(LimbModel const& model, UpperCache& cache, LimitNodeBox const& box, int depth,
                    int max_depth, LimitNodeBox const& root) {
    BuiltNode node{.state = nodeState(model, cache, box, depth, max_depth, root), .children = {}};
    if (node.state != LimitNodeState::k_split) return node;
    node.children.reserve(k_limit_child_count);
    for (std::uint32_t c = 0; c < k_limit_child_count; ++c) {
        node.children.push_back(
            buildNode(model, cache, limitChildBox(box, c), depth + 1, max_depth, root));
    }
    LimitNodeState const first = node.children.front().state;
    bool const uniform = first != LimitNodeState::k_split &&
                         std::ranges::all_of(node.children, [&](BuiltNode const& child) {
                             return child.state == first;
                         });
    if (uniform) {
        node.state = first;
        node.children.clear();
    }
    return node;
}

/// \brief One root's subtree: the root's encoded node and its descendants breadth first, child
///   indices relative to the start of `body`.
struct Subtree {
    LimitNodeState root_state;
    std::uint32_t root_first_child;
    std::vector<std::uint32_t> body;
};

/// \brief `root` laid out breadth first.
Subtree layOut(BuiltNode const& root) {
    Subtree subtree{.root_state = root.state, .root_first_child = 0, .body = {}};
    if (root.state != LimitNodeState::k_split) return subtree;
    std::deque<std::pair<std::reference_wrapper<BuiltNode const>, std::size_t>> queue;
    auto const open = [&](BuiltNode const& node) {
        auto const first = static_cast<std::uint32_t>(subtree.body.size());
        for (std::uint32_t c = 0; c < k_limit_child_count; ++c) {
            subtree.body.push_back(0);
            queue.emplace_back(std::cref(node.children[c]), first + c);
        }
        return first;
    };
    subtree.root_first_child = open(root);
    while (!queue.empty()) {
        auto const [node, slot] = queue.front();
        queue.pop_front();
        std::uint32_t first = 0;
        if (node.get().state == LimitNodeState::k_split) first = open(node.get());
        subtree.body[slot] = limitNode(node.get().state, first);
    }
    return subtree;
}

/// \brief Whether the fixed root ball of `model` clears every trunk solid it is checked against
///   over the whole trunk range (exact distances at the envelope sub-intervals minus sweeps).
bool rootBallClear(LimbModel const& model) {
    double const needed = model.root_radius;
    if (staticClearance(model, LimbSolid::k_root_ball, model.root) <= needed) return false;
    return leastClearance(model.groups, model.root, k_envelope_cap_mm) > needed;
}

}  // namespace

std::span<BodyPartKind const> staticTrunkParts(LimbKind kind) {
    if (kind == LimbKind::k_arm) {
        if (k_look_neck_share > 0.0) return k_arm_static_moving_neck;
        return k_arm_static;
    }
    return k_leg_static;
}

std::span<BodyPartKind const> movingTrunkParts(LimbKind kind) {
    if (kind == LimbKind::k_arm) {
        if (k_look_neck_share > 0.0) return k_arm_moving_with_neck;
        return k_arm_moving;
    }
    return k_leg_moving;
}

double nodeMovementBoundMm(LimitNodeBox const& box, LimbSolidLevel level, double reach_mm,
                           double upper_length_mm) {
    double const s_u = directionSpread(box.range[0], box.range[1]);
    if (level == LimbSolidLevel::k_upper) return reach_mm * s_u;
    double const s_v = directionSpread(box.range[2], box.range[3]);
    return (upper_length_mm * s_u) + (reach_mm * s_v);
}

double limbEndRadiusMm(suit::SuitType suit, LimbKind kind) {
    LimbBones const bones =
        limbBones(kind == LimbKind::k_arm ? Limb::k_right_arm : Limb::k_right_leg);
    Vec3<double> const joint = offsetMm(suitSkeleton(suit).joint[toUnderlying(bones.end)]);
    double farthest = 0.0;
    if (kind == LimbKind::k_arm) {
        BodyPart const& hand = corePart(suit, BodyPartKind::k_hand, BodySide::k_right);
        Vec3<double> const half = offsetMm(hand.half_extents);
        farthest = magnitude(offsetMm(hand.a) - joint) + std::max({half.x, half.y, half.z});
    } else {
        BodyPart const& foot = corePart(suit, BodyPartKind::k_foot, BodySide::k_right);
        for (Vec3<double> const& corner : corners(restBounds(foot))) {
            farthest = std::max(farthest, magnitude(corner - joint));
        }
        BodyPart const& ankle = corePart(suit, BodyPartKind::k_ankle_joint, BodySide::k_right);
        farthest = std::max(farthest, magnitude(offsetMm(ankle.a) - joint) + mmOf(ankle.radius));
    }
    return std::ceil(farthest);
}

std::array<double, 2> limbLengthSlackMm(suit::SuitType suit, LimbKind kind) {
    if (kind == LimbKind::k_leg) return {0.0, 0.0};
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    std::array<double, 2> const rest = limbRestLengthsMm(suit, Limb::k_right_arm);
    return {std::fabs(rest[0] - mmOf(p.upper_arm_length)),
            std::fabs(rest[1] - mmOf(p.forearm_length))};
}

EnvelopeField buildEnvelopeField(suit::SuitType suit, LimbKind kind, AngleRange torso_pitch,
                                 AngleRange head_pitch) {
    std::vector<PartGroup> const groups = movingGroups(suit, kind, torso_pitch, head_pitch);
    double const big = std::numeric_limits<double>::infinity();
    Vec3<double> low{big, big, big};
    Vec3<double> high{-big, -big, -big};
    for (PartGroup const& group : groups) {
        for (PlacedPart const& placed : group.placed) {
            for (Vec3<double> const& corner : corners(restBounds(placed.part))) {
                Vec3<double> const p = parentOf(placed, corner);
                low = {std::min(low.x, p.x - placed.sweep), std::min(low.y, p.y - placed.sweep),
                       std::min(low.z, p.z - placed.sweep)};
                high = {std::max(high.x, p.x + placed.sweep), std::max(high.y, p.y + placed.sweep),
                        std::max(high.z, p.z + placed.sweep)};
            }
        }
    }
    EnvelopeField field{};
    field.kind = kind;
    field.torso_pitch = torso_pitch;
    field.head_pitch = head_pitch;
    field.origin_mm = {low.x - k_envelope_margin_mm, low.y - k_envelope_margin_mm,
                       low.z - k_envelope_margin_mm};
    std::array<double, 3> const top{high.x + k_envelope_margin_mm, high.y + k_envelope_margin_mm,
                                    high.z + k_envelope_margin_mm};
    for (std::size_t k = 0; k < 3; ++k) {
        field.count[k] = static_cast<std::int64_t>(
                             std::ceil((top[k] - field.origin_mm[k]) / k_envelope_cell_mm)) +
                         1;
    }
    field.values.assign(static_cast<std::size_t>(field.count[0] * field.count[1] * field.count[2]),
                        0.0);
    parallelFor(field.count[2], [&](std::int64_t k) {
        for (std::int64_t j = 0; j < field.count[1]; ++j) {
            for (std::int64_t i = 0; i < field.count[0]; ++i) {
                Vec3<double> const x{
                    field.origin_mm[0] + (static_cast<double>(i) * k_envelope_cell_mm),
                    field.origin_mm[1] + (static_cast<double>(j) * k_envelope_cell_mm),
                    field.origin_mm[2] + (static_cast<double>(k) * k_envelope_cell_mm)};
                field.values[static_cast<std::size_t>(
                    i + (field.count[0] * (j + (field.count[1] * k))))] =
                    leastClearance(groups, x, k_envelope_cap_mm);
            }
        }
    });
    return field;
}

double envelopeLowerBoundMm(EnvelopeField const& field, Vec3<double> const& p_mm) {
    std::array<double, 3> const p{p_mm.x, p_mm.y, p_mm.z};
    double outside_squared = 0.0;
    std::array<std::int64_t, 3> index{};
    for (std::size_t k = 0; k < 3; ++k) {
        double const top =
            field.origin_mm[k] + (static_cast<double>(field.count[k] - 1) * k_envelope_cell_mm);
        double const gap = std::max({0.0, field.origin_mm[k] - p[k], p[k] - top});
        outside_squared += gap * gap;
        index[k] = std::clamp<std::int64_t>(
            std::llround((p[k] - field.origin_mm[k]) / k_envelope_cell_mm), 0, field.count[k] - 1);
    }
    if (outside_squared > 0.0) return k_envelope_margin_mm + std::sqrt(outside_squared);
    return field.values[static_cast<std::size_t>(
               index[0] + (field.count[0] * (index[1] + (field.count[1] * index[2]))))] -
           (k_envelope_cell_mm * std::numbers::sqrt3 * 0.5);
}

LimbLimitTree buildLimbLimitTree(suit::SuitType suit, LimbKind kind, int max_depth) {
    LimbModel const model = limbModel(suit, kind);
    LimbRootGrid const& grid = limbRootGrid(kind);
    LimbLimitTree tree{};
    tree.theta_u = model.domain.theta_u;
    tree.alpha_u = model.domain.alpha_u;
    tree.root_counts = grid.counts;
    tree.root_cell_deg = grid.cell_deg;
    tree.max_depth = static_cast<std::uint8_t>(max_depth);
    tree.roll_rest = model.roll_rest;
    std::int64_t const u_cells =
        static_cast<std::int64_t>(grid.counts[0]) * static_cast<std::int64_t>(grid.counts[1]);
    std::int64_t const v_cells =
        static_cast<std::int64_t>(grid.counts[2]) * static_cast<std::int64_t>(grid.counts[3]);
    std::size_t const roots = static_cast<std::size_t>(u_cells * v_cells);
    bool const root_ball_clear = rootBallClear(model);
    std::vector<std::vector<Subtree>> per_u(static_cast<std::size_t>(u_cells));
    parallelFor(u_cells, [&](std::int64_t u_cell) {
        std::vector<Subtree>& subtrees = per_u[static_cast<std::size_t>(u_cell)];
        subtrees.resize(static_cast<std::size_t>(v_cells));
        if (!root_ball_clear) {
            for (Subtree& subtree : subtrees) subtree.root_state = LimitNodeState::k_blocked;
            return;
        }
        UpperCache cache;
        for (std::int64_t v_cell = 0; v_cell < v_cells; ++v_cell) {
            auto const root = static_cast<std::uint32_t>((u_cell * v_cells) + v_cell);
            LimitNodeBox const box = limitRootBox(tree, root);
            subtrees[static_cast<std::size_t>(v_cell)] =
                layOut(buildNode(model, cache, box, 0, max_depth, box));
        }
    });
    tree.nodes.assign(roots, 0);
    std::size_t root = 0;
    for (std::vector<Subtree> const& subtrees : per_u) {
        for (Subtree const& subtree : subtrees) {
            auto const base = static_cast<std::uint32_t>(tree.nodes.size());
            tree.nodes[root] =
                limitNode(subtree.root_state, subtree.root_state == LimitNodeState::k_split
                                                  ? base + subtree.root_first_child
                                                  : 0);
            for (std::uint32_t const node : subtree.body) {
                LimitNodeState const state = limitNodeState(node);
                tree.nodes.push_back(limitNode(state, state == LimitNodeState::k_split
                                                          ? base + limitNodeFirstChild(node)
                                                          : 0));
            }
            ++root;
        }
    }
    return tree;
}

JointLimitTable buildJointLimitTable(suit::SuitType suit) {
    return JointLimitTable{.suit = suit,
                           .arm = buildLimbLimitTree(suit, LimbKind::k_arm, k_max_depth),
                           .leg = buildLimbLimitTree(suit, LimbKind::k_leg, k_max_depth),
                           .torso_pitch = k_torso_pitch_range,
                           .head_pitch = k_head_pitch_range};
}

}  // namespace unbound
