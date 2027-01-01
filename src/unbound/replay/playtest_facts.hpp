/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The raw facts of one replay a playtest statistic is computed from: kills by another agent,
// spawns with their suit, stand grabs, flag passes and fired rounds per weapon, and their
// `replay_info --facts` JSON lines.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/replay/reader.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound::replay {

/// \brief A kill of one agent by another (k_kill with killer != victim). Times are recording ms
///   (the message's recording ns / 1'000'000, truncated toward zero).
struct KillFact {
    std::int64_t time_ms = 0;
    std::string killer;  ///< agentName at the kill
    std::string victim;  ///< agentName at the kill
    std::string
        family;  ///< weapon::describe(w).family for a weapon byte, else killWeaponToken(detail)
    bool midair = false;         ///< value == k_kill_value_midair
    std::int32_t flight_mm = 0;  ///< MatchEventData::distance_mm
    bool operator==(KillFact const&) const = default;
};

/// \brief An agent that appears in the sampled world.
struct SpawnFact {
    std::int64_t time_ms = 0;  ///< the sample time
    std::string agent;
    suit::SuitType suit = suit::SuitType::k_light;  ///< spawn.suit_type in that sample
    bool operator==(SpawnFact const&) const = default;
};

/// \brief A flag taken from its stand (k_flag_taken detail 0).
struct GrabFact {
    std::int64_t time_ms = 0;
    std::string agent;
    std::int32_t speed_mm_s = 0;  ///< MatchEventData::value
    bool operator==(GrabFact const&) const = default;
};

/// \brief A thrown flag caught in the air by another agent while it flew the whole way.
struct PassFact {
    std::int64_t throw_ms = 0;
    std::int64_t catch_ms = 0;
    std::string thrower;
    std::string catcher;
    bool operator==(PassFact const&) const = default;
};

/// \brief Every fact findPlaytestFacts reads from one replay.
struct PlaytestFacts {
    std::vector<KillFact> kills;    ///< file order
    std::vector<SpawnFact> spawns;  ///< time order, then world agent order
    std::vector<GrabFact> grabs;    ///< file order
    std::vector<PassFact> passes;   ///< catch order
    /// \brief Fired rounds per weapon: index = toUnderlying(WeaponType).
    std::array<std::int64_t, static_cast<std::size_t>(weapon::WeaponType::k_count)> fires{};
    bool operator==(PlaytestFacts const&) const = default;
};

/// \brief The spawn sampling step: worlds are read every this many ms from reader.start().
inline constexpr std::int64_t k_spawn_sample_ms = 100;
/// \brief The flight check step between a throw and a catch, ms.
inline constexpr std::int64_t k_pass_sample_ms = 50;

/// \brief The name of agent `id` at recording time `t`: its row in the k_roster datagram of
///   reader.convergentAt(t), else "#<id>" (no roster, an undecodable one, or no row for id).
[[nodiscard]] std::string agentName(ReplayReader& reader, NanosecondI64 t, std::uint64_t id);

/// \brief The kill, spawn, grab, pass and fire facts of the replay `reader` holds.
/// \pre reader.hasWorld().
/// \detail One-shots are read once, oneShotsBetween(reader.start() - 1 ns, reader.end()), in
///   file order; a datagram that fails to decode is skipped (findKills' rule). Times are the
///   message's recording ms. Names come from agentName at the message time.
///   - Kills: each k_kill with other_agent != subject_agent; self-kills (craters and suicides)
///     give none.
///   - Grabs: each k_flag_taken with detail 0, speed_mm_s = value.
///   - Passes: per flag team (MatchEventData::winner_team) a pending throw: a k_flag_dropped with
///     detail 1 sets it to (time, subject); a k_flag_dropped with detail 0, every k_flag_taken,
///     k_flag_returned and k_flag_captured of that team clears it after it is read. A k_flag_taken
///     with detail 2 whose team has a pending throw is a pass when the catcher (subject) differs
///     from the thrower and, for every t = throw + k_pass_sample_ms, throw + 2 * k_pass_sample_ms,
///     ... with t <= catch - k_pass_sample_ms, the first flag of worldAt(t) that captures no zone
///     and whose spawn.team_id equals the team has live.phase == FlagPhase::k_flying (no such flag
///     in a sample: not a pass). A catch less than 2 * k_pass_sample_ms after its throw has no
///     samples and is a pass. Events with a `zone_index` other than k_flag_no_zone neither set,
///     clear nor complete a throw. Grabs count them.
///   - Fires: every NetGameEvent of kind k_fire in k_game_events messages adds 1 to
///     fires[weapon] (a weapon byte at or past k_count adds nothing).
///   - Spawns: for t = start, start + k_spawn_sample_ms, ... while t <= end, each agent of
///     worldAt(t) whose id was not in the previous sample's world (every agent of the first
///     sample) is one SpawnFact (t, agentName(t), its spawn.suit_type). A life shorter than the
///     step can be missed; a death and respawn within one step is one spawn.
///   A file without such messages gives empty lists and zero fires.
[[nodiscard]] PlaytestFacts findPlaytestFacts(ReplayReader& reader);

/// \brief `text` as a JSON string literal: in double quotes, `"` as `\"`, `\` as `\\`, every
///   byte below 0x20 as `\u00XX` (two lowercase hex digits); every other byte verbatim. Pure.
[[nodiscard]] std::string jsonQuoted(std::string_view text);

/// \brief One `replay_info --facts` line per fact, no trailing newline, no spaces outside
///   strings, keys in this order, strings by jsonQuoted, integers in decimal:
///   kills first:
///   {"fact":"kill","time_ms":T,"killer":K,"victim":V,"family":F,"midair":true|false,"flight_mm":N};
///   then spawns: {"fact":"spawn","time_ms":T,"agent":A,"suit":S} with S = suit::name;
///   then grabs: {"fact":"grab","time_ms":T,"agent":A,"speed_mm_s":N};
///   then passes: {"fact":"pass","throw_ms":T,"catch_ms":C,"thrower":A,"catcher":B};
///   then per weapon with fires > 0, in WeaponType order:
///   {"fact":"fires","weapon":W,"family":F,"count":N} with W = weapon::name, F = its family.
///   Each list keeps its PlaytestFacts order. Pure.
[[nodiscard]] std::vector<std::string> formatPlaytestFacts(PlaytestFacts const& facts);

}  // namespace unbound::replay
