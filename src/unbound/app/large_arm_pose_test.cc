// largeArmPose (the heavy's large carrier arm as the two-segment weapon arm): on the hanging
// gun's rest claw anchor, the ready pose mid-draw, the drawn reach measured, no snap across
// pitch, determinism; and forearmRestPose against idleWeaponPose's forearm rests.
#include "src/unbound/animation/large_arm_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double lengthMm(Length v) { return v.numerical_value_in(mm); }

PlayerState stateWith(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot current,
                      double yaw_deg, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
    state.live.look.view_yaw = yawToQuantum(yaw_deg * std::numbers::pi / 180.0);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    return state;
}

WeaponAim aimOf(PlayerState const& state, double yaw_deg, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(yaw_deg * std::numbers::pi / 180.0,
                                                 pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

// The rail of the gun `w` on the large carrier (every gun there rides one).
WeaponPart largeRail(weapon::WeaponType w) { return *weaponRail(w, Category::k_large); }

// The large arm's hang slide for `w` (railHangSlide of its folded extents and the row's drop).
Length largeHangSlide(PlayerState const& state, weapon::WeaponType w) {
    return railHangSlide(largeRail(w), weaponFrameVec(weaponFoldedHalfExtents(w)),
                         suitGeometry(state.spawn.suit_type).arm.hang.rear_drop);
}

int capacityOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            return 0;
    }
}

weapon::WeaponType firstOf(Category c) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::category(w) == c) return w;
    }
    return weapon::WeaponType::k_none;
}

// `w` placed so that `carrierClass` gives it `carrier`: the carriers of `w`'s own class up to
// below `carrier` are taken by fillers in lower positions.
std::pair<SlotWeapons, InventorySlot> placedOn(suit::SuitType suit, weapon::WeaponType w,
                                               Category carrier) {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (auto c = static_cast<std::size_t>(weapon::category(w));
         c < static_cast<std::size_t>(carrier); ++c) {
        for (int n = 0; n < capacityOf(suit, static_cast<Category>(c)); ++n) {
            weapons[position++] = firstOf(static_cast<Category>(c));
        }
    }
    weapons[position] = w;
    return {weapons, static_cast<InventorySlot>(position)};
}

// The fullest hand-held loadout of `suit`: its positions filled from the side arm up, each carrier
// class to its capacity, the melee slot with the melee weapon.
Loadout fullestLoadout(suit::SuitType suit) {
    Loadout loadout;
    loadout.suit = suit;
    loadout.weapons.fill(weapon::WeaponType::k_none);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_melee;
    std::size_t position = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const end = position + suit::weaponPositionCount(suit);
    for (Category const c :
         {Category::k_side_arm, Category::k_small, Category::k_medium, Category::k_large}) {
        for (int n = 0; n < capacityOf(suit, c) && position < end; ++n) {
            loadout.weapons[position++] = firstOf(c);
        }
    }
    return loadout;
}

// The large arm of `state` (engaged on every suit with a large carrier).
LargeArmPose largeArmOf(PlayerState const& state, AgentPresentation const& presentation,
                        WeaponAim const& aim) {
    std::optional<LargeArmPose> const arm = largeArmPose(state, aim, k_now, {}, presentation);
    EXPECT_TRUE(arm.has_value());
    return arm.value_or(LargeArmPose{});
}

// The largest angle (degrees) between corresponding segments of `a` and `b`.
double largeArmTurnDeg(LargeArmPose const& a, LargeArmPose const& b) {
    double worst = 0.0;
    for (std::size_t j = 0; j < 2; ++j) {
        Vec3<double> const da = normalized(a.joint[j + 1] - a.joint[j]);
        Vec3<double> const db = normalized(b.joint[j + 1] - b.joint[j]);
        worst = std::max(worst,
                         std::acos(std::clamp(dot(da, db), -1.0, 1.0)) * 180.0 / std::numbers::pi);
    }
    return worst;
}

