/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The side arms' reloads: the pistol magazine's path and palm (detail::pistolMagazineTravel,
// pistolMagazineCenter, pistolMagazineHand), the revolver's drum swap (revolverDrumSeat,
// revolverOldDrumCenter, revolverNewDrumCenter, revolverDrumHand) in reload_hand.hpp, the loose
// parts drawn apart from the gun (looseReloadParts in weapon_motion.hpp) and the left hand's
// k_reload hold on them (humanArmPoses). Tuning lengths are read from their named constants.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/reload_hand.hpp"
#include "src/unbound/animation/reload_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/drawn_weapon_parts.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<WeaponType, 2> k_side_arms = {WeaponType::k_pistol, WeaponType::k_revolver};

constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;
constexpr std::size_t k_index = static_cast<std::size_t>(k_slot);

double radOf(double deg) { return deg * std::numbers::pi / 180.0; }

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(expected.x, actual.x, 1e-9);
    EXPECT_NEAR(expected.y, actual.y, 1e-9);
    EXPECT_NEAR(expected.z, actual.z, 1e-9);
}

NanosecondI64 scaled(NanosecondI64 total, double fraction) {
    return static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * fraction)) *
           ns;
}

// `suit` with only `held` in the first weapon slot (current, no switch) and a sword.
PlayerState holding(suit::SuitType suit, WeaponType held) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        WeaponType::k_sword;
    state.spawn.loadout.weapons[k_index] = held;
    state.live.slots.magazine_rounds[k_index] = magazineRounds(held);
    state.live.slots.current = static_cast<std::uint8_t>(k_slot);
    return state;
}

// A side arm whose magazine reload has run `p` of `magazineReload(w)`.
PlayerState reloadingAt(suit::SuitType suit, WeaponType w, double p) {
    PlayerState state = holding(suit, w);
    state.live.slots.magazine_rounds[k_index] = 0;
    state.live.slots.magazine_reload_remaining[k_index] = scaled(magazineReload(w), 1.0 - p);
    return state;
}

PlayerState withoutReload(PlayerState state) {
    for (NanosecondI64& r : state.live.slots.magazine_reload_remaining) r = 0 * ns;
    return state;
}

WeaponAim aimAt(PlayerState const& state, double elev_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.7, radOf(elev_deg));
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

// A tilted, off-origin envelope of `w` with an orthonormal basis.
WeaponBoxPose tilted(WeaponType w) {
    Vec3<double> const forward = normalized(Vec3<double>{1.0, 2.0, 0.5});
    Vec3<double> const right = normalized(cross(forward, Vec3<double>{0.0, 0.0, 1.0}));
    return WeaponBoxPose{Vec3<Length>{300.0 * mm, -120.0 * mm, 1400.0 * mm}, forward, right,
                         cross(right, forward), weaponFrameVec(weaponBoxHalfExtents(w))};
}

// A level envelope of `w` (up is world +z).
WeaponBoxPose level(WeaponType w) {
    Vec3<double> const forward{0.6, 0.8, 0.0};
    Vec3<double> const right = cross(forward, Vec3<double>{0.0, 0.0, 1.0});
    return WeaponBoxPose{Vec3<Length>{-50.0 * mm, 400.0 * mm, 1300.0 * mm}, forward, right,
                         Vec3<double>{0.0, 0.0, 1.0}, weaponFrameVec(weaponBoxHalfExtents(w))};
}

// --- pistol magazine ---

Vec3<Length> magazineSeat(WeaponBoxPose const& box) {
    return triggerGripPoint(box, WeaponType::k_pistol) -
           box.up * MilliMeterF64{k_pistol_magazine_seat_drop};
}

TEST(PistolMagazineTravelTest, IsTheClosedFistsDepthPlusTheClearance) {
    for (suit::SuitType const suit : k_suits) {
        HandGeometry const& hand = suitHand(suit);
        EXPECT_QUANTITY_NEAR(
            MilliMeterF64{hand.grip_span + hand.palm_half.right} + k_pistol_magazine_clearance,
            detail::pistolMagazineTravel(suit), k_tol)
            << suit::name(suit);
    }
}

