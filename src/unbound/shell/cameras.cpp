/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/cameras.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <type_traits>
#include <variant>

#include "src/unbound/shell/local_side.hpp"
#include "src/unbound/shell/mouselook_pitch.hpp"
#include "src/unbound/shell/view_cycle.hpp"
#include "src/unbound/shell/view_policy.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::shell {

namespace {

/// \brief The view mode of mouselook view `index`: k_first for 0, k_third for a port.
ViewMode mouselookViewMode(int index) { return index == 0 ? ViewMode::k_first : ViewMode::k_third; }

/// \brief Issues `constraint` when the session owns the clamp (local play or a listen host); a
///   pure client never publishes one.
void publishConstraint(MovementConstraint const& constraint, ShellSession const& session,
                       RequestState& ids, ShellRequests& requests) {
    if (session.net_mode != ShellNetMode::k_local &&
        session.net_mode != ShellNetMode::k_listen_host)
        return;
    issue(ids, requests, ConstraintRequest{0, constraint});
}

/// \brief Third <-> first: the same constraint and look state, so only the camera changes; the
///   pitch is re-clamped for the new view (third person allows less than first).
void switchMouselook(CameraState& state, int target) {
    state.view_mode = mouselookViewMode(target);
    state.mouselook_view = target;
    state.last_mouselook_view = target;
    state.look_view_pitch = app::clampMouselookPitch(state.look_view_pitch, state.view_mode);
}

/// \brief Whether a mouselook entry is refused (logging why): a clamped session locks the
///   heading, and a build without a 3D backend cannot draw the view.
bool mouselookBlocked(CameraState const& state, CameraContext const& context,
                      ShellSession const& session) {
    if (!sessionFreeHeading(state, session)) {
        std::printf(
            "[view] this session is clamped -- movement heading is locked, mouselook toggle "
            "ignored\n");
        return true;
    }
    if (!context.supports_mouselook && !context.can_hot_swap) {
        std::printf("[view] this build has no 3D backend -- mouselook toggle ignored\n");
        return true;
    }
    return false;
}

/// \brief The yaw of `slice`'s direction.
double sliceYaw(Slice const& slice) { return std::atan2(slice.direction.y, slice.direction.x); }

/// \brief Applies the view asked for by a step's view keys.
CameraEffects applyRequestedView(CameraState& state, int requested_view,
                                 CameraContext const& context, ShellSession const& session,
                                 RequestState& ids, ShellRequests& requests) {
    if (spectatorCamerasOn(state) && context.supports_mouselook) {
        if (state.spectate.following) {
            if (requested_view == 0) {
                state.spectator_camera.setFollowView(ui::FollowView::k_first);
            } else {
                state.spectate_port = requested_view;
                if (state.spectator_camera.followView() == ui::FollowView::k_first) {
                    state.spectator_camera.setFollowView(ui::FollowView::k_third);
                }
            }
        }
        return {};
    }
    if (state.view_mode == ViewMode::k_side) {
        if (mouselookBlocked(state, context, session)) return {};
        if (!context.supports_mouselook) state.pending_backend_swap = true;
        return enterMouselook(state, requested_view, context, session, ids, requests);
    }
    switchMouselook(state, requested_view);
    return {};
}

/// \brief Performs one Wheel command into `out`.
void applyWheel(CameraState& state, FrameInputs const& in, float wheel_y,
                CameraContext const& context, CameraCommandOutput& out) {
    std::uint8_t wheel_bit = 0;
    if (wheel_y > 0.0F) {
        out.wheel_notches.up = true;
        wheel_bit = k_wheel_up_bit;
    } else if (wheel_y < 0.0F) {
        out.wheel_notches.down = true;
        wheel_bit = k_wheel_down_bit;
    }
    bool const camera_takes_wheel = context.supports_mouselook && spectatorCamerasOn(state);
    if (camera_takes_wheel) {
        (wheel_y > 0.0F ? out.wheel_notches.up : out.wheel_notches.down) = false;
        (wheel_y > 0.0F ? out.wheel_notches_taken.up : out.wheel_notches_taken.down) = true;
    }
    if (camera_takes_wheel) {
        bool const following_third = state.spectate.following &&
                                     state.spectator_camera.followView() != ui::FollowView::k_first;
        if (state.spectator_camera.mode() == ui::SpectatorMode::k_free_fly) {
            state.spectator_wheel_notches += wheel_y;
        } else if (following_third) {
            out.renderer_wheel = RendererWheel{wheel_y, ViewMode::k_third};
        }
    } else if (wheel_bit == 0) {
        out.renderer_wheel = RendererWheel{wheel_y, activeViewMode(state)};
    } else if (!wheelDirectionBound(*in.input_bindings, wheel_bit)) {
        if (activeViewMode(state) == ViewMode::k_first && context.supports_mouselook) {
            (wheel_y > 0.0F ? out.wheel_fov_step_in : out.wheel_fov_step_out) = true;
        } else {
            out.renderer_wheel = RendererWheel{wheel_y, activeViewMode(state)};
        }
    }
}

/// \brief Whether a modal panel or the chat field owns the camera keys.
bool cameraInputLive(PanelFlags const& panels, bool chat_input_open) {
    return !panels.settings_open && !panels.loadout_screen_open && !chat_input_open;
}

/// \brief The capped frame time since `last_ns` (0 on the first call), and `last_ns` moved on.
double cameraDt(std::int64_t& last_ns, std::int64_t now_ns) {
    double const dt_s =
        last_ns >= 0 ? std::min(k_max_camera_dt_s, static_cast<double>(now_ns - last_ns) / 1e9)
                     : 0.0;
    last_ns = now_ns;
    return dt_s;
}

/// \brief True while the spectator camera is on an agent: following one, flying to one, or
///   awaiting one.
bool cameraOnAgent(CameraState const& state) {
    return state.spectate.following || state.spectator_camera.flyingToAgent() ||
           state.spectator_camera.awaiting();
}

/// \brief Applies the queued spectator keys and the click pick.
void applySpectatorCommands(CameraState& state, std::vector<PlayerState> const& bots, bool teamless,
                            std::optional<Ray3d> const& click_ray) {
    ui::SpectatorCamera& camera = state.spectator_camera;
    bool const on_agent = cameraOnAgent(state);
    ui::FollowView const team_view = on_agent ? camera.followView() : ui::FollowView::k_first;
    auto const go_to = [&](std::optional<std::uint64_t> agent_id, bool fly) {
        if (!agent_id.has_value()) return;
        if (fly) {
            camera.flyToAgent(*agent_id, team_view);
        } else {
            camera.followInstant(*agent_id, team_view);
        }
    };
    auto const step_team = [&](std::uint8_t team, int direction, bool fly) {
        go_to(ui::nextInTeam(bots, team, teamless, camera.target(), direction), fly);
    };
    for (SpectatorCommand const& command : state.pending_spectator_commands) {
        switch (command.kind) {
            case SpectatorCommandKind::k_next_team_1:
                step_team(1, +1, command.shift);
                break;
            case SpectatorCommandKind::k_next_team_2:
                step_team(2, +1, command.shift);
                break;
            case SpectatorCommandKind::k_prev_team_1:
                step_team(1, -1, command.shift);
                break;
            case SpectatorCommandKind::k_prev_team_2:
                step_team(2, -1, command.shift);
                break;
            case SpectatorCommandKind::k_top:
                if (command.shift) {
                    camera.flyToTop();
                } else {
                    camera.topView();
                }
                break;
            case SpectatorCommandKind::k_first_person:
                camera.setFollowView(ui::FollowView::k_first);
                break;
            case SpectatorCommandKind::k_third_person:
                camera.setFollowView(ui::FollowView::k_third);
                break;
            case SpectatorCommandKind::k_freelook:
                camera.setFollowView(ui::FollowView::k_freelook);
                break;
            case SpectatorCommandKind::k_toggle_free:
                if (on_agent) {
                    camera.freeFly();
                } else {
                    ui::SpectateState const last{true, state.last_followed_id};
                    std::optional<std::uint64_t> const back_to =
                        ui::followedAgent(bots, last) != nullptr
                            ? state.last_followed_id
                            : ui::nextSpectateTarget(bots, std::nullopt);
                    if (back_to.has_value()) camera.followInstant(*back_to, camera.followView());
                }
                break;
            case SpectatorCommandKind::k_next:
                camera.cycleNext(bots);
                break;
        }
    }
    bool const pick_mode =
        camera.mode() == ui::SpectatorMode::k_top || camera.mode() == ui::SpectatorMode::k_free_fly;
    if (click_ray.has_value() && pick_mode) {
        std::optional<std::uint64_t> const picked =
            ui::pickAgentAlongRay(*click_ray, bots, ui::k_pick_radius_mm);
        if (picked.has_value()) camera.flyToAgent(*picked, ui::FollowView::k_first);
    }
}

}  // namespace

