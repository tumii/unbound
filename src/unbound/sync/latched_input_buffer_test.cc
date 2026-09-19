#include "src/unbound/sync/latched_input_buffer.hpp"

#include "gtest/gtest.h"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"

// The render->sim input hand-off must never lose a button press: a click
// shorter than one sim tick (published and overwritten between two consumes)
// still reports held for exactly one consume.
namespace unbound {
namespace {

PlayerInputState idle() { return PlayerInputState{}; }

TEST(LatchedInputBufferTest, SubTickClickSurvivesUntilConsumed) {
    LatchedInputBuffer buffer;
    PlayerInputState click = idle();
    click.fire_held = true;
    buffer.publish(click);
    buffer.publish(idle());  // released before the sim ever read it

    PlayerInputState const first = buffer.consume();
    EXPECT_TRUE(first.fire_held) << "the sub-tick click was lost";
    PlayerInputState const second = buffer.consume();
    EXPECT_FALSE(second.fire_held) << "the latch failed to clear -> phantom auto-fire";
}

TEST(LatchedInputBufferTest, AllButtonsLatch) {
    LatchedInputBuffer buffer;
    PlayerInputState tap = idle();
    tap.jump_pressed = true;
    tap.ski_held = true;
    tap.jet_held = true;
    tap.move_left = true;
    tap.move_right = true;
    buffer.publish(tap);
    buffer.publish(idle());

    PlayerInputState const out = buffer.consume();
    EXPECT_TRUE(out.jump_pressed);
    EXPECT_TRUE(out.ski_held);
    EXPECT_TRUE(out.jet_held);
    EXPECT_TRUE(out.move_left);
    EXPECT_TRUE(out.move_right);
}

TEST(LatchedInputBufferTest, HeldButtonStaysHeldAcrossConsumes) {
    LatchedInputBuffer buffer;
    PlayerInputState held = idle();
    held.fire_held = true;
    buffer.publish(held);

    EXPECT_TRUE(buffer.consume().fire_held);
    // No new publish: the latest state is still "held", latch or no latch.
    EXPECT_TRUE(buffer.consume().fire_held);
}

TEST(LatchedInputBufferTest, NonButtonFieldsAreLatestWins) {
    LatchedInputBuffer buffer;
    PlayerInputState first = idle();
    first.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    first.aim_target = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
    buffer.publish(first);
    PlayerInputState second = idle();
    second.desired_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    second.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
    buffer.publish(second);

    PlayerInputState const out = buffer.consume();
    EXPECT_EQ(out.desired_slot, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    EXPECT_EQ(toMillimeters(out.aim_target.x), 2000);
}

}  // namespace
}  // namespace unbound
