#include "tools/arm_layout/hold_search.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <mutex>
#include <numbers>
#include <optional>
#include <thread>
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/steady_hold.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound::tools {
namespace {

using Category = weapon::WeaponCategoryType;
using P = Vec3<double>;

constexpr double k_deg = std::numbers::pi / 180.0;

static_assert(k_hold_support_margin_min_mm == k_steady_release_band.numerical_value_in(mm));

/// \brief The check pitches.
constexpr std::array<double, 37> k_check_pitches = [] {
    std::array<double, 37> pitches{};
    pitches[0] = -89.0;
    for (std::size_t i = 1; i < 36; ++i) pitches[i] = -85.0 + (5.0 * static_cast<double>(i - 1));
    pitches[36] = 89.0;
    return pitches;
}();

/// \brief The spacing (mm) of the capsule and face samples.
constexpr double k_sample_mm = 10.0;

/// \brief `v` in untyped mm.
P mmOf(Vec3<Length> const& v) {
    return P{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief Whether `kind` is a human arm part, left out of the body the gun is checked against.
bool armKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

/// \brief The samples of the box `pose`: a grid of about `k_sample_mm` on each face, edges in.
std::vector<Vec3<Length>> boxSamples(WeaponBoxPose const& pose) {
    std::vector<Vec3<Length>> points;
    std::array<P, 3> const axes = {pose.right, pose.up, pose.forward};
    std::array<double, 3> const half = {pose.half_extents.x.numerical_value_in(mm),
                                        pose.half_extents.y.numerical_value_in(mm),
                                        pose.half_extents.z.numerical_value_in(mm)};
    for (std::size_t normal = 0; normal < 3; ++normal) {
        std::size_t const u = (normal + 1) % 3;
        std::size_t const v = (normal + 2) % 3;
        int const nu = std::max(1, static_cast<int>(std::ceil(2.0 * half[u] / k_sample_mm)));
        int const nv = std::max(1, static_cast<int>(std::ceil(2.0 * half[v] / k_sample_mm)));
        for (double const sign : {-1.0, 1.0}) {
            for (int i = 0; i <= nu; ++i) {
                for (int j = 0; j <= nv; ++j) {
                    double const a = -half[u] + (2.0 * half[u] * i / nu);
                    double const b = -half[v] + (2.0 * half[v] * j / nv);
                    P const offset =
                        axes[normal] * (sign * half[normal]) + axes[u] * a + axes[v] * b;
                    points.push_back(pose.center +
                                     Vec3<Length>{offset.x * mm, offset.y * mm, offset.z * mm});
                }
            }
        }
    }
    return points;
}

/// \brief The signed distance (mm) from `p` to the oriented box `box` (negative inside).
double boxDistanceMm(WeaponBoxPose const& box, Vec3<Length> const& p) {
    P const local = mmOf(p - box.center);
    std::array<double, 3> const q = {
        std::abs(dot(local, box.right)) - box.half_extents.x.numerical_value_in(mm),
        std::abs(dot(local, box.up)) - box.half_extents.y.numerical_value_in(mm),
        std::abs(dot(local, box.forward)) - box.half_extents.z.numerical_value_in(mm)};
    double const ox = std::max(q[0], 0.0);
    double const oy = std::max(q[1], 0.0);
    double const oz = std::max(q[2], 0.0);
    return std::sqrt((ox * ox) + (oy * oy) + (oz * oz)) +
           std::min(std::max({q[0], q[1], q[2]}), 0.0);
}

/// \brief The part boxes of `weapon` held as `box` on `carrier`, the trigger box left out when
///   `drop_trigger` (a cylinder's or frustum's radial extents both the larger of its two).
std::vector<WeaponBoxPose> gunParts(WeaponBoxPose const& box, weapon::WeaponType weapon,
                                    Category carrier, bool drop_trigger) {
    WeaponPartPoses poses = weaponPartPoses(box, weapon, 0.0, 0.0, 0.0, carrier);
    if (drop_trigger && weaponTriggerBox(weapon, carrier).has_value()) --poses.count;
    std::vector<WeaponBoxPose> parts;
    for (std::size_t i = 0; i < poses.count; ++i) {
        WeaponBoxPose part = poses.parts[i].pose;
        if (checkedShape(poses.parts[i].shape) != WeaponPartShape::k_box) {
            Length const radial = std::max(part.half_extents.x, part.half_extents.y);
            part.half_extents.x = radial;
            part.half_extents.y = radial;
        }
        parts.push_back(part);
    }
    return parts;
}

// ISSUE 26-10-18-12 Hold measure: core layer, coarse sampling, standing body only
/// \brief The number of samples of `parts` strictly inside the core body of `state` posed on
///   `torso`, the human arms excepted.
std::size_t gunBodyClips(PlayerState const& state, SkeletonPose const& torso,
                         std::vector<WeaponBoxPose> const& parts) {
    BodyPartPoses const body = bodyPartPosesOn(state, torso, BodyLayer::k_core);
    std::size_t clips = 0;
    for (WeaponBoxPose const& part : parts) {
        for (Vec3<Length> const& p : boxSamples(part)) {
            for (std::size_t i = 0; i < body.count; ++i) {
                if (armKind(body.parts[i].kind)) continue;
                if (posedBodyPartOutsideMm(state, BodyLayer::k_core, body.parts[i], p) < 0.0) {
                    ++clips;
                    break;
                }
            }
        }
    }
    return clips;
}

/// \brief The number of samples of the right arm's upper arm and forearm (their core radii) that
///   lie within their radius of a part of `parts`.
std::size_t armGunClips(BodyProportions const& p, HumanArmPose const& arm,
                        std::vector<WeaponBoxPose> const& parts) {
    std::size_t clips = 0;
    auto const capsule = [&](Vec3<Length> const& a, Vec3<Length> const& b, double r0, double r1) {
        double const length = magnitude(b - a).numerical_value_in(mm);
        int const steps = std::max(1, static_cast<int>(std::ceil(length / k_sample_mm)));
        for (int i = 0; i <= steps; ++i) {
            double const t = static_cast<double>(i) / steps;
            Vec3<Length> const c = a + (b - a) * t;
            double const r = r0 + ((r1 - r0) * t);
            for (WeaponBoxPose const& part : parts) {
                if (boxDistanceMm(part, c) < r) {
                    ++clips;
                    break;
                }
            }
        }
    };
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    capsule(arm.shoulder, arm.elbow, mm_of(p.upper_arm_radius.start),
            mm_of(p.upper_arm_radius.end));
    capsule(arm.elbow, arm.wrist, mm_of(p.forearm_radius.start), mm_of(p.forearm_radius.end));
    return clips;
}

/// \brief Whether `kind` is a trunk part (head, jaw, neck, yoke, chest, abdomen, pelvis).
bool trunkKind(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
            return true;
        default:
            break;
    }
    return false;
}

/// \brief The number of the right arm's axis samples (every `k_sample_mm`, the upper arm's beyond
///   its shoulder ball and its own start radius from the shoulder, the whole forearm), each with
///   its core radius, that lie within that radius of a core trunk part of `state` posed on
///   `torso`: the arm entering the trunk.
std::size_t armTrunkClips(PlayerState const& state, SkeletonPose const& torso,
                          BodyProportions const& p, HumanArmPose const& arm) {
    BodyPartPoses const body = bodyPartPosesOn(state, torso, BodyLayer::k_core);
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    double const skip = mm_of(p.shoulder_joint_radius) + mm_of(p.upper_arm_radius.start);
    std::size_t clips = 0;
    auto const capsule = [&](Vec3<Length> const& a, Vec3<Length> const& b, double r0, double r1,
                             double from_mm) {
        double const length = magnitude(b - a).numerical_value_in(mm);
        int const steps = std::max(1, static_cast<int>(std::ceil(length / k_sample_mm)));
        for (int i = 0; i <= steps; ++i) {
            double const t = static_cast<double>(i) / steps;
            if (t * length < from_mm) continue;
            Vec3<Length> const c = a + (b - a) * t;
            double const r = r0 + ((r1 - r0) * t);
            for (std::size_t j = 0; j < body.count; ++j) {
                if (!trunkKind(body.parts[j].kind)) continue;
                if (posedBodyPartOutsideMm(state, BodyLayer::k_core, body.parts[j], c) < r) {
                    ++clips;
                    break;
                }
            }
        }
    };
    capsule(arm.shoulder, arm.elbow, mm_of(p.upper_arm_radius.start), mm_of(p.upper_arm_radius.end),
            skip);
    capsule(arm.elbow, arm.wrist, mm_of(p.forearm_radius.start), mm_of(p.forearm_radius.end), 0.0);
    return clips;
}

/// \brief The right shoulder of `state` posed for `aim` and `motion`.
Vec3<Length> rightShoulder(PlayerState const& state, WeaponAim const& aim,
                           BodyMotion const& motion) {
    return torsoSkeletonPose(state, aim.frame, motion)
        .bones[toUnderlying(Bone::k_right_upper_arm)]
        .origin;
}

/// \brief The left shoulder of `state` posed for `aim` and `motion`.
Vec3<Length> leftShoulder(PlayerState const& state, WeaponAim const& aim,
                          BodyMotion const& motion) {
    return torsoSkeletonPose(state, aim.frame, motion)
        .bones[toUnderlying(Bone::k_left_upper_arm)]
        .origin;
}

/// \brief `f(i)` for every `i` in `[0, n)`, evaluated in parallel threads, in index order.
template <typename T, typename F>
std::vector<T> parallelMap(std::size_t n, F const& f) {
    std::vector<T> out(n);
    std::size_t const workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1,
                                                        std::max<std::size_t>(n, 1));
    std::vector<std::jthread> threads;
    for (std::size_t w = 0; w < workers; ++w) {
        threads.emplace_back([&, w] {
            for (std::size_t i = w; i < n; i += workers) out[i] = f(i);
        });
    }
    return out;
}

/// \brief The barrel of `key` as (yaw, pitch) degrees about the hold frame's up and right.
std::pair<double, double> barrelAngles(DirectionMilli d) {
    double const r = d.right;
    double const f = d.forward;
    double const u = d.up;
    return {std::atan2(r, f) / k_deg, std::atan2(u, std::hypot(r, f)) / k_deg};
}

/// \brief The barrel of yaw `yaw_deg` and pitch `pitch_deg` in thousandths.
DirectionMilli barrelOf(double yaw_deg, double pitch_deg) {
    double const y = yaw_deg * k_deg;
    double const p = pitch_deg * k_deg;
    return DirectionMilli{
        .right = static_cast<std::int16_t>(std::lround(1000.0 * std::sin(y) * std::cos(p))),
        .forward = static_cast<std::int16_t>(std::lround(1000.0 * std::cos(y) * std::cos(p))),
        .up = static_cast<std::int16_t>(std::lround(1000.0 * std::sin(p)))};
}

/// \brief The objective of a key: unyielding failures, yield entries, wrist excess, failure depth,
///   residual excess, distance from seed, aim error.
struct Score {
    std::size_t hard = 0;
    std::size_t yields = 0;
    double wrist = 0.0;
    double depth = 0.0;
    double residual = 0.0;
    double aim = 0.0;
    double distance = 0.0;
    bool operator<(Score const& o) const {
        constexpr double k_eps = 1e-9;
        if (hard != o.hard) return hard < o.hard;
        if (yields != o.yields) return yields < o.yields;
        if (std::abs(wrist - o.wrist) > k_eps) return wrist < o.wrist;
        if (std::abs(depth - o.depth) > k_eps) return depth < o.depth;
        if (std::abs(residual - o.residual) > k_eps) return residual < o.residual;
        if (std::abs(distance - o.distance) > k_eps) return distance < o.distance;
        return aim < o.aim - k_eps;
    }
};

}  // namespace

WristAngles wristAngles(HumanArmPose const& arm) {
    Vec3<double> const d = normalized(arm.wrist - arm.elbow);
    Vec3<double> const n = cross(arm.hand_up, arm.hand_forward);
    double const along = dot(d, arm.hand_forward);
    return WristAngles{.deviation_deg = std::atan2(dot(d, n), along) / k_deg,
                       .flexion_deg = std::atan2(dot(d, arm.hand_up), along) / k_deg};
}

std::vector<weapon::WeaponType> holdGunSet(suit::SuitType suit, HoldClass cls) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    int const count = cls == HoldClass::k_side_arm ? cap.sidearm
                      : cls == HoldClass::k_small  ? cap.small
                      : cls == HoldClass::k_medium ? cap.medium
                      : cls == HoldClass::k_large  ? cap.large
                                                   : 1;
    std::vector<weapon::WeaponType> guns;
    if (count == 0) return guns;
    if (cls == HoldClass::k_arm)
        return {weapon::WeaponType::k_railgun, weapon::WeaponType::k_grapple};
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const own = weapon::category(w);
        if (cls == HoldClass::k_large) {
            if (own == Category::k_large || own == Category::k_medium) guns.push_back(w);
            continue;
        }
        bool const hand =
            own == Category::k_side_arm || own == Category::k_small || own == Category::k_medium;
        if (hand && carrierTakes(holdClassCarrier(cls), own)) guns.push_back(w);
    }
    return guns;
}

