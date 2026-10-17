#include "src/unbound/shell/death.hpp"

#include <type_traits>
#include <variant>

#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/ui/death_zoom.hpp"

namespace unbound::shell {
namespace {

/// \brief ORs `more` into `into`.
void merge(DeathEffects& into, DeathEffects const& more) {
    into.leave_map_edit = into.leave_map_edit || more.leave_map_edit;
    into.leave_picks = into.leave_picks || more.leave_picks;
    into.spawn_screen_opened = into.spawn_screen_opened || more.spawn_screen_opened;
}

/// \brief Leaves the kill-cam `death_ns`: tells the session thread to go live, records it as
///   dismissed and drops a waiting crater zoom.
void dismissKillcam(DeathState& state, std::int64_t death_ns, RequestState& ids,
                    ShellRequests& requests) {
    issue(ids, requests, KillCamRequest{0, KillCamRequestKind::k_skip});
    state.dismissed_killcam_death_ns = death_ns;
    state.pending_crater_zoom.reset();
}

/// \brief Returns to play: the grace ends, the picks end, app_mode becomes k_playing.
DeathEffects enterPlay(DeathState& state, ScreenState& screen) {
    state.killcam_grace_until_ns.reset();
    screen.app_mode = AppMode::k_playing;
    DeathEffects effects;
    effects.leave_picks = true;
    return effects;
}

/// \brief Where a death lands once its kill-cam is gone (or when none runs).
DeathEffects landAfterDeath(DeathState& state, ScreenState& screen, bool has_body) {
    if (!(has_body || state.ego_had_body_last_frame) &&
        app::afterDeathView(state.death_respawn_published) == app::AfterDeathView::k_spawn_screen) {
        return openSpawnScreen(state, screen);
    }
    return enterPlay(state, screen);
}

/// \brief Starts the death zoom-out from `start` at `now_ns` and asks the cameras for it.
void startDeathZoom(DeathState& state, DeathOutput& out, CameraPose const& start,
                    std::int64_t now_ns) {
    state.death_zoom = DeathZoom{start, now_ns, false};
    out.camera.kind = CameraRequest::Kind::k_start_death_zoom;
}

}  // namespace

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

void noteRespawnPublished(DeathState& state) {
    state.awaiting_respawn = true;
    state.automatic_respawn_in_flight = false;
}

DeathEffects openSpawnScreen(DeathState& state, ScreenState& screen) {
    state.killcam_grace_until_ns.reset();
    state.death_zoom.reset();
    state.pending_crater_zoom.reset();
    screen.app_mode = AppMode::k_birds_eye_select_spawn;
    DeathEffects effects;
    effects.leave_picks = true;
    effects.spawn_screen_opened = true;
    return effects;
}

DeathEffects releaseSpawn(DeathState& state, ScreenState& screen,
                          std::optional<std::int64_t> killcam_death_ns, RequestState& ids,
                          ShellRequests& requests) {
    issue(ids, requests, SpawnReleaseRequest{});
    if (killcam_death_ns.has_value()) state.dismissed_killcam_death_ns = killcam_death_ns;
    state.death_zoom.reset();
    state.pending_crater_zoom.reset();
    return enterPlay(state, screen);
}

DeathEffects applyDeathCommand(DeathState& state, ScreenState& screen, ShellCommand const& command,
                               SessionView const& view, RequestState& ids,
                               ShellRequests& requests) {
    std::int64_t const death_ns = view.killcam.death_time_ns;
    std::optional<std::int64_t> const shown_killcam =
        state.killcam_on ? std::optional<std::int64_t>(death_ns) : std::nullopt;
    bool const has_body = view.local.has_body;
    return std::visit(
        [&](auto const& c) -> DeathEffects {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, KillCamSkip>) {
                if (state.killcam_on) {
                    dismissKillcam(state, death_ns, ids, requests);
                    state.killcam_on = false;
                    return landAfterDeath(state, screen, has_body);
                }
                state.death_zoom.reset();
                return landAfterDeath(state, screen, has_body);
            } else if constexpr (std::is_same_v<T, KillCamMapKey>) {
                if (state.killcam_on) dismissKillcam(state, death_ns, ids, requests);
                state.killcam_on = false;
                DeathEffects const effects = openSpawnScreen(state, screen);
                screen.spawn_screen_by_map_key = true;
                return effects;
            } else if constexpr (std::is_same_v<T, KillCamSkipAndRelease>) {
                DeathEffects effects;
                if (view.local.spawn_release_ready) {
                    effects = releaseSpawn(state, screen, shown_killcam, ids, requests);
                } else {
                    if (state.killcam_on) {
                        dismissKillcam(state, death_ns, ids, requests);
                        effects = enterPlay(state, screen);
                    } else {
                        state.death_zoom.reset();
                        screen.app_mode = AppMode::k_playing;
                    }
                    state.spawn_release_latched = true;
                }
                state.killcam_on = false;
                return effects;
            } else if constexpr (std::is_same_v<T, KillCamSpawnNow>) {
                DeathEffects const effects =
                    releaseSpawn(state, screen, shown_killcam, ids, requests);
                state.killcam_on = false;
                return effects;
            } else if constexpr (std::is_same_v<T, KillCamInteract>) {
                issue(ids, requests, KillCamRequest{0, KillCamRequestKind::k_interact});
                return DeathEffects{};
            } else if constexpr (std::is_same_v<T, SpawnNow>) {
                return releaseSpawn(state, screen, std::nullopt, ids, requests);
            } else if constexpr (std::is_same_v<T, LatchSpawnRelease>) {
                state.spawn_release_latched = true;
                return DeathEffects{};
            } else {
                return DeathEffects{};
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

DeathOutput updateDeath(DeathState& state, ScreenState& screen, FrameInputs const& in,
                        DeathContext const& context, HeldRespawnPublisher const& publish,
                        RequestState& ids, ShellRequests& requests) {
    DeathOutput out;
    bool map_edit = context.map_edit_mode;
    auto const apply = [&](DeathEffects const& effects) {
        merge(out.effects, effects);
        if (effects.leave_picks || effects.leave_map_edit) map_edit = false;
    };
    SessionView const& view = *in.view;
    LocalPlayerView const& local = view.local;
    ShellSession const& session = *in.session;
    std::int64_t const now_ns = in.now_ns;
    bool const held = heldForRelease(local);

    bool const killcam_entering = state.killcam_on && !state.shown_killcam_death_ns.has_value();
    bool const killcam_leaving = !state.killcam_on && state.shown_killcam_death_ns.has_value();
    bool const killcam_ended_on_its_own = view.killcam.ends != state.seen_killcam_ends;
    state.seen_killcam_ends = view.killcam.ends;
    if (killcam_entering) {
        state.shown_killcam_death_ns = view.killcam.death_time_ns;
        if (!state.killcam_shown_at_ns.has_value()) state.killcam_shown_at_ns = now_ns;
        apply(enterPlay(state, screen));
    }
    if (killcam_leaving) {
        bool const left_by_shell = state.dismissed_killcam_death_ns == state.shown_killcam_death_ns;
        state.shown_killcam_death_ns.reset();
        if (killcam_ended_on_its_own && !left_by_shell) {
            apply(landAfterDeath(state, screen, local.has_body));
        }
    }

    bool const death_edge = state.ego_had_body_last_frame && !local.has_body &&
                            !session.tutorial_active && !context.funnel_watching;
    state.ego_had_body_last_frame = local.has_body;
    if (death_edge) {
        DeathEffects leave;
        leave.leave_map_edit = true;
        apply(leave);
        bool const held_respawn = state.had_real_spawn && context.has_remembered_spawn && publish();
        if (held_respawn) noteRespawnPublished(state);
        state.automatic_respawn_in_flight = held_respawn;
        state.death_respawn_published = held_respawn;
        bool const killcam_can_follow =
            session.killcam_possible && toNanos(app::killCamLead(context.respawn_hold)) > 0;
        if (screen.app_mode == AppMode::k_playing && !state.killcam_on) {
            if (held_respawn && killcam_can_follow) {
                state.killcam_grace_until_ns = now_ns + app::k_killcam_start_grace_ns;
            } else {
                apply(landAfterDeath(state, screen, local.has_body));
            }
        }
    }

    if (view.local_death.count != state.seen_local_deaths) {
        state.seen_local_deaths = view.local_death.count;
        app::DeathCause const cause = view.local_death.cause;
        if (!session.tutorial_active && !session.replay_mode && !context.funnel_watching &&
            in.supports_mouselook && app::deathZoomFollows(cause, in.config->kill_cam)) {
            CameraPose const start =
                ui::deathZoomStartPose(context.death_point_mm, context.death_yaw_rad);
            if (cause == app::DeathCause::k_suicide) {
                startDeathZoom(state, out, start, now_ns);
            } else {
                state.pending_crater_zoom = start;
            }
        }
    }

    if (state.spawn_release_latched) {
        if (!(held || state.automatic_respawn_in_flight) || screen.app_mode != AppMode::k_playing ||
            state.killcam_on) {
            state.spawn_release_latched = false;
        } else if (local.spawn_release_ready) {
            state.spawn_release_latched = false;
            apply(releaseSpawn(state, screen, std::nullopt, ids, requests));
        }
    }

    if (state.loadout_repick_pending) {
        state.loadout_repick_pending = false;
        if (held && context.has_remembered_spawn &&
            screen.app_mode == AppMode::k_birds_eye_select_spawn && !map_edit) {
            if (publish()) noteRespawnPublished(state);
        }
    }

    if (local.has_body) state.had_real_spawn = true;
    if (local.has_body && local.state.live.vitals.armor > 0) {
        state.awaiting_respawn = false;
        state.automatic_respawn_in_flight = false;
        if (screen.app_mode != AppMode::k_playing && !map_edit && !held) {
            screen.app_mode = AppMode::k_playing;
        }
    } else if (!session.tutorial_active && screen.app_mode == AppMode::k_playing &&
               !state.awaiting_respawn && !state.automatic_respawn_in_flight &&
               !context.funnel_watching && !state.killcam_on &&
               !state.killcam_grace_until_ns.has_value() && !state.death_zoom.has_value() &&
               !state.pending_crater_zoom.has_value()) {
        apply(openSpawnScreen(state, screen));
    }

    if (state.killcam_grace_until_ns.has_value() && !state.killcam_on &&
        now_ns >= *state.killcam_grace_until_ns) {
        state.killcam_grace_until_ns.reset();
        if (screen.app_mode == AppMode::k_playing) {
            apply(landAfterDeath(state, screen, local.has_body));
        }
    }

    if (state.pending_crater_zoom.has_value() && !state.killcam_on &&
        !state.killcam_grace_until_ns.has_value() && screen.app_mode == AppMode::k_playing) {
        startDeathZoom(state, out, *state.pending_crater_zoom, now_ns);
        state.pending_crater_zoom.reset();
    }

    if (state.death_zoom.has_value()) {
        if (screen.app_mode != AppMode::k_playing || !in.supports_mouselook ||
            context.funnel_watching) {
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
    return out;
}

}  // namespace unbound::shell
