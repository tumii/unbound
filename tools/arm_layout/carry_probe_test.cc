/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The carry probe's contract from tools/arm_layout/carry_probe.hpp: the grid, the carry box (the
// identity is the held box, rigid with the chest over pitch, a pure drop and a pure tilt), the gap
// classes of `carryGaps` on crafted candidates, and the ranking `carryProbe` returns. Never asserts
// which candidate wins or any gap's value.

#include "tools/arm_layout/carry_probe.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// The hand carrier classes `suit` has, in side arm, small, medium order.
std::vector<Category> handCarriers(suit::SuitType suit) {
    auto const& cap = suit::describe(suit).capacity;
    std::vector<Category> out;
    if (cap.sidearm > 0) out.push_back(Category::k_side_arm);
    if (cap.small > 0) out.push_back(Category::k_small);
    if (cap.medium > 0) out.push_back(Category::k_medium);
    return out;
}

// The carrier's guns as `carryGaps` documents them: every side arm, small or medium weapon the
// carrier takes, ascending.
std::vector<weapon::WeaponType> carrierGuns(Category carrier) {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const c = weapon::category(w);
        if (c != Category::k_side_arm && c != Category::k_small && c != Category::k_medium) {
            continue;
        }
        if (carrierTakes(carrier, c)) out.push_back(w);
    }
    return out;
}

WeaponBoxPose heldBox(suit::SuitType suit, weapon::WeaponType w, Category carrier) {
    auto const [weapons, slot] = placedOn(suit, w, carrier);
    PlayerState state = armLayoutState(suit, 0.0);
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    return firingWeaponPose(state, armLayoutAim(suit, 0.0), slot);
}

BoneFrame chestBone(suit::SuitType suit, double pitch_deg) {
    return armLayoutTorso(suit, pitch_deg).bones[static_cast<std::size_t>(Bone::k_chest)];
}

void expectVecNear(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.y, b.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.z, b.z, 1e-6 * mm);
}

void expectDirNear(Vec3<double> const& a, Vec3<double> const& b, double tol = 1e-9) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

std::array<CarryWorst const*, 7> hardGaps(CarryGaps const& g) {
    return {&g.body, &g.orb, &g.robot_gun, &g.robot_arm, &g.hang, &g.stow, &g.reach};
}

// ---- carryGrid ----

TEST(CarryGrid, HoldsEveryCombinationOnceFollowOutermost) {
    std::vector<CarryCandidate> const grid = carryGrid();
    ASSERT_EQ(grid.size(), 1750U);
    std::set<double> follows;
    std::set<double> laterals;
    std::set<double> drops;
    std::set<double> backs;
    std::set<double> tilts;
    auto const key = [](CarryCandidate const& c) {
        return std::tuple(c.follow, c.lateral_mm, c.drop_mm, c.back_mm, c.tilt_deg);
    };
    std::set<std::tuple<double, double, double, double, double>> seen;
    for (CarryCandidate const& c : grid) {
        follows.insert(c.follow);
        laterals.insert(c.lateral_mm);
        drops.insert(c.drop_mm);
        backs.insert(c.back_mm);
        tilts.insert(c.tilt_deg);
        seen.insert(key(c));
    }
    EXPECT_EQ(follows, (std::set<double>{0, 0.5}));
    EXPECT_EQ(laterals, (std::set<double>{-100, -50, 0, 50, 100}));
    EXPECT_EQ(drops, (std::set<double>{50, 100, 150, 200, 250, 300, 350}));
    EXPECT_EQ(backs, (std::set<double>{0, 50, 100, 150, 200}));
    EXPECT_EQ(tilts, (std::set<double>{0, 15, 30, 45, 60}));
    EXPECT_EQ(seen.size(), 1750U);
    for (std::size_t i = 1; i < grid.size(); ++i) {
        EXPECT_LT(key(grid[i - 1]), key(grid[i])) << "index " << i;
    }
}

// ---- carryBox ----

