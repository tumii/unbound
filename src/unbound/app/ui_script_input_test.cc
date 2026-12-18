/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/ui_script_input.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/app/frame_pump.hpp"
#include "src/unbound/app/ui_script.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "unbound/common/vec3.hpp"

// The SDL edge of a UI script with hand-built SDL_Events and FramePumps: no window, no SDL_Init.
namespace unbound::app {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_start_ns = 5'000 * k_ms;
constexpr SDL_WindowID k_window_id = 7;

std::optional<Vec3d> noPick(float /*x*/, float /*y*/) { return std::nullopt; }
std::optional<Ray3d> noRay(float /*x*/, float /*y*/) { return std::nullopt; }

SDL_Keycode fakeKeyOf(SDL_Scancode scancode) {
    return static_cast<SDL_Keycode>(1000 + static_cast<int>(scancode));
}

std::optional<int> sdlKey(std::string_view name) {
    SDL_Scancode const code = SDL_GetScancodeFromName(std::string(name).c_str());
    if (code == SDL_SCANCODE_UNKNOWN) return std::nullopt;
    return static_cast<int>(code);
}

UiScript scriptOf(std::string_view text) {
    UiScriptParse result = parseUiScript(text, sdlKey);
    EXPECT_EQ(result.error, "") << text;
    return result.script.value_or(UiScript{});
}

SDL_Event realKey() {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_A;
    event.key.down = true;
    return event;
}

SDL_Event realMotion() {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 3.0F;
    event.motion.y = 4.0F;
    return event;
}

SDL_Event quitEvent() {
    SDL_Event event{};
    event.type = SDL_EVENT_QUIT;
    return event;
}

FramePump pumpOf(std::vector<SDL_Event> const& raw) {
    FramePump pump;
    pump.raw = raw;
    for (SDL_Event const& event : raw) pump.inputs.events.push_back(toShellEvent(event, noPick));
    return pump;
}

FramePump realPump() { return pumpOf({realKey(), realMotion(), quitEvent()}); }

std::vector<SDL_Event> keysOf(FramePump const& pump) {
    std::vector<SDL_Event> out;
    for (SDL_Event const& event : pump.raw) {
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP)
            out.push_back(event);
    }
    return out;
}

std::vector<SDL_Event> scripted(FramePump const& pump) {
    std::vector<SDL_Event> out;
    for (SDL_Event const& event : pump.raw) {
        if (event.type != SDL_EVENT_QUIT) out.push_back(event);
    }
    return out;
}

UiScriptWindow const k_window{.id = k_window_id, .width = 200, .height = 200};

// --- uiScriptToWindow ----------------------------------------------------------------------

TEST(UiScriptToWindowTest, IdentityAtEqualSizes) {
    auto const [x, y] = uiScriptToWindow(123.0F, 45.0F, 640, 480, 640, 480);
    EXPECT_FLOAT_EQ(x, 123.0F);
    EXPECT_FLOAT_EQ(y, 45.0F);
}

TEST(UiScriptToWindowTest, HalvesAtAHalfSizeWindow) {
    auto const [x, y] = uiScriptToWindow(1000.0F, 600.0F, 1920, 1080, 960, 540);
    EXPECT_FLOAT_EQ(x, 500.0F);
    EXPECT_FLOAT_EQ(y, 300.0F);
}

TEST(UiScriptToWindowTest, CornersMapToCorners) {
    auto const [x0, y0] = uiScriptToWindow(0.0F, 0.0F, 1920, 1080, 1280, 720);
    EXPECT_FLOAT_EQ(x0, 0.0F);
    EXPECT_FLOAT_EQ(y0, 0.0F);
    auto const [x1, y1] = uiScriptToWindow(1920.0F, 1080.0F, 1920, 1080, 1280, 720);
    EXPECT_FLOAT_EQ(x1, 1280.0F);
    EXPECT_FLOAT_EQ(y1, 720.0F);
}

// --- isUiScriptReplacedEvent ---------------------------------------------------------------

TEST(IsUiScriptReplacedEventTest, KeyboardMouseAndTextAreReplaced) {
    for (SDL_EventType const type :
         {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP, SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_BUTTON_DOWN,
          SDL_EVENT_MOUSE_BUTTON_UP, SDL_EVENT_MOUSE_WHEEL, SDL_EVENT_TEXT_INPUT,
          SDL_EVENT_TEXT_EDITING}) {
        SDL_Event event{};
        event.type = type;
        EXPECT_TRUE(isUiScriptReplacedEvent(event)) << type;
    }
}

