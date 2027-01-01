/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_feed.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief Copies the recorded session constraint and sim rules among `convergent` onto `world`
///   (neither rides a world record).
void applyStreamRules(std::vector<std::vector<std::byte>> const& convergent, WorldState* world) {
    for (std::vector<std::byte> const& datagram : convergent) {
        try {
            MessageType const type = messageType(datagram);
            if (type == MessageType::k_session_info) {
                world->rules.constraint = decodeSessionInfo(datagram).constraint;
            } else if (type == MessageType::k_sim_rules) {
                world->rules.friendly_fire = decodeSimRules(datagram).friendly_fire;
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
            agent_positions.emplace(agent.spawn.agent_id, agent.live.body.position);
        }
        for (ProjectileState const& projectile : previous->projectiles) {
            projectile_positions.emplace(projectile.spawn.id, projectile.live.position);
        }
    }
    for (PlayerState& agent : world->agents) {
        auto const found = agent_positions.find(agent.spawn.agent_id);
        agent.live.body.prev_position =
            found == agent_positions.end() ? agent.live.body.position : found->second;
    }
    for (ProjectileState& projectile : world->projectiles) {
        auto const found = projectile_positions.find(projectile.spawn.id);
        projectile.live.prev_position =
            found == projectile_positions.end() ? projectile.live.position : found->second;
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

/// \brief Step 3 of nextSpoolState for a kill-cam: plays on, along the slow-motion curve and
///   ending on its own at its end unless interacted.
SpoolState advanceKillCam(SpoolState state, NanosecondI64 wall) {
    replay::PlaybackClock& clock = *state.clock;
    if (state.killcam->interacted) {
        if (!clock.paused()) clock.advance(wall);
        return state;
    }
    NanosecondI64 const death = state.killcam->end - (app::k_killcam_tail_ns * ns);
    NanosecondI64 const shot = state.killcam->shot_time;
    if (clock.paused() && clock.position() < clock.end()) clock.togglePause();
    clock.setSpeed(app::killCamSlowMotionPercent(clock.position(), shot, death));
    clock.advance(wall);
    if (clock.position() >= state.killcam->end) {
        SpoolState ended;
        ended.killcam_ended = true;
        return ended;
    }
    clock.setSpeed(app::killCamSlowMotionPercent(clock.position(), shot, death));
    return state;
}

}  // namespace

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string mapPathForStem(std::string const& stem) {
    return "maps/" + stem + std::string(k_map_file_suffix);
}

void publishChatLine(ChatLine const& line, std::int64_t now_ns, std::deque<ChatLineTag>* ring,
                     SessionViewBuilder* session_view, std::optional<VoiceCall> voice_call) {
    ring->push_back(ChatLineTag{line.from_agent, line.scope, line.text, now_ns, line.spotted_agent,
                                voice_call});
    while (ring->size() > k_max_chat_backlog) ring->pop_front();
    session_view->setChat(std::vector<ChatLineTag>(ring->begin(), ring->end()));
}

void pushMatchEvent(MatchEventData const& event, std::int64_t now_ns,
                    std::deque<MatchEventTag>* ring) {
    ring->push_back(MatchEventTag{event, now_ns});
    while (ring->size() > k_max_match_event_backlog) ring->pop_front();
}

void dropZoneEvents(std::deque<MatchEventTag>* ring) {
    std::erase_if(*ring,
                  [](MatchEventTag const& tag) { return tag.event.zone_index != k_flag_no_zone; });
}

MatchViewState makeMatchView(MatchStateData const& state, std::int64_t world_ns,
                             std::uint64_t local_agent_id, std::uint8_t local_team,
                             std::deque<MatchEventTag> const& events) {
    MatchViewState view;
    view.mode = state.mode;
    view.mode_announced = true;
    view.phase = state.phase;
    view.round_based = rulesFor(state.mode).life == LifeKind::k_round_based;
    view.phase_remaining_ns = state.phase_ends_ns > world_ns ? state.phase_ends_ns - world_ns : 0;
    view.team_scores = state.team_scores;
    view.round_index = state.round_index;
    view.team_count = state.team_count;
    view.overtime = state.overtime;
    view.suit_cap_thirds = state.suit_cap_thirds;
    view.team_population = state.team_population;
    view.queue = state.queue;
    view.zone_owners = state.zone_owners;
    view.shootout_lines = state.shootout_lines;
    view.events.assign(events.begin(), events.end());
    view.local_agent_id = local_agent_id;
    view.local_team = local_team;
    return view;
}

PlayerScore toPlayerScore(ScoreEntryData const& entry) {
    return PlayerScore{entry.agent_id,     entry.kills,          entry.deaths,   entry.damage_dealt,
                       entry.damage_taken, entry.top_speed_mm_s, entry.captures, entry.returns,
                       entry.score,        entry.team_id,        entry.name,     entry.present,
                       entry.role,         entry.counts};
}

SpawnMarkerTag toSpawnMarkerTag(SpawnMarkerEntryData const& entry) {
    return SpawnMarkerTag{
        entry.agent_id, entry.team_id,
        Vec3d{static_cast<double>(entry.marker.x_mm), static_cast<double>(entry.marker.y_mm), 0.0},
        Vec3d{entry.marker.dir_x_milli / 1000.0, entry.marker.dir_y_milli / 1000.0, 0.0},
        entry.marker.suit};
}

SessionInfo sessionInfoOf(SessionInfoData const& info) {
    return SessionInfo{!info.constraint.clamped(), info.respawn_delay_s,
                       info.spawn_reservation_distance_m, info.map_name, info.slice_view_allowed};
}

void applyViewMessage(std::vector<std::byte> const& datagram, std::int64_t stamp_ns,
                      StreamViewState* state, SessionViewBuilder* view) {
    try {
        switch (messageType(datagram)) {
            case MessageType::k_roster: {
                view->setRoster(decodeRoster(datagram));
                break;
            }
            case MessageType::k_spectators:
                view->setSpectators(decodeSpectators(datagram));
                break;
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
                view->setSession(sessionInfoOf(decodeSessionInfo(datagram)),
                                 view->current().team_count);
                break;
            }
            case MessageType::k_chat_line:
                publishChatLine(decodeChatLine(datagram), stamp_ns, &state->chat_ring, view);
                break;
            case MessageType::k_voice_line: {
                VoiceDelivery const delivery = decodeVoiceLine(datagram);
                if (voiceDeliveryShown(delivery)) {
                    publishChatLine(voiceChatLine(delivery), stamp_ns, &state->chat_ring, view,
                                    delivery.call);
                }
                break;
            }
            case MessageType::k_match_event:
                pushMatchEvent(decodeMatchEvent(datagram), stamp_ns, &state->match_event_ring);
                break;
            case MessageType::k_match_summary:
                view->setMatchSummary(decodeMatchSummary(datagram), stamp_ns);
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
                             SoundSceneQueue* scene_queue,
                             replay::RoundSightings const* sightings) {
    NanosecondI64 const position = clock.position();
    if (jumped) {
        m_rounds.reset();
        m_rounds_read_to.reset();
    }
    double const rate = static_cast<double>(clock.percent()) / 100.0;

    std::vector<std::vector<std::byte>> const convergent = reader.convergentAt(position);
    WorldState world = m_previous_world.value_or(WorldState{});
    WorldPresentation presentation;
    try {
        world = reader.worldAt(position);
        presentation = reader.presentationAt(position);
        applyStreamRules(convergent, &world);
        applyRoundGhosts(reader, clock, sightings, &world);
        chainPrevPositions(jumped ? std::nullopt : m_previous_world, &world);
        m_decode_failing = false;
    } catch (std::exception const& e) {
        if (!m_decode_failing) {
            std::printf("[replay] %s: cannot decode the world at %lld ns: %s\n", file_name.c_str(),
                        static_cast<long long>(position.numerical_value_in(ns)), e.what());
        }
        m_decode_failing = true;
    }
    std::vector<ReplayAgentInput> inputs;
    if (!m_decode_failing) {
        try {
            for (replay::RecordedAgentInput const& recorded :
                 reader.inputsAt(position, k_replay_input_edge_hold_ns * ns)) {
                inputs.push_back(ReplayAgentInput{recorded.agent_id, recorded.input});
            }
        } catch (std::exception const&) {
            inputs.clear();
        }
    }
    view->setReplayInputs(std::move(inputs));

    view->setWorld(world, k_unspawned_agent_id, {}, ui::BodilessKind::k_watching, k_spectator_team);
    view->setPresentation(std::move(presentation));
    StreamViewState stream;
    view->setChat({});
    view->clearMatchSummaries();
    view->setRoster({});
    view->setSpectators({});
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
    bool const forward = clock.percent() > 0;
    if (!m_epoch_ns || jumped || (m_forward && *m_forward != forward)) m_epoch_ns = now_ns;
    m_forward = forward;
    TapeState const tape{clock.paused() ? 0.0 : rate, *m_epoch_ns};
    bool const resets_rounds = jumped || clock.percent() < 0 ||
                               (m_last_observed_tick && world.tick < *m_last_observed_tick);
    SoundScene scene = collectSoundScene(world, tape, now_ns);
    if (!resets_rounds) {
        std::ranges::copy(beamHumLoops(*view->current().ended_rounds, world.tick),
                          std::back_inserter(scene.loops));
    }
    if (clock.paused()) scene.loops.clear();
    scene_queue->publish(std::move(scene));
    if (jumped) m_last_positions.clear();
    if (!jumped && m_previous_position && position != *m_previous_position) {
        NanosecondI64 const query_to = forward ? position : position - k_max_cue_duration_ns * ns;
        std::vector<replay::TimedMessage> const messages =
            reader.oneShotsBetween(*m_previous_position, query_to);
        std::shared_ptr<std::vector<PlayerScore> const> const stats = view->current().stats;
        std::vector<PlayerScore> const no_scores;
        std::vector<PlayerScore> const& scores = stats ? *stats : no_scores;
        for (SoundEvent const& event :
             playbackSoundEvents(messages, *m_previous_position, position, viewer, world.agents,
                                 scores, m_last_positions, tape, now_ns)) {
            sound_queue->push(event);
        }
        for (SoundEvent const& event :
             playbackVoiceSounds(messages, *m_previous_position, position, world.agents, scores,
                                 *view->current().roster, tape, now_ns)) {
            sound_queue->push(event);
        }
    }
    observeAgentPositions(world.agents, &m_last_positions);

    if (resets_rounds) {
        view->resetRounds();
        m_last_observed_tick.reset();
    } else {
        view->observeRounds(world);
        m_last_observed_tick = world.tick;
        std::vector<EndedRound> const due = m_rounds.takeDue(world.tick);
        if (!due.empty()) view->addEndedRounds(due);
    }

    view->setReplayPlayback(PlaybackView{
        true, file_name, clock.start().numerical_value_in(ns), clock.end().numerical_value_in(ns),
        position.numerical_value_in(ns), clock.percent(), clock.paused(), viewer, live, at_live});

    m_previous_position = position;
    m_previous_world = std::move(world);
}

void SpoolPublisher::applyRoundGhosts(replay::ReplayReader& reader,
                                      replay::PlaybackClock const& clock,
                                      replay::RoundSightings const* sightings, WorldState* world) {
    bool const tick_went_back = m_last_observed_tick && world->tick < *m_last_observed_tick;
    if (clock.percent() < 0 || tick_went_back) {
        m_rounds.reset();
        m_rounds_read_to.reset();
    }
    if (clock.percent() <= 0) return;
    m_rounds.noteWorld(*world);
    NanosecondI64 const position = clock.position();
    NanosecondI64 const read_to =
        std::min(position + k_replay_round_lookahead_ns * ns, clock.end());
    NanosecondI64 const read_from =
        m_rounds_read_to.value_or(position - k_replay_round_backscan_ns * ns);
    if (read_from < read_to) {
        for (replay::TimedMessage const& message : reader.oneShotsBetween(read_from, read_to)) {
            try {
                if (messageType(message.datagram) != MessageType::k_game_events) continue;
                m_rounds.addEvents(decodeGameEvents(message.datagram), world->agents);
            } catch (std::exception const&) {
            }
        }
        m_rounds_read_to = read_to;
    }
    m_rounds.applyGhosts(world, sightings);
}

void SpoolPublisher::reset() {
    m_previous_world.reset();
    m_previous_position.reset();
    m_last_observed_tick.reset();
    m_last_positions.clear();
    m_decode_failing = false;
    m_epoch_ns.reset();
    m_forward.reset();
    m_rounds.reset();
    m_rounds_read_to.reset();
}

SoundQueue* LiveSoundGate::sink() { return &m_held; }

void LiveSoundGate::settle(bool live, std::int64_t live_epoch_ns, SoundQueue* out) {
    std::vector<SoundEvent> const held = m_held.drain();
    if (!live) return;
    for (SoundEvent event : held) {
        event.tape_epoch_ns = live_epoch_ns;
        out->push(event);
    }
}

std::vector<std::vector<std::byte>> deducedBounceDatagrams(std::vector<BounceEvent> const& own,
                                                           std::vector<BounceEvent> const& remote,
                                                           std::uint32_t generation) {
    std::vector<NetGameEvent> events = bounceNetEvents(own);
    std::vector<NetGameEvent> const remote_events = bounceNetEvents(remote);
    events.insert(events.end(), remote_events.begin(), remote_events.end());
    std::vector<std::vector<std::byte>> out;
    for (std::size_t first = 0; first < events.size(); first += k_max_game_events_per_message) {
        std::size_t const last = std::min(first + k_max_game_events_per_message, events.size());
        out.push_back(encodeGameEvents(
            std::vector<NetGameEvent>(events.begin() + static_cast<std::ptrdiff_t>(first),
                                      events.begin() + static_cast<std::ptrdiff_t>(last)),
            generation));
    }
    return out;
}

SpoolState startKillCam(NanosecondI64 start, NanosecondI64 head, NanosecondI64 death_time,
                        NanosecondI64 lead, std::optional<NanosecondI64> shot_time) {
    NanosecondI64 const shot = shot_time.value_or(death_time);
    SpoolState state;
    state.clock = spooledAt(start, head, death_time - lead);
    state.clock->setSpeed(app::killCamSlowMotionPercent(state.clock->position(), shot, death_time));
    state.killcam = KillCamSpool{death_time + app::k_killcam_tail_ns * ns, false, shot};
    return state;
}

NanosecondI64 recordingTimeOfTick(NanosecondI64 start, NanosecondI64 end, TickPoint tick,
                                  std::function<TickPoint(NanosecondI64)> const& tick_at) {
    if (tick_at(start) >= tick) return start;
    NanosecondI64 const step = k_physics_tick_ns * ns;
    std::int64_t const last = (end - start).numerical_value_in(ns) / k_physics_tick_ns;
    std::int64_t below = 0;
    std::int64_t reached = last + 1;
    while (reached - below > 1) {
        std::int64_t const mid = below + ((reached - below) / 2);
        if (tick_at(start + (mid * step)) >= tick) {
            reached = mid;
        } else {
            below = mid;
        }
    }
    if (reached > last) return end;
    return start + (reached * step);
}

std::optional<SpoolState> startHighlight(replay::ReplayReader& reader, NanosecondI64 head,
                                         std::uint64_t agent, TickPoint tick) {
    if (!reader.hasWorld()) return std::nullopt;
    NanosecondI64 const start = reader.start();
    NanosecondI64 moment{};
    try {
        if (tick < reader.worldAt(start).tick || tick > reader.worldAt(head).tick) {
            return std::nullopt;
        }
        moment = recordingTimeOfTick(start, head, tick,
                                     [&](NanosecondI64 t) { return reader.worldAt(t).tick; });
    } catch (std::exception const&) {
        return std::nullopt;
    }
    auto const has_body_at = [&](NanosecondI64 t) {
        try {
            WorldState const world = reader.worldAt(t);
            return std::ranges::any_of(world.agents, [&](PlayerState const& body) {
                return body.spawn.agent_id == agent;
            });
        } catch (std::exception const&) {
            return false;
        }
    };
    if (!has_body_at(std::max(start, moment - app::k_highlight_lead_ns)) && !has_body_at(moment)) {
        return std::nullopt;
    }
    return startKillCam(start, head, moment, app::k_highlight_lead_ns, moment);
}

// ISSUE 26-10-11-05 Kill-cam fatal-shot search: slack residuals
NanosecondI64 fatalShotTime(std::vector<replay::TimedMessage> const& one_shots,
                            std::uint64_t killer, std::uint8_t kill_detail,
                            NanosecondI64 death_time) {
    if (kill_detail >= static_cast<std::uint8_t>(weapon::WeaponType::k_count) ||
        kill_detail == static_cast<std::uint8_t>(weapon::WeaponType::k_none) ||
        weapon::isMeleeWeapon(static_cast<weapon::WeaponType>(kill_detail))) {
        return death_time;
    }
    auto const weapon_type = static_cast<weapon::WeaponType>(kill_detail);
    std::vector<std::pair<NanosecondI64, std::vector<NetGameEvent>>> batches;
    for (replay::TimedMessage const& message : one_shots) {
        if (message.time > death_time + app::k_killcam_round_end_slack_ns) continue;
        try {
            if (messageType(message.datagram) != MessageType::k_game_events) continue;
            batches.emplace_back(message.time, decodeGameEvents(message.datagram));
        } catch (std::runtime_error const&) {
            continue;
        }
    }
    std::optional<std::pair<NanosecondI64, std::uint64_t>> round_end;
    for (auto const& [time, events] : batches) {
        for (NetGameEvent const& event : events) {
            bool const ends =
                event.kind == NetEventKind::k_explosion || event.kind == NetEventKind::k_despawn;
            if (!ends || event.owner != killer || event.weapon != weapon_type) continue;
            if (!round_end || time >= round_end->first)
                round_end.emplace(time, event.projectile_id);
        }
    }
    if (!round_end) return death_time;
    std::optional<NanosecondI64> fired;
    for (auto const& [time, events] : batches) {
        if (time > round_end->first || time > death_time) continue;
        for (NetGameEvent const& event : events) {
            if (event.kind != NetEventKind::k_fire || event.owner != killer ||
                event.projectile_id != round_end->second || event.weapon != weapon_type) {
                continue;
            }
            if (!fired || time >= *fired) fired = time;
        }
    }
    return fired.value_or(death_time);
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
