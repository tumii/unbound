#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/app/session_view.hpp"
#include "src/unbound/audio/sound.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/world/chat.hpp"

// The view helpers every session thread main shares (PLAN-replay-playback: moved out of
// session.cpp unchanged so the replay thread builds its SessionView the same way), plus
// applyViewMessage for the view-only messages a recorded stream carries.
namespace unbound {

/// \brief How many match announcements the match-event ring keeps (only bounds memory; banners
///   age out far inside it, and the event log shows at most k_event_log_max_visible of them).
inline constexpr std::size_t k_max_match_event_backlog = 32;

/// \brief Now on the process-monotonic steady_clock, in ns: the wall clock sound events and chat
///   lines are stamped with (the sound thread schedules against the same clock).
[[nodiscard]] std::int64_t nowNs();

/// \brief The catalogue path for a resolved map stem (map_catalog.hpp's vocabulary), e.g. "cave"
///   -> "maps/cave.fpsmap" -- the same shape GameConfig::map_path/ServeSettings::map_name carry.
[[nodiscard]] std::string mapPathForStem(std::string const& stem);

/// \brief Appends `line` stamped `now_ns` to `ring` (dropping the oldest beyond
///   k_max_chat_backlog) and republishes the whole ring through `session_view->setChat`.
/// \pre `ring` and `session_view` are non-null.
void publishChatLine(ChatLine const& line, std::int64_t now_ns, std::deque<ChatLineTag>* ring,
                     SessionViewBuilder* session_view);

/// \brief Appends `event` stamped `now_ns` to `ring`, dropping the oldest beyond
///   k_max_match_event_backlog.
/// \pre `ring` is non-null.
void pushMatchEvent(MatchEventData const& event, std::int64_t now_ns,
                    std::deque<MatchEventTag>* ring);

/// \brief The render-side match view of the broadcast `state`: its fields copied, `round_based`
///   from the mode's rules, `events` = `events`, the local agent and team as given, and the phase
///   deadline re-expressed as `phase_remaining_ns` = phase_ends_ns - world_ns (0 once passed).
[[nodiscard]] MatchViewState makeMatchView(MatchStateData const& state, std::int64_t world_ns,
                                           std::uint64_t local_agent_id, std::uint8_t local_team,
                                           std::deque<MatchEventTag> const& events);

/// \brief A typed authoritative point as the audio layer's raw-mm point.
[[nodiscard]] SoundVec3 toSoundVec3(Vec3Point<ExactLength> const& p);

/// \brief The normalized [0,1] "carve work" rate from two consecutive velocities (mm/s): the
///   speed lost plus the direction change scaled by the current speed, over a reference rate,
///   capped at 1. Lifts the attach hum's pitch.
[[nodiscard]] double carveWork(Vec3d const& prev_vel, Vec3d const& curr_vel);

/// \brief This frame's continuous-loop set: one k_jet loop per jetting agent and one k_attach
///   loop per agent whose face grip bears load (ui::isFaceGripLoaded), each at the agent's
///   position with rate 1.0; an attach loop carries carveWork against the agent's velocity in
///   `prev_velocity` (0 when absent). `prev_velocity` is replaced by this frame's velocities.
/// \pre `prev_velocity` is non-null.
[[nodiscard]] std::vector<LoopSource> collectLoops(std::vector<PlayerState> const& agents,
                                                   std::map<std::uint64_t, Vec3d>* prev_velocity);

/// \brief A wire roster row as the render-side tag (name and colours).
[[nodiscard]] PlayerTag toPlayerTag(RosterEntryData const& entry);

/// \brief A wire stats row as the render-side scoreboard row.
[[nodiscard]] PlayerScore toPlayerScore(ScoreEntryData const& entry);

/// \brief A wire spawn marker (int mm, direction in milli-units) as the render-side tag (double
///   mm, unit direction).
[[nodiscard]] SpawnMarkerTag toSpawnMarkerTag(SpawnMarkerEntryData const& entry);

/// \brief The view state a message stream builds up besides the builder itself.
struct StreamViewState {
    std::deque<ChatLineTag> chat_ring;
    std::deque<MatchEventTag> match_event_ring;
    std::optional<MatchStateData> match_state;
};

/// \brief Applies one view-only datagram to `view` and `state`.
/// \detail k_roster -> setRoster (toPlayerTag per row); k_spawn_markers -> setSpawnMarkers
///   (toSpawnMarkerTag per row); k_stats -> setStats (toPlayerScore per row); k_match_state ->
///   `state->match_state` and setSession(current session, its team_count) (the match view itself
///   is the caller's: makeMatchView needs the world clock); k_session_info -> setSession(its
///   SessionInfo: unclamped = !constraint.clamped(), respawn delay, spawn reservation distance,
///   map name, slice view allowed; current team_count); k_chat_line -> publishChatLine at
///   `stamp_ns` into `state->chat_ring`; k_match_event -> pushMatchEvent at `stamp_ns` into
///   `state->match_event_ring` (the builder is unchanged). Any other type, and a datagram
///   `messageType` or its decoder rejects, changes nothing and does not throw.
/// \pre `state` and `view` are non-null.
void applyViewMessage(std::vector<std::byte> const& datagram, std::int64_t stamp_ns,
                      StreamViewState* state, SessionViewBuilder* view);

}  // namespace unbound
