/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/shell.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/color_settings.hpp"
#include "src/unbound/shell/fly_keys.hpp"
#include "src/unbound/shell/follow_camera_pose.hpp"
#include "src/unbound/shell/funnel.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/large_scoreboard.hpp"
#include "src/unbound/shell/loadout_notice.hpp"
#include "src/unbound/shell/match_summary.hpp"
#include "src/unbound/shell/mouse_mode.hpp"
#include "src/unbound/shell/mouse_sensitivity.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/shell/view_policy.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/ui/spectate.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/chat_line_rated.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::shell {

namespace {

/// \brief Whether `key` is held in `held`.
[[nodiscard]] bool keyHeld(std::vector<bool> const& held, KeyCode key) {
    return key < held.size() && held[key];
}

/// \brief Appends both key slots of `binding` that are bound to `out`.
void addKeys(std::vector<int>* out, ResolvedKey const& binding) {
    for (KeyCode const key : binding.keys) {
        if (key != k_key_unknown) out->push_back(static_cast<int>(key));
    }
}

/// \brief The key sets the kill-cam rules know (`killcam`) and the ones the in-play release
///   reads (`play_release`).
struct ReleaseBindings {
    app::KillCamBindings killcam;
    app::KillCamBindings play_release;
};

/// \brief The kill-cam's and the in-play release's key sets from `bindings`.
/// \detail The free-fly keys (flyKeyCodes of `input_bindings` and the fly boost) count as
///   kill-cam camera keys only while the spectator camera flies free. In play the spectator and
///   free-fly keys request the release like any key; only the view keys stay out.
[[nodiscard]] ReleaseBindings releaseBindings(ShellBindings const& bindings,
                                              InputBindings const& input_bindings,
                                              CameraState const& cameras) {
    ReleaseBindings out;
    app::KillCamBindings& killcam = out.killcam;
    app::KillCamBindings& play = out.play_release;
    for (auto const* keys : {&bindings.time_faster, &bindings.time_slower, &bindings.time_reset,
                             &bindings.time_pause, &bindings.replay_back, &bindings.replay_forward,
                             &bindings.replay_start, &bindings.replay_end}) {
        addKeys(&killcam.playback, *keys);
    }
    for (auto const* keys :
         {&bindings.spec_next_team_1, &bindings.spec_next_team_2, &bindings.spec_prev_team_1,
          &bindings.spec_prev_team_2, &bindings.spec_top_view, &bindings.spec_first_person,
          &bindings.spec_third_person, &bindings.spec_freelook, &bindings.spec_toggle_free,
          &bindings.spec_next, &bindings.toggle_view, &bindings.view_first, &bindings.view_third_1,
          &bindings.view_third_2, &bindings.view_third_3}) {
        addKeys(&killcam.camera, *keys);
    }
    if (cameras.spectator_camera.mode() == ui::SpectatorMode::k_free_fly) {
        for (KeyCode const key : flyKeyCodes(input_bindings, bindings.spec_fly_boost)) {
            killcam.camera.push_back(static_cast<int>(key));
        }
    }
    addKeys(&killcam.screenshot, bindings.screenshot);
    addKeys(&play.playback, bindings.time_faster);
    for (auto const* keys :
         {&bindings.time_slower, &bindings.time_reset, &bindings.time_pause, &bindings.replay_back,
          &bindings.replay_forward, &bindings.replay_start, &bindings.replay_end}) {
        addKeys(&play.playback, *keys);
    }
    for (auto const* keys : {&bindings.toggle_view, &bindings.view_first, &bindings.view_third_1,
                             &bindings.view_third_2, &bindings.view_third_3}) {
        addKeys(&play.camera, *keys);
    }
    addKeys(&play.screenshot, bindings.screenshot);
    killcam.screens.push_back(static_cast<int>(k_key_escape));
    for (auto const* keys :
         {&bindings.open_menu, &bindings.loadout_screen, &bindings.chat, &bindings.chat_team}) {
        addKeys(&killcam.screens, *keys);
    }
    addKeys(&killcam.respawn, bindings.respawn);
    addKeys(&killcam.map, bindings.map);
    // ISSUE 26-08-03-03 Make every key configurable via the descriptor table
    killcam.window_mode.push_back(static_cast<int>(k_key_f11));
    killcam.window_mode_with_alt.push_back(static_cast<int>(k_key_return));
    play.window_mode = killcam.window_mode;
    play.window_mode_with_alt = killcam.window_mode_with_alt;
    play.screens = killcam.screens;
    play.respawn = killcam.respawn;
    play.map = killcam.map;
    return out;
}

/// \brief The colour viewer of the local player: `{agent_id, team}`, or the neutral
///   `{nullopt, k_spectator_team}` while a replay plays back.
ColorViewer colorViewerOf(ShellSession const& session, std::optional<std::uint64_t> agent_id,
                          std::uint8_t team) {
    if (session.replay_mode) return ColorViewer{std::nullopt, k_spectator_team};
    return ColorViewer{agent_id, team};
}

/// \brief One frame of stepShell: the state, the inputs and the outputs, and the frame-local
///   values the steps hand each other.
class Frame {
   public:
    /// \brief Starts a frame over `state` and `in` (copied: the frame adds the wheel to its
    ///   levels).
    Frame(ShellState& state, FrameInputs const& in)
        : m_s(state),
          m_in(in),
          m_view(*in.view),
          m_session(*in.session),
          m_config(*in.config),
          m_panels(in.panels),
          m_time_scale(in.time_scale) {}

    /// \brief Runs every step in stepShell's order and returns the outputs.
    ShellOutputs run() {
        frameTop();
        route();
        afterEvents();
        assemble();
        return std::move(m_out);
    }

   private:
    /// \brief The camera context as of now.
    [[nodiscard]] CameraContext cameraContext() const {
        CameraContext context;
        context.app_mode = m_s.screen.app_mode;
        context.awaiting_respawn = m_s.death.awaiting_respawn;
        context.active_slice = m_s.active_slice;
        context.supports_mouselook = m_in.supports_mouselook;
        context.can_hot_swap = m_session.can_hot_swap;
        return context;
    }

    /// \brief Applies a camera change's effects: a new slice re-points the active slice and the
    ///   renderer.
    void applyCameraEffects(CameraEffects const& effects) {
        if (!effects.slice.has_value()) return;
        m_s.active_slice = *effects.slice;
        m_out.renderer.emplace_back(SliceChanged{m_s.active_slice});
    }

    /// \brief What a published spawn is built against, as of now.
    [[nodiscard]] FunnelContext funnelContext() const {
        FunnelContext context{.map = *m_in.map.map};
        context.active_slice = m_s.active_slice;
        context.free_heading = sessionFreeHeading(m_s.cameras, m_session);
        context.respawn_hold = spawnHoldFromDelay(sessionRespawnDelayS(m_s.funnel, m_session));
        return context;
    }

    /// \brief Applies what the funnel and death calls left: a published spawn re-points the slice
    ///   (local play), the renderer learns it and drops its trails, the look re-seeds along it; an
    ///   opened spawn screen resets the map view.
    void applyFunnelEffects() {
        FunnelAppEffects const effects = takeFunnelAppEffects(m_s.funnel);
        if (effects.published_spawn.has_value()) {
            if (m_session.net_mode == ShellNetMode::k_local)
                m_s.active_slice = *effects.published_spawn;
            m_out.renderer.emplace_back(SliceChanged{m_s.active_slice});
            m_out.renderer.emplace_back(ClearTrails{});
            reseedLook(m_s.cameras, effects.published_spawn->direction);
        }
        if (effects.reset_map_view) m_out.renderer.emplace_back(ResetMapView{});
    }

