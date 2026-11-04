#include "src/unbound/app/session.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <exception>
#include <filesystem>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/app/host_port_mapping.hpp"
#include "src/unbound/app/live_profile.hpp"
#include "src/unbound/app/local_death.hpp"
#include "src/unbound/app/local_respawn.hpp"
#include "src/unbound/app/mine_sound_edges.hpp"
#include "src/unbound/app/session_feed.hpp"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/app/sound_feed.hpp"
#include "src/unbound/app/step_timing_scopes.hpp"
#include "src/unbound/app/voice_feed.hpp"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/net/welcome.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/render/ended_round.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {

namespace {

// ---- Session tuning (hand-edited between sessions; folding these into
// GameConfig is tracked in ISSUE 26-07-03-00) ----

constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz

// Local playtest with simulated ping. When > 0, the render/input path runs
// through a GameClient that predicts locally and reconciles against the
// in-process authoritative GameServer over a LoopbackLink carrying this
// round-trip latency -- so you feel client-side prediction + snapshot
// correction on a single machine, no second process needed. 0 renders the
// server authoritatively (the zero-latency listen-server path). The link is an
// in-process Channel; UdpChannel is the drop-in for actual remote play.
//
// Inputs are tick-tagged (GameClient::predict stamps each with the tick it
// produces; GameServer::queueControls applies it at exactly that tick), and the
// client runs a fixed lead ahead of the server so tags arrive in time -- with
// that alignment a correct prediction reconciles as a no-op (covered by
// net_session_test). Genuinely mispredicted corrections are eased out
// render-side by the CorrectionSmoother below.
constexpr int k_simulated_ping_ms = 60;  // round-trip; 0 disables the client path
constexpr int k_snapshot_hz = 20;        // server -> client snapshot cadence
static_assert(toNanos(app::k_killcam_round_end_slack_ns) == 1'000'000'000 / k_snapshot_hz);

// How many ticks ahead the throwaway look-ahead sim runs to lead explosion
// sounds (see lookAheadExplosions): ~30ms of audio lead at 100Hz. Kept short --
// only far enough to cover the sound thread's own latency, since the further it
// reaches the more often held-input drift mispredicts.
constexpr int k_lookahead_ticks = 3;

// Safety margin below the real 10ms (100Hz) tick period: warn once this
// much of the budget is used, so there's still headroom for scheduling
// jitter before a tick actually overruns and the physics thread falls
// behind.
constexpr double k_tick_budget_warn_fraction = 0.5;
constexpr std::int64_t k_tick_budget_warn_us =
    static_cast<std::int64_t>(k_physics_tick.numerical_value_in(mp_units::si::second) *
                              1'000'000.0 * k_tick_budget_warn_fraction);
// Rate-limits the warning print itself -- a sustained overrun should
// still be visible, just not flooding stderr once per tick (100/s).
constexpr std::int64_t k_tick_budget_warn_interval_ns = 1'000'000'000;  // 1s

// The local agent's render position in the given world, or nullopt if it has
// no body there (unspawned/dead) -- used to measure how far a snapshot
// correction moved the predicted ego.
std::optional<Vec3i> localAgentPositionMm(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == id) return toRenderVec3i(agent.live.body.position);
    }
    return std::nullopt;
}

// Render-side smoothing of prediction corrections ("slerp on the render edge",
// the 2D linear stand-in). When applySnapshot moves the predicted ego -- a
// genuine misprediction; with tick-tagged inputs a correct prediction
// reconciles as a no-op -- the render keeps showing the pre-correction
// position and decays the difference exponentially, so the fix lands over
// ~100ms instead of as a visible snap. The sim state is NEVER touched: this is
// an offset added to the published (rendered) ego position only, so it can't
// desync anything.
class CorrectionSmoother {
   public:
    // Feed the ego's render position captured before/after a reconcile.
    void onCorrection(Vec3i const& before_mm, Vec3i const& after_mm) {
        double const dx = static_cast<double>(before_mm.x - after_mm.x) + m_x;
        double const dy = static_cast<double>(before_mm.y - after_mm.y) + m_y;
        double const dz = static_cast<double>(before_mm.z - after_mm.z) + m_z;
        // A huge jump is a teleport (respawn/rejoin correction), not a
        // misprediction -- snap rather than sliding the ego across the map.
        if (dx * dx + dy * dy + dz * dz > k_snap_mm * k_snap_mm) {
            reset();
            return;
        }
        m_x = dx;
        m_y = dy;
        m_z = dz;
    }

    // Once per published tick: shrink the remaining offset.
    void decay() {
        m_x *= k_decay_per_tick;
        m_y *= k_decay_per_tick;
        m_z *= k_decay_per_tick;
        if (m_x * m_x + m_y * m_y + m_z * m_z < 1.0) reset();  // < 1mm: done
    }

    void reset() { m_x = m_y = m_z = 0.0; }

    Vec3i offsetMm() const {
        return Vec3i{static_cast<Millimeters>(std::llround(m_x)),
                     static_cast<Millimeters>(std::llround(m_y)),
                     static_cast<Millimeters>(std::llround(m_z))};
    }

   private:
    // 0.85/tick at 100 Hz ~= 60ms half-life: fast enough to stay honest to the
    // authoritative state, slow enough that a few-cm correction reads as a
    // nudge, not a pop.
    static constexpr double k_decay_per_tick = 0.85;
    static constexpr double k_snap_mm = 2000.0;  // 2m: treat as teleport
    double m_x = 0.0;
    double m_y = 0.0;
    double m_z = 0.0;
};

/// \brief The connecting box's refusal for a k_join_refused reason.
ConnectRefusal connectRefusalFor(JoinRefusalReason reason) {
    return reason == JoinRefusalReason::k_kicked ? ConnectRefusal::k_kicked
                                                 : ConnectRefusal::k_server_full;
}

/// \brief The console wording of a join refusal: "kicked by the server" for k_kicked, "the
///   server is full" for k_server_full.
char const* joinRefusalText(JoinRefusalReason reason) {
    return reason == JoinRefusalReason::k_kicked ? "kicked by the server" : "the server is full";
}

/// \brief The local-play command targets: the ego (is_host) and every other agent in the world
///   as a bot, each with its server name and team.
std::vector<CommandPlayer> localCommandPlayers(GameServer const& server) {
    std::vector<CommandPlayer> players{CommandPlayer{k_ego_agent_id, server.nameOf(k_ego_agent_id),
                                                     server.teamOf(k_ego_agent_id), false, true}};
    for (PlayerState const& agent : server.state().agents) {
        if (agent.spawn.agent_id == k_ego_agent_id) continue;
        players.push_back(CommandPlayer{agent.spawn.agent_id, server.nameOf(agent.spawn.agent_id),
                                        server.teamOf(agent.spawn.agent_id), true, false});
    }
    return players;
}

/// \brief Whole seconds since the Unix epoch (UTC), the wall-clock stamp a replay file's header and
///   name carry; the only clock the replay code sees.
std::int64_t nowUnixSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

/// \brief Acts on one replay key press against `replay` and returns the line reporting it.
/// \detail k_toggle_recording: a running recording stops ("saved <name>"), otherwise one starts at
///   the configured fidelity ("recording to <name>", or "recording failed: <what>"). k_save_ring:
///   RecordingSession::saveRing ("saved <name>", or the thrown text alone, e.g. "replay ring is
///   off"). The line is chat-sanitized (control bytes dropped, at most k_max_chat_text_bytes).
/// \pre `replay.beginMap` was called.
std::string runReplayRequest(replay::RecordingSession& replay, ReplayRequestKind kind) {
    std::string line;
    if (kind == ReplayRequestKind::k_save_ring) {
        try {
            line = "saved " + replay.saveRing(nowUnixSeconds());
        } catch (std::exception const& e) {
            line = e.what();
        }
    } else if (std::optional<std::string> const saved = replay.stop()) {
        line = "saved " + *saved;
    } else {
        try {
            line = "recording to " + replay.start(std::nullopt, nowUnixSeconds());
        } catch (std::exception const& e) {
            line = std::string("recording failed: ") + e.what();
        }
    }
    return sanitizeChatText(line);
}

/// \brief Points the client recording's viewer at `local_id`, or clears it for the unspawned
///   sentinel (a bodiless joiner has no view to follow; the recording shows a free camera).
void setClientReplayViewer(replay::RecordingSession& replay, std::uint64_t local_id) {
    if (local_id == k_unspawned_agent_id) {
        replay.clearClientViewer();
    } else {
        replay.clientViewer(local_id);
    }
}

/// \brief `replay.beginMap(stem, now)`, logging an auto-record file that cannot be created as
///   "[<log_tag>] recording failed: <what>" instead of throwing.
void beginReplayMap(replay::RecordingSession& replay, std::string const& stem,
                    char const* log_tag) {
    try {
        replay.beginMap(stem, nowUnixSeconds());
    } catch (std::exception const& e) {
        std::printf("[%s] recording failed: %s\n", log_tag, e.what());
    }
}

/// \brief The file name a live buffer's PlaybackView and decode log carry.
constexpr char const* k_live_buffer_name = "live";

/// \brief A live thread's spooling: the live/spooled state, the publisher
///   and the builder of the spooled view, the last playback command acted on, the wall clock of
///   the last step, and the gate that holds the live code's sounds until the iteration's spool
///   state is known.
struct LiveSpool {
    SpoolState state;
    SpoolPublisher publisher;
    SessionViewBuilder view;
    std::uint64_t last_request_id = 0;
    /// The kill of the local player waiting to start a kill-cam on the next publish, if any
    /// (`app::pendingKillCamFor`).
    std::optional<app::PendingKillCam> pending_killcam;
    /// Whose first person the running (or last) kill-cam follows, and its death's cause.
    std::uint64_t viewer_id = 0;
    app::DeathCause cause = app::DeathCause::k_killed;
    /// How many kill-cams ended on their own this session (`KillCamView::ends`).
    std::uint32_t killcam_ends = 0;
    /// The last KillCamRequest request_id acted on (0 = none yet).
    std::uint64_t last_killcam_request_id = 0;
    /// The spooled kill-cam state is a highlight (KillCamRequestKind::k_highlight), not a death
    /// kill-cam.
    bool highlight = false;
    /// How many highlights ended on their own this session (`HighlightView::ends`).
    std::uint32_t highlight_ends = 0;
    /// The live reader's start and the tick of its world there, refreshed when the start moves.
    std::optional<std::pair<NanosecondI64, TickPoint>> first_tick;
    std::chrono::steady_clock::time_point last_wall = std::chrono::steady_clock::now();
    LiveSoundGate gate;
    /// The tape epoch of the live sounds and scene: the thread's start, then the steady_clock ns
    /// of every return to live (so the mixer flushes the spooled voices).
    std::int64_t live_epoch_ns = nowNs();

    /// \brief Where the live code pushes its sounds this iteration: the gate's sink, settled by
    ///   publishLiveOrSpooled.
    [[nodiscard]] SoundQueue* liveSounds() { return gate.sink(); }
};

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

/// \brief Client role: records every deducedBounceDatagrams(own, remote, generation) datagram
///   through `replay.clientMessage`, in order. Nothing reaches the network.
void recordDeducedBounces(std::vector<BounceEvent> const& own,
                          std::vector<BounceEvent> const& remote, std::uint32_t generation,
                          replay::RecordingSession& replay) {
    for (std::vector<std::byte> const& datagram : deducedBounceDatagrams(own, remote, generation)) {
        replay.clientMessage(datagram);
    }
}

/// \brief Ends one live-thread iteration: steps the
///   spool state and publishes either the live view or the spooled one.
/// \detail "Watching" is what the render thread's spectator cameras key on: `live_view`'s local
///   view has no body and is BodilessKind::k_watching (so call it after this iteration's
///   `setWorld`). The newest `commands` entry (nullable buffer; a request_id of 0 or one already
///   seen is no command) is consumed whether or not it is acted on. Without a live reader the state
///   is live. Otherwise `nextSpoolState(state, command, watching, reader start, replay.liveHead(),
///   wall time since the last call)`. Spooled: on entering, `spool->view` becomes a copy of
///   `live_view` and the publisher is reset; the live view's forced team moves, mode changes,
///   replay status, ping, connect progress, timing and local deaths are copied onto `spool->view`;
///   then
///   `SpoolPublisher::publish` (jumped on entering or when the clock's jumps() changed, live,
///   not at live), after which the live session info and team count replace the recorded ones
///   (the render thread reloads the map and re-reads the clamp from them), and `spool->view` is
///   published; `live_scene` is dropped. Live: on returning, `spool->live_epoch_ns` becomes now and
///   `live_view->resetRoundsAbove(<the spooled view's round_epoch>)` (so the renderer
///   always sees a new epoch at the switch and drops the spooled trails); the PlaybackView is
///   `{true, "live", reader start, head, head, 100, false, viewerAt(head), live, at live}` while
///   `watching` with a reader, inactive otherwise; `live_scene` is published with tape {1,
///   `spool->live_epoch_ns`} and `live_view` is published. The iteration's held sounds are
///   settled after the step (and after the live epoch is renewed on a return to live):
///   `spool->gate.settle(live, spool->live_epoch_ns, sound_queue)`. Before the step and only with a
///   live reader: a pending `k_killed` kill-cam waits (stays pending) while `head < death +
///   k_killcam_round_end_slack_ns`, so the fatal round's end is in the buffer. Then it starts, as
///   `startKillCam(reader start, head, death time, lead, shot)` with the shot
///   `fatalShotTime(oneShotsBetween(death - k_killcam_shot_search_ns, death +
///   k_killcam_round_end_slack_ns), ...)` for `k_killed` and the death for every other cause,
///   when its viewer has a body in the buffer at the kill-cam's start
///   (max(reader start, death - lead)) or at the death, and is dropped either way; the newest new
///   `killcam_requests` entry (nullable) then interacts with or leaves it, and `release_requested`
///   leaves it. Without a reader the pending kill-cam is dropped. A step that ends a kill-cam on
///   its own counts one more `KillCamView::ends`. While a kill-cam is spooled, the live local
///   player is carried onto the spooled view (`setLocalPlayer`). Both views carry the
///   KillCamView: active while a kill-cam is spooled.
///   A k_highlight request (with a reader, no death kill-cam running, the live match phase not
///   k_live) replaces the state with `startHighlight(reader, head, agent, tick)` and follows
///   `agent`; nullopt drops it. A death kill-cam starting ends a highlight; the live phase turning
///   k_live leaves one (leaveKillCam). A highlight that ends on its own counts
///   `HighlightView::ends`, never `KillCamView::ends`. While a highlight runs the KillCamView stays
///   inactive and the HighlightView is {true, agent, ends}; otherwise {false, 0, ends}. Both views
///   carry `rewind_first_tick`: the tick of the reader's world at its start (decoded once per
///   start), nullopt without a reader or when that world fails to decode.
/// \todo ISSUE 26-09-30-37 Spooling untested paths and unmeasured tick cost
void publishLiveOrSpooled(LiveSpool* spool, replay::RecordingSession& replay,
                          SnapshotBuffer<PlaybackCommand> const* commands,
                          SnapshotBuffer<KillCamRequest> const* killcam_requests,
                          bool release_requested, SessionViewBuilder* live_view,
                          SoundScene live_scene, SnapshotBuffer<SessionView>* session_view_buffer,
                          SoundQueue* sound_queue, SoundSceneQueue* scene_queue) {
    LocalPlayerView const& local = live_view->current().local;
    bool const watching = !local.has_body && local.bodiless_kind == ui::BodilessKind::k_watching;
    std::optional<PlaybackCommand> command;
    if (commands != nullptr) {
        PlaybackCommand const latest = commands->read();
        if (latest.request_id != 0 && latest.request_id != spool->last_request_id) {
            spool->last_request_id = latest.request_id;
            command = latest;
        }
    }
    auto const wall_now = std::chrono::steady_clock::now();
    NanosecondI64 const wall =
        std::chrono::duration_cast<std::chrono::nanoseconds>(wall_now - spool->last_wall).count() *
        ns;
    spool->last_wall = wall_now;
    replay::ReplayReader* const reader = replay.liveReader();
    bool const was_spooled = spool->state.clock.has_value();
    std::uint64_t const jumps_before = was_spooled ? spool->state.clock->jumps() : 0;
    NanosecondI64 const head = replay.liveHead();
    std::optional<KillCamRequest> killcam_request;
    if (killcam_requests != nullptr) {
        KillCamRequest const latest = killcam_requests->read();
        if (latest.request_id != 0 && latest.request_id != spool->last_killcam_request_id) {
            spool->last_killcam_request_id = latest.request_id;
            killcam_request = latest;
        }
    }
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
        if (!spool->first_tick || spool->first_tick->first != start) {
            try {
                spool->first_tick = std::pair{start, reader->worldAt(start).tick};
            } catch (std::exception const&) {
                spool->first_tick.reset();
            }
        }
        if (spool->first_tick) rewind_first_tick = spool->first_tick->second;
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
        spool->view.setReplayStatus(live.replay_status);
        spool->view.setPing(live.ping);
        spool->view.setConnectProgress(live.connect);
        spool->view.setSessionProfile(live.session_profile);
        spool->view.setLocalDeath(live.local_death);
        bool const jumped = !was_spooled || clock.jumps() != jumps_before;
        spool->publisher.publish(*reader, clock, jumped, true, false, k_live_buffer_name, nowNs(),
                                 &spool->view, sound_queue, scene_queue);
        if (spool->state.killcam) spool->view.setLocalPlayer(live.local);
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

}  // namespace

PlayerScore tutorScoreRow() {
    return PlayerScore{.agent_id = tutorial::k_tutor_agent_id, .team_id = k_spectator_team};
}

std::uint8_t resolveBotTeam(int bot_team, std::uint8_t team_count) {
    if (bot_team >= 1 && bot_team <= static_cast<int>(team_count)) {
        return static_cast<std::uint8_t>(bot_team);
    }
    return 0;
}

std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
                                   MovementConstraint const& constraint, std::mt19937& rng,
                                   std::span<BotEntry const> roster, NanosecondI64 spawn_hold,
                                   std::span<SpawnPoint const> initial_occupied) {
    std::optional<Slice> const clamp_plane =
        constraint.clamped() ? std::optional<Slice>(constraint.slice()) : std::nullopt;
    std::uniform_real_distribution<double> offset_dist(-40000.0, 40000.0);
    std::vector<PlayerState> bots;
    bots.reserve(roster.size());
    std::vector<SpawnPoint> occupied(initial_occupied.begin(), initial_occupied.end());
    occupied.reserve(occupied.size() + roster.size());
    for (BotEntry const& entry : roster) {
        double const offset = offset_dist(rng);
        double const requested_x = slice.origin.x + slice.direction.x * offset;
        double const requested_y = slice.origin.y + slice.direction.y * offset;
        SpawnPoint const point = selectSpawn(map, entry.team, {}, requested_x, requested_y,
                                             occupied, k_bot_spawn_separation_mm, clamp_plane);
        PlayerState bot =
            makeSpawnState(map, point.x_mm, point.y_mm, defaultLoadout(entry.suit), spawn_hold);
        bot.spawn.agent_id = entry.agent_id;
        bot.spawn.team_id = entry.team;
        occupied.push_back(SpawnPoint{point.x_mm, point.y_mm, entry.team});
        bots.push_back(bot);
    }
    return bots;
}

WorldState makeWorld(PlayerState const& ego, Slice const& slice,
                     MovementConstraint const& constraint, GameMap const& map,
                     std::mt19937& bot_rng, std::span<BotEntry const> roster,
                     NanosecondI64 spawn_hold) {
    WorldState world;
    world.rules.slice = slice;
    world.agents.push_back(ego);
    std::array<SpawnPoint, 1> const ego_occupied = {SpawnPoint{
        static_cast<double>(toMillimeters(ego.live.body.position.x)),
        static_cast<double>(toMillimeters(ego.live.body.position.y)), ego.spawn.team_id}};
    for (PlayerState const& bot :
         spawnBots(map, slice, constraint, bot_rng, roster, spawn_hold, ego_occupied)) {
        world.agents.push_back(bot);
    }
    return world;
}