TEST(CarryBox, IdentityAtPitchZeroIsTheHeldBox) {
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            weapon::WeaponType const w = carrierGuns(carrier).front();
            WeaponBoxPose const h0 = heldBox(suit, w, carrier);
            WeaponBoxPose const box = carryBox(suit, w, carrier, CarryCandidate{}, 0.0);
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " carrier " << static_cast<int>(carrier));
            EXPECT_QUANTITY_EQ(h0.center.x, box.center.x);
            EXPECT_QUANTITY_EQ(h0.center.y, box.center.y);
            EXPECT_QUANTITY_EQ(h0.center.z, box.center.z);
            expectDirNear(h0.forward, box.forward, 0.0);
            expectDirNear(h0.right, box.right, 0.0);
            expectDirNear(h0.up, box.up, 0.0);
            EXPECT_QUANTITY_EQ(h0.half_extents.x, box.half_extents.x);
            EXPECT_QUANTITY_EQ(h0.half_extents.y, box.half_extents.y);
            EXPECT_QUANTITY_EQ(h0.half_extents.z, box.half_extents.z);
        }
    }
}

// The box in the chest bone's own axes.
WeaponBoxPose inChest(WeaponBoxPose const& b, BoneFrame const& f) {
    auto const to_local = [&](Vec3<double> const& d) {
        return Vec3<double>{dot(f.right, d), dot(f.forward, d), dot(f.up, d)};
    };
    Vec3<Length> const r = b.center - f.origin;
    return WeaponBoxPose{.center = Vec3<Length>{dot(f.right, r), dot(f.forward, r), dot(f.up, r)},
                         .forward = to_local(b.forward),
                         .right = to_local(b.right),
                         .up = to_local(b.up),
                         .half_extents = b.half_extents};
}

TEST(CarryBox, RigidWithTheChestBoneOverPitchIncludingTheBounds) {
    CarryCandidate const candidate{.drop_mm = 250, .back_mm = 100, .tilt_deg = 40};
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            weapon::WeaponType const w = carrierGuns(carrier).back();
            WeaponBoxPose const h0 = heldBox(suit, w, carrier);
            WeaponBoxPose const rest =
                inChest(carryBox(suit, w, carrier, candidate, 0.0), chestBone(suit, 0.0));
            for (double const pitch : {-89.0, -45.0, 30.0, 89.0}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch);
                WeaponBoxPose const box = carryBox(suit, w, carrier, candidate, pitch);
                WeaponBoxPose const local = inChest(box, chestBone(suit, pitch));
                expectVecNear(rest.center, local.center);
                expectDirNear(rest.forward, local.forward);
                expectDirNear(rest.right, local.right);
                expectDirNear(rest.up, local.up);
                EXPECT_QUANTITY_EQ(h0.half_extents.x, box.half_extents.x);
                EXPECT_QUANTITY_EQ(h0.half_extents.y, box.half_extents.y);
                EXPECT_QUANTITY_EQ(h0.half_extents.z, box.half_extents.z);
            }
        }
    }
}

TEST(CarryBox, PureDropMovesStraightDownAlongTheChestUp) {
    for (suit::SuitType const suit : k_suits) {
        Category const carrier = handCarriers(suit).front();
        weapon::WeaponType const w = carrierGuns(carrier).front();
        WeaponBoxPose const h0 = heldBox(suit, w, carrier);
        Vec3<double> const up = chestBone(suit, 0.0).up;
        WeaponBoxPose const box = carryBox(suit, w, carrier, CarryCandidate{.drop_mm = 200}, 0.0);
        SCOPED_TRACE(suit::name(suit));
        expectVecNear(h0.center - up * (200.0 * mm), box.center);
        expectDirNear(h0.forward, box.forward);
        expectDirNear(h0.right, box.right);
        expectDirNear(h0.up, box.up);
    }
}

