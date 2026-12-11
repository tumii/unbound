/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/latched_input_buffer.hpp"

#include "gtest/gtest.h"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/controls.hpp"

// The render->sim input hand-off must never lose a button press: a click
// shorter than one sim tick (published and overwritten between two consumes)
// still reports held for exactly one consume.
namespace unbound {
namespace {

PlayerInputState idle() { return PlayerInputState{}; }

TEST(LatchedInputBufferTest, SubTickClickSurvivesUntilConsumed) {
    LatchedInputBuffer buffer;
    PlayerInputState click = idle();
    click.controls.fire_held = true;
    buffer.publish(click);
    buffer.publish(idle());  // released before the sim ever read it

    PlayerInputState const first = buffer.consume();
    EXPECT_TRUE(first.controls.fire_held) << "the sub-tick click was lost";
    PlayerInputState const second = buffer.consume();
    EXPECT_FALSE(second.controls.fire_held) << "the latch failed to clear -> phantom auto-fire";
}

TEST(LatchedInputBufferTest, ASubTickMeleeKeyLevelSurvivesUntilConsumedThenClears) {
    LatchedInputBuffer buffer;
    PlayerInputState tap = idle();
    tap.controls.melee_held = true;
    buffer.publish(tap);
    buffer.publish(idle());

    EXPECT_TRUE(buffer.consume().controls.melee_held) << "the sub-tick melee key was lost";
    EXPECT_FALSE(buffer.consume().controls.melee_held) << "the latch failed to clear";
}

TEST(LatchedInputBufferTest, SubTickMeleeAndReloadPressesSurviveUntilConsumedThenClear) {
    LatchedInputBuffer buffer;
    PlayerInputState tap = idle();
    tap.intents.melee_pressed = true;
    tap.intents.reload_pressed = true;
    buffer.publish(tap);
    buffer.publish(idle());

    PlayerInputState const first = buffer.consume();
    EXPECT_TRUE(first.intents.melee_pressed) << "the sub-tick melee press was lost";
    EXPECT_TRUE(first.intents.reload_pressed) << "the sub-tick reload press was lost";
    PlayerInputState const second = buffer.consume();
    EXPECT_FALSE(second.intents.melee_pressed) << "the melee latch failed to clear";
    EXPECT_FALSE(second.intents.reload_pressed) << "the reload latch failed to clear";
}

TEST(LatchedInputBufferTest, AllButtonsLatch) {
    LatchedInputBuffer buffer;
    PlayerInputState tap = idle();
    tap.intents.jump_pressed = true;
    tap.controls.ski_held = true;
    tap.controls.jet_held = true;
    tap.controls.move_left = true;
    tap.controls.move_right = true;
    buffer.publish(tap);
    buffer.publish(idle());

    PlayerInputState const out = buffer.consume();
    EXPECT_TRUE(out.intents.jump_pressed);
    EXPECT_TRUE(out.controls.ski_held);
    EXPECT_TRUE(out.controls.jet_held);
    EXPECT_TRUE(out.controls.move_left);
    EXPECT_TRUE(out.controls.move_right);
}

TEST(LatchedInputBufferTest, HeldButtonStaysHeldAcrossConsumes) {
    LatchedInputBuffer buffer;
    PlayerInputState held = idle();
    held.controls.fire_held = true;
    buffer.publish(held);

    EXPECT_TRUE(buffer.consume().controls.fire_held);
    // No new publish: the latest state is still "held", latch or no latch.
    EXPECT_TRUE(buffer.consume().controls.fire_held);
}

TEST(LatchedInputBufferTest, NonButtonFieldsAreLatestWins) {
    LatchedInputBuffer buffer;
    PlayerInputState first = idle();
    first.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    first.controls.aim_target = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
    buffer.publish(first);
    PlayerInputState second = idle();
    second.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    second.controls.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
    buffer.publish(second);

    PlayerInputState const out = buffer.consume();
    EXPECT_EQ(out.intents.select_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    EXPECT_EQ(toMillimeters(out.controls.aim_target->x), 2000);
}

PlayerInputState allEdges() {
    PlayerInputState in = idle();
    in.intents.jump_pressed = true;
    in.intents.dash_pressed = true;
    in.intents.fire_pressed = true;
    in.intents.melee_pressed = true;
    in.intents.reload_pressed = true;
    return in;
}

TEST(LatchedInputBufferTest, EachPublishedEdgeReachesExactlyOneConsume) {
    LatchedInputBuffer buffer;
    buffer.publish(allEdges());

    PlayerInputState const first = buffer.consume();
    EXPECT_TRUE(first.intents.jump_pressed);
    EXPECT_TRUE(first.intents.dash_pressed);
    EXPECT_TRUE(first.intents.fire_pressed);
    EXPECT_TRUE(first.intents.melee_pressed);
    EXPECT_TRUE(first.intents.reload_pressed);

    PlayerInputState const second = buffer.consume();
    EXPECT_FALSE(second.intents.jump_pressed);
    EXPECT_FALSE(second.intents.dash_pressed);
    EXPECT_FALSE(second.intents.fire_pressed);
    EXPECT_FALSE(second.intents.melee_pressed);
    EXPECT_FALSE(second.intents.reload_pressed);
}

TEST(LatchedInputBufferTest, LevelsPublishedOnceStayAcrossConsumesWhileEdgesClear) {
    LatchedInputBuffer buffer;
    PlayerInputState in = allEdges();
    in.controls.fire_held = true;
    in.controls.move_forward = true;
    in.intents.throw_held = true;
    buffer.publish(in);

    (void)buffer.consume();
    PlayerInputState const second = buffer.consume();
    EXPECT_TRUE(second.controls.fire_held);
    EXPECT_TRUE(second.controls.move_forward);
    EXPECT_TRUE(second.intents.throw_held);
    EXPECT_FALSE(second.intents.fire_pressed);
}

TEST(LatchedInputBufferTest, ASlotSelectionPublishedOnceIsReportedOnce) {
    LatchedInputBuffer buffer;
    PlayerInputState in = idle();
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    buffer.publish(in);

    EXPECT_EQ(buffer.consume().intents.select_slot,
              static_cast<std::uint8_t>(InventorySlot::k_weapon_2));
    EXPECT_FALSE(buffer.consume().intents.select_slot.has_value());
}

TEST(WithoutEdgesTest, ClearsTheEdgesAndSlotSelectionAndKeepsEveryOtherField) {
    PlayerInputState in = allEdges();
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    in.intents.throw_held = true;
    in.controls.tick = tickFromNanos(7'000'000);
    in.controls.move_left = true;
    in.controls.jet_held = true;
    in.controls.thrust_z = -1;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.laser_held = true;
    in.controls.fire_held = true;
    in.controls.melee_held = true;
    in.controls.view_yaw = 1234;
    in.controls.view_pitch = -321;
    in.controls.aim_target = Vec3Point<ExactLength>{1000 * mm, 2000 * mm, 3000 * mm};

    PlayerInputState expected = in;
    expected.intents.jump_pressed = false;
    expected.intents.dash_pressed = false;
    expected.intents.fire_pressed = false;
    expected.intents.melee_pressed = false;
    expected.intents.reload_pressed = false;
    expected.intents.select_slot.reset();

    PlayerInputState const out = withoutEdges(in);
    EXPECT_EQ(out.intents.jump_pressed, expected.intents.jump_pressed);
    EXPECT_EQ(out.intents.dash_pressed, expected.intents.dash_pressed);
    EXPECT_EQ(out.intents.fire_pressed, expected.intents.fire_pressed);
    EXPECT_EQ(out.intents.melee_pressed, expected.intents.melee_pressed);
    EXPECT_EQ(out.intents.reload_pressed, expected.intents.reload_pressed);
    EXPECT_EQ(out.intents.throw_held, expected.intents.throw_held);
    EXPECT_EQ(out.intents.select_slot, expected.intents.select_slot);
    EXPECT_EQ(toNanos(out.controls.tick), toNanos(expected.controls.tick));
    EXPECT_EQ(out.controls.move_left, expected.controls.move_left);
    EXPECT_EQ(out.controls.move_right, expected.controls.move_right);
    EXPECT_EQ(out.controls.jet_held, expected.controls.jet_held);
    EXPECT_EQ(out.controls.thrust_z, expected.controls.thrust_z);
    EXPECT_EQ(out.controls.ski_held, expected.controls.ski_held);
    EXPECT_EQ(out.controls.attach_held, expected.controls.attach_held);
    EXPECT_EQ(out.controls.laser_held, expected.controls.laser_held);
    EXPECT_EQ(out.controls.fire_held, expected.controls.fire_held);
    EXPECT_EQ(out.controls.melee_held, expected.controls.melee_held);
    EXPECT_EQ(out.controls.view_yaw, expected.controls.view_yaw);
    EXPECT_EQ(out.controls.view_pitch, expected.controls.view_pitch);
    ASSERT_TRUE(out.controls.aim_target.has_value());
    EXPECT_EQ(toMillimeters(out.controls.aim_target->y), 2000);
}

}  // namespace
}  // namespace unbound
