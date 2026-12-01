/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "unbound/state/match.hpp"
#include "unbound/state/stats.hpp"

namespace unbound {

// Shootout: a team duel from two lines. Pure functions over the match datum and the match's stats;
// rules/match.hpp is the only caller that carries the line, the fighters and the bout clock across
// ticks (MatchState::shootout_*).

/// \brief Armor drain once a shootout bout clock ran out: percent of the suit's max armor per
///   second.
inline constexpr std::int32_t k_shootout_drain_percent_per_s = 2;

/// \brief The random order of a shootout match's first round: `members` permuted by a hash of
///   (id, seed).
/// \pre No id appears twice in `members`.
/// \detail Pure and deterministic. The result is a permutation of `members` and depends only on
///   the set of ids and on `seed`, never on the input order. Different seeds give different
///   orders in general (not for every pair of seeds). The hash is splitmix64 of
///   (id XOR seed); equal keys order by ascending id. Not an RNG: it only has to differ between
///   matches.
[[nodiscard]] std::vector<std::uint64_t> shootoutDraw(std::span<std::uint64_t const> members,
                                                      std::uint64_t seed);

/// \brief The line order of a later shootout round: every id of `members` sorted worst first by
///   the key (kd, dr, draw rank), compared lexicographically.
/// \pre No id appears twice in `members` or in `draw`.
/// \detail Every position is sorted by the full key; a later criterion only decides between two
///   ids whose earlier criteria tie. s(id) = `stats`' row for id, or a zero PlayerStats when
///   absent. a ranks before b when:
///   1. kd(a) < kd(b), where kd = kills / max(deaths, 1) compared exactly
///      (a.kills · max(b.deaths, 1) < b.kills · max(a.deaths, 1));
///   2. else, on equal kd, dr(a) < dr(b), dr = damage_dealt / max(damage_taken, 1) compared the
///      same way;
///   3. else by draw rank: the index in `draw`. Ids absent from `draw` rank after every drawn id,
///      by ascending id.
///   A strict total order; the result is a permutation of `members` and does not depend on the
///   input order. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutLineOrder(std::span<std::uint64_t const> members,
                                                           StatsTable const& stats,
                                                           std::span<std::uint64_t const> draw);

/// \brief Armor a draining fighter loses on drain tick `drain_tick` (1 = the first tick after the
///   bout clock ran out).
/// \detail With T = 1e9 / k_physics_tick_ns ticks per second and
///   cum(e) = floor(max_armor · k_shootout_drain_percent_per_s · e / (100 · T)), the result is
///   cum(drain_tick) − cum(drain_tick − 1). So the drain over the first n·T ticks totals
///   floor(max_armor · k_shootout_drain_percent_per_s · n / 100), and it reaches max_armor after
///   100 / k_shootout_drain_percent_per_s seconds. Returns 0 for drain_tick <= 0 or
///   max_armor <= 0. Pure.
[[nodiscard]] std::int32_t shootoutDrainStep(std::int32_t max_armor, std::int64_t drain_tick);

/// \brief The shootout members: every ladder entrant (match.queue, in ladder order) whose team
///   record (match.teams) is 1 or 2. Read whatever the mode. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutMembers(MatchState const& match);

/// \brief The line the next round of the current shootout match starts with, as of now:
///   shootoutLineOrder(shootoutMembers(match), stats, match.shootout_draw).
/// \detail Every round after a match's first starts with exactly this line (rules/match.hpp
///   round start), read at that tick. Stats change only while live, so during an intermission it
///   is the next round's line for as long as the members stay the same. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutNextLine(MatchState const& match,
                                                          StatsTable const& stats);

/// \brief Team `team`'s remaining line this round: the ids of `match.shootout_line`, in order,
///   that are recorded on `team` (match.teams), on the ladder (match.queue) and not in
///   match.eliminated.
/// \detail Empty when match.rules.kind != k_shootout, when team is outside
///   [1, match.rules.team_count], or when no round has built a line. Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutLine(MatchState const& match, std::uint8_t team);

/// \brief The line players are shown for `team` now, front first: the k_match_state field.
/// \detail Empty unless match.rules.kind == k_shootout and team is 1 or 2. Then by phase:
///   - live: shootoutLine(match, team), i.e. the fighter first, then the teammates still to
///     come, with eliminated and departed members dropped;
///   - intermission with !match.match_over: the ids of shootoutNextLine(match, stats) whose
///     team record is `team`, in that order (the next round's line);
///   - warmup, and an intermission that ends the match: empty (a match's first line is drawn at
///     its go-live).
///   Pure.
[[nodiscard]] std::vector<std::uint64_t> shootoutShownLine(MatchState const& match,
                                                           StatsTable const& stats,
                                                           std::uint8_t team);

/// \brief The agent fighting for `team` now: match.shootout_fighters[team]; nullopt for a team
///   outside [1, k_max_teams], outside k_shootout, or when the team has no fighter.
///   Agent 0 is a valid fighter. Pure.
[[nodiscard]] std::optional<std::uint64_t> shootoutFighter(MatchState const& match,
                                                           std::uint8_t team);

/// \brief Whether the server may give `agent_id` a body now.
/// \detail True when match.rules.kind != k_shootout or match.phase == k_warmup. Otherwise
///   (shootout live or intermission) true exactly when agent_id is shootoutFighter of team 1
///   or 2; in an intermission that is only a round's surviving fighter. The server's gate for
///   shootout bodies; pure.
[[nodiscard]] bool shootoutBodyAllowed(MatchState const& match, std::uint64_t agent_id);

}  // namespace unbound