HoldCase holdCase(suit::SuitType suit, HoldClass cls, weapon::WeaponType weapon, double pitch_deg) {
    HoldCase c{.state = armLayoutState(suit, pitch_deg),
               .aim = armLayoutAim(suit, pitch_deg),
               .motion = armLayoutMotion(pitch_deg),
               .cls = cls,
               .weapon = weapon,
               .pitch_deg = pitch_deg};
    if (cls == HoldClass::k_arm) {
        SlotWeapons weapons{};
        weapons.fill(weapon::WeaponType::k_none);
        weapons[toUnderlying(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
        weapons[toUnderlying(InventorySlot::k_arm)] = weapon;
        c.state.spawn.loadout.weapons = weapons;
        c.state.spawn.arm_weapon = weapon;
        c.state.live.arm.item =
            weapon == weapon::WeaponType::k_grapple ? ArmItem::k_grapple : ArmItem::k_weapon;
        c.state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        return c;
    }
    auto const [weapons, slot] = placedOn(suit, weapon, holdClassCarrier(cls));
    c.state.spawn.loadout.weapons = weapons;
    c.state.live.slots.current = static_cast<std::uint8_t>(slot);
    return c;
}

HoldMeasure measureHold(JointLimitTable const& table, HoldCase const& c, HoldCurve const& curve,
                        bool exact) {
    PlayerState const& state = c.state;
    suit::SuitType const suit = state.spawn.suit_type;
    Category const carrier = holdClassCarrier(c.cls);
    detail::HoldFrame const frame = detail::holdFrame(state, c.aim.frame);
    HoldSample const sample = holdAt(curve, detail::aimElevationDeg(c.aim.frame));
    HeldGun const gun = detail::heldGunAt(frame, sample, c.weapon, carrier);
    WeaponBoxPose const box = detail::heldGunBox(gun, c.weapon);
    Vec3<Length> const pole = detail::holdFramePoint(frame, sample.elbow_hint_mm);
    HoldMeasure m;
    m.barrel_up = std::abs(gun.basis.forward.z);
    Vec3<Length> const eye = eyePoint(state);
    Vec3<double> const view = aimDirFromViewAngles(state);
    Vec3<Length> const target = eye + view * k_hold_aim_target_mm;
    Vec3<double> const toward = normalized(target - gun.muzzle_anchor);
    m.aim_error_deg = std::acos(std::clamp(dot(toward, gun.basis.forward), -1.0, 1.0)) / k_deg;
    SkeletonPose const posed = torsoSkeletonPose(state, c.aim.frame, c.motion);
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    std::optional<std::array<Vec3<Length>, 3>> robot;
    HumanArmPoses arms_flat{};
    if (handHold(c.cls)) {
        SteadyPitchInterval const interval = steadyPitchInterval(suit, c.weapon);
        HumanArmPoses const arms_posed =
            settledHoldArms(state, c.aim, box, interval, pole, c.motion);
        arms_flat = settledHoldArms(state, c.aim, box, interval, pole);
        WeaponBoxPose grip_box = box;
        grip_box.half_extents = weaponFrameVec(weaponGripHalfExtents(c.weapon));
        detail::HandTarget const grip =
            detail::gripTarget(grip_box, c.weapon, suit, BodySide::k_right);
        Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
        Vec3<Length> const wrist = grip.palm - grip.forward * detail::wristToPalm(suit);
        double margin = 1e9;
        for (BodyMotion const& motion : {BodyMotion{}, c.motion}) {
            Length const distance = magnitude(wrist - rightShoulder(state, c.aim, motion));
            margin =
                std::min(margin, (reach * k_hold_reach_fraction - distance).numerical_value_in(mm));
        }
        m.reach_margin_mm = margin;
        if (c.cls == HoldClass::k_side_arm) {
            if (holdWristRuled(suit)) m.wrist = wristAngles(arms_posed.right);
            double support = 1e9;
            for (BodyMotion const& motion : {BodyMotion{}, c.motion}) {
                support = std::min(support, supportMargin(suit, grip_box, c.weapon,
                                                          leftShoulder(state, c.aim, motion))
                                                .numerical_value_in(mm));
            }
            m.support_margin_mm = support;
            HumanArmPose const& r = arms_posed.right;
            Vec3<double> const u = normalized(r.wrist - r.shoulder);
            Vec3<double> const e{(r.elbow.x - r.shoulder.x).numerical_value_in(mm),
                                 (r.elbow.y - r.shoulder.y).numerical_value_in(mm),
                                 (r.elbow.z - r.shoulder.z).numerical_value_in(mm)};
            m.elbow_lateral_mm = dot(e - u * dot(e, u), frame.right);
        }
        std::vector<WeaponBoxPose> const parts = gunParts(box, c.weapon, carrier, true);
        m.gun_clip = gunBodyClips(state, posed, parts);
        if (exact) {
            for (HeldArmPoseFinding const& f : heldArmPoseViolations(
                     table, state, c.aim, c.motion, arms_posed, box, c.weapon, carrier)) {
                if (f.arm != BodySide::k_right) continue;
                if (f.kind == HeldArmViolationKind::k_limits) m.limits_ok = false;
                if (f.kind == HeldArmViolationKind::k_limb ||
                    f.kind == HeldArmViolationKind::k_arm_gun) {
                    ++m.holder_clip;
                }
            }
        } else {
            SkeletonPose const skeleton =
                detail::skeletonWithArms(state, c.aim, arms_posed, c.motion);
            m.limits_ok =
                withinJointLimits(table, skeleton).limb_ok[toUnderlying(Limb::k_right_arm)] ||
                (withinAnatomy(table, skeleton).limb_ok[toUnderlying(Limb::k_right_arm)] &&
                 armTrunkClips(state, posed, p, arms_posed.right) == 0);
            m.holder_clip = armGunClips(p, arms_posed.right, parts);
        }
    } else {
        double const side = c.cls == HoldClass::k_arm ? 1.0 : -1.0;
        ArmLayout layout = suitArmLayout(suit);
        (side > 0.0 ? layout.arm_hold : layout.large_hold) = curve;
        auto const pitch_int = static_cast<I32>(std::lround(c.pitch_deg));
        ArmLayoutDrawn const drawn = armLayoutDrawn(layout, suit, c.weapon, side, c.pitch_deg);
        WeaponPart const rail = *weaponRail(c.weapon, carrier);
        Length const l = MilliMeterF64{layout.segment_length};
        Length const comfort = (l + l) * (1.0 - k_rail_arm_soft_reach_band);
        m.reach_margin_mm =
            (comfort -
             magnitude(railClawAnchor(drawn.held, rail, MilliMeterF64{railGripSlide(rail)}) -
                       drawn.arm.chain.joint[0]))
                .numerical_value_in(mm);
        std::array<weapon::WeaponType, 1> const guns = {c.weapon};
        std::array<I32, 1> const pitches = {pitch_int};
        for (ArmViolation const& v : armFiringViolationsAt(layout, suit, side, guns, pitches)) {
            switch (v.kind) {
                case ArmViolationKind::k_hint_chord:
                case ArmViolationKind::k_arm_body:
                case ArmViolationKind::k_arm_head:
                case ArmViolationKind::k_arm_gun:
                    ++m.holder_clip;
                    break;
                case ArmViolationKind::k_gun_body:
                case ArmViolationKind::k_gun_head:
                case ArmViolationKind::k_view:
                    ++m.gun_clip;
                    break;
                default:
                    break;
            }
        }
        m.gun_clip += gunBodyClips(state, posed, gunParts(box, c.weapon, carrier, false));
        arms_flat = settledHoldArms(state, c.aim, box);
        SkeletonPose const flat = torsoSkeletonPose(state, c.aim.frame, BodyMotion{});
        Vec3<Length> const root = detail::weaponArmRootOn(state, flat, side);
        std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(suit);
        Vec3<double> const hint =
            poleBendHint(root, pole, flat.bones[toUnderlying(Bone::k_chest)].right * side);
        RailArmPose const arm = railArmSolve(root, lengths[0], lengths[1], hint, box, rail,
                                             MilliMeterF64{railGripSlide(rail)});
        robot =
            std::array<Vec3<Length>, 3>{arm.chain.joint[0], arm.chain.joint[1], arm.chain.joint[2]};
    }
    m.clip = m.gun_clip + m.holder_clip;
    m.cover = viewCoverOf(eye, yawFromQuantum(state.live.look.view_yaw),
                          pitchFromQuantum(state.live.look.view_pitch),
                          heldViewSolidsOf(suit, box, c.weapon, carrier, arms_flat, robot));
    return m;
}

bool holdHardFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    if (m.reach_margin_mm < 0.0 || !m.limits_ok || m.clip > 0) return true;
    if (m.barrel_up > std::sin(89.0 * k_deg)) return true;
    if (holdCoverStrict(cls, pitch_deg)) {
        if (m.cover.cover > holdCoverLimit(cls, pitch_deg)) return true;
        if (holdGunBand(cls, pitch_deg) && m.cover.gun < holdGunMin(cls)) return true;
    }
    if (holdWristExcessDeg(cls, pitch_deg, m) > 0.0 ||
        holdSupportDeficitMm(cls, pitch_deg, m) > 0.0 ||
        holdElbowDeficitMm(cls, pitch_deg, m) > 0.0)
        return true;
    return m.aim_error_deg > k_hold_aim_error_max_deg;
}

double holdWristExcessDeg(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    if (cls != HoldClass::k_side_arm || std::abs(pitch_deg) > k_hold_wrist_band_deg ||
        !m.wrist.has_value()) {
        return 0.0;
    }
    double const bound = holdWristMaxDeg(pitch_deg);
    return std::max(0.0, std::abs(m.wrist->flexion_deg) - bound) +
           std::max(0.0, m.wrist->deviation_deg - bound) +
           std::max(0.0, -k_hold_wrist_radial_max_deg - m.wrist->deviation_deg);
}

double holdSupportDeficitMm(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    if (cls != HoldClass::k_side_arm || std::abs(pitch_deg) > k_hold_support_band_deg ||
        !m.support_margin_mm.has_value()) {
        return 0.0;
    }
    return std::max(0.0, k_hold_support_margin_min_mm - *m.support_margin_mm);
}

double holdElbowDeficitMm(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    if (cls != HoldClass::k_side_arm || std::abs(pitch_deg) > k_hold_wrist_band_deg ||
        !m.elbow_lateral_mm.has_value()) {
        return 0.0;
    }
    return std::max(0.0, k_hold_elbow_out_min_mm - *m.elbow_lateral_mm);
}

std::vector<HoldYieldKind> holdYieldKinds(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    std::vector<HoldYieldKind> kinds;
    if (handHold(cls)) return kinds;
    if (m.reach_margin_mm < 0.0) kinds.push_back(HoldYieldKind::k_reach);
    if (m.holder_clip > 0) kinds.push_back(HoldYieldKind::k_arm_clip);
    if (m.gun_clip > 0) kinds.push_back(HoldYieldKind::k_gun_clip);
    if (holdCoverStrict(cls, pitch_deg) && holdGunBand(cls, pitch_deg) &&
        m.cover.gun < holdGunMin(cls)) {
        kinds.push_back(HoldYieldKind::k_gun_share);
    }
    return kinds;
}

double holdYieldValue(HoldYieldKind kind, HoldMeasure const& m) {
    switch (kind) {
        case HoldYieldKind::k_reach:
            return std::round(m.reach_margin_mm * 10.0) / 10.0;
        case HoldYieldKind::k_arm_clip:
            return static_cast<double>(m.holder_clip);
        case HoldYieldKind::k_gun_clip:
            return static_cast<double>(m.gun_clip);
        case HoldYieldKind::k_gun_share:
            return std::round(m.cover.gun * 1000.0) / 1000.0;
    }
    return 0.0;
}

bool holdUnyieldingFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    if (handHold(cls)) return holdHardFailure(cls, pitch_deg, m);
    if (!m.limits_ok || m.barrel_up > std::sin(89.0 * k_deg)) return true;
    if (holdCoverStrict(cls, pitch_deg) && m.cover.cover > holdCoverLimit(cls, pitch_deg)) {
        return true;
    }
    return m.aim_error_deg > k_hold_aim_error_max_deg;
}

