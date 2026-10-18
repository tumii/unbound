#include "src/unbound/animation/view_cover.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

constexpr double k_ray_count = static_cast<double>(k_view_cover_columns * k_view_cover_rows);
constexpr double k_one_column = 1.0 / static_cast<double>(k_view_cover_columns);

Vec3<Length> const k_eye{0.0 * mm, 0.0 * mm, 0.0 * mm};

// An axis-aligned box (forward +x, right -y, up +z) from its centre and half extents along world
// x, y, z.
WeaponBoxPose worldBox(Vec3<Length> center, Length hx, Length hy, Length hz) {
    return WeaponBoxPose{center, Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0},
                         Vec3<double>{0.0, 0.0, 1.0}, Vec3<Length>{hy, hz, hx}};
}

TEST(ViewCoverOfTest, NoSolidCoversNothing) {
    ViewCover const c = viewCoverOf(k_eye, 0.3, -0.2, HeldViewSolids{});
    EXPECT_EQ(c.cover, 0.0);
    EXPECT_EQ(c.gun, 0.0);
}

TEST(ViewCoverOfTest, AGunBoxAroundTheEyeFillsTheView) {
    HeldViewSolids solids;
    solids.gun.push_back(worldBox(k_eye, 5000.0 * mm, 5000.0 * mm, 5000.0 * mm));
    for (double const yaw : {0.0, 1.7, -2.4}) {
        for (double const pitch : {-1.4, 0.0, 0.9}) {
            ViewCover const c = viewCoverOf(k_eye, yaw, pitch, solids);
            EXPECT_EQ(c.cover, 1.0);
            EXPECT_EQ(c.gun, 1.0);
        }
    }
}

// Looking along +x (yaw 0, level), the view's left is +y: a box filling the half-space y > 0 ahead
// of the eye takes the left half of the columns.
TEST(ViewCoverOfTest, ABoxOverTheLeftHalfCoversHalfTheRays) {
    HeldViewSolids solids;
    solids.gun.push_back(worldBox(Vec3<Length>{1500.0 * mm, 1000.0 * mm, 0.0 * mm}, 1000.0 * mm,
                                  1000.0 * mm, 2000.0 * mm));
    ViewCover const c = viewCoverOf(k_eye, 0.0, 0.0, solids);
    EXPECT_NEAR(c.cover, 0.5, k_one_column);
    EXPECT_NEAR(c.gun, 0.5, k_one_column);
}

TEST(ViewCoverOfTest, ResultsAreWholeRayCounts) {
    HeldViewSolids solids;
    solids.spheres.push_back(
        ViewSphere{Vec3<Length>{800.0 * mm, 150.0 * mm, -90.0 * mm}, 200.0 * mm});
    solids.capsules.push_back(ViewCapsule{Vec3<Length>{500.0 * mm, -300.0 * mm, -300.0 * mm},
                                          Vec3<Length>{900.0 * mm, -100.0 * mm, 0.0 * mm},
                                          60.0 * mm});
    ViewCover const c = viewCoverOf(k_eye, 0.0, 0.0, solids);
    double const rays = c.cover * k_ray_count;
    EXPECT_NEAR(rays, std::round(rays), 1e-9);
    EXPECT_GT(c.cover, 0.0);
    EXPECT_LT(c.cover, 1.0);
}

TEST(ViewCoverOfTest, LimbsAndHandsCoverButAreNotTheGun) {
    HeldViewSolids solids;
    solids.spheres.push_back(ViewSphere{Vec3<Length>{800.0 * mm, 0.0 * mm, 0.0 * mm}, 200.0 * mm});
    solids.capsules.push_back(ViewCapsule{Vec3<Length>{600.0 * mm, 400.0 * mm, -200.0 * mm},
                                          Vec3<Length>{600.0 * mm, 400.0 * mm, 200.0 * mm},
                                          80.0 * mm});
    ViewCover const c = viewCoverOf(k_eye, 0.0, 0.0, solids);
    EXPECT_GT(c.cover, 0.0);
    EXPECT_EQ(c.gun, 0.0);
}

TEST(ViewCoverOfTest, AHandInFrontOfTheGunHidesPartOfIt) {
    HeldViewSolids alone;
    alone.gun.push_back(worldBox(Vec3<Length>{1000.0 * mm, 0.0 * mm, 0.0 * mm}, 100.0 * mm,
                                 300.0 * mm, 300.0 * mm));
    ViewCover const bare = viewCoverOf(k_eye, 0.0, 0.0, alone);
    ASSERT_GT(bare.gun, 0.0);

    HeldViewSolids hidden = alone;
    hidden.spheres.push_back(ViewSphere{Vec3<Length>{300.0 * mm, 0.0 * mm, 0.0 * mm}, 50.0 * mm});
    ViewCover const behind = viewCoverOf(k_eye, 0.0, 0.0, hidden);
    EXPECT_LT(behind.gun, bare.gun);
    EXPECT_GT(behind.gun, 0.0);
    EXPECT_EQ(behind.cover, bare.cover);
}