// The magazine out at its turn clears the posed right hand under the grip at level aim.
TEST(PistolMagazineTravelTest, ExceedsThePosedRightHandsDepthBelowTheGunsBottomFace) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = holding(suit, WeaponType::k_pistol);
        WeaponAim const aim = aimAt(state, 0.0);
        WeaponBoxPose const gun = heldWeaponPose(state, aim);
        Vec3<Length> const bottom = gun.center - gun.up * gun.half_extents.y;
        Length depth = 0.0 * mm;
        for (WeaponBoxPose const& b : humanHandPoses(state, aim, k_now).right.parts) {
            for (int i = 0; i < 8; ++i) {
                Vec3<Length> const corner =
                    b.center + b.right * (((i & 1) != 0 ? 1.0 : -1.0) * b.half_extents.x) +
                    b.up * (((i & 2) != 0 ? 1.0 : -1.0) * b.half_extents.y) +
                    b.forward * (((i & 4) != 0 ? 1.0 : -1.0) * b.half_extents.z);
                depth = std::max(depth, Length{-dot(corner - bottom, gun.up)});
            }
        }
        EXPECT_GT(detail::pistolMagazineTravel(suit), depth) << suit::name(suit);
    }
}

TEST(PistolMagazineCenterTest, StartsSeatedIsFullyOutAtTheTurnAndIsSeatedFromPointEight) {
    WeaponBoxPose const box = tilted(WeaponType::k_pistol);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Vec3<Length> const s = magazineSeat(box);
        Length const t = detail::pistolMagazineTravel(suit);
        for (double const p : {-0.5, 0.0}) {
            std::optional<Vec3<Length>> const c = detail::pistolMagazineCenter(box, suit, p);
            ASSERT_TRUE(c.has_value()) << p;
            expectVecNear(s, *c, k_tol);
        }
        std::optional<Vec3<Length>> const out = detail::pistolMagazineCenter(box, suit, 0.4);
        ASSERT_TRUE(out.has_value());
        expectVecNear(s - box.up * t, *out, k_tol);
        EXPECT_FALSE(detail::pistolMagazineCenter(box, suit, 0.8).has_value());
        EXPECT_FALSE(detail::pistolMagazineCenter(box, suit, 0.9).has_value());
    }
}

// On [0, 0.8) the magazine moves on the seat's -up line, out until 0.4 and back in after, with no
// step larger than its speed allows.
TEST(PistolMagazineCenterTest, SlidesOutAndBackOnTheGripLineContinuously) {
    WeaponBoxPose const box = tilted(WeaponType::k_pistol);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Vec3<Length> const s = magazineSeat(box);
        Length const t = detail::pistolMagazineTravel(suit);
        Length const max_step = (t * (1e-4 / 0.4)) + k_tol;
        std::optional<Vec3<Length>> previous;
        Length previous_depth = 0.0 * mm;
        for (int i = 0; i < 8000; ++i) {
            double const p = i * 1e-4;
            std::optional<Vec3<Length>> const c = detail::pistolMagazineCenter(box, suit, p);
            ASSERT_TRUE(c.has_value()) << p;
            EXPECT_LT(magnitude(cross(*c - s, box.up)), k_tol) << p;
            Length const depth = dot(s - *c, box.up);
            EXPECT_GE(depth, -k_tol) << p;
            if (previous.has_value()) {
                EXPECT_LE(magnitude(*c - *previous), max_step) << p;
                if (p <= 0.4 + 1e-12) {
                    EXPECT_GT(depth, previous_depth) << p;
                } else {
                    EXPECT_LT(depth, previous_depth) << p;
                }
            }
            previous = c;
            previous_depth = depth;
        }
    }
}