/// A turn about +x: the forwards' projections on the y-z plane are `tilt` apart; the held forward
/// is not exactly along y, so the 3D angle is at most `tilt`.
TEST(CarryBox, PureTiltTurnsMuzzleDownAboutTheGrip) {
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            weapon::WeaponType const w = carrierGuns(carrier).front();
            WeaponBoxPose const h0 = heldBox(suit, w, carrier);
            for (double const tilt : {20.0, 60.0}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " tilt " << tilt);
                WeaponBoxPose const box =
                    carryBox(suit, w, carrier, CarryCandidate{.tilt_deg = tilt}, 0.0);
                expectVecNear(gripPalmPoint(h0, w, suit, BodySide::k_right),
                              gripPalmPoint(box, w, suit, BodySide::k_right));
                double const angle = (std::atan2(h0.forward.z, h0.forward.y) -
                                      std::atan2(box.forward.z, box.forward.y)) *
                                     180.0 / std::numbers::pi;
                EXPECT_NEAR(angle, tilt, 1e-6);
                double const angle_3d =
                    std::acos(std::clamp(dot(h0.forward, box.forward), -1.0, 1.0)) * 180.0 /
                    std::numbers::pi;
                EXPECT_LE(angle_3d, tilt + 1e-6);
                EXPECT_NEAR(h0.forward.x, box.forward.x, 1e-6);
                EXPECT_LT(box.forward.z, h0.forward.z);
            }
        }
    }
}

TEST(CarryBox, PureLateralMovesAlongTheChestRight) {
    for (suit::SuitType const suit : k_suits) {
        Category const carrier = handCarriers(suit).front();
        weapon::WeaponType const w = carrierGuns(carrier).front();
        WeaponBoxPose const h0 = heldBox(suit, w, carrier);
        Vec3<double> const right = chestBone(suit, 0.0).right;
        for (double const lateral : {-100.0, 50.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " lateral " << lateral);
            WeaponBoxPose const box =
                carryBox(suit, w, carrier, CarryCandidate{.lateral_mm = lateral}, 0.0);
            expectVecNear(h0.center + right * (lateral * mm), box.center);
            expectDirNear(h0.forward, box.forward);
            expectDirNear(h0.right, box.right);
            expectDirNear(h0.up, box.up);
        }
    }
}

double angleDeg(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(a, b), -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

TEST(CarryBox, FollowTurnsHalfThePitchAboutTheGrip) {
    CarryCandidate const fixed{.drop_mm = 200, .back_mm = 50, .tilt_deg = 30, .lateral_mm = 50};
    CarryCandidate half = fixed;
    half.follow = 0.5;
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            weapon::WeaponType const w = carrierGuns(carrier).front();
            for (double const pitch : {-80.0, -40.0, 0.0, 30.0, 89.0}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " carrier " << static_cast<int>(carrier)
                             << " pitch " << pitch);
                WeaponBoxPose const a = carryBox(suit, w, carrier, fixed, pitch);
                WeaponBoxPose const b = carryBox(suit, w, carrier, half, pitch);
                expectVecNear(gripPalmPoint(a, w, suit, BodySide::k_right),
                              gripPalmPoint(b, w, suit, BodySide::k_right));
                // The turn is about the posed chest's right; the forward need not be square to
                // it, so compare the forwards' projections on the plane square to that axis
                // (signed, muzzle up for a positive pitch) and bound the 3D angle by the turn.
                Vec3<double> const axis = chestBone(suit, pitch).right;
                Vec3<double> const fa = a.forward - axis * dot(axis, a.forward);
                Vec3<double> const fb = b.forward - axis * dot(axis, b.forward);
                double const turned =
                    std::atan2(dot(axis, cross(fa, fb)), dot(fa, fb)) * 180.0 / std::numbers::pi;
                EXPECT_NEAR(turned, pitch / 2.0, 1e-6);
                EXPECT_LE(angleDeg(a.forward, b.forward), std::abs(pitch) / 2.0 + 1e-5);
                if (pitch == 0.0) {
                    expectVecNear(a.center, b.center);
                    expectDirNear(a.forward, b.forward);
                    expectDirNear(a.right, b.right);
                    expectDirNear(a.up, b.up);
                }
            }
        }
    }
}

// ---- carryGaps ----

constexpr std::array<I32, 1> k_pitch_zero{0};

