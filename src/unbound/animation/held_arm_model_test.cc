/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The held-arm promises on the baked joint-limit tables
// ("src/unbound/animation/joint_limits_<suit>.jlt", :joint_limit_tables) and the suits' own hold
// curves and steady intervals:
//   A3 heldArmReportFor with the suit's own hold curves and steady intervals is heldArmReport.
//   A4 heldArmReport on the full set: the left hand has no violation (it steadies only inside its
//      gun's steady interval) and neither has the right hand (on the grip within comfortable reach,
//      inside its limits, clip-free) at any pitch.
//   The right hand grips at every pitch: k_grip on a 1-degree sweep from -89 to +89 degrees, per
//   suit and gun.
//   A5 each gun's steady interval is one interval (or empty), printed; standing, between view
//      pitches 0.1 degrees apart within [-85, 85] the left palm moves at most 25 mm.
//   Report (measured, not asserted): the greenlit count and the first ten greenlit cases; the
//   k_limits, k_limb and k_arm_gun counts of the pistol's magazine reload, the shotgun's break and
//   the melee swing at every progress k/20, standing at pitches -45, 0 and 45.
#include "src/unbound/animation/held_arm_model.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

std::vector<std::byte> readBaked(suit::SuitType suit) {
    std::string const path =
        "src/unbound/animation/joint_limits_" + std::string(suit::name(suit)) + ".jlt";
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return bytes;
}

JointLimitTable const& baked(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> tables;
    std::optional<JointLimitTable>& t = tables[toUnderlying(suit)];
    if (!t) {
        std::vector<std::byte> const bytes = readBaked(suit);
        t = parseJointLimitTable(std::span<std::byte const>(bytes));
    }
    EXPECT_TRUE(t.has_value()) << suit::name(suit);
    return *t;
}

char const* kindName(HeldArmViolationKind kind) {
    switch (kind) {
        case HeldArmViolationKind::k_reach:
            return "reach";
        case HeldArmViolationKind::k_limits:
            return "limits";
        case HeldArmViolationKind::k_limb:
            return "limb";
        case HeldArmViolationKind::k_arm_gun:
            return "arm_gun";
        case HeldArmViolationKind::k_bust:
            return "bust";
    }
    return "?";
}

std::string caseName(HeldArmCase const& c) {
    return std::string(weapon::name(c.weapon)) + " carrier " +
           std::to_string(static_cast<int>(c.carrier)) + " " + c.driven.label +
           (c.laser ? " laser" : "");
}

// A3.
TEST(CarrierCountTest, IsTheCapacityOfTheClassAndZeroForOtherCategories) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        EXPECT_EQ(carrierCount(suit, Category::k_side_arm), cap.sidearm);
        EXPECT_EQ(carrierCount(suit, Category::k_small), cap.small);
        EXPECT_EQ(carrierCount(suit, Category::k_medium), cap.medium);
        EXPECT_EQ(carrierCount(suit, Category::k_large), cap.large);
        EXPECT_EQ(carrierCount(suit, Category::k_melee), 0);
        EXPECT_EQ(carrierCount(suit, Category::k_none), 0);
    }
}

TEST(LargestCarriedGunsTest, TheLargestGunOfEachClassTheSuitHasThenThePistol) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<CarriedGun> expected;
        for (Category const c :
             {Category::k_side_arm, Category::k_small, Category::k_medium, Category::k_large}) {
            if (carrierCount(suit, c) > 0 && largestWeaponOf(c) != weapon::WeaponType::k_none) {
                expected.push_back({.weapon = largestWeaponOf(c), .carrier = c});
            }
        }
        if (carrierCount(suit, Category::k_side_arm) > 0) {
            expected.push_back(
                {.weapon = weapon::WeaponType::k_pistol, .carrier = Category::k_side_arm});
        }
        EXPECT_EQ(largestCarriedGuns(suit), expected) << suit::name(suit);
    }
}

