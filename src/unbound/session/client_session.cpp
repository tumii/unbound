/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/client_session.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/input_lead.hpp"
#include "src/unbound/client/input_uplink.hpp"
#include "src/unbound/client/lead_shedding.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/beam_hit.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/round_listing.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/net/welcome.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/correction_smoother.hpp"
#include "src/unbound/session/delayed_spool.hpp"
#include "src/unbound/session/held_game_events.hpp"
#include "src/unbound/session/host_commands.hpp"
#include "src/unbound/session/joiner_link.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/live_spool.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/request_cursor.hpp"
#include "src/unbound/session/session_agent.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_replay.hpp"
#include "src/unbound/session/session_sounds.hpp"
#include "src/unbound/session/session_tuning.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/session/spawn_retry.hpp"
#include "src/unbound/session/team_memory.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

namespace {

// ---- Session tuning (compile-time, hand-edited between sessions) ----

constexpr std::int64_t k_tick_ns = k_physics_tick_ns;

/// \brief The connecting box's refusal for a k_join_refused reason.
ConnectRefusal connectRefusalFor(JoinRefusalReason reason) {
    switch (reason) {
        case JoinRefusalReason::k_server_full:
            return ConnectRefusal::k_server_full;
        case JoinRefusalReason::k_kicked:
            return ConnectRefusal::k_kicked;
        case JoinRefusalReason::k_version_mismatch:
            return ConnectRefusal::k_version_mismatch;
    }
    std::abort();
}

/// \brief The console wording of a join refusal: "kicked by the server" for k_kicked, "the
///   server is full" for k_server_full, versionMismatchText(server_version) for
///   k_version_mismatch.
std::string joinRefusalText(JoinRefusalReason reason, GameVersion server_version) {
    switch (reason) {
        case JoinRefusalReason::k_kicked:
            return "kicked by the server";
        case JoinRefusalReason::k_version_mismatch:
            return versionMismatchText(server_version);
        case JoinRefusalReason::k_server_full:
            break;
    }
    return "the server is full";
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

/// \brief Whether `type` is a live match message that rides outside the reliable stream, so that a
///   copy in flight may still arrive after the k_delay_state that ends the live match.
bool isUnorderedMatchMessage(MessageType type) {
    return type == MessageType::k_snapshot_part || type == MessageType::k_stats_batch ||
           type == MessageType::k_spawn_markers_batch || type == MessageType::k_spectators;
}

}  // namespace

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

// Remote client: join a host, choose a spawn via the bird's-eye picker (spawns
// are server-authoritative), then predict locally + reconcile against the host's
// snapshots. Renders the predicted world; the local agent is the server-assigned
// id (found by id in publishWorld, since it isn't the vector's front). While
// unspawned (before the first spawn, or after death) the local id is the
// unspawned sentinel, so publishWorld reports "no body" and the app shows the
// bird's-eye picker.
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
                     SnapshotBuffer<VoiceRequest> const* voice_buffer,
                     SnapshotBuffer<PollActionRequest> const* poll_buffer) {
    SessionViewBuilder session_view;
    // The client's own recording: its presented world, what it was told
    // and, at high fidelity, its own controls and actions. A map begins the first time the server
    // names it, in a session info (adopt_session_info below) or a Welcome, and again on every
    // change of that name.
    replay::RecordingSession replay(replay::Role::k_client, std::move(replay_settings));
    LiveSpool spool;
    // The delayed match, published in place of the live view while `delay.delayed`.
    DelayedSpool delayed_spool;
    DelayView delay;
    // The k_session_info last received while delayed: only its constraint and map name are taken
    // then, the rest when the delay ends.
    std::optional<std::vector<std::byte>> held_session_info;
    std::optional<std::string> replay_map_name;
    bool replay_map_begun_since_welcome = false;
    // The map a Welcome adopted while delayed owes the recording: begun with the next world
    // recorded, since a file begun during the delay would hold none.
    std::optional<std::string> owed_replay_map;
    RequestCursor replay_cursor;
    auto const begin_replay_map = [&](std::string const& map_name) {
        if (map_name.empty()) return;
        if (owed_replay_map) {
            owed_replay_map = map_name;
            return;
        }
        if (replay_map_name == map_name) return;
        replay_map_name = map_name;
        replay_map_begun_since_welcome = true;
        // ISSUE 26-12-22-16 Map changes in quick succession leave replay files without a world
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
    link.setHostTags(k_untagged_host_messages);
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
    // map_generation: the map generation of the world the last adopted Welcome carried: a
    // k_game_events batch of an older generation belongs to a world the host has since changed
    // away from (still being resent by the reliable stream) and is dropped; one of a newer
    // generation waits in `held_events` for its Welcome.
    // awaiting_map_welcome: set by adopt_session_info when an announced map change drops an
    // already-built `client`; consumed by the next k_welcome, which then bypasses the ordinary
    // staleness guard (the fresh world's tick starts back near zero, like a genuine reconnect) and
    // rebuilds the reconstructor/explosion-feed. The reliable stream continues: GameHost::changeMap
    // keeps each joiner's stream and sends the new session info and Welcome through it.
    // map_wait_hello_sent: set (noteMapWaitHello) when a re-Hello is sent while
    // awaiting_map_welcome (the map-change k_session_info/ k_welcome pair was lost).
    // hello_nonce / stream_epoch: every Hello carries the nonce of its episode (the handshake, an
    // outage, the first re-Hello of a map wait: beginHelloEpisode, seeded once per thread below);
    // GameHost::onHello restarts that joiner's reliable stream with the nonce as its epoch on the
    // episode's first answered Hello and keeps it on a repeat of the same nonce, and every Welcome
    // names the epoch of the stream the host holds for us. While awaitsHelloAnswer only the
    // Welcome naming the newest nonce is adopted and resets our stream to its epoch
    // (welcomeRestartsStream), before any later datagram is unwrapped; a late Welcome or bundle of
    // the old stream is stale (adoptWelcome) or dropped as foreign by the stream itself -- see
    // awaitsReliableRestart and the receive loop's reliable_restart_pending.
    JoinerLink joiner_link;
    joiner_link.hello_nonce = static_cast<std::uint32_t>(std::random_device{}());
    // A leaving client's k_leave copies, one set per epoch the host may hold for it
    // (leaveEpochs), so the host releases its body and slot at once.
    auto const send_leaves = [&] {
        for (std::uint32_t const epoch : leaveEpochs(joiner_link)) {
            for (int copy = 0; copy < k_leave_repeats; ++copy) link.send(encodeLeave(epoch));
        }
    };
    // The server may announce a different map than the one the caller loaded;
    // if so, reload it here and use the reloaded copy for the GameClient.
    std::shared_ptr<GameMap const> reloaded_map;
    GameMap const* active_map = map;
    // The map every GameClient of this session is built on, shared across rebuilds so a Welcome
    // (every respawn) costs no map copy; `client_map_source` is the active_map it was made from.
    // The caller's map is copied once (the app thread may replace it); a reloaded map is shared.
    std::shared_ptr<GameMap const> client_map;
    GameMap const* client_map_source = nullptr;
    auto const shared_active_map = [&]() -> std::shared_ptr<GameMap const> const& {
        if (client_map_source != active_map) {
            if (active_map == reloaded_map.get()) {
                client_map = reloaded_map;
            } else {
                GameMap copy = *active_map;
                dropSkyboxPixels(copy);
                client_map = std::make_shared<GameMap const>(std::move(copy));
            }
            client_map_source = active_map;
        }
        return client_map;
    };
    std::string loaded_map_name = initial_map_name;
    // What the connecting box shows: seconds_waiting is
    // measured from the FIRST Hello this attempt sends, not from thread start.
    ConnectProgress connect_progress;
    // Ends the session over a server map that does not load: says why on the console and in the
    // view and gives the place on the host back. The caller returns from the thread.
    auto const leave_without_map = [&](std::string const& name) {
        connect_progress.refusal = ConnectRefusal::k_map_missing;
        connect_progress.missing_map = name;
        std::printf("[net] %s:%u: left -- %s\n", host_address.c_str(), port,
                    mapMissingText(name).c_str());
        send_leaves();
        session_view.setConnectProgress(connect_progress);
        session_view.publish(session_view_buffer);
    };
    // The ego's team as the host has it, learned from the authoritative scoreboard rows -- a
    // spectator has no body, so no snapshot carries it. Declared here (rather than after the
    // handshake loop, its ordinary first use) so adopt_session_info below -- called from BOTH
    // the handshake loop and the main loop -- can name it too.
    std::uint8_t session_team = 0;
    // The scoreboard table merged from k_stats_batch rows; restarted at every adopted Welcome,
    // since a restarted host numbers its sets from 1 again.
    RowBatchAssembler<ScoreEntryData> stats_assembler{&sameStatsRow};
    // The roster and the spawn markers merged from their row batches, restarted with the stats.
    RowBatchAssembler<AgentIdentity> roster_assembler{&sameRosterRow};
    RowBatchAssembler<SpawnMarkerEntryData> markers_assembler{&sameSpawnMarkerRow};
    std::uint32_t forced_team_moves = 0;
    std::uint32_t mode_changes = 0;
    std::uint32_t respawn_refusals = 0;
    // The host's count at which the published one is 0. Below 0 once a restarted host counts from 0
    // again while changes of the host before it stay published.
    std::optional<std::int64_t> mode_changes_baseline;
    // Whether the next counted k_match_state renews the baseline: set by an adopted main-loop
    // Welcome of another stream epoch without an agent id, cleared only by that match state. A
    // Welcome with an agent id leaves it: a spawn does not tell this host's count.
    bool renew_mode_changes_baseline = false;
    // The mode of the last counted k_match_state; meaningful once the baseline is set.
    ModeKind counted_mode = ModeKind::k_roam;
    // The server-announced session clamp (k_session_info). Snapshots never
    // carry the constraint, so this sticky value re-applies to the predicted
    // client after every (re)build and reconcile -- otherwise a deserialized
    // snapshot would silently re-clamp an unclamped session. nullopt until the
    // first announcement (assume clamped, the default) arrives.
    std::optional<MovementConstraint> announced_constraint;
    // Loads `name` (the map of a session info or of a Welcome) into reloaded_map/active_map; a
    // no-op for the loaded map and for an empty name. False when the map failed to load: the
    // caller then leaves the session (leave_without_map).
    auto const reload_map_for = [&](std::string const& name) -> bool {
        if (name.empty() || name == loaded_map_name) return true;
        try {
            std::string const path = platform::resolveRuntimePath(name);
            GameMap loaded = loadMap(path);
            dropSkyboxPixels(loaded);
            reloaded_map = std::make_shared<GameMap const>(std::move(loaded));
            active_map = reloaded_map.get();
            loaded_map_name = name;
            std::printf("[net] server map '%s' -- loaded\n", name.c_str());
            return true;
        } catch (std::exception const& e) {
            std::printf("[net] server map '%s' -- failed to load: %s\n", name.c_str(), e.what());
            return false;
        }
    };
    // The map named by the most recently received SessionInfo, updated unconditionally: tells
    // whether a session info names a new map, and what the recording owes after a delay when the
    // Welcome names no map.
    std::string last_announced_map_name = initial_map_name;
    bool match_state_since_map = false;
    std::deque<MatchEventTag> match_event_ring;  // what the banner overlay shows
    // The server's latest k_match_state, kept sticky: the HUD, the ladder and
    // the spawn-on-promotion rule all read the announcement, never a local
    // recomputation. Unset until the first one arrives (roam shows nothing).
    // Another map's zone owners are dropped from it when a new map is announced.
    std::optional<MatchStateData> announced_match_state;
    auto last_hello = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    // False when the map it names failed to load: the caller then leaves the session.
    auto const adopt_session_info = [&](std::vector<std::byte> const& datagram) -> bool {
        SessionInfoData const info = decodeSessionInfo(datagram);
        announced_constraint = info.constraint;
        // ISSUE 27-01-01-04 a delayed spectator without the new map sees the wrong terrain, no
        // message
        if (delay.delayed) {
            if (client) client->setConstraintOverride(info.constraint);
            if (!info.map_name.empty()) last_announced_map_name = info.map_name;
            held_session_info = datagram;
            return true;
        }
        if (!info.map_name.empty() && info.map_name != last_announced_map_name) {
            match_state_since_map = false;
            if (announced_match_state) announced_match_state->zone_owners.clear();
            dropZoneEvents(&match_event_ring);
            MatchViewState stale_match = session_view.current().match;
            stale_match.mode_announced = false;
            stale_match.zone_owners.clear();
            stale_match.events.assign(match_event_ring.begin(), match_event_ring.end());
            session_view.setMatch(std::move(stale_match));
        }
        // Flushed immediately (not batched to the next tick's end-of-loop publish): this lambda
        // also runs from the pre-loop handshake spin below, before the main tick loop -- and
        // hence its own end-of-tick publish -- has run even once. main.cpp's k_connecting exit
        // depends on seeing `session.map_name` as soon as it is announced. `team_count` is left
        // exactly as it was (SessionInfo carries no team_count of its own; only k_match_state
        // updates it, below).
        session_view.setSession(sessionInfoOf(info), session_view.current().team_count);
        session_view.setDelay(delay);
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
            session_view.resetWorld();
            session_view.clearMatchSummaries();
            session_view.setPoll({}, nowNs());
            joiner_link.local_id = k_unspawned_agent_id;
            joiner_link.awaiting_map_welcome = true;
            session_view.setWorld(WorldState{}, k_unspawned_agent_id, {}, ui::BodilessKind::k_owed,
                                  session_team);
            session_view.setPresentation(WorldPresentation{});
            session_view.publish(session_view_buffer);
        }
        if (!reload_map_for(info.map_name)) return false;
        begin_replay_map(info.map_name);
        // Restarted only after the blocking load: a Welcome that arrived during it is received
        // before the first Hello of the wait is due.
        if (map_changing && joiner_link.awaiting_map_welcome) {
            last_hello = std::chrono::steady_clock::now();
        }
        return true;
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
    std::optional<std::chrono::steady_clock::time_point> first_hello_time;
    auto last_wait_notice = last_hello;
    static_cast<void>(beginHelloEpisode(joiner_link));
    // What arrived in one batch behind the Welcome that ended the handshake (the host sends its
    // match state, roster and markers right after it): the first main-loop iteration takes it,
    // ahead of its own receive.
    std::vector<Datagram> behind_welcome;
    while (!client && !stop_token.stop_requested()) {
        std::vector<Datagram> batch = link.receive();
        auto received = batch.begin();
        for (; received != batch.end() && !client; ++received) {
            std::vector<std::byte> const& datagram = received->bytes;
            try {
                replay.clientMessage(datagram);
                if (messageType(datagram) == MessageType::k_welcome) {
                    std::uint32_t const epoch = decodeWelcomeStreamEpoch(datagram);
                    if (!welcomeRestartsStream(joiner_link, epoch)) continue;
                    // Whatever can throw comes before the epoch is adopted: a refused Welcome
                    // must leave a later one of the same epoch welcome.
                    WorldState world = decodeWelcomeWorld(datagram);
                    std::uint64_t const action_seq_floor = decodeWelcomeActionSeqFloor(datagram);
                    std::string const world_map = decodeWelcomeMapName(datagram);
                    joiner_link.stream_epoch = epoch;
                    joiner_link.local_id = decodeWelcomeAgentId(datagram);
                    setClientReplayViewer(replay, joiner_link.local_id);
                    next_action_seq = std::max(next_action_seq, action_seq_floor);
                    if (!reload_map_for(world_map)) {
                        leave_without_map(world_map);
                        return;
                    }
                    begin_replay_map(world_map);
                    client.emplace(shared_active_map(), joiner_link.local_id, world,
                                   k_input_log_capacity, next_action_seq);
                    client->setRemoteRoundSource(RemoteRoundSource::k_feed);
                    restore_loadouts(world);
                    session_view.resetWorld();
                    session_view.clearMatchSummaries();
                    session_view.setPoll({}, nowNs());
                    joiner_link.map_generation = decodeWelcomeMapGeneration(datagram);
                    replay_map_begun_since_welcome = false;
                    if (announced_constraint) client->setConstraintOverride(*announced_constraint);
                    if (announced_sim_rules) {
                        client->setMatchOverride(announced_sim_rules->friendly_fire);
                    }
                    connect_progress.connected = true;
                    session_view.setConnectProgress(connect_progress);
                } else if (messageType(datagram) == MessageType::k_session_info) {
                    if (!adopt_session_info(datagram)) {
                        leave_without_map(last_announced_map_name);
                        return;
                    }
                } else if (messageType(datagram) == MessageType::k_sim_rules) {
                    adopt_sim_rules(datagram);
                } else if (messageType(datagram) == MessageType::k_join_refused) {
                    // The host declined us (server full, or kicked): retrying would just
                    // spin, so say why and give the port back.
                    JoinRefusalReason const reason = decodeJoinRefused(datagram);
                    if (reason == JoinRefusalReason::k_version_mismatch) {
                        connect_progress.server_version = decodeJoinRefusedVersion(datagram);
                    }
                    std::printf("[net] %s:%u refused the join -- %s\n", host_address.c_str(), port,
                                joinRefusalText(reason, connect_progress.server_version).c_str());
                    connect_progress.refusal = connectRefusalFor(reason);
                    session_view.setConnectProgress(connect_progress);
                    session_view.publish(session_view_buffer);
                    return;
                }
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }
        behind_welcome.assign(std::make_move_iterator(received),
                              std::make_move_iterator(batch.end()));
        if (!client) {
            auto const now = std::chrono::steady_clock::now();
            if (now - last_hello >= std::chrono::milliseconds(500)) {
                link.send(encodeHello(k_game_version, joiner_link.hello_nonce));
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
    if (!client) {  // stop requested while waiting
        if (first_hello_time) send_leaves();
        return;
    }
    link.send(player_info_msg);
    std::printf("[net] connected -- choose a spawn\n");
    session_view.setWorld(client->state(), joiner_link.local_id, {}, ui::BodilessKind::k_owed,
                          k_spectator_team);
    session_view.setPresentation(client->presentation());
    session_view.publish(session_view_buffer);

    RequestCursor respawn_cursor;
    RequestCursor identity_cursor;
    RequestCursor team_cursor;
    RequestCursor suicide_cursor;
    RequestCursor spawn_release_cursor;
    app::LocalDeathTracker local_death;
    // session_team is declared above (with adopt_session_info, which also needs it).
    // Whether the last team pick WE sent was a spectate request, mirrored the
    // instant it is sent (this client is the only source of its own intent,
    // so there is no round trip to wait out here) -- session_team alone
    // cannot tell a deliberate watch from "no stats row seen yet".
    bool watching_by_choice = false;
    // The last team choice, repeated to a host that no longer knows this client.
    TeamMemory team_memory;
    RequestCursor chat_cursor;
    RequestCursor voice_cursor;
    RequestCursor poll_cursor;
    std::deque<ChatLineTag> chat_ring;  // what the overlay shows (see publishChatLine)
    ui::DuelSpawnIntent spawn_intent;
    // The spawn a promotion re-uses: whatever the player last picked, so a
    // promoted duelist lands back where it chose to be. Unset until the
    // funnel actually sends a SpawnRequest -- see runPhysicsThread's
    // identical field for why this must not default to a placeholder.
    std::optional<SpawnRequestData> last_spawn_request;
    std::int64_t last_applied_snapshot_ns = -1;
    joiner_link.last_welcome_ns = toNanos(client->state().tick);
    // The predicted tick, and so every input's stamp, leads the newest applied
    // snapshot's tick by stampTicksAfterSnapshot(round trip)
    // (client/input_lead.hpp): the snapshot is half a round trip old on arrival
    // and the input needs the other half to reach the host before it produces
    // its tick. Anchored at each applied snapshot (anchoredLeadTargetNs) and
    // set at each Welcome. Above the floor, LeadShedder (client/lead_shedding.hpp)
    // sheds the excess one tick per second by running this loop 1 % slow while
    // the host's uplink slack report allows.
    constexpr int k_max_predict_steps_per_loop = 4;  // catch-up burst bound
    constexpr std::int64_t k_ping_interval_ns = 500'000'000;
    std::int64_t stamp_ticks = stampTicksAfterSnapshot(std::nullopt);
    std::optional<RoundTripNs> round_trip;
    auto last_ping_time = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    std::int64_t target_ns = toNanos(client->tick()) + stamp_ticks * k_tick_ns;
    LeadShedder lead_shedder;
    std::int64_t shed_run_loops = 0;
    // Projectiles are REMOTE entities: rendered from the authoritative
    // snapshots, not from the predicted world. The client predicts ~RTT ahead,
    // so stepping the host's projectiles forward through that window
    // fast-forwards them into their impact/despawn -- they vanish (while the
    // explosion they spawn survives, since it's static). Reconstructed from
    // reliable events at full rate instead (RemoteProjectileReconstructor,
    // RemoteExplosionFeed below), never sampled from 20 Hz snapshots. A
    // reconstructed round hides where it meets an agent as this client
    // predicts that agent, and shows again when no server end event follows
    // within the smoothed round trip plus a grace (setRoundTrip).
    // Reliable one-shot sub-stream: unwraps the host's bundles (hit confirms,
    // game events, action verdicts, ...) and acks them: every k_inputs carries its ack unit, and a
    // loop that sends none sends the owed ack as a bundle without entries. Its clock is this loop's
    // own iteration count -- the stream never reads a wall clock. Spawn requests, chat lines, team
    // picks and ballots go out again on the joined client's early schedule; payloads past their
    // schedule ride along with a younger payload's first send or early copies, then follow the
    // ping-fed round-trip timeout. Authored actions never ride it: see `outbox`. Event batches, hit
    // confirms and damage cues come out on arrival, everything else in the host's send order.
    ReliableStream reliable{joinedClientReliableConfig(), joiner_link.stream_epoch};
    // Event batches whose Welcome has not been dispatched yet: of a newer map generation, or of the
    // live match while still delayed. The stream counts them as received, so no copy comes again.
    HeldGameEvents held_events;
    // The authored actions the host has not acknowledged: every k_inputs datagram carries them
    // until an applied snapshot's actions_received or a verdict covers them, or the late window
    // closes, so a lost datagram delays an action by one tick and nothing else holds it back.
    ActionOutbox outbox;
    SpawnRetry spawn_retry;
    std::int64_t reliable_now_ticks = 0;
    // Its true rounds (projectiles()) are recorded; the view, the round ledger and the sound scene
    // get the drawn ones (presentedProjectiles()), late remote rounds warped from the muzzle.
    RemoteProjectileReconstructor remote_reconstructor(joiner_link.local_id);
    // The source of every drawn explosion: the server's from the reliable event stream at full
    // rate, own blasts led at their predicted tick and the detonations of never-hidden remote
    // rounds (see client/remote_explosion_feed.hpp). Drawn on the catch-up clock (presented()),
    // recorded at the true stamps (explosions()).
    RemoteExplosionFeed remote_explosions;
    // Redundant input buffer: every k_inputs carries the last inputRedundancyTicks(round_trip)
    // *stamped* controls (tick tags dedupe re-sends), every copy that can still reach the host
    // before it produces its tick, so a control survives the loss of a few datagrams in a row.
    std::deque<PlayerControls> input_history;
    CorrectionSmoother smoother;
    OwnRoundOffsets own_round_offsets;
    RemoteCorrections remote_corrections;
    RemoteLookSmoother remote_looks;
    // The cadence snapshot parts of recent ticks and the delta baselines: the records of every
    // complete tick, keyed by tick. Every k_inputs names the newest complete tick, a base the
    // server may delta against; re-encoding the decoded world reproduces the server's records
    // exactly (the serializer is deterministic and every field round-trips bit-exact), so both ends
    // hold the same baseline without shipping it twice.
    SnapshotIntake snapshot_intake;
    snapshot_intake.setMapGeneration(joiner_link.map_generation);
    // Sounds split by origin: own fires and own blasts that no agent caused are led locally
    // (k_local) at the predicted step that produced them; other own blasts, remote shots and
    // remote blasts come from the reliable event stream (k_remote).
    // Explosions this client already played ahead of the server: remote ones at the reconstructor's
    // detonation, own ones led from the prediction.
    LedExplosions led_explosions;
    // Round blasts, own and remote, that were led here or whose server event has arrived, so each
    // is led once.
    OwnBlastLeads own_blast_leads;
    // Every agent's last observed position, where a k_kill's death cue is placed.
    std::map<std::uint64_t, SoundVec3> kill_positions;
    // Plays each detonation of the reconstructor's last step as a remote explosion now and holds
    // it as led, so the server's own k_explosion for it does not play again. A round whose
    // k_explosion has already arrived sounded with it and is skipped. The detonations of
    // rounds never hidden on an agent contact are also led into the explosion feed as visuals,
    // stamped at their detonation tick, so a catch-up detonation warps from there.
    auto const lead_detonations = [&] {
        std::int64_t const now_ns = nowNs();
        for (ExplosionEvent const& detonation : remote_reconstructor.detonations()) {
            if (!own_blast_leads.tryLead(detonation.projectile_id, now_ns)) continue;
            SoundVec3 const position = toSoundVec3(detonation.position);
            spool.liveSounds()->push(SoundEvent{.kind = SoundKind::k_explosion,
                                                .origin = SoundOrigin::k_remote,
                                                .weapon = detonation.weapon,
                                                .source_id = detonation.owner,
                                                .object_id = detonation.projectile_id,
                                                .source_position = position,
                                                .play_at_ns = now_ns,
                                                .tape_epoch_ns = spool.live_epoch_ns});
            led_explosions.lead(detonation.projectile_id, position, now_ns);
        }
        for (ExplosionEvent const& detonation : remote_reconstructor.leadableDetonations()) {
            remote_explosions.lead(detonation.projectile_id,
                                   Explosion{.position = detonation.position,
                                             .source_weapon = detonation.weapon,
                                             .spawn_timestamp = detonation.tick,
                                             .owner = detonation.owner,
                                             .projectile_id = detonation.projectile_id});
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
    // Feeds the round ledger what the renderer draws at `predicted_world`'s tick: the
    // reconstructor's drawn remote rounds plus the predicted world's own rounds.
    auto const observe_rounds = [&](WorldState const& predicted_world) {
        WorldState observed;
        observed.tick = predicted_world.tick;
        observed.projectiles = remote_reconstructor.presentedProjectiles();
        for (ProjectileState const& p : predicted_world.projectiles) {
            if (p.spawn.owner == joiner_link.local_id) observed.projectiles.push_back(p);
        }
        session_view.observeRounds(observed);
    };
    // One edge-detector pass per applied snapshot, fed the snapshot's OWN deployables/tick rather
    // than client->state()'s (which also carries local prediction) -- mines are never locally
    // predicted, so the just-arrived authoritative values are exactly what a host/local pass would
    // have seen.
    MineSoundEdges mine_sound_edges;
    // Applies an authoritative world -- whole or from some of its parts -- through the one
    // shared path: newest-only, feeds the correction smoother, re-anchors the lead target.
    // Complete ticks are remembered as baselines at the end of each drained batch; the k_inputs
    // sent later in the loop acks the newest one.
    auto const apply_authoritative = [&](ReceivedSnapshot const& received) {
        WorldState const& snapshot = received.world;
        // A snapshot in flight from before an announced map change, arriving after
        // adopt_session_info dropped `client` and before the fresh k_welcome rebuilds it: there
        // is nothing to apply it to yet.
        if (!client) return;
        std::int64_t const snapshot_ns = toNanos(snapshot.tick);
        if (snapshot_ns <= last_applied_snapshot_ns) return;
        // Measure how far the reconcile moved the predicted ego; the
        // render-side smoother eases that delta out.
        auto const before = localAgentPositionMm(client->state(), joiner_link.local_id);
        auto const before_all = agentPositionsMm(client->state());
        {
            profile::Scope const reconcile_scope("session.client_reconcile");
            client->applySnapshot(snapshot, received.complete, received.actions_received);
        }
        outbox.acknowledge(received.actions_received);
        outbox.expire(snapshot.tick);
        auto const after = localAgentPositionMm(client->state(), joiner_link.local_id);
        remote_corrections.onReconcile(before_all, agentPositionsMm(client->state()),
                                       joiner_link.local_id);
        if (before && after) {
            smoother.onCorrection(*before, *after);
        } else {
            smoother.reset();  // ego (dis)appeared: nothing to ease
        }
        last_applied_snapshot_ns = snapshot_ns;
        lead_shedder.observe(
            snapshot.tick, leadHeadroomTicks(tickFromNanos(target_ns), snapshot.tick, stamp_ticks),
            received.uplink_slack_ticks);
        pushMineSoundCues(mine_sound_edges.update(snapshot.deployables, snapshot.tick),
                          SoundOrigin::k_remote, nowNs(), spool.live_epoch_ns, spool.liveSounds());
        // Lead resync: keep the predicted tick at least `stamp_ticks` ahead of
        // the freshest authoritative tick, clamped so a stall or clock drift
        // can't run it away.
        target_ns = anchoredLeadTargetNs(target_ns, snapshot_ns, stamp_ticks);
    };
    // Rebuilds everything known of other agents' rounds and blasts from nothing, for the current
    // id.
    auto const forget_remote_entities = [&] {
        remote_reconstructor = RemoteProjectileReconstructor{joiner_link.local_id};
        if (round_trip) {
            remote_reconstructor.setRoundTrip(fromNanos(std::llround(round_trip->srtt_ns)));
        }
        led_explosions.clear();
        own_blast_leads.clear();
        kill_positions.clear();
        remote_explosions.reset();
    };
    // The mode-change count the last iteration published, live or delayed.
    std::uint32_t shown_mode_changes = 0;
    // The view goes on from another match than the one last published: new epochs, no sound, buffer
    // or snapshot of the old one.
    auto const switch_match = [&] {
        session_view.resetWorldAbove(spool.view.current());
        session_view.resetWorldAbove(delayed_spool.view());
        delayed_spool.reset();
        spool.state = SpoolState{};
        spool.pending_killcam.reset();
        spool.gate.settle(false, spool.live_epoch_ns, sound_queue);
        spool.live_epoch_ns = nowNs();
        replay.clearLive();
        snapshot_intake.clear();
    };
    auto const start_delay = [&](DelayStateData const& state) {
        switch_match();
        delay =
            DelayView{.delayed = true,
                      .delay_s = state.delay_s,
                      .starts_at_ns = nowNs() + state.starts_in_s * std::int64_t{1'000'000'000}};
        if (client) {
            WorldState empty;
            empty.tick = client->state().tick;
            empty.rules = client->state().rules;
            next_action_seq = client->nextActionSeq();
            client.emplace(shared_active_map(), joiner_link.local_id, empty, k_input_log_capacity,
                           next_action_seq);
            client->setRemoteRoundSource(RemoteRoundSource::k_feed);
            if (announced_constraint) client->setConstraintOverride(*announced_constraint);
            if (announced_sim_rules) client->setMatchOverride(announced_sim_rules->friendly_fire);
        }
        forget_remote_entities();
        agent_loadouts.clear();
        outbox.clear();
        mine_sound_edges.reset();
        input_history.clear();
        smoother.reset();
        own_round_offsets.reset();
        remote_corrections.reset();
        remote_looks.reset();
        lead_shedder.reset();
        match_event_ring.clear();
        if (announced_match_state)
            announced_match_state = redactedMatchState(*announced_match_state);
        stats_assembler.restart();
        markers_assembler.restart();
        session_view.setStats({});
        session_view.setSpectators({});
        session_view.setSpawnMarkers({});
        session_view.clearMatchSummaries();
        session_view.setPoll({}, nowNs());
        session_view.setHit(HitConfirmation{});
        if (joiner_link.local_id != k_unspawned_agent_id || watching_by_choice) {
            session_team = k_spectator_team;
        }
    };
    auto const end_delay = [&] {
        switch_match();
        delay = DelayView{.delay_s = delay.delay_s};
        // The map the server is on now; the k_session_info of the live match may still be under
        // way.
        if (held_session_info) {
            session_view.setSession(sessionInfoOf(decodeSessionInfo(*held_session_info)),
                                    session_view.current().team_count);
            held_session_info.reset();
        }
        // A mode change the delayed match had not shown yet shows now.
        if (mode_changes != shown_mode_changes) watching_by_choice = false;
    };
    // Server-liveness watchdog: snapshots normally arrive at 20 Hz, so ANY
    // stretch of k_server_timeout without a datagram that proves the host alive
    // (provesHostAlive: not a refusal, nor a k_reliable of another epoch) means
    // it is gone (crashed, killed, or the network dropped). The client then freezes the
    // rendered world and Hellos on a slow cadence until the host answers --
    // whether it merely blipped (it still knows our agent) or restarted (we
    // get the unspawned sentinel and go through the picker again).
    constexpr auto k_server_timeout = std::chrono::seconds(3);
    constexpr auto k_reconnect_hello_interval = std::chrono::seconds(1);
    auto last_server_datagram = std::chrono::steady_clock::now();
    auto last_reconnect_hello = last_server_datagram;
    std::vector<AgentAction> own_actions;
    std::vector<BounceEvent> own_bounces;
    std::vector<BounceEvent> remote_bounces;
    auto next_tick = std::chrono::steady_clock::now();
    app::ProfileInstall const profile_install(profile);
    app::LiveProfilePublisher profile_publisher;
    while (!stop_token.stop_requested()) {
        // A token challenge is no sequenced datagram: it may replace our token only while we
        // re-handshake (acceptsUnauthenticatedControl), never in a running session.
        link.setAcceptChallenge(acceptsUnauthenticatedControl(joiner_link));
        std::optional<profile::FrameScope> frame_scope;
        frame_scope.emplace();
        ++reliable_now_ticks;
        replay.clientTick();
        std::optional<profile::Scope> receive_scope;
        receive_scope.emplace("session.receive");
        // Unwrap first: reliable bundles are consumed by the sub-stream,
        // which hands back the inner datagrams it completed, in order but for
        // the event batches, hit confirms and damage cues, which come on
        // arrival (deliversOnArrival). The switch below then dispatches reliable and unreliable
        // arrivals alike.
        std::vector<std::vector<std::byte>> datagrams;
        // While a reconnect's or a map-wait re-Hello's Welcome is outstanding, the host's
        // reliable stream for us restarted at seq 1 but ours still holds the old delivered mark:
        // an entry met now would be dropped as a duplicate and acked cumulatively, so the host
        // would retire it unseen. Such bundles are skipped (unacked, so the host resends them),
        // and the stream is reset to the new epoch at the Welcome that answers the newest Hello
        // (welcomeRestartsStream), before anything after it is unwrapped; a Welcome of the old
        // stream resets nothing.
        bool reliable_restart_pending = awaitsReliableRestart(joiner_link);
        std::vector<Datagram> arrivals = std::exchange(behind_welcome, {});
        std::ranges::move(link.receive(), std::back_inserter(arrivals));
        for (auto& [from, raw] : arrivals) {
            if (provesHostAlive(joiner_link, raw)) {
                last_server_datagram = std::chrono::steady_clock::now();
            }
            try {
                if (!raw.empty()) {
                    MessageType const raw_type = messageType(raw);
                    // A raw refusal is honoured only while re-handshaking; an admitted session
                    // takes one only from the reliable stream, so a forged datagram from the
                    // server's address cannot end it.
                    if (raw_type == MessageType::k_join_refused &&
                        !acceptsUnauthenticatedControl(joiner_link)) {
                        continue;
                    }
                    if (reliable_restart_pending && raw_type == MessageType::k_reliable) continue;
                    if (reliable_restart_pending && raw_type == MessageType::k_welcome) {
                        std::uint32_t const epoch = decodeWelcomeStreamEpoch(raw);
                        if (welcomeRestartsStream(joiner_link, epoch)) {
                            // Throws for a Welcome the dispatch below would refuse, its floor and
                            // map name included: that one must not restart the stream.
                            static_cast<void>(decodeWelcomeWorld(raw));
                            reliable.reset(epoch);
                            held_events.clear();
                            reliable_restart_pending = false;
                        }
                    }
                }
                reliable.unwrap(std::move(raw), &datagrams);
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }
        std::deque<std::vector<std::byte>> to_dispatch(std::make_move_iterator(datagrams.begin()),
                                                       std::make_move_iterator(datagrams.end()));
        while (!to_dispatch.empty()) {
            std::vector<std::byte> const datagram = std::move(to_dispatch.front());
            to_dispatch.pop_front();
            try {
                if (delay.delayed && isUnorderedMatchMessage(messageType(datagram))) continue;
                if (messageType(datagram) == MessageType::k_game_events &&
                    held_events.hold(datagram, decodeGameEventsMapGeneration(datagram),
                                     joiner_link.map_generation, delay.delayed)) {
                    continue;
                }
                replay.clientMessage(datagram);
                switch (messageType(datagram)) {
                    case MessageType::k_welcome: {
                        // (Re)spawn confirmed: adopt our (possibly new) id + world.
                        // Staleness, reconnect and map change: adoptWelcome
                        // (session/joiner_link.hpp).
                        WorldState world = decodeWelcomeWorld(datagram);
                        std::string const world_map = decodeWelcomeMapName(datagram);
                        std::int64_t const world_ns = toNanos(world.tick);
                        std::uint32_t const held_generation = joiner_link.map_generation;
                        std::uint32_t const held_epoch = joiner_link.stream_epoch;
                        std::optional<WelcomeAdoption> const adoption = adoptWelcome(
                            joiner_link,
                            WelcomeFacts{decodeWelcomeAgentId(datagram),
                                         decodeWelcomeMapGeneration(datagram), world_ns,
                                         decodeWelcomeStreamEpoch(datagram)});
                        if (!adoption) break;
                        // The client below is built on the map of its own world, whichever of this
                        // Welcome and the session info came first.
                        if (!reload_map_for(world_map)) {
                            leave_without_map(world_map);
                            return;
                        }
                        stats_assembler.restart();
                        roster_assembler.restart();
                        markers_assembler.restart();
                        spawn_retry.clear();
                        bool const was_reconnect = adoption->was_reconnect;
                        bool const was_map_change = adoption->was_map_change;
                        // True on every Welcome that changes the local id from the unspawned
                        // sentinel to a real id: the first spawn, a respawn after death, or the
                        // first body after a map change's reset (the very first Welcome of all is
                        // consumed by the pre-loop handshake above, never reaching this case).
                        bool const first_real_id = adoption->first_real_id;
                        if (was_reconnect) {
                            std::printf("[net] reconnected\n");
                            replay.clearLive();
                        }
                        // The host states a delay again after every answered Hello, so an outage
                        // ends the one before it.
                        bool const was_delayed = delay.delayed;
                        if (was_reconnect) {
                            if (was_delayed) end_delay();
                            delay = DelayView{};
                        }
                        // Before this world is recorded, also when the session info that names the
                        // map comes later.
                        if (!was_delayed) begin_replay_map(world_map);
                        // A restarted server may be on another map under the same generation; while
                        // delayed neither its session info nor this Welcome begins that map's file.
                        bool const delayed_onto_new_map =
                            was_delayed && !world_map.empty() && replay_map_name != world_map;
                        if (replay_map_name && !replay_map_begun_since_welcome &&
                            (was_map_change || delayed_onto_new_map)) {
                            if (was_delayed || owed_replay_map) {
                                owed_replay_map =
                                    world_map.empty() ? last_announced_map_name : world_map;
                            } else {
                                restartReplayMap(replay, stemOfMapPath(*replay_map_name), "replay");
                            }
                        }
                        replay_map_begun_since_welcome = false;
                        // A reconnect's Hello, or a re-Hello while awaiting a map-change Welcome
                        // (GameHost::onHello restarts this joiner's reliable
                        // sequence exactly like a reconnect's Hello does), restarted the host's
                        // reliable sequence at 1: the receive loop above already reset `reliable`
                        // when it met this Welcome, so bundles after it are judged afresh.
                        setClientReplayViewer(replay, joiner_link.local_id);
                        if (client) next_action_seq = client->nextActionSeq();
                        next_action_seq =
                            std::max(next_action_seq, decodeWelcomeActionSeqFloor(datagram));
                        if (was_reconnect || was_map_change) {
                            agent_loadouts.clear();
                            outbox.clear();
                        }
                        // The Welcome carries only our own agent and the flags: within the same
                        // session every other agent, deployable and rubber patch carries over
                        // from the last snapshot, so nothing blinks out on a respawn.
                        WorldState const rebuilt =
                            client && !was_reconnect && !was_map_change
                                ? mergeWelcomeWorld(world, client->lastSnapshot()
                                                               ? *client->lastSnapshot()
                                                               : client->state())
                                : world;
                        client.emplace(shared_active_map(), joiner_link.local_id, rebuilt,
                                       k_input_log_capacity, next_action_seq);
                        client->setRemoteRoundSource(RemoteRoundSource::k_feed);
                        remote_reconstructor.relist();
                        restore_loadouts(world);
                        if (was_reconnect || was_map_change) {
                            session_view.resetWorld();
                        } else {
                            session_view.resetRounds();
                        }
                        session_view.clearMatchSummaries();
                        if (was_reconnect || was_map_change) session_view.setPoll({}, nowNs());
                        // Re-arm the sticky clamp on the rebuilt client (the
                        // fresh world defaults to clamped until this re-applies).
                        if (announced_constraint)
                            client->setConstraintOverride(*announced_constraint);
                        // Same re-arm for the sticky match override (the fresh
                        // world defaults to live/no-friendly-fire otherwise).
                        if (announced_sim_rules) {
                            client->setMatchOverride(announced_sim_rules->friendly_fire);
                        }
                        // A new stream (a reconnect, or a Hello of a map wait) or a new
                        // generation restarts what the host knows of us, so held parts and
                        // baselines are dead; an ordinary respawn keeps them
                        // (they still match the host's acks) and only skips ticks up to the
                        // Welcome's world. A map change's new generation makes the intake forget
                        // and ignore every part of the old map.
                        if (joiner_link.stream_epoch != held_epoch) snapshot_intake.clear();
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
                        // spectator too, not just a spawned body) and resets only on a Hello (a
                        // reconnect or a map-wait re-Hello) -- never on a respawn, a SpawnRequest
                        // or a map change. Resetting our delivered seq on every such Welcome would
                        // desync it from the host's still-advancing counter and silently kill the
                        // event stream for the rest of the session; the reset above covers exactly
                        // those two Hello cases. The reconstructor and the explosion feed hold no
                        // seq state, just cached remote entities of one world, so they are rebuilt
                        // exactly when the world is replaced or the stream restarted (then a round
                        // listing brings the rounds again). At our first real agent id, and at a
                        // late Welcome of the held world adopted while an announced map change
                        // waits for its own, the same world and event stream go on: every round,
                        // blast and waiting end event stays, and the reconstructor only starts to
                        // filter our own shots under the new id.
                        bool const world_goes_on = !was_reconnect &&
                                                   joiner_link.map_generation == held_generation &&
                                                   joiner_link.stream_epoch == held_epoch;
                        if (!world_goes_on) {
                            forget_remote_entities();
                        } else if (first_real_id) {
                            remote_reconstructor.setLocalAgent(joiner_link.local_id);
                        }
                        // A genuine world reset (never an ordinary respawn, which leaves the
                        // world's own deployables untouched): forget every tracked mine so a
                        // reconnect/map-change doesn't misread an already-armed/alert mine's first
                        // post-reset snapshot as a stale non-rise (see MineSoundEdges' own doc).
                        if (was_reconnect || was_map_change) mine_sound_edges.reset();
                        input_history.clear();
                        smoother.reset();  // a (re)spawn is a teleport, not a correction
                        own_round_offsets.reset();
                        remote_corrections.reset();
                        remote_looks.reset();
                        target_ns = world_ns + stamp_ticks * k_tick_ns;
                        lead_shedder.reset();
                        link.send(player_info_msg);  // (re)announce our identity
                        if (joiner_link.local_id != k_unspawned_agent_id) {
                            std::printf("[net] spawned as agent %llu\n",
                                        static_cast<unsigned long long>(joiner_link.local_id));
                        }
                        // A new stream without an agent id: the host may be a restarted one, which
                        // counts its mode changes from 0, and it holds no team for us, so the last
                        // choice goes out again, ahead of every later spawn request. The published
                        // team follows it as it does for a fresh pick without an id.
                        if (joiner_link.stream_epoch != held_epoch &&
                            joiner_link.local_id == k_unspawned_agent_id) {
                            renew_mode_changes_baseline = true;
                            if (team_memory.held) {
                                reliable.send(encodeTeamRequest(*team_memory.held));
                                session_team = team_memory.held->kind == TeamRequestKind::k_spectate
                                                   ? k_spectator_team
                                                   : 0;
                            }
                        }
                        break;
                    }
                    case MessageType::k_snapshot_part:
                        // Held until the end of the batch; a malformed part throws into the
                        // catch below like any other bad datagram.
                        snapshot_intake.add(datagram);
                        break;
                    case MessageType::k_roster_batch: {
                        // The host's known names/colors merged by agent; agents without an
                        // entry are bots (named render-side). A completed set is recorded as the
                        // whole roster.
                        RowBatchOutcome const outcome =
                            roster_assembler.add(decodeRosterBatch(datagram));
                        if (outcome == RowBatchOutcome::k_ignored) break;
                        session_view.setRoster(roster_assembler.table());
                        if (outcome == RowBatchOutcome::k_completed) {
                            replay.clientMessage(encodeRoster(roster_assembler.table()));
                        }
                        break;
                    }
                    case MessageType::k_spectators:
                        session_view.setSpectators(decodeSpectators(datagram));
                        break;
                    case MessageType::k_spawn_markers_batch: {
                        // Every known player's reserved spawn -- draw them all in the map-select
                        // overlay, own included (the map screen draws its own exclusion ring too).
                        // A completed set is recorded as the whole list.
                        RowBatchOutcome const outcome =
                            markers_assembler.add(decodeSpawnMarkerBatch(datagram));
                        if (outcome == RowBatchOutcome::k_ignored) break;
                        std::vector<SpawnMarkerTag> markers;
                        for (SpawnMarkerEntryData const& e : markers_assembler.table()) {
                            markers.push_back(toSpawnMarkerTag(e));
                        }
                        session_view.setSpawnMarkers(std::move(markers));
                        if (outcome == RowBatchOutcome::k_completed) {
                            replay.clientMessage(encodeSpawnMarkers(markers_assembler.table()));
                        }
                        break;
                    }
                    case MessageType::k_stats_batch: {
                        // Authoritative scoreboard rows from the host, merged by agent; a
                        // completed set is recorded as the whole table.
                        RowBatchOutcome const outcome =
                            stats_assembler.add(decodeStatsBatch(datagram));
                        if (outcome == RowBatchOutcome::k_ignored) break;
                        std::vector<PlayerScore> scores;
                        for (ScoreEntryData const& e : stats_assembler.table()) {
                            if (e.agent_id == joiner_link.local_id) session_team = e.team_id;
                            scores.push_back(toPlayerScore(e));
                        }
                        session_view.setStats(std::move(scores));
                        if (outcome == RowBatchOutcome::k_completed) {
                            replay.clientMessage(encodeStats(stats_assembler.table()));
                        }
                        break;
                    }
                    case MessageType::k_session_info:
                        // The session clamp: feed the sticky override + tell the
                        // app which view toggles the session allows.
                        if (!adopt_session_info(datagram)) {
                            leave_without_map(last_announced_map_name);
                            return;
                        }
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
                        match_state_since_map = true;
                        // While a Hello is unanswered the state may be a restarted host's that came
                        // before its Welcome: shown, not counted.
                        if (!awaitsHelloAnswer(joiner_link)) {
                            std::int64_t const host_count = announced_match_state->mode_changes;
                            if (!mode_changes_baseline) {
                                mode_changes_baseline = host_count;
                            } else if (renew_mode_changes_baseline) {
                                bool const other_mode = announced_match_state->mode != counted_mode;
                                mode_changes_baseline =
                                    host_count - mode_changes - (other_mode ? 1 : 0);
                            }
                            renew_mode_changes_baseline = false;
                            counted_mode = announced_match_state->mode;
                            std::int64_t const counted = host_count - *mode_changes_baseline;
                            if (counted > mode_changes) {
                                mode_changes = static_cast<std::uint32_t>(counted);
                                // A delayed picture gets to the change later (after its publish
                                // below).
                                if (!delayed_spool.hasPicture()) watching_by_choice = false;
                                session_view.setModeChanges(mode_changes);
                                noteTeamModeChange(team_memory, announced_match_state->mode,
                                                   rulesFor(announced_match_state->mode).life,
                                                   announced_match_state->team_count);
                            }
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
                        // ISSUE 27-01-01-11 A resent event can name a zone of the old map
                        pushMatchEvent(event, nowNs(), &match_event_ring);
                        if (std::optional<SoundKind> const cue =
                                flagCueFor(event, agentTeam(joiner_link.local_id,
                                                            *session_view.current().stats,
                                                            client ? client->state().agents
                                                                   : std::vector<PlayerState>{}))) {
                            spool.liveSounds()->push(
                                SoundEvent{.kind = *cue,
                                           .play_at_ns = nowNs(),
                                           .tape_epoch_ns = spool.live_epoch_ns});
                        }
                        for (SoundEvent const& kill_event : killSoundEvents(
                                 event,
                                 joiner_link.local_id != k_unspawned_agent_id
                                     ? std::optional<std::uint64_t>{joiner_link.local_id}
                                     : std::nullopt,
                                 kill_positions, nowNs(), spool.live_epoch_ns)) {
                            spool.liveSounds()->push(kill_event);
                        }
                        std::optional<app::DeathCause> const cause =
                            joiner_link.local_id != k_unspawned_agent_id
                                ? local_death.observe(event, joiner_link.local_id)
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
                        if (!voiceDeliveryShown(delivery)) break;
                        publishChatLine(voiceChatLine(delivery), nowNs(), &chat_ring, &session_view,
                                        delivery.call);
                        spool.liveSounds()->push(voiceLineSound(
                            delivery, client ? client->state().agents : std::vector<PlayerState>{},
                            *session_view.current().stats, *session_view.current().roster, nowNs(),
                            spool.live_epoch_ns));
                        break;
                    }
                    case MessageType::k_hit_confirm: {
                        HitConfirmData const confirm = decodeHitConfirm(datagram);
                        session_view.setConfirmedHit(nowNs(), false);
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
                            reliable.addRttSample(pingRttTicks(sample_ns));
                            round_trip = nextRoundTripNs(round_trip, sample_ns);
                            stamp_ticks = stampTicksAfterSnapshot(round_trip);
                            session_view.setPing(
                                NetworkPing{true, round_trip->srtt_ns / 1'000'000.0});
                            remote_reconstructor.setRoundTrip(
                                fromNanos(std::llround(round_trip->srtt_ns)));
                        }
                        break;
                    }
                    case MessageType::k_game_events: {
                        // Reliable game events (fire/explosion/despawn) for remote projectile
                        // reconstruction + remote sounds, through the reliable stream (which
                        // acks them).
                        // A batch of an older world than the adopted Welcome's is stale: dropped.
                        if (!acceptsGameEvents(joiner_link,
                                               decodeGameEventsMapGeneration(datagram)))
                            break;
                        std::vector<NetGameEvent> const delivered = decodeGameEvents(datagram);
                        MovementConstraint const constraint =
                            announced_constraint.value_or(MovementConstraint{});
                        remote_reconstructor.ingest(delivered, constraint);
                        remote_explosions.ingest(delivered);
                        for (SoundEvent const& event : liveNetEventSounds(
                                 delivered, joiner_link.local_id,
                                 client ? client->state().agents : std::vector<PlayerState>{},
                                 nowNs(), spool.live_epoch_ns, &led_explosions)) {
                            spool.liveSounds()->push(event);
                        }
                        for (NetGameEvent const& event : delivered) {
                            if (event.kind == NetEventKind::k_explosion) {
                                own_blast_leads.hold(event.projectile_id, nowNs());
                            }
                        }
                        if (client) {
                            for (NetGameEvent const& event : delivered) {
                                bool const own = event.owner == joiner_link.local_id;
                                bool const remote_agent =
                                    isAgentMintedProjectileId(event.projectile_id) && !own;
                                if ((event.kind == NetEventKind::k_explosion ||
                                     event.kind == NetEventKind::k_despawn) &&
                                    (own || remote_agent)) {
                                    client->endRound(event.projectile_id, event.tick);
                                }
                            }
                        }
                        break;
                    }
                    case MessageType::k_round_listing: {
                        // The rounds in flight, after a join and after lost events: the rounds
                        // whose end events never came end in the prediction too. Another
                        // generation's list is stale: dropped.
                        RoundListing const listing = decodeRoundListing(datagram);
                        if (!acceptsGameEvents(joiner_link, listing.map_generation)) break;
                        std::vector<std::uint64_t> const ended =
                            remote_reconstructor.adoptListing(listing.rounds, listing.tick);
                        if (client) {
                            for (std::uint64_t const id : ended) client->endRound(id, listing.tick);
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
                            noteTeamAssigned(team_memory, assigned.team_id);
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
                        // Each verdict also acknowledges: the host took that run, so its watermark
                        // reaches the batch's highest seq.
                        {
                            std::vector<ActionVerdict> const verdicts =
                                decodeActionVerdicts(datagram);
                            for (ActionVerdict const& verdict : verdicts) {
                                outbox.acknowledge(verdict.seq);
                            }
                            if (client) client->applyVerdicts(verdicts);
                        }
                        break;
                    case MessageType::k_respawn_refused:
                        // The server's chat line already says why; re-sending the refused
                        // request would only draw the refusal again.
                        (void)decodeRespawnRefused(datagram);
                        session_view.setRespawnRefusals(++respawn_refusals);
                        spawn_retry.clear();
                        break;
                    case MessageType::k_join_refused:
                        // Refused mid-session: a kick delivered through the reliable
                        // stream, or a raw refusal honoured while re-handshaking (a
                        // reconnect into a now-full server). The session is over, so
                        // stop rather than re-Hello forever.
                        {
                            JoinRefusalReason const reason = decodeJoinRefused(datagram);
                            if (reason == JoinRefusalReason::k_version_mismatch) {
                                connect_progress.server_version =
                                    decodeJoinRefusedVersion(datagram);
                            }
                            std::printf(
                                "[net] %s:%u ended the session -- %s\n", host_address.c_str(), port,
                                joinRefusalText(reason, connect_progress.server_version).c_str());
                            connect_progress.refusal = connectRefusalFor(reason);
                            session_view.setConnectProgress(connect_progress);
                            session_view.publish(session_view_buffer);
                            return;
                        }
                    case MessageType::k_poll_state:
                        session_view.setPoll(decodePollState(datagram), nowNs());
                        break;
                    case MessageType::k_delay_batch:
                        if (delay.delayed) delayed_spool.feed(decodeDelayBatch(datagram));
                        break;
                    case MessageType::k_delay_state: {
                        DelayStateData const state = decodeDelayState(datagram);
                        if (state.delayed) {
                            start_delay(state);
                        } else {
                            if (delay.delayed) end_delay();
                            delay.delay_s = state.delay_s;
                        }
                        break;
                    }
                    default:
                        break;  // client never receives hello/input/spawn_request
                }
                // The batches that waited for this Welcome come next, also when the Welcome was a
                // second copy: the first one may have been adopted while still delayed.
                if (messageType(datagram) == MessageType::k_welcome && !delay.delayed) {
                    std::vector<std::vector<std::byte>> released =
                        held_events.take(joiner_link.map_generation);
                    to_dispatch.insert(to_dispatch.begin(),
                                       std::make_move_iterator(released.begin()),
                                       std::make_move_iterator(released.end()));
                }
            } catch (std::exception const&) {
                // Stray/garbage datagram on an open UDP port: ignore it.
            }
        }

        // The batch's snapshot parts: apply the newest tick whose part 0 arrived, whole or
        // partial. An incomplete tick missing our own agent while we have one is held back:
        // last_applied_snapshot_ns stays and its parts stay held, so a late part can still
        // complete it with our own record. Then every complete tick is remembered as a baseline;
        // the next k_inputs names the newest one.
        if (std::optional<ReceivedSnapshot> const received =
                snapshot_intake.takeNewest(last_applied_snapshot_ns)) {
            auto const holds_local = [&](WorldState const& world) {
                return std::ranges::any_of(world.agents, [&](PlayerState const& agent) {
                    return agent.spawn.agent_id == joiner_link.local_id;
                });
            };
            bool const lacks_own_agent =
                !received->complete && client && joiner_link.local_id != k_unspawned_agent_id &&
                holds_local(client->state()) && !holds_local(received->world);
            if (!lacks_own_agent) apply_authoritative(*received);
        }
        snapshot_intake.rememberComplete();

        receive_scope.reset();

        // Replay keys (F9 toggle, F10 ring save): answered as a local chat line, like /record.
        if (std::optional<ReplayRequest> const replay_request = replay_cursor.take(replay_buffer)) {
            ChatLine const line =
                clientReplayKeyLine(replay, replay_request->kind, replay_map_name.has_value());
            std::printf("[replay] %s\n", line.text.c_str());
            publishChatLine(line, nowNs(), &chat_ring, &session_view);
        }

        // Everything below reads/predicts/publishes the predicted client -- absent while a
        // just-announced map change is awaiting its fresh k_welcome; this
        // iteration simply skips it (adopt_session_info already published a bodiless view, and
        // the host resends the Welcome within the same tick it dropped SessionInfo, so this
        // branch normally lasts zero iterations). If the pair was lost outright, re-Hello on
        // the same 500ms cadence the initial handshake uses, first 500 ms after the new map
        // is loaded -- GameHost::onHello answers a known peer with a fresh k_session_info +
        // k_welcome for its KEPT id (never a new one), so this recovers without a full reconnect.
        if (!client) {
            // No inputs leave while there is no client, so the reliable sub-stream sends the ack we
            // owe the host, our own payloads and their copies here. Skipped while the host's stream
            // for us is about to restart: old seqs would land in its fresh stream in place of the
            // new payloads with the same seqs, and the Welcome's reset discards our outbox anyway
            // (no ack is owed, bundles are skipped).
            if (!awaitsReliableRestart(joiner_link)) {
                for (std::vector<std::byte>& outgoing :
                     reliable.drainOutgoing(reliable_now_ticks)) {
                    link.send(std::move(outgoing));
                }
            }
            if (joiner_link.awaiting_map_welcome) {
                auto const now = std::chrono::steady_clock::now();
                if (now - last_hello >= std::chrono::milliseconds(500)) {
                    link.send(encodeHello(k_game_version, noteMapWaitHello(joiner_link)));
                    last_hello = now;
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
        if (!joiner_link.connection_lost && loop_now - last_server_datagram >= k_server_timeout) {
            static_cast<void>(declareConnectionLost(joiner_link));
            std::printf("[net] connection to %s:%u lost -- retrying...\n", host_address.c_str(),
                        port);
        }

        own_actions.clear();
        own_bounces.clear();
        remote_bounces.clear();
        // Whether this loop's predict steps already stepped the reconstructor to client->tick().
        bool reconstructor_stepped = false;
        bool release_requested = false;
        if (joiner_link.connection_lost) {
            // Outage mode: freeze (no prediction, no input/ping traffic -- and
            // the respawn buffer is deliberately NOT consumed, so a picker
            // click made during the outage fires right after reconnecting).
            // Just knock on a slow cadence; the Welcome handler above ends the
            // outage.
            if (loop_now - last_reconnect_hello >= k_reconnect_hello_interval) {
                link.send(encodeHello(k_game_version, joiner_link.hello_nonce));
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

            // A bird's-eye spawn pick (main thread) -> ask the server to spawn us, through the
            // reliable sub-stream. A non-reserve request also arms spawn_retry: its answer, a
            // Welcome, is a plain datagram, so a lost one is asked for again with a doubling wait
            // (SpawnRetry). The retry stops on an adopted Welcome, after
            // k_spawn_retry_max_resends re-sends, once spawnRetryAllowed is false, and when any
            // later spawn request supersedes it (a reserve_only one or a promotion clears it).
            // This message IS the reservation announcement: a reserve_only request (the
            // M-while-alive re-pick) still sends it, updating the marker without touching the
            // body. last_spawn_request is updated unconditionally, reserve_only included -- a
            // promotion replaying it (below) must use the player's LATEST pick. Unlike
            // GameHost::respawnLocal's own m_local_last_spawn_request and a joiner's
            // Joiner::last_spawn_request, which a request for a lost spot (spawnSpotLost) clears,
            // this keeps such a pick, and a promotion does not replay it (pickStillUsable).
            if (std::optional<RespawnRequest> const respawn = respawn_cursor.take(respawn_buffer)) {
                bool const clamped = !announced_constraint || announced_constraint->clamped();
                SpawnRequestData const request = spawnRequestFor(*respawn, clamped);
                last_spawn_request = request;  // what a promotion respawns us at
                last_spawn_request->hold_until_release = false;
                reliable.send(encodeSpawnRequest(request));
                if (request.reserve_only) {
                    spawn_retry.clear();
                } else {
                    spawn_retry.arm(
                        request, nowNs(),
                        spawnRetryRtoNs(reliable.rtoTicks(), k_spawn_request_min_interval_ns));
                }
            }

            // Spawn-on-promotion: the ladder gave us a duelist slot but the
            // server never builds a body, so warmup/intermission waits for us
            // until we ask. One request per promotion, through the reliable
            // sub-stream, with a slow retry of its own (its Welcome is a plain
            // datagram that may be lost).
            if (announced_match_state) {
                bool const has_body = joiner_link.local_id != k_unspawned_agent_id &&
                                      worldHasAgent(client->state(), joiner_link.local_id);
                bool const pick_usable =
                    last_spawn_request &&
                    pickStillUsable(*active_map, *announced_match_state, session_team,
                                    static_cast<double>(last_spawn_request->x_mm),
                                    static_cast<double>(last_spawn_request->y_mm));
                if (spawn_intent.poll(
                        duelSpawnState(*announced_match_state, session_team, has_body, pick_usable),
                        nowNs())) {
                    reliable.send(encodeSpawnRequest(*last_spawn_request));
                    spawn_retry.clear();
                }
            }

            if (std::optional<SpawnRequestData> const again = spawn_retry.poll(
                    nowNs(), spawnRetryAllowed(client->state(), joiner_link.local_id))) {
                reliable.send(encodeSpawnRequest(*again));
            }

            // Team pick: one-shot intent, so it goes through the reliable
            // sub-stream (a dropped datagram would silently leave the player on
            // the wrong team). The server validates it; the accepted assignment
            // comes back on the next snapshot as AgentSpawn::team_id, or, while delayed, as a
            // k_team_assigned.
            if (std::optional<TeamRequest> const team_request = team_cursor.take(team_buffer)) {
                bool const forfeit =
                    team_request->spectate && ui::isLocalDuelist(session_view.current().match);
                watching_by_choice = team_request->spectate && !forfeit;
                // Without an id no stats row ever names our team, so the pick itself does (an auto
                // pick until its k_team_assigned).
                if (joiner_link.local_id == k_unspawned_agent_id) {
                    session_team = team_request->spectate ? k_spectator_team : 0;
                }
                TeamRequestData data;
                data.kind = team_request->spectate    ? TeamRequestKind::k_spectate
                            : team_request->auto_pick ? TeamRequestKind::k_auto_team
                                                      : TeamRequestKind::k_join_team;
                data.team_id =
                    team_request->spectate || team_request->auto_pick ? 0 : team_request->team_id;
                data.role = team_request->role;
                reliable.send(encodeTeamRequest(data));
                noteTeamRequest(team_memory, data, forfeit);
            }

            // Suicide: a one-shot like the team pick (a dropped datagram would
            // leave the player alive with the picker open), so it rides the
            // reliable sub-stream too. The server owns the kill; the death
            // reaches us as the next snapshot's missing body.
            if (std::optional<SuicideRequest> const suicide_request =
                    suicide_cursor.take(suicide_buffer)) {
                reliable.send(encodeSuicideRequest());
                local_death.ego_suicide_requested = true;
            }

            // SPAWN NOW: a one-shot like the suicide, so it rides the reliable
            // sub-stream too; a running kill-cam ends on this iteration's publish.
            if (std::optional<SpawnReleaseRequest> const release =
                    spawn_release_cursor.take(spawn_release_buffer)) {
                reliable.send(encodeSpawnRelease());
                release_requested = true;
            }

            // Chat: a one-shot like the team pick, so it rides the reliable
            // sub-stream too. The server sanitizes/validates it and sends back
            // the k_chat_line -- nothing is shown locally until it does.
            if (std::optional<ChatRequest> const chat_request = chat_cursor.take(chat_buffer)) {
                reliable.send(encodeChat(ChatMessage{chat_request->scope, chat_request->text}));
            }

            if (std::optional<VoiceRequest> const voice_request = voice_cursor.take(voice_buffer)) {
                reliable.send(encodeVoiceCall(voice_request->call));
            }

            if (std::optional<PollActionRequest> const poll_request =
                    poll_cursor.take(poll_buffer)) {
                reliable.send(encodePollAction(poll_request->action));
            }

            // Live identity edit (config menu): re-announce it to the host,
            // which rebroadcasts the roster -- same message as the initial
            // announce, just re-sent outside the join handshake.
            if (std::optional<IdentityRequest> const identity_request =
                    identity_cursor.take(identity_buffer)) {
                player_info_msg =
                    encodePlayerInfo(toAgentIdentity(identity_request->identity, k_ego_agent_id));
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
            target_ns += k_tick_ns;
            // A pass with no step due consumes nothing, so its latched presses carry over; the
            // consumed edges reach the pass's first step only.
            PlayerInputState consumed;
            std::int64_t pass_now_ns = 0;
            if (toNanos(client->tick()) < target_ns) {
                consumed = input_buffer->consume();
                pass_now_ns = nowNs();
            }
            for (int steps = 0;
                 steps < k_max_predict_steps_per_loop && toNanos(client->tick()) < target_ns;
                 ++steps) {
                std::vector<AgentDebugSample> predicted_debug;
                std::int64_t const step_play_at_ns = pass_now_ns + steps * k_tick_ns;
                PredictedTick const predicted = client->predict(
                    steps == 0 ? consumed : withoutEdges(consumed), &predicted_debug);
                for (ProjectileState const& round : client->state().projectiles) {
                    if (round.spawn.owner == joiner_link.local_id && isBeamHit(round)) {
                        reliable.send(encodeBeamHit(round.spawn.id));
                    }
                }
                if (predicted.local_hit) {
                    spool.liveSounds()->push(hitSoundEvent(SoundKind::k_hit_local, step_play_at_ns,
                                                           spool.live_epoch_ns));
                    session_view.setPredictedHit(step_play_at_ns);
                }
                for (SoundEvent const& event :
                     meleeSwingSounds(predicted.melee_swings, client->state().agents,
                                      SoundOrigin::k_local, step_play_at_ns, spool.live_epoch_ns)) {
                    spool.liveSounds()->push(event);
                }
                OwnStepCues const cues = ownStepCues(
                    predicted.fires, predicted.explosions, predicted.local_blocked_hit,
                    client->state().agents, step_play_at_ns, spool.live_epoch_ns, &own_blast_leads);
                for (SoundEvent const& event : cues.sounds) spool.liveSounds()->push(event);
                for (ExplosionEvent const& blast : cues.led) {
                    led_explosions.lead(blast.projectile_id, toSoundVec3(blast.position),
                                        step_play_at_ns);
                    Explosion predicted_blast;
                    predicted_blast.position = blast.position;
                    predicted_blast.source_weapon = blast.weapon;
                    predicted_blast.spawn_timestamp = blast.tick;
                    predicted_blast.owner = blast.owner;
                    predicted_blast.projectile_id = blast.projectile_id;
                    remote_explosions.lead(blast.projectile_id, predicted_blast);
                }
                {
                    // The ledger sees what the renderer draws: remote rounds from the
                    // reconstructor (stepped to this predicted tick, so the publish block below
                    // skips its own step), own rounds from the predicted world. The step also
                    // hides the remote rounds this predicted step ended on an agent (noted
                    // first), and the rounds it newly knows go to the prediction.
                    WorldState const& predicted_world = client->state();
                    for (FedRoundContact const& contact : predicted.fed_round_contacts) {
                        remote_reconstructor.notePredictedContact(
                            contact.projectile_id, contact.tick, contact.position,
                            contact.kind == FedRoundContactKind::k_near);
                    }
                    remote_reconstructor.step(client->tick(), *active_map,
                                              announced_constraint.value_or(MovementConstraint{}),
                                              predicted_world.deployables, predicted_world.agents,
                                              predicted_world.rubber_patches);
                    client->addRemoteRounds(remote_reconstructor.newRounds());
                    remote_bounces.insert(remote_bounces.end(),
                                          remote_reconstructor.bounces().begin(),
                                          remote_reconstructor.bounces().end());
                    lead_detonations();
                    add_unseen_rounds();
                    observe_rounds(predicted_world);
                    reconstructor_stepped = true;
                }
                session_view.setAgentDebug(std::move(predicted_debug));
                input_history.push_back(predicted.controls);
                own_actions.insert(own_actions.end(), predicted.actions.begin(),
                                   predicted.actions.end());
                own_bounces.insert(own_bounces.end(), predicted.bounces.begin(),
                                   predicted.bounces.end());
                while (std::cmp_greater(input_history.size(), inputRedundancyTicks(round_trip))) {
                    input_history.pop_front();
                }
                outbox.add(predicted.actions);
            }
            predict_scope.reset();
            // Ship the recent stamped controls (redundant), every unacknowledged action and the
            // acks; duplicate tags and seqs collapse server-side. The ack unit settles the owed
            // ack, so the drain behind it sends only our own payloads and their copies.
            if (!input_history.empty()) {
                UplinkAcks const acks{.reliable = reliable.takeAck(reliable_now_ticks),
                                      .snapshot_tick_ns = snapshot_intake.newestRemembered()};
                link.send(encodeInputs(
                    std::vector<PlayerControls>(input_history.begin(), input_history.end()),
                    outbox.held(), joiner_link.map_generation, acks));
            }
            for (std::vector<std::byte>& outgoing : reliable.drainOutgoing(reliable_now_ticks)) {
                link.send(std::move(outgoing));
            }
        }
        std::shared_ptr<profile::LiveProfile const> live_profile;
        {
            profile::Scope const profile_scope("session.profile");
            live_profile = profile_publisher.refresh(profile, profile::nowNs());
        }
        std::optional<profile::Scope> publish_scope;
        publish_scope.emplace("session.publish");
        replay.clientOwnActions(own_actions);

        // Render predicted agents (smooth local ego) but authoritative remote
        // entities: remote projectiles from RemoteProjectileReconstructor,
        // explosions from RemoteExplosionFeed -- the server's from reliable
        // events at full rate plus own blasts led at their predicted tick
        // (their own headers explain the tick-stamping), never sampled from
        // 20 Hz snapshots.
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
            if (p.spawn.owner == joiner_link.local_id) own_shots.push_back(p);
        }
        // Overwrite wholesale (never merged): the feed is the source of every
        // drawn explosion, the server's plus blasts led at their predicted
        // tick (see client/remote_explosion_feed.hpp). These are the true
        // stamps the recording keeps; the published view gets presented()
        // below.
        remote_explosions.prune(client->tick());
        render_world.explosions = remote_explosions.explosions();
        if (!reconstructor_stepped) {
            // Advance reconstructed remote projectiles to the client's tick. A loop whose predict
            // steps already stepped them to this tick (nothing ingested or predicted since) skips
            // this: that step would yield no bounces, detonations or unseen rounds and the same
            // rounds.
            MovementConstraint const constraint =
                announced_constraint.value_or(MovementConstraint{});
            remote_reconstructor.step(client->tick(), *active_map, constraint,
                                      render_world.deployables, render_world.agents,
                                      client->state().rubber_patches);
            client->addRemoteRounds(remote_reconstructor.newRounds());
            remote_bounces.insert(remote_bounces.end(), remote_reconstructor.bounces().begin(),
                                  remote_reconstructor.bounces().end());
            lead_detonations();
            add_unseen_rounds();
            observe_rounds(client->state());
        }
        led_explosions.prune(nowNs());
        own_blast_leads.prune(nowNs());
        recordDeducedBounces(own_bounces, remote_bounces, joiner_link.map_generation, replay);
        for (SoundEvent const& event :
             bounceSoundEvents(own_bounces, SoundOrigin::k_local, nowNs(), spool.live_epoch_ns)) {
            spool.liveSounds()->push(event);
        }
        for (SoundEvent const& event : bounceSoundEvents(remote_bounces, SoundOrigin::k_remote,
                                                         nowNs(), spool.live_epoch_ns)) {
            spool.liveSounds()->push(event);
        }
        // Remote projectiles are the reconstructor's full-rate output; own predicted shots come
        // from GameClient. The recording gets the true remote rounds and blast stamps; the view
        // and the sound scene after it the drawn ones.
        render_world.projectiles.clear();
        render_world.projectiles.insert(render_world.projectiles.end(),
                                        remote_reconstructor.projectiles().begin(),
                                        remote_reconstructor.projectiles().end());
        render_world.projectiles.insert(render_world.projectiles.end(), own_shots.begin(),
                                        own_shots.end());
        RenderOffset const ego_offset = smoother.advanceTick();
        own_round_offsets.advanceTick(client->state(), joiner_link.local_id, ego_offset);
        remote_corrections.advanceTick();
        remote_looks.advanceTick(client->state(), joiner_link.local_id);
        // ISSUE 26-12-22-15 A client recording has no worlds while the watcher is delayed
        if (!delay.delayed) {
            if (owed_replay_map) {
                std::string const map_name = *std::exchange(owed_replay_map, std::nullopt);
                if (map_name == replay_map_name) {
                    restartReplayMap(replay, stemOfMapPath(map_name), "replay");
                } else {
                    begin_replay_map(map_name);
                    replay_map_begun_since_welcome = false;
                }
            }
            replay.clientWorld(render_world, client->presentation());
        }
        render_world.projectiles.clear();
        render_world.projectiles.insert(render_world.projectiles.end(),
                                        remote_reconstructor.presentedProjectiles().begin(),
                                        remote_reconstructor.presentedProjectiles().end());
        render_world.projectiles.insert(render_world.projectiles.end(), own_shots.begin(),
                                        own_shots.end());
        // Drawn on the catch-up clock: a late blast plays from its first frame, a warped remote
        // round's blast not before its drawn round reaches it.
        render_world.explosions =
            remote_explosions.presented(client->tick(), remote_reconstructor.clocks());
        session_view.setReplayStatus(replay.status());
        // A delayed client's match state always says live, so it cannot tell whether a shootout
        // round runs.
        MatchStateData const shown_state =
            delay.delayed ? MatchStateData{} : announced_match_state.value_or(MatchStateData{});
        session_view.setWorld(render_world, joiner_link.local_id,
                              RenderSmoothing{.ego = ego_offset,
                                              .rounds = own_round_offsets.offsets(),
                                              .agents = remote_corrections.offsets(),
                                              .looks = remote_looks.looks()},
                              sessionBodilessKind(shown_state, session_team,
                                                  joiner_link.local_id != k_unspawned_agent_id,
                                                  worldHasAgent(render_world, joiner_link.local_id),
                                                  watching_by_choice),
                              session_team);
        session_view.setPresentation(client->presentation());
        local_death.observeBody(session_view.current().local.has_body &&
                                app::bodyStartsLife(session_view.current().local.state));
        session_view.setLocalDeath(local_death.view);
        // Match HUD + banners, from the server's announcement only. The phase
        // deadline is on the authoritative clock, so it is measured against the
        // newest applied snapshot's tick, never the predicted one.
        if (announced_match_state) {
            MatchViewState match_view = makeMatchView(
                *announced_match_state,
                last_applied_snapshot_ns >= 0 ? last_applied_snapshot_ns : toNanos(client->tick()),
                joiner_link.local_id, session_team, match_event_ring);
            match_view.mode_announced = match_state_since_map;
            session_view.setMatch(std::move(match_view));
        }
        // Continuous loops for every audible agent at their rendered position: the ego predicted;
        // the remotes' ski, attach, overcharge and slot loop inputs from the newest applied
        // snapshot, their jet bit from the prediction, which steps them on their carried controls.
        // The render world is not read past this point, so the sound scene takes it over.
        observeAgentPositions(render_world.agents, &kill_positions);
        TickPoint const scene_tick = render_world.tick;
        SoundScene live_scene =
            collectSoundScene(withSnapshotLoopFields(std::move(render_world),
                                                     client->lastSnapshot(), joiner_link.local_id),
                              TapeState{1.0, spool.live_epoch_ns}, nowNs());
        std::ranges::copy(beamHumLoops(*session_view.current().ended_rounds, scene_tick),
                          std::back_inserter(live_scene.loops));

        // The tick's one atomic publish (see runPhysicsThread's identical tail comment): the live
        // view, the rewind buffer's while spooled, or the delayed match's.
        session_view.setSessionProfile(std::move(live_profile));
        session_view.setDelay(delay);
        if (delayed_spool.hasPicture()) {
            auto const wall_now = std::chrono::steady_clock::now();
            NanosecondI64 const wall = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                           wall_now - std::exchange(spool.last_wall, wall_now))
                                           .count() *
                                       ns;
            // Nothing of a kill-cam or highlight runs over a delayed match: a request is used up.
            static_cast<void>(spool.killcam_cursor.take(killcam_requests));
            spool.gate.settle(false, spool.live_epoch_ns, sound_queue);
            // Before the server's own count is known (no counted k_match_state yet, or none since
            // the baseline is due for renewal) no change counts.
            std::int64_t const spool_baseline =
                renew_mode_changes_baseline
                    ? std::numeric_limits<std::int64_t>::max()
                    : mode_changes_baseline.value_or(std::numeric_limits<std::int64_t>::max());
            delayed_spool.publish(session_view.current(),
                                  spool.playback_cursor.take(playback_commands), spool_baseline,
                                  wall, nowNs(), session_view_buffer, sound_queue, scene_queue);
            std::uint32_t const shown = delayed_spool.view().local.mode_changes;
            if (shown != shown_mode_changes) watching_by_choice = false;
            shown_mode_changes = shown;
        } else {
            publishLiveOrSpooled(&spool, replay, playback_commands, killcam_requests,
                                 release_requested, &session_view, std::move(live_scene),
                                 session_view_buffer, sound_queue, scene_queue);
            shown_mode_changes = mode_changes;
        }
        publish_scope.reset();
        frame_scope.reset();

        bool const shedding = lead_shedder.sheds();
        if (shedding) {
            ++shed_run_loops;
        } else {
            constexpr std::int64_t k_loops_per_shed_tick =
                k_physics_tick_ns / k_lead_shed_stretch_ns;
            if (shed_run_loops >= k_loops_per_shed_tick) {
                auto const format_min = [](std::optional<std::int64_t> const v) {
                    return v ? std::to_string(*v) : std::string("-");
                };
                std::printf(
                    "[net] input lead shed by %.2f ticks over %.1f s (headroom %s, slack %s)\n",
                    static_cast<double>(shed_run_loops) / 100.0,
                    static_cast<double>(shed_run_loops) *
                        static_cast<double>(k_tick_ns + k_lead_shed_stretch_ns) / 1e9,
                    format_min(lead_shedder.minHeadroomTicks()).c_str(),
                    format_min(lead_shedder.minUplinkSlackTicks()).c_str());
            }
            shed_run_loops = 0;
        }
        next_tick += std::chrono::nanoseconds(k_tick_ns + (shedding ? k_lead_shed_stretch_ns : 0));
        lead_shedder.advanceLoop();
        std::this_thread::sleep_until(next_tick);
    }
    send_leaves();
}

}  // namespace unbound
