/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/speed_unit.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/match_stats.hpp"

// Pure layout of the end-of-match / end-of-map summary screen: which blocks, columns, formatted
// cells, accuracy lines, verdict and award lines a MatchSummary draws as, per mode and kind.
namespace unbound::ui {

/// \brief Whether a summary draws as two duel cards or as a table.
enum class SummaryLayoutKind : std::uint8_t { k_duel_cards, k_table };

/// \brief One stat column of a summary table, in display order per mode (summaryColumns).
enum class SummaryColumnId : std::uint8_t {
    k_role,
    k_kills,
    k_deaths,
    k_assists,
    k_damage_dealt,
    k_damage_taken,
    k_midairs,
    k_damage_per_kill,
    k_taken_per_death,
    k_captures,
    k_capture_assists,
    k_grabs,
    k_carrier_kills,
    k_carrier_assists,
    k_returns,
    k_spotted,
    k_score,
};

/// \brief One ranked weapon of a player's accuracy: the weapon, hit * 1000 / fired, and the
///   drawn text "<display_name> <(per_mille + 5) / 10>%".
struct AccuracyLine {
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::int64_t per_mille = 0;
    std::string text;
};

/// \brief One player of a block: who, whether present and the summary's winner, one formatted
///   cell per column of the layout, and the accuracy lines (empty for CTF).
struct SummaryPlayer {
    std::uint64_t agent_id = 0;
    std::string name;
    std::uint8_t team_id = 0;
    bool present = true;
    bool winner = false;
    std::vector<std::string> cells;
    std::vector<AccuracyLine> top;
    std::vector<AccuracyLine> flop;
};

/// \brief A team block (table) or one card (duel set).
struct SummaryBlock {
    std::uint8_t team_id = 0;
    std::int64_t team_score = 0;
    bool winner = false;
    std::vector<SummaryPlayer> players;
};

/// \brief One award as drawn; `moment_tick` is set iff the award has a moment.
struct SummaryAwardLine {
    AwardKind kind = AwardKind::k_most_midairs;
    std::string label;
    std::uint64_t agent_id = 0;
    std::string player;
    std::string value;
    std::optional<TickPoint> moment_tick;
};

/// \brief An award the player clicked: replay `tick` from `agent_id`'s first person.
struct HighlightPick {
    std::uint64_t agent_id = 0;
    TickPoint tick = tickFromNanos(0);
};

/// \brief Everything the summary screen draws.
struct MatchSummaryLayout {
    SummaryLayoutKind kind = SummaryLayoutKind::k_table;
    std::string title;
    std::string verdict;
    std::vector<SummaryColumnId> columns;
    std::vector<std::string> headers;  ///< one per column
    std::vector<SummaryBlock> blocks;
    std::vector<SummaryAwardLine> awards;
};

/// \brief The columns of `mode`'s summary, in display order.
/// \detail ModeKind::k_ctf: role, kills, assists, captures, capture assists, grabs, carrier kills,
///   carrier assists, returns, spotted, score. k_duel: kills, deaths, damage dealt, damage
///   taken, midairs, damage per kill, taken per death, score. Every other mode: the duel list
///   with assists after deaths. Score is the last column in every mode. Pure.
[[nodiscard]] std::vector<SummaryColumnId> summaryColumns(ModeKind mode);

/// \brief The header of `column`: "Role", "Kills", "Deaths", "Assists", "Damage", "Taken",
///   "Midairs", "Dmg/kill", "Taken/death", "Caps", "Cap assists", "Grabs", "Carrier kills",
///   "Carrier assists", "Returns", "Spotted", "Score". Pure.
[[nodiscard]] std::string_view summaryHeader(SummaryColumnId column);

/// \brief The cell of `column` for `row`: integers in decimal (score a full
///   int64, a negative value with its '-'); role playerRoleAbbreviation(row.role) ("FLX", "CAP",
///   "OFF", "DEF", "FLG"); damage per kill = damage_dealt / kills (integer division), "-" when
///   kills == 0; taken per death = damage_taken / max(deaths, 1) (integer division). Pure.
/// \detail Sources: kills, deaths, damage dealt, damage taken, midairs, captures and returns read
///   `row.base`; assists, capture assists, grabs, carrier kills, carrier assists and spotted
///   (spotted_carriers) read `row.stats`; role reads `row.role`; score reads `row.score`.
[[nodiscard]] std::string summaryCell(SummaryColumnId column, SummaryRow const& row);

/// \brief `row`'s ranked weapons: those with fired >= k_accuracy_min_rounds, by hit * 1000 /
///   fired desc, then fired desc, then WeaponType value asc; `first` = the first min(3, n),
///   `second` = the last min(3, n - |first|) worst first (empty when n <= 3). Pure.
/// \detail Each line's text is "<weapon::displayName> <(per_mille + 5) / 10>%".
[[nodiscard]] std::pair<std::vector<AccuracyLine>, std::vector<AccuracyLine>> accuracyRanking(
    MatchStatsRow const& row);

/// \brief The label of `kind`: "Fastest grab", "Slowest grab", "Quickest conversion",
///   "Longest conversion", "Longest pass", "Closest flag denial", "Closest clutch return",
///   "Longest midair kill", "Longest midair hit", "Most midairs", "Best burst", "Best accuracy",
///   "Most efficient", "Hardest to kill". Pure.
[[nodiscard]] std::string_view awardLabel(AwardKind kind);

/// \brief `award.value` as drawn, units per AwardKind (rules/awards.hpp pickAwards): grab speeds
///   round(speedInUnit(value, unit)) + " " + speedUnitCaption(unit); conversions "m:ss.t"
///   (truncated: 61'250'000'000 ns -> "1:01.2"); longest pass "<s>.<tenth> s" in whole tenths of
///   a second, truncated (1'450'000'000 ns -> "1.4 s"); closest flag denial and closest clutch
///   return "<value / 1'000'000> ms", integer division (120'000'000 ns -> "120 ms", 0 -> "0 ms");
///   midair distances round(value / 1000) + "
///   m"; best burst value + " dmg"; most midairs value + " midairs"; best accuracy
///   "<value / 10>.<value % 10>%"; most efficient value + " dmg/kill"; hardest to kill
///   value + " dmg/death". Pure.
/// \detail round() is to nearest with halves away from zero (12'500 mm -> "13 m").
/// \pre `award.value >= 0`.
[[nodiscard]] std::string awardValueText(Award const& award, render::SpeedUnit unit);

/// \brief The whole layout of `summary`: kind (k_duel_cards for a duel k_match, else k_table),
///   title, verdict, columns and headers (summaryColumns / summaryHeader), blocks with their
///   order and winners, accuracy lines except for CTF, award lines in `summary.awards` order with
///   player "?" for an id no row has.
/// \pre `summary.rows.size() <= k_max_summary_rows` (64).
/// \detail Duel k_match: one card per row with team_id 1 then 2, every other row left out (a
///   missing duelist's card is absent). Duel k_map: one block (team 0) of every row. Every other
///   mode: one block per distinct row team_id, numbered teams ascending, then 0, then
///   k_spectator_team; team_score = team_scores[team_id] for a numbered team, else 0; block
///   winner = winner_team != 0 && team_id == winner_team. Rows inside a block: present first,
///   then CTF captures desc, kills desc, damage_dealt desc, name asc; ffa score desc, kills
///   desc, deaths asc, damage_dealt desc, name asc; other modes kills desc, deaths asc,
///   damage_dealt desc, name asc (score is not a key there). Player winner = winner_agent has a
///   value && agent_id == *winner_agent (agent 0 included). Verdict: winner_team != 0 ->
///   "<teamDisplayName> WINS"; else winner_agent has a value -> "<its row name, or ?> WINS";
///   else "DRAW". Title: duel k_match "SET <round_index + 1>",
///   duel k_map "MAP OVER", otherwise "MATCH OVER". Award line: awardLabel, agent_id, player
///   name, awardValueText, moment_tick = moment.tick iff moment.set. Pure.
[[nodiscard]] MatchSummaryLayout layoutMatchSummary(MatchSummary const& summary,
                                                    render::SpeedUnit unit);

/// \brief Keeps the layout of the summary on screen so it is laid out once while shown.
/// \detail Keyed on the summary's shared_ptr identity (held, so a freed summary's reused address
///   never matches) and the speed unit. A summary behind a shared_ptr must not change while
///   it is shared. Not thread-safe.
class MatchSummaryLayoutCache {
   public:
    /// \brief layoutMatchSummary(*summary, unit), laid out again only when `summary` is not the
    ///   pointer of the previous call or `unit` differs from it.
    /// \pre `summary` is non-null and meets layoutMatchSummary's precondition.
    /// \detail The reference stays valid until the next layoutFor or clear.
    [[nodiscard]] MatchSummaryLayout const& layoutFor(
        std::shared_ptr<MatchSummary const> const& summary, render::SpeedUnit unit);
    /// \brief Drops the kept layout and summary (no summary on screen).
    void clear();

   private:
    std::shared_ptr<MatchSummary const> m_summary;
    render::SpeedUnit m_unit = render::SpeedUnit::k_kmh;
    MatchSummaryLayout m_layout;
};

/// \brief Whether an award line is a clickable highlight: `highlights_allowed`, a moment, a live
///   buffer (`rewind_first_tick` set), and the moment at or after the buffer's first tick. Pure.
[[nodiscard]] bool awardReplayable(SummaryAwardLine const& line,
                                   std::optional<TickPoint> rewind_first_tick,
                                   bool highlights_allowed);

}  // namespace unbound::ui
