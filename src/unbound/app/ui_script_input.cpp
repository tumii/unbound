/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/ui_script_input.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <sstream>
#include <variant>

#include "src/unbound/shell/frame_inputs.hpp"

namespace unbound::app {

namespace {

/// \brief The SDL modifier bit of a modifier scancode, SDL_KMOD_NONE for any other key.
SDL_Keymod modifierOf(int scancode) {
    switch (scancode) {
        case SDL_SCANCODE_LSHIFT:
            return SDL_KMOD_LSHIFT;
        case SDL_SCANCODE_RSHIFT:
            return SDL_KMOD_RSHIFT;
        case SDL_SCANCODE_LCTRL:
            return SDL_KMOD_LCTRL;
        case SDL_SCANCODE_RCTRL:
            return SDL_KMOD_RCTRL;
        case SDL_SCANCODE_LALT:
            return SDL_KMOD_LALT;
        case SDL_SCANCODE_RALT:
            return SDL_KMOD_RALT;
        case SDL_SCANCODE_LGUI:
            return SDL_KMOD_LGUI;
        case SDL_SCANCODE_RGUI:
            return SDL_KMOD_RGUI;
        default:
            return SDL_KMOD_NONE;
    }
}

/// \brief The SDL button number (1 left, 2 middle, 3 right) of a script button.
std::uint8_t sdlButton(UiScriptButton button) {
    switch (button) {
        case UiScriptButton::k_left:
            return SDL_BUTTON_LEFT;
        case UiScriptButton::k_middle:
            return SDL_BUTTON_MIDDLE;
        case UiScriptButton::k_right:
            return SDL_BUTTON_RIGHT;
    }
    return SDL_BUTTON_LEFT;
}

}  // namespace

UiScriptParse loadUiScript(std::string const& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return UiScriptParse{std::nullopt, "--ui-script: cannot read " + path};
    std::ostringstream contents;
    contents << file.rdbuf();
    if (file.bad()) return UiScriptParse{std::nullopt, "--ui-script: cannot read " + path};
    UiScriptParse parsed =
        parseUiScript(contents.str(), [](std::string_view name) -> std::optional<int> {
            SDL_Scancode const code = SDL_GetScancodeFromName(std::string(name).c_str());
            if (code == SDL_SCANCODE_UNKNOWN) return std::nullopt;
            return static_cast<int>(code);
        });
    if (!parsed.error.empty()) parsed.error = "--ui-script: " + path + ": " + parsed.error;
    return parsed;
}

std::pair<float, float> uiScriptToWindow(float x, float y, int w, int h, int window_w,
                                         int window_h) {
    return {x * static_cast<float>(window_w) / static_cast<float>(w),
            y * static_cast<float>(window_h) / static_cast<float>(h)};
}

bool isUiScriptReplacedEvent(SDL_Event const& event) {
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_WHEEL:
        case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_TEXT_EDITING:
            return true;
        default:
            return false;
    }
}

UiScriptInjector::UiScriptInjector(UiScript script, std::function<SDL_Keycode(SDL_Scancode)> key_of)
    : m_player(std::move(script)), m_key_of(std::move(key_of)) {}

