/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/held_arm_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/female_bust.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr double k_deg = std::numbers::pi / 180.0;

/// \brief The lattice (mm) of the core overlap check.
constexpr double k_overlap_lattice_mm = 2.0;

/// \brief The largest spacing (mm) of the capsule samples of the arm-gun check.
constexpr double k_capsule_sample_mm = 5.0;

/// \brief How far out on the view ray the driven aim's target lies.
constexpr Length k_target_distance = 10'000.0 * mm;

/// \brief How far (degrees) inside a steady interval's ends the eased band is sampled.
constexpr double k_band_sample_deg = 2.5;

/// \brief How far beyond `k_hold_reach_fraction` of the reach a wrist target may lie before
///   `k_reach` counts it: the steadying wrist sits on that sphere by construction
///   (`leftSteadyPoint`), and rounding may put it just outside.
constexpr Length k_reach_tolerance = 1e-6 * mm;

constexpr std::array<char const*, 5> k_family_names = {"standing", "walking", "skiing", "airborne",
                                                       "crouch"};

/// \brief The aim of `state` along the view at yaw 0 and `pitch_deg`, the target 10 m out.
WeaponAim aimAt(PlayerState const& state, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    return weaponAim(state, eyePoint(state) + view * k_target_distance, view);
}

/// \brief The grounded, resting state of the driven set at `pitch_deg`.
PlayerState baseState(suit::SuitType suit, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.live.look.view_yaw = yawToQuantum(0.0);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    return state;
}

/// \brief Sets a horizontal velocity of `speed_mm_s` toward `direction_rad`, rounded to whole mm/s.
void setVelocity(PlayerState& state, double speed_mm_s, double direction_rad) {
    state.live.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::cos(direction_rad))) * mm / s,
        static_cast<std::int32_t>(std::lround(speed_mm_s * std::sin(direction_rad))) * mm / s,
        0 * mm / s};
}

/// \brief The driven sample of `state` at `pitch_deg`, its motion the target motion.
DrivenMotion driven(HeldMotionFamily family, PlayerState const& state, double pitch_deg,
                    std::string const& rest) {
    WeaponAim const aim = aimAt(state, pitch_deg);
    std::ostringstream label;
    label << k_family_names[toUnderlying(family)] << " pitch " << pitch_deg << rest;
    return DrivenMotion{.state = state,
                        .aim = aim,
                        .motion = bodyMotionTarget(state, aim),
                        .family = family,
                        .pitch_deg = pitch_deg,
                        .label = label.str()};
}

/// \brief Whether `c` is a hand-held class (`k_side_arm`, `k_small`, `k_medium`).
bool handHeld(Category c) {
    return c == Category::k_side_arm || c == Category::k_small || c == Category::k_medium;
}

/// \brief `held` with the laser shown (`laserShown`) or with both laser fields at their defaults.
PlayerState withLaser(PlayerState state, bool laser) {
    if (laser) {
        state.live.look.laser_on = true;
        state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    }
    return state;
}

/// \brief Appends the cases of `set` for `weapon` on `carrier` over `motions` (already holding the
///   gun), laser off then on.
void appendCases(std::vector<HeldArmCase>& cases, std::vector<DrivenMotion> const& motions,
                 Category carrier, weapon::WeaponType weapon) {
    for (bool const laser : {false, true}) {
        for (DrivenMotion const& d : motions) {
            DrivenMotion shown = d;
            shown.state = withLaser(d.state, laser);
            cases.push_back(
                HeldArmCase{.driven = shown, .carrier = carrier, .weapon = weapon, .laser = laser});
        }
    }
}

/// \brief The standing samples of `suit` holding `weapons` in `slot` at every arm-layout pitch.
std::vector<DrivenMotion> standingSet(suit::SuitType suit, SlotWeapons const& weapons,
                                      InventorySlot slot) {
    std::vector<DrivenMotion> set;
    for (I32 const pitch : k_arm_layout_pitches) {
        PlayerState state = baseState(suit, pitch);
        state.spawn.loadout.weapons = weapons;
        state.live.slots.current = static_cast<std::uint8_t>(slot);
        set.push_back(driven(HeldMotionFamily::k_standing, state, pitch, ""));
    }
    return set;
}