TEST(PistolMagazineHandTest, ThePalmCarriesTheMagazinesBottomFaceAndStopsShortOfTheSeat) {
    for (WeaponBoxPose const& box : {tilted(WeaponType::k_pistol), level(WeaponType::k_pistol)}) {
        for (suit::SuitType const suit : k_suits) {
            Length const c = MilliMeterF64{suitHand(suit).palm_half.up};
            Vec3<Length> const s = magazineSeat(box);
            Vec3<Length> const stop =
                s - box.up * (k_pistol_magazine_hand_gap +
                              MilliMeterF64{k_pistol_magazine_half_extents.up} + c);
            int carried = 0;
            int stopped = 0;
            for (int i = 0; i <= 100; ++i) {
                double const p = i / 100.0;
                SCOPED_TRACE(std::string(suit::name(suit)) + " p " + std::to_string(p));
                detail::HandTarget const hand = detail::pistolMagazineHand(box, suit, p);
                expectDirNear(box.forward, hand.forward);
                expectDirNear(box.up * -1.0, hand.up);
                EXPECT_EQ(hand.grip, HandGrip::k_open);
                std::optional<Vec3<Length>> const mag = detail::pistolMagazineCenter(box, suit, p);
                Length const depth =
                    mag.has_value() ? Length{dot(s - *mag, box.up)} : Length{0.0 * mm};
                if (mag.has_value() && depth >= k_pistol_magazine_hand_gap) {
                    ++carried;
                    expectVecNear(*mag - box.up * MilliMeterF64{k_pistol_magazine_half_extents.up},
                                  hand.palm + box.up * c, k_tol);
                } else {
                    ++stopped;
                    expectVecNear(stop, hand.palm, k_tol);
                }
            }
            EXPECT_GT(carried, 0);
            EXPECT_GT(stopped, 0);
        }
    }
}

// --- revolver drum ---

Length drumTravel() {
    return MilliMeterF64{k_revolver_frame_half_width} + MilliMeterF64{k_revolver_drum_radius} +
           k_revolver_drum_clearance;
}

TEST(RevolverDrumSeatTest, IsTheCentreOfThePosedDrumPart) {
    for (WeaponBoxPose const& box :
         {tilted(WeaponType::k_revolver), level(WeaponType::k_revolver)}) {
        WeaponPartPoses const posed = weaponPartPoses(box, WeaponType::k_revolver, 0.0, 0.0, 0.0,
                                                      WeaponCategoryType::k_side_arm);
        ASSERT_GT(posed.count, 5U);
        expectVecNear(posed.parts[4].pose.center, detail::revolverDrumSeat(box), k_tol);
    }
}

TEST(RevolverOldDrumCenterTest, SwingsOutRightThenFallsAndIsGoneFromPointFour) {
    WeaponBoxPose const box = level(WeaponType::k_revolver);
    Vec3<Length> const s = detail::revolverDrumSeat(box);
    std::optional<Vec3<Length>> const start = detail::revolverOldDrumCenter(box, 0.0);
    ASSERT_TRUE(start.has_value());
    expectVecNear(s, *start, k_tol);
    std::optional<Vec3<Length>> const out = detail::revolverOldDrumCenter(box, 0.2);
    std::optional<Vec3<Length>> const before = detail::revolverOldDrumCenter(box, 0.2 - 1e-9);
    ASSERT_TRUE(out.has_value());
    ASSERT_TRUE(before.has_value());
    expectVecNear(s + box.right * drumTravel(), *out, k_tol);
    expectVecNear(*out, *before, 1e-4 * mm);
    for (double const p : {0.25, 0.3, 0.39}) {
        std::optional<Vec3<Length>> const c = detail::revolverOldDrumCenter(box, p);
        ASSERT_TRUE(c.has_value()) << p;
        EXPECT_LT(c->z, s.z) << p;
    }
    for (double const p : {0.4, 0.5, 0.8, 0.95}) {
        EXPECT_FALSE(detail::revolverOldDrumCenter(box, p).has_value()) << p;
    }
}

TEST(RevolverNewDrumCenterTest, IsFetchedFromTheLeftAndTendsToTheSeat) {
    for (WeaponBoxPose const& box :
         {tilted(WeaponType::k_revolver), level(WeaponType::k_revolver)}) {
        Vec3<Length> const s = detail::revolverDrumSeat(box);
        for (double const p : {0.0, 0.2, 0.4 - 1e-9, 0.8, 0.9}) {
            EXPECT_FALSE(detail::revolverNewDrumCenter(box, p).has_value()) << p;
        }
        std::optional<Vec3<Length>> const d = detail::revolverNewDrumCenter(box, 0.4);
        std::optional<Vec3<Length>> const a = detail::revolverNewDrumCenter(box, 0.6);
        ASSERT_TRUE(d.has_value());
        ASSERT_TRUE(a.has_value());
        expectVecNear(s - box.right * drumTravel(), *a, k_tol);
        expectVecNear(*a - box.right * k_revolver_drum_fetch, *d, k_tol);
        EXPECT_QUANTITY_NEAR(drumTravel(), magnitude(*a - s), k_tol);
        EXPECT_QUANTITY_NEAR(Length{k_revolver_drum_fetch}, magnitude(*d - *a), k_tol);
        std::optional<Vec3<Length>> const last = detail::revolverNewDrumCenter(box, 0.8 - 1e-9);
        ASSERT_TRUE(last.has_value());
        expectVecNear(s, *last, 1e-4 * mm);
    }
}

