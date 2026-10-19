#include "src/unbound/animation/sidearm_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <numbers>
#include <optional>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {
namespace {

using Category = weapon::WeaponCategoryType;
using Kind = SidearmViolationKind;

constexpr double k_deg = std::numbers::pi / 180.0;

/// \brief How far out on the view ray the aim target lies.
constexpr Length k_target_distance = 10'000.0 * mm;

/// \brief The largest spacing (mm) of a gun part's surface samples.
constexpr double k_gun_sample_mm = 5.0;

/// \brief The largest spacing (mm) of the strap's centre-line samples.
constexpr double k_strap_sample_mm = 2.0;

/// \brief The radius (mm) around the hinge within which gun samples are exempt from `k_gun_arm`.
constexpr double k_hinge_exempt_mm = 10.0;

/// \brief How many switch samples a case takes: `t = k/40`.
constexpr int k_case_steps = 40;

/// \brief How many steps an evenness phase takes.
constexpr int k_even_steps = 100;

/// \brief The floors of R5 (mm for points, degrees for directions).
constexpr double k_point_floor_mm = 1.0;
constexpr double k_direction_floor_deg = 0.5;

/// \brief The detour allowance of `k_long` (mm).
constexpr double k_long_allowance_mm = 200.0;

/// \brief The handover thresholds.
constexpr double k_handover_mm = 5.0;
constexpr double k_handover_deg = 5.0;

/// \brief The view rule's cap (degrees off the aim axis) and its pitch band.
constexpr double k_view_cap_deg = 30.0;
constexpr double k_view_pitch_max_deg = 45.0;

/// \brief How much deeper (mm) than at seat 1 a gun part may sit in the hand while it seats.
constexpr double k_seat_depth_tolerance_mm = 1e-6;

/// \brief The tube samples per curve.
constexpr int k_tube_samples = 33;

/// \brief The reach tolerance of `k_reach`.
constexpr double k_reach_tolerance_mm = 1e-6;

/// \brief The loadout of the model for `suit` with the side arm `sidearm`.
struct ModelLoadout {
    SlotWeapons weapons{};
    bool medium = false;
};

ModelLoadout modelLoadout(suit::SuitType suit, weapon::WeaponType sidearm) {
    ModelLoadout loadout;
    loadout.weapons = placedOn(suit, sidearm, Category::k_side_arm).first;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        largestWeaponOf(Category::k_small);
    loadout.medium = suit::describe(suit).capacity.medium > 0;
    if (loadout.medium) {
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
            largestWeaponOf(Category::k_medium);
    }
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    return loadout;
}

/// \brief The time every sample is taken at.
constexpr TickPoint k_now = TickPoint{} + 10'000'000'000 * ns;

/// \brief One sample: the state, its presentation and aim, the case, the progress and the harness
///   angle.
struct Sample {
    PlayerState state;
    AgentPresentation presentation;
    WeaponAim aim;
    double progress = 0.0;
    SidearmHarnessState harness{};
    bool arm_checks = false;
    bool view_check = false;
};

/// \brief One case: its kind, its partner, the slot drawn (current) and the slot left (previous),
///   whether it switches and on which duration.
struct CaseSpec {
    SidearmCaseKind kind;
    weapon::WeaponType partner;
    InventorySlot current;
    InventorySlot previous;
    bool switching;
};

PlayerState baseState(suit::SuitType suit, SlotWeapons const& weapons, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = weapons;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.live.look.view_yaw = yawToQuantum(0.0);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    state.live.arm.item = ArmItem::k_weapon;
    return state;
}

/// \brief The sample of `spec` at progress `t` (a switch) for the side arm `w` and harness rest
///   `rest`.
Sample sampleOf(suit::SuitType suit, SlotWeapons const& weapons, double pitch_deg,
                CaseSpec const& spec, double t, double rest) {
    Sample sample;
    sample.state = baseState(suit, weapons, pitch_deg);
    sample.state.live.slots.current = static_cast<std::uint8_t>(spec.current);
    sample.presentation.previous_slot = static_cast<std::uint8_t>(spec.previous);
    sample.progress = t;
    if (spec.switching) {
        NanosecondI64 const duration = spec.kind == SidearmCaseKind::k_put_away
                                           ? suit::describe(suit).slot_switch_duration
                                           : slotSwitchDuration(suit, weapons, spec.current);
        sample.state.live.slots.switched_at =
            k_now - std::llround(static_cast<double>(toNanos(duration)) * t) * ns;
    }
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    sample.aim = weaponAim(sample.state, eyePoint(sample.state) + view * k_target_distance, view);
    switch (spec.kind) {
        case SidearmCaseKind::k_rest:
            sample.harness = SidearmHarnessState{.swing = 1.0, .seat = 0.0};
            sample.view_check = std::abs(pitch_deg) <= k_view_pitch_max_deg;
            break;
        case SidearmCaseKind::k_draw:
            sample.harness = sidearmDrawHarness(t);
            sample.arm_checks = true;
            break;
        case SidearmCaseKind::k_put_away:
            sample.harness = sidearmPutAwayHarness(t);
            sample.arm_checks = true;
            break;
    }
    return sample;
}

/// \brief An oriented box with plain half extents (mm).
struct Box {
    WeaponBoxPose pose;
    Vec3<double> half_mm;
};

Box boxOf(WeaponBoxPose const& pose) {
    return Box{
        pose,
        {pose.half_extents.x.numerical_value_in(mm), pose.half_extents.y.numerical_value_in(mm),
         pose.half_extents.z.numerical_value_in(mm)}};
}

/// \brief How deep (mm) `p` lies inside `box`: the least distance to a face, positive inside.
double insideDepthMm(Box const& box, Vec3<Length> const& p) {
    Vec3<Length> const d = p - box.pose.center;
    double const x = std::abs(dot(d, box.pose.right).numerical_value_in(mm));
    double const y = std::abs(dot(d, box.pose.up).numerical_value_in(mm));
    double const z = std::abs(dot(d, box.pose.forward).numerical_value_in(mm));
    return std::min({box.half_mm.x - x, box.half_mm.y - y, box.half_mm.z - z});
}

/// \brief The surface samples of `box`, at most `spacing` mm apart on every face.
void appendSurfaceSamples(Box const& box, double spacing, std::vector<Vec3<Length>>& out) {
    std::array<int, 3> n{};
    std::array<double, 3> const h{box.half_mm.x, box.half_mm.y, box.half_mm.z};
    for (std::size_t a = 0; a < 3; ++a) {
        n[a] = std::max(1, static_cast<int>(std::ceil((2.0 * h[a]) / spacing)));
    }
    auto const at = [&](double u, double v, double w) {
        return box.pose.center + box.pose.right * (u * mm) + box.pose.up * (v * mm) +
               box.pose.forward * (w * mm);
    };
    auto const coordinate = [&](std::size_t a, int i) {
        return -h[a] + (2.0 * h[a] * static_cast<double>(i) / static_cast<double>(n[a]));
    };
    for (int i = 0; i <= n[0]; ++i) {
        for (int j = 0; j <= n[1]; ++j) {
            for (int k = 0; k <= n[2]; ++k) {
                bool const on_face =
                    i == 0 || i == n[0] || j == 0 || j == n[1] || k == 0 || k == n[2];
                if (!on_face) continue;
                out.push_back(at(coordinate(0, i), coordinate(1, j), coordinate(2, k)));
            }
        }
    }
}

/// \brief The boxes of the gun's parts, the trigger box included.
std::vector<Box> gunPartBoxes(WeaponBoxPose const& gun, weapon::WeaponType w) {
    WeaponPartPoses const parts = weaponPartPoses(gun, w, 0.0, 0.0, 0.0, Category::k_side_arm);
    std::vector<Box> boxes;
    for (std::size_t i = 0; i < parts.count; ++i) {
        WeaponPartPose const& part = parts.parts[i];
        Box box = boxOf(part.pose);
        if (part.shape != WeaponPartShape::k_box) {
            double const radial = std::max(box.half_mm.x, box.half_mm.y);
            box.half_mm.x = radial;
            box.half_mm.y = radial;
        }
        boxes.push_back(box);
    }
    return boxes;
}

bool trunkOrLeg(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_shin:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return true;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_hand:
            return false;
    }
    return false;
}