/// \brief The signed distance (mm) from `p` to the oriented box `box` (negative inside).
double boxSignedDistanceMm(WeaponBoxPose const& box, Vec3<double> const& half_mm,
                           Vec3<Length> const& p) {
    Vec3<Length> const local = p - box.center;
    std::array<double, 3> const q = {
        std::abs(dot(local, box.right).numerical_value_in(mm)) - half_mm.x,
        std::abs(dot(local, box.up).numerical_value_in(mm)) - half_mm.y,
        std::abs(dot(local, box.forward).numerical_value_in(mm)) - half_mm.z};
    double const ox = std::max(q[0], 0.0);
    double const oy = std::max(q[1], 0.0);
    double const oz = std::max(q[2], 0.0);
    return std::sqrt((ox * ox) + (oy * oy) + (oz * oz)) +
           std::min(std::max({q[0], q[1], q[2]}), 0.0);
}

/// \brief A gun part as the box the arm-gun check measures against: its pose and half extents
///   (mm), a cylinder's radial extents both the larger of its `x` and `y`.
struct GunBox {
    WeaponBoxPose pose;
    Vec3<double> half_mm;
};

/// \brief The boxes of every part of `parts`.
std::vector<GunBox> gunBoxes(WeaponPartPoses const& parts) {
    std::vector<GunBox> boxes;
    for (std::size_t i = 0; i < parts.count; ++i) {
        WeaponPartPose const& part = parts.parts[i];
        double const x = part.pose.half_extents.x.numerical_value_in(mm);
        double const y = part.pose.half_extents.y.numerical_value_in(mm);
        double const z = part.pose.half_extents.z.numerical_value_in(mm);
        if (checkedShape(part.shape) == WeaponPartShape::k_box) {
            boxes.push_back({part.pose, {x, y, z}});
        } else {
            double const radial = std::max(x, y);
            boxes.push_back({part.pose, {radial, radial, z}});
        }
    }
    return boxes;
}

/// \brief The deepest `radius - distance` (mm) of the ball at `centre` into any of `boxes`, or a
///   non-positive value when the ball does not enter one.
double ballDepthMm(std::vector<GunBox> const& boxes, Vec3<Length> const& centre, double radius_mm) {
    double depth = -1.0;
    for (GunBox const& box : boxes) {
        depth = std::max(depth, radius_mm - boxSignedDistanceMm(box.pose, box.half_mm, centre));
    }
    return depth;
}

/// \brief The deepest depth (mm) of `part` (a core capsule or sphere of an arm) into `boxes`.
double partDepthMm(BodyPartPose const& part, std::vector<GunBox> const& boxes) {
    if (part.shape != BodyPartShape::k_capsule) {
        return ballDepthMm(boxes, part.a, part.radius.numerical_value_in(mm));
    }
    double const length = magnitude(part.b - part.a).numerical_value_in(mm);
    int const steps = std::max(1, static_cast<int>(std::ceil(length / k_capsule_sample_mm)));
    double depth = -1.0;
    for (int i = 0; i <= steps; ++i) {
        double const t = static_cast<double>(i) / steps;
        double const r = part.radius.numerical_value_in(mm) +
                         ((part.end_radius - part.radius).numerical_value_in(mm) * t);
        depth = std::max(depth, ballDepthMm(boxes, part.a + (part.b - part.a) * t, r));
    }
    return depth;
}

/// \brief Whether `kind` is a trunk part of the greenlight.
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

/// \brief Whether `kind` is one of an arm's checked parts (upper arm, elbow, forearm, hand).
bool armPartKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_hand;
}

/// \brief Whether `kind` is a leg part.
bool legKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_hip_joint || kind == BodyPartKind::k_thigh ||
           kind == BodyPartKind::k_knee_joint || kind == BodyPartKind::k_shin ||
           kind == BodyPartKind::k_ankle_joint || kind == BodyPartKind::k_foot;
}

/// \brief Whether the part `(kind, side)` is a `k_limb` partner of the arm on `arm`.
bool limbPartner(BodyPartKind kind, BodySide side, BodySide arm) {
    if (legKind(kind)) return true;
    if (kind == BodyPartKind::k_shoulder_joint) return true;
    return side != arm && armPartKind(kind);
}