bool spectatorCamerasOn(CameraState const& state) {
    return app::spectatorCamerasActive(state.spectating, state.debug_spectate);
}

std::optional<app::BodyInputRoute> debugSpectateRoute(CameraState const& state) {
    if (!state.debug_spectate) return std::nullopt;
    return app::debugSpectateBodyRoute(state.spectator_camera.mode(),
                                       state.spectator_camera.followView());
}

std::vector<PlayerState> spectatorTargets(CameraState const& state, SessionView const& view) {
    std::vector<PlayerState> targets;
    refillSpectatorTargets(state, view, &targets);
    return targets;
}

void refillSpectatorTargets(CameraState const& state, SessionView const& view,
                            std::vector<PlayerState>* targets) {
    targets->assign(view.others->begin(), view.others->end());
    std::optional<KnowledgeSide> const side =
        localSide(view, view.local.agent_id.value_or(k_ego_agent_id));
    if (!state.debug_spectate && side.has_value()) {
        std::erase_if(*targets, [&](PlayerState const& agent) {
            bool const carrier = side->team_id == 0 &&
                                 flagIndexHeldBy(*view.flags, agent.spawn.agent_id).has_value();
            return isKnowledgeSubject(*side, agent) && !carrier;
        });
    }
    if (state.debug_spectate && view.local.has_body) targets->push_back(view.local.state);
}

