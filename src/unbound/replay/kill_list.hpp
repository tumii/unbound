/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/replay/reader.hpp"

namespace unbound::replay {

/// \brief One recorded kill. Times are recording ns (the reader's clock).
struct KillRecord {
    std::int64_t time_ns = 0;          ///< the k_kill message's recording time
    std::uint64_t killer = 0;          ///< MatchEventData::other_agent
    std::uint64_t victim = 0;          ///< MatchEventData::subject_agent
    std::uint8_t detail = 0;           ///< MatchEventData::detail
    bool midair = false;               ///< value == k_kill_value_midair
    std::int32_t flight_mm = 0;        ///< MatchEventData::distance_mm (0: none)
    std::optional<double> gap_mm;      ///< |killer feet - victim feet| in worldAt(time - 100 ms)
    std::optional<double> killer_mps;  ///< |killer velocity| in that world
    std::optional<double> victim_mps;  ///< |victim velocity| in that world
    std::optional<double> rel_mps;     ///< |v_victim - v_killer| in that world
};

/// \brief The token of a kill's `detail`: weapon::name(w) for a weapon byte (< WeaponType::
///   k_count, melee weapons included), "melee" (k_kill_detail_melee), "environment"
///   (k_kill_detail_environment), "collision" (k_kill_detail_collision), "crater"
///   (k_kill_detail_crater), else "unknown". Pure.
[[nodiscard]] std::string_view killWeaponToken(std::uint8_t detail);

/// \brief Every k_kill match event of the replay `reader` holds, in file order, self-kills
///   included (killer == victim).
/// \pre reader.hasWorld().
/// \detail Reads every one-shot message once (oneShotsBetween over [start, end]); a datagram
///   that fails to decode is skipped, as findHighlights does. Positions and velocities come from
///   worldAt(max(start, time - 100 ms)): gap_mm, killer_mps, victim_mps and rel_mps are nullopt
///   when the killer or the victim is not in that world (a self-kill has gap 0 and rel 0 when
///   present). m/s = mm/s / 1000. A file without k_kill messages gives an empty list.
[[nodiscard]] std::vector<KillRecord> findKills(ReplayReader& reader);

/// \brief One `replay_info --kills` line, no trailing newline: "kill time_ms=<t> killer=<id>
///   victim=<id> weapon=<token> midair=<yes|no> flight_mm=<f> gap_mm=<g> killer_mps=<k>
///   victim_mps=<v> rel_mps=<r>", one space between fields; t = time_ns / 1'000'000 truncated
///   toward zero; token killWeaponToken(detail); g rounded to whole mm; k, v, r with one decimal
///   (printf "%.1f"); an absent value prints "-". Pure.
[[nodiscard]] std::string formatKillLine(KillRecord const& kill);

}  // namespace unbound::replay