namespace {
/// \brief Prints the one-line "[net] hosting on udp/<port>; LAN addresses: a, b" banner
///  , for both host paths (--host and --serve).
/// \detail "none found" when platform::localIpv4Addresses() is empty (a sandbox, or an
///   unreachable OS query) -- the port still listens, this is diagnostic only.
void printHostingBanner(std::uint16_t port) {
    std::vector<std::string> const addresses = platform::localIpv4Addresses();
    std::string lan_text = "none found";
    if (!addresses.empty()) {
        lan_text.clear();
        for (std::size_t i = 0; i < addresses.size(); ++i) {
            if (i != 0) lan_text += ", ";
            lan_text += addresses[i];
        }
    }
    std::printf("[net] hosting on udp/%u; LAN addresses: %s\n", port, lan_text.c_str());
}

/// \brief The catalogue stem of a map path: "maps/cave.fpsmap" -> "cave".
std::string stemOfMapPath(std::string const& path) {
    return std::filesystem::path(path).stem().string();
}

/// \brief Whether `map` passes the slice-wars layout rule (what `/mode slice_wars` needs).
bool mapHostsSliceWars(GameMap const& map) { return !sliceWarsLayoutError(map).has_value(); }

/// \brief A bots-only world on `map` for the session's `roster`: the shape every server-side
///   rebuild (`/map`, `/restart`, `/mode`) hands GameHost::changeMap or GameServer::resetWorld.
WorldState botsOnlyWorld(GameMap const& map, MovementConstraint const& constraint,
                         std::mt19937& bot_rng, std::span<BotEntry const> roster,
                         NanosecondI64 spawn_hold) {
    WorldState world;
    world.rules.slice = Slice{};
    world.rules.constraint = constraint;
    for (PlayerState const& bot :
         spawnBots(map, world.rules.slice, constraint, bot_rng, roster, spawn_hold)) {
        world.agents.push_back(bot);
    }
    return world;
}

/// \brief Every body in `world` as a spawn reservation, so bots added mid-match keep clear of it.
std::vector<SpawnPoint> occupiedBy(WorldState const& world) {
    std::vector<SpawnPoint> occupied;
    for (PlayerState const& agent : world.agents) {
        occupied.push_back(SpawnPoint{
            static_cast<double>(toMillimeters(agent.live.body.position.x)),
            static_cast<double>(toMillimeters(agent.live.body.position.y)), agent.spawn.team_id});
    }
    return occupied;
}

/// \brief The roster entries a `/bot spawn` adds, ids still unset: its suit for every entry, or
///   rotatedBotSuit(i) when it named none.
std::vector<BotEntry> newBotEntries(SpawnBotsCommand const& command) {
    std::vector<BotEntry> entries;
    for (int index = 0; index < command.count; ++index) {
        entries.push_back(
            BotEntry{0, command.team,
                     command.suit.value_or(rotatedBotSuit(static_cast<std::size_t>(index)))});
    }
    return entries;
}

/// \brief The rules `/mode` applies: rulesFor(kind) with the configured friendly_fire and
///   flag_return_s kept, and overtime_min = ctf_overtime_min (GameConfig) when kind is k_ctf.
ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                std::int32_t ctf_overtime_min) {
    ModeRules rules = rulesFor(kind);
    rules.friendly_fire = configured.friendly_fire;
    rules.flag_return_s = configured.flag_return_s;
    if (kind == ModeKind::k_ctf) rules.overtime_min = ctf_overtime_min;
    return rules;
}

/// \brief `roster` with every entry's requested team resolved against `team_count`
///   (resolveBotTeam): the teams its bodies are placed on. The roster itself keeps the requested
///   teams.
std::vector<BotEntry> resolvedRoster(std::span<BotEntry const> roster, std::uint8_t team_count) {
    std::vector<BotEntry> resolved(roster.begin(), roster.end());
    for (BotEntry& entry : resolved) entry.team = resolveBotTeam(entry.team, team_count);
    return resolved;
}

/// \brief The config `bot_team` as a requested roster team, clamped to [0, k_max_teams].
std::uint8_t requestedBotTeam(int bot_team) {
    return static_cast<std::uint8_t>(std::clamp(bot_team, 0, static_cast<int>(k_max_teams)));
}

/// \brief The cap refusal line runChatCommand also uses, for a spawn cut short on execution.
std::string botLimitLine(std::size_t present) {
    return "bot limit is " + std::to_string(k_max_bots) + " (" + std::to_string(present) +
           " present)";
}

/// \brief `entries` cut to what still fits under k_max_bots beside `present` bots; true in
///   `*truncated` when any were dropped.
std::vector<BotEntry> withinBotCap(std::vector<BotEntry> entries, std::size_t present,
                                   bool* truncated) {
    std::size_t const room = present >= k_max_bots ? 0 : k_max_bots - present;
    *truncated = entries.size() > room;
    if (*truncated) entries.resize(room);
    return entries;
}

/// \brief The roster entry for `agent_id`, or end().
std::vector<BotEntry>::iterator rosterEntry(std::vector<BotEntry>* roster, std::uint64_t agent_id) {
    return std::ranges::find(*roster, agent_id, &BotEntry::agent_id);
}

/// \brief Everything a GameHost-backed session thread (dedicated or listen host) owns that a
///   server command may read or change.
struct HostCommandTarget {
    GameHost& host;
    std::vector<BotEntry>& roster;
    std::optional<GameMap>& owned_map;
    GameMap const*& active_map;
    std::string& map_stem;
    ModeRules& mode_rules;
    ModeRules const& configured_rules;
    std::int32_t ctf_overtime_min;
    MovementConstraint const& constraint;
    std::mt19937& bot_rng;
    NanosecondI64 spawn_hold;
    char const* log_tag;
    replay::RecordingSession& replay;
    replay::Fidelity replay_fidelity;
};

/// \brief What executing one command did that the calling thread must react to.
struct HostCommandOutcome {
    bool world_rebuilt = false;
    bool mode_changed = false;
    bool ego_forced = false;
    bool ego_spectated = false;
};

/// \brief Places `entries` against the host's current world and adds each as a bot, writing the
///   minted ids back and appending them to the roster.
void addRosterBots(HostCommandTarget& target, std::vector<BotEntry> entries) {
    std::vector<SpawnPoint> const occupied = occupiedBy(target.host.state());
    std::vector<PlayerState> const bodies =
        spawnBots(*target.active_map, Slice{}, target.constraint, target.bot_rng, entries,
                  target.spawn_hold, occupied);
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        entries[i].agent_id = target.host.addBot(bodies[i]);
        target.roster.push_back(entries[i]);
    }
}

/// \brief Rebuilds the bots-only world on the active map and restarts the match on it.
void rebuildOnActiveMap(HostCommandTarget& target) {
    target.host.changeMap(target.map_stem, *target.active_map,
                          botsOnlyWorld(*target.active_map, target.constraint, target.bot_rng,
                                        resolvedRoster(target.roster, target.mode_rules.team_count),
                                        target.spawn_hold));
}

/// \brief Executes one drained command against a GameHost session, then
///   refreshes GameHost::setCommandSessionFacts.
HostCommandOutcome executeHostCommand(HostCommandTarget& target, PendingCommand const& pending) {
    HostCommandOutcome outcome;
    std::visit(
        [&](auto const& command) {
            using Command = std::decay_t<decltype(command)>;
            if constexpr (std::is_same_v<Command, ChangeMapCommand>) {
                try {
                    GameMap new_map =
                        loadMap(platform::resolveRuntimePath(mapPathForStem(command.stem)));
                    target.owned_map = std::move(new_map);
                    target.active_map = &*target.owned_map;
                    target.map_stem = command.stem;
                    // ISSUE 26-11-03-14 Session executors' vote paths have no test
                    if (command.mode) {
                        target.mode_rules = rulesForCommandedMode(
                            *command.mode, target.configured_rules, target.ctf_overtime_min);
                        target.host.setModeRules(target.mode_rules);
                    }
                    rebuildOnActiveMap(target);
                    if (command.mode) {
                        target.host.resetTeamsForNewMode();
                        outcome.mode_changed = true;
                    }
                    outcome.world_rebuilt = true;
                    std::printf("[%s] map changed to %s\n", target.log_tag, command.stem.c_str());
                    beginReplayMap(target.replay, command.stem, target.log_tag);
                } catch (std::exception const& e) {
                    std::printf("[%s] map '%s' failed to load: %s\n", target.log_tag,
                                command.stem.c_str(), e.what());
                    std::array<std::string, 1> const line{"failed to load " + command.stem};
                    target.host.deliverPrivateChat(pending.from_agent, line);
                }
            } else if constexpr (std::is_same_v<Command, RestartCommand>) {
                rebuildOnActiveMap(target);
                outcome.world_rebuilt = true;
            } else if constexpr (std::is_same_v<Command, SetModeCommand>) {
                target.mode_rules = rulesForCommandedMode(command.kind, target.configured_rules,
                                                          target.ctf_overtime_min);
                target.host.setModeRules(target.mode_rules);
                rebuildOnActiveMap(target);
                target.host.resetTeamsForNewMode();
                outcome.world_rebuilt = true;
                outcome.mode_changed = true;
            } else if constexpr (std::is_same_v<Command, SpawnBotsCommand>) {
                bool truncated = false;
                std::size_t const present = target.roster.size();
                addRosterBots(target, withinBotCap(newBotEntries(command), present, &truncated));
                if (truncated) {
                    std::array<std::string, 1> const line{botLimitLine(present)};
                    target.host.deliverPrivateChat(pending.from_agent, line);
                }
            } else if constexpr (std::is_same_v<Command, KickCommand>) {
                if (target.host.kickAgent(command.agent_id)) {
                    auto const entry = rosterEntry(&target.roster, command.agent_id);
                    if (entry != target.roster.end()) target.roster.erase(entry);
                }
            } else if constexpr (std::is_same_v<Command, SpectateCommand>) {
                outcome.ego_forced = target.host.forceSpectate(command.agent_id) &&
                                     command.agent_id == k_ego_agent_id;
                outcome.ego_spectated = outcome.ego_forced;
            } else if constexpr (std::is_same_v<Command, MoveTeamCommand>) {
                auto const entry = rosterEntry(&target.roster, command.agent_id);
                if (entry == target.roster.end()) {
                    outcome.ego_forced = target.host.forceTeam(command.agent_id, command.team) &&
                                         command.agent_id == k_ego_agent_id;
                } else {
                    suit::SuitType const suit = entry->suit;
                    target.roster.erase(entry);
                    (void)target.host.kickAgent(command.agent_id);
                    addRosterBots(target, {BotEntry{0, command.team, suit}});
                }
            } else if constexpr (std::is_same_v<Command, RecordCommand>) {
                std::string line;
                if (command.action == RecordCommand::Action::k_start) {
                    try {
                        line = "recording to " +
                               target.replay.start(command.fidelity, nowUnixSeconds());
                    } catch (std::exception const& e) {
                        line = std::string("recording failed: ") + e.what();
                    }
                } else if (std::optional<std::string> const saved = target.replay.stop()) {
                    line = "saved " + *saved;
                }
                if (!line.empty()) {
                    std::printf("[%s] %s\n", target.log_tag, line.c_str());
                    std::array<std::string, 1> const lines{sanitizeChatText(line)};
                    target.host.deliverPrivateChat(pending.from_agent, lines);
                }
            } else if constexpr (std::is_same_v<Command, ForfeitCommand>) {
                std::ignore = target.host.requestForfeit(command.agent_id);
            } else if constexpr (std::is_same_v<Command, ReadyCommand>) {
                target.host.toggleReady(command.agent_id);
            } else if constexpr (std::is_same_v<Command, ForceReadyCommand>) {
                target.host.forceReady(command.agent_id);
            }
        },
        pending.command);
    target.host.setCommandSessionFacts(target.roster.size(), mapHostsSliceWars(*target.active_map));
    target.host.setRecordingStatus(target.replay.status().recording, target.replay_fidelity);
    return outcome;
}
}  // namespace

void runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port,
                        MovementConstraint session_constraint, ModeRules mode_rules,
                        std::int32_t ctf_overtime_min, double respawn_delay_s,
                        double spawn_reservation_distance_m, int bots, int bot_team,
                        bool upnp_enabled) {
    NanosecondI64 const spawn_hold = spawnHoldFromDelay(respawn_delay_s);
    UdpChannel link(port);
    link.setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
    link.setLogNewPeers(true);
    printHostingBanner(port);
    app::HostPortMapping const port_mapping(upnp_enabled, port);
    std::printf("[serve] '%s' on udp/%u -- map %s, max %d players, %s (Ctrl-C stops)\n",
                serve_settings.server_name.c_str(), port, serve_settings.map_name.c_str(),
                serve_settings.max_players,
                session_constraint.clamped() ? "clamped (y0)" : "unclamped");

    // The PURE server world: no ego -- just the bots, so a joiner has
    // something on the field. The session constraint (announced to joiners)
    // decides whether that world clamps to the shared slice or runs free.
    std::mt19937 bot_rng(0xB0715EEDu);
    WorldState world;
    world.rules.slice = Slice{};
    world.rules.constraint = session_constraint;
    std::vector<BotEntry> bot_roster =
        seedBotRoster(bots, requestedBotTeam(bot_team), k_ego_agent_id + 1);
    for (PlayerState const& bot :
         spawnBots(*map, world.rules.slice, session_constraint, bot_rng,
                   resolvedRoster(bot_roster, mode_rules.team_count), spawn_hold)) {
        world.agents.push_back(bot);
    }

    constexpr std::size_t k_history_capacity = 256;
    constexpr int k_snapshot_period_ticks = 100 / k_snapshot_hz;
    // A /map command's new copy: GameHost::changeMap replaces its OWN GameServer's map, but
    // spawn_factory (below) and every future spawnBots call on this thread must place bodies
    // against the CURRENT map too -- see runHostThread's identical active_map/owned_map pair.
    std::optional<GameMap> owned_map;
    GameMap const* active_map = map;
    auto spawn_factory = [&active_map, respawn_delay_s](Loadout const& loadout, double x,
                                                        double y) {
        return makeSpawnState(*active_map, x, y, loadout, spawnHoldFromDelay(respawn_delay_s));
    };
    GameHost host(*map, std::move(world), &link, spawn_factory, k_history_capacity,
                  k_snapshot_period_ticks);
    host.setModeRules(mode_rules);  // the served match's rules, before the first tick
    host.setRespawnDelay(respawn_delay_s);
    host.setSpawnReservationDistance(spawn_reservation_distance_m);
    host.setSliceViewAllowed(serve_settings.slice_view_allowed);
    host.configureServerInfo(serve_settings.server_name, serve_settings.map_name,
                             serve_settings.max_players, /*local_player_is_playing=*/false);
    host.setMapCatalog(discoverMapCatalog(platform::resolveRuntimePath("maps")));
    host.setCommandSessionFacts(bot_roster.size(), mapHostsSliceWars(*map));
    std::string map_stem = stemOfMapPath(serve_settings.map_name);
    ModeRules const configured_rules = mode_rules;
    replay::Settings replay_settings = serve_settings.replay;
    replay_settings.ring = false;
    replay::RecordingSession replay(replay::Role::k_server, replay_settings);
    host.setRecordFeed(true);
    if (replay_settings.record_on_start) {
        std::printf("[serve] recording replays to %s (%s)\n",
                    replay_settings.directory.string().c_str(),
                    std::string(replay::fidelityName(replay_settings.fidelity)).c_str());
    }
    beginReplayMap(replay, map_stem, "serve");
    host.setRecordingStatus(replay.status().recording, replay_settings.fidelity);
    HostCommandTarget command_target{host,
                                     bot_roster,
                                     owned_map,
                                     active_map,
                                     map_stem,
                                     mode_rules,
                                     configured_rules,
                                     ctf_overtime_min,
                                     session_constraint,
                                     bot_rng,
                                     spawn_hold,
                                     "serve",
                                     replay,
                                     replay_settings.fidelity};
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                           [&host] { return encodeServerInfo(host.serverInfo()); });
    // The minimap watch queries (browser panel, out-of-band like server info above): the terrain
    // shading never changes mid-map, so it is built and pre-encoded ONCE here, never per query;
    // the overview itself reads the host's live authoritative world on every query.
    OverviewTerrain const overview_terrain =
        buildOverviewTerrain(*map, k_overview_terrain_cells, k_overview_terrain_cells);
    std::vector<std::byte> const overview_terrain_bytes = encodeOverviewTerrain(overview_terrain);
    link.setQueryResponder(
        static_cast<std::uint8_t>(MessageType::k_overview_request), [&host, map] {
            return encodeOverview(buildOverviewFrame(host.state(), *map, std::nullopt));
        });
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_overview_terrain_request),
                           [&overview_terrain_bytes] { return overview_terrain_bytes; });

    std::vector<std::uint64_t> served_ids;
    auto next_tick = std::chrono::steady_clock::now();
    while (true) {
        host.poll();
        host.tick();
        replay.serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed(),
                          host.presentation());
        for (PendingCommand const& pending : host.takePendingCommands()) {
            (void)executeHostCommand(command_target, pending);
        }
        std::vector<std::uint64_t> const ids = host.clientIds();
        if (ids != served_ids) {
            for (std::uint64_t const id : ids) {
                if (std::find(served_ids.begin(), served_ids.end(), id) == served_ids.end()) {
                    std::printf("[serve] player joined (agent %llu) -- %zu playing\n",
                                static_cast<unsigned long long>(id), ids.size());
                }
            }
            for (std::uint64_t const id : served_ids) {
                if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
                    std::printf("[serve] player left (agent %llu) -- %zu playing\n",
                                static_cast<unsigned long long>(id), ids.size());
                }
            }
            served_ids = ids;
        }
        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

SpawnRequestData spawnRequestFor(RespawnRequest const& respawn, bool clamped) {
    SpawnRequestData request;
    request.loadout = respawn.loadout;
    request.x_mm = toMillimeters(respawn.initial_state.live.body.position.x);
    request.y_mm = clamped ? 0 : toMillimeters(respawn.initial_state.live.body.position.y);
    request.dir_x_milli = static_cast<std::int32_t>(std::lround(respawn.direction.x * 1000.0));
    request.dir_y_milli = static_cast<std::int32_t>(std::lround(respawn.direction.y * 1000.0));
    request.reserve_only = respawn.reserve_only;
    request.hold_until_release = respawn.hold_until_release;
    return request;
}

bool worldHasAgent(WorldState const& world, std::uint64_t agent_id) {
    return std::any_of(world.agents.begin(), world.agents.end(),
                       [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
}

// The spawn decision the ladder's promotion leaves to the client (app/
// duel_spawn.hpp), from the state each session path already holds.
// `has_confirmed_spawn` is whether the join funnel has EVER produced a real
// spawn this session (see DuelSpawnState) -- the caller passes whether it
// holds an actual funnel-confirmed spawn to replay, not just any default.
ui::DuelSpawnState duelSpawnState(MatchStateData const& state, std::uint8_t local_team,
                                  bool has_body, bool has_confirmed_spawn) {
    return ui::DuelSpawnState{rulesFor(state.mode).life == LifeKind::k_round_based,
                              local_team,
                              has_body,
                              state.phase,
                              state.round_index,
                              has_confirmed_spawn};
}

// The PREDICTED-path sound producer: turns observed world changes into sound
// events by DIFFING (a newly-seen projectile id => a fire; a newly-seen
// explosion => an explosion). This idempotent seen-set is what a predicted
// client needs -- reconciliation replays stepWorld many times, so consuming its
// events directly would re-fire a sound per replay; the seen-set collapses
// those. (Authoritative, once-per-tick paths consume GameServer/GameHost
// events() directly instead -- see authoritativeEventSounds.) `origin` tags local
// (predicted own action) vs remote (server-confirmed); `play_at_ns` is when the
// tone should play. Bounded so the seen-sets can't grow forever; reset() on a
// world reset (respawn/rejoin).
class SoundDiffer {
   public:
    void emit(std::vector<ProjectileState> const& projectiles,
              std::vector<Explosion> const& explosions, std::vector<PlayerState> const& agents,
              SoundOrigin origin, std::int64_t play_at_ns, std::int64_t epoch_ns,
              SoundQueue* queue) {
        ShotCueFilter shots;
        for (ProjectileState const& p : projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
            if (m_seen_projectiles.insert(p.spawn.id).second &&
                shots.admits(p.spawn.weapon, p.spawn.owner, p.spawn.spawn_timestamp)) {
                queue->push(SoundEvent{.kind = SoundKind::k_fire,
                                       .origin = origin,
                                       .weapon = p.spawn.weapon,
                                       .source_id = p.spawn.owner,
                                       .source_position = toSoundVec3(p.live.position),
                                       .source_velocity = ownerVelocity(agents, p.spawn.owner),
                                       .play_at_ns = play_at_ns,
                                       .tape_epoch_ns = epoch_ns});
            }
        }
        for (Explosion const& e : explosions) {
            std::int64_t const key = toNanos(e.spawn_timestamp) * 31 + toMillimeters(e.position.x);
            if (m_seen_explosions.insert(key).second) {
                queue->push(SoundEvent{.kind = SoundKind::k_explosion,
                                       .origin = origin,
                                       .weapon = e.source_weapon,
                                       .source_position = toSoundVec3(e.position),
                                       .play_at_ns = play_at_ns,
                                       .tape_epoch_ns = epoch_ns});
            }
        }
        if (m_seen_projectiles.size() > 4096) m_seen_projectiles.clear();
        if (m_seen_explosions.size() > 4096) m_seen_explosions.clear();
    }
    void reset() {
        m_seen_projectiles.clear();
        m_seen_explosions.clear();
    }

   private:
    std::unordered_set<std::uint64_t> m_seen_projectiles;
    std::unordered_set<std::int64_t> m_seen_explosions;
};

WorldInput heldInputForEgo(std::span<PlayerState const> agents, std::uint64_t ego_agent_id,
                           PlayerInputState const& ego_input) {
    WorldInput input;
    input.agent_inputs.reserve(agents.size());
    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == ego_agent_id) {
            input.agent_inputs.push_back(ego_input);
            continue;
        }
        input.agent_inputs.push_back(PlayerInputState{});
    }
    return input;
}