/// \brief The depth (mm) of the sphere at world point `w` of radius `r` inside the breasts `form`,
///   with `w` mapped into the body frame by the chest bone `chest` and its rest joint `joint`.
double bustPointDepthMm(EggForm const& form, BoneFrame const& chest, FrameOffsetMm const& joint,
                        Vec3<Length> const& w, double r) {
    Vec3<Length> const d = w - chest.origin;
    double const right = dot(d, chest.right).numerical_value_in(mm) +
                         static_cast<double>(joint.right.numerical_value_in(mm));
    double const forward = dot(d, chest.forward).numerical_value_in(mm) +
                           static_cast<double>(joint.forward.numerical_value_in(mm));
    double const up = dot(d, chest.up).numerical_value_in(mm) +
                      static_cast<double>(joint.up.numerical_value_in(mm));
    return r - eggFormOutsideMm(form, right, forward, up);
}

/// \brief The largest depth of a tapered segment from `a` (radius `ra`) to `b` (radius `rb`)
///   inside the breasts `form`, sampled every 5 mm or closer, mapped by `chest` and `joint` as
///   `bustPointDepthMm`.
double segmentBustDepthMm(EggForm const& form, BoneFrame const& chest, FrameOffsetMm const& joint,
                          Vec3<Length> const& a, Vec3<Length> const& b, double ra, double rb) {
    double const length = magnitude(b - a).numerical_value_in(mm);
    int const steps = static_cast<int>(std::ceil(length / 5.0));
    double worst = -std::numeric_limits<double>::infinity();
    for (int i = 0; i <= steps; ++i) {
        double const t = steps == 0 ? 0.0 : static_cast<double>(i) / steps;
        worst = std::max(
            worst, bustPointDepthMm(form, chest, joint, a + (b - a) * t, ra + ((rb - ra) * t)));
    }
    return worst;
}

/// \brief One arm's violation of one case.
struct ArmFinding {
    BodySide arm;
    HeldArmViolationKind kind;
    double depth_mm;
};

/// \brief What one case gives.
struct CaseFinding {
    std::vector<ArmFinding> violations;
    bool greenlit = false;
};

/// \brief The candidate hold curves and steady intervals.
struct Mounts {
    SuitHoldCurves const& curves;
    std::span<SteadyPitchEntry const> steady;
};

/// \brief The interval of `weapon` on `suit` in `steady`, or `k_no_steady_pitch`.
SteadyPitchInterval intervalIn(std::span<SteadyPitchEntry const> steady, suit::SuitType suit,
                               weapon::WeaponType weapon) {
    for (SteadyPitchEntry const& entry : steady) {
        if (entry.suit == suit && entry.weapon == weapon) return entry.interval;
    }
    return k_no_steady_pitch;
}