TEST(IsUiScriptReplacedEventTest, QuitAndWindowEventsAreNot) {
    for (SDL_EventType const type :
         {SDL_EVENT_QUIT, SDL_EVENT_WINDOW_RESIZED, SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED,
          SDL_EVENT_WINDOW_FOCUS_LOST, SDL_EVENT_WINDOW_CLOSE_REQUESTED}) {
        SDL_Event event{};
        event.type = type;
        EXPECT_FALSE(isUiScriptReplacedEvent(event)) << type;
    }
}

// --- UiScriptInjector ----------------------------------------------------------------------

TEST(UiScriptInjectorTest, RealKeyboardAndMouseAreRemovedAndOtherEventsStay) {
    UiScriptInjector injector(scriptOf("size 100 100\nwait 100\n"), fakeKeyOf);
    FramePump pump = realPump();
    (void)injector.inject(k_start_ns, k_window, &pump, noPick, noRay);
    ASSERT_EQ(pump.raw.size(), pump.inputs.events.size());
    int quits = 0;
    for (std::size_t i = 0; i < pump.raw.size(); ++i) {
        EXPECT_NE(pump.raw[i].type, SDL_EVENT_KEY_DOWN);
        if (pump.raw[i].type == SDL_EVENT_MOUSE_MOTION) {
            EXPECT_EQ(pump.raw[i].motion.windowID, k_window_id);  // a scripted one, not the real
        }
        if (pump.raw[i].type == SDL_EVENT_QUIT) {
            ++quits;
            EXPECT_TRUE(std::holds_alternative<shell::QuitEvent>(pump.inputs.events[i]));
        }
    }
    EXPECT_EQ(quits, 1);
}

TEST(UiScriptInjectorTest, RawAndShellEventsStayAlignedWithMatchingKinds) {
    UiScriptInjector injector(
        scriptOf("size 100 100\nmove 20 30 0\nclick\nkey Y\ntype ab\nwait 50\n"), fakeKeyOf);
    for (std::int64_t const ms : {0, 40, 100, 200, 400}) {
        FramePump pump = realPump();
        (void)injector.inject(k_start_ns + ms * k_ms, k_window, &pump, noPick, noRay);
        ASSERT_EQ(pump.raw.size(), pump.inputs.events.size()) << ms;
        for (std::size_t i = 0; i < pump.raw.size(); ++i) {
            shell::ShellEvent const& shell_event = pump.inputs.events[i];
            switch (pump.raw[i].type) {
                case SDL_EVENT_KEY_DOWN:
                case SDL_EVENT_KEY_UP:
                    EXPECT_TRUE(std::holds_alternative<shell::KeyEvent>(shell_event));
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    EXPECT_TRUE(std::holds_alternative<shell::MouseMotionEvent>(shell_event));
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    EXPECT_TRUE(std::holds_alternative<shell::MouseButtonEvent>(shell_event));
                    break;
                case SDL_EVENT_TEXT_INPUT:
                    EXPECT_TRUE(std::holds_alternative<shell::TextInputEvent>(shell_event));
                    break;
                case SDL_EVENT_QUIT:
                    EXPECT_TRUE(std::holds_alternative<shell::QuitEvent>(shell_event));
                    break;
                default:
                    ADD_FAILURE() << "unexpected event type " << pump.raw[i].type;
            }
        }
    }
}

