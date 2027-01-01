/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/host_session.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/host_commands.hpp"
#include "src/unbound/session/host_port_mapping.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/live_spool.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/overview_log.hpp"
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
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

namespace {

constexpr std::int64_t k_tick_ns = k_physics_tick_ns;

}  // namespace

// Listen-server host: play locally (ego = k_ego_agent_id) AND serve joiners
// over UDP. Renders the authoritative world directly (the host has zero latency
// to its own server), so -- unlike a remote client -- it needs no prediction.
// Spawns are server-authoritative (the GameHost spawn factory resolves ground
// height); the joiner picks a spot via the bird's-eye picker and SpawnRequests
// it. The host's own respawn resets its ego in place, keeping the world (bots,
// joiner) intact so the joiner isn't disturbed.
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
                   SnapshotBuffer<VoiceRequest> const* voice_buffer,
                   SnapshotBuffer<PollActionRequest> const* poll_buffer) {
    SessionViewBuilder session_view;
    NanosecondI64 const bot_spawn_hold = spawnHoldFromDelay(respawn_delay_s);
    UdpChannel link(port);
    // Open port on all interfaces: only a Hello may open a peer slot; every
    // other stranger datagram is dropped at the transport.
    link.setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
    link.setHostTags(k_untagged_host_messages);
    link.setFullReply(encodeJoinRefused(JoinRefusalReason::k_server_full));
    // ISSUE 26-12-16-02 Net line for the listen host; socket receive-overflow counts
    link.setLogNewPeers(true);
    printHostingBanner(
        port, link.socketBuffers(),
        platform::SocketBufferSizes{.send_bytes = UdpChannel::k_requested_send_buffer_bytes,
                                    .receive_bytes = UdpChannel::k_requested_receive_buffer_bytes});
    ResolvedAdminPassword const admin = resolveAdminPassword(
        serve_settings.admin_password,
        (std::uint64_t{std::random_device{}()} << 32) ^ std::random_device{}());
    std::printf("[net] %s\n", adminPasswordLine(admin).c_str());
    app::HostPortMapping const port_mapping(upnp_enabled, port);
    std::printf("[net] waiting for a joiner to --connect\n");

    std::mt19937 bot_rng(0xB0715EEDu);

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
    GameHost host(*map, std::move(host_world), &link, spawn_factory, k_server_history_capacity,
                  k_snapshot_period_ticks);
    host.setModeRules(mode_rules);  // the served match's rules, before the first tick
    host.setRespawnDelay(respawn_delay_s);
    host.setSpawnReservationDistance(spawn_reservation_distance_m);
    host.setSliceViewAllowed(serve_settings.slice_view_allowed);
    host.setSpectatorDelay(serve_settings.spectator_delay_s);
    host.setAdminPassword(admin.password);
    // The host's own ego joins bodiless like anyone else: makeWorld's ego is
    // removed again here and the join funnel (team -> loadout -> spawn) is what
    // builds the first body.
    host.spectateLocal();
    host.setLocalIdentity(toAgentIdentity(local_identity, k_ego_agent_id));
    // Server-browser visibility: answered out-of-band at the transport, so a
    // Play-tab query never touches the served session. The host counts as a
    // player (listen-server).
    host.configureServerInfo(serve_settings.server_name, serve_settings.map_name,
                             serve_settings.max_players, /*local_player_is_playing=*/true,
                             serve_settings.max_spectators);
    host.setMapCatalog(discoverMapCatalog(platform::resolveRuntimePath("maps")));
    host.setCommandSessionFacts(bot_roster.size(), mapHostsSliceWars(*map));
    std::string map_stem = stemOfMapPath(serve_settings.map_name);
    ModeRules const configured_rules = mode_rules;
    host.setCommandConfiguredRules(configured_rules, ctf_overtime_min);
    RuleOverlay rule_overlay;
    std::string running_preset;
    replay::RecordingSession replay(replay::Role::k_server, serve_settings.replay);
    host.setRecordFeed(true);
    replay.setServerViewer(k_ego_agent_id);
    beginReplayMap(replay, map_stem, "net");
    host.setRecordingStatus(replay.status().recording, serve_settings.replay.fidelity);
    session_view.setReplayStatus(replay.status());
    RequestCursor replay_cursor;
    HostCommandTarget command_target{host,
                                     bot_roster,
                                     owned_map,
                                     active_map,
                                     map_stem,
                                     mode_rules,
                                     configured_rules,
                                     ctf_overtime_min,
                                     rule_overlay,
                                     running_preset,
                                     session_constraint,
                                     bot_rng,
                                     bot_spawn_hold,
                                     "net",
                                     replay,
                                     serve_settings.replay.fidelity};
    std::uint32_t forced_team_moves = 0;
    std::uint32_t mode_changes = 0;
    // The host's own SessionInfo, stamped as GameHost stamps the one its joiners receive: the
    // live constraint's free heading, and the slice view allowed whenever the session is
    // clamped. Republished on every world rebuild and every applied constraint change.
    std::string local_map_name = serve_settings.map_name;
    auto const publish_local_session = [&] {
        MovementConstraint const& constraint = host.state().rules.constraint;
        session_view.setSession(
            SessionInfo{!constraint.clamped(), respawn_delay_s, spawn_reservation_distance_m,
                        local_map_name, serve_settings.slice_view_allowed || constraint.clamped()},
            mode_rules.team_count);
    };
    publish_local_session();
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                           [&host] { return encodeServerInfo(host.serverInfo()); });
    // The minimap watch queries (browser panel, out-of-band like server info above), answered on
    // this thread inside host.poll(). overview_log answers both from the current map (active_map,
    // which a /map replaces), and as the match was the spectator delay ago while the match is
    // shown late: anyone can ask without joining.
    OverviewLog overview_log(serve_settings.spectator_delay_s);
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_overview_request),
                           [&host, &active_map, &overview_log] {
                               return overview_log.overview(host.matchDelayed(), host.state(),
                                                            *active_map);
                           });
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_overview_terrain_request),
                           [&host, &active_map, &overview_log] {
                               return overview_log.terrain(host.matchDelayed(), *active_map,
                                                           host.mapGeneration());
                           });
    RequestCursor respawn_cursor;
    RequestCursor constraint_cursor;
    RequestCursor identity_cursor;
    RequestCursor team_cursor;
    RequestCursor suicide_cursor;
    RequestCursor spawn_release_cursor;
    RequestCursor chat_cursor;
    RequestCursor voice_cursor;
    RequestCursor poll_cursor;
    app::LocalDeathTracker local_death;
    std::deque<ChatLineTag> chat_ring;           // what the overlay shows (see publishChatLine)
    std::deque<MatchEventTag> match_event_ring;  // what the banner overlay shows
    // Whether the host's OWN spectator state was asked for, same reason and
    // same rule as runPhysicsThread's watching_by_choice (session/local_session.cpp):
    // host.localTeam() alone cannot tell a deliberate watch from a fresh join, both of which sit on
    // k_spectator_team.
    bool watching_by_choice = false;
    // The host ego is an ordinary ladder entrant: same spawn-on-promotion rule
    // as any joiner, just applied to its own server directly. Unset (never a
    // placeholder default) until the funnel actually confirms a spawn -- see
    // runPhysicsThread's identical field (session/local_session.cpp) for why.
    ui::DuelSpawnIntent spawn_intent;
    std::optional<PlayerState> last_spawn_state;
    Vec3d last_spawn_direction{1.0, 0.0, 0.0};
    // The host renders its own authoritative world -> all sounds local-origin,
    // consumed straight from the once-per-tick event stream (no diffing).
    // Projectile ids whose explosion sound the look-ahead already scheduled.
    std::unordered_set<std::uint64_t> scheduled_explosions;
    // One edge-detector pass over host.state().deployables per tick -- see runPhysicsThread's
    // identical field (session/local_session.cpp) for why mines never need the fire/explosion
    // path's own diffing.
    MineSoundEdges mine_sound_edges;
    // Every agent's last observed position, where a k_kill's death cue is placed.
    std::map<std::uint64_t, SoundVec3> kill_positions;
    session_view.setWorld(
        host.state(), k_ego_agent_id, {},
        sessionBodilessKind(host.matchState(), host.localTeam(), /*has_id=*/true,
                            worldHasAgent(host.state(), k_ego_agent_id), watching_by_choice),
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
        // Live movement-mode switch (the host owns its clamp). Applied at the
        // loop top, between ticks -- latest-wins, like the respawn below. The
        // next k_session_info broadcast announces it to the joiner. Read before
        // the respawn so a respawn of the same frame picks its spot against the
        // new clamp.
        if (std::optional<ConstraintRequest> const constraint_request =
                constraint_cursor.take(constraint_buffer)) {
            host.setConstraint(constraint_request->constraint);
            publish_local_session();
        }

        if (std::optional<RespawnRequest> const respawn = respawn_cursor.take(respawn_buffer)) {
            // Updated unconditionally, reserve_only included: a later promotion must replay the
            // player's LATEST pick -- a promotion that landed the tick after an M-while-alive
            // re-pick must not spawn the entrant at the stale pre-re-pick spot. Unlike
            // GameHost::respawnLocal's own m_local_last_spawn_request and a joiner's
            // Joiner::last_spawn_request, which a request for a lost spot (spawnSpotLost) clears,
            // this keeps such a pick, and a promotion does not replay it (pickStillUsable).
            last_spawn_state = respawn->initial_state;  // what a promotion respawns us at
            last_spawn_direction = respawn->direction;
            // Reset the host's own ego in place (respawn.initial_state is already
            // a proper makeSpawnState); the world/bots/joiner stay put.
            // respawnLocal itself records the reservation and, unless
            // reserve_only, resets the body.
            PlayerState spawn = respawn->initial_state;
            spawn.spawn.hold_until_release = respawn->hold_until_release;
            host.respawnLocal(std::move(spawn), respawn->direction, respawn->reserve_only);
        }

        // Live identity edit (config menu): re-applying it marks the host's
        // roster dirty, so the very next tick() broadcasts the new name/color
        // to the joiner too.
        if (std::optional<IdentityRequest> const identity_request =
                identity_cursor.take(identity_buffer)) {
            host.setLocalIdentity(toAgentIdentity(identity_request->identity, k_ego_agent_id));
        }

        // Team pick: the host is the authority for its own ego, so this takes
        // the same validated GameServer path the joiner's k_team_request does.
        if (std::optional<TeamRequest> const team_request = team_cursor.take(team_buffer)) {
            watching_by_choice = team_request->spectate;
            if (team_request->spectate) {
                watching_by_choice = host.requestLocalSpectate();
            } else {
                if (team_request->auto_pick) {
                    (void)host.requestLocalAutoTeam();
                } else {
                    (void)host.requestLocalTeam(team_request->team_id);
                }
                (void)host.requestLocalRole(team_request->role);
            }
        }

        // Suicide: the host is the authority for its own ego, so this takes the
        // same GameServer death path a joiner's k_suicide_request does.
        if (std::optional<SuicideRequest> const suicide_request =
                suicide_cursor.take(suicide_buffer)) {
            if (host.killLocal()) local_death.ego_suicide_requested = true;
        }

        // SPAWN NOW: the host is the authority for its own ego; a running kill-cam
        // ends on this iteration's publish.
        bool release_requested = false;
        if (std::optional<SpawnReleaseRequest> const release =
                spawn_release_cursor.take(spawn_release_buffer)) {
            (void)host.releaseLocalSpawnHold();
            release_requested = true;
        }

        // Chat: the host is the authority here too -- postLocalChat routes the
        // line to whoever may see it, and takeLocalChat below drains what the
        // ego itself received (its own line included).
        if (std::optional<ChatRequest> const chat_request = chat_cursor.take(chat_buffer)) {
            host.postLocalChat(chat_request->scope, chat_request->text);
        }

        if (std::optional<VoiceRequest> const voice_request = voice_cursor.take(voice_buffer)) {
            host.postLocalVoiceCall(voice_request->call);
        }

        if (std::optional<PollActionRequest> const poll_request = poll_cursor.take(poll_buffer)) {
            host.localPollAction(poll_request->action);
        }

        // Replay keys (F9 toggle, F10 ring save): answered in the host's own chat, like /record.
        if (std::optional<ReplayRequest> const replay_request = replay_cursor.take(replay_buffer)) {
            std::array<std::string, 1> const line{runReplayRequest(replay, replay_request->kind)};
            std::printf("[net] %s\n", line.front().c_str());
            host.deliverPrivateChat(k_ego_agent_id, line);
            host.setRecordingStatus(replay.status().recording, serve_settings.replay.fidelity);
        }

        PlayerInputState const local_input = input_buffer->consume();
        requests_scope.reset();
        std::optional<profile::Scope> poll_scope;
        poll_scope.emplace("session.poll");
        host.setLocalInput(local_input);
        host.poll();  // accept a joiner / ingest its spawn + inputs
        for (PendingCommand const& pending : host.takePendingCommands()) {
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
            HostCommandOutcome const outcome = executeHostCommand(command_target, pending);
            map_loading.reset();
            if (outcome.ego_forced) {
                session_view.setForcedTeamMoves(++forced_team_moves);
                watching_by_choice = outcome.ego_spectated;
            }
            if (outcome.mode_changed) {
                watching_by_choice = false;
                session_view.setModeChanges(++mode_changes);
            }
            if (outcome.world_rebuilt) {
                session_view.resetWorld();
                session_view.clearMatchSummaries();
                kill_positions.clear();
                dropZoneEvents(&match_event_ring);
                local_map_name = mapPathForStem(map_stem);
                publish_local_session();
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
        overview_log.tick(host.state(), *active_map, host.mapGeneration());
        {
            profile::Scope const record_scope("session.record");
            replay.serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed(),
                              host.presentation());
        }
        std::shared_ptr<profile::LiveProfile const> live_profile;
        {
            profile::Scope const profile_scope("session.profile");
            live_profile = profile_publisher.refresh(profile, profile::nowNs());
        }
        std::optional<profile::Scope> publish_scope;
        publish_scope.emplace("session.publish");
        session_view.setReplayStatus(replay.status());
        session_view.observeRounds(host.state());
        session_view.setAgentDebug(std::move(host_debug));
        // The render thread names/colors agents from the host's roster (its
        // own identity + the joiner's, once announced).
        session_view.setRoster(host.roster());
        session_view.setSpectators(host.spectators());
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
            publishChatLine(voiceChatLine(delivery), host_now_ns, &chat_ring, &session_view,
                            delivery.call);
            spool.liveSounds()->push(
                voiceLineSound(delivery, host.state().agents, *session_view.current().stats,
                               *session_view.current().roster, host_now_ns, spool.live_epoch_ns));
        }
        // Match state + announcements for the local ego: the host never sends
        // itself a k_match_event, so it drains the server's own set.
        if (PollState const poll = host.pollStateFor(k_ego_agent_id);
            !samePollStanding(poll, session_view.current().poll.state)) {
            session_view.setPoll(poll, nowNs());
        }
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
        local_death.observeBody(
            std::ranges::any_of(host.state().agents, [](PlayerState const& agent) {
                return agent.spawn.agent_id == k_ego_agent_id && app::bodyStartsLife(agent);
            }));
        session_view.setLocalDeath(local_death.view);
        session_view.setRespawnRefusals(host.localRespawnRefusals());
        std::uint8_t const local_team = host.localTeam();
        session_view.setMatch(makeMatchView(match_state, toNanos(host.state().tick), k_ego_agent_id,
                                            local_team, match_event_ring));
        bool const pick_usable =
            last_spawn_state &&
            pickStillUsable(
                *active_map, match_state, local_team,
                static_cast<double>(toMillimeters(last_spawn_state->live.body.position.x)),
                static_cast<double>(toMillimeters(last_spawn_state->live.body.position.y)));
        if (spawn_intent.poll(
                duelSpawnState(match_state, local_team, worldHasAgent(host.state(), k_ego_agent_id),
                               pick_usable),
                host_now_ns)) {
            host.respawnLocal(*last_spawn_state, last_spawn_direction, /*reserve_only=*/false);
        }
        // The host's own ego is k_ego_agent_id too (GameHost::setLocalInput).
        publishHitConfirmation(host.events(), k_ego_agent_id, host_now_ns, &session_view);
        pushAuthoritativeFeedback(host.events(), host.state(), host.matchEvents(),
                                  *session_view.current().stats, host_now_ns, spool.live_epoch_ns,
                                  &kill_positions, spool.liveSounds());
        pushMineSoundCues(mine_sound_edges.update(host.state().deployables, host.state().tick),
                          SoundOrigin::k_local, host_now_ns, spool.live_epoch_ns,
                          spool.liveSounds());
        produceAuthoritativeSounds(host.state(), host.events(), local_input, *active_map,
                                   host_now_ns, spool.live_epoch_ns, &scheduled_explosions,
                                   spool.liveSounds());
        SoundScene live_scene =
            collectSoundScene(host.state(), TapeState{1.0, spool.live_epoch_ns}, host_now_ns);
        std::ranges::copy(beamHumLoops(*session_view.current().ended_rounds, host.state().tick),
                          std::back_inserter(live_scene.loops));
        session_view.setWorld(
            host.state(), k_ego_agent_id, {},
            sessionBodilessKind(host.matchState(), host.localTeam(), /*has_id=*/true,
                                worldHasAgent(host.state(), k_ego_agent_id), watching_by_choice),
            local_team);
        session_view.setPresentation(host.presentation());
        // The tick's one atomic publish (see runPhysicsThread's identical tail comment
        // (session/local_session.cpp)): the live view, or the rewind buffer's while spooled.
        session_view.setSessionProfile(std::move(live_profile));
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