    /// \brief The mouse sensitivity in radians per pixel, scaled when mouse_fov_scaling is on by
    ///   fovSensitivityScale(the FOV target the controls set last frame, the normalised rest FOV).
    /// \detail frameTop takes it once into m_look_radians_per_pixel, so every look site of the
    ///   frame (the play look and the spectator step) turns at the same rate.
    [[nodiscard]] double lookRadiansPerPixel() const {
        double const base =
            app::mouseRadiansPerPixel(m_config.mouse_dpi, m_config.mouse_cm_per_360);
        if (!m_config.mouse_fov_scaling) return base;
        double const rest_deg =
            render::normalizeFovRange(m_config.fov_min_deg, m_config.fov_deg, m_config.fov_max_deg)
                .rest_deg;
        return base * app::fovSensitivityScale(m_s.controls.look_fov_deg, rest_deg);
    }

    /// \brief The frame top: the death and funnel frame starts, the backend swap, the map change,
    ///   the session's map and clamp.
    void frameTop() {
        m_look_radians_per_pixel = lookRadiansPerPixel();
        refreshColorPalette(
            m_s.palette, colorSettingsFromConfig(m_config),
            colorViewerOf(m_session, m_view.local.agent_id, m_view.local.server_team));
        beginDeathFrame(m_s.death, m_s.screen, m_view, m_in.now_ns,
                        spawnHoldFromDelay(sessionRespawnDelayS(m_s.funnel, m_session)),
                        m_s.request_ids, m_out.requests);
        m_spawn_button_shown = heldForRelease(m_view.local);
        m_body_waiting = m_spawn_button_shown || m_s.death.death_answer_pending;
        beginFunnelFrame(m_s.funnel, m_s.screen, m_s.death, m_view, m_session);
        if (m_in.backend_swap.has_value()) {
            m_s.cameras.pending_backend_swap = false;
            applyCameraEffects(applyBackendSwap(m_s.cameras, *m_in.backend_swap,
                                                m_view.session.slice_view_allowed, cameraContext(),
                                                m_session, m_s.request_ids, m_out.requests));
        }
        if (m_in.map_changed) restartFunnelForMapChange(m_s.funnel, m_s.screen, m_s.death);
        followSessionMap(m_s.funnel, m_s.screen, m_view);
        applyFunnelEffects();
        applyCameraEffects(beginCameraFrame(m_s.cameras, m_view, m_session, cameraContext(),
                                            m_s.request_ids, m_out.requests));
        bool const summary_was_open = m_s.match_summary.open;
        std::shared_ptr<MatchSummaryTag const> const last_shown = m_s.match_summary.shown;
        observeMatchSummaries(m_s.match_summary, m_view);
        m_summary_arrived =
            m_s.match_summary.open && (!summary_was_open || m_s.match_summary.shown != last_shown);
        m_panels.match_summary_focused = m_s.match_summary.focused;
        m_panels.large_scoreboard_open = m_s.large_scoreboard.open;
    }

    /// \brief What the voice menu offers now: ui::voiceMenuAvailability of the live poll state,
    ///   with role = the join funnel's role (k_flex when unpicked) when its mode has roles, else
    ///   nullopt.
    [[nodiscard]] ui::VoiceMenuAvailability voiceAvailability() const {
        ui::VoiceMenuAvailability available = ui::voiceMenuAvailability(m_view.poll.state);
        ui::JoinFunnel const& funnel = m_s.funnel.join_funnel;
        if (funnel.roles) available.role = funnel.role.value_or(PlayerRole::k_flex);
        return available;
    }

    /// \brief The name of each voice-grid position's key, in grid index order: each
    ///   `bind_voice_*` binding's primary, else its secondary (empty when both are).
    [[nodiscard]] std::array<std::string, ui::k_voice_grid_size> voiceGridKeyNames() const {
        std::array<GameConfig::Binding const*, ui::k_voice_grid_size> const bindings{
            &m_config.bind_voice_top_1, &m_config.bind_voice_top_2, &m_config.bind_voice_top_3,
            &m_config.bind_voice_top_4, &m_config.bind_voice_top_5, &m_config.bind_voice_mid_1,
            &m_config.bind_voice_mid_2, &m_config.bind_voice_mid_3, &m_config.bind_voice_mid_4,
            &m_config.bind_voice_mid_5, &m_config.bind_voice_bot_1, &m_config.bind_voice_bot_2,
            &m_config.bind_voice_bot_3, &m_config.bind_voice_bot_4, &m_config.bind_voice_bot_5};
        std::array<std::string, ui::k_voice_grid_size> names;
        for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
            names[i] = bindings[i]->primary.empty() ? bindings[i]->secondary : bindings[i]->primary;
        }
        return names;
    }

    /// \brief The router's context for `routed`, from the live state.
    [[nodiscard]] RouteContext routeContext(ShellEvent const& routed,
                                            ReleaseBindings const& release) const {
        ui::TutorialView const tutorial_view = m_view.tutorial.value_or(ui::TutorialView{});
        RouteContext context;
        context.panels = m_panels;
        context.app_mode = m_s.screen.app_mode;
        context.killcam_on = m_s.death.killcam_on;
        context.death_cam_active = m_s.death.death_cam_posed;
        context.spawn_button_shown = m_spawn_button_shown;
        context.body_waiting = m_body_waiting;
        context.killcam_skip_allowed = m_s.death.killcam_skip_allowed;
        context.spawn_release_ready = m_view.local.spawn_release_ready;
        context.relative_mouse = m_in.window_relative_mouse;
        context.spectating = m_s.cameras.spectating;
        context.debug_spectate = m_s.cameras.debug_spectate;
        context.replay_playback_active = m_view.replay_playback.active;
        context.live_playback =
            !m_session.replay_mode && m_view.replay_playback.active && m_view.replay_playback.live;
        context.view_keys_allowed = !m_session.tutorial_active || tutorial_view.gates.view_toggle ||
                                    tutorial_view.completed;
        context.slice_toggle_allowed =
            (!m_session.tutorial_active || tutorial_view.gates.side_view ||
             tutorial_view.completed) &&
            app::sliceToggleAllowed(app::ViewPolicyInputs{
                m_session.net_mode != ShellNetMode::k_local,
                !sessionFreeHeading(m_s.cameras, m_session), m_view.session.slice_view_allowed});
        context.funnel_input_live =
            ui::funnelInputLive(m_s.funnel.join_funnel, m_s.screen.app_mode != AppMode::k_playing);
        ui::FunnelPanels const panels = funnelPanelsOf(m_s.funnel, m_session);
        context.map_active = panels.map_active;
        context.funnel_key_step =
            ui::funnelKeyStep(panels.team == ui::PanelState::k_active, panels.role_step);
        context.have_live_pick = m_s.funnel.have_live_pick;
        context.map_pan_active = m_s.funnel.map_pan_active;
        context.tutorial_map_screen = m_session.tutorial_active &&
                                      (tutorial_view.gates.map_screen || tutorial_view.completed);
        context.tutorial_loadout_screen =
            m_session.tutorial_active &&
            (tutorial_view.gates.loadout_screen || tutorial_view.completed);
        context.highlight_active = m_view.highlight.active;
        context.team_count = m_s.funnel.join_funnel.team_count;
        context.window_width = m_in.window_width;
        context.window_height = m_in.window_height;
        context.voice_availability = voiceAvailability();
        context.killcam_bindings = &release.killcam;
        context.play_release_bindings = &release.play_release;
        auto const* const press = std::get_if<MouseButtonEvent>(&routed);
        if (press != nullptr && press->down) {
            context.over_funnel_column = ui::panelContains(
                ui::funnelColumnBounds(funnelColumnLayoutFor(m_in.display_width, m_view.team_count,
                                                             m_s.funnel.join_funnel.roles)),
                press->x / m_in.ui_scale, press->y / m_in.ui_scale);
        }
        if (press != nullptr && press->down && press->button == k_button_left) {
            context.over_spawn_button =
                m_spawn_button_shown &&
                app::rectContains(m_spawn_button_rect, press->x / m_in.ui_scale,
                                  press->y / m_in.ui_scale);
            HudState hit_state;
            hit_state.spectator_rows = &m_s.assembly.spectator_rows;
            hit_state.playback = m_view.replay_playback.active ? &m_view.replay_playback : nullptr;
            context.over_hud_action =
                m_s.assembly.spectator_hud_active &&
                render::spectatorHudHit(drawnHudLayout(m_s.assembly), hit_state,
                                        std::max(1, static_cast<int>(m_in.display_width)),
                                        std::max(1, static_cast<int>(m_in.display_height)),
                                        press->x / m_in.ui_scale, press->y / m_in.ui_scale)
                    .has_value();
        }
        return context;
    }