std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled) {
    std::vector<PredictedExplosion> out;
    if (world.projectiles.empty()) return out;  // nothing aloft: skip the whole sim
    for (int offset = 1; offset <= lookahead_ticks; ++offset) {
        WorldStepEvents events;
        world = stepWorld(world, held_input, map, /*timing_out=*/nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (already_scheduled->insert(e.projectile_id).second) {
                out.push_back(PredictedExplosion{e.projectile_id, offset, e.weapon, e.position});
            }
        }
    }
    return out;
}

// A mine's own alert cue is a double beep 120ms apart (two events with play_at_ns offset by 120
// ms); an armed cue is a single beep. Shared by every sound-producing path (host/local, once per
// tick; a joined client, once per applied snapshot) so the two-event shape lives in exactly one
// place.
constexpr std::int64_t k_mine_alert_double_beep_gap_ns = 120'000'000;
void pushMineSoundCues(std::vector<MineSoundCueOut> const& cues, SoundOrigin origin,
                       std::int64_t play_at_ns, std::int64_t epoch_ns, SoundQueue* queue) {
    for (MineSoundCueOut const& cue : cues) {
        SoundVec3 const position = toSoundVec3(cue.position);
        if (cue.cue == MineSoundCue::k_armed) {
            queue->push(SoundEvent{.kind = SoundKind::k_mine_armed,
                                   .origin = origin,
                                   .weapon = weapon::WeaponType::k_none,
                                   .source_position = position,
                                   .play_at_ns = play_at_ns,
                                   .tape_epoch_ns = epoch_ns});
        } else {
            queue->push(SoundEvent{.kind = SoundKind::k_mine_alert,
                                   .origin = origin,
                                   .weapon = weapon::WeaponType::k_none,
                                   .source_position = position,
                                   .play_at_ns = play_at_ns,
                                   .tape_epoch_ns = epoch_ns});
            queue->push(SoundEvent{.kind = SoundKind::k_mine_alert,
                                   .origin = origin,
                                   .weapon = weapon::WeaponType::k_none,
                                   .source_position = position,
                                   .play_at_ns = play_at_ns + k_mine_alert_double_beep_gap_ns,
                                   .tape_epoch_ns = epoch_ns});
        }
    }
}

bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id) {
    return event.source_owner == local_agent_id && event.target_agent != event.source_owner &&
           event.amount > 0;
}

// Scans this tick's damage events for one confirming the local player's own
// shot landed, and publishes it as the hit-marker timestamp. A no-op tick
// simply leaves the buffer holding its last value (SnapshotBuffer::read()
// always returns *something*; the render thread ages it out by hit_at_ns).
/// \brief The authoritative paths' feedback and announcer cues of one tick, pushed to `queue`:
///   the hit duo (authoritativeHitSounds), the ego's hurt/crash cue (damageTakenBy with the ego's
///   shield + armor after the tick, 0 when it was pruned) and, per match event, its flagCueFor cue
///   and its killSoundEvents (local agent k_ego_agent_id, victims placed from `last_positions`),
///   all at `now_ns` under `epoch_ns`. Then `world`'s agent positions are observed into
///   `last_positions`, so a victim pruned on a later tick is still placed.
/// \pre last_positions and queue are non-null.
void pushAuthoritativeFeedback(WorldStepEvents const& events, WorldState const& world,
                               std::vector<MatchEventData> const& match_events, std::int64_t now_ns,
                               std::int64_t epoch_ns,
                               std::map<std::uint64_t, SoundVec3>* last_positions,
                               SoundQueue* queue) {
    for (SoundEvent const& event :
         authoritativeHitSounds(events, k_ego_agent_id, now_ns, epoch_ns)) {
        queue->push(event);
    }
    std::int32_t pool_after = 0;
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == k_ego_agent_id)
            pool_after = agent.live.vitals.shield + agent.live.vitals.armor;
    }
    if (std::optional<DamageTakenData> const taken =
            damageTakenBy(events, k_ego_agent_id, pool_after)) {
        queue->push(hurtSoundEvent(*taken, now_ns, epoch_ns));
    }
    for (MatchEventData const& match_event : match_events) {
        if (std::optional<SoundKind> const cue = flagCueFor(match_event)) {
            queue->push(SoundEvent{.kind = *cue, .play_at_ns = now_ns, .tape_epoch_ns = epoch_ns});
        }
        for (SoundEvent const& event :
             killSoundEvents(match_event, k_ego_agent_id, *last_positions, now_ns, epoch_ns)) {
            queue->push(event);
        }
    }
    observeAgentPositions(world.agents, last_positions);
}

void publishHitConfirmation(WorldStepEvents const& events, std::uint64_t local_agent_id,
                            std::int64_t now_ns, SessionViewBuilder* session_view) {
    for (DamageEvent const& e : events.damage) {
        if (isLocalConfirmedHit(e, local_agent_id)) {
            session_view->setHit(HitConfirmation{true, now_ns});
            return;
        }
    }
}

// The authoritative-path sound step: the look-ahead explosion lead, this tick's
// own events, and a prune of the dedup set -- shared by the local non-networked
// and host loops (their world is truth, sounds local-origin). `held_ego_input`
// is coasted forward for the ego -- matched by k_ego_agent_id, not by position,
// so the look-ahead copy applies it to the ego's own body even when a bot or a
// joiner sits ahead of it in `world.agents` -- with every other agent getting
// default input.
void produceAuthoritativeSounds(WorldState const& world, WorldStepEvents const& events,
                                PlayerInputState const& held_ego_input, GameMap const& map,
                                std::int64_t now_ns, std::int64_t epoch_ns,
                                std::unordered_set<std::uint64_t>* scheduled_explosions,
                                SoundQueue* queue) {
    WorldInput const held = heldInputForEgo(world.agents, k_ego_agent_id, held_ego_input);
    for (PredictedExplosion const& pe :
         lookAheadExplosions(world, held, map, k_lookahead_ticks, scheduled_explosions)) {
        // A mispredicted lead (the projectile is later deflected and never
        // detonates) still plays its pre-scheduled sound -- an accepted rare
        // mistimed blip, never a sim effect.
        queue->push(
            SoundEvent{.kind = SoundKind::k_explosion,
                       .origin = SoundOrigin::k_local,
                       .weapon = pe.weapon,
                       .source_position = toSoundVec3(pe.position),
                       .play_at_ns = now_ns + static_cast<std::int64_t>(pe.ticks_ahead) * k_tick_ns,
                       .tape_epoch_ns = epoch_ns});
    }
    for (SoundEvent const& event :
         authoritativeEventSounds(events, world.agents, now_ns, epoch_ns, scheduled_explosions)) {
        queue->push(event);
    }
    // Prune the dedup set to ids still aloft, so a mispredicted (deflected,
    // never-detonating) projectile's marker eventually clears.
    if (!scheduled_explosions->empty()) {
        std::unordered_set<std::uint64_t> aloft;
        for (ProjectileState const& p : world.projectiles) aloft.insert(p.spawn.id);
        std::erase_if(*scheduled_explosions,
                      [&](std::uint64_t id) { return aloft.count(id) == 0; });
    }
}

/// \brief An opaque identity colour from 0-255 int channels (each cast to a byte).
static Color identityColor(int red, int green, int blue) {
    return Color{static_cast<std::uint8_t>(red), static_cast<std::uint8_t>(green),
                 static_cast<std::uint8_t>(blue), 255};
}

/// \brief `identity` (int 0-255 channels) as the `AgentIdentity` of `agent_id`: name, both
///   colours (each channel cast to a byte, alpha 255) and uid. Shared by every site that hands an
///   identity to GameHost::setLocalIdentity, encodePlayerInfo or the roster.
static AgentIdentity toAgentIdentity(PlayerIdentity const& identity, std::uint64_t agent_id) {
    return AgentIdentity{agent_id, identity.name,
                         identityColor(identity.color_r, identity.color_g, identity.color_b),
                         identityColor(identity.effect_r, identity.effect_g, identity.effect_b),
                         identity.uid};
}

// Render-side scoreboard rows from the authoritative server's stats map. Every
// known id keeps a row (spectators included -- the row is also how a pure
// client learns its own team); the scoreboard drops the spectators on draw.
static std::vector<PlayerScore> scoresFromServer(GameServer const& server) {
    std::vector<PlayerScore> out;
    out.reserve(server.stats().size());
    ScoreWeights const weights = scoreWeightsFor(server.modeRules().scoring);
    for (auto const& [id, s] : server.stats()) {
        std::int64_t const score =
            scoreFor(s.kills, s.damage_dealt, s.captures, s.returns, weights);
        out.push_back(PlayerScore{id, s.kills, s.deaths, s.damage_dealt, s.damage_taken,
                                  s.top_speed_mm_s, s.captures, s.returns, score, server.teamOf(id),
                                  server.nameOf(id), server.isPresent(id)});
    }
    return out;
}