bool armCheckedPart(BodyPartPose const& part) {
    bool const left_arm =
        part.side == BodySide::k_left &&
        (part.kind == BodyPartKind::k_shoulder_joint || part.kind == BodyPartKind::k_upper_arm ||
         part.kind == BodyPartKind::k_elbow_joint || part.kind == BodyPartKind::k_forearm ||
         part.kind == BodyPartKind::k_hand);
    bool const right_arm =
        part.side == BodySide::k_right &&
        (part.kind == BodyPartKind::k_upper_arm || part.kind == BodyPartKind::k_elbow_joint ||
         part.kind == BodyPartKind::k_forearm);
    return left_arm || right_arm;
}

/// \brief A sphere bounding a set of points or a part (mm).
struct Bound {
    Vec3<Length> center;
    double radius_mm;
};

/// \brief The sphere about `center` through the farthest of `points`.
Bound boundOf(Vec3<Length> const& center, std::vector<Vec3<Length>> const& points) {
    double radius = 0.0;
    for (Vec3<Length> const& p : points) {
        radius = std::max(radius, magnitude(p - center).numerical_value_in(mm));
    }
    return Bound{center, radius};
}

/// \brief A sphere bounding the solid of `part`.
Bound partBound(BodyPartPose const& part) {
    double const radius = std::max(part.radius, part.end_radius).numerical_value_in(mm);
    switch (part.shape) {
        case BodyPartShape::k_capsule:
            return Bound{part.a + (part.b - part.a) * 0.5,
                         (magnitude(part.b - part.a).numerical_value_in(mm) * 0.5) + radius};
        case BodyPartShape::k_sphere:
            return Bound{part.a, radius};
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box:
            return Bound{part.box.center, magnitude(part.box.half_extents).numerical_value_in(mm) +
                                              part.rounding.numerical_value_in(mm)};
    }
    return Bound{part.a, radius};
}