TEST(UiScriptInjectorTest, AClickIsAMotionToTheCursorThenAButtonDown) {
    UiScriptInjector injector(scriptOf("size 100 100\nmove 20 30 0\nclick\nwait 100\n"), fakeKeyOf);
    FramePump pump = realPump();
    UiScriptFrame const frame = injector.inject(k_start_ns, k_window, &pump, noPick, noRay);
    EXPECT_EQ(frame.buttons, 1U);
    std::vector<SDL_Event> const events = scripted(pump);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].type, SDL_EVENT_MOUSE_MOTION);
    EXPECT_FLOAT_EQ(events[0].motion.x, 40.0F);
    EXPECT_FLOAT_EQ(events[0].motion.y, 60.0F);
    EXPECT_EQ(events[0].motion.windowID, k_window_id);
    EXPECT_EQ(events[1].type, SDL_EVENT_MOUSE_BUTTON_DOWN);
    EXPECT_EQ(events[1].button.button, SDL_BUTTON_LEFT);
    EXPECT_TRUE(events[1].button.down);
    EXPECT_EQ(events[1].button.clicks, 1);
    EXPECT_FLOAT_EQ(events[1].button.x, 40.0F);
    EXPECT_FLOAT_EQ(events[1].button.y, 60.0F);
    EXPECT_EQ(events[1].button.windowID, k_window_id);
    EXPECT_FLOAT_EQ(pump.inputs.mouse_x, 40.0F);
    EXPECT_FLOAT_EQ(pump.inputs.mouse_y, 60.0F);
    EXPECT_EQ(pump.inputs.mouse_buttons, SDL_BUTTON_LMASK);
    auto const [cx, cy] = injector.cursorWindow();
    EXPECT_FLOAT_EQ(cx, 40.0F);
    EXPECT_FLOAT_EQ(cy, 60.0F);
}

TEST(UiScriptInjectorTest, MouseButtonsUseTheSdlMasks) {
    UiScriptInjector injector(scriptOf("size 100 100\ndown middle\nwait 10\ndown right\nwait 10\n"),
                              fakeKeyOf);
    FramePump first = realPump();
    (void)injector.inject(k_start_ns, k_window, &first, noPick, noRay);
    EXPECT_EQ(first.inputs.mouse_buttons, SDL_BUTTON_MMASK);
    FramePump second = realPump();
    (void)injector.inject(k_start_ns + 15 * k_ms, k_window, &second, noPick, noRay);
    EXPECT_EQ(second.inputs.mouse_buttons, SDL_BUTTON_MMASK | SDL_BUTTON_RMASK);
    bool saw_right = false;
    for (SDL_Event const& event : scripted(second)) {
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            EXPECT_EQ(event.button.button, SDL_BUTTON_RIGHT);
            saw_right = true;
        }
        if (event.type == SDL_EVENT_MOUSE_MOTION)
            EXPECT_EQ(event.motion.state, SDL_BUTTON_MMASK | SDL_BUTTON_RMASK);
    }
    EXPECT_TRUE(saw_right);
}

TEST(UiScriptInjectorTest, HeldKeysCoverEveryScancodeWithTheHeldKeySet) {
    UiScriptInjector injector(scriptOf("size 100 100\nkeydown Y\nwait 10\n"), fakeKeyOf);
    FramePump pump = realPump();
    (void)injector.inject(k_start_ns, k_window, &pump, noPick, noRay);
    ASSERT_EQ(pump.inputs.held_keys.size(), static_cast<std::size_t>(SDL_SCANCODE_COUNT));
    for (std::size_t i = 0; i < pump.inputs.held_keys.size(); ++i) {
        EXPECT_EQ(pump.inputs.held_keys[i], i == SDL_SCANCODE_Y) << i;
    }
    std::vector<SDL_Event> const events = keysOf(pump);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].type, SDL_EVENT_KEY_DOWN);
    EXPECT_EQ(events[0].key.scancode, SDL_SCANCODE_Y);
    EXPECT_EQ(events[0].key.key, fakeKeyOf(SDL_SCANCODE_Y));
    EXPECT_TRUE(events[0].key.down);
    EXPECT_FALSE(events[0].key.repeat);
    EXPECT_EQ(events[0].key.windowID, k_window_id);
}

TEST(UiScriptInjectorTest, AKeyCarriesTheModifiersHeldAfterIt) {
    UiScriptInjector injector(scriptOf("size 100 100\nkeydown Left Shift\nkeydown Y\nwait 10\n"),
                              fakeKeyOf);
    FramePump pump = realPump();
    (void)injector.inject(k_start_ns, k_window, &pump, noPick, noRay);
    std::vector<SDL_Event> const events = keysOf(pump);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_NE(events[0].key.mod & SDL_KMOD_SHIFT, 0);
    EXPECT_NE(events[1].key.mod & SDL_KMOD_SHIFT, 0);
    EXPECT_EQ(events[1].key.mod & SDL_KMOD_CTRL, 0);
}