/// \brief The findings of the posed `arms` of `state` (the reach only with `targets`).
CaseFinding poseFinding(JointLimitTable const& table, PlayerState const& state,
                        WeaponAim const& aim, BodyMotion const& motion, WeaponBoxPose const& held,
                        weapon::WeaponType weapon, Category carrier, HumanArmPoses const& arms,
                        detail::HoldTargets const* targets) {
    suit::SuitType const suit = state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    SkeletonPose const pose = detail::skeletonWithArms(state, aim, arms, motion);
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    Length const to_palm = detail::wristToPalm(suit);
    CaseFinding finding;
    std::optional<JointLimitCheck> limits;
    std::optional<JointLimitCheck> anatomy;
    std::optional<std::vector<PartOverlap>> overlaps;
    std::optional<BodyPartPoses> parts;
    std::optional<std::vector<GunBox>> gun;
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        bool const left = side == BodySide::k_left;
        HumanArmPose const& arm = left ? arms.left : arms.right;
        Vec3<Length> const ready_wrist =
            torso.bones[toUnderlying(left ? Bone::k_left_hand : Bone::k_right_hand)].origin;
        bool const at_ready = arm.hold == HandHold::k_ready && arm.wrist.x == ready_wrist.x &&
                              arm.wrist.y == ready_wrist.y && arm.wrist.z == ready_wrist.z;
        bool const right_grip = !left && targets != nullptr && handHeld(carrier);
        if (right_grip) {
            detail::HandTarget const grip =
                detail::gripTarget(targets->grip_box, weapon, suit, BodySide::k_right);
            Length const margin = (reach * k_hold_reach_fraction) -
                                  magnitude(grip.palm - grip.forward * to_palm - arm.shoulder);
            if (margin < -k_reach_tolerance) {
                finding.violations.push_back(
                    {side, HeldArmViolationKind::k_reach, -margin.numerical_value_in(mm)});
            }
        }
        if (at_ready) continue;
        if (!limits.has_value()) {
            limits = withinJointLimits(table, pose);
            overlaps = bodySelfOverlaps(state, pose, BodyLayer::k_core, k_overlap_lattice_mm);
            parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
            gun = gunBoxes(weaponPartPoses(held, weapon, 0.0, 0.0, 0.0, carrier));
        }
        if (targets != nullptr && !right_grip &&
            (arm.hold == HandHold::k_grip || arm.hold == HandHold::k_steady ||
             arm.hold == HandHold::k_support)) {
            Vec3<Length> const palm = left ? targets->left.palm : targets->right.palm;
            Length const distance = magnitude(palm - arm.hand_forward * to_palm - arm.shoulder);
            Length const limit = (reach * k_hold_reach_fraction) + k_reach_tolerance;
            if (distance > limit) {
                finding.violations.push_back({side, HeldArmViolationKind::k_reach,
                                              (distance - limit).numerical_value_in(mm)});
            }
        }
        std::size_t const limb = toUnderlying(left ? Limb::k_left_arm : Limb::k_right_arm);
        bool trunk_clash = false;
        double limb_depth = -1.0;
        for (PartOverlap const& o : *overlaps) {
            BodyPartPose const& first = parts->parts[o.first];
            BodyPartPose const& second = parts->parts[o.second];
            for (auto const& [mine, other] :
                 {std::pair{&first, &second}, std::pair{&second, &first}}) {
                if (mine->side != side || !armPartKind(mine->kind)) continue;
                if (trunkKind(other->kind)) trunk_clash = true;
                if (limbPartner(other->kind, other->side, side)) {
                    limb_depth = std::max(limb_depth, o.depth_mm);
                }
            }
        }
        if (!limits->limb_ok[limb]) {
            if (!anatomy.has_value()) anatomy = withinAnatomy(table, pose);
            if (anatomy->limb_ok[limb] && !trunk_clash) {
                finding.greenlit = true;
            } else {
                finding.violations.push_back({side, HeldArmViolationKind::k_limits, 0.0});
            }
        }
        if (limb_depth >= 0.0) {
            finding.violations.push_back({side, HeldArmViolationKind::k_limb, limb_depth});
        }
        double gun_depth = -1.0;
        for (std::size_t i = 0; i < parts->count; ++i) {
            BodyPartPose const& part = parts->parts[i];
            if (part.side != side) continue;
            if (part.kind != BodyPartKind::k_upper_arm &&
                part.kind != BodyPartKind::k_elbow_joint && part.kind != BodyPartKind::k_forearm) {
                continue;
            }
            gun_depth = std::max(gun_depth, partDepthMm(part, *gun));
        }
        if (gun_depth > 0.0) {
            finding.violations.push_back({side, HeldArmViolationKind::k_arm_gun, gun_depth});
        }
        if (left && targets != nullptr) {
            double const bust_depth = heldArmBustDepthMm(suit, arm, pose);
            if (bust_depth > k_held_bust_overlap_mm) {
                finding.violations.push_back({side, HeldArmViolationKind::k_bust, bust_depth});
            }
        }
    }
    return finding;
}

/// \brief Evaluates one case.
CaseFinding evaluate(JointLimitTable const& table, HeldArmCase const& c, Mounts const& mounts) {
    PlayerState const& state = c.driven.state;
    WeaponAim const& aim = c.driven.aim;
    BodyMotion const& motion = c.driven.motion;
    suit::SuitType const suit = state.spawn.suit_type;
    detail::HoldFrame const frame = detail::holdFrame(state, aim.frame);
    HoldSample const sample = holdAt(mounts.curves[static_cast<std::size_t>(*holdClass(c.carrier))],
                                     detail::aimElevationDeg(aim.frame));
    WeaponBoxPose const held =
        detail::heldGunBox(detail::heldGunAt(frame, sample, c.weapon, c.carrier), c.weapon);
    Vec3<Length> const pole = detail::holdFramePoint(frame, sample.elbow_hint_mm);
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    SteadyPitchInterval const interval = intervalIn(mounts.steady, suit, c.weapon);
    detail::HoldTargets const targets =
        detail::settledHoldTargets(state, aim, held, torso, interval, pole);
    HumanArmPoses const arms = settledHoldArms(state, aim, held, interval, pole, motion);
    return poseFinding(table, state, aim, motion, held, c.weapon, c.carrier, arms, &targets);
}

