/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/shell/death_cause.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/match_event.hpp"

// The kill-cam's pure rules -- when a kill starts one, how the shell classifies an
// input while one runs, and the texts and the SPAWN NOW button's place. SDL-free: scancodes and
// mouse buttons arrive as plain values. It also holds the death causes,
// the replay's lead and the K/M death prompt's text and blink.
namespace unbound::app {

/// \brief The longest kill-cam replay before the death: the last 2 seconds.
inline constexpr NanosecondI64 k_killcam_lead_cap_ns = 2'000'000'000 * ns;
/// \brief How long before the respawn the replay must have ended: the time to spawn minus
///   1 s.
inline constexpr NanosecondI64 k_killcam_lead_respawn_margin_ns = 1'000'000'000 * ns;
/// \brief Half the period of the death prompt's blink (`deathPromptVisible`): 2 Hz.
inline constexpr std::int64_t k_death_prompt_blink_half_period_ns = 250'000'000;
/// \brief How long after the death the kill-cam runs on (the death needs a moment on screen).
inline constexpr std::int64_t k_killcam_tail_ns = 500'000'000;

/// \brief How far before its moment a highlight starts replaying.
inline constexpr NanosecondI64 k_highlight_lead_ns = 3'000'000'000 * ns;
/// \brief How long the shell waits after the local body disappeared for an active kill-cam before
///   it lands the death as `afterDeathView` says instead (the kill event rides the reliable stream
///   and may trail the snapshot by a few ticks).
inline constexpr std::int64_t k_killcam_start_grace_ns = 300'000'000;
/// \brief The cap on the kill-cam's no-cancel time.
inline constexpr NanosecondI64 k_killcam_skip_cap_ns = 1'000'000'000 * ns;
/// \brief How long before the respawn the kill-cam must already be cancellable.
inline constexpr NanosecondI64 k_killcam_skip_respawn_margin_ns = 1'000'000'000 * ns;

/// \brief How long before the fatal shot an un-interacted kill-cam starts slowing down
///   (recording time).
inline constexpr NanosecondI64 k_killcam_slow_ramp_down_ns = 1'000'000'000 * ns;
/// \brief The kill-cam's playback speed, in percent, from the fatal shot to the death: a valid
///   playback speed below 100.
inline constexpr int k_killcam_slow_percent = 25;
static_assert(snappedPlaybackPercent(k_killcam_slow_percent) == k_killcam_slow_percent);
static_assert(k_killcam_slow_percent < 100);
/// \brief How long after the death (recording time) the kill-cam takes to get back to 100 %.
inline constexpr NanosecondI64 k_killcam_slow_ramp_up_ns = 250'000'000 * ns;
/// \brief How far before the death `fatalShotTime` looks for the fatal round's events.
inline constexpr NanosecondI64 k_killcam_shot_search_ns = 10'000'000'000 * ns;
/// \brief How long after the death the fatal round's end event may enter the buffer: one
///   game-event batch period. A host sends its joiners the game events on the snapshot cadence
///   (20 Hz) but the kill as soon as it happens, so a joiner records the round's end up to one
///   snapshot period after the kill; session/session_tuning.hpp asserts it equals that period.
inline constexpr NanosecondI64 k_killcam_round_end_slack_ns = 50'000'000 * ns;

/// \brief The playback speed, in percent, of an un-interacted kill-cam at recording time
///   `position`, for a fatal shot fired at `shot_time` and a death at `death_time`.
/// \detail With D = k_killcam_slow_ramp_down_ns, U = k_killcam_slow_ramp_up_ns and
///   S = k_killcam_slow_percent (a valid speed, S < 100):
///   - `position <= shot_time - D`: 100;
///   - `shot_time - D < position < shot_time`, with `f = (position - (shot_time - D)) / D` (as
///     double): falls from 100 toward S, non-increasing in `position`:
///     `snappedPlaybackPercent(lround(100 + (S - 100) * f))`;
///   - `shot_time <= position <= death_time`: S;
///   - `death_time < position < death_time + U`, with `g = (position - death_time) / U` (as
///     double): rises from S toward 100, non-decreasing in `position`:
///     `snappedPlaybackPercent(lround(S + (100 - S) * g))`;
///   - `position >= death_time + U`: 100.
///   Every result is a valid playback speed in [S, 100] (`snappedPlaybackPercent(r) == r`).
///   `shot_time == death_time` is the normal case for melee, environment and ram kills and
///   craters: the speed reaches S exactly at the death. Pure.
/// \pre `shot_time <= death_time`.
[[nodiscard]] int killCamSlowMotionPercent(NanosecondI64 position, NanosecondI64 shot_time,
                                           NanosecondI64 death_time);

/// \brief How long a kill-cam must be on screen (wall time) before any input may leave it:
///   `clamp(respawn_delay - k_killcam_skip_respawn_margin_ns, 0, k_killcam_skip_cap_ns)`, i.e.
///   `min(1 s, respawn_delay - 1 s)` floored at 0.
/// \detail Classes: `respawn_delay >= cap + margin` (2 s) -> the cap; between the margin and
///   cap + margin -> `respawn_delay - margin`; `respawn_delay <= margin` (1 s) -> 0. Examples:
///   3 s -> 1 s; 1.5 s -> 0.5 s; 1 s, 0.4 s and 0 -> 0. Pure.
/// \pre `respawn_delay >= 0`.
[[nodiscard]] NanosecondI64 killCamSkipDelay(NanosecondI64 respawn_delay);

/// \brief How much of the time before the death a kill-cam replays:
///   `clamp(respawn_delay - k_killcam_lead_respawn_margin_ns, 0, k_killcam_lead_cap_ns)`
///   (max(0, min(2s, time-to-spawn minus 1s))).
/// \detail Classes: `respawn_delay >= cap + margin` (3 s) -> the cap; between the margin and
///   cap + margin -> `respawn_delay - margin` (1.5 s -> 0.5 s); `respawn_delay <= margin` (1 s)
///   -> 0, and a lead of 0 runs no replay. Pure.
/// \pre `respawn_delay >= 0`.
[[nodiscard]] NanosecondI64 killCamLead(NanosecondI64 respawn_delay);

/// \brief The cause of `event` for `local_agent`, or nullopt when `event` is not a `k_kill` whose
///   victim (`subject_agent`) is `local_agent`.
/// \detail `other_agent != local_agent` -> `k_killed`; `other_agent == local_agent` ->
///   `k_suicide` when `suicide_requested`, else `k_crater`. The kill detail plays no part. Pure.
[[nodiscard]] std::optional<DeathCause> localDeathCause(MatchEventData const& event,
                                                        std::uint64_t local_agent,
                                                        bool suicide_requested);

/// \brief Whose first person a kill-cam of `event` (a kill of the local player with `cause`)
///   replays: the killer (`other_agent`) for `k_killed`, the victim (`subject_agent`) for
///   `k_crater`, nullopt for `k_suicide` (no replay). Pure.
[[nodiscard]] std::optional<std::uint64_t> killCamViewer(DeathCause cause,
                                                         MatchEventData const& event);

/// \brief Whether a death with `cause` ends in the zoom-out to the top view: true for `k_suicide`
///   and `k_crater` when `kill_cam_setting` (the player's `kill_cam`); false for `k_killed` and
///   for every cause with the setting off. Pure.
[[nodiscard]] bool deathZoomFollows(DeathCause cause, bool kill_cam_setting);

/// \brief Where the shell goes after a death leaves the kill-cam (or when no kill-cam runs).
enum class AfterDeathView : std::uint8_t {
    k_held_play,     ///< play on the held re-spawn at the remembered spot and loadout
    k_spawn_screen,  ///< the spawn screen (map and loadout pick)
};

/// \brief `k_held_play` when the death published a held re-spawn at the remembered spot
///   (`held_respawn_published`), `k_spawn_screen` otherwise. Pure.
[[nodiscard]] AfterDeathView afterDeathView(bool held_respawn_published);

/// \brief What one key or mouse event does while a kill-cam (or the death zoom-out) runs.
enum class KillCamInput : std::uint8_t {
    k_interact,          ///< keeps the kill-cam up (and still does what it does as a spectator key)
    k_skip,              ///< ends the kill-cam; the shell lands where `afterDeathView` says
    k_skip_and_release,  ///< ends the kill-cam into play and requests the held body's release
                         ///< (released at once when ready, else latched until it is)
    k_spawn_now,         ///< releases the held spawn (SPAWN NOW)
    k_ignore,            ///< changes nothing about the kill-cam
    k_gated,             ///< a press k_skip, k_skip_and_release or k_spawn_now would be, held back
                         ///< by skip_allowed == false: changes nothing, and the shell swallows it
};

/// \brief The kind of a shell input event, as `classifyKillCamInput` sees it.
enum class KillCamInputKind : std::uint8_t {
    k_key_down,
    k_key_up,
    k_mouse_down,
    k_mouse_up,
    k_motion,
    k_wheel,
};

/// \brief Which mouse button a mouse event names.
enum class KillCamMouseButton : std::uint8_t { k_none, k_left, k_middle, k_right, k_other };

/// \brief One shell input event: its kind, the key's scancode (key events), whether it is a
///   key repeat and whether Alt was held (key events), and the button (mouse button events).
struct KillCamInputEvent {
    KillCamInputKind kind = KillCamInputKind::k_key_down;
    int scancode = 0;
    bool repeat = false;
    bool alt = false;
    KillCamMouseButton button = KillCamMouseButton::k_none;
};

/// \brief The resolved scancodes of the bindings `classifyKillCamInput` knows by name.
struct KillCamBindings {
    /// The playback keys: the four time-scale bindings and the four replay jumps.
    std::vector<int> playback;
    /// The spectator camera keys (the ten `bind_spec_*` bindings), the view keys
    /// (`bind_toggle_view`, `bind_view_first`, `bind_view_third_1..3`) and, while the spectator
    /// camera flies free, the free-fly keys (the key slots of the movement, up/jump and down/ski
    /// bindings and of `bind_spec_fly_boost`).
    std::vector<int> camera;
    /// `bind_screenshot`.
    std::vector<int> screenshot;
    /// Keys that change the window mode on their own (F11).
    std::vector<int> window_mode;
    /// Keys that change the window mode when Alt is held (Return).
    std::vector<int> window_mode_with_alt;
    /// Keys that open a screen or a field of their own (Escape, `bind_open_menu`,
    /// `bind_loadout_screen`, `bind_chat`, `bind_chat_team`): they never request the release of a
    /// held body (see `requestsSpawnRelease`). Holds neither
    /// `bind_respawn` nor `bind_map` (see `respawn` and `map`).
    std::vector<int> screens;
    /// `bind_respawn` (K): respawn -- never gated, never a screen key.
    std::vector<int> respawn;
    /// `bind_map` (M): the spawn screen -- never gated.
    std::vector<int> map;
};

/// \brief Classifies one input event during a kill-cam or the death zoom-out. `body_held` says
///   whether the local player's re-spawned body is held for release (or on its way to be held).
/// \detail In order:
///   - key up, mouse up and mouse motion -> k_ignore; a key repeat -> k_ignore (a key held from
///     before the death never skips; repeats of `respawn` and `map` keys included);
///   - a key down that changes the window mode (in `window_mode`, or in `window_mode_with_alt`
///     with `alt`) or is in `screenshot` -> k_ignore;
///   - a key down in `playback` or `camera` -> k_interact (a key that is also in `respawn` or
///     `map` stays k_interact: this rule comes first);
///   - a key down in `respawn` -> k_skip_and_release when `body_held`, else k_skip;
///   - a key down in `map` -> k_skip (the shell then opens the spawn screen);
///   - a key down in `screens` (Escape included) -> k_skip;
///   - any other key down (Return without Alt included) -> k_skip_and_release when
///     `body_held`, else k_skip;
///   - the wheel -> k_interact (it zooms the follow camera);
///   - a right button press -> k_interact (the look button);
///   - a left press over the SPAWN NOW button (`over_spawn_button`) -> k_spawn_now when
///     `spawn_ready`; otherwise k_skip_and_release when `body_held`, else k_ignore; otherwise a
///     left press over an action of the spectator HUD (`over_hud_action`,
///     `render::spectatorHudHit` resolved one) -> k_interact; any other left press ->
///     k_skip_and_release when `body_held`, else k_skip;
///   - a middle or other button press -> k_skip_and_release when `body_held`, else k_skip.
///   So with a held body every input other than the kill-cam's own controls, the screen keys, the
///   map key and the ignored ones requests the release.
///   `skip_allowed` says whether the after-death view has been on screen for `killCamSkipDelay`.
///   When it is false, a verdict the rules above would make `k_skip`, `k_skip_and_release` or
///   `k_spawn_now` is `k_gated` instead (screen keys included) -- except the verdicts of the
///   `respawn` and `map` rules, which are never gated; `k_interact` and `k_ignore` are unchanged.
///   When it is true, the result is exactly the rules above (never `k_gated`). Pure.
[[nodiscard]] KillCamInput classifyKillCamInput(KillCamInputEvent const& event,
                                                KillCamBindings const& bindings, bool spawn_ready,
                                                bool over_hud_action, bool over_spawn_button,
                                                bool body_held, bool skip_allowed);

/// \brief Whether one input event in play (the 3D or side view, no kill-cam, no spawn screen, no
///   menu) requests the release of the local player's held body (any key releases the hold; only
///   the kill-cam's own controls do not).
/// \detail True for: a key down that is not a repeat and is in `respawn` (K = respawn while
///   held), unless it is also in `window_mode` (nor `window_mode_with_alt` with `alt`),
///   `screenshot`, `playback` or `camera`; a key down that is not a repeat and is in none of
///   `window_mode` (nor `window_mode_with_alt` with `alt`), `screenshot`, `playback`, `camera`,
///   `screens` and `map`; a left button press not over a spectator HUD action
///   (`over_hud_action`); a middle or other button press. False for key up, mouse up, motion, the
///   wheel, a right button press (the look button) and a `k_none` button, for a key down in `map`
///   that is not also in `respawn`, and for every other excluded key. The caller releases at once
///   when the body is ready and otherwise latches the request until it is. Pure.
[[nodiscard]] bool requestsSpawnRelease(KillCamInputEvent const& event,
                                        KillCamBindings const& bindings, bool over_hud_action);

/// \brief "KILLCAM · <killer_name>" (the name as the roster shows it; a middle dot, U+00B7, in
///   UTF-8). Pure.
[[nodiscard]] std::string killCamLabel(std::string_view killer_name);

/// \brief The SPAWN NOW button's text: "SPAWN NOW" when `ready`; otherwise "spawning in <s.s> s"
///   for a positive `hold_left` (seconds with one decimal, rounded to the nearest tenth, halves
///   up: 2.43 s -> "spawning in 2.4 s", 2.45 s -> "spawning in 2.5 s"); "" for a hold of 0 or less
///   that is not ready. Pure.
[[nodiscard]] std::string spawnButtonText(NanosecondI64 hold_left, bool ready);

/// \brief The death prompt's timer line: "ready" whenever `ready` (whatever `hold_left`: a ready
///   held body still reads one tick of hold); otherwise "spawning in <s.s> s" for a positive
///   `hold_left` (seconds with one decimal, rounded to the nearest tenth, halves up, as
///   `spawnButtonText`: 2.43 s -> "spawning in 2.4 s", 2.45 s -> "spawning in 2.5 s"), and "" for
///   a `hold_left <= 0`. Pure.
[[nodiscard]] std::string deathPromptTimerText(NanosecondI64 hold_left, bool ready);

/// \brief The death prompt's blink: always true when `blinking` is false; otherwise true in the
///   even and false in the odd `k_death_prompt_blink_half_period_ns` intervals of `now_ns`
///   (`now_ns / k_death_prompt_blink_half_period_ns` even, integer division toward zero). Pure.
[[nodiscard]] bool deathPromptVisible(bool blinking, std::int64_t now_ns);

/// \brief The key hint beside the SPAWN NOW button on the spawn screen: `respawn_key` (the
///   respawn binding's key label, which releases a held body there) in brackets, "[K]" for "K";
///   "" when `respawn_key` is empty. Enter is the screen's confirm, never SPAWN NOW. Pure.
[[nodiscard]] std::string spawnButtonKeyHint(std::string_view respawn_key);

/// \brief The SPAWN NOW button's width and height at a 1080-pixel-high screen ("prominently").
inline constexpr float k_spawn_button_width_px = 320.0f;
inline constexpr float k_spawn_button_height_px = 64.0f;
/// \brief The smallest the button gets on a small screen.
inline constexpr float k_spawn_button_min_width_px = 200.0f;
inline constexpr float k_spawn_button_min_height_px = 40.0f;
/// \brief The button's centre, as a fraction of the screen height from the top.
inline constexpr float k_spawn_button_centre_height_fraction = 0.6f;

/// \brief An axis-aligned screen rectangle in pixels, top-left origin.
struct ScreenRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

/// \brief Where the SPAWN NOW button (and its countdown, and the death prompt) sits on a
///   `screen_width` x `screen_height` screen.
/// \detail Size: `k_spawn_button_width_px` x `k_spawn_button_height_px` scaled by
///   `screen_height / 1080`, each floored at its `k_spawn_button_min_*` value; centred
///   horizontally, its centre `k_spawn_button_centre_height_fraction` of the height from the
///   top. Pure.
[[nodiscard]] ScreenRect spawnButtonRect(int screen_width, int screen_height);

/// \brief Whether the point (`x`, `y`) lies inside `rect` (edges included). Pure.
[[nodiscard]] bool rectContains(ScreenRect const& rect, float x, float y);

}  // namespace unbound::app
