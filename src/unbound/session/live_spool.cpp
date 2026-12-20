/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/live_spool.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <utility>

#include "src/unbound/replay/reader.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

namespace {

/// \brief The file name a live buffer's PlaybackView and decode log carry.
constexpr char const* k_live_buffer_name = "live";

/// \brief Whether `killer_id` has a body in `reader`'s world at `first` or at `second` (a world
///   that fails to decode counts as without it).
bool killerInBuffer(replay::ReplayReader& reader, std::uint64_t killer_id, NanosecondI64 first,
                    NanosecondI64 second) {
    for (NanosecondI64 const t : {first, second}) {
        try {
            WorldState const world = reader.worldAt(t);
            if (std::ranges::any_of(world.agents, [&](PlayerState const& agent) {
                    return agent.spawn.agent_id == killer_id;
                })) {
                return true;
            }
        } catch (std::exception const&) {
            continue;
        }
    }
    return false;
}

}  // namespace

void publishLiveOrSpooled(LiveSpool* spool, replay::RecordingSession& replay,
                          SnapshotBuffer<PlaybackCommand> const* commands,
                          SnapshotBuffer<KillCamRequest> const* killcam_requests,
                          bool release_requested, SessionViewBuilder* live_view,
                          SoundScene live_scene, SnapshotBuffer<SessionView>* session_view_buffer,
                          SoundQueue* sound_queue, SoundSceneQueue* scene_queue) {
    LocalPlayerView const& local = live_view->current().local;
    bool const watching = !local.has_body && local.bodiless_kind == ui::BodilessKind::k_watching;
    std::optional<PlaybackCommand> command = spool->playback_cursor.take(commands);
    auto const wall_now = std::chrono::steady_clock::now();
    NanosecondI64 const wall =
        std::chrono::duration_cast<std::chrono::nanoseconds>(wall_now - spool->last_wall).count() *
        ns;
    spool->last_wall = wall_now;
    replay::ReplayReader* const reader = replay.liveReader();
    bool const was_spooled = spool->state.clock.has_value();
    std::uint64_t const jumps_before = was_spooled ? spool->state.clock->jumps() : 0;
    NanosecondI64 const head = replay.liveHead();
    std::optional<KillCamRequest> killcam_request = spool->killcam_cursor.take(killcam_requests);
    if (reader == nullptr) {
        spool->pending_killcam.reset();
        spool->state = SpoolState{};
    } else {
        bool const awaits_round_end =
            spool->pending_killcam && spool->pending_killcam->cause == app::DeathCause::k_killed &&
            head < spool->pending_killcam->death_time + app::k_killcam_round_end_slack_ns;
        if (spool->pending_killcam && !awaits_round_end) {
            NanosecondI64 const death = spool->pending_killcam->death_time;
            NanosecondI64 const lead = spool->pending_killcam->lead;
            NanosecondI64 const from = std::max(reader->start(), death - lead);
            if (killerInBuffer(*reader, spool->pending_killcam->viewer_id, from, death)) {
                app::PendingKillCam const& pending = *spool->pending_killcam;
                NanosecondI64 const shot =
                    pending.cause == app::DeathCause::k_killed
                        ? fatalShotTime(
                              reader->oneShotsBetween(death - app::k_killcam_shot_search_ns,
                                                      death + app::k_killcam_round_end_slack_ns),
                              pending.viewer_id, pending.kill_detail, death)
                        : death;
                spool->state = startKillCam(reader->start(), head, death, lead, shot);
                spool->viewer_id = spool->pending_killcam->viewer_id;
                spool->cause = spool->pending_killcam->cause;
                spool->highlight = false;
            }
            spool->pending_killcam.reset();
        }
        if (killcam_request) {
            switch (killcam_request->kind) {
                case KillCamRequestKind::k_skip:
                    spool->state = leaveKillCam(std::move(spool->state));
                    break;
                case KillCamRequestKind::k_interact:
                    spool->state = interactKillCam(std::move(spool->state));
                    break;
                case KillCamRequestKind::k_highlight:
                    if ((!spool->state.killcam || spool->highlight) &&
                        live_view->current().match.phase != MatchPhase::k_live) {
                        if (std::optional<SpoolState> highlight =
                                startHighlight(*reader, head, killcam_request->highlight_agent,
                                               killcam_request->highlight_tick)) {
                            spool->state = std::move(*highlight);
                            spool->viewer_id = killcam_request->highlight_agent;
                            spool->highlight = true;
                        }
                    }
                    break;
            }
        }
        if (release_requested) spool->state = leaveKillCam(std::move(spool->state));
        if (spool->highlight && live_view->current().match.phase == MatchPhase::k_live) {
            spool->state = leaveKillCam(std::move(spool->state));
        }
        spool->state =
            nextSpoolState(std::move(spool->state), command, watching, reader->start(), head, wall);
        if (spool->state.killcam_ended) {
            if (spool->highlight) {
                ++spool->highlight_ends;
            } else {
                ++spool->killcam_ends;
            }
        }
    }
    if (!spool->state.killcam) spool->highlight = false;
    std::optional<TickPoint> rewind_first_tick;
    if (reader != nullptr && reader->hasWorld()) {
        NanosecondI64 const start = reader->start();
        std::uint64_t const clears = replay.liveClears();
        if (!spool->first_tick || spool->first_tick->start != start ||
            spool->first_tick->clears != clears) {
            try {
                spool->first_tick = FirstTick{clears, start, reader->worldAt(start).tick};
            } catch (std::exception const&) {
                spool->first_tick.reset();
            }
        }
        if (spool->first_tick) rewind_first_tick = spool->first_tick->tick;
    } else {
        spool->first_tick.reset();
    }
    live_view->setRewindFirstTick(rewind_first_tick);
    if (was_spooled && !spool->state.clock) spool->live_epoch_ns = nowNs();
    spool->gate.settle(!spool->state.clock.has_value(), spool->live_epoch_ns, sound_queue);
    KillCamView killcam;
    killcam.ends = spool->killcam_ends;
    HighlightView highlight;
    highlight.ends = spool->highlight_ends;
    if (spool->highlight) {
        highlight.active = true;
        highlight.viewer_id = spool->viewer_id;
    } else if (spool->state.killcam) {
        killcam.active = true;
        killcam.viewer_id = spool->viewer_id;
        killcam.cause = spool->cause;
        killcam.end_ns = spool->state.killcam->end.numerical_value_in(ns);
        killcam.death_time_ns = killcam.end_ns - app::k_killcam_tail_ns;
        killcam.interacted = spool->state.killcam->interacted;
    }
    if (spool->state.clock) {
        replay::PlaybackClock const& clock = *spool->state.clock;
        if (!was_spooled) {
            spool->view = *live_view;
            spool->publisher.reset();
        }
        SessionView const& live = live_view->current();
        spool->view.setForcedTeamMoves(live.local.forced_team_moves);
        spool->view.setModeChanges(live.local.mode_changes);
        spool->view.setRespawnRefusals(live.local.respawn_refusals);
        spool->view.setReplayStatus(live.replay_status);
        spool->view.setPing(live.ping);
        spool->view.setConnectProgress(live.connect);
        spool->view.setSessionProfile(live.session_profile);
        spool->view.setLocalDeath(live.local_death);
        bool const jumped = !was_spooled || clock.jumps() != jumps_before;
        spool->publisher.publish(*reader, clock, jumped, true, false, k_live_buffer_name, nowNs(),
                                 &spool->view, sound_queue, scene_queue, &replay.liveSightings());
        if (spool->state.killcam) {
            spool->view.setLocalPlayer(live.local);
            spool->view.setChat(*live.chat);
        }
        spool->view.setKillCam(killcam);
        spool->view.setHighlight(highlight);
        spool->view.setRewindFirstTick(live.rewind_first_tick);
        spool->view.setSession(live.session, live.team_count);
        spool->view.publish(session_view_buffer);
        return;
    }
    if (was_spooled) {
        live_view->resetRoundsAbove(spool->view.current().round_epoch);
    }
    PlaybackView playback;
    if (watching && reader != nullptr) {
        std::int64_t const head_ns = head.numerical_value_in(ns);
        playback = PlaybackView{true,
                                k_live_buffer_name,
                                reader->start().numerical_value_in(ns),
                                head_ns,
                                head_ns,
                                100,
                                false,
                                reader->viewerAt(head),
                                true,
                                true};
    }
    live_view->setReplayPlayback(std::move(playback));
    live_view->setKillCam(killcam);
    live_view->setHighlight(highlight);
    live_scene.tape = TapeState{1.0, spool->live_epoch_ns};
    scene_queue->publish(std::move(live_scene));
    live_view->publish(session_view_buffer);
}

}  // namespace unbound
