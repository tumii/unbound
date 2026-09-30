#include "src/unbound/app/replay_thread.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <map>
#include <optional>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/app/session_feed.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/game_mode.hpp"

namespace unbound {

namespace {

/// \brief `clock` after `command`.
void applyCommand(PlaybackCommand const& command, replay::PlaybackClock* clock) {
    switch (command.kind) {
        case PlaybackCommandKind::k_faster:
            clock->faster();
            break;
        case PlaybackCommandKind::k_slower:
            clock->slower();
            break;
        case PlaybackCommandKind::k_reset:
            clock->reset();
            break;
        case PlaybackCommandKind::k_toggle_pause:
            clock->togglePause();
            break;
        case PlaybackCommandKind::k_jump_by:
            clock->jumpBy(command.ns * ns);
            break;
        case PlaybackCommandKind::k_jump_to:
            clock->jumpTo(command.ns * ns);
            break;
    }
}

/// \brief Copies the recorded session constraint and sim rules among `convergent` onto `world`
///   (neither rides a world record).
void applyStreamRules(std::vector<std::vector<std::byte>> const& convergent, WorldState* world) {
    for (std::vector<std::byte> const& datagram : convergent) {
        try {
            MessageType const type = messageType(datagram);
            if (type == MessageType::k_session_info) {
                world->constraint = decodeSessionInfo(datagram).constraint;
            } else if (type == MessageType::k_sim_rules) {
                SimRulesData const rules = decodeSimRules(datagram);
                world->phase = rules.phase;
                world->friendly_fire = rules.friendly_fire;
            }
        } catch (std::exception const&) {
            continue;
        }
    }
}

/// \brief Sets every agent's and projectile's `prev_position` to its position in `previous`
///   (matched by id), or to its own position when `previous` is absent or lacks it.
void chainPrevPositions(std::optional<WorldState> const& previous, WorldState* world) {
    std::unordered_map<std::uint64_t, Vec3Point<ExactLength>> agent_positions;
    std::unordered_map<std::uint64_t, Vec3Point<ExactLength>> projectile_positions;
    if (previous) {
        for (PlayerState const& agent : previous->agents) {
            agent_positions.emplace(agent.agent_id, agent.body.position);
        }
        for (ProjectileState const& projectile : previous->projectiles) {
            projectile_positions.emplace(projectile.id, projectile.position);
        }
    }
    for (PlayerState& agent : world->agents) {
        auto const found = agent_positions.find(agent.agent_id);
        agent.body.prev_position =
            found == agent_positions.end() ? agent.body.position : found->second;
    }
    for (ProjectileState& projectile : world->projectiles) {
        auto const found = projectile_positions.find(projectile.id);
        projectile.prev_position =
            found == projectile_positions.end() ? projectile.position : found->second;
    }
}

/// \brief Pushes a sound for every k_fire and k_explosion event of the k_game_events datagrams
///   among `messages`.
void pushPlaybackSounds(std::vector<replay::TimedMessage> const& messages,
                        std::optional<std::uint64_t> viewer, double rate, std::int64_t now_ns,
                        SoundQueue* sound_queue) {
    for (replay::TimedMessage const& message : messages) {
        std::vector<NetGameEvent> events;
        try {
            if (messageType(message.datagram) != MessageType::k_game_events) continue;
            events = decodeGameEvents(message.datagram);
        } catch (std::exception const&) {
            continue;
        }
        for (NetGameEvent const& event : events) {
            if (event.kind != NetEventKind::k_fire && event.kind != NetEventKind::k_explosion) {
                continue;
            }
            SoundKind const kind =
                event.kind == NetEventKind::k_fire ? SoundKind::k_fire : SoundKind::k_explosion;
            SoundOrigin const origin =
                viewer && *viewer == event.owner ? SoundOrigin::k_local : SoundOrigin::k_remote;
            sound_queue->push(
                SoundEvent{kind, origin, event.weapon, toSoundVec3(event.position), now_ns, rate});
        }
    }
}

}  // namespace

void runReplayThread(std::stop_token stop_token, replay::ReplayReader reader, std::string file_name,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<PlaybackCommand> const* commands, SoundQueue* sound_queue,
                     LoopQueue* loop_queue) {
    replay::PlaybackClock clock(reader.start(), reader.end());
    SessionViewBuilder view;
    std::uint64_t last_request_id = 0;
    std::uint64_t seen_jumps = clock.jumps();
    NanosecondI64 previous_position = clock.position();
    std::optional<WorldState> previous_world;
    std::optional<TickPoint> last_observed_tick;
    std::map<std::uint64_t, Vec3d> loop_prev_velocity;
    bool decode_failing = false;
    auto last_wall = std::chrono::steady_clock::now();
    auto next_tick = last_wall;
    while (!stop_token.stop_requested()) {
        PlaybackCommand const command = commands->read();
        if (command.request_id != 0 && command.request_id != last_request_id) {
            last_request_id = command.request_id;
            applyCommand(command, &clock);
        }
        auto const wall_now = std::chrono::steady_clock::now();
        clock.advance(
            std::chrono::duration_cast<std::chrono::nanoseconds>(wall_now - last_wall).count() *
            ns);
        last_wall = wall_now;
        bool const jumped = clock.jumps() != seen_jumps;
        seen_jumps = clock.jumps();
        NanosecondI64 const position = clock.position();
        std::int64_t const now_ns = nowNs();
        double const rate = static_cast<double>(clock.percent()) / 100.0;

        std::vector<std::vector<std::byte>> const convergent = reader.convergentAt(position);
        WorldState world = previous_world.value_or(WorldState{});
        try {
            world = reader.worldAt(position);
            applyStreamRules(convergent, &world);
            chainPrevPositions(jumped ? std::nullopt : previous_world, &world);
            decode_failing = false;
        } catch (std::exception const& e) {
            if (!decode_failing) {
                std::printf("[replay] %s: cannot decode the world at %lld ns: %s\n",
                            file_name.c_str(),
                            static_cast<long long>(position.numerical_value_in(ns)), e.what());
            }
            decode_failing = true;
        }

        view.setWorld(world, k_unspawned_agent_id, Vec3i{0, 0, 0}, ui::BodilessKind::k_watching,
                      k_spectator_team);
        StreamViewState stream;
        view.setChat({});
        view.setRoster({});
        view.setStats({});
        view.setSpawnMarkers({});
        view.setSession(SessionInfo{}, 0);
        for (std::vector<std::byte> const& datagram : convergent) {
            applyViewMessage(datagram, now_ns, &stream, &view);
        }
        for (replay::TimedMessage const& message :
             reader.oneShotsBetween(position - k_one_shot_window_ns * ns, position)) {
            applyViewMessage(message.datagram,
                             now_ns - (position - message.time).numerical_value_in(ns), &stream,
                             &view);
        }
        view.setMatch(makeMatchView(stream.match_state.value_or(MatchStateData{}),
                                    toNanos(world.tick), k_unspawned_agent_id, k_spectator_team,
                                    stream.match_event_ring));

        std::optional<std::uint64_t> const viewer = reader.viewerAt(position);
        if (!jumped && position != previous_position) {
            pushPlaybackSounds(reader.oneShotsBetween(previous_position, position), viewer, rate,
                               now_ns, sound_queue);
        }
        std::vector<LoopSource> loops;
        if (!clock.paused()) {
            loops = collectLoops(world.agents, &loop_prev_velocity);
            for (LoopSource& loop : loops) loop.rate = rate;
        }
        loop_queue->publish(std::move(loops));

        bool const tick_went_back = last_observed_tick && world.tick < *last_observed_tick;
        if (jumped || clock.percent() < 0 || tick_went_back) {
            view.resetRounds();
            last_observed_tick.reset();
        } else {
            view.observeRounds(world);
            last_observed_tick = world.tick;
        }

        view.setReplayPlayback(PlaybackView{true, file_name, reader.start().numerical_value_in(ns),
                                            reader.end().numerical_value_in(ns),
                                            position.numerical_value_in(ns), clock.percent(),
                                            clock.paused(), viewer});
        view.publish(session_view_buffer);

        previous_position = position;
        previous_world = std::move(world);
        next_tick += std::chrono::nanoseconds(k_physics_tick_ns);
        next_tick = std::max(next_tick, std::chrono::steady_clock::now());
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace unbound