    /// \brief Sends one playback key to the session thread as its PlaybackCommand.
    void playbackKey(PlaybackKey const& key) {
        bool const live_playback =
            !m_session.replay_mode && m_view.replay_playback.active && m_view.replay_playback.live;
        std::int64_t const jump_ns = key.shift ? k_jump_long_ns : k_jump_short_ns;
        auto const send = [&](PlaybackCommandKind kind, std::int64_t value_ns) {
            issue(m_s.request_ids, m_out.requests, PlaybackCommand{0, kind, value_ns});
        };
        switch (key.kind) {
            case PlaybackKeyKind::k_faster:
                send(PlaybackCommandKind::k_faster, 0);
                break;
            case PlaybackKeyKind::k_slower:
                send(PlaybackCommandKind::k_slower, 0);
                break;
            case PlaybackKeyKind::k_reset:
                send(PlaybackCommandKind::k_reset, 0);
                break;
            case PlaybackKeyKind::k_toggle_pause:
                send(PlaybackCommandKind::k_toggle_pause, 0);
                break;
            case PlaybackKeyKind::k_back:
                send(PlaybackCommandKind::k_jump_by, -jump_ns);
                break;
            case PlaybackKeyKind::k_forward:
                send(PlaybackCommandKind::k_jump_by, jump_ns);
                break;
            case PlaybackKeyKind::k_start:
                send(PlaybackCommandKind::k_jump_to,
                     live_playback ? m_view.replay_playback.start_ns : m_session.replay_start_ns);
                break;
            case PlaybackKeyKind::k_end:
                send(PlaybackCommandKind::k_jump_to, live_playback
                                                         ? std::numeric_limits<std::int64_t>::max()
                                                         : m_session.replay_end_ns);
                break;
        }
    }

    /// \brief Performs one routed command of `event`: the death module, the funnel, then the
    ///   frame's own actions.
    void perform(ShellCommand const& command, ShellEvent const& event) {
        applyDeathCommand(m_s.death, m_s.screen, m_s.funnel, command, m_view, m_s.request_ids,
                          m_out.requests);
        applyFunnelCommand(m_s.funnel, m_s.screen, m_s.death, command, m_frame_in, funnelContext(),
                           m_s.request_ids, m_out.requests);
        applyFunnelEffects();
        std::visit(
            [&](auto const& c) {
                using T = std::decay_t<decltype(c)>;
                if constexpr (std::is_same_v<T, CloseChat>) {
                    m_s.routing.chat_input_open = false;
                    m_out.panels.emplace_back(ClearChatDraft{});
                } else if constexpr (std::is_same_v<T, OpenChat>) {
                    m_out.panels.emplace_back(ClearChatDraft{});
                } else if constexpr (std::is_same_v<T, CloseLoadoutScreen>) {
                    m_panels.loadout_screen_open = false;
                    m_out.panels.emplace_back(CloseLoadoutPanel{});
                } else if constexpr (std::is_same_v<T, OpenSettings>) {
                    m_panels.settings_open = true;
                    m_out.panels.emplace_back(OpenSettingsPanel{});
                } else if constexpr (std::is_same_v<T, CloseSettings>) {
                    m_panels.settings_open = false;
                    m_out.panels.emplace_back(CloseSettingsPanel{});
                } else if constexpr (std::is_same_v<T, ToggleLoadoutScreen>) {
                    m_panels.loadout_screen_open = !m_panels.loadout_screen_open;
                    if (m_panels.loadout_screen_open) {
                        m_loadout_rows_seeded = true;
                        m_out.panels.emplace_back(OpenLoadoutPanel{});
                    } else {
                        m_out.panels.emplace_back(CloseLoadoutPanel{});
                    }
                } else if constexpr (std::is_same_v<T, SelectLoadoutRow>) {
                    m_out.panels.emplace_back(SelectLoadoutPanelRow{c.row});
                    Loadout const loadout =
                        m_loadout_rows_seeded
                            ? loadoutFromConfig(m_config, c.row)
                            : m_in.loadout_screen_rows[static_cast<std::size_t>(c.row - 1)];
                    static_cast<void>(chooseLoadout(m_s.funnel, m_s.death, m_view, c.row, loadout));
                } else if constexpr (std::is_same_v<T, Screenshot>) {
                    m_out.renderer.emplace_back(TakeScreenshot{});
                } else if constexpr (std::is_same_v<T, ReplayKey>) {
                    issue(m_s.request_ids, m_out.requests, ReplayRequest{0, c.kind});
                } else if constexpr (std::is_same_v<T, TimeScaleKey>) {
                    app::TimeScale const next = app::applyTimeScaleCommand(m_time_scale, c.command);
                    if (next != m_time_scale) {
                        m_time_scale = next;
                        m_out.requests.time_scale = m_time_scale;
                    }
                } else if constexpr (std::is_same_v<T, PlaybackKey>) {
                    playbackKey(c);
                } else if constexpr (std::is_same_v<T, CycleWindowMode>) {
                    ++m_out.window.window_mode_cycles;
                } else if constexpr (std::is_same_v<T, WindowResized>) {
                    m_out.window.reapply_window_mode = true;
                } else if constexpr (std::is_same_v<T, SuicideKey>) {
                    issue(m_s.request_ids, m_out.requests, SuicideRequest{});
                } else if constexpr (std::is_same_v<T, ChooseLoadout>) {
                    bool const team_panel_active =
                        m_s.screen.app_mode == AppMode::k_birds_eye_select_spawn &&
                        funnelPanelsOf(m_s.funnel, m_session).team == ui::PanelState::k_active;
                    if (!team_panel_active) {
                        chooseSavedLoadout(m_s.funnel, m_s.screen, m_s.death, m_view, c.index,
                                           loadoutFromConfig(m_config, c.index),
                                           loadoutName(m_config, c.index), m_in.now_ns,
                                           m_config.auto_close_spawn_screen,
                                           m_session.tutorial_active);
                    }
                } else if constexpr (std::is_same_v<T, MapWheel>) {
                    m_out.renderer.emplace_back(MapViewWheel{c.notches});
                } else if constexpr (std::is_same_v<T, SpectatorClick>) {
                    m_spectator_click = true;
                    auto const* const button = std::get_if<MouseButtonEvent>(&event);
                    m_spectator_click_ray =
                        button != nullptr ? button->cursor_ray : std::optional<Ray3d>{};
                } else if constexpr (std::is_same_v<T, HudPress>) {
                    m_hud_press = std::pair<float, float>{c.x, c.y};
                } else if constexpr (std::is_same_v<T, ScrubRelease>) {
                    endHudDrags(m_s.assembly);
                } else if constexpr (std::is_same_v<T, MapPan>) {
                    m_out.renderer.emplace_back(MapViewDrag{c.dx, c.dy});
                } else if constexpr (std::is_same_v<T, SayVoiceLine>) {
                    issue(m_s.request_ids, m_out.requests, VoiceRequest{0, c.call});
                } else if constexpr (std::is_same_v<T, SendPollAction>) {
                    issue(m_s.request_ids, m_out.requests, PollActionRequest{0, c.action});
                } else if constexpr (std::is_same_v<T, ToggleMatchSummary>) {
                    toggleMatchSummary(m_s.match_summary);
                    m_panels.match_summary_focused = m_s.match_summary.focused;
                } else if constexpr (std::is_same_v<T, CloseMatchSummary>) {
                    closeMatchSummary(m_s.match_summary);
                    m_panels.match_summary_focused = m_s.match_summary.focused;
                } else if constexpr (std::is_same_v<T, ToggleLargeScoreboard>) {
                    toggleLargeScoreboard(m_s.large_scoreboard, c.by_tab);
                    m_panels.large_scoreboard_open = m_s.large_scoreboard.open;
                } else if constexpr (std::is_same_v<T, ToggleSpectatorHud>) {
                    m_s.assembly.hud_hidden = !m_s.assembly.hud_hidden;
                } else if constexpr (std::is_same_v<T, LeaveHighlight>) {
                    issue(m_s.request_ids, m_out.requests,
                          KillCamRequest{0, KillCamRequestKind::k_skip});
                }
            },
            command);
    }