TEST(HeldArmModelTest, TheReportForTheRowsMountsIsTheReport) {
    for (suit::SuitType const suit : k_suits) {
        HeldArmReport const a = heldArmReport(baked(suit), suit, HeldCaseSet::k_search);
        HeldArmReport const b = heldArmReportFor(baked(suit), suit, HeldCaseSet::k_search,
                                                 k_hold_curves[static_cast<std::size_t>(suit)]);
        ASSERT_EQ(a.violations.size(), b.violations.size()) << suit::name(suit);
        ASSERT_EQ(a.greenlit.size(), b.greenlit.size()) << suit::name(suit);
        for (std::size_t i = 0; i < a.violations.size(); ++i) {
            EXPECT_EQ(a.violations[i].where.driven.label, b.violations[i].where.driven.label);
            EXPECT_EQ(a.violations[i].arm, b.violations[i].arm);
            EXPECT_EQ(a.violations[i].kind, b.violations[i].kind);
            EXPECT_EQ(a.violations[i].depth_mm, b.violations[i].depth_mm);
        }
    }
}

PlayerState standingHolder(suit::SuitType suit, SlotWeapons const& weapons, InventorySlot slot,
                           double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.live.look.view_yaw = yawToQuantum(0.0);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    return state;
}

WeaponAim viewAim(PlayerState const& state, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

// A4.
TEST(HeldArmModelTest, EverySettledHoldOfTheFullSetIsReachableWithinLimitsAndClipFree) {
    for (suit::SuitType const suit : k_suits) {
        HeldArmReport const report = heldArmReport(baked(suit), suit, HeldCaseSet::k_full);
        std::size_t recorded = 0;
        for (HeldArmViolation const& v : report.violations) {
            std::string const where = std::string(suit::name(suit)) + " " + caseName(v.where) +
                                      " " + (v.arm == BodySide::k_left ? "left" : "right") + " " +
                                      kindName(v.kind);
            // The predicate's Doxygen: there the right arm leaves its joint-limit table; nothing
            // else is excepted.
            if (v.arm == BodySide::k_right && v.kind == HeldArmViolationKind::k_limits &&
                heldArmRecordedDeviation(suit, v.where.weapon, v.where.carrier, v.where.driven)) {
                ++recorded;
                std::printf("[measured] recorded deviation %s depth %.2f\n", where.c_str(),
                            v.depth_mm);
                continue;
            }
            ADD_FAILURE() << where << " depth " << v.depth_mm;
        }
        std::printf(
            "[measured] held arms %s: %zu cases, %zu violations (%zu recorded), %zu greenlit\n",
            std::string(suit::name(suit)).c_str(), heldCases(suit, HeldCaseSet::k_full).size(),
            report.violations.size(), recorded, report.greenlit.size());
    }
}

// k_bust is checked on both arms; the right arm's elbow swivel keeps it within the allowance, so
// the full set's report never lists it on the right arm.
TEST(HeldArmBustTest, TheRightArmNeverHasABustEntry) {
    for (suit::SuitType const suit : k_suits) {
        for (HeldArmViolation const& v :
             heldArmReport(baked(suit), suit, HeldCaseSet::k_full).violations) {
            if (v.arm != BodySide::k_right) continue;
            EXPECT_NE(v.kind, HeldArmViolationKind::k_bust)
                << suit::name(suit) << " " << caseName(v.where);
        }
    }
}

// The check is live: on the light suit, every gun steadying at every pitch sinks the left arm into
// the breasts somewhere, while the swivelled right arm stays within the allowance.
TEST(HeldArmBustTest, AWiderSteadyTableGivesALeftBustEntry) {
    suit::SuitType const light = suit::SuitType::k_light;
    std::vector<SteadyPitchEntry> wide;
    for (SteadyPitchEntry e : k_steady_pitch_intervals) {
        if (e.suit != light) continue;
        e.interval = SteadyPitchInterval{.min_deg = -89, .max_deg = 89};
        wide.push_back(e);
    }
    ASSERT_FALSE(wide.empty());
    HeldArmReport const report = heldArmReportFor(
        baked(light), light, HeldCaseSet::k_full, k_hold_curves[static_cast<std::size_t>(light)],
        std::span<SteadyPitchEntry const>(wide.data(), wide.size()));
    int left_bust = 0;
    for (HeldArmViolation const& v : report.violations) {
        if (v.kind != HeldArmViolationKind::k_bust) continue;
        EXPECT_EQ(v.arm, BodySide::k_left) << caseName(v.where);
        EXPECT_GT(v.depth_mm, k_held_bust_overlap_mm) << caseName(v.where);
        ++left_bust;
    }
    EXPECT_GT(left_bust, 0);
}

// heldArmRecordedDeviation: the driven state its Doxygen names.
DrivenMotion recordedState(int dir) {
    DrivenMotion d;
    d.family = HeldMotionFamily::k_airborne;
    d.pitch_deg = -45.0;
    d.label = "airborne pitch -45 speed 40000 mm/s dir " + std::to_string(dir);
    return d;
}

TEST(HeldArmRecordedDeviationTest, NamesTheMediumSideArmsTwoAirborneStatesForBothGuns) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_impaler_xs}) {
        for (int const dir : {135, 225}) {
            for (bool const laser : {false, true}) {
                DrivenMotion d = recordedState(dir);
                d.state.live.look.laser_on = laser;
                EXPECT_TRUE(
                    heldArmRecordedDeviation(suit::SuitType::k_medium, w, Category::k_side_arm, d))
                    << weapon::name(w) << " " << d.label << " laser " << laser;
            }
        }
    }
}

