#include "src/unbound/app/session_feed.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <unordered_map>
#include <utility>

#include "src/unbound/app/killcam.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "unbound/common/playback_speed.hpp"

namespace unbound {

namespace {

Vec3d velocityMmPerS(Vec3<ExactSpeed> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm / s)),
                 static_cast<double>(v.y.numerical_value_in(mm / s)),
                 static_cast<double>(v.z.numerical_value_in(mm / s))};
}

/// \brief The mm/s-equivalent work rate that maps to full pitch lift (audio tuning; smaller is
///   more sensitive).
constexpr double k_carve_work_reference_mm_s = 8'000.0;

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
            sound_queue->push(SoundEvent{.kind = kind,
                                         .origin = origin,
                                         .weapon = event.weapon,
                                         .source_position = toSoundVec3(event.position),
                                         .play_at_ns = now_ns,
                                         .playback_rate = rate});
        }
    }
}

/// \brief A spooled clock over [start, head] at `position` (clamped), 100 %, playing.
replay::PlaybackClock spooledAt(NanosecondI64 start, NanosecondI64 head, NanosecondI64 position) {
    replay::PlaybackClock clock(start, head);
    clock.jumpTo(position);
    return clock;
}

/// \brief `command` applied to the live state (the "From live" column of nextSpoolState).
SpoolState commandFromLive(PlaybackCommand const& command, NanosecondI64 start,
                           NanosecondI64 head) {
    switch (command.kind) {
        case PlaybackCommandKind::k_toggle_pause: {
            replay::PlaybackClock clock = spooledAt(start, head, head);
            clock.togglePause();
            return SpoolState{clock};
        }
        case PlaybackCommandKind::k_slower: {
            replay::PlaybackClock clock = spooledAt(start, head, head);
            clock.slower();
            return SpoolState{clock};
        }
        case PlaybackCommandKind::k_faster:
        case PlaybackCommandKind::k_reset:
            return SpoolState{};
        case PlaybackCommandKind::k_jump_by:
            if (command.ns >= 0) return SpoolState{};
            return SpoolState{spooledAt(start, head, head + command.ns * ns)};
        case PlaybackCommandKind::k_jump_to:
            if (command.ns * ns >= head) return SpoolState{};
            return SpoolState{spooledAt(start, head, command.ns * ns)};
        case PlaybackCommandKind::k_set_speed: {
            if (snappedPlaybackPercent(command.percent) >= 100) return SpoolState{};
            replay::PlaybackClock clock = spooledAt(start, head, head);
            clock.setSpeed(command.percent);
            return SpoolState{clock};
        }
    }
    return SpoolState{};
}

/// \brief `command` applied to the spooled `clock` at `head` (the "From spooled" column of
///   nextSpoolState).
SpoolState commandFromSpooled(PlaybackCommand const& command, replay::PlaybackClock clock,
                              NanosecondI64 head) {
    switch (command.kind) {
        case PlaybackCommandKind::k_toggle_pause:
            if (clock.paused() && clock.percent() > 0 && clock.position() == head) {
                return SpoolState{};
            }
            clock.togglePause();
            break;
        case PlaybackCommandKind::k_slower:
            clock.slower();
            break;
        case PlaybackCommandKind::k_faster:
            clock.faster();
            break;
        case PlaybackCommandKind::k_reset:
            clock.reset();
            break;
        case PlaybackCommandKind::k_jump_by:
            clock.jumpBy(command.ns * ns);
            if (clock.position() == head) return SpoolState{};
            break;
        case PlaybackCommandKind::k_jump_to:
            if (command.ns * ns >= head) return SpoolState{};
            clock.jumpTo(command.ns * ns);
            break;
        case PlaybackCommandKind::k_set_speed:
            clock.setSpeed(command.percent);
            break;
    }
    return SpoolState{clock};
}

/// \brief `command` applied to a kill-cam's `clock` at `head`: as from spooled, but where that
///   would go live the clock stays, paused at `head` (see nextSpoolState).
replay::PlaybackClock killCamCommand(PlaybackCommand const& command, replay::PlaybackClock clock,
                                     NanosecondI64 head) {
    SpoolState const spooled = commandFromSpooled(command, clock, head);
    if (spooled.clock) return *spooled.clock;
    if (command.kind == PlaybackCommandKind::k_jump_by) {
        clock.jumpBy(command.ns * ns);
    } else if (command.kind == PlaybackCommandKind::k_jump_to) {
        clock.jumpTo(head);
    }
    if (!clock.paused()) clock.togglePause();
    return clock;
}

