/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_session.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/record_feed.hpp"
#include "src/unbound/server/round_end_respawn.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/correction_smoother.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/local_commands.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/local_record.hpp"
#include "src/unbound/session/local_respawn.hpp"
#include "src/unbound/session/local_voice.hpp"
#include "src/unbound/session/mine_sound_edges.hpp"
#include "src/unbound/session/request_cursor.hpp"
#include "src/unbound/session/session_agent.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_replay.hpp"
#include "src/unbound/session/session_sounds.hpp"
#include "src/unbound/session/session_tuning.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/session/step_timing_scopes.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/tutorial/channels.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {

namespace {

constexpr std::int64_t k_tick_ns = k_physics_tick_ns;

// ISSUE 26-12-21-07 No test fixture runs the tutorial director in local play
// Local playtest with simulated ping (runPhysicsThread's `simulated_ping_ms`, the round-trip).
// When > 0, the render/input path runs through a GameClient that predicts locally and reconciles
// against the in-process authoritative GameServer over a LoopbackLink carrying this round-trip
// latency -- so you feel client-side prediction + snapshot correction on a single machine, no
// second process needed. 0 renders the server authoritatively (the zero-latency listen-server
// path). The link is an in-process Channel; UdpChannel is the drop-in for actual remote play.
//
// Inputs are tick-tagged (GameClient::predict stamps each with the tick it
// produces; GameServer::queueControls applies it at exactly that tick), and the
// client runs a fixed lead ahead of the server so tags arrive in time -- with
// that alignment a correct prediction reconciles as a no-op (covered by
// net_session_test). Genuinely mispredicted corrections are eased out
// render-side by the CorrectionSmoother (session/correction_smoother.hpp).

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

/// \brief Render-side scoreboard rows of the authoritative server: scoreEntries through
///   toPlayerScore. Every known id keeps a row (spectators included -- the row is also
///   how a pure client learns its own team); the scoreboard drops the spectators on draw.
std::vector<PlayerScore> scoresFromServer(GameServer const& server) {
    std::vector<ScoreEntryData> const entries = scoreEntries(server);
    std::vector<PlayerScore> out;
    out.reserve(entries.size());
    for (ScoreEntryData const& entry : entries) out.push_back(toPlayerScore(entry));
    return out;
}

}  // namespace

PlayerScore tutorScoreRow() {
    return PlayerScore{.agent_id = tutorial::k_tutor_agent_id, .team_id = k_spectator_team};
}