// ISSUE 26-08-04-07 Simulated-ping local mode lacks the reliable event channel
// ISSUE 26-09-30-43 Local-play recording, /record reply tests and file start order
void runPhysicsThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                      SnapshotBuffer<SessionView>* session_view_buffer,
                      SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      SnapshotBuffer<IdentityRequest>* identity_buffer,
                      SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                      SnapshotBuffer<TeamRequest>* team_buffer,
                      SnapshotBuffer<SuicideRequest>* suicide_buffer,
                      SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                      SoundSceneQueue* scene_queue, GameMap const* map, std::string map_name,
                      PlayerState initial_state, Slice initial_slice, PlayerIdentity local_identity,
                      ModeRules mode_rules, std::int32_t ctf_overtime_min, double respawn_delay_s,
                      int bots, int bot_team, tutorial::TutorialChannels tutorial,
                      SnapshotBuffer<app::TimeScale> const* time_scale_buffer,
                      SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                      profile::ThreadProfile* profile,
                      SnapshotBuffer<VoiceRequest> const* voice_buffer) {
    SessionViewBuilder session_view;
    NanosecondI64 const bot_spawn_hold = spawnHoldFromDelay(respawn_delay_s);
    // A /map command's new copy: GameServer::resetWorld replaces its OWN map, but this thread's
    // own bot placement/sound production must read the CURRENT one too.
    std::optional<GameMap> owned_map;
    GameMap const* active_map = map;
    MapCatalog const map_catalog = discoverMapCatalog(platform::resolveRuntimePath("maps"));
    session_view.setSession(SessionInfo{false, respawn_delay_s, 0.0, map_name},
                            mode_rules.team_count);
    std::string loaded_map_name = std::move(map_name);
    // Single-player: the only named player is the ego; bots derive their tags
    // render-side. Re-published below whenever identity_buffer changes (a
    // config-menu edit), so name/color apply live with no restart.
    auto const publish_local_tag = [&] {
        std::vector<AgentIdentity> tags = {toAgentIdentity(local_identity, k_ego_agent_id)};
        if (tutorial.director != nullptr) {
            std::vector<AgentIdentity> const tutorial_tags = tutorial.director->rosterIdentities();
            tags.insert(tags.end(), tutorial_tags.begin(), tutorial_tags.end());
        }
        session_view.setRoster(tags);
    };
    publish_local_tag();
    // Fixed seed so the bot layout is deterministic per session (the whole
    // sim is deterministic); re-drawn on each respawn.
    std::mt19937 bot_rng(0xB0715EEDu);
    std::vector<BotEntry> bot_roster =
        seedBotRoster(bots, requestedBotTeam(bot_team), k_ego_agent_id + 1);
    ModeRules const configured_rules = mode_rules;
    std::uint32_t forced_team_moves = 0;
    std::uint32_t mode_changes = 0;
    // Listen-server: the app hosts the authoritative GameServer (the same
    // stepWorld kernel a networked server runs). The world is pre-composed with
    // the host ego (k_ego_agent_id) + bots.
    //
    // With k_simulated_ping_ms == 0 the host renders the server's authoritative
    // state directly (zero latency, no prediction). With it > 0 we instead run
    // the *remote-client* path locally: a GameClient predicts the ego forward
    // and reconciles against the server's snapshots, which travel a LoopbackLink
    // carrying the configured latency -- exactly the code a networked client
    // runs, so a single machine can playtest prediction + correction.
    constexpr std::size_t k_history_capacity = 256;
    constexpr int k_latency_ticks =
        k_simulated_ping_ms / 2 / static_cast<int>(k_tick_ns / 1'000'000);  // one-way, in ticks
    constexpr int k_snapshot_period_ticks = 100 / k_snapshot_hz;
    constexpr bool k_networked = k_simulated_ping_ms > 0;
    // The client predicts this many ticks ahead of the server, so an input
    // tagged for tick T is on the server's side before the server produces T
    // (one-way latency + one tick of margin). Ramped up over the first loops
    // (bounded predict steps below), not jumped in one burst.
    // ISSUE 26-07-06-00 Sub-tick fire offsets and late-input client lead
    constexpr int k_client_lead_ticks = k_latency_ticks + 1;
    // The simulated path's round-trip is a known constant, not something to
    // measure -- publish it once for the HUD; unavailable when not networked
    // (renders as "local").
    session_view.setPing(NetworkPing{k_networked, static_cast<double>(k_simulated_ping_ms)});

    // The session always STARTS clamped to initial_slice (session_constraint below is declared
    // clampedTo(initial_slice) too) -- matched here explicitly since it is not yet in scope.
    GameServer server(
        *active_map,
        makeWorld(initial_state, initial_slice, clampedTo(initial_slice), *active_map, bot_rng,
                  resolvedRoster(bot_roster, mode_rules.team_count), bot_spawn_hold),
        k_history_capacity);
    server.setModeRules(mode_rules);
    // The scoreboard's server-owned name for the ego -- set once here (unlike the host thread's
    // setLocalIdentity, which re-sets it on every live identity edit too); local play has no
    // other client to disagree with it.
    server.setAgentName(k_ego_agent_id, local_identity.name);
    // Every session joins bodiless: makeWorld's ego is removed again right
    // here, and the app's join funnel (team -> loadout -> spawn) is what builds
    // the first body. Nothing else may.
    server.assignSpectator(k_ego_agent_id);
    std::uint64_t last_processed_request_id = 0;
    // The session's current movement mode, driven by the constraint_buffer
    // channel below and re-pointed by each accepted respawn. Starts clamped to
    // the initial slice until the app requests otherwise.
    MovementConstraint session_constraint = clampedTo(initial_slice);
    std::uint64_t last_constraint_request_id = 0;
    std::uint64_t last_identity_request_id = 0;
    std::uint64_t last_team_request_id = 0;
    std::uint64_t last_suicide_request_id = 0;
    std::uint64_t last_spawn_release_request_id = 0;
    app::LocalDeathTracker local_death;
    // The ego's accepted team, mirrored from the server: the session's own
    // read of the choice (and the spectator sentinel) between ticks. Starts
    // spectating: a session has no body until the join funnel picks a team.
    std::uint8_t session_team = k_spectator_team;
    // Whether the CURRENT spectator sentinel was asked for (a TeamRequest with
    // spectate=true) rather than just never-yet-replaced -- the bit
    // session_team alone cannot carry, since a fresh join and a deliberate
    // watch both sit on k_spectator_team. Feeds the BodilessKind this thread
    // publishes (see current_bodiless_kind below).
    bool watching_by_choice = false;
    auto const current_bodiless_kind = [&] {
        return session_team == k_spectator_team && watching_by_choice ? ui::BodilessKind::k_watching
                                                                      : ui::BodilessKind::k_owed;
    };
    std::uint64_t last_chat_request_id = 0;
    std::uint64_t last_voice_request_id = 0;
    std::vector<PendingCommand> pending_commands;
    std::deque<ChatLineTag> chat_ring;           // what the overlay shows (see publishChatLine)
    std::deque<MatchEventTag> match_event_ring;  // what the banner overlay shows
    // A round-based ladder promotes into a duelist slot without building a
    // body: this asks the server for one, once per promotion -- but only ever
    // a REPLAY of a spawn the funnel already confirmed (unset means "never
    // yet", which is why this is optional rather than defaulting to
    // initial_state: a placeholder default would let the ladder's own queue
    // bookkeeping auto-spawn a session that never walked the funnel at all).
    ui::DuelSpawnIntent spawn_intent;
    std::optional<PlayerState> last_spawn_state;

    // Only constructed in networked mode; sit empty otherwise.
    std::optional<LoopbackLink> link;
    std::optional<GameClient> client;
    std::int64_t last_applied_snapshot_ns = -1;
    std::int64_t target_client_ns = 0;  // the predicted tick the client paces toward
    CorrectionSmoother smoother;
    // Single machine: the rendered world is this machine's own truth, so all
    // its fire/explosion sounds are local-origin.
    SoundDiffer sound_differ;
    // Mines are never predicted separately from the server's own world (unlike projectiles/
    // explosions above): the SAME server state feeds this regardless of k_networked, once per
    // tick.
    MineSoundEdges mine_sound_edges;
    // Every agent's last observed position, where a k_kill's death cue is placed.
    std::map<std::uint64_t, SoundVec3> kill_positions;
    std::int64_t const sound_epoch_ns = nowNs();
    // Projectile ids whose explosion sound the look-ahead already scheduled --
    // dedups it against the authoritative detonation (non-networked path only).
    std::unordered_set<std::uint64_t> scheduled_explosions;
    auto rebuild_client = [&] {
        LinkConditions conditions;
        conditions.latency_ticks = k_latency_ticks;
        link.emplace(conditions);
        std::uint64_t const next_action_seq = client ? client->nextActionSeq() : 1;
        client.emplace(*active_map, k_ego_agent_id, server.state(), k_history_capacity,
                       next_action_seq);
        // The predicting ego authors its actions; the in-process server applies them.
        server.setAuthored(k_ego_agent_id);
        // The fresh predicted client inherits the session's movement mode --
        // snapshots can't carry it (see GameClient's constraint-override
        // landmine), so the sticky override is how it survives every
        // reconcile.
        client->setConstraintOverride(session_constraint);
        last_applied_snapshot_ns = -1;
        target_client_ns = toNanos(server.state().tick) + k_client_lead_ticks * k_tick_ns;
        smoother.reset();
        sound_differ.reset();
    };
    if (k_networked) rebuild_client();

    // What the render thread sees: the predicted client world when networked,
    // else the authoritative server world.
    auto rendered_world = [&]() -> WorldState const& {
        return k_networked ? client->state() : server.state();
    };
    // The presentation of rendered_world(): the predicting client's or the server's fold.
    auto rendered_presentation = [&]() -> WorldPresentation const& {
        return k_networked ? client->presentation() : server.presentation();
    };
    session_view.setWorld(rendered_world(), k_ego_agent_id, Vec3i{}, current_bodiless_kind(),
                          session_team);
    session_view.setPresentation(rendered_presentation());
    session_view.publish(session_view_buffer);

    auto const local_server_line = [&](std::string text) {
        publishChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all, std::move(text)},
                        nowNs(), &chat_ring, &session_view);
    };
    auto const rebuild_local_world = [&] {
        server.resetWorld(
            *active_map,
            botsOnlyWorld(*active_map, session_constraint, bot_rng,
                          resolvedRoster(bot_roster, mode_rules.team_count), bot_spawn_hold));
        session_view.resetRounds();
        session_view.clearMatchSummaries();
        scheduled_explosions.clear();
        kill_positions.clear();
        if (k_networked) rebuild_client();
        session_view.setWorld(rendered_world(), k_ego_agent_id, Vec3i{}, current_bodiless_kind(),
                              session_team);
        session_view.setPresentation(rendered_presentation());
        session_view.setSession(
            SessionInfo{!session_constraint.clamped(), respawn_delay_s, 0.0, loaded_map_name},
            mode_rules.team_count);
    };
    auto const add_local_bots = [&](std::vector<BotEntry> entries) {
        std::vector<PlayerState> const bodies =
            spawnBots(*active_map, Slice{}, session_constraint, bot_rng, entries, bot_spawn_hold,
                      occupiedBy(server.state()));
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            entries[i].agent_id = server.addAgent(bodies[i]);
            if (entries[i].team != 0) (void)server.assignTeam(entries[i].agent_id, entries[i].team);
            bot_roster.push_back(entries[i]);
        }
    };
    auto const force_local_move = [&](std::string line) {
        session_team = server.teamOf(k_ego_agent_id);
        session_view.setForcedTeamMoves(++forced_team_moves);
        local_server_line(std::move(line));
    };
    auto const execute_local_command = [&](ServerCommand const& server_command) {
        std::visit(
            [&](auto const& command) {
                using Command = std::decay_t<decltype(command)>;
                if constexpr (std::is_same_v<Command, ChangeMapCommand>) {
                    try {
                        GameMap new_map =
                            loadMap(platform::resolveRuntimePath(mapPathForStem(command.stem)));
                        owned_map = std::move(new_map);
                        active_map = &*owned_map;
                        loaded_map_name = mapPathForStem(command.stem);
                        if (command.mode) {
                            mode_rules = rulesForCommandedMode(*command.mode, configured_rules,
                                                               ctf_overtime_min);
                            server.setModeRules(mode_rules);
                            server.assignSpectator(k_ego_agent_id);
                            session_team = k_spectator_team;
                            watching_by_choice = false;
                            session_view.setModeChanges(++mode_changes);
                        }
                        rebuild_local_world();
                        std::printf("[session] map changed to %s\n", command.stem.c_str());
                    } catch (std::exception const& e) {
                        local_server_line("failed to load " + command.stem + ": " + e.what());
                    }
                } else if constexpr (std::is_same_v<Command, RestartCommand>) {
                    rebuild_local_world();
                } else if constexpr (std::is_same_v<Command, SetModeCommand>) {
                    mode_rules =
                        rulesForCommandedMode(command.kind, configured_rules, ctf_overtime_min);
                    server.setModeRules(mode_rules);
                    server.assignSpectator(k_ego_agent_id);
                    session_team = k_spectator_team;
                    watching_by_choice = false;
                    session_view.setModeChanges(++mode_changes);
                    rebuild_local_world();
                } else if constexpr (std::is_same_v<Command, SpawnBotsCommand>) {
                    bool truncated = false;
                    std::size_t const present = bot_roster.size();
                    add_local_bots(withinBotCap(newBotEntries(command), present, &truncated));
                    if (truncated) local_server_line(botLimitLine(present));
                } else if constexpr (std::is_same_v<Command, KickCommand>) {
                    auto const entry = rosterEntry(&bot_roster, command.agent_id);
                    if (command.agent_id != k_ego_agent_id && entry != bot_roster.end()) {
                        server.removeAgent(command.agent_id);
                        bot_roster.erase(entry);
                    }
                } else if constexpr (std::is_same_v<Command, SpectateCommand>) {
                    if (command.agent_id == k_ego_agent_id) {
                        server.assignSpectator(k_ego_agent_id);
                        watching_by_choice = true;
                        force_local_move("you were moved to spectators");
                    }
                } else if constexpr (std::is_same_v<Command, MoveTeamCommand>) {
                    auto const entry = rosterEntry(&bot_roster, command.agent_id);
                    if (entry != bot_roster.end()) {
                        suit::SuitType const suit = entry->suit;
                        bot_roster.erase(entry);
                        server.removeAgent(command.agent_id);
                        add_local_bots({BotEntry{0, command.team, suit}});
                    } else if (command.agent_id == k_ego_agent_id &&
                               server.assignTeam(k_ego_agent_id, command.team)) {
                        watching_by_choice = false;
                        force_local_move("you were moved to " + teamDisplayName(command.team));
                    }
                } else if constexpr (std::is_same_v<Command, ForfeitCommand>) {
                    if (!server.forfeit(command.agent_id)) {
                        local_server_line(std::string(k_forfeit_refused_line));
                    }
                }
            },
            server_command);
    };

    auto next_tick = std::chrono::steady_clock::now();
    auto last_warn_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    app::TimeScale previous_time_scale{};
    bool loops_silenced_for_pause = false;
    app::ProfileInstall const profile_install(profile);
    app::LiveProfilePublisher profile_publisher;
    // ISSUE 26-10-21-06 Live profile publishing: first paused publish, profiler cost inside scopes
    std::shared_ptr<profile::LiveProfile const> paused_published_profile;
    while (!stop_token.stop_requested()) {
        std::optional<profile::FrameScope> frame_scope;
        frame_scope.emplace();
        std::optional<profile::Scope> requests_scope;
        requests_scope.emplace("session.requests");
        app::TimeScale const time_scale =
            time_scale_buffer == nullptr ? app::TimeScale{} : time_scale_buffer->read();
        if (time_scale != previous_time_scale) {
            next_tick = std::chrono::steady_clock::now();
            previous_time_scale = time_scale;
        }
        if (time_scale.paused) {
            if (!loops_silenced_for_pause) {
                scene_queue->publish(SoundScene{TapeState{0.0, sound_epoch_ns}, nowNs(), {}});
                loops_silenced_for_pause = true;
            }
            requests_scope.reset();
            frame_scope.reset();
            std::shared_ptr<profile::LiveProfile const> paused_profile =
                profile_publisher.refresh(profile, profile::nowNs());
            if (paused_profile != paused_published_profile) {
                paused_published_profile = paused_profile;
                session_view.setSessionProfile(std::move(paused_profile));
                session_view.publish(session_view_buffer);
            }
            next_tick += std::chrono::nanoseconds(k_tick_ns);
            std::this_thread::sleep_until(next_tick);
            continue;
        }
        loops_silenced_for_pause = false;
        RespawnRequest const respawn = respawn_buffer->read();
        // A spectator has no body: swallow the request before it reaches
        // respawnLocalEgo, whose precondition excludes a spectator. A reserve_only
        // request (the M-while-alive re-pick) is swallowed the same way: local
        // play has nobody else to reserve against and no reservation state of
        // its own to update, so it is a no-op here by construction.
        // A tutorial's world must survive: its requests are spawn picks for the tutor.
        if (respawn.request_id != last_processed_request_id && tutorial.director != nullptr) {
            last_processed_request_id = respawn.request_id;
            tutorial.director->notePick(
                static_cast<double>(toMillimeters(respawn.initial_state.live.body.position.x)),
                static_cast<double>(toMillimeters(respawn.initial_state.live.body.position.y)),
                respawn.loadout);
        } else if (respawn.request_id != last_processed_request_id &&
                   (session_team == k_spectator_team || respawn.reserve_only)) {
            last_processed_request_id = respawn.request_id;
        } else if (respawn.request_id != last_processed_request_id) {
            last_processed_request_id = respawn.request_id;
            last_spawn_state = respawn.initial_state;  // what a promotion respawns us at
            // ISSUE 26-11-03-18 bots never respawn: only the ego's request is served here.
            // Clamped re-points at the freshly picked slice, unclamped stays
            // unclamped so a third-person player respawns still free-heading.
            MovementConstraint const constraint =
                session_constraint.clamped() ? clampedTo(respawn.slice) : freeHeading();
            if (std::optional<SpawnRefusal> const refusal =
                    app::respawnLocalEgo(server, respawn, constraint, bot_spawn_hold)) {
                local_server_line(spawnRefusalLine(*refusal));
            } else {
                session_constraint = constraint;
                if (k_networked) client->setConstraintOverride(session_constraint);
            }
        }

        // Movement-mode switch (the view toggle's sim-side half), applied here
        // at the loop top -- between ticks, never mid-step -- exactly like the
        // respawn request above. Latest-wins: intermediate flips inside one
        // physics period collapse to the final one.
        ConstraintRequest const constraint_request = constraint_buffer->read();
        if (constraint_request.request_id != last_constraint_request_id) {
            last_constraint_request_id = constraint_request.request_id;
            session_constraint = constraint_request.constraint;
            server.setConstraint(session_constraint);
            if (k_networked) client->setConstraintOverride(session_constraint);
        }

        // Team pick, applied between ticks like the constraint above: local
        // play is its own authority, so the GameServer validates and applies it
        // directly. A predicted client picks it up from the next snapshot.
        TeamRequest const team_request = team_buffer->read();
        if (team_request.request_id != 0 && team_request.request_id != last_team_request_id) {
            last_team_request_id = team_request.request_id;
            bool const forfeiting = team_request.spectate && server.isDuelist(k_ego_agent_id);
            if (!forfeiting) watching_by_choice = team_request.spectate;
            if (forfeiting) {
                if (!server.forfeit(k_ego_agent_id)) {
                    local_server_line(std::string(k_forfeit_refused_line));
                }
            } else if (team_request.spectate) {
                server.assignSpectator(k_ego_agent_id);
            } else if (team_request.auto_pick) {
                (void)server.assignAutoTeam(k_ego_agent_id);
            } else {
                (void)server.assignTeam(k_ego_agent_id, team_request.team_id);
            }
            session_team = server.teamOf(k_ego_agent_id);
        }

        // Suicide ("die and re-pick"): local play is its own authority, so the
        // kill goes straight into the GameServer and lands on the next tick
        // through the ordinary death path.
        SuicideRequest const suicide_request = suicide_buffer->read();
        if (suicide_request.request_id != 0 &&
            suicide_request.request_id != last_suicide_request_id) {
            last_suicide_request_id = suicide_request.request_id;
            if (server.killAgent(k_ego_agent_id)) local_death.ego_suicide_requested = true;
        }

        // SPAWN NOW: local play is its own authority, so the release goes straight
        // into the GameServer, between ticks.
        if (spawn_release_buffer != nullptr) {
            SpawnReleaseRequest const release = spawn_release_buffer->read();
            if (release.request_id != 0 && release.request_id != last_spawn_release_request_id) {
                last_spawn_release_request_id = release.request_id;
                (void)server.releaseSpawnHold(k_ego_agent_id);
            }
        }

        // Chat / server commands: local play is its own server, so a plain line takes the same
        // postChat path a joiner's would and comes straight back to the overlay (the ego is
        // always a recipient of its own line); a line `isChatCommand` accepts is a command (server/
        // chat_commands.hpp), answered privately -- which, for local play, is simply "shown to
        // the overlay" too, since the ego is the only viewer there is to keep private from.
        ChatRequest const chat_request = chat_buffer->read();
        if (chat_request.request_id != 0 && chat_request.request_id != last_chat_request_id) {
            last_chat_request_id = chat_request.request_id;
            std::vector<CommandPlayer> const players = localCommandPlayers(server);
            CommandContext const context{map_catalog.listed,
                                         map_catalog.all,
                                         players,
                                         server.modeRules(),
                                         server.match().phase,
                                         bot_roster.size(),
                                         mapHostsSliceWars(*active_map)};
            std::variant<std::monostate, ChatLine, CommandReply> result = handleChatOrCommand(
                server, k_ego_agent_id, chat_request.scope, chat_request.text, context);
            if (auto* line = std::get_if<ChatLine>(&result)) {
                publishChatLine(*line, nowNs(), &chat_ring, &session_view);
            } else if (auto* reply = std::get_if<CommandReply>(&result)) {
                if (reply->command && std::holds_alternative<RecordCommand>(*reply->command)) {
                    reply->lines = {"local play does not record"};
                    reply->command.reset();
                } else if (reply->command &&
                           (std::holds_alternative<ReadyCommand>(*reply->command) ||
                            std::holds_alternative<ForceReadyCommand>(*reply->command))) {
                    reply->lines = {"local play starts without ready"};
                    reply->command.reset();
                } else if (auto* call = reply->command
                                            ? std::get_if<CallVoteCommand>(&*reply->command)
                                            : nullptr) {
                    reply->lines = {"vote passed: " + call->question};
                    reply->command =
                        std::visit([](auto const& proposal) -> ServerCommand { return proposal; },
                                   call->proposal);
                } else if (reply->command &&
                           std::holds_alternative<CastVoteCommand>(*reply->command)) {
                    reply->lines = {"no vote is running"};
                    reply->command.reset();
                }
                for (std::string const& text : reply->lines) {
                    publishChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all, text},
                                    nowNs(), &chat_ring, &session_view);
                }
                if (reply->command) {
                    pending_commands.push_back(
                        PendingCommand{k_ego_agent_id, std::move(*reply->command)});
                }
            }
        }

        if (voice_buffer != nullptr) {
            VoiceRequest const voice_request = voice_buffer->read();
            if (voice_request.request_id != 0 &&
                voice_request.request_id != last_voice_request_id) {
                last_voice_request_id = voice_request.request_id;
                // ISSUE 26-10-25-14 Local-play voice delivery in the physics thread has no test
                // seam
                GameServer::VoiceAdmission const admission =
                    server.admitVoiceCall(k_ego_agent_id, voice_request.call);
                if (admission.kind == GameServer::VoiceAdmissionKind::k_said) {
                    VoiceDelivery const delivery{k_ego_agent_id, voice_request.call};
                    publishChatLine(voiceChatLine(delivery), nowNs(), &chat_ring, &session_view);
                    sound_queue->push(
                        voiceLineSound(delivery, server.state().agents, nowNs(), sound_epoch_ns));
                } else if (admission.kind == GameServer::VoiceAdmissionKind::k_rate_limited) {
                    publishChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                                             GameServer::voiceBlockedLine(admission.wait_ns)},
                                    nowNs(), &chat_ring, &session_view);
                }
            }
        }

        for (PendingCommand& pending : std::exchange(pending_commands, {})) {
            execute_local_command(pending.command);
        }

        // Live identity edit (config menu): re-publish the roster tag so the
        // scoreboard/nameplates pick up the new name/color with no restart.
        IdentityRequest const identity_request = identity_buffer->read();
        if (identity_request.request_id != 0 &&
            identity_request.request_id != last_identity_request_id) {
            last_identity_request_id = identity_request.request_id;
            local_identity = identity_request.identity;
            publish_local_tag();
        }

        if (tutorial.director != nullptr) {
            tutorial.director->beforeTick(server, tutorial.app_in->read());
        }

        PlayerInputState const ego_input = input_buffer->consume();
        requests_scope.reset();
        WorldStepTiming step_timing;
        if (k_networked) {
            link->advance();
            std::optional<profile::Scope> reconcile_scope;
            reconcile_scope.emplace("session.client_reconcile");
            // (1) Reconcile to any snapshot that has arrived, newest only -- an
            // older, reordered one must never roll the prediction backwards.
            for (auto const& [from, datagram] : link->client().receive()) {
                SnapshotSections sections{};
                WorldState snapshot = decodeSnapshot(datagram, &sections);
                std::int64_t const snapshot_ns = toNanos(snapshot.tick);
                if (snapshot_ns > last_applied_snapshot_ns) {
                    // Measure how far the reconcile moved the predicted ego and
                    // hand the delta to the render-side smoother.
                    auto const before = localAgentPositionMm(client->state(), k_ego_agent_id);
                    bool const full =
                        (sections & SnapshotSections::k_full) == SnapshotSections::k_full;
                    client->applySnapshot(snapshot, full, decodeSnapshotActionsReceived(datagram));
                    auto const after = localAgentPositionMm(client->state(), k_ego_agent_id);
                    if (before && after) {
                        smoother.onCorrection(*before, *after);
                    } else {
                        smoother.reset();  // ego (dis)appeared: nothing to ease
                    }
                    last_applied_snapshot_ns = snapshot_ns;
                }
            }
            reconcile_scope.reset();
            std::optional<profile::Scope> predict_scope;
            predict_scope.emplace("session.client_predict");
            // (2) Predict the ego locally (instant feel), pacing toward the
            // configured lead over the server (up to two steps per loop while
            // the lead ramps up, then one), and ship each STAMPED input -- the
            // tick-tag names the exact tick the server must apply it at.
            target_client_ns += k_tick_ns;
            for (int steps = 0; steps < 2 && toNanos(client->tick()) < target_client_ns; ++steps) {
                std::vector<AgentDebugSample> predicted_debug;
                PredictedTick const predicted = client->predict(ego_input, &predicted_debug);
                session_view.observeRounds(client->state());
                session_view.setAgentDebug(std::move(predicted_debug));
                link->client().send(encodeInputs({predicted.controls}));
                // The link only delays (no drop), so the actions need no reliable wrapper here.
                if (!predicted.actions.empty()) {
                    link->client().send(encodeActions(predicted.actions));
                }
            }
            predict_scope.reset();
            // (3) Server buffers the tick-tagged controls and the authored actions (bots stand:
            // no input), advances, and emits a snapshot on cadence.
            for (auto const& [from, datagram] : link->server().receive()) {
                if (messageType(datagram) == MessageType::k_actions) {
                    server.queueActions(k_ego_agent_id, decodeActions(datagram));
                    continue;
                }
                for (PlayerControls const& controls : decodeInputs(datagram)) {
                    server.queueControls(k_ego_agent_id, controls);
                }
            }
            {
                profile::Scope const server_tick_scope("session.server_tick");
                server.tick(&step_timing);
                app::recordStepTiming(step_timing);
            }
            // Verdicts on the ego's actions reach the predicting client directly (no simulated
            // delay; they are rare).
            std::vector<ActionVerdict> ego_verdicts;
            for (auto const& [agent_id, verdict] : server.takeActionVerdicts()) {
                if (agent_id == k_ego_agent_id) ego_verdicts.push_back(verdict);
            }
            if (!ego_verdicts.empty()) client->applyVerdicts(ego_verdicts);
            // Loadouts never ride a snapshot: the in-process server's changes reach the predicting
            // client directly (no simulated delay, like the server's own verdicts later).
            for (AgentLoadoutEntryData const& entry : server.loadoutChanges()) {
                client->setAgentLoadout(entry.agent_id, entry.loadout);
            }
            std::int64_t const server_tick_index = toNanos(server.state().tick) / k_tick_ns;
            if (server_tick_index % k_snapshot_period_ticks == 0) {
                link->server().send(encodeSnapshot(server.state(), SnapshotSections::k_full,
                                                   server.highestActionSeq(k_ego_agent_id)));
            }
        } else {
            // Host renders authoritative directly: no channel, no prediction.
            server.setInput(k_ego_agent_id, ego_input);
            std::vector<AgentDebugSample> server_debug;
            {
                profile::Scope const server_tick_scope("session.server_tick");
                server.tick(&step_timing, &server_debug);
                app::recordStepTiming(step_timing);
            }
            session_view.observeRounds(server.state());
            session_view.setAgentDebug(std::move(server_debug));
        }

        if (tutorial.director != nullptr) {
            tutorial.director->afterTick(server, server.events());
            session_view.setTutorial(tutorial.director->view());
            // The tutor's own chat lines, posted through the same postChat path the ego's own
            // chat request uses, so they land in the recent-chat ring and reach every client
            // exactly like a real player's line.
            for (std::string const& tutor_line : tutorial.director->takeTutorLines()) {
                std::optional<ChatLine> const line =
                    server.postChat(tutorial::k_tutor_agent_id, ChatScope::k_all, tutor_line);
                if (line) publishChatLine(*line, nowNs(), &chat_ring, &session_view);
            }
        }
        // No `else` branch: SessionView::tutorial defaults to (and stays) nullopt outside a
        // tutorial session -- runHostThread/runClientThread never touch it either.

        std::optional<profile::Scope> publish_scope;
        publish_scope.emplace("session.publish");

        // Safeguard: if a single tick is already eating more than half its
        // 10ms budget, that's worth knowing about immediately, rate-limited so
        // a sustained overrun doesn't flood stderr.
        auto const now = std::chrono::steady_clock::now();
        if (step_timing.total_ns / 1000 > k_tick_budget_warn_us &&
            now - last_warn_time >= std::chrono::nanoseconds(k_tick_budget_warn_interval_ns)) {
            std::fprintf(stderr,
                         "[physics] tick took %lldus (budget warning at %lldus of %lldus/tick) "
                         "with %d projectiles -- step=%lldus projectiles=%lldus "
                         "collisions=%lldus\n",
                         static_cast<long long>(step_timing.total_ns / 1000),
                         static_cast<long long>(k_tick_budget_warn_us),
                         static_cast<long long>(
                             k_physics_tick.numerical_value_in(mp_units::si::second) * 1'000'000.0),
                         step_timing.projectile_count,
                         static_cast<long long>(step_timing.agents_ns / 1000),
                         static_cast<long long>(step_timing.projectiles_ns / 1000),
                         static_cast<long long>(step_timing.collisions_ns / 1000));
            last_warn_time = now;
        }

        // Projectile pruning (despawned/expired) is stepWorld's job, done at the
        // *start* of the next tick -- so an impact this tick is still published
        // (and rendered/trailed) at its true impact point first.
        smoother.decay();
        session_view.setWorld(rendered_world(), k_ego_agent_id, smoother.offsetMm(),
                              current_bodiless_kind(), session_team);
        session_view.setPresentation(rendered_presentation());
        // Scoreboard from the in-process authoritative server (even in the
        // simulated-ping client path, the server exists locally).
        std::vector<PlayerScore> scores = scoresFromServer(server);
        // The tutor never plays (no stats row of its own), but it needs SOME row so the chat
        // overlay's team_of_sender lookup resolves it to k_spectator_team and prefixes its
        // lines "(spec)" -- the scoreboard itself drops spectators on draw.
        if (tutorial.director != nullptr) {
            scores.push_back(tutorScoreRow());
        }
        session_view.setStats(scores);
        std::int64_t const sound_now_ns = nowNs();
        // Match state + announcements: the in-process server is the authority,
        // so this is the very payload a joiner would receive.
        MatchStateData const match_state = server.matchStateData();
        for (MatchEventData const& event : server.matchEvents()) {
            pushMatchEvent(event, sound_now_ns, &match_event_ring);
            (void)local_death.observe(event, k_ego_agent_id);
        }
        for (MatchSummary const& summary : server.matchSummaries()) {
            session_view.setMatchSummary(summary, nowNs());
        }
        local_death.observeBody(worldHasAgent(server.state(), k_ego_agent_id));
        session_view.setLocalDeath(local_death.view);
        // The ladder moves the ego's team without asking, so mirror it every
        // tick rather than only on a team request.
        session_team = server.teamOf(k_ego_agent_id);
        session_view.setMatch(makeMatchView(match_state, toNanos(server.state().tick),
                                            k_ego_agent_id, session_team, match_event_ring));
        // Promoted into a duelist slot with no body: ask for one, or warmup
        // waits for a duelist that never arrives. Only ever a replay of a
        // funnel-confirmed spawn (wantsPromotionSpawn requires
        // has_confirmed_spawn), so last_spawn_state is guaranteed set here.
        if (spawn_intent.poll(duelSpawnState(match_state, session_team,
                                             worldHasAgent(server.state(), k_ego_agent_id),
                                             last_spawn_state.has_value()),
                              sound_now_ns)) {
            server.resetAgent(k_ego_agent_id, *last_spawn_state);
        }
        // The server itself is always authoritative truth for this thread (even
        // the simulated-ping path's rendered world is only a prediction) --
        // hit confirmation reads its events directly, regardless of k_networked.
        publishHitConfirmation(server.events(), k_ego_agent_id, sound_now_ns, &session_view);
        pushAuthoritativeFeedback(server.events(), server.state(), server.matchEvents(),
                                  sound_now_ns, sound_epoch_ns, &kill_positions, sound_queue);
        // Mines are this machine's own truth regardless of k_networked (see mine_sound_edges' own
        // declaration comment) -- one edge-detector pass over the server's own deployables, once
        // per tick.
        pushMineSoundCues(mine_sound_edges.update(server.state().deployables, server.state().tick),
                          SoundOrigin::k_local, sound_now_ns, sound_epoch_ns, sound_queue);
        // Sounds are this machine's own -> local origin, played asap. Networked:
        // the rendered world is the PREDICTED client (replayed on reconcile), so
        // the idempotent diff produces them. Non-networked: the rendered world is
        // the authoritative server, so consume its once-per-tick events directly.
        if (k_networked) {
            sound_differ.emit(rendered_world().projectiles, rendered_world().explosions,
                              rendered_world().agents, SoundOrigin::k_local, sound_now_ns,
                              sound_epoch_ns, sound_queue);
        } else {
            produceAuthoritativeSounds(server.state(), server.events(), ego_input, *active_map,
                                       sound_now_ns, sound_epoch_ns, &scheduled_explosions,
                                       sound_queue);
        }
        // Continuous loops (jet/attach) for every audible agent, from this
        // frame's rendered state -- a replace-set the sound thread cross-fades.
        scene_queue->publish(
            collectSoundScene(rendered_world(), TapeState{1.0, sound_epoch_ns}, sound_now_ns));

        // The tick's one atomic publish: every setter this iteration called (world, roster,
        // stats, match, chat, session info, ping, session profile, hit, tutorial) lands on the
        // render thread together.
        session_view.setSessionProfile(profile_publisher.refresh(profile, profile::nowNs()));
        session_view.publish(session_view_buffer);
        publish_scope.reset();
        frame_scope.reset();

        next_tick += std::chrono::nanoseconds(app::tickWallPeriodNs(time_scale, k_tick_ns));
        std::this_thread::sleep_until(next_tick);
    }
}

