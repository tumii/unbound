/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Promises on the drawn body (body_motion_drive.hpp promise H, firingWeaponPose's
// view-ray paragraph, look_rig.hpp): the drawn head carries the sim eye (A3), the view ray from the
// eye clears the drawn body but the helmet (A4) and the held gun's box (A6), and the trunk posed at
// the corners of the look's joint ranges has no core self-overlap (A8). Where the headers demote a
// case to "measured, not promised" (the holding right arm on the ray; the impalers and the impaler
// XS in the ray) the case is skipped, not asserted.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_overlap.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<double, 3> k_yaws_deg = {0.0, 37.0, 200.0};
constexpr double k_ray_step_mm = 5.0;
constexpr double k_ray_length_mm = 3000.0;

// Every whole view pitch from -89 to +89 and both quarter turns, as quantised view pitches.
std::vector<std::int16_t> viewPitches() {
    std::vector<std::int16_t> out;
    out.push_back(pitchToQuantum(-std::numbers::pi / 2.0));
    for (int d = -89; d <= 89; ++d) out.push_back(pitchToQuantum(d * std::numbers::pi / 180.0));
    out.push_back(pitchToQuantum(std::numbers::pi / 2.0));
    return out;
}

int carriersOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        default:
            return 0;
    }
}

weapon::WeaponType firstWeaponOf(Category c) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == c) return type;
    }
    return weapon::WeaponType::k_none;
}

struct Held {
    weapon::WeaponType weapon;
    Category carrier;
    InventorySlot slot;
    SlotWeapons weapons;
};

// `w` placed so that it rides a carrier of class `carrier`: the lower classes' carriers are filled
// first (the same placement weapon_clearance_test uses for firingWeaponPose's enumeration).
Held heldBy(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < carriersOf(suit, static_cast<Category>(c)); ++n) {
            weapons[position++] = firstWeaponOf(static_cast<Category>(c));
        }
    }
    weapons[position] = w;
    return Held{w, carrier, static_cast<InventorySlot>(position), weapons};
}

constexpr std::array<Category, 3> k_hand_held = {Category::k_side_arm, Category::k_small,
                                                 Category::k_medium};

// Every hand-held carrier class the suit has, with every weapon ranked at most that class.
std::vector<Held> handHeldCases(suit::SuitType suit) {
    std::vector<Held> out;
    for (Category const carrier : k_hand_held) {
        if (carriersOf(suit, carrier) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(type);
            bool const hand_held = own == Category::k_side_arm || own == Category::k_small ||
                                   own == Category::k_medium;
            if (!hand_held || static_cast<int>(own) > static_cast<int>(carrier)) continue;
            out.push_back(heldBy(suit, type, carrier));
        }
    }
    return out;
}

PlayerState standing(suit::SuitType suit, Held const& held, double yaw, std::int16_t pitch) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{-1500 * mm, 2500 * mm, 120 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.spawn.loadout.weapons = held.weapons;
    state.live.slots.current = static_cast<std::uint8_t>(held.slot);
    state.live.look.view_yaw = yawToQuantum(yaw);
    state.live.look.view_pitch = pitch;
    return state;
}

WeaponAim viewAim(PlayerState const& state, double distance_mm) {
    Vec3<double> const view = aimDirFromViewAngles(state);
    return weaponAim(state, eyePoint(state) + view * (distance_mm * mm), view);
}

bool armPart(BodyPartPose const& part) {
    return part.kind == BodyPartKind::k_shoulder_joint || part.kind == BodyPartKind::k_upper_arm ||
           part.kind == BodyPartKind::k_elbow_joint || part.kind == BodyPartKind::k_forearm ||
           part.kind == BodyPartKind::k_hand;
}

// Which drawn parts one ray check covers: the body but the arms, or the left arm alone. The helmet
// (the eye sits in it) and the holding right arm (measured, not promised: promise H) are in
// neither.
enum class RayParts : std::uint8_t { k_body_but_arms, k_left_arm };

bool checkedOnTheRay(BodyPartPose const& part, RayParts which) {
    if (part.kind == BodyPartKind::k_head) return false;
    if (which == RayParts::k_left_arm) return armPart(part) && part.side == BodySide::k_left;
    return !armPart(part);
}