/// \brief Step 3 of nextSpoolState for a kill-cam: plays on, and ends it on its own at its end
///   unless interacted.
SpoolState advanceKillCam(SpoolState state, NanosecondI64 wall) {
    replay::PlaybackClock& clock = *state.clock;
    if (state.killcam->interacted) {
        if (!clock.paused()) clock.advance(wall);
        return state;
    }
    if (clock.paused() && clock.position() < clock.end()) clock.togglePause();
    clock.advance(wall);
    if (clock.position() >= state.killcam->end) {
        SpoolState ended;
        ended.killcam_ended = true;
        return ended;
    }
    return state;
}

}  // namespace

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string mapPathForStem(std::string const& stem) { return "maps/" + stem + ".fpsmap"; }

void publishChatLine(ChatLine const& line, std::int64_t now_ns, std::deque<ChatLineTag>* ring,
                     SessionViewBuilder* session_view) {
    ring->push_back(ChatLineTag{line.from_agent, line.scope, line.text, now_ns});
    while (ring->size() > k_max_chat_backlog) ring->pop_front();
    session_view->setChat(std::vector<ChatLineTag>(ring->begin(), ring->end()));
}

void pushMatchEvent(MatchEventData const& event, std::int64_t now_ns,
                    std::deque<MatchEventTag>* ring) {
    ring->push_back(MatchEventTag{event, now_ns});
    while (ring->size() > k_max_match_event_backlog) ring->pop_front();
}

MatchViewState makeMatchView(MatchStateData const& state, std::int64_t world_ns,
                             std::uint64_t local_agent_id, std::uint8_t local_team,
                             std::deque<MatchEventTag> const& events) {
    MatchViewState view;
    view.mode = state.mode;
    view.phase = state.phase;
    view.round_based = rulesFor(state.mode).life == LifeKind::k_round_based;
    view.phase_remaining_ns = state.phase_ends_ns > world_ns ? state.phase_ends_ns - world_ns : 0;
    view.team_scores = state.team_scores;
    view.round_index = state.round_index;
    view.team_count = state.team_count;
    view.overtime = state.overtime;
    view.queue = state.queue;
    view.zone_owners = state.zone_owners;
    view.events.assign(events.begin(), events.end());
    view.local_agent_id = local_agent_id;
    view.local_team = local_team;
    return view;
}

SoundVec3 toSoundVec3(Vec3Point<ExactLength> const& p) {
    return SoundVec3{static_cast<double>(toMillimeters(p.x)),
                     static_cast<double>(toMillimeters(p.y)),
                     static_cast<double>(toMillimeters(p.z))};
}

double carveWork(Vec3d const& prev_vel, Vec3d const& curr_vel) {
    double const speed_prev = std::sqrt(dot(prev_vel, prev_vel));
    double const speed_curr = std::sqrt(dot(curr_vel, curr_vel));
    double const dissipation = std::max(0.0, speed_prev - speed_curr);
    double turn = 0.0;
    if (speed_prev > 1.0 && speed_curr > 1.0) {
        double const cos_ang =
            std::clamp(dot(prev_vel, curr_vel) / (speed_prev * speed_curr), -1.0, 1.0);
        turn = std::acos(cos_ang) * speed_curr;
    }
    return std::min(1.0, (dissipation + turn) / k_carve_work_reference_mm_s);
}

std::vector<LoopSource> collectLoops(std::vector<PlayerState> const& agents,
                                     std::map<std::uint64_t, Vec3d>* prev_velocity) {
    std::vector<LoopSource> loops;
    std::map<std::uint64_t, Vec3d> next_velocity;
    for (PlayerState const& a : agents) {
        SoundVec3 const pos = toSoundVec3(a.body.position);
        Vec3d const vel = velocityMmPerS(a.body.velocity);
        next_velocity[a.agent_id] = vel;
        if (a.body.jetting)
            loops.push_back(LoopSource{.source_id = a.agent_id,
                                       .kind = LoopKind::k_jet,
                                       .owner = a.agent_id,
                                       .position = pos});
        if (a.body.ski_locked) {
            auto const prev = prev_velocity->find(a.agent_id);
            double const work = prev == prev_velocity->end() ? 0.0 : carveWork(prev->second, vel);
            loops.push_back(LoopSource{.source_id = a.agent_id,
                                       .kind = LoopKind::k_attach,
                                       .owner = a.agent_id,
                                       .position = pos,
                                       .carve_work = work});
        }
    }
    *prev_velocity = std::move(next_velocity);
    return loops;
}

