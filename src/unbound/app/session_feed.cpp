#include "src/unbound/app/session_feed.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <utility>

#include "src/unbound/ui/attach_support.hpp"
#include "src/unbound/world/game_mode.hpp"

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
        if (a.body.jetting) loops.push_back(LoopSource{a.agent_id, LoopKind::k_jet, pos, 0.0});
        if (ui::isFaceGripLoaded(a)) {
            auto const prev = prev_velocity->find(a.agent_id);
            double const work = prev == prev_velocity->end() ? 0.0 : carveWork(prev->second, vel);
            loops.push_back(LoopSource{a.agent_id, LoopKind::k_attach, pos, work});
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

}  // namespace unbound