ui::CameraTuning cameraTuningFrom(GameConfig const& config) {
    return ui::CameraTuning{config.spectator_fly_speed_mps, config.spectator_fly_boost,
                            config.spectator_flyto_max_speed_mps, config.spectator_flyto_accel_mps2,
                            config.spectator_flyto_turn_dps};
}

std::array<bool, 3> thirdPortsEnabled(GameConfig const& config) {
    return {config.third_1_enabled, config.third_2_enabled, config.third_3_enabled};
}

ThirdPersonRig thirdPortRig(GameConfig const& config, int port) {
    double const distance_m = port == 1   ? config.third_1_distance_m
                              : port == 2 ? config.third_2_distance_m
                                          : config.third_3_distance_m;
    double const height_m = port == 1   ? config.third_1_height_m
                            : port == 2 ? config.third_2_height_m
                                        : config.third_3_height_m;
    double const side_m = port == 1   ? config.third_1_side_m
                          : port == 2 ? config.third_2_side_m
                                      : config.third_3_side_m;
    return ThirdPersonRig{distance_m * 1000.0, height_m * 1000.0, side_m * 1000.0};
}

CameraState makeCameraState(ShellSession const& session, GameConfig const& config,
                            Vec3d const& ego_start_mm) {
    CameraState state;
    int const launch_port = app::launchThirdPort(thirdPortsEnabled(config));
    state.last_mouselook_view = config.view_mode == "first" ? 0 : launch_port;
    state.launch_view_pending = config.view_mode == "first" || config.view_mode == "third";
    state.spectate_port = launch_port;
    state.spectator_camera = ui::SpectatorCamera{session.free_camera_start_pose};
    state.last_ego_pos_mm = ego_start_mm;
    state.last_live_ego_pos_mm = ego_start_mm;
    return state;
}

bool sessionFreeHeading(CameraState const& state, ShellSession const& session) {
    if (session.net_mode == ShellNetMode::k_local) return true;
    if (session.net_mode == ShellNetMode::k_listen_host) return session.host_session_unclamped;
    return state.client_session_unclamped;
}

ViewMode activeViewMode(CameraState const& state) {
    if (!state.spectate.following) return state.view_mode;
    return state.spectator_camera.followView() == ui::FollowView::k_first ? ViewMode::k_first
                                                                          : ViewMode::k_third;
}