// A suit without a large carrier has no large arm; every suit with one has it, holding exactly
// when its slot is occupied, its segments exactly their length apart.
TEST(LargeArmPoseTest, EngagedExactlyWithALargeCarrierHoldingWhenItsSlotIsOccupied) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state =
            stateWith(suit, defaultLoadout(suit).weapons, InventorySlot::k_melee, 0.0, 0.0);
        WeaponAim const aim = aimOf(state, 0.0, 0.0);
        std::optional<LargeArmPose> const arm = largeArmPose(state, aim, k_now);
        CarrierArmGeometry const& large = suitGeometry(suit).carriers.large_arm;
        ASSERT_EQ(arm.has_value(), large.segment_count > 0) << suit::name(suit);
        if (!arm.has_value()) continue;
        double const l = lengthMm(MilliMeterF64{large.segment_length});
        for (std::size_t j = 0; j < 2; ++j) {
            EXPECT_NEAR(lengthMm(magnitude(arm->joint[j + 1] - arm->joint[j])), l, l * 1e-9);
        }
        EXPECT_EQ(lengthMm(arm->segment_radius),
                  lengthMm(MilliMeterF64{k_utility_arm_segment_radius}));
        bool occupied = false;
        for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
            occupied = occupied || carrierClass(suit, state.spawn.loadout.weapons,
                                                static_cast<InventorySlot>(i)) == Category::k_large;
        }
        EXPECT_EQ(arm->holding, occupied) << suit::name(suit);
    }
}

TEST(LargeArmPoseTest, TwoCallsGiveIdenticalBits) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state =
            stateWith(suit, defaultLoadout(suit).weapons, InventorySlot::k_weapon_2, 33.0, -12.0);
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        state.live.slots.switched_at = k_now - 40'000'000 * ns;
        WeaponAim const aim = aimOf(state, 33.0, -12.0);
        std::optional<LargeArmPose> const a = largeArmPose(state, aim, k_now, {}, presentation);
        std::optional<LargeArmPose> const b = largeArmPose(state, aim, k_now, {}, presentation);
        ASSERT_EQ(a.has_value(), b.has_value());
        if (!a.has_value()) continue;
        EXPECT_EQ(a->holding, b->holding);
        for (std::size_t j = 0; j < a->joint.size(); ++j) {
            EXPECT_EQ(lengthMm(a->joint[j].x), lengthMm(b->joint[j].x));
            EXPECT_EQ(lengthMm(a->joint[j].y), lengthMm(b->joint[j].y));
            EXPECT_EQ(lengthMm(a->joint[j].z), lengthMm(b->joint[j].z));
        }
    }
}