TEST(CarryGaps, CentreInsideTheChestPenetratesTheBody) {
    for (suit::SuitType const suit : k_suits) {
        Category const carrier = handCarriers(suit).front();
        weapon::WeaponType const w = carrierGuns(carrier).front();
        PlayerState const state = armLayoutState(suit, 0.0);
        BodyPartPoses const parts = bodyPartPosesOn(state, armLayoutTorso(suit, 0.0));
        BodyPartPose const* chest = nullptr;
        for (std::size_t i = 0; i < parts.count; ++i) {
            if (parts.parts[i].kind == BodyPartKind::k_chest) chest = &parts.parts[i];
        }
        ASSERT_NE(chest, nullptr) << suit::name(suit);
        Vec3<Length> const held = carryBox(suit, w, carrier, CarryCandidate{}, 0.0).center;
        CarryCandidate const inside{.drop_mm = (held.z - chest->a.z).numerical_value_in(mm),
                                    .back_mm = (held.y - chest->a.y).numerical_value_in(mm),
                                    .tilt_deg = 0.0};
        CarryGaps const gaps = carryGaps(suit, carrier, inside, k_pitch_zero, false);
        EXPECT_LT(gaps.body.gap_mm, 0.0) << suit::name(suit);
        EXPECT_FALSE(gaps.passes()) << suit::name(suit);
        EXPECT_GT(gaps.failing_guns, 0) << suit::name(suit);
    }
}

TEST(CarryGaps, FarBelowTheFeetClearsEverythingButReachAndView) {
    constexpr std::array<I32, 3> k_pitches{-45, 0, 45};
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " carrier " << static_cast<int>(carrier));
            CarryGaps const gaps =
                carryGaps(suit, carrier, CarryCandidate{.drop_mm = 3000}, k_pitches, false);
            EXPECT_GT(gaps.body.gap_mm, 0.0);
            EXPECT_GT(gaps.orb.gap_mm, 0.0);
            EXPECT_GT(gaps.robot_gun.gap_mm, 0.0);
            EXPECT_GT(gaps.robot_arm.gap_mm, 0.0);
            EXPECT_GT(gaps.stow.gap_mm, 0.0);
            EXPECT_LT(gaps.reach.gap_mm, 0.0);
            EXPECT_FALSE(gaps.visible);
            EXPECT_FALSE(gaps.passes());
            int const n = static_cast<int>(carrierGuns(carrier).size());
            EXPECT_EQ(gaps.guns, n);
            EXPECT_EQ(gaps.failing_guns, n);
            EXPECT_EQ(gaps.unseen_guns, n);
        }
    }
}

/// The identity carry is the held box (`carryBox`), which sits in front of the eye at pitch 0.
TEST(CarryGaps, HeldBoxIsVisibleAndCoversPartOfTheScreen) {
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            CarryGaps const gaps = carryGaps(suit, carrier, CarryCandidate{}, k_pitch_zero, false);
            EXPECT_TRUE(gaps.visible) << suit::name(suit) << " " << static_cast<int>(carrier);
            EXPECT_EQ(gaps.unseen_guns, 0) << suit::name(suit);
            EXPECT_GT(gaps.screen_share, 0.0) << suit::name(suit);
            EXPECT_LE(gaps.screen_share, 1.0) << suit::name(suit);
        }
    }
}

/// A carry 3 m below the chest lies below the 45-degree lower edge of the pitch-0 frustum, so no
/// pixel ray hits it, and it covers no more of the screen than the held box.
TEST(CarryGaps, FarBelowCoversNoScreen) {
    for (suit::SuitType const suit : k_suits) {
        Category const carrier = handCarriers(suit).front();
        CarryGaps const held = carryGaps(suit, carrier, CarryCandidate{}, k_pitch_zero, false);
        CarryGaps const far =
            carryGaps(suit, carrier, CarryCandidate{.drop_mm = 3000}, k_pitch_zero, false);
        EXPECT_EQ(far.screen_share, 0.0) << suit::name(suit);
        EXPECT_LE(far.screen_share, held.screen_share) << suit::name(suit);
    }
}

TEST(CarryGaps, NoHangGapWithoutALargeCarrier) {
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_medium}) {
        for (Category const carrier : handCarriers(suit)) {
            CarryGaps const gaps =
                carryGaps(suit, carrier, carryGrid().front(), k_arm_ready_pitches, false);
            EXPECT_TRUE(std::isinf(gaps.hang.gap_mm) && gaps.hang.gap_mm > 0.0)
                << suit::name(suit) << " " << gaps.hang.gap_mm;
        }
    }
}