double holdFailureDepth(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    double depth = static_cast<double>(m.clip) + std::max(0.0, -m.reach_margin_mm) +
                   (m.limits_ok ? 0.0 : 10.0) +
                   (10000.0 * std::max(0.0, m.barrel_up - std::sin(89.0 * k_deg)));
    if (holdCoverStrict(cls, pitch_deg)) {
        depth += 1000.0 * std::max(0.0, m.cover.cover - holdCoverLimit(cls, pitch_deg));
        if (holdGunBand(cls, pitch_deg))
            depth += 1000.0 * std::max(0.0, holdGunMin(cls) - m.cover.gun);
    }
    depth += std::max(0.0, m.aim_error_deg - k_hold_aim_error_max_deg);
    depth += holdSupportDeficitMm(cls, pitch_deg, m);
    depth += holdElbowDeficitMm(cls, pitch_deg, m);
    return depth;
}

bool holdResidual(HoldClass cls, double pitch_deg, HoldMeasure const& m) {
    if (holdCoverStrict(cls, pitch_deg)) return false;
    return m.cover.cover > k_hold_cover_max ||
           (holdGunBand(cls, pitch_deg) && m.cover.gun < holdGunMin(cls));
}

std::span<double const> holdCheckPitches() { return k_check_pitches; }

