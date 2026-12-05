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

}  // namespace
}  // namespace unbound
