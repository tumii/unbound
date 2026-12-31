/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/routing.hpp"

#include <algorithm>
#include <utility>

#include "src/unbound/shell/keys.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound::shell {

namespace {

/// \brief Whether `key` is the digit key `digit` (1-9) of the top row.
[[nodiscard]] bool isDigitKey(KeyCode key, int digit) {
    return key == k_key_1 + static_cast<KeyCode>(digit - 1);
}

/// \brief A step that fired: `commands`, resumed at `resume` (nullopt ends the event).
[[nodiscard]] RouteStep fired(RouteConsumer consumer, std::vector<ShellCommand> commands,
                              std::optional<RouteStage> resume) {
    RouteStep step;
    step.consumer = consumer;
    step.commands = std::move(commands);
    step.resume = resume;
    return step;
}

/// \brief The context's panel flags after `command` (the panel commands only).
void followPanelCommand(PanelFlags& panels, ShellCommand const& command) {
    if (std::holds_alternative<OpenSettings>(command)) panels.settings_open = true;
    if (std::holds_alternative<CloseSettings>(command)) panels.settings_open = false;
    if (std::holds_alternative<ToggleLoadoutScreen>(command)) {
        panels.loadout_screen_open = !panels.loadout_screen_open;
    }
    if (std::holds_alternative<CloseLoadoutScreen>(command)) panels.loadout_screen_open = false;
    if (std::holds_alternative<ToggleMatchSummary>(command)) {
        panels.match_summary_focused = !panels.match_summary_focused;
    }
    if (std::holds_alternative<CloseMatchSummary>(command)) panels.match_summary_focused = false;
    if (std::holds_alternative<ToggleLargeScoreboard>(command)) {
        panels.large_scoreboard_open = !panels.large_scoreboard_open;
    }
}

}  // namespace

std::optional<app::KillCamInputEvent> killCamInputEvent(ShellEvent const& event) {
    if (auto const* key = std::get_if<KeyEvent>(&event)) {
        return app::KillCamInputEvent{
            key->down ? app::KillCamInputKind::k_key_down : app::KillCamInputKind::k_key_up,
            static_cast<int>(key->key), key->repeat, (key->mods & k_mod_alt) != 0,
            app::KillCamMouseButton::k_none};
    }
    if (auto const* button = std::get_if<MouseButtonEvent>(&event)) {
        app::KillCamMouseButton const kind =
            button->button == k_button_left     ? app::KillCamMouseButton::k_left
            : button->button == k_button_right  ? app::KillCamMouseButton::k_right
            : button->button == k_button_middle ? app::KillCamMouseButton::k_middle
                                                : app::KillCamMouseButton::k_other;
        return app::KillCamInputEvent{
            button->down ? app::KillCamInputKind::k_mouse_down : app::KillCamInputKind::k_mouse_up,
            0, false, false, kind};
    }
    if (std::holds_alternative<MouseMotionEvent>(event)) {
        return app::KillCamInputEvent{app::KillCamInputKind::k_motion, 0, false, false,
                                      app::KillCamMouseButton::k_none};
    }
    if (std::holds_alternative<MouseWheelEvent>(event)) {
        return app::KillCamInputEvent{app::KillCamInputKind::k_wheel, 0, false, false,
                                      app::KillCamMouseButton::k_none};
    }
    return std::nullopt;
}

bool voiceMenuAllowed(RoutingState const& state, FrameInputs const& in,
                      RouteContext const& context) {
    PanelFlags const& panels = context.panels;
    return context.app_mode == AppMode::k_playing && !in.session->replay_mode &&
           !context.replay_playback_active && !context.live_playback && !context.spectating &&
           !context.debug_spectate && !context.killcam_on && !context.death_cam_active &&
           !panels.settings_open && !panels.loadout_screen_open && !panels.match_summary_focused &&
           !panels.tutorial_dialog_open && !state.chat_input_open;
}

void beginRouteFrame(RoutingState& state) { state.chat_opened_this_frame = false; }