std::vector<weapon::WeaponType> holdRepresentatives(std::vector<weapon::WeaponType> const& guns) {
    std::vector<weapon::WeaponType> picked;
    auto const add = [&](weapon::WeaponType w) {
        if (std::find(picked.begin(), picked.end(), w) == picked.end()) picked.push_back(w);
    };
    auto const extent = [](weapon::WeaponType w, int axis) {
        FrameOffsetMm const h = w == weapon::WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                                   : weaponBoxHalfExtents(w);
        MilliMeterI32 const v = axis == 0 ? h.right : axis == 1 ? h.forward : h.up;
        return v.numerical_value_in(mm);
    };
    for (int axis = 0; axis < 3; ++axis) {
        for (bool const largest : {false, true}) {
            std::optional<weapon::WeaponType> best;
            for (weapon::WeaponType const w : guns) {
                if (!best.has_value() || (largest ? extent(w, axis) > extent(*best, axis)
                                                  : extent(w, axis) < extent(*best, axis))) {
                    best = w;
                }
            }
            if (best.has_value()) add(*best);
        }
    }
    std::sort(picked.begin(), picked.end());
    return picked;
}

std::vector<HoldSampleReport> holdReport(JointLimitTable const& table, suit::SuitType suit,
                                         HoldClass cls, HoldCurve const& curve) {
    std::vector<weapon::WeaponType> const guns = holdGunSet(suit, cls);
    std::size_t const n = guns.size() * k_check_pitches.size();
    return parallelMap<HoldSampleReport>(n, [&](std::size_t i) {
        weapon::WeaponType const w = guns[i / k_check_pitches.size()];
        double const pitch = k_check_pitches[i % k_check_pitches.size()];
        return HoldSampleReport{
            .weapon = w,
            .pitch_deg = pitch,
            .measure = measureHold(table, holdCase(suit, cls, w, pitch), curve, true)};
    });
}