/// \brief Whether `a` and `b`, grown by `margin_mm`, may meet.
bool mayMeet(Bound const& a, Bound const& b, double margin_mm) {
    return magnitude(a.center - b.center).numerical_value_in(mm) <=
           a.radius_mm + b.radius_mm + margin_mm;
}

/// \brief The worst depth and its progress per kind of one (case, partner, pitch).
using Worst = std::map<Kind, std::pair<double, double>>;

void record(Worst& worst, Kind kind, double depth, double progress) {
    auto const it = worst.find(kind);
    if (it == worst.end() || depth > it->second.first) worst[kind] = {depth, progress};
}

/// \brief The angle (degrees) between unit `a` and `b`.
double angleDeg(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(a, b), -1.0, 1.0)) / k_deg;
}

/// \brief The clearance and arm checks of one sample.
void checkSample(JointLimitTable const& table, SidearmRestRule const& rule, weapon::WeaponType w,
                 InventorySlot sidearm_slot, Sample const& sample, Worst& worst) {
    PlayerState const& state = sample.state;
    suit::SuitType const suit = state.spawn.suit_type;
    HumanArmPoses const arms = humanArmPoses(state, sample.aim, k_now, {}, sample.presentation);
    SidearmHarnessPose const pose = sidearmHarnessPose(suit, w, arms.right, sample.harness,
                                                       sidearmLink(suit, w, arms.right, rule));
    std::vector<Box> const parts = gunPartBoxes(pose.gun, w);
    std::vector<Vec3<Length>> gun_samples;
    for (Box const& box : parts) appendSurfaceSamples(box, k_gun_sample_mm, gun_samples);
    std::vector<Vec3<Length>> strap_samples;
    {
        Length const length = pose.strap.half_extents.z * 2.0;
        int const n = std::max(
            1, static_cast<int>(std::ceil(length.numerical_value_in(mm) / k_strap_sample_mm)));
        Vec3<Length> const start =
            pose.strap.center - pose.strap.forward * pose.strap.half_extents.z;
        for (int i = 0; i <= n; ++i) {
            strap_samples.push_back(start +
                                    pose.strap.forward * (length * (static_cast<double>(i) / n)));
        }
    }
    double const progress = sample.progress;

    SkeletonPose const skeleton = detail::skeletonWithArms(state, sample.aim, arms);
    BodyPartPoses const body = bodyPartPosesOn(state, skeleton, BodyLayer::k_core);
    Bound const gun_bound = boundOf(pose.gun.center, gun_samples);
    Bound const strap_bound = boundOf(pose.strap.center, strap_samples);
    double const half_thickness =
        static_cast<double>(k_sidearm_strap_section.thickness.numerical_value_in(mm)) * 0.5;
    for (std::size_t i = 0; i < body.count; ++i) {
        BodyPartPose const& part = body.parts[i];
        Bound const bound = partBound(part);
        bool const trunk = trunkOrLeg(part.kind);
        bool const arm = armCheckedPart(part);
        if ((trunk || arm) && mayMeet(gun_bound, bound, 1.0)) {
            double depth = 0.0;
            for (Vec3<Length> const& p : gun_samples) {
                if (arm && magnitude(p - pose.hinge).numerical_value_in(mm) <= k_hinge_exempt_mm) {
                    continue;
                }
                double const outside = posedBodyPartOutsideMm(state, BodyLayer::k_core, part, p);
                depth = std::max(depth, -outside);
            }
            if (depth > 0.0)
                record(worst, trunk ? Kind::k_gun_body : Kind::k_gun_arm, depth, progress);
        }
        bool const strap_exempt =
            part.side == BodySide::k_right &&
            (part.kind == BodyPartKind::k_hand || part.kind == BodyPartKind::k_forearm);
        if (!strap_exempt && mayMeet(strap_bound, bound, half_thickness + 1.0)) {
            double depth = 0.0;
            for (Vec3<Length> const& p : strap_samples) {
                double const outside = posedBodyPartOutsideMm(state, BodyLayer::k_core, part, p);
                depth = std::max(depth, half_thickness - outside);
            }
            if (depth > 0.0) record(worst, Kind::k_strap, depth, progress);
        }
    }

    {
        BodyPartPoses const drawn = bodyPartPosesOn(state, skeleton, BodyLayer::k_drawn);
        double depth = 0.0;
        for (std::size_t i = 0; i < drawn.count; ++i) {
            BodyPartPose const& part = drawn.parts[i];
            if (part.kind != BodyPartKind::k_head && part.kind != BodyPartKind::k_jaw) continue;
            Bound const bound = partBound(part);
            for (auto const* samples : {&gun_samples, &strap_samples}) {
                if (!mayMeet(samples == &gun_samples ? gun_bound : strap_bound, bound, 1.0))
                    continue;
                for (Vec3<Length> const& p : *samples) {
                    depth = std::max(depth,
                                     -posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, p));
                }
            }
        }
        if (depth > 0.0) record(worst, Kind::k_gun_head, depth, progress);
    }

    bool const in_hand = sample.harness.swing <= 0.0 && sample.harness.seat >= 1.0;
    if (!in_hand) {
        BoneFrame const bone{.origin = arms.right.wrist,
                             .right = cross(arms.right.hand_forward, arms.right.hand_up),
                             .forward = arms.right.hand_forward,
                             .up = arms.right.hand_up};
        HandPose const hand =
            handPose(suit, BodySide::k_right, bone, arms.right.grip, arms.right.open_share);
        auto const deepest = [&](std::vector<Box> const& gun_parts) {
            double depth = 0.0;
            for (Box const& part : gun_parts) {
                std::vector<Vec3<Length>> samples;
                appendSurfaceSamples(part, k_gun_sample_mm, samples);
                for (WeaponBoxPose const& box : hand.parts) {
                    Box const b = boxOf(box);
                    for (Vec3<Length> const& p : samples)
                        depth = std::max(depth, insideDepthMm(b, p));
                }
            }
            return depth;
        };
        double const depth = deepest(parts);
        if (sample.harness.swing > 0.0) {
            if (depth > 0.0) record(worst, Kind::k_gun_hand, depth, progress);
        } else {
            double const seated = deepest(
                gunPartBoxes(sidearmHarnessPose(suit, w, arms.right,
                                                SidearmHarnessState{.swing = 0.0, .seat = 1.0},
                                                sidearmLink(suit, w, arms.right, rule))
                                 .gun,
                             w));
            if (depth > seated + k_seat_depth_tolerance_mm) {
                record(worst, Kind::k_gun_hand, depth - seated, progress);
            }
        }
    }

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const others =
        weaponBoxPoses(state, sample.aim, k_now, {}, sample.presentation);
    {
        double gun_depth = 0.0;
        double strap_depth = 0.0;
        double transit_depth = 0.0;
        TubeSwitchPoses const tube =
            tubeSwitchPoses(state, sample.aim, k_now, {}, sample.presentation);
        double const in_progress = slotSwitchProgress(state, k_now);
        double const out_progress = tubeOutgoingProgress(state, k_now);
        auto const in_transit = [&](InventorySlot slot) {
            bool const incoming = tube.incoming.has_value() && tube.incoming->slot == slot &&
                                  in_progress > 0.0 && in_progress < 1.0;
            bool const outgoing = tube.outgoing.has_value() && tube.outgoing->slot == slot &&
                                  out_progress > 0.0 && out_progress < 1.0;
            return incoming || outgoing;
        };
        for (std::size_t i = 0; i < others.size(); ++i) {
            if (!others[i].has_value()) continue;
            auto const slot = static_cast<InventorySlot>(i);
            if (slot == sidearm_slot || slot == InventorySlot::k_melee ||
                slot == InventorySlot::k_arm) {
                continue;
            }
            Box const b = boxOf(*others[i]);
            double box_gun = 0.0;
            double box_strap = 0.0;
            for (Vec3<Length> const& p : gun_samples)
                box_gun = std::max(box_gun, insideDepthMm(b, p));
            for (Vec3<Length> const& p : strap_samples) {
                box_strap = std::max(box_strap, insideDepthMm(b, p));
            }
            if (in_transit(slot)) {
                transit_depth = std::max({transit_depth, box_gun, box_strap});
            } else {
                gun_depth = std::max(gun_depth, box_gun);
                strap_depth = std::max(strap_depth, box_strap);
            }
        }
        if (gun_depth > 0.0) record(worst, Kind::k_gun_gun, gun_depth, progress);
        if (strap_depth > 0.0) record(worst, Kind::k_strap, strap_depth, progress);
        if (transit_depth > 0.0) record(worst, Kind::k_gun_transit, transit_depth, progress);
    }

    if (sample.view_check) {
        Vec3<Length> const eye = eyePoint(state);
        Vec3<double> const axis = aimDirFromViewAngles(state);
        auto const off_axis = [&](Vec3<Length> const& p) {
            Vec3<Length> const d = p - eye;
            if (magnitude(d).numerical_value_in(mm) < 1e-9) return 0.0;
            return angleDeg(normalized(d), axis);
        };
        double bound = std::min(k_view_cap_deg, off_axis(palmCenter(suit, arms.right)));
        for (std::size_t i = 0; i < others.size(); ++i) {
            if (!others[i].has_value()) continue;
            auto const slot = static_cast<InventorySlot>(i);
            if (slot == sidearm_slot || slot == InventorySlot::k_melee ||
                slot == InventorySlot::k_arm) {
                continue;
            }
            std::vector<Vec3<Length>> samples;
            appendSurfaceSamples(boxOf(*others[i]), k_gun_sample_mm, samples);
            for (Vec3<Length> const& p : samples) bound = std::min(bound, off_axis(p));
        }
        double nearest = 180.0;
        for (Vec3<Length> const& p : gun_samples) nearest = std::min(nearest, off_axis(p));
        if (nearest < bound) record(worst, Kind::k_gun_view, bound - nearest, progress);
    }

    {
        double depth = 0.0;
        for (TubeCurve const& curve :
             tubeCurves(state, sample.aim, k_now, {}, sample.presentation)) {
            for (int k = 0; k < k_tube_samples; ++k) {
                Vec3<double> const c =
                    tubeCurvePoint(curve, static_cast<double>(k) / (k_tube_samples - 1));
                Vec3<Length> const centre{c.x * mm, c.y * mm, c.z * mm};
                for (auto const* samples : {&gun_samples, &strap_samples}) {
                    for (Vec3<Length> const& p : *samples) {
                        depth = std::max(
                            depth, curve.radius_mm - magnitude(p - centre).numerical_value_in(mm));
                    }
                }
            }
        }
        if (depth > 0.0) record(worst, Kind::k_gun_tube, depth, progress);
    }

    if (!sample.arm_checks) return;
    for (HeldArmPoseFinding const& f : heldArmPoseViolations(table, state, sample.aim, {}, arms,
                                                             pose.gun, w, Category::k_side_arm)) {
        if (f.arm != BodySide::k_right) continue;
        if (f.kind == HeldArmViolationKind::k_limits)
            record(worst, Kind::k_limits, f.depth_mm, progress);
        if (f.kind == HeldArmViolationKind::k_limb)
            record(worst, Kind::k_limb, f.depth_mm, progress);
    }
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    double const reach_mm =
        static_cast<double>((p.upper_arm_length + p.forearm_length).numerical_value_in(mm)) *
        k_hold_reach_fraction;
    double const wrist_mm =
        magnitude(arms.right.wrist - arms.right.shoulder).numerical_value_in(mm);
    if (wrist_mm > reach_mm + k_reach_tolerance_mm) {
        record(worst, Kind::k_reach, wrist_mm - reach_mm, progress);
    }
}