    /// \brief Routing: the panel actions, then every event handler by handler.
    void route() {
        m_spawn_button_rect = app::spawnButtonRect(static_cast<int>(m_in.display_width),
                                                   static_cast<int>(m_in.display_height));
        ReleaseBindings const release =
            releaseBindings(*m_in.bindings, *m_in.input_bindings, m_s.cameras);
        beginRouteFrame(m_s.routing);
        applyFunnelPanelActions(m_s.funnel, m_s.screen, m_s.death, m_frame_in, funnelContext(),
                                m_s.request_ids, m_out.requests);
        applyFunnelEffects();
        if (m_in.panel_actions.chat_send.has_value()) {
            if (m_in.panel_actions.chat_send->empty()) {
                m_s.routing.chat_input_open = false;
            } else if (!chatLineRated(*m_in.panel_actions.chat_send) ||
                       tryChatLine(m_s.routing.chat_cooldown, m_in.now_ns)) {
                issue(m_s.request_ids, m_out.requests,
                      ChatRequest{0, m_s.routing.chat_scope, *m_in.panel_actions.chat_send});
                m_s.routing.chat_input_open = false;
            }
        }
        if (m_in.panel_actions.highlight_pick.has_value()) {
            ui::HighlightPick const& pick = *m_in.panel_actions.highlight_pick;
            issue(m_s.request_ids, m_out.requests,
                  KillCamRequest{0, KillCamRequestKind::k_highlight, pick.agent_id, pick.tick});
        }
        m_out.routes.reserve(m_in.events.size());
        m_voice_masked_keys = m_s.routing.voice_menu_keys;
        for (ShellEvent const& event : m_in.events) {
            EventRoute& route = m_out.routes.emplace_back();
            std::optional<RouteStage> stage = RouteStage::k_start;
            bool first_step = true;
            while (stage.has_value()) {
                RouteStep const step = routeEventStep(m_s.routing, event, m_frame_in,
                                                      routeContext(event, release), *stage);
                stage = step.resume;
                if (first_step) {
                    first_step = false;
                    route.forward_to_imgui = step.forward_to_imgui;
                    route.consumer = step.consumer;
                    if (step.consumer == RouteConsumer::k_quit) m_out.window.quit = true;
                }
                for (KeyCode const key : m_s.routing.voice_menu_keys) {
                    if (std::ranges::find(m_voice_masked_keys, key) == m_voice_masked_keys.end()) {
                        m_voice_masked_keys.push_back(key);
                    }
                }
                for (ShellCommand const& command : step.commands) {
                    perform(command, event);
                    route.commands.push_back(command);
                }
                if (m_session.replay_mode && m_session.camera_track) {
                    for (ShellCommand const& command : step.commands) {
                        if (std::holds_alternative<SpectatorKey>(command) ||
                            std::holds_alternative<ToggleView>(command) ||
                            std::holds_alternative<SelectView>(command)) {
                            m_s.camera_track.released = true;
                        }
                    }
                }
                CameraCommandOutput const camera_step =
                    applyCameraCommands(m_s.cameras, m_frame_in, step.commands, cameraContext(),
                                        m_s.request_ids, m_out.requests);
                applyCameraEffects(camera_step.effects);
                m_wheel.up = (m_wheel.up || camera_step.wheel_notches.up) &&
                             !camera_step.wheel_notches_taken.up;
                m_wheel.down = (m_wheel.down || camera_step.wheel_notches.down) &&
                               !camera_step.wheel_notches_taken.down;
                m_wheel_fov_step_in = m_wheel_fov_step_in || camera_step.wheel_fov_step_in;
                m_wheel_fov_step_out = m_wheel_fov_step_out || camera_step.wheel_fov_step_out;
                if (camera_step.renderer_wheel.has_value()) {
                    m_out.renderer.emplace_back(
                        GameplayWheel{camera_step.renderer_wheel->notches,
                                      camera_step.renderer_wheel->view_mode});
                }
            }
        }
    }

    /// \brief Closes the large scoreboard when this frame's state asks for it, and ends a spent Tab
    ///   press (observeLargeScoreboard).
    void closeLargeScoreboard() {
        LargeScoreboardGates gates;
        gates.tab_held = keyHeld(m_in.held_keys, k_key_tab);
        gates.app_mode = m_s.screen.app_mode;
        gates.settings_open = m_panels.settings_open;
        gates.loadout_screen_open = m_panels.loadout_screen_open;
        gates.tutorial_dialog_open = m_panels.tutorial_dialog_open;
        gates.match_summary_focused = m_panels.match_summary_focused;
        gates.highlight_active = m_view.highlight.active;
        gates.summary_arrived = m_summary_arrived;
        observeLargeScoreboard(m_s.large_scoreboard, gates);
        m_panels.large_scoreboard_open = m_s.large_scoreboard.open;
    }