TEST(CarryGaps, WorstCaseComesFromTheGivenPitchesAndTheCarriersGuns) {
    constexpr std::array<I32, 3> k_pitches{-60, 15, 75};
    CarryCandidate const candidate{.drop_mm = 200, .back_mm = 50, .tilt_deg = 30};
    for (suit::SuitType const suit : k_suits) {
        for (Category const carrier : handCarriers(suit)) {
            std::vector<weapon::WeaponType> const guns = carrierGuns(carrier);
            CarryGaps const gaps = carryGaps(suit, carrier, candidate, k_pitches, false);
            EXPECT_EQ(gaps.guns, static_cast<int>(guns.size()));
            for (CarryWorst const* worst : hardGaps(gaps)) {
                if (std::isinf(worst->gap_mm)) continue;
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " gap " << worst->gap_mm);
                EXPECT_NE(std::ranges::find(k_pitches, worst->pitch_deg), k_pitches.end())
                    << worst->pitch_deg;
                EXPECT_NE(std::ranges::find(guns, worst->weapon), guns.end());
            }
        }
    }
}

TEST(CarryGaps, MinHardIsTheSmallestOfTheSeven) {
    for (suit::SuitType const suit : k_suits) {
        Category const carrier = handCarriers(suit).back();
        for (CarryCandidate const candidate :
             {CarryCandidate{.drop_mm = 150, .back_mm = 0, .tilt_deg = 20},
              CarryCandidate{.drop_mm = 350, .back_mm = 200, .tilt_deg = 60},
              CarryCandidate{.drop_mm = 3000}}) {
            CarryGaps const gaps = carryGaps(suit, carrier, candidate, k_pitch_zero, false);
            double smallest = gaps.body.gap_mm;
            bool all_clear = true;
            for (CarryWorst const* worst : hardGaps(gaps)) {
                smallest = std::min(smallest, worst->gap_mm);
                all_clear = all_clear && worst->gap_mm >= 0.0;
            }
            EXPECT_EQ(gaps.minHardMm(), smallest) << suit::name(suit);
            EXPECT_EQ(gaps.passes(), all_clear) << suit::name(suit);
        }
    }
}

// ---- carryProbe ranking ----

constexpr std::array<suit::SuitType, 1> k_light_only{suit::SuitType::k_light};

std::vector<CarryRanked> const& lightProbe(int threads) {
    static std::vector<CarryRanked> const k_one = carryProbe(k_light_only, 1);
    static std::vector<CarryRanked> const k_four = carryProbe(k_light_only, 4);
    return threads == 1 ? k_one : k_four;
}

auto rankKey(CarryRanked const& r) {
    return std::tuple(r.failing_pairs, r.unseen_pairs, r.failing_pairs_out, r.max_share,
                      -r.min_hard_mm, r.candidate.follow, r.candidate.lateral_mm,
                      r.candidate.drop_mm, r.candidate.back_mm, r.candidate.tilt_deg);
}

TEST(CarryProbe, SortedByThePlanKeys) {
    std::vector<CarryRanked> const& ranked = lightProbe(4);
    for (std::size_t i = 1; i < ranked.size(); ++i) {
        EXPECT_LT(rankKey(ranked[i - 1]), rankKey(ranked[i])) << "index " << i;
    }
}

TEST(CarryProbe, HoldsTheTenBestForOneSuitWithGapsPerCarrier) {
    std::vector<CarryRanked> const& ranked = lightProbe(4);
    EXPECT_GE(ranked.size(), 10U);
    std::vector<Category> const carriers = handCarriers(suit::SuitType::k_light);
    for (CarryRanked const& r : ranked) {
        ASSERT_EQ(r.gaps.size(), carriers.size());
        for (std::size_t i = 0; i < carriers.size(); ++i) {
            EXPECT_EQ(r.gaps[i].first.first, suit::SuitType::k_light);
            EXPECT_EQ(r.gaps[i].first.second, carriers[i]);
        }
    }
}

void expectSameWorst(CarryWorst const& a, CarryWorst const& b) {
    EXPECT_EQ(a.gap_mm, b.gap_mm);
    EXPECT_EQ(a.weapon, b.weapon);
    EXPECT_EQ(a.robot, b.robot);
    EXPECT_EQ(a.tau, b.tau);
    EXPECT_EQ(a.pitch_deg, b.pitch_deg);
}