// The eye inside both a hand and the gun: every ray hits both at t = 0, and the tie goes to the
// gun.
TEST(ViewCoverOfTest, ATieGoesToTheGun) {
    HeldViewSolids solids;
    solids.spheres.push_back(ViewSphere{k_eye, 500.0 * mm});
    solids.capsules.push_back(
        ViewCapsule{k_eye, Vec3<Length>{100.0 * mm, 0.0 * mm, 0.0 * mm}, 400.0 * mm});
    solids.gun.push_back(worldBox(k_eye, 200.0 * mm, 200.0 * mm, 200.0 * mm));
    ViewCover const c = viewCoverOf(k_eye, 0.4, -0.3, solids);
    EXPECT_EQ(c.cover, 1.0);
    EXPECT_EQ(c.gun, 1.0);
}

TEST(ViewCoverOfTest, SolidsBeyondTheRangeAreNotSeen) {
    Length const beyond = k_view_cover_range_mm + 500.0 * mm;
    HeldViewSolids solids;
    solids.gun.push_back(worldBox(Vec3<Length>{beyond + 400.0 * mm, 0.0 * mm, 0.0 * mm}, 300.0 * mm,
                                  4000.0 * mm, 4000.0 * mm));
    solids.spheres.push_back(
        ViewSphere{Vec3<Length>{beyond + 400.0 * mm, 0.0 * mm, 0.0 * mm}, 300.0 * mm});
    ViewCover const c = viewCoverOf(k_eye, 0.0, 0.0, solids);
    EXPECT_EQ(c.cover, 0.0);
    EXPECT_EQ(c.gun, 0.0);
}

TEST(ViewCoverOfTest, TurningTheViewWithTheSolidsChangesNothing) {
    WeaponBoxPose const ahead = worldBox(Vec3<Length>{900.0 * mm, 200.0 * mm, -150.0 * mm},
                                         250.0 * mm, 80.0 * mm, 60.0 * mm);
    HeldViewSolids a;
    a.gun.push_back(ahead);
    // The same box a quarter turn left (+90 degrees about z): (x, y) -> (-y, x).
    HeldViewSolids b;
    b.gun.push_back(WeaponBoxPose{Vec3<Length>{-200.0 * mm, 900.0 * mm, -150.0 * mm},
                                  Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{1.0, 0.0, 0.0},
                                  Vec3<double>{0.0, 0.0, 1.0}, ahead.half_extents});
    ViewCover const ca = viewCoverOf(k_eye, 0.0, 0.0, a);
    ViewCover const cb = viewCoverOf(k_eye, std::numbers::pi / 2.0, 0.0, b);
    EXPECT_GT(ca.gun, 0.0);
    EXPECT_NEAR(ca.cover, cb.cover, 1.5 / k_ray_count);
    EXPECT_NEAR(ca.gun, cb.gun, 1.5 / k_ray_count);
}

PlayerState makeState(suit::SuitType suit, InventorySlot slot) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    return state;
}

TEST(ViewCoverTest, IsViewCoverOfTheHeldSetFromTheEye) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double const pitch : {-1.2, 0.0, 1.2}) {
            PlayerState state = makeState(suit, InventorySlot::k_weapon_1);
            state.live.look.view_yaw = yawToQuantum(0.8);
            state.live.look.view_pitch = pitchToQuantum(pitch);
            ViewCover const direct = viewCover(state);
            ViewCover const composed =
                viewCoverOf(eyePoint(state), yawFromQuantum(state.live.look.view_yaw),
                            pitchFromQuantum(state.live.look.view_pitch), heldViewSolids(state));
            EXPECT_EQ(direct.cover, composed.cover);
            EXPECT_EQ(direct.gun, composed.gun);
            EXPECT_GE(direct.cover, direct.gun);
            EXPECT_LE(direct.cover, 1.0);
            EXPECT_GE(direct.gun, 0.0);
        }
    }
}

TEST(ViewCoverTest, AnEmptySlotHasNoGunAndCountsOnlyTheArms) {
    PlayerState const state = makeState(suit::SuitType::k_light, InventorySlot::k_weapon_4);
    ASSERT_EQ(state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);
    HeldViewSolids const solids = heldViewSolids(state);
    EXPECT_TRUE(solids.gun.empty());
    EXPECT_EQ(solids.capsules.size(), 4u);
    EXPECT_EQ(solids.spheres.size(), 2u);
    EXPECT_EQ(viewCover(state).gun, 0.0);
    // Without the arms nothing is left to see.
    HeldViewSolids none = solids;
    none.capsules.clear();
    none.spheres.clear();
    EXPECT_EQ(viewCoverOf(eyePoint(state), 0.0, 0.0, none).cover, 0.0);
}

TEST(HeldViewSolidsTest, AGunOnTheArmAddsTheRobotsTwoSegments) {
    PlayerState state = makeState(suit::SuitType::k_medium, InventorySlot::k_arm);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    HeldViewSolids const solids = heldViewSolids(state);
    EXPECT_FALSE(solids.gun.empty());
    EXPECT_EQ(solids.capsules.size(), 6u);
    EXPECT_EQ(solids.spheres.size(), 2u);
}

TEST(HeldViewSolidsTest, AHandGunAddsNoRobotSegments) {
    PlayerState const state = makeState(suit::SuitType::k_medium, InventorySlot::k_weapon_1);
    HeldViewSolids const solids = heldViewSolids(state);
    EXPECT_FALSE(solids.gun.empty());
    EXPECT_EQ(solids.capsules.size(), 4u);
    EXPECT_EQ(solids.spheres.size(), 2u);
}

}  // namespace
}  // namespace unbound