    /// \brief After the events: the large scoreboard's close rule, the relative mouse, the look and
    ///   fly, the controls, the HUD pointer, the funnel's view sync, the voice menu's close rule,
    ///   the spectator cameras, the death frame and the listener.
    void afterEvents() {
        closeLargeScoreboard();
        CameraState const& cameras = m_s.cameras;
        bool const spectator_turns_view =
            cameras.spectator_camera.mode() == ui::SpectatorMode::k_free_fly ||
            (cameras.spectator_camera.mode() == ui::SpectatorMode::k_follow &&
             cameras.spectator_camera.followView() == ui::FollowView::k_freelook);
        m_spectator_look_held =
            spectatorCamerasOn(cameras) && m_in.supports_mouselook && spectator_turns_view &&
            (cameras.debug_spectate || (m_in.mouse_buttons & buttonMask(k_button_right)) != 0);
        app::MouseOwners owners;
        owners.config_menu_open = m_panels.settings_open;
        owners.loadout_screen_open = m_panels.loadout_screen_open;
        owners.match_summary_focused = m_panels.match_summary_focused;
        owners.large_scoreboard_open = m_panels.large_scoreboard_open;
        owners.chat_open = m_s.routing.chat_input_open;
        owners.tutorial_dialog_open = m_panels.tutorial_dialog_open;
        owners.fly_active = cameras.debug_spectate;
        owners.spectating = cameras.spectating;
        owners.spectator_look_held = m_spectator_look_held;
        owners.app_mode = m_s.screen.app_mode;
        owners.view_mode = cameras.view_mode;
        m_relative_mouse = app::wantsRelativeMouse(owners);
        m_out.window.relative_mouse = m_relative_mouse;
        bool const mode_switched = m_in.applied_relative_mouse != m_relative_mouse;

        m_s.death.death_cam_posed = deathCamPoseOfFrame(1.0).has_value();
        beginAssemblyFrame(m_s.assembly, m_view, m_session, m_s.death, m_s.cameras.debug_spectate,
                           m_in.now_ns);
        HudPointerInputs pointer;
        pointer.press = m_hud_press;
        pointer.mouse_x = m_in.mouse_x;
        HudPointerOutput const pointer_out =
            updateHudPointer(m_s.assembly, m_frame_in, pointer, m_s.request_ids, m_out.requests);
        if (pointer_out.hit) m_spectator_click = false;
        if (pointer_out.follow_agent.has_value()) {
            followFromHud(m_s.cameras, *pointer_out.follow_agent);
            if (m_session.replay_mode && m_session.camera_track) {
                m_s.camera_track.released = true;
            }
        }

        syncFunnelFromView(m_s.funnel, m_view);
        forgetLostSpot(m_s.funnel, m_view, *m_in.map.map);
        if (m_s.routing.voice_menu.has_value() &&
            (!voiceMenuAllowed(
                 m_s.routing, m_frame_in,
                 routeContext(QuitEvent{}, releaseBindings(*m_in.bindings, *m_in.input_bindings,
                                                           m_s.cameras))) ||
             !ui::voiceMenuOpen(*m_s.routing.voice_menu, voiceAvailability()))) {
            m_s.routing.voice_menu.reset();
        }
        WatchContext watch_context;
        watch_context.killcam_on = m_s.death.killcam_on;
        watch_context.death_cam_active = m_s.death.death_cam_posed;
        watch_context.highlight_active = m_view.highlight.active;
        watch_context.funnel_watching = m_s.funnel.join_funnel.watching;
        watch_context.supports_mouselook = m_in.supports_mouselook;
        if (m_spectator_click) watch_context.click_ray = m_spectator_click_ray;
        CameraRequest watch_request = killcamCameraRequest(m_s.death, m_view);
        CameraRequest const highlight_request = highlightCameraRequest(m_s.match_summary, m_view);
        if (watch_request.kind == CameraRequest::Kind::k_none) watch_request = highlight_request;
        WatchOutput const watch_out =
            updateWatching(m_s.cameras, m_frame_in, watch_request, watch_context);
        if (watch_out.watch_started) startWatching(m_s.funnel, m_s.screen);
        LookContext look_context;
        look_context.app_mode = m_s.screen.app_mode;
        look_context.chat_input_open = m_s.routing.chat_input_open;
        look_context.panels.settings_open = m_panels.settings_open;
        look_context.panels.loadout_screen_open = m_panels.loadout_screen_open;
        look_context.panels.large_scoreboard_open = m_panels.large_scoreboard_open;
        look_context.supports_mouselook = m_in.supports_mouselook;
        look_context.relative_mouse = m_relative_mouse;
        look_context.mouse_dx = mode_switched ? 0.0F : m_in.mouse_dx;
        look_context.mouse_dy = mode_switched ? 0.0F : m_in.mouse_dy;
        look_context.radians_per_pixel = m_look_radians_per_pixel;
        if (m_session.tutorial_active && m_view.tutorial.has_value()) {
            followTutorialRespawn(m_s.cameras, *m_view.tutorial);
        }
        m_mouse_left = updateCameraLook(m_s.cameras, look_context);

        applyWheelNotches(*m_in.input_bindings, m_wheel, &m_frame_in.levels);
        ControlsContext controls_context;
        controls_context.app_mode = m_s.screen.app_mode;
        controls_context.funnel_watching = m_s.funnel.join_funnel.watching;
        controls_context.chat_input_open = m_s.routing.chat_input_open;
        controls_context.panels.settings_open = m_panels.settings_open;
        controls_context.panels.loadout_screen_open = m_panels.loadout_screen_open;
        controls_context.panels.match_summary_focused = m_panels.match_summary_focused;
        controls_context.panels.large_scoreboard_open = m_panels.large_scoreboard_open;
        controls_context.panels.tutorial_dialog_open = m_panels.tutorial_dialog_open;
        // ISSUE 26-09-07-19 Real view_yaw for bots and side-view players
        controls_context.side_view_yaw =
            std::atan2(m_s.active_slice.direction.y, m_s.active_slice.direction.x);
        if (m_in.ego_lock_face.has_value()) {
            controls_context.facing_normal =
                Vec3d{m_in.ego_lock_face->x, m_in.ego_lock_face->y, m_in.ego_lock_face->z};
        }
        controls_context.keymap_settings = m_in.keymap_settings;
        controls_context.wheel_fov_step_in = m_wheel_fov_step_in;
        controls_context.wheel_fov_step_out = m_wheel_fov_step_out;
        controls_context.body_route = debugSpectateRoute(m_s.cameras);
        controls_context.masked_keys = m_voice_masked_keys;
        m_out.controls = updateControls(m_s.controls, m_frame_in, m_s.cameras, controls_context);

        CameraRequest const death_camera =
            updateDeath(m_s.death, m_s.screen, m_s.funnel, m_frame_in, m_s.cameras, m_panels,
                        funnelContext(), m_s.request_ids, m_out.requests);
        applyFunnelEffects();
        m_top_view_pose = topViewPoseOfFrame();
        if (m_s.death.death_cam.has_value() && !m_s.death.death_cam->from_top &&
            !m_s.death.death_cam->rise.has_value()) {
            DeathCam& cam = *m_s.death.death_cam;
            cam.rise = app::deathCamRise(*m_in.map.map, cam.start, m_top_view_pose,
                                         m_in.map.max_terrain_mm);
        }
        std::optional<CameraPose> const death_cam_pose = deathCamPoseOfFrame(1.0);
        m_s.death.death_cam_posed = death_cam_pose.has_value();
        m_out.listener =
            updateListener(m_s.cameras, m_frame_in, death_camera, m_s.active_slice,
                           m_in.ego_velocity, m_s.death.killcam_on ? std::nullopt : death_cam_pose);
        m_playing = m_s.screen.app_mode == AppMode::k_playing;
        m_connecting = m_s.screen.app_mode == AppMode::k_connecting;
        endFunnelFrame(m_s.funnel, m_s.screen);
    }

