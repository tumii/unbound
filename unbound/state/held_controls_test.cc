/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/state/held_controls.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/controls.hpp"

// heldOf / withHeld: the held levels of PlayerControls, out and back in.
namespace unbound {
namespace {

using Setter = std::function<void(PlayerControls&, HeldControls&)>;

/// One case per held level (thrust both ways): sets it on a PlayerControls and on the expected
/// HeldControls.
std::vector<Setter> oneMemberCases() {
    return {
        [](PlayerControls& c, HeldControls& h) { c.move_left = h.move_left = true; },
        [](PlayerControls& c, HeldControls& h) { c.move_right = h.move_right = true; },
        [](PlayerControls& c, HeldControls& h) { c.move_forward = h.move_forward = true; },
        [](PlayerControls& c, HeldControls& h) { c.move_back = h.move_back = true; },
        [](PlayerControls& c, HeldControls& h) { c.jet_held = h.jet_held = true; },
        [](PlayerControls& c, HeldControls& h) { c.thrust_z = h.thrust_z = 1; },
        [](PlayerControls& c, HeldControls& h) { c.thrust_z = h.thrust_z = -1; },
        [](PlayerControls& c, HeldControls& h) { c.ski_held = h.ski_held = true; },
        [](PlayerControls& c, HeldControls& h) { c.attach_held = h.attach_held = true; },
        [](PlayerControls& c, HeldControls& h) { c.fire_held = h.fire_held = true; },
        [](PlayerControls& c, HeldControls& h) { c.melee_held = h.melee_held = true; },
    };
}

HeldControls allHeld(std::int8_t thrust) {
    return HeldControls{.move_left = true,
                        .move_right = true,
                        .move_forward = true,
                        .move_back = true,
                        .jet_held = true,
                        .thrust_z = thrust,
                        .ski_held = true,
                        .attach_held = true,
                        .fire_held = true,
                        .melee_held = true};
}

/// Controls with only the non-held members (tick, view, aim target, laser) set.
PlayerControls lookedControls() {
    PlayerControls c;
    c.tick = tickFromNanos(370'000'000);
    c.view_yaw = 12345;
    c.view_pitch = -321;
    c.aim_target = Vec3Point<ExactLength>{1000 * mm, -2000 * mm, 3000 * mm};
    c.laser_held = true;
    return c;
}

TEST(HeldOfTest, DefaultControlsGiveDefaultHeld) {
    EXPECT_EQ(heldOf(PlayerControls{}), HeldControls{});
}

TEST(HeldOfTest, EachMemberAloneIsCarriedAlone) {
    std::vector<Setter> const cases = oneMemberCases();
    for (std::size_t i = 0; i < cases.size(); ++i) {
        PlayerControls c;
        HeldControls expected;
        cases[i](c, expected);
        ASSERT_NE(expected, HeldControls{}) << i;
        EXPECT_EQ(heldOf(c), expected) << i;
    }
}

TEST(HeldOfTest, IgnoresTickViewAimAndLaser) {
    EXPECT_EQ(heldOf(lookedControls()), HeldControls{});
}

TEST(WithHeldTest, KeepsTickViewAimAndLaser) {
    PlayerControls const c = lookedControls();
    for (HeldControls const& h : {HeldControls{}, allHeld(1), allHeld(-1)}) {
        PlayerControls const out = withHeld(c, h);
        EXPECT_EQ(out.tick, c.tick);
        EXPECT_EQ(out.view_yaw, c.view_yaw);
        EXPECT_EQ(out.view_pitch, c.view_pitch);
        ASSERT_TRUE(out.aim_target.has_value());
        EXPECT_EQ(out.aim_target->x, c.aim_target->x);
        EXPECT_EQ(out.aim_target->y, c.aim_target->y);
        EXPECT_EQ(out.aim_target->z, c.aim_target->z);
        EXPECT_EQ(out.laser_held, c.laser_held);
    }
}

TEST(WithHeldTest, HeldOfWithHeldRoundTrips) {
    std::vector<PlayerControls> const bases{PlayerControls{}, lookedControls(),
                                            withHeld(lookedControls(), allHeld(1))};
    std::vector<HeldControls> helds{HeldControls{}, allHeld(1), allHeld(-1)};
    for (Setter const& s : oneMemberCases()) {
        PlayerControls ignored;
        HeldControls h;
        s(ignored, h);
        helds.push_back(h);
    }
    for (std::size_t b = 0; b < bases.size(); ++b) {
        for (std::size_t i = 0; i < helds.size(); ++i) {
            EXPECT_EQ(heldOf(withHeld(bases[b], helds[i])), helds[i]) << b << " " << i;
        }
    }
}

TEST(WithHeldTest, ReleasesEveryLevelOfAFullyHeldBase) {
    PlayerControls const out = withHeld(withHeld(lookedControls(), allHeld(1)), HeldControls{});
    EXPECT_EQ(heldOf(out), HeldControls{});
    EXPECT_TRUE(out.laser_held);
}

}  // namespace
}  // namespace unbound