TEST(RevolverDrumHandTest, ThePalmTouchesTheDrumsLeftSideAndCarriesTheNewDrum) {
    for (WeaponBoxPose const& box :
         {tilted(WeaponType::k_revolver), level(WeaponType::k_revolver)}) {
        Vec3<Length> const s = detail::revolverDrumSeat(box);
        Vec3<Length> const a = s - box.right * drumTravel();
        Length const r = MilliMeterF64{k_revolver_drum_radius};
        for (suit::SuitType const suit : k_suits) {
            Length const c = MilliMeterF64{suitHand(suit).palm_half.up};
            for (int i = -5; i <= 100; ++i) {
                double const p = i / 100.0;
                SCOPED_TRACE(std::string(suit::name(suit)) + " p " + std::to_string(p));
                detail::HandTarget const hand = detail::revolverDrumHand(box, suit, p);
                expectDirNear(box.forward, hand.forward);
                expectDirNear(box.right * -1.0, hand.up);
                EXPECT_EQ(hand.grip, HandGrip::k_open);
                Vec3<Length> const carry = hand.palm + box.right * (r + c);
                if (p < 0.2) expectVecNear(a, carry, k_tol);
                if (std::optional<Vec3<Length>> const drum =
                        detail::revolverNewDrumCenter(box, p)) {
                    expectVecNear(*drum, carry, k_tol);
                    expectVecNear(*drum - box.right * r, hand.palm + box.right * c, k_tol);
                }
            }
            for (double const edge : {0.2, 0.4, 0.6, 0.8}) {
                expectVecNear(detail::revolverDrumHand(box, suit, edge - 1e-9).palm,
                              detail::revolverDrumHand(box, suit, edge).palm, 1e-4 * mm);
            }
        }
    }
}

// --- reloadMotion for the revolver ---

TEST(ReloadMotionDrumTest, ARevolverRemainingAboveItsReloadIsClampedToZero) {
    std::optional<ReloadMotion> const motion =
        reloadMotion(reloadingAt(suit::SuitType::k_medium, WeaponType::k_revolver, -1.0), k_now);
    ASSERT_TRUE(motion.has_value());
    EXPECT_EQ(motion->kind, ReloadKind::k_revolver_drum);
    EXPECT_EQ(motion->progress, 0.0);
}

// --- looseReloadParts ---

TEST(LooseReloadPartsDrumTest, CountsOneMagazineOrOneDrumBeforePointEight) {
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {0.0, 0.1, 0.3, 0.5, 0.7, 0.79}) {
            PlayerState const pistol = reloadingAt(suit, WeaponType::k_pistol, p);
            EXPECT_EQ(looseReloadParts(pistol, aimAt(pistol, 0.0), k_now).count, 1U) << p;
            PlayerState const revolver = reloadingAt(suit, WeaponType::k_revolver, p);
            EXPECT_EQ(looseReloadParts(revolver, aimAt(revolver, 0.0), k_now).count, 1U) << p;
        }
        for (double const p : {0.8, 0.9}) {
            PlayerState const revolver = reloadingAt(suit, WeaponType::k_revolver, p);
            EXPECT_EQ(looseReloadParts(revolver, aimAt(revolver, 0.0), k_now).count, 0U) << p;
        }
        PlayerState const idle = holding(suit, WeaponType::k_revolver);
        EXPECT_EQ(looseReloadParts(idle, aimAt(idle, 0.0), k_now).count, 0U);
    }
}

