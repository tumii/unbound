/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "unbound/common/suit/suit_type.hpp"

namespace unbound {

// DATA, not algorithm: the mode taxonomy and its option struct, with no
// dependency on GameServer's phase clock / score table / spectator queue
// that operate over it. So physics, server, net, config and the HUD can all
// name a ModeKind or ModeRules without cycling through the server logic.

/// \brief The playable modes.
/// \detail k_roam, k_duel, k_shootout, k_ffa, k_tdm, k_ctf and k_slice_wars have server logic
/// behind them; k_control and k_roughball are declared here so the data model and wire protocol
/// are ready for them.
/// \todo ISSUE 26-08-04-10 Unimplemented game modes and open CTF/flag features
enum class ModeKind : std::uint8_t {
    k_roam,
    k_duel,
    k_shootout,
    k_ffa,
    k_tdm,
    k_ctf,
    k_control,
    k_roughball,
    k_slice_wars,
};

/// \brief Every ModeKind in enum order.
inline constexpr std::array<ModeKind, 9> k_all_mode_kinds{
    ModeKind::k_roam,    ModeKind::k_duel,      ModeKind::k_shootout,
    ModeKind::k_ffa,     ModeKind::k_tdm,       ModeKind::k_ctf,
    ModeKind::k_control, ModeKind::k_roughball, ModeKind::k_slice_wars,
};

/// \brief The config token of `kind`: "roam", "duel", "shootout", "ffa", "tdm", "ctf",
///   "control", "roughball", "slice_wars" (the `game_mode` config choices).
[[nodiscard]] constexpr std::string_view modeName(ModeKind kind) {
    switch (kind) {
        case ModeKind::k_roam:
            return "roam";
        case ModeKind::k_duel:
            return "duel";
        case ModeKind::k_shootout:
            return "shootout";
        case ModeKind::k_ffa:
            return "ffa";
        case ModeKind::k_tdm:
            return "tdm";
        case ModeKind::k_ctf:
            return "ctf";
        case ModeKind::k_control:
            return "control";
        case ModeKind::k_roughball:
            return "roughball";
        case ModeKind::k_slice_wars:
            return "slice_wars";
    }
    return "";
}

/// \brief The ModeKind whose modeName equals `name` exactly (case-sensitive), else nullopt.
///   "arena" names no mode.
[[nodiscard]] constexpr std::optional<ModeKind> modeKindFromName(std::string_view name) {
    for (ModeKind const kind : k_all_mode_kinds) {
        if (modeName(kind) == name) return kind;
    }
    return std::nullopt;
}

/// \brief How a score_limit is reached.
/// \detail k_lives: `team_scores` hold each team's lives left; score_limit is the lives a team
///   starts a live phase with; deaths in live lower them (rules/match.hpp).
enum class ScoringKind : std::uint8_t {
    k_none,
    k_kills,
    k_rounds,
    k_captures,
    k_lives,
};

/// \brief Whether a death ends a round for that agent (k_round_based,
/// Counter-Strike style: out until the next round) or respawns them inside
/// the round (k_continuous, the tdm/ctf shape).
/// \detail Orthogonal to team count and scoring -- any team count can pair
/// with either.
enum class LifeKind : std::uint8_t {
    k_continuous,
    k_round_based,
};

/// \brief Upper bound on ModeRules::team_count -- valid team ids are [1,
/// k_max_teams], and this sizes the server's per-team score table.
/// \detail Carries headroom past the 2 any preset declares today; a test
/// pins every preset within it.
inline constexpr std::uint8_t k_max_teams = 4;

/// \brief A LIVE zone-owner value (never authored) that closes a zone: every spawn zone linked to
///   it (effectiveSpawnZoneTeam) serves nobody.
inline constexpr std::uint8_t k_zone_closed = 255;

/// \brief Reserved team id for spectators -- outside [0, k_max_teams], never
/// a real team_id.
/// \detail Team 0 is MERC (`k_merc_team`), the free-for-all side; a spectator has no body in
///   the world at all, so it gets its own sentinel rather than a team.
inline constexpr std::uint8_t k_spectator_team = 255;

/// \brief MERC, team 0: the team of every agent while `ModeRules::team_count == 0` (roam, ffa)
///   and the owner of every team-0 object (an unbound spawn zone, a mine).
/// \detail Not a numbered team (`isNumberedTeam` is false): never counted in `team_count`, never
///   assignable while `team_count > 0`, and two agents on it are always enemies to each other.
/// \todo ISSUE 26-10-28-05 Comments outside the colour code still call team 0 "no team"
inline constexpr std::uint8_t k_merc_team = 0;

/// \brief Which overtime a continuous match's live phase is in: none, sudden death (a tied score
///   after the clock ran out; the first score that breaks the tie ends the match), or a
///   deciding-flag extension (a carried flag whose capture would tie or win; no clock).
enum class OvertimeKind : std::uint8_t { k_none, k_sudden_death, k_flag_held };

/// \brief Number of OvertimeKind values (the wire decoder rejects bytes at or past it).
inline constexpr std::size_t k_overtime_kind_count = 3;

/// \brief Every option a mode can set, in one flat struct.
/// \detail A mode is a named preset of it (rulesFor), overridable per-field
/// from server config -- that is what makes "modes have options" true
/// without a per-mode class hierarchy.
struct ModeRules {
    ModeKind kind = ModeKind::k_roam;
    std::uint8_t team_count = 0;
    ScoringKind scoring = ScoringKind::k_none;
    LifeKind life = LifeKind::k_continuous;
    std::uint32_t score_limit = 0;
    /// Seconds of the live clock: a continuous match's length, a ladder round's length (0 = none);
    /// k_shootout: the bout clock (rules/match.hpp).
    std::uint32_t time_limit_s = 0;
    std::uint32_t warmup_s = 0;
    std::uint32_t intermission_s = 0;
    bool friendly_fire = false;
    /// How long an unheld flag (flying or dropped) waits before it returns home on its own,
    /// seconds -- `SessionRules::flag_return_ns` via `GameServer::setModeRules`. No
    /// preset overrides this; every mode shares the one default (`config::flag_return_s`, a
    /// server config key, 0 keeps it; 60s).
    std::uint32_t flag_return_s = 60;
    /// Overtime after the live clock: -1 sudden death without a clock, 0 no overtime of any kind
    /// (neither sudden death nor the deciding-flag extension), N > 0 minutes of sudden death.
    /// Presets: 5 for k_ctf, -1 for k_tdm, 0 for every other mode.
    std::int32_t overtime_min = 0;
    /// Round-based modes: matches (duel sets) per map; 0 = no limit. Preset: 5 for k_duel, 0 for
    /// every other mode.
    std::uint32_t match_limit = 0;
    /// Round-based modes: seconds the map runs before mapVerdict decides it; 0 = no map clock.
    /// Preset: 1200 for k_duel, 0 for every other mode.
    std::uint32_t map_time_limit_s = 0;
    /// Per suit (index = SuitType value), the share of a team, in thirds (0..3), that may field
    /// it (suit_cap.hpp suitCap); 3 = no cap. Presets: k_duel {0, 3, 0} (medium only), k_tdm
    /// {3, 2, 1}, every other mode {3, 3, 3}.
    std::array<std::uint8_t, static_cast<std::size_t>(suit::SuitType::k_count)> suit_cap_thirds{
        3, 3, 3};
    /// What one kill by an agent that carries a flag is worth: points banked under
    /// ScoringKind::k_kills, lives taken from the victim's team under k_lives
    /// (rules/match.hpp stepMatch). 1 in every preset.
    std::uint32_t flag_kill_holder = 1;
    /// What one kill by an agent that carries no flag is worth, read like flag_kill_holder; 0
    /// means only a flag carrier scores. 1 in every preset.
    std::uint32_t flag_kill_others = 1;
    /// Teamless k_kills only: points banked to a flag's carrier per full second carried
    /// (rules/match.hpp stepMatch); 0 = none. Ignored in every other mode. 0 in every preset.
    std::uint32_t flag_hold_score = 0;
    [[nodiscard]] bool operator==(ModeRules const&) const = default;
};

/// \brief Named preset per mode.
/// \detail roam is today's free play unchanged: 0 teams, no scoring, no
/// round, no clock. duel is 1v1: two duelist teams, round-based, first to
/// score_limit rounds per set, match_limit sets or map_time_limit_s per map -- its spectator queue
/// sits on k_spectator_team, which is never counted in team_count. k_slice_wars is duel's ladder
/// with a moving front (rules/slice_wars.hpp) and score_limit 0. tdm counts team lives (k_lives,
/// score_limit lives per team, untimed sudden death on a tie). k_shootout is a team duel from two
/// lines (rules/shootout.hpp). roam, duel, shootout, ffa, tdm, ctf and slice_wars have server
/// logic; control and roughball have none.
[[nodiscard]] constexpr ModeRules rulesFor(ModeKind kind) {
    switch (kind) {
        case ModeKind::k_roam:
            return ModeRules{
                .kind = ModeKind::k_roam,
                .team_count = 0,
                .scoring = ScoringKind::k_none,
                .life = LifeKind::k_continuous,
                .score_limit = 0,
                .time_limit_s = 0,
                .warmup_s = 0,
                .intermission_s = 0,
                .friendly_fire = false,
            };
        case ModeKind::k_duel:
            return ModeRules{
                .kind = ModeKind::k_duel,
                .team_count = 2,
                .scoring = ScoringKind::k_rounds,
                .life = LifeKind::k_round_based,
                .score_limit = 6,
                .time_limit_s = 0,
                .warmup_s = 10,
                .intermission_s = 5,
                .friendly_fire = false,
                .match_limit = 5,
                .map_time_limit_s = 1200,
                .suit_cap_thirds = {0, 3, 0},
            };
        // Team duel: two teams send one fighter at a time from their lines (rules/shootout.hpp); a
        // downed fighter is out for the round and the next teammate in line replaces it, the
        // survivor fights on as it is; the last team with a fighter wins the round. time_limit_s
        // is the bout clock, after which both fighters' armor drains. Always two teams
        // (rules/match.hpp SetModeRules).
        case ModeKind::k_shootout:
            return ModeRules{
                .kind = ModeKind::k_shootout,
                .team_count = 2,
                .scoring = ScoringKind::k_rounds,
                .life = LifeKind::k_round_based,
                .score_limit = 6,
                .time_limit_s = 180,
                .warmup_s = 10,
                .intermission_s = 5,
                .friendly_fire = false,
            };
        // Item-map FFA: power-ups/health/shields on the map drive the
        // item-timing gameplay; no teams, first to score_limit kills.
        case ModeKind::k_ffa:
            return ModeRules{
                .kind = ModeKind::k_ffa,
                .team_count = 0,
                .scoring = ScoringKind::k_kills,
                .life = LifeKind::k_continuous,
                .score_limit = 30,
                .time_limit_s = 600,
                .warmup_s = 10,
                .intermission_s = 10,
                .friendly_fire = false,
            };
        case ModeKind::k_tdm:
            return ModeRules{
                .kind = ModeKind::k_tdm,
                .team_count = 2,
                .scoring = ScoringKind::k_lives,
                .life = LifeKind::k_continuous,
                .score_limit = 50,
                .time_limit_s = 600,
                .warmup_s = 10,
                .intermission_s = 10,
                .friendly_fire = false,
                .overtime_min = -1,
                .suit_cap_thirds = {3, 2, 1},
            };
        // Symmetrical bases, base-to-base travel time ~30s; matches run up
        // to about half an hour.
        case ModeKind::k_ctf:
            return ModeRules{
                .kind = ModeKind::k_ctf,
                .team_count = 2,
                .scoring = ScoringKind::k_captures,
                .life = LifeKind::k_continuous,
                .score_limit = 5,
                .time_limit_s = 1800,
                .warmup_s = 15,
                .intermission_s = 15,
                .friendly_fire = false,
                .overtime_min = 5,
            };
        // tdm with control points ticking down the enemy's kill tally
        // instead of a flag; same continuous-respawn shape as tdm.
        case ModeKind::k_control:
            return ModeRules{
                .kind = ModeKind::k_control,
                .team_count = 2,
                .scoring = ScoringKind::k_kills,
                .life = LifeKind::k_continuous,
                .score_limit = 50,
                .time_limit_s = 600,
                .warmup_s = 10,
                .intermission_s = 10,
                .friendly_fire = false,
            };
        // Two bases, one shared flag spawning in mid -- ctf's capture
        // scoring, tdm's continuous respawn.
        case ModeKind::k_roughball:
            return ModeRules{
                .kind = ModeKind::k_roughball,
                .team_count = 2,
                .scoring = ScoringKind::k_captures,
                .life = LifeKind::k_continuous,
                .score_limit = 5,
                .time_limit_s = 900,
                .warmup_s = 10,
                .intermission_s = 10,
                .friendly_fire = false,
            };
        // Duel's ladder with a moving front: rounds move the front
        // (rules/slice_wars.hpp) and only a flag capture ends the match, so
        // score_limit is 0 -- a banked round never trips the match-over check
        // on its own.
        case ModeKind::k_slice_wars:
            return ModeRules{
                .kind = ModeKind::k_slice_wars,
                .team_count = 2,
                .scoring = ScoringKind::k_rounds,
                .life = LifeKind::k_round_based,
                .score_limit = 0,
                .time_limit_s = 0,
                .warmup_s = 10,
                .intermission_s = 5,
                .friendly_fire = false,
            };
    }
    return ModeRules{};  // unreachable; every enumerator handled above
}

}  // namespace unbound
