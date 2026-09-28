#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/match_event.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/match_phase.hpp"

// The session/render seam's own small data leaves: what the session layer (app/session.hpp)
// publishes about the roster, the match, chat and spawn markers, expressed with no dependency on
// `app` so `ui` may name these types too (docs/MAP.md: `ui` -> `render:api`, never `app`). Split
// out of app/session.hpp by PLAN-session-view so `ui/session_derivations.hpp` can take them as
// plain parameters. SDL-free, like the rest of `render:api`.

namespace unbound {

/// \brief One known player's display identity, published to the render thread (the roster
///   buffer).
/// \detail Agents WITHOUT an entry are bots; the render derives "bot_<suit>" for them
///   locally on every machine.
struct PlayerTag {
    std::uint64_t agent_id = 0;
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
};

/// \brief One agent's scoreboard row, published to the render thread.
/// \detail Server-authoritative (from GameServer stats); the render joins it with the
///   roster by agent_id for names/colors. Bots have rows too (named bot_<suit>).
struct PlayerScore {
    std::uint64_t agent_id = 0;
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    // The mode's own SCORE column (world/score_rules.hpp's scoreFor) -- computed
    // authoritatively (the local session, or the host/wire for a networked client), never
    // recomputed by a renderer.
    std::int64_t score = 0;
    std::uint8_t team_id = 0;  // 0 = no team; survives death, unlike the body's own
    // The server's own scoreboard name for this row (GameServer::nameOf, ridden by ScoreEntryData
    // on a networked client); empty when the source has none (local play's own builders, or a
    // server that never named this row), in which case ui::scoreRowsFrom falls back to its old
    // roster/bot-naming chain. Trailing so every existing positional initializer still compiles.
    std::string name;
    // GameServer::isPresent for this row (ridden by ScoreEntryData::present); true by default so
    // every existing positional initializer (which never sets it) still reads as present.
    bool present = true;
};

/// \brief One chat line delivered to this client, published to the render thread's overlay.
/// \detail `received_at_ns` follows nowNs()'s steady_clock convention (session.cpp) and is
///   what the overlay fades the line out by. The session publishes the whole recent ring on
///   every change, so a latest-wins buffer carries it without a queue.
struct ChatLineTag {
    std::uint64_t from_agent = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
    std::int64_t received_at_ns = 0;
};

/// \brief One match announcement delivered to this client, published to the render thread's
///   banner overlay.
/// \detail `received_at_ns` follows nowNs()'s steady_clock convention (session.cpp) and is
///   what the banner fades out by, exactly like a ChatLineTag.
struct MatchEventTag {
    MatchEventData event;
    std::int64_t received_at_ns = 0;
};

/// \brief The authoritative match state as the render thread sees it: the server's
///   k_match_state broadcast (scores, phase clock, ladder) plus the recent announcements.
/// \detail Nothing here is recomputed client-side -- the session thread only re-expresses
///   the phase deadline as a remaining duration against its own world clock, and names who
///   the local player is so the render can read the ladder and the banners from its point
///   of view.
struct MatchViewState {
    ModeKind mode = ModeKind::k_roam;
    MatchPhase phase = MatchPhase::k_live;
    bool round_based = false;
    // Remaining time in the current phase; 0 when no clock is running (roam,
    // or a phase with neither a score nor a time limit).
    std::int64_t phase_remaining_ns = 0;
    std::array<std::int64_t, k_max_teams + 1> team_scores{};  // see MatchStateData::team_scores
    std::uint32_t round_index = 0;
    std::uint8_t team_count = 0;
    // GameServer::overtime() as announced (MatchStateData::overtime).
    OvertimeKind overtime = OvertimeKind::k_none;
    // The ladder, front first (GameServer::queue): the first `team_count`
    // entries are the current duelists, the rest are waiting spectators.
    std::vector<std::uint64_t> queue;
    // GameServer::zoneOwners() (see MatchStateData::zone_owners): empty before the first
    // announcement (read as "authored owners", correct for every non-slice-wars mode).
    std::vector<std::uint8_t> zone_owners;
    std::vector<MatchEventTag> events;  // recent announcements, oldest first
    std::uint64_t local_agent_id = 0;
    std::uint8_t local_team = 0;
};

/// \brief What a networked client learns about session-fixed rules it does not own,
///   published from the session thread to the app.
/// \detail `unclamped` gates the view toggles (an unclamped session lets the client's view
///   drive a free heading, third/first; clamped locks the heading regardless of view) and
///   `respawn_delay_s` is the shared countdown every client's respawn scheduling must use,
///   replacing GameConfig::respawn_delay_s for a joined client. `spawn_reservation_distance_m`
///   is the shared minimum a same-team spawn pick must clear (server/spawn_select.hpp) -- a
///   joiner's picker refuses with THIS value, never its own local config. The server announces
///   all three together (k_session_info, net/messages.hpp SessionInfoData); local play and a
///   listen-host never read this (the app owns its own config values there).
struct SessionInfo {
    bool unclamped = false;
    double respawn_delay_s = 1.0;
    double spawn_reservation_distance_m = 5.0;
    std::string map_name;
    /// The announced SessionInfoData::slice_view_allowed; true for local play, the tutorial
    /// and any session whose server did not forbid the 2D slice view.
    bool slice_view_allowed = true;
};

/// \brief One other player's reserved spawn, published to the render thread (the spawn-
///   markers buffer) so the map-select overlay can draw everyone's markers and, for a
///   same-side one, its exclusion ring.
/// \detail Unlike the old marker channel, the LOCAL player's own row is INCLUDED (main.cpp no
///   longer filters it out) -- the map screen draws its own exclusion ring too. `team_id` is
///   what a receiving screen compares against its own picking team (server/spawn_select.hpp's
///   sameSide) to decide whether to draw that ring at all.
struct SpawnMarkerTag {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    Vec3d origin;
    Vec3d direction{1.0, 0.0, 0.0};
    suit::SuitType suit = suit::SuitType::k_light;
};

/// \brief The local player's last CONFIRMED hit -- their own shot damaged another agent,
///   per a tick's WorldStepEvents.damage -- published by the authoritative session paths
///   (local play, listen host) for the render thread's hit-marker overlay.
/// \detail `hit_at_ns` follows nowNs()'s steady_clock convention (session.cpp); `available`
///   distinguishes "never yet" from an honest 0ns sample, same as NetworkPing. A networked
///   CLIENT has no per-hit damage events (not sent over the wire) so this buffer never
///   publishes there.
struct HitConfirmation {
    bool available = false;
    std::int64_t hit_at_ns = 0;
};

}  // namespace unbound