// The loose drum is the seated drum, moved by one shift.
TEST(LooseReloadPartsDrumTest, TheDrumIsATranslatedCopyOfTheSeatedDrum) {
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {0.0, 0.1, 0.3, 0.5, 0.7}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " p " + std::to_string(p));
            PlayerState const state = reloadingAt(suit, WeaponType::k_revolver, p);
            WeaponAim const aim = aimAt(state, 0.0);
            WeaponBoxPose const gun = heldWeaponPose(state, reloadHoldAim(state, aim, k_now));
            WeaponPartPoses const seated = weaponPartPoses(gun, WeaponType::k_revolver, 0.0, 0.0,
                                                           0.0, WeaponCategoryType::k_side_arm);
            WeaponPartPoses const loose = looseReloadParts(state, aim, k_now);
            ASSERT_EQ(loose.count, 1U);
            std::optional<Vec3<Length>> const old_drum = detail::revolverOldDrumCenter(gun, p);
            Vec3<Length> const x =
                old_drum.has_value() ? *old_drum : *detail::revolverNewDrumCenter(gun, p);
            Vec3<Length> const shift = x - detail::revolverDrumSeat(gun);
            WeaponPartPose const& want = seated.parts[4];
            WeaponPartPose const& got = loose.parts[0];
            EXPECT_EQ(got.shape, WeaponPartShape::k_cylinder);
            EXPECT_EQ(got.shape, want.shape);
            expectVecNear(want.pose.center + shift, got.pose.center, k_tol);
            expectDirNear(want.pose.forward, got.pose.forward);
            expectDirNear(want.pose.right, got.pose.right);
            expectDirNear(want.pose.up, got.pose.up);
            expectVecNear(want.pose.half_extents, got.pose.half_extents, k_tol);
            if (p == 0.0) expectVecNear(want.pose.center, got.pose.center, k_tol);
        }
    }
}

TEST(LooseReloadPartsDrumTest, TheMagazineIsALightBoxOnTheMagazinePath) {
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {0.0, 0.2, 0.4, 0.6}) {
            PlayerState const state = reloadingAt(suit, WeaponType::k_pistol, p);
            WeaponAim const aim = aimAt(state, 0.0);
            WeaponBoxPose const gun = heldWeaponPose(state, reloadHoldAim(state, aim, k_now));
            WeaponPartPoses const loose = looseReloadParts(state, aim, k_now);
            ASSERT_EQ(loose.count, 1U);
            EXPECT_EQ(loose.parts[0].shape, WeaponPartShape::k_box);
            expectVecNear(*detail::pistolMagazineCenter(gun, suit, p), loose.parts[0].pose.center,
                          k_tol);
            expectDirNear(gun.forward, loose.parts[0].pose.forward);
            expectDirNear(gun.up, loose.parts[0].pose.up);
            expectVecNear(weaponFrameVec(k_pistol_magazine_half_extents),
                          loose.parts[0].pose.half_extents, k_tol);
        }
    }
}

// Outside the reload band the loose parts follow the gun at the reload hold aim, not at the view.
TEST(LooseReloadPartsDrumTest, OutsideTheBandThePartsFollowTheHoldAimGun) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            ReloadPitchBand const band = reloadPitchBand(suit, w);
            double const elev = band.lo_deg > -80.0 ? band.lo_deg - 8.0 : band.hi_deg + 5.0;
            ASSERT_TRUE(elev < band.lo_deg || elev > band.hi_deg);
            PlayerState const state = reloadingAt(suit, w, 0.5);
            WeaponAim const aim = aimAt(state, elev);
            WeaponBoxPose const hold = heldWeaponPose(state, reloadHoldAim(state, aim, k_now));
            WeaponBoxPose const view = heldWeaponPose(state, aim);
            Vec3<Length> const at_hold = w == WeaponType::k_pistol
                                             ? *detail::pistolMagazineCenter(hold, suit, 0.5)
                                             : *detail::revolverNewDrumCenter(hold, 0.5);
            Vec3<Length> const at_view = w == WeaponType::k_pistol
                                             ? *detail::pistolMagazineCenter(view, suit, 0.5)
                                             : *detail::revolverNewDrumCenter(view, 0.5);
            WeaponPartPoses const loose = looseReloadParts(state, aim, k_now);
            ASSERT_GT(loose.count, 0U);
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            expectVecNear(at_hold, loose.parts[0].pose.center, k_tol);
            EXPECT_GT(magnitude(at_view - loose.parts[0].pose.center), 1.0 * mm);
        }
    }
}