CameraEffects enterMouselook(CameraState& state, int target, CameraContext const& context,
                             ShellSession const& session, RequestState& ids,
                             ShellRequests& requests) {
    state.view_mode = mouselookViewMode(target);
    state.mouselook_view = target;
    state.last_mouselook_view = target;
    state.look_heading_yaw = sliceYaw(context.active_slice);
    state.look_view_pitch = 0.0;
    publishConstraint(freeHeading(), session, ids, requests);
    return {};
}

CameraEffects leaveMouselook(CameraState& state, CameraContext const& context,
                             ShellSession const& session, RequestState& ids,
                             ShellRequests& requests) {
    state.view_mode = ViewMode::k_side;
    CameraEffects effects;
    Slice slice = context.active_slice;
    if (context.app_mode == AppMode::k_playing && !context.awaiting_respawn) {
        slice = Slice{state.last_ego_pos_mm, Vec3d{std::cos(state.look_heading_yaw),
                                                   std::sin(state.look_heading_yaw), 0.0}};
        effects.slice = slice;
    }
    publishConstraint(clampedTo(slice), session, ids, requests);
    return effects;
}

void reseedLook(CameraState& state, Vec3d const& direction) {
    if (state.view_mode == ViewMode::k_side) return;
    state.look_heading_yaw = std::atan2(direction.y, direction.x);
    state.look_view_pitch = 0.0;
}

void followTutorialRespawn(CameraState& state, ui::TutorialView const& view) {
    if (view.respawn_generation == state.tutorial_respawns_seen) return;
    state.tutorial_respawns_seen = view.respawn_generation;
    if (!view.respawn_yaw_rad.has_value()) return;
    reseedLook(state, Vec3d{std::cos(*view.respawn_yaw_rad), std::sin(*view.respawn_yaw_rad), 0.0});
}

CameraEffects applyBackendSwap(CameraState& state, BackendSwap const& swap, bool slice_view_allowed,
                               CameraContext const& context, ShellSession const& session,
                               RequestState& ids, ShellRequests& requests) {
    if (swap.succeeded) {
        if (swap.to_3d) return {};
        state.debug_spectate = false;
        state.spectate = ui::SpectateState{};
        state.spectator_camera.freeFly();
        return leaveMouselook(state, context, session, ids, requests);
    }
    if (swap.to_3d && !state.mouselook_swap_failed && !slice_view_allowed) {
        std::printf("[view] no 3D backend -- this session's no-slice policy can't be honoured\n");
    }
    if (swap.to_3d) state.mouselook_swap_failed = true;
    state.debug_spectate = false;
    return leaveMouselook(state, context, session, ids, requests);
}

CameraEffects beginCameraFrame(CameraState& state, SessionView const& view,
                               ShellSession const& session, CameraContext const& context,
                               RequestState& ids, ShellRequests& requests) {
    state.client_session_unclamped = view.session.unclamped;
    if (state.view_mode != ViewMode::k_side) {
        state.launch_view_pending = false;
    } else if (state.launch_view_pending && !state.spectating && !state.pending_backend_swap &&
               sessionFreeHeading(state, session)) {
        state.launch_view_pending = false;
        if (context.supports_mouselook) {
            return enterMouselook(state, state.last_mouselook_view, context, session, ids,
                                  requests);
        }
        std::printf(
            "[view] view_mode = first/third needs render_mode = 3d -- staying in side view\n");
    }
    app::ViewPolicyInputs const policy{session.net_mode != ShellNetMode::k_local,
                                       !sessionFreeHeading(state, session),
                                       view.session.slice_view_allowed};
    bool const forced = app::forcesMouselook(policy);
    if (!forced) state.mouselook_swap_failed = false;
    if (!forced || state.view_mode != ViewMode::k_side || state.spectating ||
        state.pending_backend_swap) {
        return {};
    }
    if (context.supports_mouselook) {
        return enterMouselook(state, state.last_mouselook_view, context, session, ids, requests);
    }
    if (context.can_hot_swap && !state.mouselook_swap_failed) {
        state.pending_backend_swap = true;
        return enterMouselook(state, state.last_mouselook_view, context, session, ids, requests);
    }
    return {};
}