    /// \brief The death cam's pose this frame (ui::deathCamPose), or nullopt without a death cam
    ///   or when the player's own camera shows.
    /// \detail The rise is ui::topDeathCamRise(m_top_view_pose) when from_top, else death_cam.rise
    ///   (ui::openDeathCamRise(death_cam.start) while it is not built).
    ///   The remaining hold is spawn_hold_left less one physics tick for a body held until release
    ///   (it keeps one tick while ready), floored at 0, while spawnHeld(view.local); nullopt
    ///   otherwise. The ego is app::followCameraPose of the local body in the view mode (k_first:
    ///   first person, k_third: the mouselook port's rig) with the cameras' look and `agent_frac`;
    ///   nullopt in k_side or without a body.
    [[nodiscard]] std::optional<CameraPose> deathCamPoseOfFrame(double agent_frac) const {
        if (!m_s.death.death_cam.has_value()) return std::nullopt;
        DeathCam const& cam = *m_s.death.death_cam;
        LocalPlayerView const& local = m_view.local;
        std::optional<std::int64_t> remaining;
        if (spawnHeld(local)) {
            std::int64_t const tick = local.state.spawn.hold_until_release ? k_physics_tick_ns : 0;
            remaining = std::max<std::int64_t>(0, toNanos(local.spawn_hold_left) - tick);
        }
        std::optional<CameraPose> ego;
        CameraState const& cameras = m_s.cameras;
        if (local.has_body && cameras.view_mode != ViewMode::k_side) {
            ui::FollowView const follow_view = cameras.view_mode == ViewMode::k_first
                                                   ? ui::FollowView::k_first
                                                   : ui::FollowView::k_third;
            ego = app::followCameraPose(
                local.state, follow_view,
                ui::FollowLook{cameras.look_heading_yaw, cameras.look_view_pitch},
                thirdPortRig(m_config, cameras.mouselook_view), m_in.third_person_distance_scale,
                *m_in.map.map, agent_frac);
        }
        // ISSUE 26-12-21-05 The first-person viewmodel pops in at the death cam's hand-off
        ui::DeathCamRise const rise = [&] {
            if (cam.from_top) return ui::topDeathCamRise(m_top_view_pose);
            if (cam.rise.has_value()) return *cam.rise;
            return ui::openDeathCamRise(cam.start);
        }();
        return ui::deathCamPose(rise, m_top_view_pose, ego, m_frame_in.now_ns - cam.started_ns,
                                remaining);
    }

    /// \brief The whole map's top view at this frame's window aspect (16:9 without a height) and
    ///   field of view.
    [[nodiscard]] CameraPose topViewPoseOfFrame() const {
        GameMap const& map = *m_in.map.map;
        double const top_view_aspect =
            m_in.window_height > 0
                ? static_cast<double>(m_in.window_width) / static_cast<double>(m_in.window_height)
                : 16.0 / 9.0;
        return ui::topViewPose(
            map.width_m * 1000.0, map.depth_m * 1000.0, m_in.map.max_terrain_mm,
            render::verticalFovRad(m_out.controls.fov_target_deg, top_view_aspect),
            top_view_aspect);
    }