PlayerTag toPlayerTag(RosterEntryData const& entry) {
    return PlayerTag{entry.agent_id,      entry.info.name,    entry.info.color_r,
                     entry.info.color_g,  entry.info.color_b, entry.info.effect_r,
                     entry.info.effect_g, entry.info.effect_b};
}

PlayerScore toPlayerScore(ScoreEntryData const& entry) {
    return PlayerScore{entry.agent_id,     entry.kills,          entry.deaths,   entry.damage_dealt,
                       entry.damage_taken, entry.top_speed_mm_s, entry.captures, entry.returns,
                       entry.score,        entry.team_id,        entry.name,     entry.present};
}

SpawnMarkerTag toSpawnMarkerTag(SpawnMarkerEntryData const& entry) {
    return SpawnMarkerTag{
        entry.agent_id, entry.team_id,
        Vec3d{static_cast<double>(entry.marker.x_mm), static_cast<double>(entry.marker.y_mm), 0.0},
        Vec3d{entry.marker.dir_x_milli / 1000.0, entry.marker.dir_y_milli / 1000.0, 0.0},
        entry.marker.suit};
}

void applyViewMessage(std::vector<std::byte> const& datagram, std::int64_t stamp_ns,
                      StreamViewState* state, SessionViewBuilder* view) {
    try {
        switch (messageType(datagram)) {
            case MessageType::k_roster: {
                std::vector<PlayerTag> tags;
                for (RosterEntryData const& entry : decodeRoster(datagram)) {
                    tags.push_back(toPlayerTag(entry));
                }
                view->setRoster(std::move(tags));
                break;
            }
            case MessageType::k_spawn_markers: {
                std::vector<SpawnMarkerTag> markers;
                for (SpawnMarkerEntryData const& entry : decodeSpawnMarkers(datagram)) {
                    markers.push_back(toSpawnMarkerTag(entry));
                }
                view->setSpawnMarkers(std::move(markers));
                break;
            }
            case MessageType::k_stats: {
                std::vector<PlayerScore> scores;
                for (ScoreEntryData const& entry : decodeStats(datagram)) {
                    scores.push_back(toPlayerScore(entry));
                }
                view->setStats(std::move(scores));
                break;
            }
            case MessageType::k_match_state: {
                MatchStateData match_state = decodeMatchState(datagram);
                std::uint8_t const team_count = match_state.team_count;
                state->match_state = std::move(match_state);
                view->setSession(view->current().session, team_count);
                break;
            }
            case MessageType::k_session_info: {
                SessionInfoData const info = decodeSessionInfo(datagram);
                view->setSession(SessionInfo{!info.constraint.clamped(), info.respawn_delay_s,
                                             info.spawn_reservation_distance_m, info.map_name,
                                             info.slice_view_allowed},
                                 view->current().team_count);
                break;
            }
            case MessageType::k_chat_line:
                publishChatLine(decodeChatLine(datagram), stamp_ns, &state->chat_ring, view);
                break;
            case MessageType::k_match_event:
                pushMatchEvent(decodeMatchEvent(datagram), stamp_ns, &state->match_event_ring);
                break;
            default:
                break;
        }
    } catch (std::exception const&) {
    }
}