CameraCommandOutput applyCameraCommands(CameraState& state, FrameInputs const& in,
                                        std::span<ShellCommand const> commands,
                                        CameraContext const& context, RequestState& ids,
                                        ShellRequests& requests) {
    CameraCommandOutput out;
    std::optional<int> requested_view;
    std::array<bool, 3> const enabled = thirdPortsEnabled(*in.config);
    for (ShellCommand const& command : commands) {
        std::visit(
            [&](auto const& c) {
                using T = std::decay_t<decltype(c)>;
                if constexpr (std::is_same_v<T, ToggleDebugSpectate>) {
                    state.debug_spectate = !state.debug_spectate;
                    state.spectate = ui::SpectateState{};
                    if (state.debug_spectate && in.view != nullptr && in.view->local.has_body) {
                        state.spectator_camera.followInstant(in.view->local.state.spawn.agent_id,
                                                             ui::FollowView::k_third);
                    } else {
                        state.spectator_camera.freeFly();
                    }
                } else if constexpr (std::is_same_v<T, ToggleDebugOverlay>) {
                    state.debug_overlay_visible = !state.debug_overlay_visible;
                } else if constexpr (std::is_same_v<T, SpectatorKey>) {
                    state.pending_spectator_commands.push_back(c.command);
                } else if constexpr (std::is_same_v<T, ToggleView>) {
                    state.launch_view_pending = false;
                    if (spectatorCamerasOn(state) && !state.debug_spectate &&
                        state.spectator_camera.mode() == ui::SpectatorMode::k_free_fly) {
                        state.pending_spectator_commands.push_back(
                            SpectatorCommand{SpectatorCommandKind::k_toggle_free, false});
                        return;
                    }
                    int const current_view =
                        state.spectate.following
                            ? (state.spectator_camera.followView() == ui::FollowView::k_first
                                   ? 0
                                   : state.spectate_port)
                            : state.mouselook_view;
                    if (state.spectate.following || state.view_mode != ViewMode::k_side) {
                        int const next_view = app::nextMouselookView(current_view, enabled);
                        if (next_view != current_view) requested_view = next_view;
                    } else {
                        requested_view = state.last_mouselook_view;
                    }
                } else if constexpr (std::is_same_v<T, SelectView>) {
                    state.launch_view_pending = false;
                    requested_view = c.view;
                } else if constexpr (std::is_same_v<T, SideView>) {
                    state.launch_view_pending = false;
                    if (state.view_mode == ViewMode::k_side) {
                        if (context.can_hot_swap) state.pending_backend_swap = true;
                    } else {
                        out.effects = leaveMouselook(state, context, *in.session, ids, requests);
                    }
                } else if constexpr (std::is_same_v<T, Wheel>) {
                    applyWheel(state, in, c.notches, context, out);
                }
            },
            command);
    }
    if (requested_view.has_value()) {
        CameraEffects const effects =
            applyRequestedView(state, *requested_view, context, *in.session, ids, requests);
        if (effects.slice.has_value()) out.effects = effects;
    }
    return out;
}

MouseDelta updateCameraLook(CameraState& state, LookContext const& context) {
    MouseDelta delta{context.mouse_dx, context.mouse_dy};
    std::optional<app::BodyInputRoute> const route = debugSpectateRoute(state);
    bool const body_turns = !route.has_value() || *route == app::BodyInputRoute::k_full;
    if (context.supports_mouselook && state.view_mode != ViewMode::k_side && !state.spectating &&
        body_turns && !context.panels.settings_open && !context.panels.loadout_screen_open &&
        !context.panels.large_scoreboard_open && !context.chat_input_open &&
        context.app_mode == AppMode::k_playing) {
        state.look_heading_yaw -= delta.dx * context.radians_per_pixel;
        state.look_view_pitch -= delta.dy * context.radians_per_pixel;
        state.look_view_pitch =
            app::clampMouselookPitch(state.look_view_pitch, activeViewMode(state));
        delta = MouseDelta{};
    }
    return delta;
}

void followFromHud(CameraState& state, std::uint64_t agent_id) {
    state.spectator_camera.flyToAgent(agent_id, cameraOnAgent(state)
                                                    ? state.spectator_camera.followView()
                                                    : ui::FollowView::k_first);
}