TEST(CarryProbe, IndependentOfThreadCount) {
    std::vector<CarryRanked> const& one = lightProbe(1);
    std::vector<CarryRanked> const& four = lightProbe(4);
    ASSERT_EQ(one.size(), four.size());
    for (std::size_t i = 0; i < one.size(); ++i) {
        SCOPED_TRACE(::testing::Message() << "index " << i);
        EXPECT_EQ(rankKey(one[i]), rankKey(four[i]));
        ASSERT_EQ(one[i].gaps.size(), four[i].gaps.size());
        for (std::size_t k = 0; k < one[i].gaps.size(); ++k) {
            CarryGaps const& a = one[i].gaps[k].second;
            CarryGaps const& b = four[i].gaps[k].second;
            EXPECT_EQ(one[i].gaps[k].first, four[i].gaps[k].first);
            for (std::size_t g = 0; g < 7; ++g) expectSameWorst(*hardGaps(a)[g], *hardGaps(b)[g]);
            EXPECT_EQ(a.visible, b.visible);
            EXPECT_EQ(a.screen_share, b.screen_share);
            EXPECT_EQ(a.failing_guns, b.failing_guns);
            EXPECT_EQ(a.unseen_guns, b.unseen_guns);
        }
    }
}

using PairGaps = std::vector<std::pair<std::pair<suit::SuitType, Category>, CarryGaps>>;

TEST(CarryProbe, InBandWorstCasesInsideTheFireBandOutOfBandOutside) {
    for (CarryRanked const& r : lightProbe(4)) {
        ASSERT_EQ(r.gaps_out.size(), r.gaps.size());
        for (std::size_t k = 0; k < r.gaps.size(); ++k) {
            EXPECT_EQ(r.gaps[k].first, r.gaps_out[k].first);
            for (CarryWorst const* worst : hardGaps(r.gaps[k].second)) {
                if (std::isinf(worst->gap_mm)) continue;
                EXPECT_LE(std::abs(worst->pitch_deg), k_arm_fire_band_deg);
            }
            for (CarryWorst const* worst : hardGaps(r.gaps_out[k].second)) {
                if (std::isinf(worst->gap_mm)) continue;
                EXPECT_GT(std::abs(worst->pitch_deg), k_arm_fire_band_deg);
            }
        }
    }
}

double smallestHard(PairGaps const& gaps) {
    double out = std::numeric_limits<double>::infinity();
    for (auto const& entry : gaps) out = std::min(out, entry.second.minHardMm());
    return out;
}

TEST(CarryProbe, MinHardKeysAreTheSmallestGapOfTheirBand) {
    for (CarryRanked const& r : lightProbe(4)) {
        EXPECT_EQ(r.min_hard_mm, smallestHard(r.gaps));
        EXPECT_EQ(r.min_hard_mm_out, smallestHard(r.gaps_out));
        if (r.min_hard_mm_out >= 0.0) EXPECT_EQ(r.failing_pairs_out, 0);
        if (r.min_hard_mm >= 0.0) EXPECT_EQ(r.failing_pairs, 0);
    }
}

std::string lightReport() {
    std::vector<CarryRanked> const& ranked = lightProbe(4);
    char* data = nullptr;
    std::size_t size = 0;
    std::FILE* f = open_memstream(&data, &size);
    if (f == nullptr) return {};
    printCarryReport(f, k_light_only, ranked, 1.0, 2.0);
    std::fclose(f);
    std::string text(data, size);
    std::free(data);
    return text;
}

// The line starting with `prefix`, empty when none.
std::string lineStarting(std::string const& text, std::string const& prefix) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind(prefix, 0) == 0) return line;
    }
    return {};
}

// The integer following ` <key> ` in a rank line, -1 when absent.
int rankField(std::string const& line, std::string const& key) {
    std::size_t const at = line.find(" " + key + " ");
    if (at == std::string::npos) return -1;
    return std::stoi(line.substr(at + key.size() + 2));
}

