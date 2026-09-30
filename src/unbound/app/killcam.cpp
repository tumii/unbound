#include "src/unbound/app/killcam.hpp"

#include <algorithm>

namespace unbound::app {

namespace {

constexpr float k_reference_screen_height_px = 1080.0f;
constexpr std::int64_t k_ns_per_tenth_second = 100'000'000;

/// \brief Whether `scancode` is one of `keys`.
bool contains(std::vector<int> const& keys, int scancode) {
    return std::ranges::find(keys, scancode) != keys.end();
}

/// \brief The kill-cam verdict for a fresh key press (see classifyKillCamInput).
KillCamInput classifyKeyDown(KillCamInputEvent const& event, KillCamBindings const& bindings,
                             bool spawn_ready) {
    int const key = event.scancode;
    bool const window_mode_key = contains(bindings.window_mode, key) ||
                                 (event.alt && contains(bindings.window_mode_with_alt, key));
    if (window_mode_key || contains(bindings.screenshot, key)) return KillCamInput::k_ignore;
    if (contains(bindings.spawn_now, key)) {
        return spawn_ready ? KillCamInput::k_spawn_now : KillCamInput::k_ignore;
    }
    if (contains(bindings.playback, key) || contains(bindings.camera, key)) {
        return KillCamInput::k_interact;
    }
    return KillCamInput::k_skip;
}

/// \brief The kill-cam verdict for a mouse button press (see classifyKillCamInput).
KillCamInput classifyMouseDown(KillCamMouseButton button, bool spawn_ready, bool over_hud_action,
                               bool over_spawn_button) {
    switch (button) {
        case KillCamMouseButton::k_right:
            return KillCamInput::k_interact;
        case KillCamMouseButton::k_left:
            if (over_spawn_button) {
                return spawn_ready ? KillCamInput::k_spawn_now : KillCamInput::k_ignore;
            }
            return over_hud_action ? KillCamInput::k_interact : KillCamInput::k_skip;
        case KillCamMouseButton::k_none:
        case KillCamMouseButton::k_middle:
        case KillCamMouseButton::k_other:
            return KillCamInput::k_skip;
    }
    return KillCamInput::k_skip;
}

}  // namespace

bool startsKillCam(MatchEventData const& event, std::uint64_t local_agent) {
    return event.kind == MatchEventKind::k_kill && event.subject_agent == local_agent &&
           event.other_agent != event.subject_agent && event.detail != k_kill_detail_environment &&
           event.detail != k_kill_detail_collision;
}

KillCamInput classifyKillCamInput(KillCamInputEvent const& event, KillCamBindings const& bindings,
                                  bool spawn_ready, bool over_hud_action, bool over_spawn_button) {
    switch (event.kind) {
        case KillCamInputKind::k_key_down:
            if (event.repeat) return KillCamInput::k_ignore;
            return classifyKeyDown(event, bindings, spawn_ready);
        case KillCamInputKind::k_mouse_down:
            return classifyMouseDown(event.button, spawn_ready, over_hud_action, over_spawn_button);
        case KillCamInputKind::k_wheel:
            return KillCamInput::k_interact;
        case KillCamInputKind::k_key_up:
        case KillCamInputKind::k_mouse_up:
        case KillCamInputKind::k_motion:
            return KillCamInput::k_ignore;
    }
    return KillCamInput::k_ignore;
}

std::string killCamLabel(std::string_view killer_name) {
    return "KILLCAM · " + std::string(killer_name);
}

std::string spawnButtonText(NanosecondI64 hold_left, bool ready) {
    if (ready) return "SPAWN NOW";
    std::int64_t const left_ns = toNanos(hold_left);
    if (left_ns <= 0) return {};
    std::int64_t const tenths = (left_ns + (k_ns_per_tenth_second / 2)) / k_ns_per_tenth_second;
    return "spawning in " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " s";
}

ScreenRect spawnButtonRect(int screen_width, int screen_height) {
    float const scale = static_cast<float>(screen_height) / k_reference_screen_height_px;
    float const width = std::max(k_spawn_button_min_width_px, k_spawn_button_width_px * scale);
    float const height = std::max(k_spawn_button_min_height_px, k_spawn_button_height_px * scale);
    float const centre_x = static_cast<float>(screen_width) * 0.5f;
    float const centre_y =
        static_cast<float>(screen_height) * k_spawn_button_centre_height_fraction;
    return ScreenRect{centre_x - (width * 0.5f), centre_y - (height * 0.5f), width, height};
}

bool rectContains(ScreenRect const& rect, float x, float y) {
    return x >= rect.x && x <= rect.x + rect.width && y >= rect.y && y <= rect.y + rect.height;
}

}  // namespace unbound::app