// --- humanArmPoses for the side-arm reloads ---

detail::HandTarget plannedTarget(PlayerState const& state, WeaponAim const& aim, double p) {
    WeaponBoxPose const gun = heldWeaponPose(state, reloadHoldAim(state, aim, k_now));
    return state.spawn.loadout.weapons[k_index] == WeaponType::k_pistol
               ? detail::pistolMagazineHand(gun, state.spawn.suit_type, p)
               : detail::revolverDrumHand(gun, state.spawn.suit_type, p);
}

// Points of a part whatever its shape: its centre and the centres of its six faces.
std::array<Vec3<Length>, 7> partPoints(WeaponBoxPose const& b) {
    return {b.center,
            b.center + b.right * b.half_extents.x,
            b.center - b.right * b.half_extents.x,
            b.center + b.up * b.half_extents.y,
            b.center - b.up * b.half_extents.y,
            b.center + b.forward * b.half_extents.z,
            b.center - b.forward * b.half_extents.z};
}

bool strictlyInside(WeaponBoxPose const& b, Vec3<Length> const& q) {
    Vec3<Length> const d = q - b.center;
    Length const margin = 1e-6 * mm;
    return abs(dot(d, b.right)) < b.half_extents.x - margin &&
           abs(dot(d, b.up)) < b.half_extents.y - margin &&
           abs(dot(d, b.forward)) < b.half_extents.z - margin;
}

TEST(SideArmReloadArmTest, TheLeftHandHoldsKReloadExactlyWhileARevolverReloadPlays) {
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {0.0, 0.1, 0.5, 0.85, 0.99}) {
            PlayerState const state = reloadingAt(suit, WeaponType::k_revolver, p);
            EXPECT_EQ(humanArmPoses(state, aimAt(state, 0.0), k_now).left.hold, HandHold::k_reload)
                << p;
        }
        PlayerState const idle = holding(suit, WeaponType::k_revolver);
        EXPECT_NE(humanArmPoses(idle, aimAt(idle, 0.0), k_now).left.hold, HandHold::k_reload);
    }
}

// Acceptance 4: in [0.2, 0.8) at every view pitch the left palm is on the planned target and no
// loose part's point lies inside a box of the left hand; the hand is open.
TEST(SideArmReloadArmTest, InTheHoldWindowThePalmIsOnTheTargetAtEveryPitchAndClearOfTheParts) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            ReloadPitchBand const band = reloadPitchBand(suit, w);
            std::vector<double> pitches = {band.lo_deg, band.hi_deg, band.lo_deg - 1e-6,
                                           band.hi_deg + 1e-6};
            for (int d = -89; d <= 89; d += 7) pitches.push_back(d);
            for (double const pitch : pitches) {
                for (double const p : {0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.79}) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " pitch " + std::to_string(pitch) +
                                 " p " + std::to_string(p));
                    PlayerState const state = reloadingAt(suit, w, p);
                    WeaponAim const aim = aimAt(state, pitch);
                    HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                    ASSERT_EQ(left.hold, HandHold::k_reload);
                    EXPECT_EQ(left.grip, HandGrip::k_open);
                    Vec3<Length> const palm =
                        left.wrist + left.hand_forward * detail::wristToPalm(suit);
                    EXPECT_LT(magnitude(palm - plannedTarget(state, aim, p).palm), 1.0 * mm);
                    HandPose const hand = humanHandPoses(state, aim, k_now).left;
                    WeaponPartPoses const loose = looseReloadParts(state, aim, k_now);
                    for (std::size_t j = 0; j < loose.count; ++j) {
                        for (Vec3<Length> const& q : partPoints(loose.parts[j].pose)) {
                            for (std::size_t k = 0; k < k_hand_part_count; ++k) {
                                EXPECT_FALSE(strictlyInside(hand.parts[k], q))
                                    << "loose " << j << " hand part " << k;
                            }
                        }
                    }
                }
            }
        }
    }
}