UiScriptFrame UiScriptInjector::inject(std::int64_t now_ns, UiScriptWindow const& window,
                                       FramePump* pump, WorldPicker const& pick_world,
                                       CursorRayer const& cursor_ray) {
    if (!m_start_ns) m_start_ns = now_ns;
    UiScriptFrame frame = m_player.advance((now_ns - *m_start_ns) / 1'000'000);
    if (!m_running) return frame;

    std::size_t kept = 0;
    for (std::size_t i = 0; i < pump->raw.size(); ++i) {
        if (isUiScriptReplacedEvent(pump->raw[i])) continue;
        if (kept != i) {
            pump->raw[kept] = pump->raw[i];
            pump->inputs.events[kept] = std::move(pump->inputs.events[i]);
        }
        ++kept;
    }
    pump->raw.resize(kept);
    pump->inputs.events.resize(kept);
    m_text.clear();

    UiScript const& script = m_player.script();
    auto const map = [&](float x, float y) {
        return uiScriptToWindow(x, y, script.width, script.height, window.width, window.height);
    };
    auto const push = [&](SDL_Event event) {
        event.common.timestamp = SDL_GetTicksNS();
        shell::ShellEvent converted = toShellEvent(event, pick_world);
        if (auto* const button = std::get_if<shell::MouseButtonEvent>(&converted)) {
            button->cursor_ray = cursor_ray(button->x, button->y);
        }
        pump->raw.push_back(event);
        pump->inputs.events.push_back(std::move(converted));
    };
    auto const motion = [&](std::pair<float, float> at, float xrel, float yrel, bool force) {
        if (!force && m_sent == at) return;
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.windowID = window.id;
        event.motion.which = 0;
        event.motion.state = m_buttons;
        event.motion.x = at.first;
        event.motion.y = at.second;
        event.motion.xrel = xrel;
        event.motion.yrel = yrel;
        push(event);
        m_sent = at;
    };

    for (UiScriptFrame::Timed const& timed : frame.edges) {
        UiScriptEdge const& edge = timed.edge;
        if (edge.kind == UiScriptEdge::Kind::k_mark || edge.kind == UiScriptEdge::Kind::k_quit) {
            continue;
        }
        std::pair<float, float> const at = map(timed.x, timed.y);
        motion(at, 0.0F, 0.0F, false);
        SDL_Event event{};
        if (edge.kind == UiScriptEdge::Kind::k_button) {
            std::uint32_t const bit = 1U << static_cast<unsigned>(edge.button);
            m_buttons = edge.down ? (m_buttons | bit) : (m_buttons & ~bit);
            event.type = edge.down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            event.button.windowID = window.id;
            event.button.which = 0;
            event.button.button = sdlButton(edge.button);
            event.button.down = edge.down;
            event.button.clicks = 1;
            event.button.x = at.first;
            event.button.y = at.second;
        } else if (edge.kind == UiScriptEdge::Kind::k_key) {
            auto const it = std::ranges::lower_bound(m_held_keys, edge.scancode);
            bool const present = it != m_held_keys.end() && *it == edge.scancode;
            if (edge.down && !present) m_held_keys.insert(it, edge.scancode);
            if (!edge.down && present) m_held_keys.erase(it);
            SDL_Keymod mod = SDL_KMOD_NONE;
            for (int const held : m_held_keys) mod |= modifierOf(held);
            auto const scancode = static_cast<SDL_Scancode>(edge.scancode);
            event.type = edge.down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            event.key.windowID = window.id;
            event.key.which = 0;
            event.key.scancode = scancode;
            event.key.key = m_key_of(scancode);
            event.key.mod = mod;
            event.key.down = edge.down;
            event.key.repeat = false;
        } else {
            m_text.push_back(edge.text);
            event.type = SDL_EVENT_TEXT_INPUT;
            event.text.windowID = window.id;
            event.text.text = m_text.back().c_str();
        }
        push(event);
    }
    m_cursor = map(frame.cursor_x, frame.cursor_y);
    bool const looking = frame.look_dx != 0.0F || frame.look_dy != 0.0F;
    motion(m_cursor, frame.look_dx, frame.look_dy, looking);

    shell::FrameInputs& inputs = pump->inputs;
    inputs.mouse_x = m_cursor.first;
    inputs.mouse_y = m_cursor.second;
    inputs.mouse_buttons = frame.buttons;
    inputs.mouse_dx = frame.look_dx;
    inputs.mouse_dy = frame.look_dy;
    inputs.held_keys.assign(SDL_SCANCODE_COUNT, false);
    for (int const key : frame.held_keys) {
        if (key >= 0 && key < SDL_SCANCODE_COUNT)
            inputs.held_keys[static_cast<std::size_t>(key)] = true;
    }
    if (frame.finished) m_running = false;
    return frame;
}

bool UiScriptInjector::running() const { return m_running; }

std::pair<float, float> UiScriptInjector::cursorWindow() const { return m_cursor; }

std::pair<int, int> UiScriptInjector::scriptSize() const {
    return {m_player.script().width, m_player.script().height};
}

void drawUiScriptCursor(ImDrawList* draw_list, ImVec2 tip) {
    static constexpr std::array<ImVec2, 7> k_outline{ImVec2(0, 0),  ImVec2(0, 16),  ImVec2(4, 12),
                                                     ImVec2(7, 19), ImVec2(10, 18), ImVec2(7, 11),
                                                     ImVec2(12, 11)};
    std::array<ImVec2, k_outline.size()> points{};
    for (std::size_t i = 0; i < k_outline.size(); ++i) {
        points[i] = ImVec2(tip.x + k_outline[i].x, tip.y + k_outline[i].y);
    }
    auto const count = static_cast<int>(points.size());
    draw_list->AddConcavePolyFilled(points.data(), count, IM_COL32(255, 255, 255, 255));
    draw_list->AddPolyline(points.data(), count, IM_COL32(0, 0, 0, 255), ImDrawFlags_Closed, 1.0F);
}

}  // namespace unbound::app