// Listen-server host: play locally (ego = k_ego_agent_id) AND serve joiners
// over UDP. Renders the authoritative world directly (the host has zero latency
// to its own server), so -- unlike a remote client -- it needs no prediction.
// Spawns are server-authoritative (the GameHost spawn factory resolves ground
// height); the joiner picks a spot via the bird's-eye picker and SpawnRequests
// it. The host's own respawn resets its ego in place, keeping the world (bots,
// joiner) intact so the joiner isn't disturbed.
// ISSUE 26-09-26-14 no_slice listen host swap failure and SessionInfo
void runHostThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                   SnapshotBuffer<SessionView>* session_view_buffer,
                   SnapshotBuffer<RespawnRequest>* respawn_buffer,
                   SnapshotBuffer<IdentityRequest>* identity_buffer,
                   SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                   SnapshotBuffer<TeamRequest>* team_buffer,
                   SnapshotBuffer<SuicideRequest>* suicide_buffer,
                   SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                   SoundSceneQueue* scene_queue, GameMap const* map, PlayerState initial_state,
                   Slice initial_slice, PlayerIdentity local_identity, ServeSettings serve_settings,
                   std::uint16_t port, MovementConstraint session_constraint, ModeRules mode_rules,
                   std::int32_t ctf_overtime_min, double respawn_delay_s,
                   double spawn_reservation_distance_m, int bots, int bot_team, bool upnp_enabled,
                   SnapshotBuffer<ReplayRequest>* replay_buffer,
                   SnapshotBuffer<PlaybackCommand> const* playback_commands,
                   SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                   SnapshotBuffer<KillCamRequest> const* killcam_requests, bool kill_cam,
                   profile::ThreadProfile* profile,
                   SnapshotBuffer<VoiceRequest> const* voice_buffer) {
    SessionViewBuilder session_view;
    NanosecondI64 const bot_spawn_hold = spawnHoldFromDelay(respawn_delay_s);
    UdpChannel link(port);
    // Open port on all interfaces: only a Hello may open a peer slot; every
    // other stranger datagram is dropped at the transport.
    link.setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
    link.setLogNewPeers(true);
    printHostingBanner(port);
    app::HostPortMapping const port_mapping(upnp_enabled, port);
    std::printf("[net] waiting for a joiner to --connect\n");

    std::mt19937 bot_rng(0xB0715EEDu);
    constexpr std::size_t k_history_capacity = 256;
    constexpr int k_snapshot_period_ticks = 100 / k_snapshot_hz;

    // A /map command's new copy: GameHost::changeMap replaces its OWN GameServer's map, but
    // spawn_factory (below) and every future spawnBots call on this thread must place bodies
    // against the CURRENT map too.
    std::optional<GameMap> owned_map;
    GameMap const* active_map = map;
    // Server owns spawn placement: resolve the ground height for the requested
    // suit/position (the same makeSpawnState the local game uses), stamped with
    // the session's own hold every time (respawn_delay_s is session-fixed).
    auto spawn_factory = [&active_map, respawn_delay_s](Loadout const& loadout, double x,
                                                        double y) {
        return makeSpawnState(*active_map, x, y, loadout, spawnHoldFromDelay(respawn_delay_s));
    };

    // The listen-host runs (and announces) the config-chosen session mode:
    // unclamped by default, so the host's own ego and the joiner both get free
    // heading; y0 gives a shared-slice networked play.
    std::vector<BotEntry> bot_roster =
        seedBotRoster(bots, requestedBotTeam(bot_team), k_ego_agent_id + 1);
    WorldState host_world =
        makeWorld(initial_state, initial_slice, session_constraint, *map, bot_rng,
                  resolvedRoster(bot_roster, mode_rules.team_count), bot_spawn_hold);
    host_world.rules.constraint = session_constraint;
    GameHost host(*map, std::move(host_world), &link, spawn_factory, k_history_capacity,
                  k_snapshot_period_ticks);
    host.setModeRules(mode_rules);  // the served match's rules, before the first tick
    host.setRespawnDelay(respawn_delay_s);
    host.setSpawnReservationDistance(spawn_reservation_distance_m);
    host.setSliceViewAllowed(serve_settings.slice_view_allowed);
    // The host's own ego joins bodiless like anyone else: makeWorld's ego is
    // removed again here and the join funnel (team -> loadout -> spawn) is what
    // builds the first body.
    host.spectateLocal();
    host.setLocalIdentity(toAgentIdentity(local_identity, k_ego_agent_id));
    // Server-browser visibility: answered out-of-band at the transport, so a
    // Play-tab query never touches the served session. The host counts as a
    // player (listen-server).
    host.configureServerInfo(serve_settings.server_name, serve_settings.map_name,
                             serve_settings.max_players, /*local_player_is_playing=*/true);
    host.setMapCatalog(discoverMapCatalog(platform::resolveRuntimePath("maps")));
    host.setCommandSessionFacts(bot_roster.size(), mapHostsSliceWars(*map));
    std::string map_stem = stemOfMapPath(serve_settings.map_name);
    ModeRules const configured_rules = mode_rules;
    replay::RecordingSession replay(replay::Role::k_server, serve_settings.replay);
    host.setRecordFeed(true);
    replay.setServerViewer(k_ego_agent_id);
    beginReplayMap(replay, map_stem, "net");
    host.setRecordingStatus(replay.status().recording, serve_settings.replay.fidelity);
    session_view.setReplayStatus(replay.status());
    std::uint64_t last_replay_request_id = 0;
    HostCommandTarget command_target{host,
                                     bot_roster,
                                     owned_map,
                                     active_map,
                                     map_stem,
                                     mode_rules,
                                     configured_rules,
                                     ctf_overtime_min,
                                     session_constraint,
                                     bot_rng,
                                     bot_spawn_hold,
                                     "net",
                                     replay,
                                     serve_settings.replay.fidelity};
    std::uint32_t forced_team_moves = 0;
    std::uint32_t mode_changes = 0;
    session_view.setSession(
        SessionInfo{!session_constraint.clamped(), respawn_delay_s, spawn_reservation_distance_m,
                    serve_settings.map_name, serve_settings.slice_view_allowed},
        mode_rules.team_count);
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                           [&host] { return encodeServerInfo(host.serverInfo()); });
    // The minimap watch queries, same standing as server info above: the terrain shading is
    // built and pre-encoded ONCE here (never per query); the overview reads the host's live
    // authoritative world on every query.
    OverviewTerrain const overview_terrain =
        buildOverviewTerrain(*map, k_overview_terrain_cells, k_overview_terrain_cells);
    std::vector<std::byte> const overview_terrain_bytes = encodeOverviewTerrain(overview_terrain);
    link.setQueryResponder(
        static_cast<std::uint8_t>(MessageType::k_overview_request), [&host, map] {
            return encodeOverview(buildOverviewFrame(host.state(), *map, std::nullopt));
        });
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_overview_terrain_request),
                           [&overview_terrain_bytes] { return overview_terrain_bytes; });
    std::uint64_t last_processed_request_id = 0;
    std::uint64_t last_constraint_request_id = 0;
    std::uint64_t last_identity_request_id = 0;
    std::uint64_t last_team_request_id = 0;
    std::uint64_t last_suicide_request_id = 0;
    std::uint64_t last_spawn_release_request_id = 0;
    std::uint64_t last_chat_request_id = 0;
    std::uint64_t last_voice_request_id = 0;
    app::LocalDeathTracker local_death;
    std::deque<ChatLineTag> chat_ring;           // what the overlay shows (see publishChatLine)
    std::deque<MatchEventTag> match_event_ring;  // what the banner overlay shows
    // Whether the host's OWN spectator state was asked for, same reason and
    // same rule as runPhysicsThread's watching_by_choice above: host.localTeam()
    // alone cannot tell a deliberate watch from a fresh join, both of which
    // sit on k_spectator_team.
    bool watching_by_choice = false;
    auto const current_bodiless_kind = [&] {
        return host.localTeam() == k_spectator_team && watching_by_choice
                   ? ui::BodilessKind::k_watching
                   : ui::BodilessKind::k_owed;
    };
    // The host ego is an ordinary ladder entrant: same spawn-on-promotion rule
    // as any joiner, just applied to its own server directly. Unset (never a
    // placeholder default) until the funnel actually confirms a spawn -- see
    // runPhysicsThread's identical field for why.
    ui::DuelSpawnIntent spawn_intent;
    std::optional<PlayerState> last_spawn_state;
    Vec3d last_spawn_direction{1.0, 0.0, 0.0};
    // The host renders its own authoritative world -> all sounds local-origin,
    // consumed straight from the once-per-tick event stream (no diffing).
    // Projectile ids whose explosion sound the look-ahead already scheduled.
    std::unordered_set<std::uint64_t> scheduled_explosions;
    // One edge-detector pass over host.state().deployables per tick -- see runPhysicsThread's
    // identical field for why mines never need the fire/explosion path's own diffing.
    MineSoundEdges mine_sound_edges;
    // Every agent's last observed position, where a k_kill's death cue is placed.
    std::map<std::uint64_t, SoundVec3> kill_positions;
    session_view.setWorld(host.state(), k_ego_agent_id, Vec3i{}, current_bodiless_kind(),
                          host.localTeam());
    session_view.setPresentation(host.presentation());
    session_view.publish(session_view_buffer);
    LiveSpool spool;

    auto next_tick = std::chrono::steady_clock::now();
    app::ProfileInstall const profile_install(profile);
    app::LiveProfilePublisher profile_publisher;
    while (!stop_token.stop_requested()) {
        std::optional<profile::FrameScope> frame_scope;
        frame_scope.emplace();
        std::optional<profile::Scope> requests_scope;
        requests_scope.emplace("session.requests");
        RespawnRequest const respawn = respawn_buffer->read();
        if (respawn.request_id != last_processed_request_id) {
            last_processed_request_id = respawn.request_id;
            // Updated unconditionally, reserve_only included: a later promotion must replay the
            // player's LATEST pick, matching GameHost::respawnLocal's own
            // m_local_last_spawn_request (also unconditional) and a joiner's
            // Joiner::last_spawn_request (game_host.cpp's k_spawn_request handler, likewise
            // unconditional) -- a promotion that landed the tick after an M-while-alive re-pick
            // must not spawn the entrant at the stale pre-re-pick spot.
            last_spawn_state = respawn.initial_state;  // what a promotion respawns us at
            last_spawn_direction = respawn.direction;
            // Reset the host's own ego in place (respawn.initial_state is already
            // a proper makeSpawnState); the world/bots/joiner stay put.
            // respawnLocal itself records the reservation and, unless
            // reserve_only, resets the body.
            PlayerState spawn = respawn.initial_state;
            spawn.spawn.hold_until_release = respawn.hold_until_release;
            // ISSUE 26-09-30-36 Kill-cam thread paths untested
            host.respawnLocal(std::move(spawn), respawn.direction, respawn.reserve_only);
        }

        // Live movement-mode switch (the host owns its clamp). Applied at the
        // loop top, between ticks -- latest-wins, like the respawn above. The
        // next k_session_info broadcast announces it to the joiner.
        ConstraintRequest const constraint_request = constraint_buffer->read();
        if (constraint_request.request_id != last_constraint_request_id) {
            last_constraint_request_id = constraint_request.request_id;
            host.setConstraint(constraint_request.constraint);
        }

        // Live identity edit (config menu): re-applying it marks the host's
        // roster dirty, so the very next tick() broadcasts the new name/color
        // to the joiner too.
        IdentityRequest const identity_request = identity_buffer->read();
        if (identity_request.request_id != 0 &&
            identity_request.request_id != last_identity_request_id) {
            last_identity_request_id = identity_request.request_id;
            host.setLocalIdentity(toAgentIdentity(identity_request.identity, k_ego_agent_id));
        }

        // Team pick: the host is the authority for its own ego, so this takes
        // the same validated GameServer path the joiner's k_team_request does.
        TeamRequest const team_request = team_buffer->read();
        if (team_request.request_id != 0 && team_request.request_id != last_team_request_id) {
            last_team_request_id = team_request.request_id;
            watching_by_choice = team_request.spectate;
            if (team_request.spectate) {
                watching_by_choice = host.requestLocalSpectate();
            } else if (team_request.auto_pick) {
                (void)host.requestLocalAutoTeam();
            } else {
                (void)host.requestLocalTeam(team_request.team_id);
            }
        }

        // Suicide: the host is the authority for its own ego, so this takes the
        // same GameServer death path a joiner's k_suicide_request does.
        SuicideRequest const suicide_request = suicide_buffer->read();
        if (suicide_request.request_id != 0 &&
            suicide_request.request_id != last_suicide_request_id) {
            last_suicide_request_id = suicide_request.request_id;
            if (host.killLocal()) local_death.ego_suicide_requested = true;
        }

        // SPAWN NOW: the host is the authority for its own ego; a running kill-cam
        // ends on this iteration's publish.
        bool release_requested = false;
        if (spawn_release_buffer != nullptr) {
            SpawnReleaseRequest const release = spawn_release_buffer->read();
            if (release.request_id != 0 && release.request_id != last_spawn_release_request_id) {
                last_spawn_release_request_id = release.request_id;
                (void)host.releaseLocalSpawnHold();
                release_requested = true;
            }
        }

        // Chat: the host is the authority here too -- postLocalChat routes the
        // line to whoever may see it, and takeLocalChat below drains what the
        // ego itself received (its own line included).
        ChatRequest const chat_request = chat_buffer->read();
        if (chat_request.request_id != 0 && chat_request.request_id != last_chat_request_id) {
            last_chat_request_id = chat_request.request_id;
            host.postLocalChat(chat_request.scope, chat_request.text);
        }

        if (voice_buffer != nullptr) {
            VoiceRequest const voice_request = voice_buffer->read();
            if (voice_request.request_id != 0 &&
                voice_request.request_id != last_voice_request_id) {
                last_voice_request_id = voice_request.request_id;
                host.postLocalVoiceCall(voice_request.call);
            }
        }

        // Replay keys (F9 toggle, F10 ring save): answered in the host's own chat, like /record.
        if (replay_buffer != nullptr) {
            ReplayRequest const replay_request = replay_buffer->read();
            if (replay_request.request_id != 0 &&
                replay_request.request_id != last_replay_request_id) {
                last_replay_request_id = replay_request.request_id;
                std::array<std::string, 1> const line{
                    runReplayRequest(replay, replay_request.kind)};
                std::printf("[net] %s\n", line.front().c_str());
                host.deliverPrivateChat(k_ego_agent_id, line);
                host.setRecordingStatus(replay.status().recording, serve_settings.replay.fidelity);
            }
        }

        PlayerInputState const local_input = input_buffer->consume();
        requests_scope.reset();
        std::optional<profile::Scope> poll_scope;
        poll_scope.emplace("session.poll");
        host.setLocalInput(local_input);
        host.poll();  // accept a joiner / ingest its spawn + inputs
        for (PendingCommand const& pending : host.takePendingCommands()) {
            HostCommandOutcome const outcome = executeHostCommand(command_target, pending);
            if (outcome.ego_forced) {
                session_view.setForcedTeamMoves(++forced_team_moves);
                watching_by_choice = outcome.ego_spectated;
            }
            if (outcome.mode_changed) {
                watching_by_choice = false;
                session_view.setModeChanges(++mode_changes);
            }
            if (outcome.world_rebuilt) {
                session_view.resetRounds();
                session_view.clearMatchSummaries();
                kill_positions.clear();
                session_view.setSession(
                    SessionInfo{!session_constraint.clamped(), respawn_delay_s,
                                spawn_reservation_distance_m, mapPathForStem(map_stem),
                                serve_settings.slice_view_allowed},
                    mode_rules.team_count);
            }
        }
        poll_scope.reset();
        WorldStepTiming step_timing;
        std::vector<AgentDebugSample> host_debug;
        {
            profile::Scope const server_tick_scope("session.server_tick");
            host.tick(&step_timing, &host_debug);
            app::recordStepTiming(step_timing);
        }
        {
            profile::Scope const record_scope("session.record");
            replay.serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed(),
                              host.presentation());
        }
        std::optional<profile::Scope> publish_scope;
        publish_scope.emplace("session.publish");
        session_view.setReplayStatus(replay.status());
        session_view.observeRounds(host.state());
        session_view.setAgentDebug(std::move(host_debug));
        // The render thread names/colors agents from the host's roster (its
        // own identity + the joiner's, once announced).
        session_view.setRoster(host.roster());
        // Every known spawn marker for the render overlay, own included -- the
        // map screen draws its own exclusion ring too now.
        std::vector<SpawnMarkerTag> marker_tags;
        for (SpawnMarkerEntryData const& e : host.spawnMarkers()) {
            marker_tags.push_back(toSpawnMarkerTag(e));
        }
        session_view.setSpawnMarkers(std::move(marker_tags));
        std::vector<PlayerScore> scores;
        for (ScoreEntryData const& e : host.scores()) {
            scores.push_back(toPlayerScore(e));
        }
        session_view.setStats(std::move(scores));
        std::int64_t const host_now_ns = nowNs();
        for (ChatLine const& line : host.takeLocalChat()) {
            publishChatLine(line, host_now_ns, &chat_ring, &session_view);
        }
        for (VoiceDelivery const& delivery : host.takeLocalVoiceLines()) {
            publishChatLine(voiceChatLine(delivery), host_now_ns, &chat_ring, &session_view);
            spool.liveSounds()->push(
                voiceLineSound(delivery, host.state().agents, host_now_ns, spool.live_epoch_ns));
        }
        // Match state + announcements for the local ego: the host never sends
        // itself a k_match_event, so it drains the server's own set.
        MatchStateData const match_state = host.matchState();
        for (MatchSummary const& summary : host.matchSummaries()) {
            session_view.setMatchSummary(summary, nowNs());
        }
        for (MatchEventData const& event : host.matchEvents()) {
            pushMatchEvent(event, host_now_ns, &match_event_ring);
            if (std::optional<app::DeathCause> const cause =
                    local_death.observe(event, k_ego_agent_id)) {
                if (std::optional<app::PendingKillCam> pending = app::pendingKillCamFor(
                        *cause, event, kill_cam, spawnHoldFromDelay(respawn_delay_s),
                        replay.liveHead())) {
                    spool.pending_killcam = pending;
                }
            }
        }
        local_death.observeBody(worldHasAgent(host.state(), k_ego_agent_id));
        session_view.setLocalDeath(local_death.view);
        std::uint8_t const local_team = host.localTeam();
        session_view.setMatch(makeMatchView(match_state, toNanos(host.state().tick), k_ego_agent_id,
                                            local_team, match_event_ring));
        if (spawn_intent.poll(
                duelSpawnState(match_state, local_team, worldHasAgent(host.state(), k_ego_agent_id),
                               last_spawn_state.has_value()),
                host_now_ns)) {
            host.respawnLocal(*last_spawn_state, last_spawn_direction, /*reserve_only=*/false);
        }
        // The host's own ego is k_ego_agent_id too (GameHost::setLocalInput).
        publishHitConfirmation(host.events(), k_ego_agent_id, host_now_ns, &session_view);
        pushAuthoritativeFeedback(host.events(), host.state(), host.matchEvents(), host_now_ns,
                                  spool.live_epoch_ns, &kill_positions, spool.liveSounds());
        pushMineSoundCues(mine_sound_edges.update(host.state().deployables, host.state().tick),
                          SoundOrigin::k_local, host_now_ns, spool.live_epoch_ns,
                          spool.liveSounds());
        produceAuthoritativeSounds(host.state(), host.events(), local_input, *active_map,
                                   host_now_ns, spool.live_epoch_ns, &scheduled_explosions,
                                   spool.liveSounds());
        SoundScene live_scene =
            collectSoundScene(host.state(), TapeState{1.0, spool.live_epoch_ns}, host_now_ns);
        session_view.setWorld(host.state(), k_ego_agent_id, Vec3i{}, current_bodiless_kind(),
                              local_team);
        session_view.setPresentation(host.presentation());
        // The tick's one atomic publish (see runPhysicsThread's identical tail comment): the live
        // view, or the rewind buffer's while spooled.
        session_view.setSessionProfile(profile_publisher.refresh(profile, profile::nowNs()));
        publishLiveOrSpooled(&spool, replay, playback_commands, killcam_requests, release_requested,
                             &session_view, std::move(live_scene), session_view_buffer, sound_queue,
                             scene_queue);
        publish_scope.reset();
        frame_scope.reset();

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