// The reach, measured: on every suit with a large carrier, the large arm of the drawn, settled
// `k_large` weapon at yaw 0, pitch 0, for every `k_large` weapon, the impalers L (whose rail is
// the folded limb) included; the slide `railArmPose` reports stays inside the rail (asserted), and
// a claw further than the soft band (`k_rail_arm_soft_reach_band * (l1 + l2) / e`) off the claw
// anchor at that slide is logged with its distance, not asserted.
TEST(LargeArmPoseTest, TheLargeArmsDistanceFromTheRailPastTheSoftBandIsLoggedAtLevelAim) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (capacityOf(suit, Category::k_large) == 0) continue;
        std::array<Length, 2> const l = detail::weaponArmSegmentLengths(suit);
        Length const band = (l[0] + l[1]) * (k_rail_arm_soft_reach_band / std::numbers::e);
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (weapon::category(w) != Category::k_large) continue;
            auto const [weapons, slot] = placedOn(suit, w, Category::k_large);
            ASSERT_EQ(carrierClass(suit, weapons, slot), Category::k_large);
            PlayerState const state = stateWith(suit, weapons, slot, 0.0, 0.0);
            ASSERT_EQ(slotSwitchProgress(state, k_now), 1.0);
            WeaponAim const aim = aimOf(state, 0.0, 0.0);
            WeaponBoxPose const held = firingWeaponPose(state, aim, slot);
            WeaponPart const rail = largeRail(w);
            RailArmPose const expected = railArmPose(state, aim.frame, -1.0, held, rail);
            EXPECT_LE(abs(expected.slide), railSlideLimit(rail));
            Vec3<Length> const drawn = railClawAnchor(held, rail, expected.slide);
            LargeArmPose const arm = largeArmOf(state, AgentPresentation{}, aim);
            double const off = lengthMm(magnitude(arm.joint[2] - drawn));
            if (off > lengthMm(band) + 1e-6) {
                std::printf(
                    "[measured] large-arm-reach %s %s: %.2f mm off the rail (band "
                    "%.2f mm)\n",
                    std::string(suit::name(suit)).c_str(), std::string(weapon::name(w)).c_str(),
                    off, lengthMm(band));
            }
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// The rest reach promise: on every suit with a large carrier, with melee current at yaw 0, pitch 0,
// the large arm's effector is on the hang's claw anchor `railClawAnchor(B, rail,
// railHangSlide(rail, folded extents, rear_drop))` of the hanging gun's box, within 1e-6 mm.
TEST(LargeArmPoseTest, TheLargeArmIsOnTheRestClawAnchorOfTheHangingGun) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (capacityOf(suit, Category::k_large) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (weapon::category(w) != Category::k_large &&
                w != weapon::WeaponType::k_disc_launcher_m &&
                w != weapon::WeaponType::k_chaingun_m) {
                continue;
            }
            auto const [weapons, slot] = placedOn(suit, w, Category::k_large);
            ASSERT_EQ(carrierClass(suit, weapons, slot), Category::k_large);
            PlayerState const state = stateWith(suit, weapons, InventorySlot::k_melee, 0.0, 0.0);
            WeaponAim const aim = aimOf(state, 0.0, 0.0);
            std::optional<WeaponBoxPose> const box =
                weaponBoxPoses(state, aim, k_now)[static_cast<std::size_t>(slot)];
            ASSERT_TRUE(box.has_value());
            Vec3<Length> const rest = railClawAnchor(*box, largeRail(w), largeHangSlide(state, w));
            LargeArmPose const arm = largeArmOf(state, AgentPresentation{}, aim);
            EXPECT_LE(lengthMm(magnitude(arm.joint[2] - rest)), 1e-6)
                << suit::name(suit) << " " << weapon::name(w);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// Mid-draw: at draw weights 1/4, 1/2 and 3/4 through largeArmPose, the
// large arm is the ready pose's (armReadyPose on side -1), and whenever its effector target lies
// within the arm's reach the effector sits on the drawn box's claw anchor at the ready slide.
TEST(LargeArmPoseTest, MidDrawTheLargeArmIsTheReadyPoseOnTheRail) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (capacityOf(suit, Category::k_large) == 0) continue;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (weapon::category(w) != Category::k_large) continue;
            auto const [weapons, slot] = placedOn(suit, w, Category::k_large);
            NanosecondI64 const duration = slotSwitchDuration(suit, weapons, slot);
            for (double const tau : {0.25, 0.5, 0.75}) {
                PlayerState state = stateWith(suit, weapons, slot, 0.0, 0.0);
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
                state.live.slots.switched_at =
                    k_now -
                    static_cast<std::int64_t>(static_cast<double>(toNanos(duration)) * tau) * ns;
                WeaponAim const aim = aimOf(state, 0.0, 0.0);
                WeaponBoxPose const box = *weaponBoxPoses(
                    state, aim, k_now, {}, presentation)[static_cast<std::size_t>(slot)];
                WeaponPart const rail = largeRail(w);
                ArmReadyPose const expected =
                    armReadyPose(state, aim, -1.0, w, slotSwitchProgress(state, k_now));
                LargeArmPose const arm = largeArmOf(state, presentation, aim);
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) +
                             " tau " + std::to_string(tau));
                for (std::size_t j = 0; j <= 2; ++j) {
                    EXPECT_LE(lengthMm(magnitude(arm.joint[j] - expected.joint[j])), 1e-9);
                }
                Vec3<Length> const anchor = railClawAnchor(box, rail, expected.slide);
                Length const reach =
                    MilliMeterF64{suitGeometry(suit).carriers.large_arm.segment_length} * 2.0;
                if (magnitude(anchor - arm.joint[0]) <= reach) {
                    EXPECT_LE(lengthMm(magnitude(arm.joint[2] - anchor)), 1e-6);
                }
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The drawn large arm does not snap across pitch: on the heavy, for every k_large weapon and the
// disc launcher M and chaingun M on the large carrier, except the shuriken launcher L, each
// large-arm segment turns by at most 10 degrees at `tau` 1 between consecutive whole-degree
// pitches (-45..+45); for the disc launcher L and the mortar that is logged. Mid-draw (consecutive
// `tau = k/100` samples at pitches -45..+45 in 15-degree steps) the largest turn is logged; the
// ready path's evenness is measured, not met, by `armReadyViolations` (`k_uneven`).
TEST(LargeArmPoseTest, TheDrawnLargeArmDoesNotSnapAcrossPitchAndItsDrawIsMeasured) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    ASSERT_GT(capacityOf(suit, Category::k_large), 0);
    int checked = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        bool const named = weapon::category(w) == Category::k_large ||
                           w == weapon::WeaponType::k_disc_launcher_m ||
                           w == weapon::WeaponType::k_chaingun_m;
        if (!named || w == weapon::WeaponType::k_shuriken_launcher_l) continue;
        SCOPED_TRACE(std::string(weapon::name(w)));
        bool const promised =
            w != weapon::WeaponType::k_disc_launcher_l && w != weapon::WeaponType::k_mortar;
        double largest_turn = 0.0;
        double largest_draw_turn = 0.0;
        auto const expect_turn = [&](double turn, std::string const& where) {
            largest_turn = std::max(largest_turn, turn);
            if (promised) EXPECT_LE(turn, 10.0) << where;
        };
        auto const [weapons, slot] = placedOn(suit, w, Category::k_large);
        ASSERT_EQ(carrierClass(suit, weapons, slot), Category::k_large);
        std::int64_t const duration = toNanos(slotSwitchDuration(suit, weapons, slot));
        for (int pitch = -45; pitch <= 45; pitch += 15) {
            std::optional<LargeArmPose> previous;
            for (int k = 0; k <= 100; ++k) {
                PlayerState state = stateWith(suit, weapons, slot, 0.0, pitch);
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
                state.live.slots.switched_at = k_now - (duration * k / 100) * ns;
                LargeArmPose const arm = largeArmOf(state, presentation, aimOf(state, 0.0, pitch));
                if (previous.has_value()) {
                    largest_draw_turn =
                        std::max(largest_draw_turn, largeArmTurnDeg(*previous, arm));
                }
                previous = arm;
            }
        }
        std::optional<LargeArmPose> previous;
        for (int pitch = -45; pitch <= 45; ++pitch) {
            PlayerState const state = stateWith(suit, weapons, slot, 0.0, pitch);
            LargeArmPose const arm =
                largeArmOf(state, AgentPresentation{}, aimOf(state, 0.0, pitch));
            if (previous.has_value()) {
                expect_turn(largeArmTurnDeg(*previous, arm),
                            "drawn, pitch " + std::to_string(pitch));
            }
            previous = arm;
        }
        std::printf(
            "[measured] large-arm %s: largest drawn turn per pitch degree %.2f, per 1/100 "
            "of the draw %.2f degrees\n",
            std::string(weapon::name(w)).c_str(), largest_turn, largest_draw_turn);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// detail::forearmRestPose is exactly idleWeaponPose's rest: the right arm's side arm and the left