TEST(UiScriptInjectorTest, TextEventsPointAtTheirCodePoint) {
    UiScriptInjector injector(scriptOf("size 100 100\ntype a\xC3\xA9\nwait 10\n"), fakeKeyOf);
    std::vector<std::string> texts;
    for (std::int64_t const ms : {0, 500}) {
        FramePump pump = realPump();
        (void)injector.inject(k_start_ns + ms * k_ms, k_window, &pump, noPick, noRay);
        for (SDL_Event const& event : scripted(pump)) {
            if (event.type == SDL_EVENT_TEXT_INPUT) {
                ASSERT_NE(event.text.text, nullptr);
                texts.emplace_back(event.text.text);
                EXPECT_EQ(event.text.windowID, k_window_id);
            }
        }
    }
    EXPECT_EQ(texts, (std::vector<std::string>{"a", "\xC3\xA9"}));
}

TEST(UiScriptInjectorTest, LookCountsGoToTheLastMotionAndTheFrameDeltas) {
    UiScriptInjector injector(scriptOf("size 100 100\nlook 40 -20 100\n"), fakeKeyOf);
    FramePump first = realPump();
    (void)injector.inject(k_start_ns, k_window, &first, noPick, noRay);
    FramePump pump = realPump();
    UiScriptFrame const frame =
        injector.inject(k_start_ns + 50 * k_ms, k_window, &pump, noPick, noRay);
    EXPECT_FLOAT_EQ(pump.inputs.mouse_dx, frame.look_dx);
    EXPECT_FLOAT_EQ(pump.inputs.mouse_dy, frame.look_dy);
    EXPECT_NE(frame.look_dx, 0.0F);
    std::vector<SDL_Event> const events = scripted(pump);
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.back().type, SDL_EVENT_MOUSE_MOTION);
    EXPECT_FLOAT_EQ(events.back().motion.xrel, frame.look_dx);
    EXPECT_FLOAT_EQ(events.back().motion.yrel, frame.look_dy);
}

TEST(UiScriptInjectorTest, AfterFinishAFurtherInjectLeavesThePumpUntouched) {
    UiScriptInjector injector(scriptOf("size 100 100\nwait 10\n"), fakeKeyOf);
    EXPECT_TRUE(injector.running());
    FramePump first = realPump();
    (void)injector.inject(k_start_ns, k_window, &first, noPick, noRay);
    EXPECT_TRUE(injector.running());
    FramePump second = realPump();
    UiScriptFrame const last =
        injector.inject(k_start_ns + 20 * k_ms, k_window, &second, noPick, noRay);
    EXPECT_TRUE(last.finished);
    EXPECT_FALSE(injector.running());

    FramePump pump = realPump();
    pump.inputs.mouse_x = 11.0F;
    pump.inputs.mouse_buttons = 4;
    UiScriptFrame const after =
        injector.inject(k_start_ns + 40 * k_ms, k_window, &pump, noPick, noRay);
    EXPECT_TRUE(after.finished);
    EXPECT_TRUE(after.edges.empty());
    FramePump const untouched = realPump();
    ASSERT_EQ(pump.raw.size(), untouched.raw.size());
    for (std::size_t i = 0; i < pump.raw.size(); ++i) {
        EXPECT_EQ(pump.raw[i].type, untouched.raw[i].type);
    }
    EXPECT_EQ(pump.inputs.events.size(), untouched.inputs.events.size());
    EXPECT_FLOAT_EQ(pump.inputs.mouse_x, 11.0F);
    EXPECT_EQ(pump.inputs.mouse_buttons, 4U);
}

TEST(UiScriptInjectorTest, ScriptSizeAndCursorBeforeTheFirstInject) {
    UiScriptInjector const injector(scriptOf("size 320 240\nwait 1\n"), fakeKeyOf);
    EXPECT_EQ(injector.scriptSize(), (std::pair<int, int>{320, 240}));
    EXPECT_EQ(injector.cursorWindow(), (std::pair<float, float>{0.0F, 0.0F}));
}