    /// \brief The hot reload, the spectator camera's step, and the frame's HUD, scene and labels.
    void assemble() {
        m_out.reload = updateHotReload(m_s.reload, m_in.now_ns, m_config, m_session.config_dir);
        if (m_out.reload.spectator_layout_changed) endHudDrags(m_s.assembly);

        LocalPlayerView const& local_view = m_view.local;
        PlayerState const& snapshot = local_view.state;
        std::vector<PlayerState> const& bots = *m_view.others;
        std::vector<AgentIdentity> const& roster = *m_view.roster;
        GameMap const& map = *m_in.map.map;

        std::int64_t const tick_wall_ns = app::tickWallPeriodNs(m_time_scale, k_physics_tick_ns);
        double const sub_tick_frac =
            m_in.sub_tick_override.has_value()
                ? std::clamp(*m_in.sub_tick_override, 0.0, 1.0)
                : advanceSubTick(m_s.assembly, toNanos(local_view.world_tick), m_in.now_ns,
                                 tick_wall_ns);
        if (m_session.replay_mode && m_session.camera_track && !m_s.camera_track.released &&
            m_view.replay_playback.active) {
            std::optional<std::uint64_t> const pov_agent =
                trackPovAgent(*m_session.camera_track,
                              displayedRecordingNs(m_view.replay_playback, sub_tick_frac));
            ui::SpectatorCamera& spectator = m_s.cameras.spectator_camera;
            if (pov_agent && !(spectator.mode() == ui::SpectatorMode::k_follow &&
                               spectator.target() == pov_agent &&
                               spectator.followView() == ui::FollowView::k_first)) {
                spectator.followInstant(*pov_agent, ui::FollowView::k_first);
            }
        }

        CameraPose const& top_view_pose = m_top_view_pose;
        SpectatorStepContext step_context;
        step_context.chat_input_open = m_s.routing.chat_input_open;
        step_context.panels.settings_open = m_panels.settings_open;
        step_context.panels.loadout_screen_open = m_panels.loadout_screen_open;
        step_context.supports_mouselook = m_in.supports_mouselook;
        step_context.look_held = m_spectator_look_held;
        step_context.relative_mouse = m_relative_mouse;
        step_context.mouse = m_mouse_left;
        step_context.radians_per_pixel = m_look_radians_per_pixel;
        ActionLevels fly_levels = m_out.controls.levels;
        bool const live_playback =
            !m_session.replay_mode && m_view.replay_playback.active && m_view.replay_playback.live;
        if (m_session.replay_mode || live_playback) {
            std::vector<std::uint32_t> const playback_keys =
                heldPlaybackKeys(*m_in.bindings, m_in.held_keys);
            dropKeyLevels(*m_in.input_bindings, playback_keys, &fly_levels);
        }
        step_context.fly_keys = flyInputFromLevels(
            fly_levels,
            bindingHeld(m_in.bindings->spec_fly_boost, m_in.held_keys, m_in.mouse_buttons));
        step_context.move_leaves_follow = !m_s.cameras.debug_spectate && !m_s.death.killcam_on &&
                                          !m_s.death.death_cam.has_value() &&
                                          !m_view.highlight.active;
        step_context.top_view_pose = top_view_pose;
        step_context.map = &map;
        CameraState const& cameras = m_s.cameras;
        if (spectatorCamerasOn(cameras) && m_in.supports_mouselook) {
            std::vector<PlayerState> const targets = spectatorTargets(cameras, m_view);
            ui::SpectateState const destination_target{true, cameras.spectator_camera.target()};
            if (PlayerState const* const agent = ui::followedAgent(targets, destination_target);
                agent != nullptr) {
                step_context.destination =
                    app::followCameraPose(*agent, cameras.spectator_camera.followView(),
                                          cameras.spectator_camera.followLook(*agent),
                                          thirdPortRig(m_config, cameras.spectate_port),
                                          m_in.third_person_distance_scale, map, sub_tick_frac);
            }
        }
        std::optional<ui::SpectatorFrame> const spectator_frame =
            stepSpectatorCamera(m_s.cameras, m_frame_in, step_context);
        if (m_s.cameras.moved_to_free_fly && m_session.replay_mode && m_session.camera_track) {
            m_s.camera_track.released = true;
        }
        if (m_in.knowledge_for != nullptr) {
            m_frame_in.knowledge = (*m_in.knowledge_for)(knowledgePovAgent(
                m_s.cameras, m_s.camera_track, m_session, m_view.replay_playback, sub_tick_frac));
        }
        if (m_in.round_knowledge_for != nullptr) {
            m_frame_in.round_knowledge = (*m_in.round_knowledge_for)(m_frame_in.knowledge);
        }

        MatchViewState const& match = m_view.match;
        render::SpeedUnit const event_speed_unit =
            render::speedUnitFromToken(m_config.speed_unit).value_or(render::SpeedUnit::k_kmh);
        ui::TutorialView const tutorial_view = m_view.tutorial.value_or(ui::TutorialView{});

        AssemblyContext context{.map = *m_in.map.map,
                                .overview_levels = *m_in.map.overview_levels,
                                .overview_structures = *m_in.map.overview_structures,
                                .flag_stands = *m_in.map.flag_stands};
        context.announcements = ui::announcementsFrom(
            match.events, roster, bots, m_s.assembly.bot_suit_memory, match.local_team,
            m_in.epoch_now_ns, m_s.palette, *m_view.stats, m_in.map.map->zones);
        std::vector<PlayerState> agents = bots;
        if (local_view.has_body) agents.push_back(snapshot);
        foldVoiceTimers(&m_s.voice_timers, *m_view.chat, [&](std::uint64_t speaker) {
            return voiceSpeakerTeam(*m_view.stats, agents, speaker);
        });
        context.event_log =
            ui::eventLogFrom(match.events, roster, bots, m_s.assembly.bot_suit_memory,
                             *m_view.stats, match.local_agent_id, match.local_team,
                             event_speed_unit, m_in.epoch_now_ns, m_s.palette, m_in.map.map->zones);
        context.slice = m_s.active_slice;
        context.fov_target_deg = m_out.controls.fov_target_deg;
        context.tick_wall_ns = tick_wall_ns;
        context.sub_tick_frac = sub_tick_frac;
        context.spectator_frame = spectator_frame;
        context.top_view_pose = top_view_pose;
        context.death_cam_pose = deathCamPoseOfFrame(sub_tick_frac);
        if (context.death_cam_pose.has_value() && !m_s.death.killcam_on) {
            Vec3d const& at = context.death_cam_pose->position_mm;
            m_out.listener = ListenerPose{.position = SoundVec3{at.x, at.y, at.z},
                                          .facing_yaw = context.death_cam_pose->yaw_rad};
        }
        context.levels = m_out.controls.levels;
        context.weapon_keys = m_in.weapon_key_labels;
        context.key_labels = m_in.key_labels;
        context.chat_input_open = m_s.routing.chat_input_open;
        context.large_scoreboard_open = m_s.large_scoreboard.open;
        context.tab_spent = m_s.large_scoreboard.tab_spent;
        context.relative_mouse = m_relative_mouse;
        context.body_takes_fire = m_out.controls.input_live && liveBody(local_view);
        if (m_session.replay_mode && m_session.camera_track && m_out.requests.playback) {
            PlaybackCommandKind const kind = m_out.requests.playback->kind;
            if (kind == PlaybackCommandKind::k_faster || kind == PlaybackCommandKind::k_slower ||
                kind == PlaybackCommandKind::k_reset || kind == PlaybackCommandKind::k_set_speed) {
                m_s.camera_track.released = true;
            }
        }
        std::optional<std::int64_t> track_ns;
        if (m_session.replay_mode && m_session.camera_track && !m_s.camera_track.released &&
            m_view.replay_playback.active) {
            track_ns = displayedRecordingNs(m_view.replay_playback, sub_tick_frac);
            context.track_scoreboard = trackScoreboardShown(*m_session.camera_track, *track_ns);
        }
        context.modal_open = m_panels.settings_open || m_panels.loadout_screen_open || m_connecting;
        context.tutorial = m_session.tutorial_active ? &tutorial_view : nullptr;
        context.mouse_x = m_in.mouse_x;
        context.mouse_y = m_in.mouse_y;
        context.reservation_distance_mm =
            sessionReservationDistanceMm(m_s.funnel, m_session, m_config);
        context.ego_lock_face = m_in.ego_lock_face;
        m_out.frame = assembleFrame(m_s.assembly, m_frame_in, context, m_s.screen, m_s.cameras,
                                    m_s.death, m_s.funnel, m_s.reload);
        if (track_ns && !m_s.camera_track.released) {
            std::optional<CameraTrackShot> const shot =
                cameraTrackShot(*m_session.camera_track, *track_ns, *m_view.others,
                                *m_view.projectiles, m_view.local.world_tick, sub_tick_frac,
                                m_out.controls.fov_target_deg, m_in.map.map);
            if (shot) {
                m_out.frame.scene.camera_override = shot->pose;
                m_out.frame.scene.fly_active = true;
                m_out.frame.scene.follow_first_person = false;
                m_out.frame.scene.look_heading_yaw = shot->pose.yaw_rad;
                m_out.frame.scene.look_view_pitch = shot->pose.pitch_rad;
                m_out.frame.scene.fov_target_deg = shot->fov_deg;
                m_out.frame.scene.fov_transition_ms = 0.0;
            }
            if (std::size_t const closes = trackSummaryCloses(*m_session.camera_track, *track_ns);
                closes > m_s.camera_track.closed_summary_keys) {
                m_s.camera_track.closed_summary_keys = closes;
                closeMatchSummary(m_s.match_summary);
                m_panels.match_summary_focused = m_s.match_summary.focused;
            }
            std::optional<int> const track_percent =
                trackSpeedPercent(*m_session.camera_track, *track_ns);
            if (track_percent && *track_percent == m_view.replay_playback.percent) {
                m_s.camera_track.last_speed_sent.reset();
            } else if (track_percent && !m_view.replay_playback.paused &&
                       !m_out.requests.playback &&
                       m_s.camera_track.last_speed_sent != track_percent) {
                issue(m_s.request_ids, m_out.requests,
                      PlaybackCommand{0, PlaybackCommandKind::k_set_speed, 0, *track_percent});
                m_s.camera_track.last_speed_sent = track_percent;
            }
        }

        DeathState const& death = m_s.death;
        if (m_playing && !m_panels.settings_open && !m_panels.loadout_screen_open &&
            !m_s.routing.chat_input_open &&
            (death.killcam_on || death.death_cam.has_value() || heldForRelease(local_view) ||
             death.death_answer_pending)) {
            m_out.frame.death_prompt = DeathPromptView{
                app::bindingKeyLabel(m_config.bind_respawn),
                app::bindingKeyLabel(m_config.bind_map),
                app::deathPromptTimerText(local_view.spawn_hold_left,
                                          local_view.spawn_release_ready),
                app::deathPromptVisible(m_view.killcam.interacted && death.killcam_on, m_in.now_ns),
                m_spawn_button_rect.x,
                m_spawn_button_rect.y,
                m_spawn_button_rect.width,
                m_spawn_button_rect.height};
        }

        FrameLabels& labels = m_out.labels;
        ReplayLabelView const replay_label =
            replayLabelFor(m_s.assembly, m_view.replay_status, m_in.now_ns);
        if (!replay_label.text.empty()) {
            labels.replay_label = replay_label.text;
            labels.replay_label_saved = replay_label.saved;
        }
        if (m_s.funnel.loadout_notice.has_value()) {
            double const age_s = std::max(
                0.0,
                static_cast<double>(m_in.now_ns - m_s.funnel.loadout_notice->shown_at_ns) / 1e9);
            float const alpha = app::loadoutNoticeAlpha(age_s);
            if (alpha > 0.0F) {
                labels.loadout_notice = LoadoutNoticeView{m_s.funnel.loadout_notice->text, alpha,
                                                          m_s.funnel.loadout_notice->reason,
                                                          m_s.funnel.loadout_notice->refused};
            } else {
                m_s.funnel.loadout_notice.reset();
            }
        }
        if (death.killcam_on) {
            labels.killcam_label = app::killCamLabel(
                displayName(m_s.assembly, roster, bots, m_view.killcam.viewer_id));
        }
        bool const on_spawn_screen = m_s.screen.app_mode == AppMode::k_birds_eye_select_spawn;
        if (m_spawn_button_shown && !m_connecting && on_spawn_screen) {
            labels.spawn_button = SpawnButtonView{
                app::spawnButtonText(local_view.spawn_hold_left, local_view.spawn_release_ready),
                local_view.spawn_release_ready,
                paletteTeam(m_s.palette, local_view.server_team).effect,
                app::spawnButtonKeyHint(app::bindingKeyLabel(m_config.bind_respawn)),
                m_spawn_button_rect};
        }
        std::int64_t const hold_ns = toNanos(snapshot.live.vitals.spawn_hold_remaining_ns);
        if (local_view.has_body && hold_ns > 0 && !m_spawn_button_shown) {
            labels.spawn_countdown_s = static_cast<double>(hold_ns) / 1e9;
        }
        labels.spawning_in_flight = death.awaiting_respawn && !local_view.has_body;
        labels.spawn_exit_nagging =
            m_s.funnel.spawn_exit_refused_at_ns.has_value() &&
            m_in.now_ns - *m_s.funnel.spawn_exit_refused_at_ns < ui::k_spawn_exit_nag_ns;
        if (m_s.routing.voice_menu.has_value()) {
            labels.voice_menu = ui::voiceMenuView(*m_s.routing.voice_menu, voiceAvailability(),
                                                  voiceGridKeyNames());
        } else {
            GameConfig::Binding const& menu_key = m_config.bind_voice_menu;
            bool const menu_reachable = voiceMenuAllowed(
                m_s.routing, m_frame_in,
                routeContext(QuitEvent{},
                             releaseBindings(*m_in.bindings, *m_in.input_bindings, m_s.cameras)));
            labels.poll_panel = ui::pollPanelView(
                m_view.poll.state,
                std::max<std::int64_t>(0, m_in.now_ns - m_view.poll.received_at_ns), menu_reachable,
                menu_key.primary.empty() ? menu_key.secondary : menu_key.primary,
                voiceGridKeyNames()[*ui::voiceGridIndex('W')]);
        }
        SummaryDrawGates summary_gates;
        summary_gates.tab_held = m_s.large_scoreboard.open || (keyHeld(m_in.held_keys, k_key_tab) &&
                                                               !m_s.large_scoreboard.tab_spent);
        summary_gates.settings_open = m_panels.settings_open;
        summary_gates.loadout_screen_open = m_panels.loadout_screen_open;
        summary_gates.chat_open = m_s.routing.chat_input_open;
        summary_gates.app_mode = m_s.screen.app_mode;
        summary_gates.after_death_view = death.killcam_on || death.death_cam_posed;
        summary_gates.highlight_active = m_view.highlight.active;
        if (matchSummaryDrawn(m_s.match_summary, summary_gates)) {
            labels.match_summary = m_s.match_summary.shown;
        }
        labels.match_summary_focused = m_s.match_summary.focused;
        labels.highlights_allowed = !m_session.replay_mode && match.phase != MatchPhase::k_live;
        labels.rewind_first_tick = m_view.rewind_first_tick;
        labels.highlight_hint = m_view.highlight.active;
        labels.large_scoreboard = m_s.large_scoreboard.open;
        labels.chat_own_team = cameras.spectating && !death.killcam_on && !death.death_cam_posed
                                   ? k_spectator_team
                                   : snapshot.spawn.team_id;
    }