// arm's melee weapon, on the arms humanArmPoses poses, across suits, headings and pitches.
TEST(ForearmRestPoseTest, IsIdleWeaponPosesRestForTheSideArmAndTheMeleeWeapon) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = fullestLoadout(suit).weapons;
        BodyProportions const& body = suitGeometry(suit).body_proportions;
        for (double const yaw : {0.0, 140.0}) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                PlayerState const state =
                    stateWith(suit, weapons, InventorySlot::k_melee, yaw, pitch);
                WeaponAim const aim = aimOf(state, yaw, pitch);
                HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
                detail::HeadingBasis const h = detail::headingBasis(aim.frame);
                for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                    auto const slot = static_cast<InventorySlot>(i);
                    weapon::WeaponType const w = weapons[i];
                    if (w == weapon::WeaponType::k_none) continue;
                    Category const c = carrierClass(suit, weapons, slot);
                    if (c != Category::k_side_arm && c != Category::k_melee) continue;
                    bool const right = c == Category::k_side_arm;
                    WeaponBoxPose const want = idleWeaponPose(state, aim, k_now, slot);
                    WeaponBoxPose const got = detail::forearmRestPose(
                        right ? arms.right : arms.left, h,
                        weaponFrameVec(weaponFoldedHalfExtents(w)), right, body);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " slot " + std::to_string(i));
                    EXPECT_QUANTITY_NEAR(got.center.x, want.center.x, 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(got.center.y, want.center.y, 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(got.center.z, want.center.z, 1e-9 * mm);
                    EXPECT_NEAR(dot(got.forward, want.forward), 1.0, 1e-12);
                    EXPECT_NEAR(dot(got.right, want.right), 1.0, 1e-12);
                    EXPECT_NEAR(dot(got.up, want.up), 1.0, 1e-12);
                    EXPECT_QUANTITY_NEAR(got.half_extents.x, want.half_extents.x, 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(got.half_extents.y, want.half_extents.y, 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(got.half_extents.z, want.half_extents.z, 1e-9 * mm);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
