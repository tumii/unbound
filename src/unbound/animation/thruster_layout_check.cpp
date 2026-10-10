#include "src/unbound/animation/thruster_layout_check.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

namespace unbound {

namespace {

using V = Vec3<double>;

/// \brief Distance below which a separating-axis candidate (a cross product of box axes) is
///   degenerate.
constexpr double k_axis_degenerate = 1e-9;

/// \brief How far one view's horizontal reach (mm) puts the check aim's target.
constexpr double k_check_target_mm = 10'000.0;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `v` in millimetres.
V mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief `ceil(max(0, x))` as whole millimetres.
I64 ceilPositive(double x) { return x > 0.0 ? static_cast<I64>(std::ceil(x - 1e-9)) : 0; }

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

}  // namespace

double weaponBoxOutsideMm(WeaponBoxPose const& box, Vec3<double> const& p) {
    V const rel = p - mmOf(box.center);
    V const h = mmOf(box.half_extents);
    V const q{std::fabs(dot(rel, box.right)) - h.x, std::fabs(dot(rel, box.up)) - h.y,
              std::fabs(dot(rel, box.forward)) - h.z};
    V const outer{std::max(q.x, 0.0), std::max(q.y, 0.0), std::max(q.z, 0.0)};
    return magnitude(outer) + std::min(std::max({q.x, q.y, q.z}), 0.0);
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
    std::array<ThrusterGeometry, k_max_thrusters> const all = derivedThrusters(c.layout);
    std::size_t const count = thrusterEntries(c.layout);
    ThrusterCheckFiring firing;
    firing.count = count;
    std::array<ThrusterPodInput, k_max_thrusters> inputs{};
    for (std::size_t i = 0; i < count; ++i) {
        Bone const bone = thrusterBone(all[i]);
        BoneFrame const& frame = scene.torso.bones[toUnderlying(bone)];
        firing.centers[i] = mmOf(restPointOn(suit, scene.torso, bone, all[i].center));
        inputs[i] = {.center_mm = firing.centers[i],
                     .right = frame.right,
                     .forward = frame.forward,
                     .up = frame.up};
    }
    JetDirection const g = k_jet_directions[exhaust];
    V const w = normalized(
        V{static_cast<double>(g.out), static_cast<double>(g.forward), static_cast<double>(g.up)});
    firing.fires =
        thrusterFiring(suit, clearance, std::span<ThrusterPodInput const>(inputs.data(), count),
                       V{0.0, 1.0, 0.0}, w, true, length);
    return firing;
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

}  // namespace unbound
