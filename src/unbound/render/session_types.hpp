/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/match_stats.hpp"

// The session/render seam's own small data leaves: what the session layer (//src/unbound/session)
// publishes about the roster, the match, chat and spawn markers, expressed with no dependency on
// `app` so `ui` may name these types too (`ui` -> `render:api`, never `app`), so
// `ui/session_derivations.hpp` can take them as plain parameters. SDL-free, like the rest of
// `render:api`.

namespace unbound {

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
    // The mode's own SCORE column (GameServer::scoreboardScore) -- computed
    // authoritatively (the local session, or the host/wire for a networked client), never
    // recomputed by a renderer.
    std::int64_t score = 0;
    std::uint8_t team_id = 0;  // 0 = MERC; survives death, unlike the body's own
    // The server's own scoreboard name for this row (GameServer::nameOf, ridden by ScoreEntryData
    // on a networked client); empty when the source has none (local play's own builders, or a
    // server that never named this row), in which case ui::scoreRowsFrom falls back to its
    // roster/bot-naming chain. Trailing so every existing positional initializer still compiles.
    std::string name;
    // GameServer::isPresent for this row (ridden by ScoreEntryData::present); true by default so
    // every existing positional initializer (which never sets it) still reads as present.
    bool present = true;
    /// \brief The server's role for this row (GameServer::agentRole, k_flex for none; ridden by
    ///   ScoreEntryData::role on a networked client). Read only in a mode with roles.
    PlayerRole role = PlayerRole::k_flex;
    /// \brief The other counts of the match-end table (ScoreEntryData::counts).
    MatchCounts counts;
};

/// \brief One chat line delivered to this client, published to the render thread's overlay.
/// \detail `received_at_ns` follows nowNs()'s steady_clock convention (session/session_feed.hpp)
/// and is
///   what the overlay fades the line out by. The session publishes the whole recent ring on
///   every change, so a latest-wins buffer carries it without a queue.
struct ChatLineTag {
    std::uint64_t from_agent = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
    std::int64_t received_at_ns = 0;
    /// \brief The line's ChatLine::spotted_agent: set exactly on a spot callout.
    std::optional<std::uint64_t> spotted_agent;
    /// \brief The call of a delivered voice line (publishChatLine's voice_call); unset on every
    ///   other line. Never on the wire.
    std::optional<VoiceCall> voice_call;
};

/// \brief One match announcement delivered to this client, published to the render thread's
///   banner overlay.
/// \detail `received_at_ns` follows nowNs()'s steady_clock convention (session/session_feed.hpp)
/// and is
///   what the banner fades out by, exactly like a ChatLineTag.
struct MatchEventTag {
    MatchEventData event;
    std::int64_t received_at_ns = 0;
};

/// \brief A received match summary and when it arrived (now-ns of the publishing thread).
struct MatchSummaryTag {
    MatchSummary summary;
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
    /// \brief `mode` was announced by the server for the map this view belongs to. False for a
    ///   default view and for a networked client from a map announcement until the next
    ///   k_match_state arrives; makeMatchView sets it true.
    bool mode_announced = false;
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
    // ModeRules::suit_cap_thirds as announced (MatchStateData::suit_cap_thirds); no cap before
    // the first announcement.
    std::array<std::uint8_t, 3> suit_cap_thirds{3, 3, 3};
    // teamPopulation per team id as announced (MatchStateData::team_population).
    std::array<std::uint8_t, k_max_teams + 1> team_population{};
    // The ladder, front first (GameServer::queue): the first `team_count`
    // entries are the current duelists, the rest are waiting spectators.
    std::vector<std::uint64_t> queue;
    // GameServer::zoneOwners() (see MatchStateData::zone_owners): empty before the first
    // announcement (read as "authored owners", correct for every non-slice-wars mode).
    std::vector<std::uint8_t> zone_owners;
    // as announced (MatchStateData::shootout_lines): per team id the shootout line players are
    // shown, front first; empty outside shootout and before the first announcement.
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> shootout_lines{};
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
///   is the shared minimum a same-team spawn pick must clear (rules/spawn_select.hpp) -- a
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
/// \detail The LOCAL player's own row is INCLUDED (main.cpp does not filter it out) -- the map
///   screen draws its own exclusion ring too. `team_id` is what a receiving screen compares against
///   its own picking team (rules/spawn_select.hpp's sameSide) to decide whether to draw that ring
///   at all.
struct SpawnMarkerTag {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    Vec3d origin;
    Vec3d direction{1.0, 0.0, 0.0};
    suit::SuitType suit = suit::SuitType::k_light;
};

/// \brief The local player's hit feedback for the render thread's hit-marker overlay, in two
///   stages. The confirmed stage (`available`, `hit_at_ns`, `blocked`): their own shot damaged
///   another agent, or (`blocked`) another agent's raised buckler absorbed it whole. The predicted
///   stage (`predicted_available`, `predicted_at_ns`): a joined client's own prediction saw its
///   shot damage another agent, before the server's word.
/// \detail Times follow nowNs()'s steady_clock convention (session/session_feed.hpp); each
///   `*available` flag distinguishes "never yet" from an honest 0 ns sample, same as NetworkPing.
///   Each stage keeps its own time, so both can show at once (render::hitMarkersShown). The
///   authoritative paths (local play, listen host) publish only the confirmed stage, per tick from
///   WorldStepEvents (publishHitConfirmation, session/session_sounds.hpp): there prediction and
///   confirmation are the same fact. A joined client publishes the predicted stage on each
///   predicted step with PredictedTick::local_hit and the confirmed stage, with `blocked` false,
///   on each k_hit_confirm.
struct HitConfirmation {
    bool available = false;
    std::int64_t hit_at_ns = 0;
    /// The confirmation was a blocked hit (`blockedHitFor`): the marker draws in
    /// `render::hitMarkerColor(true)`.
    bool blocked = false;
    /// \brief A predicted hit was published at least once.
    bool predicted_available = false;
    /// \brief When the latest predicted hit was published.
    std::int64_t predicted_at_ns = 0;
};

}  // namespace unbound