/// \brief The evenness checks of one switching case over one phase `[from, to]`.
void checkPhase(SidearmRestRule const& rule, weapon::WeaponType w, suit::SuitType suit,
                SlotWeapons const& weapons, double pitch_deg, CaseSpec const& spec, double rest,
                double from, double to, Worst& worst) {
    std::array<std::vector<Vec3<double>>, 6> quantity;
    std::vector<double> progresses;
    for (int k = 0; k <= k_even_steps; ++k) {
        double const t = from + ((to - from) * static_cast<double>(k) / k_even_steps);
        progresses.push_back(t);
        Sample const sample = sampleOf(suit, weapons, pitch_deg, spec, t, rest);
        HumanArmPoses const arms =
            humanArmPoses(sample.state, sample.aim, k_now, {}, sample.presentation);
        WeaponBoxPose const gun = sidearmHarnessPose(suit, w, arms.right, sample.harness,
                                                     sidearmLink(suit, w, arms.right, rule))
                                      .gun;
        Vec3<Length> const palm = palmCenter(suit, arms.right);
        quantity[0].push_back({gun.center.x.numerical_value_in(mm),
                               gun.center.y.numerical_value_in(mm),
                               gun.center.z.numerical_value_in(mm)});
        quantity[1].push_back(gun.forward);
        quantity[2].push_back(gun.up);
        quantity[3].push_back({palm.x.numerical_value_in(mm), palm.y.numerical_value_in(mm),
                               palm.z.numerical_value_in(mm)});
        quantity[4].push_back(normalized(arms.right.elbow - arms.right.shoulder));
        quantity[5].push_back(normalized(arms.right.wrist - arms.right.elbow));
    }
    for (std::size_t q = 0; q < quantity.size(); ++q) {
        bool const point = q == 0 || q == 3;
        std::vector<double> steps;
        double total = 0.0;
        for (std::size_t k = 1; k < quantity[q].size(); ++k) {
            double const step = point ? magnitude(quantity[q][k] - quantity[q][k - 1])
                                      : angleDeg(quantity[q][k], quantity[q][k - 1]);
            steps.push_back(step);
            total += step;
        }
        double const limit =
            (2.0 * total / k_even_steps) + (point ? k_point_floor_mm : k_direction_floor_deg);
        for (std::size_t k = 0; k < steps.size(); ++k) {
            if (steps[k] > limit)
                record(worst, Kind::k_uneven, steps[k] - limit, progresses[k + 1]);
        }
        if (point) {
            double const direct = magnitude(quantity[q].back() - quantity[q].front());
            double const allowed = (2.0 * direct) + k_long_allowance_mm;
            if (total > allowed) record(worst, Kind::k_long, total - allowed, to);
        }
    }
}