HoldSearchResult searchHold(JointLimitTable const& table, suit::SuitType suit, HoldClass cls,
                            HoldCurve const& seed, SuitHoldCurves const& curves, double budget_s) {
    using Clock = std::chrono::steady_clock;
    Clock::time_point const start = Clock::now();
    std::vector<weapon::WeaponType> const guns = holdRepresentatives(holdGunSet(suit, cls));
    std::optional<HoldClass> const partner =
        cls == HoldClass::k_small    ? std::optional<HoldClass>{HoldClass::k_medium}
        : cls == HoldClass::k_medium ? std::optional<HoldClass>{HoldClass::k_small}
                                     : std::nullopt;
    bool const partner_held = partner.has_value() && !holdGunSet(suit, *partner).empty();
    HoldCurve curve = seed;
    double const share = budget_s / static_cast<double>(k_hold_key_count);
    for (std::size_t k = 0; k < k_hold_key_count; ++k) {
        Clock::time_point const key_start = Clock::now();
        double const low = k == 0 ? -90.0 : static_cast<double>(k_hold_key_pitches_deg[k - 1]);
        double const high =
            k + 1 == k_hold_key_count ? 90.0 : static_cast<double>(k_hold_key_pitches_deg[k + 1]);
        std::vector<double> pitches;
        for (double const p : k_check_pitches) {
            if (p > low && p < high) pitches.push_back(p);
        }
        std::vector<HoldCase> cases;
        for (weapon::WeaponType const w : guns) {
            for (double const p : pitches) cases.push_back(holdCase(suit, cls, w, p));
        }
        HoldKey const seed_key = seed[k];
        auto const evaluate = [&](HoldKey const& key) {
            HoldCurve trial = curve;
            trial[k] = key;
            std::vector<HoldMeasure> measures;
            for (HoldCase const& one : cases) measures.push_back(measureHold(table, one, trial));
            Score score;
            for (std::size_t i = 0; i < cases.size(); ++i) {
                double const pitch = cases[i].pitch_deg;
                score.wrist += holdWristExcessDeg(cls, pitch, measures[i]);
                HoldMeasure m = measures[i];
                m.wrist.reset();
                if (holdUnyieldingFailure(cls, pitch, m)) ++score.hard;
                score.yields += holdYieldKinds(cls, pitch, m).size();
                if (holdHardFailure(cls, pitch, m)) score.depth += holdFailureDepth(cls, pitch, m);
                if (holdResidual(cls, pitch, m)) {
                    score.residual +=
                        std::max(0.0, m.cover.cover - k_hold_cover_max) +
                        (holdGunBand(cls, pitch) ? std::max(0.0, holdGunMin(cls) - m.cover.gun)
                                                 : 0.0);
                }
                score.aim += m.aim_error_deg;
            }
            if (partner_held) {
                HoldKey const& other = curves[static_cast<std::size_t>(*partner)][k];
                double const dr = (key.grip.right - other.grip.right).numerical_value_in(mm);
                double const df = (key.grip.forward - other.grip.forward).numerical_value_in(mm);
                double const du = (key.grip.up - other.grip.up).numerical_value_in(mm);
                if (std::sqrt((dr * dr) + (df * df) + (du * du)) > k_hold_small_medium_spread_mm) {
                    ++score.hard;
                }
            }
            if (cls == HoldClass::k_side_arm && key.grip.right < k_hold_side_arm_grip_right_min) {
                score.hard += 1000;
            }
            auto const l1 = [](FrameOffsetMm a, FrameOffsetMm b) {
                return std::abs((a.right - b.right).numerical_value_in(mm)) +
                       std::abs((a.forward - b.forward).numerical_value_in(mm)) +
                       std::abs((a.up - b.up).numerical_value_in(mm));
            };
            score.distance = static_cast<double>(l1(key.grip, seed_key.grip) +
                                                 l1(key.elbow_hint, seed_key.elbow_hint));
            return score;
        };
        HoldKey best = curve[k];
        Score best_score = evaluate(best);
        Score const seed_score = best_score;
        auto const out_of_time = [&] {
            return std::chrono::duration<double>(Clock::now() - key_start).count() > share;
        };
        bool stopped = false;
        for (std::size_t level = 0; level < 7 && !stopped; ++level) {
            constexpr std::array<int, 7> k_mm_steps = {80, 40, 20, 10, 5, 2, 1};
            constexpr std::array<double, 7> k_deg_steps = {8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.25};
            for (bool improved = true; improved && !stopped;) {
                improved = false;
                std::optional<std::pair<Score, HoldKey>> step_best;
                for (int parameter = 0; parameter < 8 && !stopped; ++parameter) {
                    for (int const sign : {-1, 1}) {
                        if (out_of_time()) {
                            stopped = true;
                            break;
                        }
                        HoldKey move = best;
                        MilliMeterI32 const d = (sign * k_mm_steps[level]) * mm;
                        auto [yaw, pitch] = barrelAngles(move.barrel);
                        switch (parameter) {
                            case 0:
                                move.grip.right += d;
                                break;
                            case 1:
                                move.grip.forward += d;
                                break;
                            case 2:
                                move.grip.up += d;
                                break;
                            case 3:
                                yaw += sign * k_deg_steps[level];
                                break;
                            case 4:
                                pitch += sign * k_deg_steps[level];
                                break;
                            case 5:
                                move.elbow_hint.right += d;
                                break;
                            case 6:
                                move.elbow_hint.forward += d;
                                break;
                            default:
                                move.elbow_hint.up += d;
                                break;
                        }
                        if (parameter == 3 || parameter == 4) {
                            pitch = std::clamp(pitch, -89.0, 89.0);
                            move.barrel = barrelOf(yaw, pitch);
                            if (move.barrel == best.barrel) continue;
                        }
                        Score const s = evaluate(move);
                        if (s < best_score && (!step_best.has_value() || s < step_best->first)) {
                            step_best = {s, move};
                        }
                    }
                }
                if (step_best.has_value()) {
                    best = step_best->second;
                    best_score = step_best->first;
                    improved = true;
                }
            }
        }
        curve[k] = best;
        std::fprintf(stderr,
                     "[hold] %s class %d key %d: hard %zu -> %zu, residual %.4f -> %.4f, aim %.2f "
                     "-> %.2f deg (%.1f s)%s\n",
                     std::string(suit::name(suit)).c_str(), static_cast<int>(cls),
                     k_hold_key_pitches_deg[k], seed_score.hard, best_score.hard,
                     seed_score.residual, best_score.residual, seed_score.aim, best_score.aim,
                     std::chrono::duration<double>(Clock::now() - key_start).count(),
                     stopped ? " (budget)" : "");
    }
    std::size_t hard = 0;
    std::size_t yields = 0;
    for (HoldSampleReport const& r : holdReport(table, suit, cls, curve)) {
        if (holdUnyieldingFailure(cls, r.pitch_deg, r.measure)) ++hard;
        yields += holdYieldKinds(cls, r.pitch_deg, r.measure).size();
    }
    return HoldSearchResult{.curve = curve,
                            .hard_failures = hard,
                            .yields = yields,
                            .seconds = std::chrono::duration<double>(Clock::now() - start).count()};
}

}  // namespace unbound::tools
