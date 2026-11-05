#include "src/unbound/session/local_session.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <exception>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/correction_smoother.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/local_respawn.hpp"
#include "src/unbound/session/mine_sound_edges.hpp"
#include "src/unbound/session/request_cursor.hpp"
#include "src/unbound/session/session_agent.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_sounds.hpp"
#include "src/unbound/session/session_tuning.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/session/step_timing_scopes.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/tutorial/channels.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {

namespace {

// ISSUE 26-07-03-00 Move session tuning constants into GameConfig
constexpr std::int64_t k_tick_ns = k_physics_tick_ns;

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
// render-side by the CorrectionSmoother (session/correction_smoother.hpp).
constexpr int k_simulated_ping_ms = 60;  // round-trip; 0 disables the client path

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

/// \brief Render-side scoreboard rows from the authoritative server's stats map. Every known id
///   keeps a row (spectators included -- the row is also how a pure client learns its own team);
///   the scoreboard drops the spectators on draw.
std::vector<PlayerScore> scoresFromServer(GameServer const& server) {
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

}  // namespace

PlayerScore tutorScoreRow() {
    return PlayerScore{.agent_id = tutorial::k_tutor_agent_id, .team_id = k_spectator_team};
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
    // publishes (see current_bodiless_kind below).
    bool watching_by_choice = false;
    auto const current_bodiless_kind = [&] {
        return session_team == k_spectator_team && watching_by_choice ? ui::BodilessKind::k_watching
                                                                      : ui::BodilessKind::k_owed;
    };
    RequestCursor chat_cursor;
    RequestCursor voice_cursor;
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
                        // ISSUE 26-11-03-14 Local executor's vote paths have no test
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
            } else {
                last_spawn_state = respawn->initial_state;  // what a promotion respawns us at
                // ISSUE 26-11-03-18 bots never respawn: only the ego's request is served here.
                // Clamped re-points at the freshly picked slice, unclamped stays
                // unclamped so a third-person player respawns still free-heading.
                MovementConstraint const constraint =
                    session_constraint.clamped() ? clampedTo(respawn->slice) : freeHeading();
                if (std::optional<SpawnRefusal> const refusal =
                        app::respawnLocalEgo(server, *respawn, constraint, bot_spawn_hold)) {
                    local_server_line(spawnRefusalLine(*refusal));
                } else {
                    session_constraint = constraint;
                    if (k_networked) client->setConstraintOverride(session_constraint);
                }
            }
        }

        // Movement-mode switch (the view toggle's sim-side half), applied here
        // at the loop top -- between ticks, never mid-step -- exactly like the
        // respawn request above. Latest-wins: intermediate flips inside one
        // physics period collapse to the final one.
        if (std::optional<ConstraintRequest> const constraint_request =
                constraint_cursor.take(constraint_buffer)) {
            session_constraint = constraint_request->constraint;
            server.setConstraint(session_constraint);
            if (k_networked) client->setConstraintOverride(session_constraint);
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
            } else if (team_request->auto_pick) {
                (void)server.assignAutoTeam(k_ego_agent_id);
            } else {
                (void)server.assignTeam(k_ego_agent_id, team_request->team_id);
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
            CommandContext const context{map_catalog.listed,
                                         map_catalog.all,
                                         players,
                                         server.modeRules(),
                                         server.match().phase,
                                         bot_roster.size(),
                                         mapHostsSliceWars(*active_map)};
            std::variant<std::monostate, ChatLine, CommandReply> result = handleChatOrCommand(
                server, k_ego_agent_id, chat_request->scope, chat_request->text, context);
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

        if (std::optional<VoiceRequest> const voice_request = voice_cursor.take(voice_buffer)) {
            // ISSUE 26-10-25-14 Local-play voice delivery in the physics thread has no test
            // seam
            GameServer::VoiceAdmission const admission =
                server.admitVoiceCall(k_ego_agent_id, voice_request->call);
            if (admission.kind == GameServer::VoiceAdmissionKind::k_said) {
                VoiceDelivery const delivery{k_ego_agent_id, voice_request->call};
                publishChatLine(voiceChatLine(delivery), nowNs(), &chat_ring, &session_view);
                sound_queue->push(
                    voiceLineSound(delivery, server.state().agents, nowNs(), sound_epoch_ns));
            } else if (admission.kind == GameServer::VoiceAdmissionKind::k_rate_limited) {
                publishChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                                         GameServer::voiceBlockedLine(admission.wait_ns)},
                                nowNs(), &chat_ring, &session_view);
            }
        }

        for (PendingCommand& pending : std::exchange(pending_commands, {})) {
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

}  // namespace unbound
