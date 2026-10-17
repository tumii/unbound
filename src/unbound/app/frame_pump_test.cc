#include "src/unbound/app/frame_pump.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <optional>
#include <variant>

#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "unbound/common/vec3.hpp"

// toShellEvent: the SDL edge's per-event conversion, driven with hand-built SDL_Events (no window,
// no SDL_Init). pumpFrame polls a live SDL queue and is exercised only through the app.
namespace unbound::app {
namespace {

std::optional<Vec3d> noPick(float /*x*/, float /*y*/) { return std::nullopt; }

TEST(ToShellEventTest, KeyDownCarriesScancodeRepeatAndMods) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    event.key.down = true;
    event.key.repeat = true;
    event.key.mod = SDL_KMOD_LSHIFT;
    shell::ShellEvent const out = toShellEvent(event, noPick);
    auto const* key = std::get_if<shell::KeyEvent>(&out);
    ASSERT_NE(key, nullptr);
    EXPECT_EQ(key->key, shell::k_key_escape);
    EXPECT_TRUE(key->down);
    EXPECT_TRUE(key->repeat);
    EXPECT_NE(key->mods & shell::k_mod_shift, 0);
    EXPECT_EQ(key->mods & shell::k_mod_ctrl, 0);
}

TEST(ToShellEventTest, KeyUpIsNotDown) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_UP;
    event.key.scancode = SDL_SCANCODE_F5;
    event.key.down = false;
    shell::ShellEvent const out = toShellEvent(event, noPick);
    auto const* key = std::get_if<shell::KeyEvent>(&out);
    ASSERT_NE(key, nullptr);
    EXPECT_EQ(key->key, shell::k_key_f5);
    EXPECT_FALSE(key->down);
    EXPECT_FALSE(key->repeat);
}

TEST(ToShellEventTest, MouseButtonCarriesButtonPositionClicksAndThePickAtThatPosition) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_RIGHT;
    event.button.down = true;
    event.button.clicks = 2;
    event.button.x = 12.0F;
    event.button.y = 34.0F;
    float seen_x = -1.0F;
    float seen_y = -1.0F;
    WorldPicker const pick = [&](float x, float y) -> std::optional<Vec3d> {
        seen_x = x;
        seen_y = y;
        return Vec3d{1.0, 2.0, 3.0};
    };
    shell::ShellEvent const out = toShellEvent(event, pick);
    auto const* button = std::get_if<shell::MouseButtonEvent>(&out);
    ASSERT_NE(button, nullptr);
    EXPECT_EQ(button->button, shell::k_button_right);
    EXPECT_TRUE(button->down);
    EXPECT_EQ(button->clicks, 2);
    EXPECT_FLOAT_EQ(button->x, 12.0F);
    EXPECT_FLOAT_EQ(button->y, 34.0F);
    EXPECT_FLOAT_EQ(seen_x, 12.0F);
    EXPECT_FLOAT_EQ(seen_y, 34.0F);
    ASSERT_TRUE(button->world_pick.has_value());
    EXPECT_DOUBLE_EQ(button->world_pick->x, 1.0);
    EXPECT_DOUBLE_EQ(button->world_pick->y, 2.0);
    EXPECT_DOUBLE_EQ(button->world_pick->z, 3.0);
}

TEST(ToShellEventTest, MouseButtonWithNothingUnderTheCursorHasNoPick) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = false;
    event.button.clicks = 1;
    shell::ShellEvent const out = toShellEvent(event, noPick);
    auto const* button = std::get_if<shell::MouseButtonEvent>(&out);
    ASSERT_NE(button, nullptr);
    EXPECT_EQ(button->button, shell::k_button_left);
    EXPECT_FALSE(button->down);
    EXPECT_FALSE(button->world_pick.has_value());
}