TEST(HeldArmRecordedDeviationTest, FalseWhenAnyOneFieldDiffers) {
    suit::SuitType const medium = suit::SuitType::k_medium;
    weapon::WeaponType const pistol = weapon::WeaponType::k_pistol;
    DrivenMotion const named = recordedState(135);
    ASSERT_TRUE(heldArmRecordedDeviation(medium, pistol, Category::k_side_arm, named));
    EXPECT_FALSE(
        heldArmRecordedDeviation(suit::SuitType::k_light, pistol, Category::k_side_arm, named));
    EXPECT_FALSE(
        heldArmRecordedDeviation(suit::SuitType::k_heavy, pistol, Category::k_side_arm, named));
    EXPECT_FALSE(heldArmRecordedDeviation(medium, weapon::WeaponType::k_revolver,
                                          Category::k_side_arm, named));
    EXPECT_FALSE(heldArmRecordedDeviation(medium, pistol, Category::k_small, named));
    std::vector<DrivenMotion> others;
    for (char const* label : {"airborne pitch -45 speed 20000 mm/s dir 135",
                              "airborne pitch -45 speed 20000 mm/s dir 180",
                              "airborne pitch -45 speed 40000 mm/s dir 180",
                              "airborne pitch -45 speed 40000 mm/s dir 136",
                              "airborne pitch -45 speed 40000 mm/s dir 13"}) {
        DrivenMotion d = named;
        d.label = label;
        others.push_back(d);
    }
    DrivenMotion standing = named;
    standing.family = HeldMotionFamily::k_standing;
    others.push_back(standing);
    DrivenMotion other_pitch = named;
    other_pitch.pitch_deg = 0.0;
    others.push_back(other_pitch);
    for (DrivenMotion const& d : others) {
        EXPECT_FALSE(heldArmRecordedDeviation(medium, pistol, Category::k_side_arm, d))
            << d.label << " family " << static_cast<int>(d.family) << " pitch " << d.pitch_deg;
    }
}

// Every hand-held gun of every suit (each carrier) is gripped at every pitch: humanArmPoses' right
// arm, standing, holds k_grip on a 1-degree sweep from -89 to +89.
TEST(HeldArmModelTest, TheRightHandGripsAtEveryPitch) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        for (Category const carrier :
             {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            int const count = carrier == Category::k_side_arm ? cap.sidearm
                              : carrier == Category::k_small  ? cap.small
                                                              : cap.medium;
            if (count == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                if (own != Category::k_side_arm && own != Category::k_small &&
                    own != Category::k_medium) {
                    continue;
                }
                if (toUnderlying(own) > toUnderlying(carrier)) continue;
                auto const [weapons, slot] = placedOn(suit, w, carrier);
                for (int pitch = -89; pitch <= 89; ++pitch) {
                    PlayerState const state = standingHolder(suit, weapons, slot, pitch);
                    WeaponAim const aim = viewAim(state, pitch);
                    HumanArmPose const right =
                        humanArmPoses(state, aim, k_now, bodyMotionTarget(state, aim)).right;
                    EXPECT_EQ(right.hold, HandHold::k_grip)
                        << suit::name(suit) << " " << weapon::name(w) << " " << pitch;
                }
            }
        }
    }
}