/// \brief The sort key of a case.
auto caseKey(HeldArmCase const& c) {
    return std::tie(c.carrier, c.weapon, c.driven.family, c.driven.pitch_deg, c.driven.label,
                    c.laser);
}

}  // namespace

std::vector<DrivenMotion> drivenMotionSet(suit::SuitType suit, SlotWeapons const& weapons,
                                          InventorySlot slot) {
    auto const make = [&](double pitch_deg) {
        PlayerState state = baseState(suit, pitch_deg);
        state.spawn.loadout.weapons = weapons;
        state.live.slots.current = static_cast<std::uint8_t>(slot);
        return state;
    };
    std::vector<DrivenMotion> set;
    for (double const pitch : {-89.0, -60.0, -45.0, -30.0, 0.0, 30.0, 45.0, 60.0, 89.0}) {
        set.push_back(driven(HeldMotionFamily::k_standing, make(pitch), pitch, ""));
    }
    for (double const speed_mm_s : {k_walk_min_speed.numerical_value_in(mm / s) + 2.0, 3000.0,
                                    k_run_top_speed.numerical_value_in(mm / s)}) {
        for (int dir = 0; dir < 8; ++dir) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState state = make(pitch);
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                for (int phase = 0; phase < 16; ++phase) {
                    std::ostringstream rest;
                    rest << " speed " << speed_mm_s << " mm/s dir " << dir * 45 << " phase "
                         << phase << "/16";
                    DrivenMotion d = driven(HeldMotionFamily::k_walking, state, pitch, rest.str());
                    WeaponAim const aim = d.aim;
                    d.motion = bodyMotionTarget(state, aim, {}, phase / 16.0);
                    set.push_back(d);
                }
            }
        }
    }
    double const tilt = 30.0 * k_deg;
    std::array<Vec3<double>, 3> const normals = {
        Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, std::sin(tilt), std::cos(tilt)},
        Vec3<double>{0.0, -std::sin(tilt), std::cos(tilt)}};
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        for (bool const locked : {false, true}) {
            for (std::size_t n = 0; n < normals.size(); ++n) {
                for (bool const lifted : {false, true}) {
                    PlayerState state = make(pitch);
                    state.live.body.skiing = true;
                    state.live.body.ski_locked = locked;
                    state.live.body.ski_normal = normals[n];
                    std::ostringstream rest;
                    rest << (locked ? " locked" : "") << " normal " << n
                         << (lifted ? " foot lift max" : "");
                    DrivenMotion d = driven(HeldMotionFamily::k_skiing, state, pitch, rest.str());
                    if (lifted) d.motion.foot_lift = maxSkiFootLift(suit);
                    set.push_back(d);
                }
            }
        }
    }
    for (double const speed_mm_s : {0.0, 10'000.0, 20'000.0, 40'000.0}) {
        for (int dir = 0; dir < 8; ++dir) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState state = make(pitch);
                state.live.body.grounded = false;
                setVelocity(state, speed_mm_s, dir * std::numbers::pi / 4.0);
                std::ostringstream rest;
                rest << " speed " << speed_mm_s << " mm/s dir " << dir * 45;
                set.push_back(driven(HeldMotionFamily::k_airborne, state, pitch, rest.str()));
            }
        }
    }
    Length const cap =
        MilliMeterF64{suit::describe(suit).height} * (k_crouch_drop_cap_percent / 100.0);
    for (double const pitch : {-45.0, 0.0, 45.0}) {
        PlayerState state = make(pitch);
        state.live.body.skiing = true;
        DrivenMotion d = driven(HeldMotionFamily::k_crouch, state, pitch, " drop at the cap");
        d.motion.drop = cap;
        set.push_back(d);
    }
    return set;
}