TEST(ToShellEventTest, MotionCarriesPositionAndRelativeMotion) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 5.0F;
    event.motion.y = 6.0F;
    event.motion.xrel = -1.5F;
    event.motion.yrel = 2.5F;
    shell::ShellEvent const out = toShellEvent(event, noPick);
    auto const* motion = std::get_if<shell::MouseMotionEvent>(&out);
    ASSERT_NE(motion, nullptr);
    EXPECT_FLOAT_EQ(motion->x, 5.0F);
    EXPECT_FLOAT_EQ(motion->y, 6.0F);
    EXPECT_FLOAT_EQ(motion->dx, -1.5F);
    EXPECT_FLOAT_EQ(motion->dy, 2.5F);
}

SDL_Event wheelEvent(float y, SDL_MouseWheelDirection direction) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.y = y;
    event.wheel.direction = direction;
    event.wheel.mouse_x = 7.0F;
    event.wheel.mouse_y = 8.0F;
    return event;
}

TEST(ToShellEventTest, WheelCarriesVerticalNotchesAndCursorPosition) {
    shell::ShellEvent const out = toShellEvent(wheelEvent(1.0F, SDL_MOUSEWHEEL_NORMAL), noPick);
    auto const* wheel = std::get_if<shell::MouseWheelEvent>(&out);
    ASSERT_NE(wheel, nullptr);
    EXPECT_FLOAT_EQ(wheel->notches, 1.0F);
    EXPECT_FLOAT_EQ(wheel->x, 7.0F);
    EXPECT_FLOAT_EQ(wheel->y, 8.0F);
}

TEST(ToShellEventTest, FractionalWheelYGivesFractionalNotches) {
    shell::ShellEvent const out = toShellEvent(wheelEvent(0.25F, SDL_MOUSEWHEEL_NORMAL), noPick);
    ASSERT_TRUE(std::holds_alternative<shell::MouseWheelEvent>(out));
    EXPECT_FLOAT_EQ(std::get<shell::MouseWheelEvent>(out).notches, 0.25F);
}

TEST(ToShellEventTest, FlippedWheelDirectionIsNegated) {
    shell::ShellEvent const normal = toShellEvent(wheelEvent(2.0F, SDL_MOUSEWHEEL_NORMAL), noPick);
    shell::ShellEvent const flipped =
        toShellEvent(wheelEvent(2.0F, SDL_MOUSEWHEEL_FLIPPED), noPick);
    ASSERT_TRUE(std::holds_alternative<shell::MouseWheelEvent>(normal));
    ASSERT_TRUE(std::holds_alternative<shell::MouseWheelEvent>(flipped));
    EXPECT_FLOAT_EQ(std::get<shell::MouseWheelEvent>(flipped).notches,
                    -std::get<shell::MouseWheelEvent>(normal).notches);
}

TEST(ToShellEventTest, TextInputBecomesTextInputEvent) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    EXPECT_TRUE(std::holds_alternative<shell::TextInputEvent>(toShellEvent(event, noPick)));
}

TEST(ToShellEventTest, PixelSizeChangeCarriesTheNewSize) {
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    event.window.data1 = 640;
    event.window.data2 = 480;
    shell::ShellEvent const out = toShellEvent(event, noPick);
    auto const* size = std::get_if<shell::PixelSizeEvent>(&out);
    ASSERT_NE(size, nullptr);
    EXPECT_EQ(size->width, 640);
    EXPECT_EQ(size->height, 480);
}

TEST(ToShellEventTest, QuitBecomesQuitEvent) {
    SDL_Event event{};
    event.type = SDL_EVENT_QUIT;
    EXPECT_TRUE(std::holds_alternative<shell::QuitEvent>(toShellEvent(event, noPick)));
}

TEST(ToShellEventTest, AnyOtherEventBecomesOtherEvent) {
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    EXPECT_TRUE(std::holds_alternative<shell::OtherEvent>(toShellEvent(event, noPick)));
}

}  // namespace
}  // namespace unbound::app