void SpoolPublisher::publish(replay::ReplayReader& reader, replay::PlaybackClock const& clock,
                             bool jumped, bool live, bool at_live, std::string const& file_name,
                             std::int64_t now_ns, SessionViewBuilder* view, SoundQueue* sound_queue,
                             SoundSceneQueue* scene_queue) {
    NanosecondI64 const position = clock.position();
    double const rate = static_cast<double>(clock.percent()) / 100.0;

    std::vector<std::vector<std::byte>> const convergent = reader.convergentAt(position);
    WorldState world = m_previous_world.value_or(WorldState{});
    try {
        world = reader.worldAt(position);
        applyStreamRules(convergent, &world);
        chainPrevPositions(jumped ? std::nullopt : m_previous_world, &world);
        m_decode_failing = false;
    } catch (std::exception const& e) {
        if (!m_decode_failing) {
            std::printf("[replay] %s: cannot decode the world at %lld ns: %s\n", file_name.c_str(),
                        static_cast<long long>(position.numerical_value_in(ns)), e.what());
        }
        m_decode_failing = true;
    }

    view->setWorld(world, k_unspawned_agent_id, Vec3i{0, 0, 0}, ui::BodilessKind::k_watching,
                   k_spectator_team);
    StreamViewState stream;
    view->setChat({});
    view->setRoster({});
    view->setStats({});
    view->setSpawnMarkers({});
    view->setSession(SessionInfo{}, 0);
    for (std::vector<std::byte> const& datagram : convergent) {
        applyViewMessage(datagram, now_ns, &stream, view);
    }
    for (replay::TimedMessage const& message :
         reader.oneShotsBetween(position - k_one_shot_window_ns * ns, position)) {
        applyViewMessage(message.datagram,
                         now_ns - (position - message.time).numerical_value_in(ns), &stream, view);
    }
    view->setMatch(makeMatchView(stream.match_state.value_or(MatchStateData{}), toNanos(world.tick),
                                 k_unspawned_agent_id, k_spectator_team, stream.match_event_ring));

    std::optional<std::uint64_t> const viewer = reader.viewerAt(position);
    if (!jumped && m_previous_position && position != *m_previous_position) {
        pushPlaybackSounds(reader.oneShotsBetween(*m_previous_position, position), viewer, rate,
                           now_ns, sound_queue);
    }
    std::vector<LoopSource> loops;
    if (!clock.paused()) loops = collectLoops(world.agents, &m_loop_prev_velocity);
    scene_queue->publish(SoundScene{TapeState{rate, 0}, now_ns, std::move(loops)});

    bool const tick_went_back = m_last_observed_tick && world.tick < *m_last_observed_tick;
    if (jumped || clock.percent() < 0 || tick_went_back) {
        view->resetRounds();
        m_last_observed_tick.reset();
    } else {
        view->observeRounds(world);
        m_last_observed_tick = world.tick;
    }

    view->setReplayPlayback(PlaybackView{
        true, file_name, clock.start().numerical_value_in(ns), clock.end().numerical_value_in(ns),
        position.numerical_value_in(ns), clock.percent(), clock.paused(), viewer, live, at_live});

    m_previous_position = position;
    m_previous_world = std::move(world);
}

void SpoolPublisher::reset() {
    m_previous_world.reset();
    m_previous_position.reset();
    m_last_observed_tick.reset();
    m_loop_prev_velocity.clear();
    m_decode_failing = false;
}

SpoolState startKillCam(NanosecondI64 start, NanosecondI64 head, NanosecondI64 death_time) {
    SpoolState state;
    state.clock = spooledAt(start, head, death_time - app::k_killcam_lead_ns * ns);
    state.killcam = KillCamSpool{death_time + app::k_killcam_tail_ns * ns, false};
    return state;
}

SpoolState interactKillCam(SpoolState state) {
    if (state.killcam) state.killcam->interacted = true;
    return state;
}

SpoolState leaveKillCam(SpoolState state) {
    if (!state.killcam) return state;
    return SpoolState{};
}

SpoolState nextSpoolState(SpoolState state, std::optional<PlaybackCommand> const& command,
                          bool watching, NanosecondI64 start, NanosecondI64 head,
                          NanosecondI64 wall) {
    state.killcam_ended = false;
    if (!watching && !state.killcam) return SpoolState{};
    if (state.clock) {
        if (head < state.clock->end()) {
            SpoolState restarted;
            restarted.killcam_ended = state.killcam.has_value();
            return restarted;
        }
        state.clock->setEnd(head);
        if (state.killcam) {
            state = advanceKillCam(std::move(state), wall);
            if (!state.clock) return state;
        } else if (!state.clock->paused()) {
            state.clock->advance(wall);
            if (state.clock->percent() > 0 && state.clock->position() == head) state.clock.reset();
        }
    }
    if (!command) return state;
    if (!state.clock) return commandFromLive(*command, start, head);
    if (state.killcam) {
        state.clock = killCamCommand(*command, *state.clock, head);
        state.killcam->interacted = true;
        return state;
    }
    return commandFromSpooled(*command, *state.clock, head);
}

}  // namespace unbound
