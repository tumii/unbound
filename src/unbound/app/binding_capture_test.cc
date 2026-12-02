/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/binding_capture.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

// captureBinding/mouseButtonBindingName's own contract (app/binding_capture.hpp): one SDL event
// in, an assign/clear/cancel/none capture out. No SDL init needed -- SDL_GetScancodeName reads a
// static table that exists without a running SDL_Init/window.
namespace unbound::app {
namespace {

SDL_Event keyDownEvent(SDL_Scancode scancode) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = scancode;
    return event;
}

SDL_Event mouseButtonDownEvent(std::uint8_t button) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = button;
    return event;
}

SDL_Event wheelEvent(float y, SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.y = y;
    event.wheel.direction = direction;
    return event;
}

// -- mouseButtonBindingName -----------------------------------------------------------------

TEST(MouseButtonBindingNameTest, IndicesOneThroughFiveNameTheFiveButtons) {
    EXPECT_EQ(mouseButtonBindingName(SDL_BUTTON_LEFT), "Mouse Left");
    EXPECT_EQ(mouseButtonBindingName(SDL_BUTTON_RIGHT), "Mouse Right");
    EXPECT_EQ(mouseButtonBindingName(SDL_BUTTON_MIDDLE), "Mouse Middle");
    EXPECT_EQ(mouseButtonBindingName(SDL_BUTTON_X1), "Mouse X1");
    EXPECT_EQ(mouseButtonBindingName(SDL_BUTTON_X2), "Mouse X2");
}

TEST(MouseButtonBindingNameTest, IndexZeroAndSixAreEmpty) {
    EXPECT_TRUE(mouseButtonBindingName(0).empty());
    EXPECT_TRUE(mouseButtonBindingName(6).empty());
}

// -- captureBinding: SDL_EVENT_KEY_DOWN ------------------------------------------------------

TEST(CaptureBindingTest, NamedScancodeAssignsSdlsOwnScancodeName) {
    BindingCapture const capture = captureBinding(keyDownEvent(SDL_SCANCODE_A));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_assign);
    EXPECT_EQ(capture.name, SDL_GetScancodeName(SDL_SCANCODE_A));
    EXPECT_FALSE(capture.name.empty());
}

TEST(CaptureBindingTest, EscapeCancels) {
    BindingCapture const capture = captureBinding(keyDownEvent(SDL_SCANCODE_ESCAPE));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_cancel);
}

TEST(CaptureBindingTest, BackspaceClears) {
    BindingCapture const capture = captureBinding(keyDownEvent(SDL_SCANCODE_BACKSPACE));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_clear);
}

// SDL_SCANCODE_RESERVED (400-500) is a publicly documented scancode SDL never assigns a name to
// (SDL_GetScancodeName returns "" for it) -- the caller keeps capturing.
TEST(CaptureBindingTest, AScancodeWithNoSdlNameIsNone) {
    ASSERT_TRUE(std::string(SDL_GetScancodeName(SDL_SCANCODE_RESERVED)).empty())
        << "test setup: SDL_SCANCODE_RESERVED must be an unnamed scancode";
    BindingCapture const capture = captureBinding(keyDownEvent(SDL_SCANCODE_RESERVED));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_none);
}

// -- captureBinding: SDL_EVENT_MOUSE_BUTTON_DOWN ---------------------------------------------

TEST(CaptureBindingTest, EachOfTheFiveMouseButtonsAssignsItsOwnName) {
    for (std::uint8_t button :
         {SDL_BUTTON_LEFT, SDL_BUTTON_MIDDLE, SDL_BUTTON_RIGHT, SDL_BUTTON_X1, SDL_BUTTON_X2}) {
        BindingCapture const capture = captureBinding(mouseButtonDownEvent(button));
        EXPECT_EQ(capture.kind, BindingCaptureKind::k_assign) << static_cast<int>(button);
        EXPECT_EQ(capture.name, mouseButtonBindingName(button)) << static_cast<int>(button);
    }
}

TEST(CaptureBindingTest, MouseButtonIndexNineIsNone) {
    BindingCapture const capture = captureBinding(mouseButtonDownEvent(9));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_none);
}

// -- captureBinding: SDL_EVENT_MOUSE_WHEEL ---------------------------------------------------

TEST(CaptureBindingTest, PositiveYAssignsMouseWheelUp) {
    BindingCapture const capture = captureBinding(wheelEvent(1.0f));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_assign);
    EXPECT_EQ(capture.name, "Mouse Wheel Up");
}

TEST(CaptureBindingTest, NegativeYAssignsMouseWheelDown) {
    BindingCapture const capture = captureBinding(wheelEvent(-1.0f));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_assign);
    EXPECT_EQ(capture.name, "Mouse Wheel Down");
}

TEST(CaptureBindingTest, ZeroYIsNone) {
    BindingCapture const capture = captureBinding(wheelEvent(0.0f));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_none);
}

// SDL_MOUSEWHEEL_FLIPPED inverts the sign before the up/down decision: the same raw y = +1 that
// means "up" under SDL_MOUSEWHEEL_NORMAL means "down" once flipped.
TEST(CaptureBindingTest, FlippedDirectionInvertsWhichNameAPositiveYAssigns) {
    BindingCapture const capture = captureBinding(wheelEvent(1.0f, SDL_MOUSEWHEEL_FLIPPED));
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_assign);
    EXPECT_EQ(capture.name, "Mouse Wheel Down");
}

// -- captureBinding: every other event type --------------------------------------------------

TEST(CaptureBindingTest, AnUnrelatedEventTypeIsNone) {
    SDL_Event event{};
    event.type = SDL_EVENT_QUIT;
    BindingCapture const capture = captureBinding(event);
    EXPECT_EQ(capture.kind, BindingCaptureKind::k_none);
}

}  // namespace
}  // namespace unbound::app