/// \brief The violations of one side arm at one pitch.
std::vector<SidearmViolation> violationsAt(JointLimitTable const& table,
                                           SidearmRestRule const& rule, suit::SuitType suit,
                                           weapon::WeaponType w, I32 pitch) {
    ModelLoadout const loadout = modelLoadout(suit, w);
    SlotWeapons const& weapons = loadout.weapons;
    auto const weapon_in = [&](InventorySlot slot) {
        return weapons[static_cast<std::size_t>(slot)];
    };
    InventorySlot const side = InventorySlot::k_weapon_1;
    InventorySlot const small = InventorySlot::k_weapon_2;
    InventorySlot const medium = InventorySlot::k_weapon_3;
    InventorySlot const melee = InventorySlot::k_melee;
    InventorySlot const arm = InventorySlot::k_arm;
    weapon::WeaponType const small_gun = weapon_in(small);
    weapon::WeaponType const medium_gun = weapon_in(medium);
    std::vector<CaseSpec> specs{
        {SidearmCaseKind::k_rest, weapon::WeaponType::k_none, melee, melee, false},
        {SidearmCaseKind::k_rest, small_gun, small, small, false},
    };
    if (loadout.medium)
        specs.push_back({SidearmCaseKind::k_rest, medium_gun, medium, medium, false});
    specs.push_back({SidearmCaseKind::k_rest, small_gun, small, melee, true});
    specs.push_back({SidearmCaseKind::k_rest, small_gun, melee, small, true});
    if (loadout.medium) {
        specs.push_back({SidearmCaseKind::k_rest, medium_gun, medium, small, true});
        specs.push_back({SidearmCaseKind::k_rest, small_gun, small, medium, true});
    }
    for (InventorySlot const other : {melee, small, arm}) {
        specs.push_back({SidearmCaseKind::k_draw, weapon_in(other), side, other, true});
    }
    for (InventorySlot const other : {melee, small, arm}) {
        specs.push_back({SidearmCaseKind::k_put_away, weapon_in(other), other, side, true});
    }
    double const rest = 0.0;
    std::vector<SidearmViolation> out;
    auto const flush = [&](CaseSpec const& spec, Worst const& worst) {
        for (auto const& [kind, entry] : worst) {
            out.push_back(SidearmViolation{.case_kind = spec.kind,
                                           .partner = spec.partner,
                                           .sidearm = w,
                                           .pitch_deg = pitch,
                                           .progress = entry.second,
                                           .kind = kind,
                                           .depth = entry.first});
        }
    };
    std::map<std::pair<SidearmCaseKind, weapon::WeaponType>, Worst> merged;
    std::map<std::pair<SidearmCaseKind, weapon::WeaponType>, CaseSpec> spec_of;
    for (CaseSpec const& spec : specs) {
        Worst& worst = merged[{spec.kind, spec.partner}];
        spec_of.emplace(std::pair{spec.kind, spec.partner}, spec);
        int const steps = spec.switching ? k_case_steps : 0;
        for (int k = 0; k <= steps; ++k) {
            double const t = spec.switching ? static_cast<double>(k) / k_case_steps : 0.0;
            checkSample(table, rule, w, side,
                        sampleOf(suit, weapons, static_cast<double>(pitch), spec, t, rest), worst);
        }
        if (spec.kind == SidearmCaseKind::k_rest) continue;
        std::array<double, 5> const bounds =
            spec.kind == SidearmCaseKind::k_draw
                ? std::array<double, 5>{0.0, k_sidearm_reach_end, k_sidearm_swing_end,
                                        k_sidearm_seat_end, 1.0}
                : std::array<double, 5>{0.0, k_sidearm_open_end, k_sidearm_unseat_end,
                                        k_sidearm_swing_back_end, 1.0};
        for (std::size_t phase = 0; phase + 1 < bounds.size(); ++phase) {
            checkPhase(rule, w, suit, weapons, static_cast<double>(pitch), spec, rest,
                       bounds[phase], bounds[phase + 1], worst);
        }
    }
    {
        CaseSpec const settled{SidearmCaseKind::k_draw, weapon::WeaponType::k_none, side, side,
                               false};
        Sample const sample =
            sampleOf(suit, weapons, static_cast<double>(pitch), settled, 1.0, rest);
        HumanArmPoses const arms =
            humanArmPoses(sample.state, sample.aim, k_now, {}, sample.presentation);
        WeaponBoxPose const in_hand =
            sidearmHarnessPose(suit, w, arms.right, SidearmHarnessState{.swing = 0.0, .seat = 1.0},
                               sidearmLink(suit, w, arms.right, rule))
                .gun;
        WeaponBoxPose const held = heldWeaponPose(sample.state, sample.aim);
        double const distance = magnitude(in_hand.center - held.center).numerical_value_in(mm);
        double const angle = angleDeg(in_hand.forward, held.forward);
        Worst handover;
        if (distance > k_handover_mm) {
            record(handover, Kind::k_handover, distance, 1.0);
        } else if (angle > k_handover_deg) {
            record(handover, Kind::k_handover, angle, 1.0);
        }
        flush(settled, handover);
    }
    for (auto const& [key, worst] : merged) flush(spec_of.at(key), worst);
    return out;
}

}  // namespace