// ISSUE 26-08-04-07 Simulated-ping local mode lacks the reliable event channel
void runPhysicsThread(
    std::stop_token stop_token, LatchedInputBuffer* input_buffer,
    SnapshotBuffer<SessionView>* session_view_buffer,
    SnapshotBuffer<RespawnRequest>* respawn_buffer,
    SnapshotBuffer<IdentityRequest>* identity_buffer,
    SnapshotBuffer<ConstraintRequest>* constraint_buffer, SnapshotBuffer<TeamRequest>* team_buffer,
    SnapshotBuffer<SuicideRequest>* suicide_buffer, SnapshotBuffer<ChatRequest>* chat_buffer,
    SoundQueue* sound_queue, SoundSceneQueue* scene_queue, GameMap const* map, std::string map_name,
    PlayerState initial_state, Slice initial_slice, PlayerIdentity local_identity,
    ModeRules mode_rules, std::int32_t ctf_overtime_min, double respawn_delay_s, int bots,
    int bot_team, int simulated_ping_ms, tutorial::TutorialChannels tutorial,
    SnapshotBuffer<app::TimeScale> const* time_scale_buffer,
    SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
    profile::ThreadProfile* profile, SnapshotBuffer<VoiceRequest> const* voice_buffer,
    SnapshotBuffer<PollActionRequest> const* poll_buffer,
    SnapshotBuffer<ReplayRequest>* replay_buffer, std::optional<replay::Settings> replay_settings) {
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
    std::vector<AgentIdentity> roster_tags;
    auto const publish_local_tag = [&] {
        roster_tags = {toAgentIdentity(local_identity, k_ego_agent_id)};
        if (tutorial.director != nullptr) {
            std::vector<AgentIdentity> const tutorial_tags = tutorial.director->rosterIdentities();
            roster_tags.insert(roster_tags.end(), tutorial_tags.begin(), tutorial_tags.end());
        }
        session_view.setRoster(roster_tags);
    };
    publish_local_tag();
    // Fixed seed so the bot layout is deterministic per session (the whole
    // sim is deterministic); re-drawn on each respawn.
    std::mt19937 bot_rng(0xB0715EEDu);
    std::vector<BotEntry> bot_roster =
        seedBotRoster(bots, requestedBotTeam(bot_team), k_ego_agent_id + 1);
    ModeRules const configured_rules = mode_rules;
    RuleOverlay rule_overlay;
    std::string running_preset;
    std::uint32_t forced_team_moves = 0;
    std::uint32_t mode_changes = 0;
    std::uint32_t respawn_refusals = 0;
    // Listen-server: the app hosts the authoritative GameServer (the same
    // stepWorld kernel a networked server runs). The world is pre-composed with
    // the host ego (k_ego_agent_id) + bots.
    //
    // With simulated_ping_ms == 0 the host renders the server's authoritative
    // state directly (zero latency, no prediction). With it > 0 we instead run
    // the *remote-client* path locally: a GameClient predicts the ego forward
    // and reconciles against the server's snapshots, which travel a LoopbackLink
    // carrying the configured latency -- exactly the code a networked client
    // runs, so a single machine can playtest prediction + correction.
    constexpr std::size_t k_client_history_capacity = 256;
    int const latency_ticks =
        std::max(simulated_ping_ms, 0) / 2 / static_cast<int>(k_tick_ns / 1'000'000);
    bool const networked = simulated_ping_ms > 0;
    // The client predicts this many ticks ahead of the server, so an input
    // tagged for tick T is on the server's side before the server produces T
    // (one-way latency + one tick of margin). Ramped up over the first loops
    // (bounded predict steps below), not jumped in one burst.
    // ISSUE 26-07-06-00 Sub-tick fire offsets and late-input client lead
    int const client_lead_ticks = latency_ticks + 1;
    // The simulated path's round-trip is a configured value, not something to
    // measure -- publish it once for the HUD; unavailable when not networked
    // (renders as "local").
    session_view.setPing(NetworkPing{networked, static_cast<double>(simulated_ping_ms)});

    // The session always STARTS clamped to initial_slice (session_constraint below is declared
    // clampedTo(initial_slice) too) -- matched here explicitly since it is not yet in scope.
    GameServer server(
        *active_map,
        makeWorld(initial_state, initial_slice, clampedTo(initial_slice), *active_map, bot_rng,
                  resolvedRoster(bot_roster, mode_rules.team_count), bot_spawn_hold),
        k_server_history_capacity);
    server.setModeRules(mode_rules);
    // The scoreboard's server-owned name for the ego -- set once here (unlike the host thread's
    // setLocalIdentity, which re-sets it on every live identity edit too); local play has no
    // other client to disagree with it.
    server.setAgentName(k_ego_agent_id, local_identity.name);
    // Every session joins bodiless: makeWorld's ego is removed again right
    // here, and the app's join funnel (team -> loadout -> spawn) is what builds
    // the first body. Nothing else may.
    server.assignSpectator(k_ego_agent_id);
    RequestCursor respawn_cursor;
    // The session's current movement mode, driven by the constraint_buffer
    // channel below and re-pointed by each accepted respawn. Starts clamped to
    // the initial slice until the app requests otherwise.
    MovementConstraint session_constraint = clampedTo(initial_slice);
    RequestCursor constraint_cursor;
    RequestCursor identity_cursor;
    RequestCursor team_cursor;
    RequestCursor suicide_cursor;
    RequestCursor spawn_release_cursor;
    app::LocalDeathTracker local_death;
    // The ego's accepted team, mirrored from the server: the session's own
    // read of the choice (and the spectator sentinel) between ticks. Starts
    // spectating: a session has no body until the join funnel picks a team.
    std::uint8_t session_team = k_spectator_team;
    // Whether the CURRENT spectator sentinel was asked for (a TeamRequest with
    // spectate=true) rather than just never-yet-replaced -- the bit
    // session_team alone cannot carry, since a fresh join and a deliberate
    // watch both sit on k_spectator_team. Feeds the BodilessKind this thread
    // publishes (see sessionBodilessKind, session/session_agent.hpp).
    bool watching_by_choice = false;
    RequestCursor chat_cursor;
    RequestCursor voice_cursor;
    RequestCursor poll_cursor;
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
    // The last spawn request served to respawnLocalEgo: a death of the ego is answered with it,
    // held until release. Unset again once its spot is lost (spawnSpotLost).
    std::optional<RespawnRequest> last_respawn;

    // Only constructed in networked mode; sit empty otherwise.
    std::optional<LoopbackLink> link;
    std::optional<GameClient> client;
    std::int64_t last_applied_snapshot_ns = -1;
    std::int64_t target_client_ns = 0;  // the predicted tick the client paces toward
    CorrectionSmoother smoother;
    OwnRoundOffsets own_round_offsets;
    RemoteCorrections remote_corrections;
    RemoteLookSmoother remote_looks;
    // Single machine: the rendered world is this machine's own truth, so all
    // its fire/explosion sounds are local-origin.
    SoundDiffer sound_differ;
    // Mines are never predicted separately from the server's own world (unlike projectiles/
    // explosions above): the SAME server state feeds this regardless of networked, once per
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
        conditions.latency_ticks = latency_ticks;
        link.emplace(conditions);
        std::uint64_t const next_action_seq = client ? client->nextActionSeq() : 1;
        client.emplace(*active_map, k_ego_agent_id, server.state(), k_client_history_capacity,
                       next_action_seq);
        // The predicting ego authors its actions; the in-process server applies them.
        server.setAuthored(k_ego_agent_id);
        // The fresh predicted client inherits the session's movement mode --
        // snapshots can't carry it (see GameClient's constraint-override
        // landmine), so the sticky override is how it survives every
        // reconcile.
        client->setConstraintOverride(session_constraint);
        last_applied_snapshot_ns = -1;
        target_client_ns = toNanos(server.state().tick) + client_lead_ticks * k_tick_ns;
        smoother.reset();
        own_round_offsets.reset();
        remote_corrections.reset();
        remote_looks.reset();
        sound_differ.reset();
    };
    if (networked) rebuild_client();

    // What the render thread sees: the predicted client world when networked,
    // else the authoritative server world.
    auto rendered_world = [&]() -> WorldState const& {
        return networked ? client->state() : server.state();
    };
    // The presentation of rendered_world(): the predicting client's or the server's fold.
    auto rendered_presentation = [&]() -> WorldPresentation const& {
        return networked ? client->presentation() : server.presentation();
    };
    session_view.setWorld(
        rendered_world(), k_ego_agent_id, {},
        sessionBodilessKind(server.matchStateData(), session_team, /*has_id=*/true,
                            worldHasAgent(rendered_world(), k_ego_agent_id), watching_by_choice),
        session_team);
    session_view.setPresentation(rendered_presentation());
    // The session's own recording, as a server would make it, with the ego as the viewer; absent
    // when this session does not record.
    std::optional<replay::RecordingSession> recording;
    LocalRecordFeed record_feed;
    std::vector<ChatLine> recorded_chat;
    std::vector<VoiceDelivery> recorded_voice;
    RequestCursor replay_cursor;
    if (replay_settings) {
        recording.emplace(replay::Role::k_server, *replay_settings);
        recording->setServerViewer(k_ego_agent_id);
        beginReplayMap(*recording, stemOfMapPath(loaded_map_name), "local");
        session_view.setReplayStatus(recording->status());
    }
    session_view.publish(session_view_buffer);

    auto const local_server_line = [&](std::string text) {
        publishChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all, std::move(text)},
                        nowNs(), &chat_ring, &session_view);
    };
    // Serves `request` for the ego: a body takes over the constraint like any served request; a
    // refusal, or no body left by resetAgent's silent gates, says so in chat and counts. Returns
    // whether the ego was served.
    // ISSUE 27-01-01-08 A clamped local respawn moved to another zone keeps the plane of its pick
    auto const serve_ego_respawn = [&](RespawnRequest const& request) {
        MovementConstraint const constraint =
            session_constraint.clamped() ? clampedTo(request.slice) : freeHeading();
        std::optional<SpawnRefusal> const refusal =
            app::respawnLocalEgo(server, request, constraint, bot_spawn_hold);
        if (refusal) {
            local_server_line(spawnRefusalLine(*refusal));
        } else if (!worldHasAgent(server.state(), k_ego_agent_id)) {
            local_server_line(std::string(k_respawn_round_line));
        } else {
            session_constraint = constraint;
            if (networked) client->setConstraintOverride(session_constraint);
            return true;
        }
        session_view.setRespawnRefusals(++respawn_refusals);
        return false;
    };
    // Forgets the last served request for its lost spot and says so in chat.
    auto const forget_lost_spot = [&] {
        last_respawn.reset();
        local_server_line(std::string(k_spawn_spot_lost_line));
    };
    // Drops what the zone owners of the tick just stepped took from the ego, before its death is
    // answered. Going live out of a lost zone re-places the held body in the nearest zone that
    // serves the team, with the kind of hold it had; any other held body there leaves the world,
    // and so does one whose re-placing is refused (the refusal is counted already).
    auto const answer_lost_spawn = [&](MatchPhase phase_before) {
        if (tutorial.director != nullptr) return;
        app::LocalSpawnLoss const loss = app::localSpawnLoss(server, last_respawn);
        if (loss == app::LocalSpawnLoss::k_none) return;
        if (loss == app::LocalSpawnLoss::k_held_body) {
            bool const went_live =
                phase_before == MatchPhase::k_warmup && server.match().phase == MatchPhase::k_live;
            if (went_live && last_respawn) {
                RespawnRequest again = *last_respawn;
                again.hold_until_release =
                    std::ranges::any_of(server.state().agents, [](PlayerState const& agent) {
                        return agent.spawn.agent_id == k_ego_agent_id &&
                               agent.spawn.hold_until_release;
                    });
                if (!serve_ego_respawn(again)) server.withdrawHeldBody(k_ego_agent_id);
            } else if (server.withdrawHeldBody(k_ego_agent_id)) {
                // ISSUE 27-01-01-09 Local play refuses a held body at go-live where the host moves
                // it
                session_view.setRespawnRefusals(++respawn_refusals);
            }
        }
        forget_lost_spot();
    };
    // Answers a death of the ego in the tick just stepped, before anything reads the tick: the
    // last served request again, held until release, or a counted refusal without one. The
    // tutorial keeps its own respawn; a spectator has no life to answer.
    auto const answer_ego_death = [&] {
        if (tutorial.director != nullptr || session_team == k_spectator_team) return;
        bool const ego_died = std::ranges::any_of(
            server.events().deaths,
            [](DeathEvent const& death) { return death.victim == k_ego_agent_id; });
        if (!ego_died || worldHasAgent(server.state(), k_ego_agent_id)) return;
        if (!last_respawn) {
            session_view.setRespawnRefusals(++respawn_refusals);
            return;
        }
        RespawnRequest again = *last_respawn;
        again.hold_until_release = true;
        serve_ego_respawn(again);
    };
    // Answers a slice-wars round end that left the ego bodiless, right after the death answer:
    // the last served request again, held until release; nothing while no request is
    // remembered (none served yet, or its spot was lost).
    // ISSUE 26-12-20-14 local play never fills the ladder, so this never fires today.
    auto const answer_ego_round_end = [&] {
        if (tutorial.director != nullptr || session_team == k_spectator_team) return;
        if (!last_respawn) return;
        std::vector<std::uint64_t> const ids = roundEndRespawnIds(server);
        if (std::ranges::find(ids, k_ego_agent_id) == ids.end()) return;
        RespawnRequest again = *last_respawn;
        again.hold_until_release = true;
        serve_ego_respawn(again);
    };
    auto const refresh_after_rebuild = [&] {
        session_view.resetWorld();
        session_view.clearMatchSummaries();
        scheduled_explosions.clear();
        kill_positions.clear();
        dropZoneEvents(&match_event_ring);
        if (networked) rebuild_client();
        session_view.setWorld(
            rendered_world(), k_ego_agent_id, {},
            sessionBodilessKind(server.matchStateData(), session_team, /*has_id=*/true,
                                worldHasAgent(rendered_world(), k_ego_agent_id),
                                watching_by_choice),
            session_team);
        session_view.setPresentation(rendered_presentation());
        session_view.setSession(
            SessionInfo{!session_constraint.clamped(), respawn_delay_s, 0.0, loaded_map_name},
            mode_rules.team_count);
        if (recording) {
            restartReplayMap(*recording, stemOfMapPath(loaded_map_name), "local");
            record_feed.reset();
        }
    };
    LocalCommandTarget command_target{server,           bot_roster,         owned_map,
                                      active_map,       loaded_map_name,    mode_rules,
                                      configured_rules, ctf_overtime_min,   rule_overlay,
                                      running_preset,   session_constraint, bot_rng,
                                      bot_spawn_hold};
    auto const execute_local_command = [&](ServerCommand const& server_command) {
        LocalCommandOutcome const outcome = executeLocalCommand(command_target, server_command);
        if (outcome.mode_changed) {
            session_team = k_spectator_team;
            watching_by_choice = false;
            session_view.setModeChanges(++mode_changes);
        }
        if (outcome.world_rebuilt) refresh_after_rebuild();
        if (outcome.ego_forced) {
            watching_by_choice = outcome.ego_watching;
            session_team = server.teamOf(k_ego_agent_id);
            session_view.setForcedTeamMoves(++forced_team_moves);
        }
        for (std::string const& line : outcome.lines) local_server_line(line);
    };

    auto next_tick = std::chrono::steady_clock::now();
    auto last_warn_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    app::TimeScale previous_time_scale{};
    bool loops_silenced_for_pause = false;
    app::ProfileInstall const profile_install(profile);
    app::LiveProfilePublisher profile_publisher;
    std::shared_ptr<profile::LiveProfile const> published_profile;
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
            if (paused_profile != published_profile) {
                published_profile = paused_profile;
                session_view.setSessionProfile(std::move(paused_profile));
                session_view.publish(session_view_buffer);
            }
            next_tick += std::chrono::nanoseconds(k_tick_ns);
            std::this_thread::sleep_until(next_tick);
            continue;
        }
        loops_silenced_for_pause = false;
        // Movement-mode switch (the view toggle's sim-side half), applied here
        // at the loop top -- between ticks, never mid-step -- like the respawn
        // request below. Latest-wins: intermediate flips inside one physics
        // period collapse to the final one. Read before the respawn so a
        // respawn supersedes a constraint of the same frame: the respawn keeps
        // its clamped/free choice but re-points the plane at the picked slice.
        if (std::optional<ConstraintRequest> const constraint_request =
                constraint_cursor.take(constraint_buffer)) {
            session_constraint = constraint_request->constraint;
            server.setConstraint(session_constraint);
            if (networked) client->setConstraintOverride(session_constraint);
        }

        // A spectator has no body: swallow the request before it reaches
        // respawnLocalEgo, whose precondition excludes a spectator. A reserve_only
        // request (the M-while-alive re-pick) is swallowed the same way: local
        // play has nobody else to reserve against and no reservation state of
        // its own to update, so it is a no-op here by construction.
        // A tutorial's world must survive: its requests are spawn picks for the tutor.
        if (std::optional<RespawnRequest> const respawn = respawn_cursor.take(respawn_buffer)) {
            if (tutorial.director != nullptr) {
                tutorial.director->notePick(
                    static_cast<double>(toMillimeters(respawn->initial_state.live.body.position.x)),
                    static_cast<double>(toMillimeters(respawn->initial_state.live.body.position.y)),
                    respawn->loadout);
            } else if (session_team == k_spectator_team || respawn->reserve_only) {
            } else if (spawnSpotLost(server.map(), session_team, server.zoneOwners(),
                                     static_cast<double>(toMillimeters(
                                         respawn->initial_state.live.body.position.x)),
                                     static_cast<double>(toMillimeters(
                                         respawn->initial_state.live.body.position.y)))) {
                forget_lost_spot();
                session_view.setRespawnRefusals(++respawn_refusals);
            } else {
                last_spawn_state = respawn->initial_state;  // what a promotion respawns us at
                last_respawn = *respawn;
                // Bots never respawn: only the ego's request is served here.
                // Local play does not run shootout (localPlayRunsMode): no fighter call-ups here.
                // Clamped re-points at the freshly picked slice, unclamped stays
                // unclamped so a third-person player respawns still free-heading.
                serve_ego_respawn(*respawn);
            }
        }

        // Team pick, applied between ticks like the constraint above: local
        // play is its own authority, so the GameServer validates and applies it
        // directly. A predicted client picks it up from the next snapshot.
        if (std::optional<TeamRequest> const team_request = team_cursor.take(team_buffer)) {
            bool const forfeiting = team_request->spectate && server.isDuelist(k_ego_agent_id);
            if (!forfeiting) watching_by_choice = team_request->spectate;
            if (forfeiting) {
                if (!server.forfeit(k_ego_agent_id)) {
                    local_server_line(std::string(k_forfeit_refused_line));
                }
            } else if (team_request->spectate) {
                server.assignSpectator(k_ego_agent_id);
            } else {
                if (team_request->auto_pick) {
                    (void)server.assignAutoTeam(k_ego_agent_id);
                } else {
                    (void)server.assignTeam(k_ego_agent_id, team_request->team_id);
                }
                (void)server.setAgentRole(k_ego_agent_id, team_request->role);
            }
            session_team = server.teamOf(k_ego_agent_id);
        }

        // Suicide ("die and re-pick"): local play is its own authority, so the
        // kill goes straight into the GameServer and lands on the next tick
        // through the ordinary death path.
        if (std::optional<SuicideRequest> const suicide_request =
                suicide_cursor.take(suicide_buffer)) {
            if (server.killAgent(k_ego_agent_id)) local_death.ego_suicide_requested = true;
        }

        // SPAWN NOW: local play is its own authority, so the release goes straight
        // into the GameServer, between ticks.
        if (std::optional<SpawnReleaseRequest> const release =
                spawn_release_cursor.take(spawn_release_buffer)) {
            (void)server.releaseSpawnHold(k_ego_agent_id);
        }

        // Chat / server commands: local play is its own server, so a plain line takes the same
        // postChat path a joiner's would and comes straight back to the overlay (the ego is
        // always a recipient of its own line); a line `isChatCommand` accepts is a command (server/
        // chat_commands.hpp), answered privately -- which, for local play, is simply "shown to
        // the overlay" too, since the ego is the only viewer there is to keep private from.
        if (std::optional<ChatRequest> const chat_request = chat_cursor.take(chat_buffer)) {
            std::vector<CommandPlayer> const players = localCommandPlayers(server);
            CommandContext context{map_catalog.listed,
                                   map_catalog.all,
                                   players,
                                   server.modeRules(),
                                   server.match().phase,
                                   bot_roster.size(),
                                   mapHostsSliceWars(*active_map)};
            context.rights = CommandRights::k_host;
            context.rule_overlay = rule_overlay;
            context.running_preset = running_preset;
            context.configured_rules = configured_rules;
            context.ctf_overtime_min = ctf_overtime_min;
            context.active_map_flag_modes = active_map->flag_modes;
            context.active_map_stem = stemOfMapPath(loaded_map_name);
            context.map_flag_modes = &map_catalog.flag_modes;
            if (recording) {
                context.recording = recording->status().recording;
                context.replay_fidelity = replay_settings->fidelity;
            }
            std::variant<std::monostate, ChatLine, CommandReply> result = handleChatOrCommand(
                server, k_ego_agent_id, chat_request->scope, chat_request->text, context);
            if (auto* line = std::get_if<ChatLine>(&result)) {
                if (recording) recorded_chat.push_back(*line);
                publishChatLine(*line, nowNs(), &chat_ring, &session_view);
            } else if (auto* reply = std::get_if<CommandReply>(&result)) {
                CommandReply local_reply =
                    localCommandReply(std::move(*reply), recording.has_value());
                if (tutorial.director != nullptr) {
                    local_reply = tutorialCommandReply(std::move(local_reply));
                }
                for (std::string const& text : local_reply.lines) {
                    publishChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all, text},
                                    nowNs(), &chat_ring, &session_view);
                }
                if (local_reply.command) {
                    pending_commands.push_back(
                        PendingCommand{k_ego_agent_id, std::move(*local_reply.command)});
                }
            }
        }

        // Replay keys (F9 toggle, F10 ring save): answered as server chat lines, like /record.
        if (std::optional<ReplayRequest> const replay_request = replay_cursor.take(replay_buffer)) {
            local_server_line(recording ? runReplayRequest(*recording, replay_request->kind)
                                        : std::string("local play does not record"));
        }

        static_cast<void>(poll_cursor.take(poll_buffer));
        if (std::optional<VoiceRequest> const voice_request = voice_cursor.take(voice_buffer)) {
            std::int64_t const now_ns = nowNs();
            GameServer::VoiceAdmission const admission =
                server.admitVoiceCall(k_ego_agent_id, voice_request->call);
            if (recording && admission.kind == GameServer::VoiceAdmissionKind::k_said) {
                recorded_voice.push_back(VoiceDelivery{k_ego_agent_id, voice_request->call});
            }
            LocalVoiceOutcome const outcome =
                localVoiceOutcome(admission, k_ego_agent_id, voice_request->call,
                                  server.state().agents, *session_view.current().stats,
                                  *session_view.current().roster, now_ns, sound_epoch_ns);
            if (outcome.chat_line) {
                publishChatLine(*outcome.chat_line, now_ns, &chat_ring, &session_view,
                                outcome.chat_call);
            }
            if (outcome.sound) sound_queue->push(*outcome.sound);
        }

        for (PendingCommand& pending : std::exchange(pending_commands, {})) {
            std::optional<MapLoadingScope> map_loading;
            if (std::holds_alternative<ChangeMapCommand>(pending.command)) {
                ChangeMapCommand const& change_map = std::get<ChangeMapCommand>(pending.command);
                map_loading.emplace(
                    session_view,
                    shell::SessionMapLoad{
                        mapPathForStem(change_map.stem),
                        std::string(modeName(change_map.mode.value_or(mode_rules.kind)))});
                session_view.publish(session_view_buffer);
            }
            if (auto const* record = std::get_if<RecordCommand>(&pending.command)) {
                if (recording) {
                    std::string line = runRecordCommand(*recording, *record);
                    if (!line.empty()) local_server_line(std::move(line));
                }
                continue;
            }
            execute_local_command(pending.command);
        }

        // Live identity edit (config menu): re-publish the roster tag so the
        // scoreboard/nameplates pick up the new name/color with no restart.
        if (std::optional<IdentityRequest> const identity_request =
                identity_cursor.take(identity_buffer)) {
            local_identity = identity_request->identity;
            publish_local_tag();
        }

        if (tutorial.director != nullptr) {
            tutorial.director->beforeTick(server, tutorial.app_in->read());
        }

        PlayerInputState const ego_input = input_buffer->consume();
        requests_scope.reset();
        WorldStepTiming step_timing;
        if (networked) {
            link->advance();
            std::optional<profile::Scope> reconcile_scope;
            reconcile_scope.emplace("session.client_reconcile");
            // (1) Reconcile to any snapshot that has arrived, newest only -- an
            // older, reordered one must never roll the prediction backwards.
            for (auto const& [from, datagram] : link->client().receive()) {
                WorldState snapshot = decodeSnapshot(datagram);
                std::int64_t const snapshot_ns = toNanos(snapshot.tick);
                if (snapshot_ns > last_applied_snapshot_ns) {
                    // Measure how far the reconcile moved the predicted ego and
                    // hand the delta to the render-side smoother.
                    auto const before = localAgentPositionMm(client->state(), k_ego_agent_id);
                    auto const before_all = agentPositionsMm(client->state());
                    client->applySnapshot(snapshot, true, decodeSnapshotActionsReceived(datagram));
                    auto const after = localAgentPositionMm(client->state(), k_ego_agent_id);
                    remote_corrections.onReconcile(before_all, agentPositionsMm(client->state()),
                                                   k_ego_agent_id);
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
                // The link only delays (no drop), so each tick's actions ride its one k_inputs.
                link->client().send(encodeInputs({predicted.controls}, predicted.actions));
            }
            predict_scope.reset();
            // (3) Server buffers the tick-tagged controls and the authored actions (bots stand:
            // no input), advances, and emits a snapshot on cadence.
            for (auto const& [from, datagram] : link->server().receive()) {
                InputsMessage const message = decodeInputsMessage(datagram);
                for (PlayerControls const& controls : message.controls) {
                    server.queueControls(k_ego_agent_id, controls);
                }
                if (!message.actions.empty()) server.queueActions(k_ego_agent_id, message.actions);
            }
            MatchPhase const phase_before = server.match().phase;
            {
                profile::Scope const server_tick_scope("session.server_tick");
                server.tick(&step_timing);
                app::recordStepTiming(step_timing);
            }
            answer_lost_spawn(phase_before);
            answer_ego_death();
            answer_ego_round_end();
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
            MatchPhase const phase_before = server.match().phase;
            {
                profile::Scope const server_tick_scope("session.server_tick");
                server.tick(&step_timing, &server_debug);
                app::recordStepTiming(step_timing);
            }
            answer_lost_spawn(phase_before);
            answer_ego_death();
            answer_ego_round_end();
            session_view.observeRounds(server.state());
            session_view.setAgentDebug(std::move(server_debug));
        }
        for (ChatLine const& line : server.spotLines()) {
            if (server.chatVisibleTo(line, k_ego_agent_id)) {
                publishChatLine(line, nowNs(), &chat_ring, &session_view);
            }
        }
        if (recording) {
            profile::Scope const record_scope("session.record");
            recorded_chat.insert(recorded_chat.end(), server.spotLines().begin(),
                                 server.spotLines().end());
            LocalRecordFacts const facts{
                roster_tags,
                SessionInfoData{server.state().rules.constraint, respawn_delay_s, 0.0,
                                loaded_map_name, true},
                mode_changes};
            recording->serverTick(
                server.state(), &server.history().newest().input,
                record_feed.afterTick(server, facts, recorded_chat, recorded_voice),
                server.presentation());
            recorded_chat.clear();
            recorded_voice.clear();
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

        std::shared_ptr<profile::LiveProfile const> live_profile;
        {
            profile::Scope const profile_scope("session.profile");
            live_profile = profile_publisher.refresh(profile, profile::nowNs());
        }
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
        RenderSmoothing smoothing;
        if (networked) {
            smoothing.ego = smoother.advanceTick();
            own_round_offsets.advanceTick(client->state(), k_ego_agent_id, smoothing.ego);
            smoothing.rounds = own_round_offsets.offsets();
            remote_corrections.advanceTick();
            remote_looks.advanceTick(client->state(), k_ego_agent_id);
            smoothing.agents = remote_corrections.offsets();
            smoothing.looks = remote_looks.looks();
        }
        session_view.setWorld(
            rendered_world(), k_ego_agent_id, smoothing,
            sessionBodilessKind(server.matchStateData(), session_team, /*has_id=*/true,
                                worldHasAgent(rendered_world(), k_ego_agent_id),
                                watching_by_choice),
            session_team);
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
        local_death.observeBody(
            std::ranges::any_of(server.state().agents, [](PlayerState const& agent) {
                return agent.spawn.agent_id == k_ego_agent_id && app::bodyStartsLife(agent);
            }));
        session_view.setLocalDeath(local_death.view);
        // The ladder moves the ego's team without asking, so mirror it every
        // tick rather than only on a team request.
        session_team = server.teamOf(k_ego_agent_id);
        session_view.setMatch(makeMatchView(match_state, toNanos(server.state().tick),
                                            k_ego_agent_id, session_team, match_event_ring));
        // Promoted into a duelist slot with no body: ask for one, or warmup
        // waits for a duelist that never arrives. Only ever a replay of a
        // funnel-confirmed spawn whose spot is not lost (wantsPromotionSpawn
        // requires has_confirmed_spawn), so last_spawn_state is guaranteed set
        // inside.
        bool const pick_usable =
            last_spawn_state &&
            pickStillUsable(
                server.map(), match_state, session_team,
                static_cast<double>(toMillimeters(last_spawn_state->live.body.position.x)),
                static_cast<double>(toMillimeters(last_spawn_state->live.body.position.y)));
        if (spawn_intent.poll(
                duelSpawnState(match_state, session_team,
                               worldHasAgent(server.state(), k_ego_agent_id), pick_usable),
                sound_now_ns)) {
            server.resetAgent(k_ego_agent_id, *last_spawn_state);
        }
        // The server itself is always authoritative truth for this thread (even
        // the simulated-ping path's rendered world is only a prediction) --
        // hit confirmation reads its events directly, regardless of networked.
        publishHitConfirmation(server.events(), k_ego_agent_id, sound_now_ns, &session_view);
        pushAuthoritativeFeedback(server.events(), server.state(), server.matchEvents(),
                                  *session_view.current().stats, sound_now_ns, sound_epoch_ns,
                                  &kill_positions, sound_queue);
        // Mines are this machine's own truth regardless of networked (see mine_sound_edges' own
        // declaration comment) -- one edge-detector pass over the server's own deployables, once
        // per tick.
        pushMineSoundCues(mine_sound_edges.update(server.state().deployables, server.state().tick),
                          SoundOrigin::k_local, sound_now_ns, sound_epoch_ns, sound_queue);
        // Sounds are this machine's own -> local origin, played asap. Networked:
        // the rendered world is the PREDICTED client (replayed on reconcile), so
        // the idempotent diff produces them. Non-networked: the rendered world is
        // the authoritative server, so consume its once-per-tick events directly.
        if (networked) {
            sound_differ.emit(rendered_world().projectiles, rendered_world().explosions,
                              rendered_world().agents, SoundOrigin::k_local, sound_now_ns,
                              sound_epoch_ns, sound_queue);
        } else {
            produceAuthoritativeSounds(server.state(), server.events(), ego_input, *active_map,
                                       sound_now_ns, sound_epoch_ns, &scheduled_explosions,
                                       sound_queue);
        }
        // Continuous loops for every audible agent and every drawn rail beam, from this frame's
        // rendered state -- a replace-set the sound thread cross-fades.
        SoundScene live_scene =
            collectSoundScene(rendered_world(), TapeState{1.0, sound_epoch_ns}, sound_now_ns);
        std::ranges::copy(beamHumLoops(*session_view.current().ended_rounds, rendered_world().tick),
                          std::back_inserter(live_scene.loops));
        scene_queue->publish(std::move(live_scene));

        // The tick's one atomic publish: every setter this iteration called (world, roster,
        // stats, match, chat, session info, ping, session profile, hit, tutorial) lands on the
        // render thread together.
        if (recording) session_view.setReplayStatus(recording->status());
        published_profile = live_profile;
        session_view.setSessionProfile(std::move(live_profile));
        session_view.publish(session_view_buffer);
        publish_scope.reset();
        frame_scope.reset();

        next_tick += std::chrono::nanoseconds(app::tickWallPeriodNs(time_scale, k_tick_ns));
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace unbound