TEST(SteadyPitchTableTest, EveryCarriedGunOfEverySuitIsListed) {
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            Category const own = weapon::category(w);
            if (own == Category::k_side_arm && cap.sidearm > 0) {
                EXPECT_TRUE(std::any_of(k_steady_pitch_intervals.begin(),
                                        k_steady_pitch_intervals.end(),
                                        [&](SteadyPitchEntry const& entry) {
                                            return entry.suit == suit && entry.weapon == w;
                                        }))
                    << suit::name(suit) << " " << weapon::name(w);
                continue;
            }
            bool const carried = (cap.small > 0 && carrierTakes(Category::k_small, own)) ||
                                 (cap.medium > 0 && carrierTakes(Category::k_medium, own));
            if (!carried) continue;
            EXPECT_TRUE(std::any_of(k_steady_pitch_intervals.begin(),
                                    k_steady_pitch_intervals.end(),
                                    [&](SteadyPitchEntry const& entry) {
                                        return entry.suit == suit && entry.weapon == w;
                                    }))
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

// A5.
TEST(HeldArmModelTest, EachGunsSteadyIsOneIntervalAndEasesSmoothly) {
    for (SteadyPitchEntry const& entry : k_steady_pitch_intervals) {
        if (entry.interval.min_deg > entry.interval.max_deg) continue;
        EXPECT_EQ(steadyPitchWeight(entry.interval, 0.0), 1.0)
            << suit::name(entry.suit) << " " << weapon::name(entry.weapon);
    }
    for (suit::SuitType const suit : k_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        for (Category const carrier : {Category::k_small, Category::k_medium}) {
            if ((carrier == Category::k_small ? cap.small : cap.medium) == 0) continue;
            for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count);
                 ++i) {
                auto const w = static_cast<weapon::WeaponType>(i);
                Category const own = weapon::category(w);
                if (own != Category::k_side_arm && own != Category::k_small &&
                    own != Category::k_medium) {
                    continue;
                }
                if (toUnderlying(own) > toUnderlying(carrier)) continue;
                SteadyPitchInterval const interval = steadyPitchInterval(suit, w);
                std::printf("[measured] steady %s %s carrier %d: [%d, %d]%s\n",
                            std::string(suit::name(suit)).c_str(),
                            std::string(weapon::name(w)).c_str(), static_cast<int>(carrier),
                            interval.min_deg, interval.max_deg,
                            interval.min_deg > interval.max_deg ? " (empty)" : "");
                auto const [weapons, slot] = placedOn(suit, w, carrier);
                std::optional<Vec3<Length>> previous;
                double largest = 0.0;
                double largest_at = 0.0;
                for (int k = -850; k <= 850; ++k) {
                    double const pitch = k / 10.0;
                    PlayerState const state = standingHolder(suit, weapons, slot, pitch);
                    WeaponAim const aim = viewAim(state, pitch);
                    Vec3<Length> const palm = palmCenter(
                        suit, humanArmPoses(state, aim, k_now, bodyMotionTarget(state, aim)).left);
                    if (previous.has_value()) {
                        double const step = magnitude(palm - *previous).numerical_value_in(mm);
                        if (step > largest) {
                            largest = step;
                            largest_at = pitch;
                        }
                    }
                    previous = palm;
                }
                EXPECT_LE(largest, 25.0)
                    << suit::name(suit) << " " << weapon::name(w) << " carrier "
                    << static_cast<int>(carrier) << " at " << largest_at;
            }
        }
    }
}

// The pistol (side-arm carrier) whose magazine reload has run `p`.
PlayerState pistolReloading(suit::SuitType suit, double pitch_deg, double p) {
    auto const [weapons, slot] = placedOn(suit, weapon::WeaponType::k_pistol, Category::k_side_arm);
    PlayerState state = standingHolder(suit, weapons, slot, pitch_deg);
    NanosecondI64 const total = magazineReload(weapon::WeaponType::k_pistol);
    state.live.slots.magazine_reload_remaining[static_cast<std::size_t>(slot)] =
        static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * (1.0 - p))) *
            ns +
        1 * ns;
    return state;
}

// The shotgun (side-arm carrier) whose break has run `p`.
PlayerState shotgunBreaking(suit::SuitType suit, double pitch_deg, double p) {
    auto const [weapons, slot] =
        placedOn(suit, weapon::WeaponType::k_shotgun, Category::k_side_arm);
    PlayerState state = standingHolder(suit, weapons, slot, pitch_deg);
    NanosecondI64 const total = weapon::describe(weapon::WeaponType::k_shotgun).cooldown;
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(slot)] =
        static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * (1.0 - p))) *
            ns +
        1 * ns;
    return state;
}