// ISSUE 26-11-30-08 Held-gun view-ray exemptions have no header behind them
// The guns whose box the view ray crosses, measured, not promised (firingWeaponPose).
bool demotedGun(weapon::WeaponType w) {
    switch (w) {
        case weapon::WeaponType::k_impaler_s:
        case weapon::WeaponType::k_impaler_m:
        case weapon::WeaponType::k_imploder_s:
        case weapon::WeaponType::k_imploder_m:
        case weapon::WeaponType::k_impaler_xs:
        case weapon::WeaponType::k_imploder_xs:
            return true;
        default:
            return false;
    }
}

bool strictlyInsideBox(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const d = p - box.center;
    return abs(dot(d, box.right)) < box.half_extents.x &&
           abs(dot(d, box.up)) < box.half_extents.y &&
           abs(dot(d, box.forward)) < box.half_extents.z;
}

// A3: the posed head of the standing body carries the rest eye onto the sim's eye point.
TEST(LookPitchViewTest, TheDrawnHeadCarriesTheRestEyeOntoTheSimEye) {
    for (suit::SuitType const suit : k_suits) {
        Held const held = heldBy(suit, weapon::WeaponType::k_pistol, Category::k_side_arm);
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (double const yaw_deg : k_yaws_deg) {
            for (std::int16_t const pitch : viewPitches()) {
                PlayerState const state =
                    standing(suit, held, yaw_deg * std::numbers::pi / 180.0, pitch);
                WeaponAim const aim = viewAim(state, 10'000.0);
                SkeletonPose const pose =
                    torsoSkeletonPose(state, aim.frame, bodyMotionTarget(state, aim));
                Vec3<Length> const drawn = restPointOn(suit, pose, Bone::k_head, eye);
                Vec3<Length> const sim = eyePoint(state);
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " yaw " << yaw_deg
                                                  << " pitch quantum " << pitch);
                EXPECT_QUANTITY_NEAR(sim.x, drawn.x, 1e-6 * mm);
                EXPECT_QUANTITY_NEAR(sim.y, drawn.y, 1e-6 * mm);
                EXPECT_QUANTITY_NEAR(sim.z, drawn.z, 1e-6 * mm);
            }
        }
    }
}

// A4 (promise H): the view ray clears every drawn part but the helmet, and (A6) the held gun's
// box, for one gun per hand-held carrier class (the body's parts) and every hand-held gun (the
// box), at the target 10 m and 1 km out.
// Returns the deepest a ray sample lay inside the left arm (0 when clear) and counts the checks.
double checkViewRay(RayParts which, bool check_gun, int& left_arm_checks) {
    double deepest_left = 0.0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<Held> const cases = handHeldCases(suit);
        EXPECT_FALSE(cases.empty());
        for (Held const& held : cases) {
            bool const body_case = held.weapon == firstWeaponOf(held.carrier);
            bool const gun_case = check_gun && !demotedGun(held.weapon);
            if (!body_case && !gun_case) continue;
            for (double const yaw_deg : k_yaws_deg) {
                for (std::int16_t const pitch : viewPitches()) {
                    for (double const distance : {10'000.0, 1'000'000.0}) {
                        if (!gun_case && distance > 10'000.0) continue;
                        PlayerState const state =
                            standing(suit, held, yaw_deg * std::numbers::pi / 180.0, pitch);
                        WeaponAim const aim = viewAim(state, distance);
                        Vec3<Length> const eye = eyePoint(state);
                        Vec3<double> const view = aimDirFromViewAngles(state);
                        WeaponBoxPose const box = firingWeaponPose(state, aim, held.slot);
                        BodyPartPoses const body =
                            posedBodyPartPoses(state, aim, k_now, bodyMotionTarget(state, aim));
                        bool const check_body = body_case && distance == 10'000.0;
                        double worst_body = 0.0;
                        int worst_part = -1;
                        bool gun_hit = false;
                        for (double t = k_ray_step_mm; t <= k_ray_length_mm; t += k_ray_step_mm) {
                            Vec3<Length> const p = eye + view * (t * mm);
                            if (gun_case && !gun_hit && strictlyInsideBox(box, p)) gun_hit = true;
                            if (!check_body) continue;
                            for (std::size_t i = 0; i < body.count; ++i) {
                                if (!checkedOnTheRay(body.parts[i], which)) continue;
                                double const outside = posedBodyPartOutsideMm(
                                    state, BodyLayer::k_drawn, body.parts[i], p);
                                if (outside < worst_body) {
                                    worst_body = outside;
                                    worst_part = static_cast<int>(i);
                                }
                            }
                        }
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " " << weapon::name(held.weapon)
                                     << " yaw " << yaw_deg << " pitch quantum " << pitch
                                     << " target " << distance);
                        if (which == RayParts::k_left_arm) {
                            ++left_arm_checks;
                            if (worst_body < deepest_left) deepest_left = worst_body;
                            continue;
                        }
                        EXPECT_GE(worst_body, 0.0)
                            << "body part " << worst_part << " kind "
                            << (worst_part < 0 ? -1 : static_cast<int>(body.parts[worst_part].kind))
                            << " side "
                            << (worst_part < 0 ? -1
                                               : static_cast<int>(body.parts[worst_part].side));
                        EXPECT_FALSE(gun_hit);
                    }
                }
            }
        }
    }
    return deepest_left;
}