weapon::WeaponType largestWeaponOf(Category category) {
    weapon::WeaponType best = weapon::WeaponType::k_none;
    double best_volume = -1.0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) != category) continue;
        FrameOffsetMm const h = weaponBoxHalfExtents(type);
        double const volume = static_cast<double>(h.right.numerical_value_in(mm)) *
                              static_cast<double>(h.forward.numerical_value_in(mm)) *
                              static_cast<double>(h.up.numerical_value_in(mm));
        if (volume > best_volume) {
            best_volume = volume;
            best = type;
        }
    }
    return best;
}

int carrierCount(suit::SuitType suit, Category carrier) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (carrier) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            break;
    }
    return 0;
}

std::vector<CarriedGun> largestCarriedGuns(suit::SuitType suit) {
    std::vector<CarriedGun> guns;
    for (Category const c :
         {Category::k_side_arm, Category::k_small, Category::k_medium, Category::k_large}) {
        if (carrierCount(suit, c) == 0) continue;
        weapon::WeaponType const w = largestWeaponOf(c);
        if (w != weapon::WeaponType::k_none) guns.push_back({.weapon = w, .carrier = c});
    }
    if (carrierCount(suit, Category::k_side_arm) > 0) {
        guns.push_back({.weapon = weapon::WeaponType::k_pistol, .carrier = Category::k_side_arm});
    }
    return guns;
}

std::pair<SlotWeapons, InventorySlot> placedOn(suit::SuitType suit, weapon::WeaponType weapon,
                                               Category carrier) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[toUnderlying(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    std::size_t taken = 0;
    for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
        if (toUnderlying(c) < toUnderlying(weapon::category(weapon))) continue;
        if (toUnderlying(c) >= toUnderlying(carrier)) break;
        taken += static_cast<std::size_t>(carrierCount(suit, c));
    }
    std::size_t const first = toUnderlying(InventorySlot::k_weapon_1);
    for (std::size_t i = 0; i <= taken; ++i) weapons[first + i] = weapon;
    return {weapons, static_cast<InventorySlot>(first + taken)};
}

std::vector<HeldArmCase> heldCases(suit::SuitType suit, HeldCaseSet set,
                                   std::span<SteadyPitchEntry const> steady) {
    std::vector<HeldArmCase> cases;
    for (Category const carrier : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
        if (carrierCount(suit, carrier) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(w);
            if (!handHeld(own) || !carrierTakes(carrier, own)) continue;
            auto const [weapons, slot] = placedOn(suit, w, carrier);
            appendCases(cases, standingSet(suit, weapons, slot), carrier, w);
        }
    }
    if (set == HeldCaseSet::k_search) return cases;
    for (Category const carrier : {Category::k_small, Category::k_medium}) {
        if (carrierCount(suit, carrier) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(w);
            if (!handHeld(own) || !carrierTakes(carrier, own)) continue;
            SteadyPitchInterval const interval = intervalIn(steady, suit, w);
            if (interval.min_deg > interval.max_deg) continue;
            auto const [weapons, slot] = placedOn(suit, w, carrier);
            std::vector<DrivenMotion> band;
            for (double const pitch :
                 {interval.min_deg + k_band_sample_deg, interval.max_deg - k_band_sample_deg}) {
                if (pitch < -89.0 || pitch > 89.0) continue;
                PlayerState state = baseState(suit, pitch);
                state.spawn.loadout.weapons = weapons;
                state.live.slots.current = static_cast<std::uint8_t>(slot);
                band.push_back(driven(HeldMotionFamily::k_standing, state, pitch, ""));
            }
            appendCases(cases, band, carrier, w);
        }
    }
    for (auto const& [w, carrier] : largestCarriedGuns(suit)) {
        if (carrier == Category::k_large) continue;
        auto const [weapons, slot] = placedOn(suit, w, carrier);
        std::vector<DrivenMotion> moving;
        for (DrivenMotion const& d : drivenMotionSet(suit, weapons, slot)) {
            if (d.family != HeldMotionFamily::k_standing) moving.push_back(d);
        }
        appendCases(cases, moving, carrier, w);
    }
    return cases;
}