RouteStep routeEventStep(RoutingState& state, ShellEvent const& event, FrameInputs const& in,
                         RouteContext const& context, RouteStage from) {
    ShellSession const& session = *in.session;
    ShellBindings const& bindings = *in.bindings;
    PanelFlags const& panels = context.panels;
    auto const* const key_event = std::get_if<KeyEvent>(&event);
    auto const* const button_event = std::get_if<MouseButtonEvent>(&event);
    auto const* const motion_event = std::get_if<MouseMotionEvent>(&event);
    auto const* const wheel_event = std::get_if<MouseWheelEvent>(&event);
    auto const* const pixel_event = std::get_if<PixelSizeEvent>(&event);
    bool const key_down = key_event != nullptr && key_event->down;
    bool const key_up = key_event != nullptr && !key_event->down;
    bool const fresh_down = key_down && !key_event->repeat;
    bool const button_down = button_event != nullptr && button_event->down;
    bool const button_up = button_event != nullptr && !button_event->down;
    bool const text_input = std::holds_alternative<TextInputEvent>(event);
    bool const alt = key_event != nullptr && (key_event->mods & k_mod_alt) != 0;
    bool const shift = key_event != nullptr && (key_event->mods & k_mod_shift) != 0;
    bool const gui = key_event != nullptr && (key_event->mods & k_mod_gui) != 0;
    bool const no_panel = !panels.settings_open && !panels.loadout_screen_open;
    bool const after_death_view = context.killcam_on;
    bool const playing = context.app_mode == AppMode::k_playing;
    bool const on_spawn_screen = context.app_mode == AppMode::k_birds_eye_select_spawn;
    bool const connecting = context.app_mode == AppMode::k_connecting;
    auto const matches_key = [&](ResolvedKey const& binding) {
        return key_down && matches(binding, key_event->key);
    };
    auto const fresh_key = [&](ResolvedKey const& binding) {
        return fresh_down && matches(binding, key_event->key);
    };
    bool const chat_key_down = matches_key(bindings.chat) || matches_key(bindings.chat_team);
    bool const respawn_key_fresh =
        fresh_key(bindings.respawn) ||
        (fresh_down && on_spawn_screen && no_panel && !alt && key_event->key == k_key_return);
    std::optional<app::KillCamInputEvent> const input_event = killCamInputEvent(event);
    auto const bound_to = [&](std::vector<int> const& keys) {
        return input_event.has_value() && input_event->kind == app::KillCamInputKind::k_key_down &&
               std::ranges::find(keys, input_event->scancode) != keys.end();
    };
    app::KillCamBindings const& killcam_bindings = *context.killcam_bindings;
    auto const capture_voice_key = [&](KeyCode key) {
        if (std::ranges::find(state.voice_menu_keys, key) == state.voice_menu_keys.end()) {
            state.voice_menu_keys.push_back(key);
        }
    };

    RouteStage stage = from;
    while (stage != RouteStage::k_end) {
        switch (stage) {
            case RouteStage::k_start: {
                if (key_up) std::erase(state.voice_menu_keys, key_event->key);
                if (std::holds_alternative<QuitEvent>(event)) {
                    return fired(RouteConsumer::k_quit, {}, std::nullopt);
                }
                if (state.chat_opened_this_frame && text_input) {
                    RouteStep step;
                    step.forward_to_imgui = false;
                    return step;
                }
                if (state.chat_input_open && (key_down || key_up || text_input || button_down)) {
                    if (key_down && key_event->key == k_key_escape) {
                        state.chat_input_open = false;
                        return fired(RouteConsumer::k_chat_field, {CloseChat{}}, std::nullopt);
                    }
                    return fired(RouteConsumer::k_chat_field, {}, std::nullopt);
                }
                if (panels.tutorial_dialog_open && !(key_down && key_event->key == k_key_escape) &&
                    (key_down || key_up || text_input || button_down)) {
                    return fired(RouteConsumer::k_dialog, {}, std::nullopt);
                }
                stage = RouteStage::k_voice_menu;
                break;
            }
            case RouteStage::k_voice_menu: {
                stage = RouteStage::k_chat_open;
                if (!state.voice_menu.has_value() || !key_down) break;
                if (key_event->repeat) {
                    if (std::ranges::find(state.voice_menu_keys, key_event->key) !=
                        state.voice_menu_keys.end()) {
                        return fired(RouteConsumer::k_shell, {}, std::nullopt);
                    }
                    break;
                }
                if (key_event->key == k_key_escape) {
                    state.voice_menu.reset();
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                std::optional<char> const letter =
                    voiceMenuKeyOf(key_event->key, bindings.voice_grid);
                ui::VoiceMenuStep const menu_step =
                    letter.has_value()
                        ? ui::stepVoiceMenu(*state.voice_menu, *letter, context.voice_availability)
                        : ui::VoiceMenuStep{ui::VoiceMenuMiss{}};
                if (auto const* descend = std::get_if<ui::VoiceMenuDescend>(&menu_step)) {
                    state.voice_menu = descend->path;
                    capture_voice_key(key_event->key);
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                if (auto const* say = std::get_if<ui::VoiceMenuSay>(&menu_step)) {
                    state.voice_menu.reset();
                    capture_voice_key(key_event->key);
                    return fired(RouteConsumer::k_shell, {SayVoiceLine{say->call}}, std::nullopt);
                }
                if (auto const* act = std::get_if<ui::VoiceMenuAct>(&menu_step)) {
                    state.voice_menu.reset();
                    capture_voice_key(key_event->key);
                    return fired(RouteConsumer::k_shell, {SendPollAction{act->action}},
                                 std::nullopt);
                }
                state.voice_menu.reset();
                break;
            }
            case RouteStage::k_chat_open: {
                if (!session.replay_mode && no_panel && chat_key_down) {
                    if (after_death_view) {
                        if (!input_event.has_value() ||
                            app::classifyKillCamInput(
                                *input_event, killcam_bindings, context.spawn_release_ready, false,
                                false, context.body_waiting,
                                context.killcam_skip_allowed) != app::KillCamInput::k_skip) {
                            return fired(RouteConsumer::k_shell, {}, std::nullopt);
                        }
                        return fired(RouteConsumer::k_shell, {KillCamSkip{}},
                                     RouteStage::k_chat_open_after_skip);
                    }
                    stage = RouteStage::k_chat_open_after_skip;
                    break;
                }
                stage = RouteStage::k_binding_capture;
                break;
            }
            case RouteStage::k_chat_open_after_skip: {
                ChatScope const scope = matches(bindings.chat_team, key_event->key)
                                            ? ChatScope::k_team
                                            : ChatScope::k_all;
                state.chat_input_open = true;
                state.chat_scope = scope;
                state.chat_opened_this_frame = true;
                return fired(RouteConsumer::k_shell, {OpenChat{scope}}, std::nullopt);
            }
            case RouteStage::k_binding_capture: {
                if (panels.settings_capturing &&
                    (key_down || button_down || wheel_event != nullptr)) {
                    return fired(RouteConsumer::k_binding_capture, {}, std::nullopt);
                }
                stage = RouteStage::k_large_scoreboard;
                break;
            }
            case RouteStage::k_large_scoreboard: {
                stage = RouteStage::k_killcam;
                bool const tab_down = key_down && key_event->key == k_key_tab && !alt;
                if (panels.large_scoreboard_open) {
                    bool const escape_down = key_down && key_event->key == k_key_escape;
                    if ((tab_down || escape_down) && fresh_down) {
                        return fired(RouteConsumer::k_shell, {ToggleLargeScoreboard{tab_down}},
                                     std::nullopt);
                    }
                    if (tab_down || escape_down || button_down || wheel_event != nullptr) {
                        return fired(RouteConsumer::k_shell, {}, std::nullopt);
                    }
                    break;
                }
                if (tab_down && fresh_down && shift && !gui && playing &&
                    !session.tutorial_active && no_panel && !panels.match_summary_focused &&
                    !panels.tutorial_dialog_open && !context.highlight_active) {
                    return fired(RouteConsumer::k_shell, {ToggleLargeScoreboard{}}, std::nullopt);
                }
                break;
            }
            case RouteStage::k_killcam: {
                if (!after_death_view || panels.settings_open || panels.loadout_screen_open ||
                    chat_key_down || !input_event.has_value()) {
                    stage = RouteStage::k_voice_menu_open;
                    break;
                }
                switch (app::classifyKillCamInput(
                    *input_event, killcam_bindings, context.spawn_release_ready,
                    context.over_hud_action, context.over_spawn_button, context.body_waiting,
                    context.killcam_skip_allowed)) {
                    case app::KillCamInput::k_skip:
                        if (bound_to(killcam_bindings.map)) {
                            return fired(RouteConsumer::k_shell, {KillCamMapKey{}}, std::nullopt);
                        }
                        if (bound_to(killcam_bindings.screens) ||
                            bound_to(killcam_bindings.respawn)) {
                            return fired(RouteConsumer::k_shell, {KillCamSkip{}},
                                         RouteStage::k_killcam_repeat);
                        }
                        return fired(RouteConsumer::k_shell, {KillCamSkip{}}, std::nullopt);
                    case app::KillCamInput::k_skip_and_release:
                        return fired(RouteConsumer::k_shell,
                                     {KillCamSkipAndRelease{fresh_key(bindings.respawn)}},
                                     std::nullopt);
                    case app::KillCamInput::k_spawn_now:
                        return fired(RouteConsumer::k_shell, {KillCamSpawnNow{}}, std::nullopt);
                    case app::KillCamInput::k_interact:
                        if (!context.killcam_on) {
                            return fired(RouteConsumer::k_shell, {}, std::nullopt);
                        }
                        return fired(RouteConsumer::k_shell, {KillCamInteract{}},
                                     RouteStage::k_killcam_repeat);
                    case app::KillCamInput::k_ignore:
                        break;
                    case app::KillCamInput::k_gated:
                        return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                stage = RouteStage::k_killcam_repeat;
                break;
            }
            case RouteStage::k_killcam_repeat: {
                if (input_event.has_value() && input_event->repeat &&
                    (bound_to(killcam_bindings.screens) || bound_to(killcam_bindings.respawn) ||
                     bound_to(killcam_bindings.map))) {
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                stage = RouteStage::k_voice_menu_open;
                break;
            }
            case RouteStage::k_voice_menu_open: {
                stage = RouteStage::k_spawn_release;
                if (!state.voice_menu.has_value() && fresh_key(bindings.voice_menu) &&
                    voiceMenuAllowed(state, in, context)) {
                    state.voice_menu = std::string{ui::k_voice_menu_root};
                    capture_voice_key(key_event->key);
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                break;
            }
            case RouteStage::k_spawn_release: {
                stage = RouteStage::k_loadout_escape;
                if (context.killcam_on || !context.spawn_button_shown || !no_panel) {
                    break;
                }
                if (button_down && button_event->button == k_button_left &&
                    context.spawn_release_ready && !context.relative_mouse &&
                    context.over_spawn_button) {
                    return fired(RouteConsumer::k_shell, {SpawnNow{}}, std::nullopt);
                }
                if (playing && input_event.has_value() &&
                    app::requestsSpawnRelease(*input_event, *context.play_release_bindings,
                                              context.over_hud_action && !context.relative_mouse)) {
                    if (context.spawn_release_ready) {
                        return fired(RouteConsumer::k_shell, {SpawnNow{}}, stage);
                    }
                    return fired(RouteConsumer::k_shell,
                                 {LatchSpawnRelease{fresh_key(bindings.respawn)}}, stage);
                }
                break;
            }
            case RouteStage::k_loadout_escape: {
                if (panels.loadout_screen_open && key_down && key_event->key == k_key_escape) {
                    bool const imgui_owns_escape = in.imgui.popup_open || in.imgui.want_text_input;
                    if (!key_event->repeat && !imgui_owns_escape) {
                        return fired(RouteConsumer::k_shell, {CloseLoadoutScreen{}}, std::nullopt);
                    }
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                stage = RouteStage::k_summary_escape;
                break;
            }
            case RouteStage::k_summary_escape: {
                if (context.highlight_active) {
                    bool const leave_key =
                        fresh_down && (key_event->key == k_key_escape ||
                                       matches(bindings.match_summary, key_event->key));
                    bool const left_press = button_down && button_event->button == k_button_left;
                    if (leave_key || left_press) {
                        return fired(RouteConsumer::k_shell, {LeaveHighlight{}}, std::nullopt);
                    }
                }
                if (panels.match_summary_focused && key_down && key_event->key == k_key_escape) {
                    bool const imgui_owns_escape = in.imgui.popup_open || in.imgui.want_text_input;
                    if (!key_event->repeat && !imgui_owns_escape) {
                        return fired(RouteConsumer::k_shell, {CloseMatchSummary{}}, std::nullopt);
                    }
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                stage = RouteStage::k_spawn_screen_escape;
                break;
            }
            case RouteStage::k_spawn_screen_escape: {
                if (no_panel && key_down && key_event->key == k_key_escape && on_spawn_screen) {
                    if (!key_event->repeat) {
                        return fired(RouteConsumer::k_shell,
                                     {SpawnScreenExit{ui::SpawnScreenExitKey::k_escape}},
                                     std::nullopt);
                    }
                    return fired(RouteConsumer::k_shell, {}, std::nullopt);
                }
                stage = RouteStage::k_open_menu;
                break;
            }
            case RouteStage::k_open_menu: {
                stage = RouteStage::k_loadout_screen;
                if (!panels.loadout_screen_open && fresh_down &&
                    matches(bindings.open_menu, key_event->key)) {
                    if (panels.settings_open) {
                        return fired(RouteConsumer::k_shell, {CloseSettings{}}, stage);
                    }
                    return fired(RouteConsumer::k_shell, {OpenSettings{}}, stage);
                }
                break;
            }
            case RouteStage::k_loadout_screen: {
                stage = RouteStage::k_summary_key;
                if (!session.replay_mode &&
                    (!session.tutorial_active || context.tutorial_loadout_screen) &&
                    !panels.settings_open && fresh_key(bindings.loadout_screen)) {
                    return fired(RouteConsumer::k_shell, {ToggleLoadoutScreen{}}, stage);
                }
                break;
            }
            case RouteStage::k_summary_key: {
                stage = RouteStage::k_loadout_rows;
                if (!session.tutorial_active && no_panel && fresh_key(bindings.match_summary)) {
                    return fired(RouteConsumer::k_shell, {ToggleMatchSummary{}}, std::nullopt);
                }
                break;
            }
            case RouteStage::k_loadout_rows: {
                stage = RouteStage::k_screenshot;
                if (!panels.settings_open && panels.loadout_screen_open && key_down) {
                    std::vector<ShellCommand> commands;
                    for (int row = 1; row <= 9; ++row) {
                        if (isDigitKey(key_event->key, row))
                            commands.emplace_back(SelectLoadoutRow{row});
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_screenshot: {
                stage = RouteStage::k_replay_keys;
                if (matches_key(bindings.screenshot)) {
                    return fired(RouteConsumer::k_shell, {Screenshot{}}, stage);
                }
                break;
            }
            case RouteStage::k_replay_keys: {
                stage = RouteStage::k_time_scale;
                if (!session.replay_mode && !in.imgui.want_text_input && fresh_down) {
                    std::vector<ShellCommand> commands;
                    if (matches(bindings.replay_record, key_event->key)) {
                        commands.emplace_back(ReplayKey{ReplayRequestKind::k_toggle_recording});
                    }
                    if (matches(bindings.replay_save_ring, key_event->key)) {
                        commands.emplace_back(ReplayKey{ReplayRequestKind::k_save_ring});
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_time_scale: {
                stage = RouteStage::k_playback;
                if (session.net_mode == ShellNetMode::k_local && !in.imgui.want_text_input &&
                    fresh_down) {
                    std::vector<ShellCommand> commands;
                    if (matches(bindings.time_faster, key_event->key)) {
                        commands.emplace_back(TimeScaleKey{app::TimeScaleCommand::k_faster});
                    }
                    if (matches(bindings.time_slower, key_event->key)) {
                        commands.emplace_back(TimeScaleKey{app::TimeScaleCommand::k_slower});
                    }
                    if (matches(bindings.time_reset, key_event->key)) {
                        commands.emplace_back(TimeScaleKey{app::TimeScaleCommand::k_reset});
                    }
                    if (matches(bindings.time_pause, key_event->key)) {
                        commands.emplace_back(TimeScaleKey{app::TimeScaleCommand::k_toggle_pause});
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_playback: {
                stage = RouteStage::k_window_mode;
                if ((session.replay_mode || context.live_playback) && !panels.settings_open &&
                    !in.imgui.want_text_input && fresh_down) {
                    std::vector<ShellCommand> commands;
                    auto const add = [&](ResolvedKey const& binding, PlaybackKeyKind kind) {
                        if (matches(binding, key_event->key)) {
                            commands.emplace_back(PlaybackKey{kind, shift});
                        }
                    };
                    add(bindings.time_faster, PlaybackKeyKind::k_faster);
                    add(bindings.time_slower, PlaybackKeyKind::k_slower);
                    add(bindings.time_reset, PlaybackKeyKind::k_reset);
                    add(bindings.time_pause, PlaybackKeyKind::k_toggle_pause);
                    add(bindings.replay_back, PlaybackKeyKind::k_back);
                    add(bindings.replay_forward, PlaybackKeyKind::k_forward);
                    add(bindings.replay_start, PlaybackKeyKind::k_start);
                    add(bindings.replay_end, PlaybackKeyKind::k_end);
                    add(bindings.spec_slower, PlaybackKeyKind::k_slower);
                    add(bindings.spec_faster, PlaybackKeyKind::k_faster);
                    add(bindings.spec_pause, PlaybackKeyKind::k_toggle_pause);
                    add(bindings.spec_speed_reset, PlaybackKeyKind::k_reset);
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_window_mode: {
                stage = RouteStage::k_pixel_size;
                if (fresh_down &&
                    (key_event->key == k_key_f11 || (key_event->key == k_key_return && alt))) {
                    return fired(RouteConsumer::k_shell, {CycleWindowMode{}}, stage);
                }
                break;
            }
            case RouteStage::k_pixel_size: {
                stage = RouteStage::k_tutorial_respawn;
                if (pixel_event != nullptr && (pixel_event->width != context.window_width ||
                                               pixel_event->height != context.window_height)) {
                    return fired(RouteConsumer::k_shell, {WindowResized{}}, stage);
                }
                break;
            }
            case RouteStage::k_tutorial_respawn: {
                stage = RouteStage::k_respawn;
                if (session.tutorial_active && !panels.settings_open && respawn_key_fresh) {
                    return fired(RouteConsumer::k_shell, {SuicideKey{}}, stage);
                }
                break;
            }
            case RouteStage::k_respawn: {
                stage = RouteStage::k_map;
                if (!session.replay_mode && no_panel && !session.tutorial_active && !connecting &&
                    respawn_key_fresh) {
                    return fired(RouteConsumer::k_shell, {RespawnKey{}}, stage);
                }
                break;
            }
            case RouteStage::k_map: {
                stage = RouteStage::k_fly;
                if (!session.replay_mode && no_panel &&
                    (!session.tutorial_active || context.tutorial_map_screen) && fresh_down &&
                    matches(bindings.map, key_event->key)) {
                    if (playing) return fired(RouteConsumer::k_shell, {MapKey{}}, stage);
                    if (on_spawn_screen) {
                        return fired(RouteConsumer::k_shell,
                                     {SpawnScreenExit{ui::SpawnScreenExitKey::k_map}}, stage);
                    }
                }
                break;
            }
            case RouteStage::k_fly: {
                stage = RouteStage::k_spectator_keys;
                if (no_panel && !session.tutorial_active && in.supports_mouselook &&
                    !context.spectating && playing && fresh_down && key_event->key == k_key_f5) {
                    return fired(RouteConsumer::k_shell, {ToggleDebugSpectate{}}, stage);
                }
                break;
            }
            case RouteStage::k_spectator_keys: {
                stage = RouteStage::k_view_keys;
                if (no_panel && !state.chat_input_open &&
                    (context.spectating || context.debug_spectate) && in.supports_mouselook &&
                    playing && fresh_down) {
                    std::vector<ShellCommand> commands;
                    auto const add = [&](ResolvedKey const& binding, SpectatorCommandKind kind) {
                        if (matches(binding, key_event->key)) {
                            commands.emplace_back(SpectatorKey{SpectatorCommand{kind, shift}});
                        }
                    };
                    add(bindings.spec_next_team_1, SpectatorCommandKind::k_next_team_1);
                    add(bindings.spec_next_team_2, SpectatorCommandKind::k_next_team_2);
                    add(bindings.spec_prev_team_1, SpectatorCommandKind::k_prev_team_1);
                    add(bindings.spec_prev_team_2, SpectatorCommandKind::k_prev_team_2);
                    add(bindings.spec_top_view, SpectatorCommandKind::k_top);
                    add(bindings.spec_first_person, SpectatorCommandKind::k_first_person);
                    add(bindings.spec_third_person, SpectatorCommandKind::k_third_person);
                    add(bindings.spec_freelook, SpectatorCommandKind::k_freelook);
                    add(bindings.spec_toggle_free, SpectatorCommandKind::k_toggle_free);
                    add(bindings.spec_next, SpectatorCommandKind::k_next);
                    if (context.spectating && !context.debug_spectate &&
                        matches(bindings.spec_hud, key_event->key)) {
                        commands.emplace_back(ToggleSpectatorHud{});
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_view_keys: {
                stage = RouteStage::k_side_view;
                if (no_panel && fresh_down && context.view_keys_allowed) {
                    std::vector<ShellCommand> commands;
                    if (matches(bindings.toggle_view, key_event->key)) {
                        commands.emplace_back(ToggleView{});
                    }
                    if (matches(bindings.view_first, key_event->key)) {
                        commands.emplace_back(SelectView{0});
                    }
                    if (matches(bindings.view_third_1, key_event->key)) {
                        commands.emplace_back(SelectView{1});
                    }
                    if (matches(bindings.view_third_2, key_event->key)) {
                        commands.emplace_back(SelectView{2});
                    }
                    if (matches(bindings.view_third_3, key_event->key)) {
                        commands.emplace_back(SelectView{3});
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_side_view: {
                stage = RouteStage::k_debug_overlay;
                if (no_panel && fresh_key(bindings.toggle_slice_view) &&
                    context.slice_toggle_allowed) {
                    return fired(RouteConsumer::k_shell, {SideView{}}, stage);
                }
                break;
            }
            case RouteStage::k_debug_overlay: {
                stage = RouteStage::k_funnel_keys;
                if (no_panel && playing && fresh_down && key_event->key == k_key_f3) {
                    return fired(RouteConsumer::k_shell, {ToggleDebugOverlay{}}, stage);
                }
                break;
            }
            case RouteStage::k_funnel_keys: {
                stage = RouteStage::k_keypad_loadout;
                if (!session.replay_mode && no_panel &&
                    (!session.tutorial_active || context.tutorial_map_screen) && !connecting &&
                    fresh_down && context.funnel_input_live) {
                    std::optional<int> digit;
                    for (int index = 1; index <= 9; ++index) {
                        if (isDigitKey(key_event->key, index)) digit = index;
                    }
                    if (key_event->key == k_key_0) digit = 0;
                    if (digit) {
                        ui::FunnelDigitAction const action = ui::funnelDigitAction(
                            context.funnel_key_step, context.team_count, *digit);
                        std::optional<ShellCommand> command;
                        switch (action.kind) {
                            case ui::FunnelDigitKind::k_loadout:
                                command = ChooseLoadout{action.loadout};
                                break;
                            case ui::FunnelDigitKind::k_team:
                                command = PickTeam{action.team};
                                break;
                            case ui::FunnelDigitKind::k_auto_team:
                                command = AutoTeam{};
                                break;
                            case ui::FunnelDigitKind::k_spectate:
                                command = Spectate{};
                                break;
                            case ui::FunnelDigitKind::k_role:
                                command = PickRole{action.role};
                                break;
                            case ui::FunnelDigitKind::k_none:
                                break;
                        }
                        if (session.tutorial_active &&
                            action.kind != ui::FunnelDigitKind::k_loadout) {
                            command.reset();
                        }
                        if (command) {
                            return fired(RouteConsumer::k_shell, {*command}, RouteStage::k_wheel);
                        }
                    }
                }
                break;
            }
            case RouteStage::k_keypad_loadout: {
                stage = RouteStage::k_wheel;
                // The gates read last frame's `spectating`; the one-frame lag after a spawn or F8
                // is harmless.
                if (!session.replay_mode && !context.spectating && !context.debug_spectate &&
                    !context.killcam_on && !context.replay_playback_active && no_panel &&
                    (!session.tutorial_active || context.tutorial_loadout_screen) &&
                    !state.chat_input_open && !connecting && fresh_down) {
                    std::vector<ShellCommand> commands;
                    for (int index = 1; index <= 9; ++index) {
                        if (matches(bindings.loadout[static_cast<std::size_t>(index - 1)],
                                    key_event->key)) {
                            commands.emplace_back(ChooseLoadout{index});
                        }
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_wheel: {
                stage = RouteStage::k_button_down;
                if (no_panel && wheel_event != nullptr) {
                    if (on_spawn_screen) {
                        return fired(RouteConsumer::k_shell, {MapWheel{wheel_event->notches}},
                                     stage);
                    }
                    return fired(RouteConsumer::k_shell, {Wheel{wheel_event->notches}}, stage);
                }
                break;
            }
            case RouteStage::k_button_down: {
                stage = RouteStage::k_spawn_drag_release;
                if (no_panel && button_down) {
                    std::vector<ShellCommand> commands;
                    bool const left = button_event->button == k_button_left;
                    // ISSUE 26-12-22-46 A click on the board picks what lies behind it in a
                    // highlight
                    if (left && context.spectating && in.supports_mouselook && playing &&
                        !in.imgui.want_capture_mouse && !context.relative_mouse) {
                        commands.emplace_back(SpectatorClick{button_event->x, button_event->y});
                    }
                    if (left && (context.spectating || session.replay_mode) && playing &&
                        !in.imgui.want_capture_mouse && !context.relative_mouse) {
                        commands.emplace_back(HudPress{button_event->x, button_event->y});
                    }
                    bool const map_takes_press = on_spawn_screen && !in.imgui.want_capture_mouse &&
                                                 !context.over_funnel_column;
                    if (button_event->button == k_button_right && map_takes_press) {
                        commands.emplace_back(MapPanStart{});
                    } else if (left && map_takes_press && context.map_active) {
                        commands.emplace_back(
                            MapPress{button_event->x, button_event->y, button_event->world_pick});
                    }
                    if (!commands.empty()) {
                        return fired(RouteConsumer::k_shell, std::move(commands), stage);
                    }
                }
                break;
            }
            case RouteStage::k_spawn_drag_release: {
                stage = RouteStage::k_right_release;
                if (no_panel && button_up && button_event->button == k_button_left &&
                    context.have_live_pick) {
                    return fired(
                        RouteConsumer::k_shell,
                        {MapRelease{button_event->x, button_event->y, button_event->world_pick}},
                        stage);
                }
                break;
            }
            case RouteStage::k_right_release: {
                stage = RouteStage::k_left_release;
                if (button_up && button_event->button == k_button_right) {
                    return fired(RouteConsumer::k_shell, {MapPanEnd{}}, stage);
                }
                break;
            }
            case RouteStage::k_left_release: {
                stage = RouteStage::k_map_pan;
                if (button_up && button_event->button == k_button_left) {
                    return fired(RouteConsumer::k_shell, {ScrubRelease{}}, stage);
                }
                break;
            }
            case RouteStage::k_map_pan: {
                stage = RouteStage::k_end;
                if (context.map_pan_active && motion_event != nullptr) {
                    return fired(RouteConsumer::k_shell,
                                 {MapPan{motion_event->dx, motion_event->dy}}, std::nullopt);
                }
                break;
            }
            case RouteStage::k_end:
                break;
        }
    }
    return fired(RouteConsumer::k_shell, {}, std::nullopt);
}

std::vector<EventRoute> routeEvents(RoutingState& state, FrameInputs const& in,
                                    RouteContext const& context) {
    beginRouteFrame(state);
    RouteContext live = context;
    std::vector<EventRoute> routes;
    routes.reserve(in.events.size());
    for (ShellEvent const& event : in.events) {
        EventRoute route;
        std::optional<RouteStage> stage = RouteStage::k_start;
        bool first = true;
        while (stage.has_value()) {
            RouteStep step = routeEventStep(state, event, in, live, *stage);
            if (first) {
                route.forward_to_imgui = step.forward_to_imgui;
                route.consumer = step.consumer;
                first = false;
            }
            for (ShellCommand& command : step.commands) {
                followPanelCommand(live.panels, command);
                route.commands.push_back(std::move(command));
            }
            stage = step.resume;
        }
        routes.push_back(std::move(route));
    }
    return routes;
}

}  // namespace unbound::shell