TEST(LookPitchViewTest, TheViewRayClearsTheDrawnBodyButTheArmsAndTheHeldGun) {
    int unused = 0;
    checkViewRay(RayParts::k_body_but_arms, true, unused);
}

// Promise H: the left (steadying) arm on the view ray, its shoulder joint included (H names the
// shoulder joints as arm parts), is measured, not promised. The deepest crossing is
// recorded (A12); the test only checks that the left arm was sampled at all.
TEST(LookPitchViewTest, TheLeftArmOnTheViewRayIsMeasured) {
    int checks = 0;
    double const deepest = checkViewRay(RayParts::k_left_arm, false, checks);
    EXPECT_GT(checks, 0);
    EXPECT_LE(deepest, 0.0);
    RecordProperty("left_arm_on_view_ray_deepest_mm", std::to_string(-deepest));
}

// A8: the trunk posed at the corners of the look's torso and head ranges has no core self-overlap
// among the trunk parts (head, jaw, neck, yoke, chest, abdomen, pelvis; the backpack is skipped by
// bodySelfOverlaps), at the joint-limit lattice of 4 mm.
TEST(LookPitchViewTest, TheTrunkAtTheLookRangeCornersHasNoCoreSelfOverlap) {
    auto const trunk = [](BodyPartKind k) {
        return k == BodyPartKind::k_head || k == BodyPartKind::k_jaw || k == BodyPartKind::k_neck ||
               k == BodyPartKind::k_yoke || k == BodyPartKind::k_chest ||
               k == BodyPartKind::k_abdomen || k == BodyPartKind::k_pelvis;
    };
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        for (double const torso_deg : {-k_look_lean_back_max_deg, k_look_bend_down_max_deg}) {
            for (double const head_deg : {-k_look_neck_down_limit_deg, k_look_neck_up_limit_deg}) {
                BodyMotion const motion{.torso_pitch = torso_deg * k_look_degree,
                                        .head_pitch = head_deg * k_look_degree,
                                        .neck_pitch = lookNeckPitch(head_deg * k_look_degree)};
                SkeletonPose const pose =
                    torsoSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0}, motion);
                BodyPartPoses const parts = bodyPartPosesOn(state, pose, BodyLayer::k_core);
                for (PartOverlap const& o : bodySelfOverlaps(state, pose, BodyLayer::k_core, 4.0)) {
                    if (!trunk(parts.parts[o.first].kind) || !trunk(parts.parts[o.second].kind)) {
                        continue;
                    }
                    ADD_FAILURE() << suit::name(suit) << " torso " << torso_deg << " head "
                                  << head_deg << ": parts " << o.first << " and " << o.second
                                  << " overlap " << o.depth_mm << " mm";
                }
            }
        }
    }
}

// The joint-limit ranges equal the look's driven ranges.
TEST(LookPitchViewTest, TheJointLimitRangesAreTheLooksDrivenRanges) {
    EXPECT_DOUBLE_EQ(k_torso_pitch_range.min, -k_look_lean_back_max_deg);
    EXPECT_DOUBLE_EQ(k_torso_pitch_range.max, k_look_bend_down_max_deg);
    EXPECT_DOUBLE_EQ(k_head_pitch_range.min, -k_look_neck_down_limit_deg);
    EXPECT_DOUBLE_EQ(k_head_pitch_range.max, k_look_neck_up_limit_deg);
}

}  // namespace
}  // namespace unbound