std::vector<HeldArmPoseFinding> heldArmPoseViolations(
    JointLimitTable const& table, PlayerState const& state, WeaponAim const& aim,
    BodyMotion const& motion, HumanArmPoses const& arms, WeaponBoxPose const& held,
    weapon::WeaponType weapon, Category carrier) {
    CaseFinding const finding =
        poseFinding(table, state, aim, motion, held, weapon, carrier, arms, nullptr);
    std::vector<HeldArmPoseFinding> out;
    for (ArmFinding const& f : finding.violations) {
        out.push_back({.arm = f.arm, .kind = f.kind, .depth_mm = f.depth_mm});
    }
    return out;
}

bool heldArmRecordedDeviation(suit::SuitType suit, weapon::WeaponType weapon,
                              weapon::WeaponCategoryType carrier, DrivenMotion const& driven) {
    return suit == suit::SuitType::k_medium && carrier == weapon::WeaponCategoryType::k_side_arm &&
           (weapon == weapon::WeaponType::k_pistol || weapon == weapon::WeaponType::k_impaler_xs) &&
           driven.family == HeldMotionFamily::k_airborne && driven.pitch_deg == -45.0 &&
           (driven.label == "airborne pitch -45 speed 40000 mm/s dir 135" ||
            driven.label == "airborne pitch -45 speed 40000 mm/s dir 225");
}

HeldArmReport heldArmReport(JointLimitTable const& table, suit::SuitType suit, HeldCaseSet set) {
    return heldArmReportFor(table, suit, set, k_hold_curves[static_cast<std::size_t>(suit)]);
}

HeldArmReport heldArmReportFor(JointLimitTable const& table, suit::SuitType suit, HeldCaseSet set,
                               SuitHoldCurves const& curves,
                               std::span<SteadyPitchEntry const> steady) {
    std::vector<HeldArmCase> const cases = heldCases(suit, set, steady);
    Mounts const mounts{.curves = curves, .steady = steady};
    std::vector<CaseFinding> findings(cases.size());
    std::size_t const workers =
        std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, cases.size() + 1);
    {
        std::vector<std::jthread> threads;
        for (std::size_t w = 0; w < workers; ++w) {
            threads.emplace_back([&, w] {
                for (std::size_t i = w; i < cases.size(); i += workers) {
                    findings[i] = evaluate(table, cases[i], mounts);
                }
            });
        }
    }
    HeldArmReport report;
    for (std::size_t i = 0; i < cases.size(); ++i) {
        if (findings[i].greenlit) report.greenlit.push_back(cases[i]);
        for (ArmFinding const& f : findings[i].violations) {
            report.violations.push_back(HeldArmViolation{
                .where = cases[i], .arm = f.arm, .kind = f.kind, .depth_mm = f.depth_mm});
        }
    }
    std::stable_sort(
        report.greenlit.begin(), report.greenlit.end(),
        [](HeldArmCase const& a, HeldArmCase const& b) { return caseKey(a) < caseKey(b); });
    std::stable_sort(report.violations.begin(), report.violations.end(),
                     [](HeldArmViolation const& a, HeldArmViolation const& b) {
                         return std::tuple_cat(caseKey(a.where), std::tie(a.arm, a.kind)) <
                                std::tuple_cat(caseKey(b.where), std::tie(b.arm, b.kind));
                     });
    return report;
}

double heldArmBustDepthMm(suit::SuitType suit, HumanArmPose const& arm, SkeletonPose const& pose) {
    BodyProportions const& p = genderProportions(suit, Gender::k_female);
    BoneFrame const& chest = pose.bones[toUnderlying(Bone::k_chest)];
    FrameOffsetMm const& joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_chest)];
    EggForm const form = bustForm(suit);
    auto const r = [](MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); };
    double worst = segmentBustDepthMm(form, chest, joint, arm.shoulder, arm.elbow,
                                      r(p.upper_arm_radius.start), r(p.upper_arm_radius.end));
    worst =
        std::max(worst, bustPointDepthMm(form, chest, joint, arm.elbow, r(p.elbow_joint_radius)));
    return std::max(worst, segmentBustDepthMm(form, chest, joint, arm.elbow, arm.wrist,
                                              r(p.forearm_radius.start), r(p.forearm_radius.end)));
}

}  // namespace unbound