// The penetration of two boxes along their separating-axis candidates: the smallest overlap of
// their projections over the 15 axes, negative when some axis separates them.
Length boxOverlap(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    std::array<Vec3<double>, 3> const ax{a.right, a.up, a.forward};
    std::array<Vec3<double>, 3> const bx{b.right, b.up, b.forward};
    std::array<Length, 3> const ah{a.half_extents.x, a.half_extents.y, a.half_extents.z};
    std::array<Length, 3> const bh{b.half_extents.x, b.half_extents.y, b.half_extents.z};
    std::vector<Vec3<double>> axes(ax.begin(), ax.end());
    axes.insert(axes.end(), bx.begin(), bx.end());
    for (Vec3<double> const& i : ax) {
        for (Vec3<double> const& j : bx) {
            Vec3<double> const c = cross(i, j);
            if (dot(c, c) > 1e-12) axes.push_back(normalized(c));
        }
    }
    Length overlap = 1e9 * mm;
    for (Vec3<double> const& n : axes) {
        Length ra = 0.0 * mm;
        Length rb = 0.0 * mm;
        for (std::size_t k = 0; k < 3; ++k) {
            ra += ah[k] * std::abs(dot(ax[k], n));
            rb += bh[k] * std::abs(dot(bx[k], n));
        }
        overlap = std::min(overlap, Length{ra + rb - abs(dot(b.center - a.center, n))});
    }
    return overlap;
}

// While the old drum falls (p in [0.2, 0.4)) its box clears every box of the right hand, on every
// suit at every view pitch.
TEST(SideArmReloadArmTest, TheFallingOldDrumClearsTheRightHand) {
    for (suit::SuitType const suit : k_suits) {
        Length worst = -1e9 * mm;
        for (int pitch = -89; pitch <= 89; pitch += 7) {
            for (int step = 0; step <= 40; ++step) {
                double const p = std::min(0.2 + (step * 0.005), 0.4 - 1e-6);
                PlayerState const state = reloadingAt(suit, WeaponType::k_revolver, p);
                WeaponAim const aim = aimAt(state, pitch);
                WeaponPartPoses const loose = looseReloadParts(state, aim, k_now);
                ASSERT_EQ(loose.count, 1U);
                HandPose const hand = humanHandPoses(state, aim, k_now).right;
                for (WeaponBoxPose const& b : hand.parts) {
                    worst = std::max(worst, boxOverlap(loose.parts[0].pose, b));
                }
            }
        }
        EXPECT_LT(worst, 0.0 * mm) << suit::name(suit);
    }
}

// One millisecond of the pistol reload never moves the left elbow more than 10 mm.
TEST(SideArmReloadArmTest, TheLeftElbowNeverJumpsOverTheReload) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            std::optional<Vec3<Length>> previous;
            for (int i = 0; i <= 650; ++i) {
                double const p = std::min(i / 650.0, 1.0 - 1e-9);
                PlayerState const state = reloadingAt(suit, w, p);
                Vec3<Length> const elbow =
                    humanArmPoses(state, aimAt(state, 0.0), k_now).left.elbow;
                if (previous.has_value()) {
                    EXPECT_LE(magnitude(elbow - *previous), 10.0 * mm)
                        << suit::name(suit) << " " << weapon::name(w) << " step " << i;
                }
                previous = elbow;
            }
        }
    }
}

// The right arm is the settled right arm at the reload hold aim, whatever the hand rule does.
TEST(SideArmReloadArmTest, TheRightArmIsTheSettledArmAtTheReloadHoldAim) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w : k_side_arms) {
            for (double const pitch : {-70.0, 0.0, 80.0}) {
                for (double const p : {0.1, 0.3, 0.5, 0.7, 0.9}) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " pitch " + std::to_string(pitch) +
                                 " p " + std::to_string(p));
                    PlayerState const state = reloadingAt(suit, w, p);
                    WeaponAim const aim = aimAt(state, pitch);
                    HumanArmPose const right = humanArmPoses(state, aim, k_now).right;
                    HumanArmPose const settled =
                        humanArmPoses(withoutReload(state), reloadHoldAim(state, aim, k_now), k_now)
                            .right;
                    expectVecNear(settled.shoulder, right.shoulder, k_tol);
                    expectVecNear(settled.elbow, right.elbow, k_tol);
                    expectVecNear(settled.wrist, right.wrist, k_tol);
                    expectDirNear(settled.hand_forward, right.hand_forward);
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