WatchOutput updateWatching(CameraState& state, FrameInputs const& in, CameraRequest const& request,
                           WatchContext const& context) {
    WatchOutput out;
    SessionView const& view = *in.view;
    LocalPlayerView const& local = view.local;
    std::vector<PlayerState> const& bots = *view.others;
    if (request.kind == CameraRequest::Kind::k_enter_killcam) {
        state.camera_before_killcam = state.spectator_camera;
    }
    bool const watching = context.funnel_watching && !local.has_body;
    bool const server_watching = ui::usesSpectatorCameras(local.has_body, local.bodiless_kind) ||
                                 context.killcam_on || context.death_cam_active ||
                                 context.highlight_active;
    if (server_watching != state.spectating || watching != state.watching_cameras) {
        state.spectating = server_watching;
        state.watching_cameras = watching;
        state.spectate = ui::SpectateState{};
        state.spectator_camera.freeFly();
        state.debug_spectate = false;
        out.watch_started = watching;
    }
    if (request.kind == CameraRequest::Kind::k_enter_killcam) {
        state.spectator_camera.followInstant(request.killcam_viewer, ui::FollowView::k_first);
    }
    if (request.kind == CameraRequest::Kind::k_leave_killcam) {
        if (state.camera_before_killcam.has_value()) {
            state.spectator_camera = *state.camera_before_killcam;
        }
        state.camera_before_killcam.reset();
        state.spectate = ui::SpectateState{};
    }
    std::uint8_t const local_team = view.match.local_team;
    std::optional<std::uint64_t> team_front;
    if ((local_team == 1 || local_team == 2) && !view.match.shootout_lines[local_team].empty()) {
        team_front = view.match.shootout_lines[local_team].front();
    }
    bool const front_has_body =
        team_front.has_value() && std::any_of(bots.begin(), bots.end(), [&](PlayerState const& a) {
            return a.spawn.agent_id == *team_front;
        });
    std::optional<std::uint64_t> const fly_to = ui::stepWaitingFollow(
        state.waiting_follow,
        ui::WaitingFollowInputs{
            .waiting_turn =
                !local.has_body && local.bodiless_kind == ui::BodilessKind::k_waiting_turn,
            .camera_busy =
                context.killcam_on || context.death_cam_active || context.highlight_active,
            .phase = view.match.phase,
            .team_front = team_front,
            .front_has_body = front_has_body,
            .camera_target = state.spectator_camera.target(),
            .camera_awaiting = state.spectator_camera.awaiting(),
        });
    if (fly_to.has_value()) {
        state.spectator_camera.flyToAgent(*fly_to, ui::FollowView::k_third);
    }
    if (in.session->replay_mode && !state.replay_follow_started && state.spectating &&
        context.supports_mouselook && view.replay_playback.viewer.has_value()) {
        ui::SpectateState const on_viewer{true, view.replay_playback.viewer};
        if (ui::followedAgent(bots, on_viewer) != nullptr) {
            state.spectator_camera.followInstant(*view.replay_playback.viewer,
                                                 in.session->replay_follow_third
                                                     ? ui::FollowView::k_third
                                                     : ui::FollowView::k_first);
            state.replay_follow_started = true;
        }
    }
    if (spectatorCamerasOn(state) && context.supports_mouselook) {
        applySpectatorCommands(state, spectatorTargets(state, view), view.team_count == 0,
                               state.spectating ? context.click_ray : std::nullopt);
    }
    state.pending_spectator_commands.clear();
    return out;
}