TEST(CarryReport, ClearAtEveryPitchEntryHasNoFailingPairs) {
    std::string const line = lineStarting(lightReport(), "best clear at every pitch");
    ASSERT_FALSE(line.empty());
    if (line.find("none") != std::string::npos && line.find("drop") == std::string::npos) return;
    EXPECT_EQ(rankField(line, "fail"), 0) << line;
    EXPECT_EQ(rankField(line, "fail_out"), 0) << line;
}

TEST(CarryReport, VisibleEntryHasNoUnseenPairs) {
    std::string const line = lineStarting(lightReport(), "best visible");
    ASSERT_FALSE(line.empty());
    if (line.find("none") != std::string::npos && line.find("drop") == std::string::npos) return;
    EXPECT_EQ(rankField(line, "unseen"), 0) << line;
}

TEST(CarryReport, IdentityLineShowsTheHeldPoseVisible) {
    std::string const line = lineStarting(lightReport(), "identity:");
    ASSERT_FALSE(line.empty());
    EXPECT_NE(line.find("visible yes"), std::string::npos) << line;
}

/// Crafted entries (copies of probe entries with their keys rewritten so none qualifies): the
/// clear and visible lines read `none`.
TEST(CarryReport, ClearAndVisibleLinesNoneWhenNoEntryQualifies) {
    std::vector<CarryRanked> crafted(lightProbe(4).begin(), lightProbe(4).begin() + 3);
    for (CarryRanked& r : crafted) {
        r.failing_pairs = 1;
        r.failing_pairs_out = 1;
        r.unseen_pairs = 1;
    }
    auto const report = [](std::vector<CarryRanked> const& ranked) {
        char* data = nullptr;
        std::size_t size = 0;
        std::FILE* f = open_memstream(&data, &size);
        printCarryReport(f, k_light_only, ranked, 1.0, 2.0);
        std::fclose(f);
        std::string text(data, size);
        std::free(data);
        return text;
    };
    std::string const none = report(crafted);
    EXPECT_NE(lineStarting(none, "best clear at every pitch").find("none"), std::string::npos);
    EXPECT_NE(lineStarting(none, "best visible").find("none"), std::string::npos);
}

// The text of a rank line after its `<label>: `.
std::string afterLabel(std::string const& line) {
    std::size_t const at = line.find(": ");
    return at == std::string::npos ? std::string{} : line.substr(at + 2);
}

/// Printed keys come from `gaps`/`gaps_out`, so rewritten fields leave them unchanged; the clear
/// and visible picks follow the fields.
TEST(CarryReport, PrintedKeysFromTheGapsPicksFromTheFields) {
    std::vector<CarryRanked> const& probe = lightProbe(4);
    ASSERT_GE(probe.size(), 3U);
    std::vector<CarryRanked> crafted(probe.begin(), probe.begin() + 3);
    for (CarryRanked& r : crafted) {
        r.failing_pairs = 1;
        r.failing_pairs_out = 1;
        r.unseen_pairs = 1;
    }
    crafted[2].failing_pairs = 0;
    crafted[2].failing_pairs_out = 0;
    crafted[1].unseen_pairs = 0;
    char* data = nullptr;
    std::size_t size = 0;
    std::FILE* f = open_memstream(&data, &size);
    ASSERT_NE(f, nullptr);
    printCarryReport(f, k_light_only, crafted, 1.0, 2.0);
    std::fclose(f);
    std::string const text(data, size);
    std::free(data);
    for (int i = 0; i < 3; ++i) {
        std::string const line = lineStarting(text, "shared rank " + std::to_string(i + 1) + ":");
        EXPECT_EQ(rankField(line, "fail"), probe[i].failing_pairs) << line;
        EXPECT_EQ(rankField(line, "fail_out"), probe[i].failing_pairs_out) << line;
        EXPECT_EQ(rankField(line, "unseen"), probe[i].unseen_pairs) << line;
    }
    EXPECT_EQ(afterLabel(lineStarting(text, "best clear at every pitch")),
              afterLabel(lineStarting(text, "shared rank 3:")));
    EXPECT_EQ(afterLabel(lineStarting(text, "best visible")),
              afterLabel(lineStarting(text, "shared rank 2:")));
}

}  // namespace
}  // namespace unbound::tools
