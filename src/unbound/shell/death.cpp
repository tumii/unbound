/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/death.hpp"

#include <type_traits>
#include <variant>

#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "unbound/common/types.hpp"

namespace unbound::shell {
namespace {

/// \brief Leaves the kill-cam `death_ns`: tells the session thread to go live, records it as
///   dismissed and drops a waiting crater zoom.
void dismissKillcam(DeathState& state, std::int64_t death_ns, RequestState& ids,
                    ShellRequests& requests) {
    issue(ids, requests, KillCamRequest{0, KillCamRequestKind::k_skip});
    state.dismissed_killcam_death_ns = death_ns;
    state.pending_crater_zoom.reset();
}

/// \brief Returns to play: the grace ends, the funnel's picks end, app_mode becomes k_playing.
void enterPlay(DeathState& state, ScreenState& screen, FunnelState& funnel) {
    state.killcam_grace_until_ns.reset();
    screen.app_mode = AppMode::k_playing;
    leaveSpawnPicks(funnel);
}

/// \brief Whether the view's local player waits for its shootout turn: no body and
///   BodilessKind::k_waiting_turn.
bool waitingForTurn(LocalPlayerView const& local) {
    return !local.has_body && local.bodiless_kind == ui::BodilessKind::k_waiting_turn;
}

/// \brief Opens the spawn screen after a refusal: openSpawnScreen, and funnel.reopen_with_spot as
///   the map key sets it (ui::reopenWithSpot of the join funnel and a remembered spot).
void openRefusedSpawnScreen(DeathState& state, ScreenState& screen, FunnelState& funnel) {
    openSpawnScreen(state, screen, funnel);
    funnel.reopen_with_spot =
        ui::reopenWithSpot(funnel.join_funnel, funnel.remembered_spawn.has_value());
}

/// \brief Where a death lands once its kill-cam is gone (or when none runs): play while
///   `waiting_turn`, else the spawn screen or play as applyDeathCommand's "land" says.
void landAfterDeath(DeathState& state, ScreenState& screen, FunnelState& funnel,
                    bool waiting_turn) {
    if (!waiting_turn && state.respawn_refused) {
        openRefusedSpawnScreen(state, screen, funnel);
        return;
    }
    enterPlay(state, screen, funnel);
}

/// \brief Whether `local` has a live body: one with armor above 0 that is not spawn-held.
bool liveBody(LocalPlayerView const& local) {
    return local.has_body && local.state.live.vitals.armor > 0 && !spawnHeld(local);
}

/// \brief Starts the death zoom-out from `start` at `now_ns` and asks the cameras for it.
void startDeathZoom(DeathState& state, CameraRequest& camera, CameraPose const& start,
                    std::int64_t now_ns) {
    state.death_zoom = DeathZoom{start, now_ns, false};
    camera.kind = CameraRequest::Kind::k_start_death_zoom;
}

/// \brief Publishes the held re-spawn: map-edit mode ends and, with a remembered spot, a spawn is
///   published there asking for a hold until release when `hold_until_release`; returns whether
///   one was.
bool publishHeldRespawn(bool hold_until_release, ScreenState& screen, FunnelState& funnel,
                        FrameInputs const& in, FunnelContext const& context, RequestState& ids,
                        ShellRequests& requests) {
    funnel.map_edit_mode = false;
    if (!funnel.remembered_spawn.has_value()) return false;
    Slice const spot = *funnel.remembered_spawn;
    return publishRespawn(funnel, screen, in, context, hold_until_release, spot.origin,
                          spot.direction, ids, requests, AfterPick::k_close);
}

}  // namespace

bool spawnHeld(LocalPlayerView const& local) {
    return local.has_body && local.state.live.vitals.spawn_hold_remaining_ns > 0 * ns;
}

bool heldForRelease(LocalPlayerView const& local) {
    return local.has_body && local.state.spawn.hold_until_release &&
           local.state.live.vitals.spawn_hold_remaining_ns > 0 * ns;
}

void beginDeathFrame(DeathState& state, ScreenState& screen, SessionView const& view,
                     std::int64_t now_ns, NanosecondI64 respawn_hold, RequestState& ids,
                     ShellRequests& requests) {
    state.killcam_on =
        view.killcam.active && state.dismissed_killcam_death_ns != view.killcam.death_time_ns;
    if (screen.app_mode != AppMode::k_birds_eye_select_spawn) {
        screen.spawn_screen_by_map_key = false;
    }
    if (state.killcam_on && screen.spawn_screen_by_map_key &&
        !state.shown_killcam_death_ns.has_value()) {
        dismissKillcam(state, view.killcam.death_time_ns, ids, requests);
        state.killcam_on = false;
    }
    std::int64_t const skip_delay_ns = toNanos(app::killCamSkipDelay(respawn_hold));
    state.killcam_skip_allowed =
        skip_delay_ns <= 0 || (state.killcam_shown_at_ns.has_value() &&
                               now_ns - *state.killcam_shown_at_ns >= skip_delay_ns);
}

void noteRespawnPublished(DeathState& state) { state.awaiting_respawn = true; }

void forgetSpawnPicks(FunnelState& funnel, DeathState& death) {
    funnel.remembered_spawn.reset();
    funnel.published_spawn.reset();
    funnel.spawn_veil_at_ns.reset();
    funnel.have_live_pick = false;
    funnel.reopen_with_spot = false;
    funnel.map_edit_mode = false;
    funnel.spawn_pick_refused = SpawnPickRefusal::k_none;
    death.awaiting_respawn = false;
    death.spawn_release_latched = false;
    death.loadout_repick_pending = false;
    death.loadout_reservation_pending = false;
    death.had_real_spawn = false;
    death.after_death = false;
    death.death_answer_pending = false;
    death.respawn_refused = false;
    death.refused_before_death = false;
    death.killcam_grace_until_ns.reset();
    death.vanish_wait_until_ns.reset();
}

void openSpawnScreen(DeathState& state, ScreenState& screen, FunnelState& funnel) {
    state.killcam_grace_until_ns.reset();
    state.death_zoom.reset();
    state.pending_crater_zoom.reset();
    state.respawn_refused = false;
    screen.app_mode = AppMode::k_birds_eye_select_spawn;
    noteSpawnScreenOpened(funnel);
}

void releaseSpawn(DeathState& state, ScreenState& screen, FunnelState& funnel,
                  std::optional<std::int64_t> killcam_death_ns, RequestState& ids,
                  ShellRequests& requests) {
    issue(ids, requests, SpawnReleaseRequest{});
    state.spawn_release_latched = false;
    if (killcam_death_ns.has_value()) state.dismissed_killcam_death_ns = killcam_death_ns;
    state.death_zoom.reset();
    state.pending_crater_zoom.reset();
    enterPlay(state, screen, funnel);
}

void applyDeathCommand(DeathState& state, ScreenState& screen, FunnelState& funnel,
                       ShellCommand const& command, SessionView const& view, RequestState& ids,
                       ShellRequests& requests) {
    std::int64_t const death_ns = view.killcam.death_time_ns;
    std::optional<std::int64_t> const shown_killcam =
        state.killcam_on ? std::optional<std::int64_t>(death_ns) : std::nullopt;
    std::visit(
        [&](auto const& c) {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, KillCamSkip>) {
                if (state.killcam_on) {
                    dismissKillcam(state, death_ns, ids, requests);
                    state.killcam_on = false;
                } else {
                    state.death_zoom.reset();
                }
                landAfterDeath(state, screen, funnel, waitingForTurn(view.local));
            } else if constexpr (std::is_same_v<T, KillCamMapKey>) {
                if (state.killcam_on) dismissKillcam(state, death_ns, ids, requests);
                state.killcam_on = false;
                openSpawnScreen(state, screen, funnel);
                funnel.reopen_with_spot =
                    ui::reopenWithSpot(funnel.join_funnel, funnel.remembered_spawn.has_value());
                screen.spawn_screen_by_map_key = true;
            } else if constexpr (std::is_same_v<T, KillCamSkipAndRelease>) {
                if (view.local.spawn_release_ready) {
                    releaseSpawn(state, screen, funnel, shown_killcam, ids, requests);
                } else {
                    if (state.killcam_on) {
                        dismissKillcam(state, death_ns, ids, requests);
                        enterPlay(state, screen, funnel);
                    } else {
                        state.death_zoom.reset();
                        screen.app_mode = AppMode::k_playing;
                    }
                    state.spawn_release_latched = true;
                }
                state.killcam_on = false;
            } else if constexpr (std::is_same_v<T, KillCamSpawnNow>) {
                releaseSpawn(state, screen, funnel, shown_killcam, ids, requests);
                state.killcam_on = false;
            } else if constexpr (std::is_same_v<T, KillCamInteract>) {
                issue(ids, requests, KillCamRequest{0, KillCamRequestKind::k_interact});
            } else if constexpr (std::is_same_v<T, SpawnNow>) {
                releaseSpawn(state, screen, funnel, std::nullopt, ids, requests);
            } else if constexpr (std::is_same_v<T, LatchSpawnRelease>) {
                state.spawn_release_latched = true;
            }
        },
        command);
}