    ShellState& m_s;
    FrameInputs const& m_in;
    FrameInputs m_frame_in{m_in};
    SessionView const& m_view;
    ShellSession const& m_session;
    GameConfig const& m_config;
    ShellOutputs m_out;
    PanelFlags m_panels;
    app::TimeScale m_time_scale;
    bool m_spawn_button_shown = false;
    bool m_body_waiting = false;
    bool m_summary_arrived = false;
    app::ScreenRect m_spawn_button_rect;
    bool m_loadout_rows_seeded = false;
    WheelNotches m_wheel;
    bool m_wheel_fov_step_in = false;
    bool m_wheel_fov_step_out = false;
    bool m_spectator_click = false;
    CameraPose m_top_view_pose{};
    std::optional<Ray3d> m_spectator_click_ray;
    std::optional<std::pair<float, float>> m_hud_press;
    bool m_spectator_look_held = false;
    std::vector<KeyCode> m_voice_masked_keys;
    bool m_relative_mouse = false;
    MouseDelta m_mouse_left;
    double m_look_radians_per_pixel = 0.0;
    bool m_playing = false;
    bool m_connecting = false;
};

}  // namespace

ShellState makeShellState(ShellSession const& session, GameConfig const& config) {
    ShellState state;
    state.reload = makeHotReloadState(config, session.config_dir, 0);
    state.screen.app_mode = session.tutorial_active || session.replay_mode ? AppMode::k_playing
                            : session.net_mode == ShellNetMode::k_joined_client
                                ? AppMode::k_connecting
                                : AppMode::k_birds_eye_select_spawn;
    state.funnel = makeFunnelState(session, config);
    state.cameras = makeCameraState(session, config, session.ego_start_mm);
    state.controls = makeControlsState(config);
    state.assembly = makeAssemblyState(0);
    state.palette =
        buildColorPalette(colorSettingsFromConfig(config), colorViewerOf(session, std::nullopt, 0));
    return state;
}

ShellOutputs stepShell(ShellState& state, FrameInputs const& in) { return Frame(state, in).run(); }

std::optional<std::uint64_t> knowledgePovAgent(CameraState const& cameras,
                                               CameraTrackState const& track_state,
                                               ShellSession const& session,
                                               PlaybackView const& playback, double sub_tick_frac) {
    if (session.replay_mode && session.camera_track && !track_state.released && playback.active) {
        return trackPovAgent(*session.camera_track, displayedRecordingNs(playback, sub_tick_frac));
    }
    return firstPersonFollowTarget(cameras);
}

}  // namespace unbound::shell