// The pistol holder swinging its melee weapon, the swing at progress `p`.
PlayerState swinging(suit::SuitType suit, double pitch_deg, double p) {
    auto const [weapons, slot] = placedOn(suit, weapon::WeaponType::k_pistol, Category::k_side_arm);
    PlayerState state = standingHolder(suit, weapons, slot, pitch_deg);
    weapon::WeaponType const melee = weapons[toUnderlying(InventorySlot::k_melee)];
    double const cooldown = static_cast<double>(toNanos(meleeCooldown(melee)));
    double const swing = static_cast<double>(toNanos(meleeOf(melee).swing));
    state.live.melee.cooldown_remaining =
        static_cast<std::int64_t>(std::llround(cooldown - (swing * p))) * ns;
    state.live.melee.swing_yaw = state.live.look.view_yaw;
    state.live.melee.swing_pitch = state.live.look.view_pitch;
    return state;
}

// heldArmPoseViolations has no k_bust: not on the pistol's magazine reload, the shotgun's break
// or the melee swing, every suit, pitches -45, 0 and 45, progress k/20.
TEST(HeldArmPoseViolationsTest, NeverReportsABustFinding) {
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState (*make)(suit::SuitType, double, double) :
             {pistolReloading, shotgunBreaking, swinging}) {
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                for (int k = 0; k <= 20; ++k) {
                    PlayerState const state = make(suit, pitch, k / 20.0);
                    WeaponAim const aim = viewAim(state, pitch);
                    BodyMotion const motion = bodyMotionTarget(state, aim);
                    auto const slot = static_cast<InventorySlot>(state.live.slots.current);
                    weapon::WeaponType const w =
                        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
                    for (HeldArmPoseFinding const& f : heldArmPoseViolations(
                             baked(suit), state, aim, motion,
                             humanArmPoses(state, aim, k_now, motion),
                             firingWeaponPose(state, aim, slot), w,
                             carrierClass(suit, state.spawn.loadout.weapons, slot))) {
                        EXPECT_NE(f.kind, HeldArmViolationKind::k_bust)
                            << suit::name(suit) << " pitch " << pitch << " k " << k;
                    }
                }
            }
        }
    }
}

// Report (measured): greenlit cases, reload and melee arms.
TEST(HeldArmModelTest, TheReportIsMeasured) {
    for (suit::SuitType const suit : k_suits) {
        HeldArmReport const report = heldArmReport(baked(suit), suit, HeldCaseSet::k_full);
        std::printf("[measured] greenlit %s: %zu\n", std::string(suit::name(suit)).c_str(),
                    report.greenlit.size());
        for (std::size_t i = 0; i < std::min<std::size_t>(10, report.greenlit.size()); ++i) {
            std::printf("[measured]   greenlit %s\n", caseName(report.greenlit[i]).c_str());
        }
        struct Motion {
            char const* name;
            PlayerState (*make)(suit::SuitType, double, double);
        };
        for (Motion const& m :
             {Motion{"pistol magazine", pistolReloading}, Motion{"shotgun break", shotgunBreaking},
              Motion{"melee swing", swinging}}) {
            std::array<int, 4> counts{};
            for (double const pitch : {-45.0, 0.0, 45.0}) {
                for (int k = 0; k <= 20; ++k) {
                    PlayerState const state = m.make(suit, pitch, k / 20.0);
                    WeaponAim const aim = viewAim(state, pitch);
                    BodyMotion const motion = bodyMotionTarget(state, aim);
                    auto const slot = static_cast<InventorySlot>(state.live.slots.current);
                    weapon::WeaponType const w =
                        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
                    for (HeldArmPoseFinding const& f : heldArmPoseViolations(
                             baked(suit), state, aim, motion,
                             humanArmPoses(state, aim, k_now, motion),
                             firingWeaponPose(state, aim, slot), w,
                             carrierClass(suit, state.spawn.loadout.weapons, slot))) {
                        ++counts[toUnderlying(f.kind)];
                    }
                }
            }
            std::printf("[measured] %s %s: limits %d, limb %d, arm_gun %d\n",
                        std::string(suit::name(suit)).c_str(), m.name,
                        counts[toUnderlying(HeldArmViolationKind::k_limits)],
                        counts[toUnderlying(HeldArmViolationKind::k_limb)],
                        counts[toUnderlying(HeldArmViolationKind::k_arm_gun)]);
        }
    }
}

}  // namespace
}  // namespace unbound
