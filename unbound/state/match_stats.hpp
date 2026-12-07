/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/stats.hpp"

// Server-recorded match and map stats, awards and the match summary as pure data.
namespace unbound {

/// \brief A best value a player reached and where: the value, the world tick it happened on and
///   the other agent involved (the victim of a hit or kill; 0 when none, e.g. a grab or a damage
///   window). `set` is false until the first value is recorded; an unset highlight's other fields
///   are zero.
struct StatHighlight {
    std::int64_t value = 0;
    TickPoint tick = tickFromNanos(0);
    std::uint64_t other_agent = 0;
    bool set = false;
    [[nodiscard]] bool operator==(StatHighlight const&) const = default;
};

/// \brief Which twin a FlagDenial is.
enum class FlagDenialKind : std::uint8_t {
    k_denial,         ///< the actor grabbed a flag an enemy would have grabbed or returned
    k_clutch_return,  ///< the actor returned its own flag before an enemy could grab it
};

/// \brief One denial or clutch return (src/unbound/server/flag_denials.hpp findFlagDenials): who
///   acted, which enemy it denied, on which flag, and how long before that enemy's predicted
///   touch.
struct FlagDenial {
    FlagDenialKind kind = FlagDenialKind::k_denial;
    std::uint64_t actor = 0;     ///< the grabber (k_denial) or returner (k_clutch_return)
    std::uint64_t denied = 0;    ///< the enemy predicted to touch first (any id, 0 included)
    std::size_t flag_index = 0;  ///< index into WorldState::flags
    std::uint8_t flag_team = 0;  ///< the flag's own team (spawn.team_id)
    /// A whole multiple of 10 ms in [0, 450 ms] (findFlagDenials's samples).
    NanosecondI64 margin = 0 * ns;
    [[nodiscard]] bool operator==(FlagDenial const&) const = default;
};

/// \brief Rounds of one weapon a player fired and how many of them hit an enemy.
struct WeaponAccuracy {
    std::int64_t fired = 0;
    std::int64_t hit = 0;  ///< always <= fired
    [[nodiscard]] bool operator==(WeaponAccuracy const&) const = default;
};

/// \brief The per-player stats beyond PlayerStats, one row per agent id.
/// \detail Units: grab speeds mm/s, conversions ns, pass hang times ns, midair distances mm, damage
/// hitpoints.
///   Every rule is foldMatchStatsStep's (src/unbound/rules/match_stats.hpp).
struct MatchStatsRow {
    std::int64_t assists = 0;
    std::int64_t grabs = 0;  ///< flags of another team taken from their stand
    std::int64_t capture_assists = 0;
    std::int64_t carrier_kills = 0;
    std::int64_t carrier_assists = 0;
    std::int64_t spotted_carriers = 0;
    std::int64_t damage_on_defense = 0;  ///< to enemies near their own team's flag
    std::int64_t damage_on_offense = 0;  ///< to enemies near this player's team's flag
    std::int64_t kills_near_enemy_flag = 0;
    std::int64_t kills_near_own_flag = 0;
    std::int64_t kills_after_own_grab = 0;
    std::int64_t kills_after_enemy_grab = 0;
    /// Points beyond scoreFor's kills, damage, captures and returns, in thousandths of a point:
    ///   the role points and the base extras (capture assists, carrier kills and assists, spots).
    ///   The role points and the CTF base extras are credited by foldMatchStatsStep only while
    ///   StatsStepInputs::roles is set; spot points in every mode the fold runs in; the last
    ///   of the counts, so the summary codec's counts in declaration order include it.
    std::int64_t extra_points_milli = 0;
    StatHighlight fastest_grab;
    StatHighlight slowest_grab;
    StatHighlight quickest_conversion;
    StatHighlight longest_conversion;
    StatHighlight longest_pass;  ///< longest completed pass this player threw: ns from the throw
                                 ///< to its catch in the air by a teammate or the thrower itself,
                                 ///< other = the receiver (the thrower's own id on a self pass)
    StatHighlight longest_midair_hit;
    StatHighlight longest_midair_kill;
    StatHighlight best_damage_window;  ///< most damage dealt to enemies within k_damage_window
    /// Smallest margin of a flag denial by this player (FlagDenialKind::k_denial): ns from its
    ///   grab to the denied enemy's predicted touch; other = the denied enemy.
    StatHighlight closest_flag_denial;
    /// Smallest margin of a clutch return by this player (k_clutch_return), read like
    ///   closest_flag_denial.
    StatHighlight closest_clutch_return;
    std::map<weapon::WeaponType, WeaponAccuracy> accuracy;  ///< only weapons with fired > 0
    [[nodiscard]] bool operator==(MatchStatsRow const&) const = default;
};

/// \brief One stats table: the PlayerStats base columns (foldStepStats's rules) and the
///   MatchStatsRow columns, both keyed by agent id.
struct MatchStatsTable {
    StatsTable base;
    std::map<std::uint64_t, MatchStatsRow> rows;
};

/// \brief A round foldMatchStatsStep has seen fired and not yet seen leave the world.
struct RoundOrigin {
    std::uint64_t owner = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> muzzle;
    bool hit_counted = false;
};

/// \brief What foldMatchStatsStep remembers of one agent's current life.
struct LifeRecord {
    std::set<std::uint64_t> damagers;          ///< enemies that dealt > 0 damage this life
    std::set<std::uint64_t> carrier_damagers;  ///< enemies that did so while it carried a flag
    std::set<std::uint64_t> spotters;  ///< enemies whose marker turret or wrist laser marked
                                       ///< it this life
    std::set<std::uint64_t> spotters_credited;  ///< spotters already credited for this life
    bool carried_flag = false;                  ///< grabbed a flag of another team this life
};

/// \brief One flag's current run since its last stand grab: the tick of that grab (unset when the
///   flag was not taken from its stand since it was last home) and every agent that grabbed it
///   since, in grab order, without repeats.
struct FlagRun {
    std::optional<TickPoint> stand_grab_tick;
    std::vector<std::uint64_t> carriers;
};

/// \brief The last throw of one flag that a pass may still complete: who threw it, on which tick,
///   and the flag's `launches` count right after the throw (the flight it started).
struct FlagThrow {
    std::uint64_t thrower = 0;
    TickPoint tick = tickFromNanos(0);
    std::uint32_t launches = 0;
    [[nodiscard]] bool operator==(FlagThrow const&) const = default;
};

/// \brief One damage sample of an attacker's sliding window.
struct DamageSample {
    TickPoint tick = tickFromNanos(0);
    std::int64_t amount = 0;
};

/// \brief A kill foldMatchStatsStep remembers for k_grab_window, so a stand grab right after it
///   can still credit it.
struct KillRecord {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t killer = 0;
    std::uint8_t killer_team = 0;
    PlayerRole killer_role = PlayerRole::k_flex;  ///< the killer's role on the kill's tick
    bool credited_own_grab = false;    ///< RoleAction::k_kill_around_own_grab already credited
    bool credited_enemy_grab = false;  ///< RoleAction::k_kill_around_enemy_grab already credited
    [[nodiscard]] bool operator==(KillRecord const&) const = default;
};

/// \brief The cross-tick memory both tables read.
struct StatsMemory {
    std::map<std::uint64_t, RoundOrigin> rounds;        ///< by projectile id
    std::map<std::uint64_t, LifeRecord> lives;          ///< by agent id
    std::vector<FlagRun> flag_runs;                     ///< by WorldState::flags index
    std::vector<std::optional<FlagThrow>> flag_throws;  ///< by WorldState::flags index
    std::array<std::optional<TickPoint>, k_max_teams + 1>
        last_grab_by_team{};  ///< team grabbed an enemy stand
    std::array<std::optional<TickPoint>, k_max_teams + 1>
        last_grab_of_team{};                                           ///< team's stand was grabbed
    std::map<std::uint64_t, std::deque<DamageSample>> damage_windows;  ///< by attacker
    std::map<std::uint64_t, TickPoint> last_carry;  ///< by agent: last tick it held an enemy flag
    std::deque<KillRecord> recent_kills;  ///< kills of the last k_grab_window, oldest first
};

/// \brief The server's stats: the memory, the current match's table and the current map's table.
/// \detail Server-only, never on WorldState, a snapshot or the wire (MatchSummary is its
///   projection). Default-constructed: everything empty.
struct MatchStatsTracker {
    StatsMemory memory;
    MatchStatsTable match;
    MatchStatsTable map;
};

/// \brief Every award pickAwards can give, in display order.
enum class AwardKind : std::uint8_t {
    k_fastest_grab,
    k_slowest_grab,
    k_quickest_conversion,
    k_longest_conversion,
    k_longest_pass,
    k_closest_flag_denial,
    k_closest_clutch_return,
    k_longest_midair_kill,
    k_longest_midair_hit,
    k_most_midairs,
    k_best_damage_window,
    k_best_accuracy,
    k_most_efficient,
    k_hardest_to_kill,
};
/// \brief Number of AwardKind values (the wire decoder rejects bytes at or past it).
inline constexpr std::size_t k_award_kind_count = 14;

/// \brief One award: who won it, its value (units per AwardKind in pickAwards) and, for an award
///   read from a StatHighlight, that highlight's tick and other agent (`moment.set` true);
///   `moment` is unset for a count or ratio award.
struct Award {
    AwardKind kind = AwardKind::k_most_midairs;
    std::uint64_t agent_id = 0;
    std::int64_t value = 0;
    StatHighlight moment;
    [[nodiscard]] bool operator==(Award const&) const = default;
};

/// \brief Whether a summary closes a match (k_match: a round-based mode's match, e.g. a duel set)
///   or a map (k_map: a continuous mode's match, e.g. CTF or TDM).
enum class MatchSummaryKind : std::uint8_t { k_match, k_map };

/// \brief One player's row of a summary.
struct SummaryRow {
    std::uint64_t agent_id = 0;
    std::string name;  ///< GameServer::nameOf, at most k_max_player_name_bytes on the wire
    std::uint8_t team_id = 0;
    bool present = true;
    PlayerStats base;
    MatchStatsRow stats;
    PlayerRole role = PlayerRole::k_flex;
    /// The player's score for the summarised match or map (GameServer::matchSummaries).
    std::int64_t score = 0;
    [[nodiscard]] bool operator==(SummaryRow const&) const = default;
};

/// \brief What a client is told when a match or map ends.
struct MatchSummary {
    MatchSummaryKind kind = MatchSummaryKind::k_match;
    ModeKind mode = ModeKind::k_roam;
    std::uint32_t round_index = 0;
    TickPoint tick = tickFromNanos(0);          ///< the world tick the summary was built at
    std::optional<std::uint64_t> winner_agent;  ///< the verdict's winner (any id, 0 included);
                                                ///< nullopt = no agent winner
    std::uint8_t winner_team = 0;               ///< the k_match_end winner_team (0 = draw or none)
    std::array<std::int64_t, k_max_teams + 1> team_scores{};
    std::vector<SummaryRow> rows;
    std::vector<Award> awards;  ///< empty for k_match
    [[nodiscard]] bool operator==(MatchSummary const&) const = default;
};

}  // namespace unbound