// Remote client: join a host, choose a spawn via the bird's-eye picker (spawns
// are server-authoritative), then predict locally + reconcile against the host's
// snapshots. Renders the predicted world; the local agent is the server-assigned
// id (found by id in publishWorld, since it isn't the vector's front). While
// unspawned (before the first spawn, or after death) the local id is the
// unspawned sentinel, so publishWorld reports "no body" and the app shows the
// bird's-eye picker.
// ISSUE 26-09-26-11 Client generation-drop and duplicate-Welcome logic untestable
void runClientThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     SnapshotBuffer<IdentityRequest>* identity_buffer,
                     SnapshotBuffer<TeamRequest>* team_buffer,
                     SnapshotBuffer<SuicideRequest>* suicide_buffer,
                     SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                     SoundSceneQueue* scene_queue, GameMap const* map, std::string initial_map_name,
                     std::string host_address, std::uint16_t port, PlayerIdentity local_identity,
                     SnapshotBuffer<ReplayRequest>* replay_buffer, replay::Settings replay_settings,
                     SnapshotBuffer<PlaybackCommand> const* playback_commands,
                     SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                     SnapshotBuffer<KillCamRequest> const* killcam_requests, bool kill_cam,
                     profile::ThreadProfile* profile,
                     SnapshotBuffer<VoiceRequest> const* voice_buffer) {
    SessionViewBuilder session_view;
    // The client's own recording: its presented world, what it was told
    // and, at high fidelity, its own controls and actions. A map begins the first time the server
    // announces it (adopt_session_info below) and again on every change of the announced name.
    replay::RecordingSession replay(replay::Role::k_client, std::move(replay_settings));
    LiveSpool spool;
    std::optional<std::string> replay_map_name;
    std::uint64_t last_replay_request_id = 0;
    auto const begin_replay_map = [&](std::string const& map_name) {
        if (map_name.empty() || replay_map_name == map_name) return;
        replay_map_name = map_name;
        beginReplayMap(replay, stemOfMapPath(map_name), "replay");
    };
    // Announced to the host right after connecting and re-sent alongside every
    // Welcome adoption (respawn/reconnect) -- the host owns the roster. Rebuilt
    // by identity_buffer's live-update handling below (a config-menu edit), so
    // the next reconnect/respawn re-announce also carries the new value.
    std::vector<std::byte> player_info_msg =
        encodePlayerInfo(toAgentIdentity(local_identity, k_ego_agent_id));
    UdpChannel link;
    link.connectTo(host_address, port);
    std::printf("[net] connecting to udp/%s:%u ...\n", host_address.c_str(), port);

    constexpr std::size_t k_input_log_capacity = 256;

    // Handshake: Hello until any Welcome arrives (connected). The first Welcome
    // is the unspawned sentinel -- we still build a client so we can render the
    // world in the bird's-eye picker while the player chooses a spawn. Retries
    // FOREVER (Hello every 500ms): "--connect before the host is up" simply
    // waits for the host to appear, same as a reconnect after an outage.
    std::optional<GameClient> client;
    // The seq the next authored action gets, carried into every rebuilt client so seqs never
    // repeat within the session (a stale verdict must never name a fresh action).
    std::uint64_t next_action_seq = 1;
    // The map generation of the world the last adopted Welcome carried: a k_game_events batch of
    // any other generation belongs to another world (one the host has since changed away from,
    // still being resent by the reliable stream) and is dropped.
    std::uint32_t event_generation = 0;
    std::uint64_t local_id = k_unspawned_agent_id;
    // The server may announce a different map than the one the caller loaded;
    // if so, reload it here and use the reloaded copy for the GameClient.
    std::optional<GameMap> reloaded_map;
    GameMap const* active_map = map;
    std::string loaded_map_name = initial_map_name;
    // The ego's team as the host has it, learned from the authoritative scoreboard rows -- a
    // spectator has no body, so no snapshot carries it. Declared here (rather than after the
    // handshake loop, its ordinary first use) so adopt_session_info below -- called from BOTH
    // the handshake loop and the main loop -- can name it too.
    std::uint8_t session_team = 0;
    std::uint32_t forced_team_moves = 0;
    std::uint32_t mode_changes = 0;
    std::optional<std::uint32_t> mode_changes_baseline;
    // Set by adopt_session_info when an announced map change drops an already-built `client`;
    // consumed by the next k_welcome, which then bypasses the ordinary staleness guard (the
    // fresh world's tick starts back near zero, like a genuine reconnect) and resets the reliable
    // stream and rebuilds the reconstructor/explosion-feed in lockstep with the host's own
    // GameHost::changeMap (a fresh reliable stream and event backlog per joiner).
    bool awaiting_map_welcome = false;
    // Set when a re-Hello is sent while awaiting_map_welcome (the map-change k_session_info/
    // k_welcome pair was lost): GameHost::onHello resets that joiner's reliable-stream sequence
    // unconditionally, so the eventual k_welcome must reset ours too, exactly like a genuine
    // reconnect -- see the receive loop's reliable_restart_pending.
    bool map_wait_hello_sent = false;
    // The server-announced session clamp (k_session_info). Snapshots never
    // carry the constraint, so this sticky value re-applies to the predicted
    // client after every (re)build and reconcile -- otherwise a deserialized
    // snapshot would silently re-clamp an unclamped session. nullopt until the
    // first announcement (assume clamped, the default) arrives.
    std::optional<MovementConstraint> announced_constraint;
    // Loads `name` (a SessionInfo::map_name) into reloaded_map/active_map when it names a map
    // not already loaded; a no-op otherwise. Idempotent, so the k_welcome case below may call it
    // defensively even when adopt_session_info most likely already did.
    auto const reload_map_for = [&](std::string const& name) {
        if (name.empty() || name == loaded_map_name) return;
        try {
            std::string const path = platform::resolveRuntimePath(name);
            reloaded_map = loadMap(path);
            active_map = &*reloaded_map;
            loaded_map_name = name;
            std::printf("[net] server map '%s' -- loaded\n", name.c_str());
        } catch (std::exception const& e) {
            std::printf("[net] server map '%s' -- failed to load: %s\n", name.c_str(), e.what());
        }
    };
    // The map named by the most recently received SessionInfo, updated unconditionally -- what
    // the k_welcome case below reloads defensively for, since a Welcome may (rarely) be
    // processed before the SessionInfo the same host tick sent alongside it.
    std::string last_announced_map_name = initial_map_name;
    auto const adopt_session_info = [&](std::vector<std::byte> const& datagram) {
        SessionInfoData const info = decodeSessionInfo(datagram);
        announced_constraint = info.constraint;
        begin_replay_map(info.map_name);
        // Flushed immediately (not batched to the next tick's end-of-loop publish): this lambda
        // also runs from the pre-loop handshake spin below, before the main tick loop -- and
        // hence its own end-of-tick publish -- has run even once. main.cpp's k_connecting exit
        // depends on seeing `session.map_name` as soon as it is announced. `team_count` is left
        // exactly as it was (SessionInfo carries no team_count of its own; only k_match_state
        // updates it, below).
        session_view.setSession(
            SessionInfo{!info.constraint.clamped(), info.respawn_delay_s,
                        info.spawn_reservation_distance_m, info.map_name, info.slice_view_allowed},
            session_view.current().team_count);
        if (!spool.state.clock) session_view.publish(session_view_buffer);
        if (client) client->setConstraintOverride(info.constraint);
        bool const map_changing = !info.map_name.empty() && info.map_name != loaded_map_name;
        if (!info.map_name.empty()) last_announced_map_name = info.map_name;
        if (map_changing && client) {
            // The world we are predicting is about to be replaced under us (a
            // /map): drop it and wait for the fresh k_welcome the host sends in the same tick --
            // client.emplace there rebuilds against the NEW map, never this stale one.
            if (client) next_action_seq = client->nextActionSeq();
            client.reset();
            session_view.resetRounds();
            session_view.clearMatchSummaries();
            local_id = k_unspawned_agent_id;
            awaiting_map_welcome = true;
            session_view.setWorld(WorldState{}, k_unspawned_agent_id, Vec3i{},
                                  ui::BodilessKind::k_owed, session_team);
            session_view.setPresentation(WorldPresentation{});
            session_view.publish(session_view_buffer);
        }
        reload_map_for(info.map_name);
    };
    // The announced sim rules (phase + friendly_fire): a snapshot never
    // carries friendly_fire (see SessionRules), so this sticky value re-applies
    // to the predicted client after every (re)build and reconcile -- same
    // precedent/pitfall as announced_constraint above.
    std::optional<SimRulesData> announced_sim_rules;
    // Every agent's loadout learned from k_agent_loadouts rows and Welcome worlds, cleared on a
    // reconnect and on a map change; loadouts never ride snapshots, so every rebuilt client gets
    // back the cached ones its Welcome's world lacks.
    std::unordered_map<std::uint64_t, AgentLoadout> agent_loadouts;
    auto const restore_loadouts = [&](WorldState const& world) {
        for (auto const& [agent_id, loadout] : agent_loadouts) {
            if (!std::ranges::any_of(world.agents, [&](PlayerState const& agent) {
                    return agent.spawn.agent_id == agent_id;
                })) {
                client->setAgentLoadout(agent_id, loadout);
            }
        }
        for (PlayerState const& agent : world.agents) {
            agent_loadouts[agent.spawn.agent_id] = agent.spawn.loadout;
        }
    };
    auto const adopt_sim_rules = [&](std::vector<std::byte> const& datagram) {
        SimRulesData const r = decodeSimRules(datagram);
        announced_sim_rules = r;
        if (client) client->setMatchOverride(r.friendly_fire);
    };
    // What the connecting box shows: seconds_waiting is
    // measured from the FIRST Hello this attempt sends, not from thread start.
    ConnectProgress connect_progress;
    std::optional<std::chrono::steady_clock::time_point> first_hello_time;
    auto last_hello = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    auto last_wait_notice = last_hello;
    while (!client && !stop_token.stop_requested()) {
        for (auto const& [from, datagram] : link.receive()) {
            try {
                replay.clientMessage(datagram);
                if (messageType(datagram) == MessageType::k_welcome) {
                    local_id = decodeWelcomeAgentId(datagram);
                    setClientReplayViewer(replay, local_id);
                    WorldState world = decodeWelcomeWorld(datagram);
                    client.emplace(*active_map, local_id, world, k_input_log_capacity,
                                   next_action_seq);
                    restore_loadouts(world);
                    session_view.resetRounds();
                    session_view.clearMatchSummaries();
                    event_generation = decodeWelcomeMapGeneration(datagram);
                    if (announced_constraint) client->setConstraintOverride(*announced_constraint);
                    if (announced_sim_rules) {
                        client->setMatchOverride(announced_sim_rules->friendly_fire);
                    }
                    connect_progress.connected = true;
                    session_view.setConnectProgress(connect_progress);
                } else if (messageType(datagram) == MessageType::k_session_info) {
                    adopt_session_info(datagram);
                } else if (messageType(datagram) == MessageType::k_sim_rules) {
                    adopt_sim_rules(datagram);
                } else if (messageType(datagram) == MessageType::k_join_refused) {
                    // The host declined us (server full, or kicked): retrying would just
                    // spin, so say why and give the port back.
                    JoinRefusalReason const reason = decodeJoinRefused(datagram);
                    std::printf("[net] %s:%u refused the join -- %s\n", host_address.c_str(), port,
                                joinRefusalText(reason));
                    connect_progress.refusal = connectRefusalFor(reason);
                    session_view.setConnectProgress(connect_progress);
                    session_view.publish(session_view_buffer);
                    return;
                }
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }
        if (!client) {
            auto const now = std::chrono::steady_clock::now();
            if (now - last_hello >= std::chrono::milliseconds(500)) {
                link.send(encodeHello());
                last_hello = now;
                if (!first_hello_time) first_hello_time = now;
                ++connect_progress.hellos_sent;
                connect_progress.seconds_waiting =
                    std::chrono::duration<double>(now - *first_hello_time).count();
                session_view.setConnectProgress(connect_progress);
                session_view.publish(session_view_buffer);
            }
            if (now - last_wait_notice >= std::chrono::seconds(5)) {
                std::printf("[net] waiting for %s:%u ...\n", host_address.c_str(), port);
                last_wait_notice = now;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
    if (!client) return;  // stop requested while waiting
    link.send(player_info_msg);
    std::printf("[net] connected -- choose a spawn\n");
    session_view.setWorld(client->state(), local_id, Vec3i{}, ui::BodilessKind::k_owed,
                          k_spectator_team);
    session_view.setPresentation(client->presentation());
    session_view.publish(session_view_buffer);

    std::uint64_t last_processed_request_id = 0;
    std::uint64_t last_identity_request_id = 0;
    std::uint64_t last_team_request_id = 0;
    std::uint64_t last_suicide_request_id = 0;
    std::uint64_t last_spawn_release_request_id = 0;
    app::LocalDeathTracker local_death;
    // session_team is declared above (with adopt_session_info, which also needs it).
    // Whether the last team pick WE sent was a spectate request, mirrored the
    // instant it is sent (this client is the only source of its own intent,
    // so there is no round trip to wait out here) -- session_team alone
    // cannot tell a deliberate watch from "no k_stats row seen yet".
    bool watching_by_choice = false;
    auto const current_bodiless_kind = [&] {
        return session_team == k_spectator_team && watching_by_choice ? ui::BodilessKind::k_watching
                                                                      : ui::BodilessKind::k_owed;
    };
    std::uint64_t last_chat_request_id = 0;
    std::uint64_t last_voice_request_id = 0;
    std::deque<ChatLineTag> chat_ring;           // what the overlay shows (see publishChatLine)
    std::deque<MatchEventTag> match_event_ring;  // what the banner overlay shows
    // The server's latest k_match_state, kept sticky: the HUD, the ladder and
    // the spawn-on-promotion rule all read the announcement, never a local
    // recomputation. Unset until the first one arrives (roam shows nothing).
    std::optional<MatchStateData> announced_match_state;
    ui::DuelSpawnIntent spawn_intent;
    // The spawn a promotion re-uses: whatever the player last picked, so a
    // promoted duelist lands back where it chose to be. Unset until the
    // funnel actually sends a SpawnRequest -- see runPhysicsThread's
    // identical field for why this must not default to a placeholder.
    std::optional<SpawnRequestData> last_spawn_request;
    std::int64_t last_applied_snapshot_ns = -1;
    std::int64_t last_welcome_ns = toNanos(client->state().tick);
    // Client lead over the server, in ticks: an input tagged for tick T must be
    // on the server BEFORE it produces T, so the client predicts ahead by the
    // one-way latency + a jitter margin. ADAPTIVE: a lightweight ping/pong
    // measures the effective RTT (transport + the host's ~one tick of polling)
    // every ~500ms, EWMA-smoothed, and the lead follows ceil(rtt/2) + margin --
    // a fixed lead either wastes latency (too big) or drops inputs as late
    // (too small). Resynced against every snapshot below, which also bounds
    // clock drift between the two machines.
    constexpr std::int64_t k_initial_lead_ticks = 6;  // until the first pong lands
    constexpr std::int64_t k_lead_margin_ticks = 2;   // jitter margin over rtt/2
    constexpr std::int64_t k_min_lead_ticks = 2;
    constexpr std::int64_t k_lead_cap_ticks = 20;    // 200ms one-way: something is wrong
    constexpr std::int64_t k_max_lead_ticks = 30;    // runaway clamp (stall/drift)
    constexpr int k_max_predict_steps_per_loop = 4;  // catch-up burst bound
    constexpr std::int64_t k_ping_interval_ns = 500'000'000;
    std::int64_t lead_ticks = k_initial_lead_ticks;
    double rtt_ewma_ns = -1.0;
    auto last_ping_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    std::int64_t target_ns = toNanos(client->tick()) + lead_ticks * k_tick_ns;
    // Projectiles are REMOTE entities: rendered from the authoritative
    // snapshots, not from the predicted world. The client predicts ~RTT ahead,
    // so stepping the host's projectiles forward through that window
    // fast-forwards them into their impact/despawn -- they vanish (while the
    // explosion they spawn survives, since it's static). Reconstructed from
    // reliable events at full rate instead (RemoteProjectileReconstructor,
    // RemoteExplosionFeed below), never sampled from 20 Hz snapshots.
    // Reliable one-shot sub-stream: unwraps the host's envelopes (hit confirms,
    // game events, action verdicts, ...) and acks them. Its clock is this loop's own iteration
    // count -- the stream never reads a wall clock. Resent every iteration until acked: an authored
    // action lost on the wire must still arrive before (or barely after) its tick, so a lost one
    // costs one tick, not a round trip.
    ReliableStream reliable{ReliableStreamConfig{.resend_interval_ticks = 1}};
    std::int64_t reliable_now_ticks = 0;
    RemoteProjectileReconstructor remote_reconstructor(local_id);
    // Remote explosions render from the reliable event stream at full rate
    // (see client/remote_explosion_feed.hpp), not sampled from snapshots.
    RemoteExplosionFeed remote_explosions;
    // Redundant input buffer: we send the last N *stamped* inputs every packet
    // so the server can reconstruct every one despite loss/reorder (tick-tags
    // dedupe re-sends). Without this, a single-tick event -- a disc click's
    // fire edge -- is routinely dropped, while a held signal (chaingun)
    // survives.
    constexpr std::size_t k_input_redundancy = 8;
    std::deque<PlayerControls> input_history;
    CorrectionSmoother smoother;
    // The cadence snapshot parts of recent ticks and the delta baselines: the records of every
    // complete tick, keyed by tick. The ack we send for a complete tick names a base the server
    // may delta against; re-encoding the decoded world reproduces the server's records exactly
    // (the serializer is deterministic and every field round-trips bit-exact), so both ends hold
    // the same baseline without shipping it twice.
    SnapshotIntake snapshot_intake;
    // Sounds split by origin: your OWN shots are predicted locally and get an
    // instant k_local fire; everyone else's shots + all explosions arrive on
    // the reliable event stream and get a k_remote confirmation (so your disc
    // is a crisp local fire, and its blast the server confirms is a remote
    // explosion). Reset together on (re)spawn.
    // Remote explosions this client already played at the reconstructor's detonation.
    LedExplosions led_explosions;
    // Every agent's last observed position, where a k_kill's death cue is placed.
    std::map<std::uint64_t, SoundVec3> kill_positions;
    // Plays each detonation of the reconstructor's last step as a remote explosion now and holds
    // it as led, so the server's own k_explosion for it does not play again.
    auto const lead_detonations = [&] {
        std::int64_t const now_ns = nowNs();
        for (ExplosionEvent const& detonation : remote_reconstructor.detonations()) {
            SoundVec3 const position = toSoundVec3(detonation.position);
            spool.liveSounds()->push(SoundEvent{.kind = SoundKind::k_explosion,
                                                .origin = SoundOrigin::k_remote,
                                                .weapon = detonation.weapon,
                                                .source_id = detonation.owner,
                                                .source_position = position,
                                                .play_at_ns = now_ns,
                                                .tape_epoch_ns = spool.live_epoch_ns});
            led_explosions.lead(detonation.projectile_id, position, now_ns);
        }
    };
    // Lists the remote rounds the reconstructor's last step removed unpublished as ended rounds,
    // so their trails are drawn muzzle to end although no stepped world ever held them.
    auto const add_unseen_rounds = [&] {
        std::vector<EndedRound> ended;
        ended.reserve(remote_reconstructor.unseenEnded().size());
        for (UnseenRemoteRound const& r : remote_reconstructor.unseenEnded()) {
            ended.push_back(EndedRound{r.id, r.weapon, r.muzzle, r.spawn_tick, r.end_position,
                                       r.end_tick, r.owner, r.owner_team});
        }
        session_view.addEndedRounds(ended);
    };
    SoundDiffer local_sound_differ;
    // One edge-detector pass per applied snapshot, fed the snapshot's OWN deployables/tick rather
    // than client->state()'s (which also carries local prediction) -- mines are never locally
    // predicted, so the just-arrived authoritative values are exactly what a host/local pass would
    // have seen.
    MineSoundEdges mine_sound_edges;
    // Applies an authoritative world -- whole or from some of its parts -- through the one
    // shared path: newest-only, feeds the correction smoother, re-anchors the lead target.
    // Remembering baselines and acking happen at the end of each drained batch.
    auto const apply_authoritative = [&](ReceivedSnapshot const& received) {
        WorldState const& snapshot = received.world;
        // A snapshot in flight from before an announced map change, arriving after
        // adopt_session_info dropped `client` and before the fresh k_welcome rebuilds it: there
        // is nothing to apply it to yet.
        if (!client) return;
        std::int64_t const snapshot_ns = toNanos(snapshot.tick);
        if (snapshot_ns <= last_applied_snapshot_ns) return;
        bool const full =
            (received.sections & SnapshotSections::k_full) == SnapshotSections::k_full;
        // Measure how far the reconcile moved the predicted ego; the
        // render-side smoother eases that delta out.
        auto const before = localAgentPositionMm(client->state(), local_id);
        client->applySnapshot(snapshot, full, received.actions_received, received.complete);
        auto const after = localAgentPositionMm(client->state(), local_id);
        if (before && after) {
            smoother.onCorrection(*before, *after);
        } else {
            smoother.reset();  // ego (dis)appeared: nothing to ease
        }
        last_applied_snapshot_ns = snapshot_ns;
        pushMineSoundCues(mine_sound_edges.update(snapshot.deployables, snapshot.tick),
                          SoundOrigin::k_remote, nowNs(), spool.live_epoch_ns, spool.liveSounds());
        // Lead resync: keep the predicted tick `lead_ticks` ahead of the
        // freshest authoritative tick, clamped so a stall or clock drift
        // can't run it away.
        target_ns = std::clamp(target_ns, snapshot_ns + lead_ticks * k_tick_ns,
                               snapshot_ns + k_max_lead_ticks * k_tick_ns);
    };
    // Server-liveness watchdog: snapshots normally arrive at 20 Hz, so ANY
    // stretch of k_server_timeout with zero datagrams means the host is gone
    // (crashed, killed, or the network dropped). The client then freezes the
    // rendered world and Hellos on a slow cadence until the host answers --
    // whether it merely blipped (it still knows our agent) or restarted (we
    // get the unspawned sentinel and go through the picker again).
    constexpr auto k_server_timeout = std::chrono::seconds(3);
    constexpr auto k_reconnect_hello_interval = std::chrono::seconds(1);
    bool connection_lost = false;
    auto last_server_datagram = std::chrono::steady_clock::now();
    auto last_reconnect_hello = last_server_datagram;
    std::vector<PlayerControls> own_controls;
    std::vector<AgentAction> own_actions;
    std::vector<BounceEvent> own_bounces;
    std::vector<BounceEvent> remote_bounces;
    auto next_tick = std::chrono::steady_clock::now();
    app::ProfileInstall const profile_install(profile);
    app::LiveProfilePublisher profile_publisher;
    while (!stop_token.stop_requested()) {
        std::optional<profile::FrameScope> frame_scope;
        frame_scope.emplace();
        ++reliable_now_ticks;
        replay.clientTick();
        std::optional<profile::Scope> receive_scope;
        receive_scope.emplace("session.receive");
        // Unwrap first: reliable envelopes/acks are consumed by the sub-stream,
        // which hands back the inner datagrams it completed, in order. The
        // switch below then dispatches reliable and unreliable arrivals alike.
        std::vector<std::vector<std::byte>> datagrams;
        // While a reconnect's or a map-wait re-Hello's Welcome is outstanding, the host's
        // reliable stream for us restarted at seq 1 but ours still holds the old delivered mark:
        // an envelope met now would be dropped as a duplicate and acked cumulatively, so the host
        // would retire it unseen. Such envelopes are skipped (unacked, so the host resends them),
        // and the stream is reset at the Welcome itself, before anything after it is unwrapped.
        bool reliable_restart_pending = connection_lost || map_wait_hello_sent;
        for (auto& [from, raw] : link.receive()) {
            last_server_datagram = std::chrono::steady_clock::now();
            try {
                if (reliable_restart_pending && !raw.empty()) {
                    MessageType const raw_type = messageType(raw);
                    if (raw_type == MessageType::k_reliable) continue;
                    if (raw_type == MessageType::k_welcome) {
                        reliable.reset();
                        reliable_restart_pending = false;
                    }
                }
                reliable.unwrap(std::move(raw), &datagrams);
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }
        for (std::vector<std::byte> const& datagram : datagrams) {
            try {
                replay.clientMessage(datagram);
                switch (messageType(datagram)) {
                    case MessageType::k_welcome: {
                        // (Re)spawn confirmed: adopt our (possibly new) id + world
                        // -- but only a Welcome NEWER than the last adopted one.
                        // UDP duplicates/reorders; re-adopting a stale Welcome
                        // mid-session would reset prediction to an old world.
                        // EXCEPT after a declared outage: a RESTARTED host's
                        // clock begins near zero again, so the staleness guard
                        // (and every tick-keyed cache) must not compare across
                        // the outage.
                        // A server-administered map change is the same kind
                        // of clock reset as a restart: the fresh world's tick starts back near
                        // zero, so the staleness guard must not compare across it either.
                        WorldState world = decodeWelcomeWorld(datagram);
                        std::int64_t const world_ns = toNanos(world.tick);
                        bool const new_generation =
                            decodeWelcomeMapGeneration(datagram) != event_generation;
                        if (!connection_lost && !awaiting_map_welcome && !new_generation &&
                            world_ns <= last_welcome_ns) {
                            break;
                        }
                        bool const was_reconnect = connection_lost;
                        bool const was_map_change =
                            std::exchange(awaiting_map_welcome, false) || new_generation;
                        // Consumed unconditionally (never left stale-true): the receive loop
                        // above already reset `reliable` for it.
                        map_wait_hello_sent = false;
                        if (connection_lost) {
                            std::printf("[net] reconnected\n");
                            connection_lost = false;
                            replay.clearLive();
                        }
                        // A reconnect's Hello, or a re-Hello while awaiting a map-change Welcome
                        // (GameHost::onHello restarts this joiner's reliable
                        // sequence exactly like a reconnect's Hello does), restarted the host's
                        // reliable sequence at 1: the receive loop above already reset `reliable`
                        // when it met this Welcome, so envelopes after it are judged afresh.
                        // Set, not raised: a reconnect may meet a restarted host whose map
                        // generation starts over.
                        event_generation = decodeWelcomeMapGeneration(datagram);
                        last_welcome_ns = world_ns;
                        std::uint64_t const new_local_id = decodeWelcomeAgentId(datagram);
                        // True exactly once per session: the Welcome that hands
                        // us our first real body (the very first Welcome of all
                        // -- the unspawned sentinel -- is consumed by the
                        // pre-loop handshake above, never reaching this case).
                        bool const first_real_id = local_id == k_unspawned_agent_id &&
                                                   new_local_id != k_unspawned_agent_id;
                        local_id = new_local_id;
                        setClientReplayViewer(replay, new_local_id);
                        // Ordinarily adopt_session_info already reloaded active_map (SessionInfo
                        // and this Welcome are sent the same host tick, in that order); this is
                        // the defensive fallback for the rare reorder where the Welcome is
                        // processed first -- a no-op once the right map is already loaded.
                        reload_map_for(last_announced_map_name);
                        if (client) next_action_seq = client->nextActionSeq();
                        if (was_reconnect || was_map_change) agent_loadouts.clear();
                        // The Welcome carries only our own agent and the flags: within the same
                        // session every other agent, deployable and rubber patch carries over
                        // from the last snapshot, so nothing blinks out on a respawn.
                        WorldState const rebuilt =
                            client && !was_reconnect && !was_map_change
                                ? mergeWelcomeWorld(world, client->lastSnapshot()
                                                               ? *client->lastSnapshot()
                                                               : client->state())
                                : world;
                        client.emplace(*active_map, local_id, rebuilt, k_input_log_capacity,
                                       next_action_seq);
                        restore_loadouts(world);
                        session_view.resetRounds();
                        session_view.clearMatchSummaries();
                        // Re-arm the sticky clamp on the rebuilt client (the
                        // fresh world defaults to clamped until this re-applies).
                        if (announced_constraint)
                            client->setConstraintOverride(*announced_constraint);
                        // Same re-arm for the sticky match override (the fresh
                        // world defaults to live/no-friendly-fire otherwise).
                        if (announced_sim_rules) {
                            client->setMatchOverride(announced_sim_rules->friendly_fire);
                        }
                        // A reconnect or a map change restarts the host's clock and acks, so
                        // held parts and baselines are dead; an ordinary respawn keeps them
                        // (they still match the host's acks) and only skips ticks up to the
                        // Welcome's world. A map change's new generation makes the intake forget
                        // and ignore every part of the old map.
                        if (was_reconnect) snapshot_intake.clear();
                        if (was_reconnect || was_map_change) {
                            last_applied_snapshot_ns = -1;
                        } else {
                            last_applied_snapshot_ns = world_ns;
                        }
                        snapshot_intake.setMapGeneration(decodeWelcomeMapGeneration(datagram));
                        // Remote-entity state (the reliable stream's
                        // delivered-seq cursor, the reconstructed projectiles,
                        // the snapshot interpolation buffer) is about OTHER
                        // agents, not this body -- an ordinary respawn must
                        // leave it alone. The host's reliable stream for this
                        // joiner is keyed by a seq counter that starts the
                        // moment it connects (its game events feed a bodiless
                        // spectator too, not just a spawned body) and only
                        // resets on Hello or a map change -- never on respawn/SpawnRequest.
                        // Resetting our delivered seq on every such Welcome would desync it from
                        // the host's still-advancing counter and silently kill the event stream for
                        // the rest of the session; the reset above covers exactly the reconnect and
                        // map-change cases. The reconstructor and the explosion feed hold no seq
                        // state -- just cached remote entities -- so it's safe (and, for the
                        // reconstructor, necessary to start filtering OUR shots under the new id)
                        // to also rebuild them the one time we learn our first real agent id.
                        if (was_reconnect || first_real_id || was_map_change) {
                            remote_reconstructor = RemoteProjectileReconstructor{local_id};
                            led_explosions.clear();
                            kill_positions.clear();
                            remote_explosions.reset();
                        }
                        // A genuine world reset (never an ordinary respawn, which leaves the
                        // world's own deployables untouched): forget every tracked mine so a
                        // reconnect/map-change doesn't misread an already-armed/alert mine's first
                        // post-reset snapshot as a stale non-rise (see MineSoundEdges' own doc).
                        if (was_reconnect || was_map_change) mine_sound_edges.reset();
                        local_sound_differ.reset();
                        input_history.clear();
                        smoother.reset();  // a (re)spawn is a teleport, not a correction
                        target_ns = world_ns + lead_ticks * k_tick_ns;
                        link.send(player_info_msg);  // (re)announce our identity
                        if (local_id != k_unspawned_agent_id) {
                            std::printf("[net] spawned as agent %llu\n",
                                        static_cast<unsigned long long>(local_id));
                        }
                        break;
                    }
                    case MessageType::k_snapshot_part:
                        // Held until the end of the batch; a malformed part throws into the
                        // catch below like any other bad datagram.
                        snapshot_intake.add(datagram);
                        break;
                    case MessageType::k_roster: {
                        // The host's known names/colors; agents without an
                        // entry are bots (named render-side).
                        session_view.setRoster(decodeRoster(datagram));
                        break;
                    }
                    case MessageType::k_spawn_markers: {
                        // Every known player's reserved spawn -- draw them all in the map-select
                        // overlay, own included (the map screen draws its own exclusion ring too).
                        std::vector<SpawnMarkerTag> markers;
                        for (SpawnMarkerEntryData const& e : decodeSpawnMarkers(datagram)) {
                            markers.push_back(toSpawnMarkerTag(e));
                        }
                        session_view.setSpawnMarkers(std::move(markers));
                        break;
                    }
                    case MessageType::k_stats: {
                        // Authoritative scoreboard rows from the host.
                        std::vector<PlayerScore> scores;
                        for (ScoreEntryData const& e : decodeStats(datagram)) {
                            if (e.agent_id == local_id) session_team = e.team_id;
                            scores.push_back(toPlayerScore(e));
                        }
                        session_view.setStats(std::move(scores));
                        break;
                    }
                    case MessageType::k_session_info:
                        // The session clamp: feed the sticky override + tell the
                        // app which view toggles the session allows.
                        adopt_session_info(datagram);
                        break;
                    case MessageType::k_sim_rules:
                        // The announced phase + friendly_fire: feed the sticky
                        // match override (see GameClient::setMatchOverride).
                        adopt_sim_rules(datagram);
                        break;
                    case MessageType::k_match_state:
                        // The authoritative match state: scores, phase clock and
                        // the ladder for the HUD, plus the mode's own team_count
                        // -- not a local config guess, which is
                        // what the team picker must offer from.
                        announced_match_state = decodeMatchState(datagram);
                        if (!mode_changes_baseline) {
                            mode_changes_baseline = announced_match_state->mode_changes;
                        }
                        if (announced_match_state->mode_changes - *mode_changes_baseline !=
                            mode_changes) {
                            mode_changes =
                                announced_match_state->mode_changes - *mode_changes_baseline;
                            watching_by_choice = false;
                            session_view.setModeChanges(mode_changes);
                        }
                        // SessionInfo carries no team_count of its own (see adopt_session_info's
                        // own comment) -- update ONLY team_count, keeping the session info as-is.
                        session_view.setSession(session_view.current().session,
                                                announced_match_state->team_count);
                        break;
                    case MessageType::k_match_event: {
                        // A one-shot round transition / promotion / elimination:
                        // straight to the banner overlay. A kill of this client counts a local
                        // death and may start a kill-cam at the buffer's current head.
                        MatchEventData const event = decodeMatchEvent(datagram);
                        pushMatchEvent(event, nowNs(), &match_event_ring);
                        if (std::optional<SoundKind> const cue = flagCueFor(event)) {
                            spool.liveSounds()->push(
                                SoundEvent{.kind = *cue,
                                           .play_at_ns = nowNs(),
                                           .tape_epoch_ns = spool.live_epoch_ns});
                        }
                        for (SoundEvent const& kill_event :
                             killSoundEvents(event,
                                             local_id != k_unspawned_agent_id
                                                 ? std::optional<std::uint64_t>{local_id}
                                                 : std::nullopt,
                                             kill_positions, nowNs(), spool.live_epoch_ns)) {
                            spool.liveSounds()->push(kill_event);
                        }
                        std::optional<app::DeathCause> const cause =
                            local_id != k_unspawned_agent_id ? local_death.observe(event, local_id)
                                                             : std::nullopt;
                        if (cause) {
                            if (std::optional<app::PendingKillCam> pending = app::pendingKillCamFor(
                                    *cause, event, kill_cam,
                                    spawnHoldFromDelay(
                                        session_view.current().session.respawn_delay_s),
                                    replay.liveHead())) {
                                spool.pending_killcam = pending;
                            }
                        }
                        break;
                    }
                    case MessageType::k_match_summary:
                        session_view.setMatchSummary(decodeMatchSummary(datagram), nowNs());
                        break;
                    case MessageType::k_chat_line:
                        // A line the SERVER decided we may see (all-chat, or
                        // team chat from our own team): straight to the overlay.
                        publishChatLine(decodeChatLine(datagram), nowNs(), &chat_ring,
                                        &session_view);
                        break;
                    case MessageType::k_voice_line: {
                        VoiceDelivery const delivery = decodeVoiceLine(datagram);
                        publishChatLine(voiceChatLine(delivery), nowNs(), &chat_ring,
                                        &session_view);
                        spool.liveSounds()->push(voiceLineSound(
                            delivery, client ? client->state().agents : std::vector<PlayerState>{},
                            nowNs(), spool.live_epoch_ns));
                        break;
                    }
                    case MessageType::k_hit_confirm: {
                        HitConfirmData const confirm = decodeHitConfirm(datagram);
                        session_view.setHit(HitConfirmation{true, nowNs()});
                        spool.liveSounds()->push(
                            hitConfirmSoundEvent(confirm, nowNs(), spool.live_epoch_ns));
                        break;
                    }
                    case MessageType::k_damage_taken:
                        spool.liveSounds()->push(hurtSoundEvent(decodeDamageTaken(datagram),
                                                                nowNs(), spool.live_epoch_ns));
                        break;
                    case MessageType::k_pong: {
                        // RTT sample: our monotonic-clock stamp came back.
                        auto const now_tp = std::chrono::steady_clock::now();
                        std::int64_t const now_epoch_ns =
                            std::chrono::duration_cast<std::chrono::nanoseconds>(
                                now_tp.time_since_epoch())
                                .count();
                        std::int64_t const sample_ns = now_epoch_ns - decodePong(datagram);
                        if (sample_ns >= 0) {
                            rtt_ewma_ns =
                                rtt_ewma_ns < 0.0
                                    ? static_cast<double>(sample_ns)
                                    : rtt_ewma_ns * 0.875 + static_cast<double>(sample_ns) * 0.125;
                            std::int64_t const half_rtt_ticks =
                                (static_cast<std::int64_t>(rtt_ewma_ns) / 2 + k_tick_ns - 1) /
                                k_tick_ns;
                            lead_ticks = std::clamp(half_rtt_ticks + k_lead_margin_ticks,
                                                    k_min_lead_ticks, k_lead_cap_ticks);
                            session_view.setPing(NetworkPing{true, rtt_ewma_ns / 1'000'000.0});
                        }
                        break;
                    }
                    case MessageType::k_game_events: {
                        // Reliable game events (fire/explosion/despawn) for remote projectile
                        // reconstruction + remote sounds, through the reliable stream (which
                        // acks them).
                        // A batch of another world than the adopted Welcome's is stale: dropped.
                        if (decodeGameEventsMapGeneration(datagram) != event_generation) break;
                        std::vector<NetGameEvent> const delivered = decodeGameEvents(datagram);
                        MovementConstraint const constraint =
                            announced_constraint.value_or(MovementConstraint{});
                        remote_reconstructor.ingest(delivered, constraint);
                        remote_explosions.ingest(delivered);
                        for (SoundEvent const& event : liveNetEventSounds(
                                 delivered, local_id,
                                 client ? client->state().agents : std::vector<PlayerState>{},
                                 nowNs(), spool.live_epoch_ns, &led_explosions)) {
                            spool.liveSounds()->push(event);
                        }
                        break;
                    }
                    case MessageType::k_team_assigned:
                        // The server's answer to our k_auto_team request: the
                        // team it put us on, learned here because an id-less
                        // joiner has no roster/stats row to read one from.
                        {
                            TeamAssignedData const assigned = decodeTeamAssigned(datagram);
                            session_team = assigned.team_id;
                            if (assigned.forced) {
                                session_view.setForcedTeamMoves(++forced_team_moves);
                                watching_by_choice = assigned.team_id == k_spectator_team;
                            }
                            break;
                        }
                    case MessageType::k_agent_loadouts:
                        // Loadouts ride only the Welcome and these reliable rows (the full set on
                        // join and map change, then changes): cached for every rebuilt client.
                        for (AgentLoadoutEntryData const& entry : decodeAgentLoadouts(datagram)) {
                            agent_loadouts[entry.agent_id] = entry.loadout;
                            if (client) client->setAgentLoadout(entry.agent_id, entry.loadout);
                        }
                        break;
                    case MessageType::k_action_verdicts:
                        // The host's answers about our authored actions: a late one replays at
                        // its applied tick, a refused one (and its predicted rounds) goes now.
                        if (client) client->applyVerdicts(decodeActionVerdicts(datagram));
                        break;
                    case MessageType::k_join_refused:
                        // Refused mid-session (a reconnect into a now-full
                        // server): the session is over, so stop rather than
                        // re-Hello forever.
                        {
                            JoinRefusalReason const reason = decodeJoinRefused(datagram);
                            std::printf("[net] %s:%u ended the session -- %s\n",
                                        host_address.c_str(), port, joinRefusalText(reason));
                            connect_progress.refusal = connectRefusalFor(reason);
                            session_view.setConnectProgress(connect_progress);
                            session_view.publish(session_view_buffer);
                            return;
                        }
                    default:
                        break;  // client never receives hello/input/spawn_request
                }
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }

        // The batch's snapshot parts: apply the newest tick whose part 0 arrived, whole or
        // partial. An incomplete tick missing our own agent while we have one is treated as a
        // lost snapshot (a replay from the predicted state would reject our own logged shots):
        // last_applied_snapshot_ns stays and its parts stay held, so a late part can still
        // complete it. Then every complete tick is remembered as a baseline and acked.
        if (std::optional<ReceivedSnapshot> const received =
                snapshot_intake.takeNewest(last_applied_snapshot_ns)) {
            auto const holds_local = [&](WorldState const& world) {
                return std::ranges::any_of(world.agents, [&](PlayerState const& agent) {
                    return agent.spawn.agent_id == local_id;
                });
            };
            bool const lacks_own_agent =
                !received->complete && client && local_id != k_unspawned_agent_id &&
                holds_local(client->state()) && !holds_local(received->world);
            if (!lacks_own_agent) apply_authoritative(*received);
        }
        for (std::int64_t const tick : snapshot_intake.rememberComplete()) {
            link.send(encodeSnapshotAck(tick));
        }

        receive_scope.reset();

        // Reliable sub-stream: the cumulative ack we owe the host (and any
        // client-originated reliable payload, once there is one).
        for (std::vector<std::byte>& outgoing : reliable.drainOutgoing(reliable_now_ticks)) {
            link.send(std::move(outgoing));
        }

        // Replay keys (F9 toggle, F10 ring save): reported on the console.
        if (replay_buffer != nullptr) {
            ReplayRequest const replay_request = replay_buffer->read();
            if (replay_request.request_id != 0 &&
                replay_request.request_id != last_replay_request_id) {
                last_replay_request_id = replay_request.request_id;
                if (replay_map_name) {
                    std::printf("[replay] %s\n",
                                runReplayRequest(replay, replay_request.kind).c_str());
                } else {
                    std::printf("[replay] no map announced yet\n");
                }
            }
        }

        // Everything below reads/predicts/publishes the predicted client -- absent while a
        // just-announced map change is awaiting its fresh k_welcome; this
        // iteration simply skips it (adopt_session_info already published a bodiless view, and
        // the host resends the Welcome within the same tick it dropped SessionInfo, so this
        // branch normally lasts zero iterations). If the pair was lost outright, re-Hello on
        // the same 500ms cadence the initial handshake uses -- GameHost::onHello answers a
        // known peer with a fresh k_session_info + k_welcome for its KEPT id (never a new one),
        // so this recovers without a full reconnect.
        if (!client) {
            if (awaiting_map_welcome) {
                auto const now = std::chrono::steady_clock::now();
                if (now - last_hello >= std::chrono::milliseconds(500)) {
                    link.send(encodeHello());
                    last_hello = now;
                    map_wait_hello_sent = true;
                }
            }
            frame_scope.reset();
            next_tick += std::chrono::nanoseconds(k_tick_ns);
            std::this_thread::sleep_until(next_tick);
            continue;
        }
        // Liveness: declare the host lost after a silent stretch no healthy
        // session ever shows (snapshots alone arrive every 50ms).
        auto const loop_now = std::chrono::steady_clock::now();
        if (!connection_lost && loop_now - last_server_datagram >= k_server_timeout) {
            connection_lost = true;
            std::printf("[net] connection to %s:%u lost -- retrying...\n", host_address.c_str(),
                        port);
        }

        own_controls.clear();
        own_actions.clear();
        own_bounces.clear();
        remote_bounces.clear();
        bool release_requested = false;
        if (connection_lost) {
            // Outage mode: freeze (no prediction, no input/ping traffic -- and
            // the respawn buffer is deliberately NOT consumed, so a picker
            // click made during the outage fires right after reconnecting).
            // Just knock on a slow cadence; the Welcome handler above ends the
            // outage.
            if (loop_now - last_reconnect_hello >= k_reconnect_hello_interval) {
                link.send(encodeHello());
                last_reconnect_hello = loop_now;
            }
        } else {
            // Latency probe on cadence (the host echoes it as a pong, above).
            if (loop_now - last_ping_time >= std::chrono::nanoseconds(k_ping_interval_ns)) {
                link.send(encodePing(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         loop_now.time_since_epoch())
                                         .count()));
                last_ping_time = loop_now;
            }

            // A bird's-eye spawn pick (main thread) -> ask the server to spawn us. This message
            // IS the reservation announcement: a reserve_only request (the
            // M-while-alive re-pick) still sends it, updating the marker without touching the
            // body. last_spawn_request is updated unconditionally, reserve_only included -- a
            // promotion replaying it (below) must use the player's LATEST pick, matching
            // GameHost::respawnLocal's own m_local_last_spawn_request and a joiner's
            // Joiner::last_spawn_request (game_host.cpp's k_spawn_request handler), both
            // themselves unconditional.
            RespawnRequest const respawn = respawn_buffer->read();
            if (respawn.request_id != last_processed_request_id) {
                last_processed_request_id = respawn.request_id;
                bool const clamped = !announced_constraint || announced_constraint->clamped();
                SpawnRequestData const request = spawnRequestFor(respawn, clamped);
                last_spawn_request = request;  // what a promotion respawns us at
                last_spawn_request->hold_until_release = false;
                link.send(encodeSpawnRequest(request));
            }

            // Spawn-on-promotion: the ladder gave us a duelist slot but the
            // server never builds a body, so warmup/intermission waits for us
            // until we ask. One request per promotion (with a slow retry, since
            // a spawn request is unreliable).
            if (announced_match_state) {
                bool const has_body =
                    local_id != k_unspawned_agent_id && worldHasAgent(client->state(), local_id);
                if (spawn_intent.poll(duelSpawnState(*announced_match_state, session_team, has_body,
                                                     last_spawn_request.has_value()),
                                      nowNs())) {
                    link.send(encodeSpawnRequest(*last_spawn_request));
                }
            }

            // Team pick: one-shot intent, so it goes through the reliable
            // sub-stream (a dropped datagram would silently leave the player on
            // the wrong team). The server validates it; the accepted assignment
            // comes back on the next snapshot as AgentSpawn::team_id.
            TeamRequest const team_request = team_buffer->read();
            if (team_request.request_id != 0 && team_request.request_id != last_team_request_id) {
                last_team_request_id = team_request.request_id;
                watching_by_choice =
                    team_request.spectate && !ui::isLocalDuelist(session_view.current().match);
                TeamRequestData data;
                data.kind = team_request.spectate    ? TeamRequestKind::k_spectate
                            : team_request.auto_pick ? TeamRequestKind::k_auto_team
                                                     : TeamRequestKind::k_join_team;
                data.team_id =
                    team_request.spectate || team_request.auto_pick ? 0 : team_request.team_id;
                reliable.send(encodeTeamRequest(data));
            }

            // Suicide: a one-shot like the team pick (a dropped datagram would
            // leave the player alive with the picker open), so it rides the
            // reliable sub-stream too. The server owns the kill; the death
            // reaches us as the next snapshot's missing body.
            SuicideRequest const suicide_request = suicide_buffer->read();
            if (suicide_request.request_id != 0 &&
                suicide_request.request_id != last_suicide_request_id) {
                last_suicide_request_id = suicide_request.request_id;
                reliable.send(encodeSuicideRequest());
                local_death.ego_suicide_requested = true;
            }

            // SPAWN NOW: a one-shot like the suicide, so it rides the reliable
            // sub-stream too; a running kill-cam ends on this iteration's publish.
            if (spawn_release_buffer != nullptr) {
                SpawnReleaseRequest const release = spawn_release_buffer->read();
                if (release.request_id != 0 &&
                    release.request_id != last_spawn_release_request_id) {
                    last_spawn_release_request_id = release.request_id;
                    reliable.send(encodeSpawnRelease());
                    release_requested = true;
                }
            }

            // Chat: a one-shot like the team pick, so it rides the reliable
            // sub-stream too. The server sanitizes/validates it and sends back
            // the k_chat_line -- nothing is shown locally until it does.
            ChatRequest const chat_request = chat_buffer->read();
            if (chat_request.request_id != 0 && chat_request.request_id != last_chat_request_id) {
                last_chat_request_id = chat_request.request_id;
                reliable.send(encodeChat(ChatMessage{chat_request.scope, chat_request.text}));
            }

            if (voice_buffer != nullptr) {
                VoiceRequest const voice_request = voice_buffer->read();
                if (voice_request.request_id != 0 &&
                    voice_request.request_id != last_voice_request_id) {
                    last_voice_request_id = voice_request.request_id;
                    reliable.send(encodeVoiceCall(voice_request.call));
                }
            }

            // Live identity edit (config menu): re-announce it to the host,
            // which rebroadcasts the roster -- same message as the initial
            // announce, just re-sent outside the join handshake.
            IdentityRequest const identity_request = identity_buffer->read();
            if (identity_request.request_id != 0 &&
                identity_request.request_id != last_identity_request_id) {
                last_identity_request_id = identity_request.request_id;
                player_info_msg =
                    encodePlayerInfo(toAgentIdentity(identity_request.identity, k_ego_agent_id));
                link.send(player_info_msg);
            }

            // Predict toward the lead target: normally one step per loop, a
            // bounded burst when catching up (post-Welcome ramp / after a
            // stall), zero when ahead (server slowed / clock drift) -- the
            // resync above re-anchors the target to the authoritative tick
            // either way. Each step logs + ships the STAMPED input; the
            // tick-tag is what the server applies it at.
            std::optional<profile::Scope> predict_scope;
            predict_scope.emplace("session.client_predict");
            PlayerInputState const input = input_buffer->consume();
            target_ns += k_tick_ns;
            for (int steps = 0;
                 steps < k_max_predict_steps_per_loop && toNanos(client->tick()) < target_ns;
                 ++steps) {
                std::vector<AgentDebugSample> predicted_debug;
                // ISSUE 26-07-03-02 Predict own shots client-side and roll back rejected placements
                PredictedTick const predicted = client->predict(input, &predicted_debug);
                if (predicted.local_hit) {
                    spool.liveSounds()->push(
                        hitSoundEvent(SoundKind::k_hit_local, nowNs(), spool.live_epoch_ns));
                }
                for (SoundEvent const& event :
                     meleeSwingSounds(predicted.melee_swings, client->state().agents,
                                      SoundOrigin::k_local, nowNs(), spool.live_epoch_ns)) {
                    spool.liveSounds()->push(event);
                }
                {
                    // The ledger sees what the renderer draws: remote rounds from the
                    // reconstructor (stepped to this predicted tick; the per-loop step below is
                    // then a no-op), own rounds from the predicted world.
                    WorldState const& predicted_world = client->state();
                    remote_reconstructor.step(client->tick(), *active_map,
                                              announced_constraint.value_or(MovementConstraint{}),
                                              predicted_world.deployables, predicted_world.agents,
                                              predicted_world.rubber_patches);
                    remote_bounces.insert(remote_bounces.end(),
                                          remote_reconstructor.bounces().begin(),
                                          remote_reconstructor.bounces().end());
                    lead_detonations();
                    add_unseen_rounds();
                    WorldState observed;
                    observed.tick = predicted_world.tick;
                    observed.projectiles = remote_reconstructor.projectiles();
                    for (ProjectileState const& p : predicted_world.projectiles) {
                        if (p.spawn.owner == local_id) observed.projectiles.push_back(p);
                    }
                    session_view.observeRounds(observed);
                }
                session_view.setAgentDebug(std::move(predicted_debug));
                input_history.push_back(predicted.controls);
                own_controls.push_back(predicted.controls);
                own_actions.insert(own_actions.end(), predicted.actions.begin(),
                                   predicted.actions.end());
                own_bounces.insert(own_bounces.end(), predicted.bounces.begin(),
                                   predicted.bounces.end());
                while (input_history.size() > k_input_redundancy) input_history.pop_front();
                // The tick's authored actions ride the reliable stream (resent every tick until
                // acked), one k_actions message per predicted tick that acted.
                if (!predicted.actions.empty()) reliable.send(encodeActions(predicted.actions));
            }
            predict_scope.reset();
            // Ship the last N stamped controls (redundant) so the server never
            // misses one; duplicate tags collapse server-side.
            if (!input_history.empty()) {
                link.send(encodeInputs(
                    std::vector<PlayerControls>(input_history.begin(), input_history.end())));
            }
            for (std::vector<std::byte>& outgoing : reliable.drainOutgoing(reliable_now_ticks)) {
                link.send(std::move(outgoing));
            }
        }
        std::optional<profile::Scope> publish_scope;
        publish_scope.emplace("session.publish");
        replay.clientOwnTick(own_controls, own_actions);

        // Render predicted agents (smooth local ego) but authoritative remote
        // entities: remote projectiles from RemoteProjectileReconstructor,
        // remote explosions from RemoteExplosionFeed -- both reconstructed at
        // full rate from reliable events (their own headers explain the
        // tick-stamping), never sampled from 20 Hz snapshots.
        //
        // OWN-SHOT PREDICTION: projectiles owned by the local agent render
        // from the PREDICTED world -- the sim already simulates them at 100 Hz
        // from the tick the fire input produced, with the same deterministic
        // id the server will mint ((agent_id << 32) | counter). The
        // reconstructor skips them at ingest (own owner id), so they only
        // ever come from here, appended once below.
        WorldState render_world = client->state();
        std::vector<ProjectileState> own_shots;
        for (ProjectileState const& p : render_world.projectiles) {
            if (p.spawn.owner == local_id) own_shots.push_back(p);
        }
        // Own shots fire instantly (predicted): a local-origin sound the tick
        // they spawn, before the server ever confirms them.
        local_sound_differ.emit(own_shots, {}, render_world.agents, SoundOrigin::k_local, nowNs(),
                                spool.live_epoch_ns, spool.liveSounds());
        // Overwrite wholesale (never merged): the feed is the sole source of
        // remote explosions (see client/remote_explosion_feed.hpp).
        remote_explosions.prune(client->tick());
        render_world.explosions = remote_explosions.explosions();
        {
            // Advance reconstructed remote projectiles to the client's tick.
            MovementConstraint const constraint =
                announced_constraint.value_or(MovementConstraint{});
            // ISSUE 26-11-05-00 A remote round first published by the loop's second reconstructor
            // step gets no trail
            remote_reconstructor.step(client->tick(), *active_map, constraint,
                                      render_world.deployables, render_world.agents,
                                      client->state().rubber_patches);
            remote_bounces.insert(remote_bounces.end(), remote_reconstructor.bounces().begin(),
                                  remote_reconstructor.bounces().end());
            lead_detonations();
            add_unseen_rounds();
            led_explosions.prune(nowNs());
        }
        recordDeducedBounces(own_bounces, remote_bounces, event_generation, replay);
        for (SoundEvent const& event :
             bounceSoundEvents(own_bounces, SoundOrigin::k_local, nowNs(), spool.live_epoch_ns)) {
            spool.liveSounds()->push(event);
        }
        for (SoundEvent const& event : bounceSoundEvents(remote_bounces, SoundOrigin::k_remote,
                                                         nowNs(), spool.live_epoch_ns)) {
            spool.liveSounds()->push(event);
        }
        // Remote projectiles are the reconstructor's full-rate output; own
        // predicted shots come from GameClient.
        render_world.projectiles.clear();
        render_world.projectiles.insert(render_world.projectiles.end(),
                                        remote_reconstructor.projectiles().begin(),
                                        remote_reconstructor.projectiles().end());
        render_world.projectiles.insert(render_world.projectiles.end(), own_shots.begin(),
                                        own_shots.end());
        smoother.decay();
        replay.clientWorld(render_world, client->presentation());
        session_view.setReplayStatus(replay.status());
        session_view.setWorld(render_world, local_id, smoother.offsetMm(), current_bodiless_kind(),
                              session_team);
        session_view.setPresentation(client->presentation());
        local_death.observeBody(session_view.current().local.has_body);
        session_view.setLocalDeath(local_death.view);
        // Match HUD + banners, from the server's announcement only. The phase
        // deadline is on the authoritative clock, so it is measured against the
        // newest applied snapshot's tick, never the predicted one.
        if (announced_match_state) {
            session_view.setMatch(makeMatchView(
                *announced_match_state,
                last_applied_snapshot_ns >= 0 ? last_applied_snapshot_ns : toNanos(client->tick()),
                local_id, session_team, match_event_ring));
        }
        // Continuous loops for every audible agent: the ego predicted, the remotes' loop inputs
        // from the newest applied snapshot (prediction runs them with empty controls) at their
        // rendered position.
        SoundScene live_scene = collectSoundScene(
            withSnapshotLoopFields(render_world, client->lastSnapshot(), local_id),
            TapeState{1.0, spool.live_epoch_ns}, nowNs());
        observeAgentPositions(render_world.agents, &kill_positions);

        // The tick's one atomic publish (see runPhysicsThread's identical tail comment): the live
        // view, or the rewind buffer's while spooled.
        session_view.setSessionProfile(profile_publisher.refresh(profile, profile::nowNs()));
        publishLiveOrSpooled(&spool, replay, playback_commands, killcam_requests, release_requested,
                             &session_view, std::move(live_scene), session_view_buffer, sound_queue,
                             scene_queue);
        publish_scope.reset();
        frame_scope.reset();

        next_tick += std::chrono::nanoseconds(k_tick_ns);
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace unbound