TEST(UiScriptInjectorTest, TheFirstNoEdgeFrameSendsOneMotionToTheStartCentre) {
    UiScriptInjector injector(scriptOf("size 100 100\nwait 50\n"), fakeKeyOf);
    FramePump pump = realPump();
    (void)injector.inject(k_start_ns, k_window, &pump, noPick, noRay);
    std::vector<SDL_Event> const events = scripted(pump);
    ASSERT_EQ(events.size(), 1U);
    EXPECT_EQ(events[0].type, SDL_EVENT_MOUSE_MOTION);
    EXPECT_FLOAT_EQ(events[0].motion.x, 100.0F);
    EXPECT_FLOAT_EQ(events[0].motion.y, 100.0F);
    EXPECT_EQ(pump.raw.size(), 2U);
    FramePump later = realPump();
    (void)injector.inject(k_start_ns + 10 * k_ms, k_window, &later, noPick, noRay);
    EXPECT_TRUE(scripted(later).empty());
}

// --- loadUiScript --------------------------------------------------------------------------

TEST(LoadUiScriptTest, AMissingFileIsACannotReadError) {
    std::string const path = "no/such/dir/missing.uis";
    UiScriptParse const result = loadUiScript(path);
    EXPECT_FALSE(result.script.has_value());
    EXPECT_EQ(result.error, "--ui-script: cannot read " + path);
}

TEST(LoadUiScriptTest, AParseErrorNamesThePath) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    ASSERT_NE(tmp, nullptr);
    std::string const path = std::string(tmp) + "/bad.uis";
    {
        std::ofstream out(path);
        out << "size 64 64\nkey NoSuchKeyName\n";
    }
    UiScriptParse const result = loadUiScript(path);
    EXPECT_FALSE(result.script.has_value());
    EXPECT_EQ(result.error, "--ui-script: " + path + ": line 2: key: unknown key 'NoSuchKeyName'");
}

// The demo script shipped with the tool: parsed with SDL's key names and played in 16 ms frames.
TEST(LoadUiScriptTest, TheFunnelDemoParsesAndPlaysItsInputsInOrder) {
    UiScriptParse const result = loadUiScript("tools/capture/ui_script/funnel_demo.uis");
    ASSERT_EQ(result.error, "");
    ASSERT_TRUE(result.script.has_value());
    UiScriptPlayer player(*result.script);
    std::vector<UiScriptEdge> edges;
    for (std::int64_t t = 0;; t += 16) {
        UiScriptFrame const frame = player.advance(t);
        for (UiScriptFrame::Timed const& timed : frame.edges) {
            if (timed.edge.kind != UiScriptEdge::Kind::k_mark) edges.push_back(timed.edge);
        }
        if (frame.finished) {
            EXPECT_TRUE(frame.quit);
            break;
        }
    }
    using Kind = UiScriptEdge::Kind;
    struct Want {
        Kind kind;
        bool down;
        int scancode;
        std::string text;
    };
    std::vector<Want> const want{
        {Kind::k_button, true, 0, ""},
        {Kind::k_button, false, 0, ""},  // click AUTO
        {Kind::k_button, true, 0, ""},
        {Kind::k_button, false, 0, ""},  // click Clear
        {Kind::k_button, true, 0, ""},
        {Kind::k_button, false, 0, ""},  // drag
        {Kind::k_key, true, SDL_SCANCODE_Y, ""},
        {Kind::k_key, false, SDL_SCANCODE_Y, ""},
        {Kind::k_text, false, 0, "g"},
        {Kind::k_text, false, 0, "l"},
        {Kind::k_text, false, 0, " "},
        {Kind::k_text, false, 0, "h"},
        {Kind::k_text, false, 0, "f"},
        {Kind::k_key, true, SDL_SCANCODE_RETURN, ""},
        {Kind::k_key, false, SDL_SCANCODE_RETURN, ""},
        {Kind::k_quit, false, 0, ""},
    };
    ASSERT_EQ(edges.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        EXPECT_EQ(edges[i].kind, want[i].kind) << i;
        if (want[i].kind == Kind::k_button || want[i].kind == Kind::k_key) {
            EXPECT_EQ(edges[i].down, want[i].down) << i;
        }
        if (want[i].kind == Kind::k_button) EXPECT_EQ(edges[i].button, UiScriptButton::k_left);
        if (want[i].kind == Kind::k_key) EXPECT_EQ(edges[i].scancode, want[i].scancode) << i;
        if (want[i].kind == Kind::k_text) EXPECT_EQ(edges[i].text, want[i].text) << i;
    }
}

}  // namespace
}  // namespace unbound::app
