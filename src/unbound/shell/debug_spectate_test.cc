/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/debug_spectate.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "src/unbound/ui/spectator_camera.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace {

using unbound::PlayerControls;
using unbound::PlayerIntents;
using unbound::tickFromNanos;
using unbound::app::BodyInputRoute;
using unbound::app::debugSpectateBodyRoute;
using unbound::app::routedBodyControls;
using unbound::app::routedBodyIntents;
using unbound::app::spectatorCamerasActive;
using unbound::ui::FollowView;
using unbound::ui::SpectatorMode;

// -- debugSpectateBodyRoute ------------------------------------------------------------------

TEST(DebugSpectateBodyRouteTest, FollowInFirstOrThirdPersonDrivesTheWholeBody) {
    EXPECT_EQ(debugSpectateBodyRoute(SpectatorMode::k_follow, FollowView::k_first),
              BodyInputRoute::k_full);
    EXPECT_EQ(debugSpectateBodyRoute(SpectatorMode::k_follow, FollowView::k_third),
              BodyInputRoute::k_full);
}

TEST(DebugSpectateBodyRouteTest, FollowInFreelookGivesTheBodyOnlyTheKeys) {
    EXPECT_EQ(debugSpectateBodyRoute(SpectatorMode::k_follow, FollowView::k_freelook),
              BodyInputRoute::k_keys);
}

TEST(DebugSpectateBodyRouteTest, FreeFlyTopAndFlyingToGiveTheBodyNothingWhateverTheView) {
    for (SpectatorMode const mode :
         {SpectatorMode::k_free_fly, SpectatorMode::k_top, SpectatorMode::k_flying_to}) {
        for (FollowView const view :
             {FollowView::k_first, FollowView::k_third, FollowView::k_freelook}) {
            EXPECT_EQ(debugSpectateBodyRoute(mode, view), BodyInputRoute::k_none)
                << static_cast<int>(mode) << " " << static_cast<int>(view);
        }
    }
}

// -- spectatorCamerasActive ------------------------------------------------------------------

TEST(SpectatorCamerasActiveTest, OnWhenTheServerSaysWatchingOrDebugSpectateIsOn) {
    EXPECT_FALSE(spectatorCamerasActive(false, false));
    EXPECT_TRUE(spectatorCamerasActive(true, false));
    EXPECT_TRUE(spectatorCamerasActive(false, true));
    EXPECT_TRUE(spectatorCamerasActive(true, true));
}

// -- routedBodyControls / routedBodyIntents --------------------------------------------------

PlayerControls liveControls() {
    PlayerControls c;
    c.tick = tickFromNanos(120'000'000);
    c.move_left = true;
    c.move_right = true;
    c.move_forward = true;
    c.move_back = true;
    c.jet_held = true;
    c.thrust_z = 1;
    c.ski_held = true;
    c.attach_held = true;
    c.laser_held = true;
    c.fire_held = true;
    c.view_yaw = 1234;
    c.view_pitch = -321;
    c.aim_target = unbound::Vec3Point<unbound::ExactLength>{unbound::exactLengthFromMm(10),
                                                            unbound::exactLengthFromMm(20),
                                                            unbound::exactLengthFromMm(30)};
    return c;
}

PlayerControls heldControls() {
    PlayerControls c;
    c.tick = tickFromNanos(40'000'000);
    c.view_yaw = 9000;
    c.view_pitch = 77;
    c.aim_target = unbound::Vec3Point<unbound::ExactLength>{unbound::exactLengthFromMm(-5),
                                                            unbound::exactLengthFromMm(6),
                                                            unbound::exactLengthFromMm(7)};
    return c;
}

