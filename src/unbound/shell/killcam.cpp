/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/killcam.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::app {

namespace {

constexpr float k_reference_screen_height_px = 1080.0f;
constexpr std::int64_t k_ns_per_tenth_second = 100'000'000;

/// \brief Whether `scancode` is one of `keys`.
bool contains(std::vector<int> const& keys, int scancode) {
    return std::ranges::find(keys, scancode) != keys.end();
}

/// \brief Whether a key down of `key` (Alt held: `alt`) is excluded from every skip and release:
///   a window-mode key, the screenshot key, a playback key or a camera key.
bool isViewerKey(KillCamBindings const& bindings, int key, bool alt) {
    bool const window_mode_key = contains(bindings.window_mode, key) ||
                                 (alt && contains(bindings.window_mode_with_alt, key));
    return window_mode_key || contains(bindings.screenshot, key) ||
           contains(bindings.playback, key) || contains(bindings.camera, key);
}

/// \brief Whether `event` is a fresh press of a `respawn` or `map` key that no earlier rule of
///   classifyKillCamInput claims, so its verdict is never gated.
bool isUngatedKeyDown(KillCamInputEvent const& event, KillCamBindings const& bindings) {
    if (event.kind != KillCamInputKind::k_key_down || event.repeat) return false;
    int const key = event.scancode;
    if (isViewerKey(bindings, key, event.alt)) return false;
    return contains(bindings.respawn, key) || contains(bindings.map, key);
}

/// \brief The kill-cam verdict for a fresh key press (see classifyKillCamInput).
/// \todo ISSUE 26-09-30-05 Kill-cam and follow announcement UI gaps
KillCamInput classifyKeyDown(KillCamInputEvent const& event, KillCamBindings const& bindings,
                             bool body_held) {
    int const key = event.scancode;
    bool const window_mode_key = contains(bindings.window_mode, key) ||
                                 (event.alt && contains(bindings.window_mode_with_alt, key));
    if (window_mode_key || contains(bindings.screenshot, key)) return KillCamInput::k_ignore;
    if (contains(bindings.playback, key) || contains(bindings.camera, key)) {
        return KillCamInput::k_interact;
    }
    KillCamInput const skip = body_held ? KillCamInput::k_skip_and_release : KillCamInput::k_skip;
    if (contains(bindings.respawn, key)) return skip;
    if (contains(bindings.map, key) || contains(bindings.screens, key)) return KillCamInput::k_skip;
    return skip;
}

/// \brief The kill-cam verdict for a mouse button press (see classifyKillCamInput).
KillCamInput classifyMouseDown(KillCamMouseButton button, bool spawn_ready, bool over_hud_action,
                               bool over_spawn_button, bool body_held) {
    KillCamInput const skip = body_held ? KillCamInput::k_skip_and_release : KillCamInput::k_skip;
    switch (button) {
        case KillCamMouseButton::k_right:
            return KillCamInput::k_interact;
        case KillCamMouseButton::k_left:
            if (over_spawn_button) {
                if (spawn_ready) return KillCamInput::k_spawn_now;
                return body_held ? KillCamInput::k_skip_and_release : KillCamInput::k_ignore;
            }
            return over_hud_action ? KillCamInput::k_interact : skip;
        case KillCamMouseButton::k_none:
        case KillCamMouseButton::k_middle:
        case KillCamMouseButton::k_other:
            return skip;
    }
    return skip;
}

/// \brief classifyKillCamInput's verdict before the `skip_allowed` gate.
KillCamInput classifyUngated(KillCamInputEvent const& event, KillCamBindings const& bindings,
                             bool spawn_ready, bool over_hud_action, bool over_spawn_button,
                             bool body_held) {
    switch (event.kind) {
        case KillCamInputKind::k_key_down:
            if (event.repeat) return KillCamInput::k_ignore;
            return classifyKeyDown(event, bindings, body_held);
        case KillCamInputKind::k_mouse_down:
            return classifyMouseDown(event.button, spawn_ready, over_hud_action, over_spawn_button,
                                     body_held);
        case KillCamInputKind::k_wheel:
            return KillCamInput::k_interact;
        case KillCamInputKind::k_key_up:
        case KillCamInputKind::k_mouse_up:
        case KillCamInputKind::k_motion:
            return KillCamInput::k_ignore;
    }
    return KillCamInput::k_ignore;
}

/// \brief `snappedPlaybackPercent(lround(from + (to - from) * fraction))`.
int interpolatedPercent(int from, int to, double fraction) {
    double const value = static_cast<double>(from) + (static_cast<double>(to - from) * fraction);
    return snappedPlaybackPercent(static_cast<int>(std::lround(value)));
}

}  // namespace

int killCamSlowMotionPercent(NanosecondI64 position, NanosecondI64 shot_time,
                             NanosecondI64 death_time) {
    std::int64_t const at = toNanos(position);
    std::int64_t const ramp_down = toNanos(k_killcam_slow_ramp_down_ns);
    std::int64_t const ramp_up = toNanos(k_killcam_slow_ramp_up_ns);
    std::int64_t const shot = toNanos(shot_time);
    std::int64_t const death = toNanos(death_time);
    if (at <= shot - ramp_down) return 100;
    if (at < shot) {
        double const f =
            static_cast<double>(at - (shot - ramp_down)) / static_cast<double>(ramp_down);
        return interpolatedPercent(100, k_killcam_slow_percent, f);
    }
    if (at <= death) return k_killcam_slow_percent;
    if (at < death + ramp_up) {
        double const g = static_cast<double>(at - death) / static_cast<double>(ramp_up);
        return interpolatedPercent(k_killcam_slow_percent, 100, g);
    }
    return 100;
}

NanosecondI64 killCamLead(NanosecondI64 respawn_delay) {
    NanosecondI64 const after_margin = respawn_delay - k_killcam_lead_respawn_margin_ns;
    if (toNanos(after_margin) <= 0) return 0 * ns;
    return std::min(after_margin, k_killcam_lead_cap_ns);
}

std::optional<DeathCause> localDeathCause(MatchEventData const& event, std::uint64_t local_agent,
                                          bool suicide_requested) {
    if (event.kind != MatchEventKind::k_kill || event.subject_agent != local_agent) {
        return std::nullopt;
    }
    if (event.other_agent != local_agent) return DeathCause::k_killed;
    return suicide_requested ? DeathCause::k_suicide : DeathCause::k_crater;
}

std::optional<std::uint64_t> killCamViewer(DeathCause cause, MatchEventData const& event) {
    switch (cause) {
        case DeathCause::k_killed:
            return event.other_agent;
        case DeathCause::k_crater:
            return event.subject_agent;
        case DeathCause::k_suicide:
            return std::nullopt;
    }
    return std::nullopt;
}

bool deathZoomFollows(DeathCause cause, bool kill_cam_setting) {
    return kill_cam_setting && cause != DeathCause::k_killed;
}

KillCamInput classifyKillCamInput(KillCamInputEvent const& event, KillCamBindings const& bindings,
                                  bool spawn_ready, bool over_hud_action, bool over_spawn_button,
                                  bool body_held, bool skip_allowed) {
    KillCamInput const verdict = classifyUngated(event, bindings, spawn_ready, over_hud_action,
                                                 over_spawn_button, body_held);
    if (skip_allowed || verdict == KillCamInput::k_interact || verdict == KillCamInput::k_ignore ||
        isUngatedKeyDown(event, bindings)) {
        return verdict;
    }
    return KillCamInput::k_gated;
}

NanosecondI64 killCamSkipDelay(NanosecondI64 respawn_delay) {
    NanosecondI64 const after_margin = respawn_delay - k_killcam_skip_respawn_margin_ns;
    if (toNanos(after_margin) <= 0) return 0 * ns;
    return std::min(after_margin, k_killcam_skip_cap_ns);
}

AfterDeathView afterDeathView(bool held_respawn_published) {
    return held_respawn_published ? AfterDeathView::k_held_play : AfterDeathView::k_spawn_screen;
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

std::string deathPromptTimerText(NanosecondI64 hold_left, bool ready) {
    if (ready) return "ready";
    return spawnButtonText(hold_left, false);
}

bool deathPromptVisible(bool blinking, std::int64_t now_ns) {
    if (!blinking) return true;
    return (now_ns / k_death_prompt_blink_half_period_ns) % 2 == 0;
}

std::string_view spawnButtonKeyHint(bool on_spawn_screen) {
    return on_spawn_screen ? "[Enter]" : "[any key]";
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

bool requestsSpawnRelease(KillCamInputEvent const& event, KillCamBindings const& bindings,
                          bool over_hud_action) {
    switch (event.kind) {
        case KillCamInputKind::k_key_down: {
            if (event.repeat) return false;
            int const key = event.scancode;
            if (isViewerKey(bindings, key, event.alt)) return false;
            if (contains(bindings.respawn, key)) return true;
            return !contains(bindings.screens, key) && !contains(bindings.map, key);
        }
        case KillCamInputKind::k_mouse_down:
            switch (event.button) {
                case KillCamMouseButton::k_left:
                    return !over_hud_action;
                case KillCamMouseButton::k_middle:
                case KillCamMouseButton::k_other:
                    return true;
                case KillCamMouseButton::k_none:
                case KillCamMouseButton::k_right:
                    return false;
            }
            return false;
        case KillCamInputKind::k_key_up:
        case KillCamInputKind::k_mouse_up:
        case KillCamInputKind::k_motion:
        case KillCamInputKind::k_wheel:
            return false;
    }
    return false;
}

}  // namespace unbound::app