ListenerPose updateListener(CameraState& state, FrameInputs const& in, CameraRequest const& request,
                            Slice const& active_slice, SoundVec3 const& ego_velocity,
                            std::optional<CameraPose> const& death_cam_camera) {
    if (request.kind == CameraRequest::Kind::k_start_death_zoom) {
        state.spectator_camera.freeFly();
        state.spectate = ui::SpectateState{};
    }
    LocalPlayerView const& local = in.view->local;
    double const facing_yaw =
        state.view_mode != ViewMode::k_side ? state.look_heading_yaw : sliceYaw(active_slice);
    if (local.has_body) {
        auto const& position = local.state.live.body.position;
        state.last_ego_pos_mm = Vec3d{static_cast<double>(toMillimeters(position.x)),
                                      static_cast<double>(toMillimeters(position.y)),
                                      static_cast<double>(toMillimeters(position.z))};
        state.last_body_yaw = facing_yaw;
        if (local.state.live.vitals.spawn_hold_remaining_ns <= 0 * ns) {
            state.last_live_ego_pos_mm = state.last_ego_pos_mm;
            state.last_live_body_yaw = facing_yaw;
        }
    }
    ListenerPose ego_pose{.position = SoundVec3{state.last_ego_pos_mm.x, state.last_ego_pos_mm.y,
                                                state.last_ego_pos_mm.z},
                          .facing_yaw = facing_yaw};
    if (local.has_body) {
        ego_pose.velocity = ego_velocity;
        ego_pose.agent_id = local.state.spawn.agent_id;
    }
    if (death_cam_camera.has_value()) {
        return ListenerPose{
            .position = SoundVec3{death_cam_camera->position_mm.x, death_cam_camera->position_mm.y,
                                  death_cam_camera->position_mm.z},
            .facing_yaw = death_cam_camera->yaw_rad};
    }
    CameraPose const free_pose = state.spectator_camera.pose();
    ListenerPose const fly_listener{
        .position =
            SoundVec3{free_pose.position_mm.x, free_pose.position_mm.y, free_pose.position_mm.z},
        .facing_yaw = free_pose.yaw_rad};
    return ui::listenerPose(*in.view->others, state.spectate, state.spectating,
                            state.spectator_look_yaw, fly_listener, ego_pose);
}

std::optional<ui::SpectatorFrame> stepSpectatorCamera(CameraState& state, FrameInputs const& in,
                                                      SpectatorStepContext const& context) {
    std::optional<ui::SpectatorFrame> frame;
    state.moved_to_free_fly = false;
    double const camera_dt_s = cameraDt(state.last_spectator_ns, in.now_ns);
    if (spectatorCamerasOn(state) && context.supports_mouselook) {
        std::vector<PlayerState> const targets = spectatorTargets(state, *in.view);
        bool const live = cameraInputLive(context.panels, context.chat_input_open);
        ui::FlyInput camera_input = live ? context.fly_keys : ui::FlyInput{};
        ui::SpectatorMode const mode = state.spectator_camera.mode();
        bool const moving =
            camera_input.forward != 0 || camera_input.right != 0 || camera_input.up != 0;
        if (context.move_leaves_follow && moving &&
            (mode == ui::SpectatorMode::k_follow || mode == ui::SpectatorMode::k_flying_to ||
             mode == ui::SpectatorMode::k_top)) {
            state.spectator_camera.freeFly();
            state.moved_to_free_fly = true;
        }
        if (live && context.look_held && context.relative_mouse) {
            camera_input.look_yaw_rad = -context.mouse.dx * context.radians_per_pixel;
            camera_input.look_pitch_rad = -context.mouse.dy * context.radians_per_pixel;
        }
        camera_input.wheel_notches = state.spectator_wheel_notches;
        frame = state.spectator_camera.step(targets, context.destination, context.top_view_pose,
                                            camera_input, cameraTuningFrom(*in.config), camera_dt_s,
                                            context.map);
        state.spectate = ui::SpectateState{frame->follow_id.has_value(), frame->follow_id};
        if (state.spectate.following) state.last_followed_id = state.spectate.target_id;
        state.spectator_look_yaw = frame->look_yaw_rad;
    } else {
        state.spectate = ui::SpectateState{};
    }
    state.spectator_wheel_notches = 0.0;
    std::optional<std::uint64_t> const follow_target =
        spectatorCamerasOn(state) && state.spectate.following ? state.spectate.target_id
                                                              : std::nullopt;
    state.follow_announcement = ui::nextFollowAnnouncement(
        state.follow_announcement, state.last_follow_target, follow_target, in.now_ns);
    state.last_follow_target = follow_target;
    return frame;
}

std::optional<std::uint64_t> firstPersonFollowTarget(CameraState const& state) {
    if (state.spectator_camera.mode() != ui::SpectatorMode::k_follow) return std::nullopt;
    if (state.spectator_camera.followView() != ui::FollowView::k_first) return std::nullopt;
    return state.spectator_camera.target();
}

}  // namespace unbound::shell