std::vector<SidearmViolation> sidearmViolations(JointLimitTable const& table, suit::SuitType suit,
                                                SidearmRestRule const& rule) {
    std::vector<weapon::WeaponType> sidearms;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (w == weapon::WeaponType::k_none) continue;
        if (weapon::describe(w).category == Category::k_side_arm) sidearms.push_back(w);
    }
    std::vector<std::pair<weapon::WeaponType, I32>> jobs;
    for (weapon::WeaponType const w : sidearms) {
        for (I32 const pitch : k_arm_ready_pitches) jobs.emplace_back(w, pitch);
    }
    std::vector<std::vector<SidearmViolation>> found(jobs.size());
    std::size_t const workers =
        std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, jobs.size());
    {
        std::vector<std::jthread> threads;
        for (std::size_t worker = 0; worker < workers; ++worker) {
            threads.emplace_back([&, worker] {
                for (std::size_t i = worker; i < jobs.size(); i += workers) {
                    found[i] = violationsAt(table, rule, suit, jobs[i].first, jobs[i].second);
                }
            });
        }
    }
    std::vector<SidearmViolation> out;
    for (std::vector<SidearmViolation> const& part : found)
        out.insert(out.end(), part.begin(), part.end());
    std::stable_sort(
        out.begin(), out.end(), [](SidearmViolation const& a, SidearmViolation const& b) {
            return std::tie(a.case_kind, a.partner, a.sidearm, a.pitch_deg, a.progress, a.kind) <
                   std::tie(b.case_kind, b.partner, b.sidearm, b.pitch_deg, b.progress, b.kind);
        });
    return out;
}

}  // namespace unbound