CameraRequest killcamCameraRequest(DeathState const& state, SessionView const& view) {
    CameraRequest request;
    if (state.killcam_on && !state.shown_killcam_death_ns.has_value()) {
        request.kind = CameraRequest::Kind::k_enter_killcam;
        request.killcam_viewer = view.killcam.viewer_id;
    } else if (!state.killcam_on && state.shown_killcam_death_ns.has_value()) {
        request.kind = CameraRequest::Kind::k_leave_killcam;
    }
    return request;
}

CameraRequest updateDeath(DeathState& state, ScreenState& screen, FunnelState& funnel,
                          FrameInputs const& in, CameraState const& cameras,
                          PanelFlags const& panels, FunnelContext const& context, RequestState& ids,
                          ShellRequests& requests) {
    CameraRequest camera;
    SessionView const& view = *in.view;
    LocalPlayerView const& local = view.local;
    ShellSession const& session = *in.session;
    std::int64_t const now_ns = in.now_ns;
    bool const held = heldForRelease(local);
    bool const spawn_held = spawnHeld(local);
    bool const live_body = liveBody(local);
    bool const respawn_awaited = state.awaiting_respawn;
    bool const watching = funnel.join_funnel.watching;
    bool const waiting_turn = waitingForTurn(local);
    bool const death_counted = view.local_death.count != state.seen_local_deaths;
    bool const suicide_counted =
        death_counted && view.local_death.cause == app::DeathCause::k_suicide;

    bool const killcam_entering = state.killcam_on && !state.shown_killcam_death_ns.has_value();
    bool const killcam_leaving = !state.killcam_on && state.shown_killcam_death_ns.has_value();
    bool const killcam_ended_on_its_own = view.killcam.ends != state.seen_killcam_ends;
    state.seen_killcam_ends = view.killcam.ends;
    if (killcam_entering) {
        state.shown_killcam_death_ns = view.killcam.death_time_ns;
        if (!state.killcam_shown_at_ns.has_value()) state.killcam_shown_at_ns = now_ns;
        enterPlay(state, screen, funnel);
    }
    if (killcam_leaving) {
        bool const left_by_shell = state.dismissed_killcam_death_ns == state.shown_killcam_death_ns;
        state.shown_killcam_death_ns.reset();
        if (killcam_ended_on_its_own && !left_by_shell) {
            landAfterDeath(state, screen, funnel, waiting_turn);
        }
    }

    bool const edge_allowed = !session.tutorial_active && !watching && !state.after_death;
    bool const held_answer = state.ego_unheld_body_last_frame && held;
    bool const counted_answer = death_counted && !live_body;
    bool const vanished = state.ego_had_body_last_frame && !local.has_body;
    bool const death_edge = edge_allowed && (held_answer || counted_answer);
    state.ego_had_body_last_frame = local.has_body;
    state.ego_unheld_body_last_frame = local.has_body && !spawn_held;
    if (death_edge) {
        state.after_death = true;
        funnel.map_edit_mode = false;
        state.vanish_wait_until_ns.reset();
        state.death_answer_pending =
            !local.has_body && !waiting_turn && !state.refused_before_death;
        if (state.refused_before_death) {
            state.refused_before_death = false;
            state.respawn_refused = true;
        }
        bool const killcam_can_follow = session.killcam_possible && !suicide_counted &&
                                        toNanos(app::killCamLead(context.respawn_hold)) > 0;
        if (screen.app_mode == AppMode::k_playing && !state.killcam_on) {
            if (killcam_can_follow) {
                state.killcam_grace_until_ns = now_ns + app::k_killcam_start_grace_ns;
            } else {
                landAfterDeath(state, screen, funnel, waiting_turn);
            }
        }
    } else if (state.vanish_wait_until_ns.has_value() && now_ns >= *state.vanish_wait_until_ns) {
        state.vanish_wait_until_ns.reset();
    } else if (edge_allowed && vanished && !state.vanish_wait_until_ns.has_value()) {
        state.vanish_wait_until_ns = now_ns + app::k_killcam_start_grace_ns;
    }

    if (death_counted) {
        state.seen_local_deaths = view.local_death.count;
        app::DeathCause const cause = view.local_death.cause;
        if (!session.tutorial_active && !session.replay_mode && !watching &&
            in.supports_mouselook && app::deathZoomFollows(cause, in.config->kill_cam)) {
            CameraPose const start =
                ui::deathZoomStartPose(cameras.last_live_ego_pos_mm, cameras.last_live_body_yaw);
            if (cause == app::DeathCause::k_suicide) {
                startDeathZoom(state, camera, start, now_ns);
            } else if (screen.app_mode == AppMode::k_playing) {
                state.pending_crater_zoom = start;
            }
        }
    }

    if (local.respawn_refusals != state.seen_respawn_refusals && !live_body) {
        state.seen_respawn_refusals = local.respawn_refusals;
        state.death_answer_pending = false;
        state.awaiting_respawn = false;
        state.spawn_release_latched = false;
        if (!state.after_death) state.refused_before_death = true;
        if (!session.tutorial_active && !watching) {
            if (state.killcam_on || state.killcam_grace_until_ns.has_value()) {
                state.respawn_refused = true;
            } else if (screen.app_mode == AppMode::k_playing) {
                openRefusedSpawnScreen(state, screen, funnel);
            }
        }
    }

    if (state.spawn_release_latched) {
        if (!(held || state.death_answer_pending) || screen.app_mode != AppMode::k_playing ||
            state.killcam_on) {
            state.spawn_release_latched = false;
        } else if (local.spawn_release_ready && !panels.settings_open &&
                   !panels.loadout_screen_open) {
            releaseSpawn(state, screen, funnel, std::nullopt, ids, requests);
        }
    }

    if (state.loadout_repick_pending) {
        state.loadout_repick_pending = false;
        if (!session.tutorial_active && !watching && funnel.remembered_spawn.has_value() &&
            (spawn_held || respawn_awaited || state.death_answer_pending)) {
            bool const hold_kind =
                spawn_held ? local.state.spawn.hold_until_release : state.had_real_spawn;
            if (publishHeldRespawn(hold_kind, screen, funnel, in, context, ids, requests)) {
                noteRespawnPublished(state);
            }
        }
    }

    if (state.loadout_reservation_pending) {
        state.loadout_reservation_pending = false;
        if (!session.tutorial_active && !watching && local.has_body &&
            local.state.live.vitals.armor > 0 && !spawn_held && !respawn_awaited) {
            static_cast<void>(publishLoadoutReservation(funnel, in, context, ids, requests));
        }
    }

    if (local.has_body) {
        state.had_real_spawn = true;
        state.death_answer_pending = false;
    }
    if (local.has_body && local.state.live.vitals.armor > 0) {
        state.awaiting_respawn = false;
        if (live_body) {
            state.after_death = false;
            state.respawn_refused = false;
            state.refused_before_death = false;
        }
        if (screen.app_mode != AppMode::k_playing && !funnel.map_edit_mode && !held) {
            screen.app_mode = AppMode::k_playing;
        }
    } else if (waiting_turn) {
        state.awaiting_respawn = false;
        state.death_answer_pending = false;
        state.spawn_release_latched = false;
    } else if (!session.tutorial_active && screen.app_mode == AppMode::k_playing &&
               !state.awaiting_respawn && !state.death_answer_pending &&
               !state.vanish_wait_until_ns.has_value() && !watching && !state.killcam_on &&
               !state.killcam_grace_until_ns.has_value() && !state.death_zoom.has_value() &&
               !state.pending_crater_zoom.has_value()) {
        openSpawnScreen(state, screen, funnel);
    }

    if (state.killcam_grace_until_ns.has_value() && !state.killcam_on &&
        now_ns >= *state.killcam_grace_until_ns) {
        state.killcam_grace_until_ns.reset();
        if (screen.app_mode == AppMode::k_playing) {
            landAfterDeath(state, screen, funnel, waiting_turn);
        }
    }

    if (state.pending_crater_zoom.has_value() && !state.killcam_on &&
        !state.killcam_grace_until_ns.has_value() && screen.app_mode == AppMode::k_playing) {
        startDeathZoom(state, camera, *state.pending_crater_zoom, now_ns);
        state.pending_crater_zoom.reset();
    }

    if (state.death_zoom.has_value()) {
        if (screen.app_mode != AppMode::k_playing || !in.supports_mouselook || watching) {
            state.death_zoom.reset();
        } else if (!local.has_body || held) {
            state.death_zoom->body_gone = true;
        } else if (state.death_zoom->body_gone) {
            state.death_zoom.reset();
        }
    }

    if (state.killcam_on || state.death_zoom.has_value()) {
        if (!state.killcam_shown_at_ns.has_value()) state.killcam_shown_at_ns = now_ns;
    } else if (!state.pending_crater_zoom.has_value()) {
        state.killcam_shown_at_ns.reset();
    }
    return camera;
}

}  // namespace unbound::shell