void expectSameKeys(PlayerControls const& expected, PlayerControls const& actual) {
    EXPECT_EQ(expected.move_left, actual.move_left);
    EXPECT_EQ(expected.move_right, actual.move_right);
    EXPECT_EQ(expected.move_forward, actual.move_forward);
    EXPECT_EQ(expected.move_back, actual.move_back);
    EXPECT_EQ(expected.jet_held, actual.jet_held);
    EXPECT_EQ(expected.thrust_z, actual.thrust_z);
    EXPECT_EQ(expected.ski_held, actual.ski_held);
    EXPECT_EQ(expected.attach_held, actual.attach_held);
    EXPECT_EQ(expected.laser_held, actual.laser_held);
    EXPECT_EQ(expected.fire_held, actual.fire_held);
}

void expectSameLook(PlayerControls const& expected, PlayerControls const& actual) {
    EXPECT_EQ(expected.view_yaw, actual.view_yaw);
    EXPECT_EQ(expected.view_pitch, actual.view_pitch);
    ASSERT_EQ(expected.aim_target.has_value(), actual.aim_target.has_value());
    if (expected.aim_target) {
        EXPECT_QUANTITY_EQ(expected.aim_target->x, actual.aim_target->x);
        EXPECT_QUANTITY_EQ(expected.aim_target->y, actual.aim_target->y);
        EXPECT_QUANTITY_EQ(expected.aim_target->z, actual.aim_target->z);
    }
}

TEST(RoutedBodyControlsTest, FullRouteReturnsTheLiveControlsUnchanged) {
    PlayerControls const live = liveControls();
    PlayerControls const out = routedBodyControls(BodyInputRoute::k_full, live, heldControls());
    EXPECT_EQ(out.tick, live.tick);
    expectSameKeys(live, out);
    expectSameLook(live, out);
}

TEST(RoutedBodyControlsTest, KeysRouteKeepsTheLiveKeysAndHoldsTheViewAndAim) {
    PlayerControls const live = liveControls();
    PlayerControls const held = heldControls();
    PlayerControls const out = routedBodyControls(BodyInputRoute::k_keys, live, held);
    EXPECT_EQ(out.tick, live.tick);
    expectSameKeys(live, out);
    expectSameLook(held, out);
}

TEST(RoutedBodyControlsTest, NoneRouteKeepsOnlyTheHeldViewAndAimAndTheLiveTick) {
    PlayerControls const live = liveControls();
    PlayerControls const held = heldControls();
    PlayerControls const out = routedBodyControls(BodyInputRoute::k_none, live, held);
    EXPECT_EQ(out.tick, live.tick);
    expectSameKeys(PlayerControls{}, out);
    expectSameLook(held, out);
}

PlayerIntents liveIntents() {
    PlayerIntents i;
    i.jump_pressed = true;
    i.dash_pressed = true;
    i.fire_pressed = true;
    i.melee_pressed = true;
    i.reload_pressed = true;
    i.throw_held = true;
    i.select_slot = 2;
    return i;
}

TEST(RoutedBodyIntentsTest, FullAndKeysRoutesPassTheLiveIntents) {
    for (BodyInputRoute const route : {BodyInputRoute::k_full, BodyInputRoute::k_keys}) {
        PlayerIntents const out = routedBodyIntents(route, liveIntents());
        EXPECT_TRUE(out.jump_pressed);
        EXPECT_TRUE(out.dash_pressed);
        EXPECT_TRUE(out.fire_pressed);
        EXPECT_TRUE(out.melee_pressed);
        EXPECT_TRUE(out.reload_pressed);
        EXPECT_TRUE(out.throw_held);
        EXPECT_EQ(out.select_slot, std::optional<std::uint8_t>{2});
    }
}

TEST(RoutedBodyIntentsTest, NoneRouteGivesNoIntents) {
    PlayerIntents const out = routedBodyIntents(BodyInputRoute::k_none, liveIntents());
    EXPECT_FALSE(out.jump_pressed);
    EXPECT_FALSE(out.dash_pressed);
    EXPECT_FALSE(out.fire_pressed);
    EXPECT_FALSE(out.melee_pressed);
    EXPECT_FALSE(out.reload_pressed);
    EXPECT_FALSE(out.throw_held);
    EXPECT_FALSE(out.select_slot.has_value());
}

}  // namespace
