/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/replay/reader.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {

/// \brief Rebuilt midair: the largest gap (mm) between a round's end position and the
///   target's capsule surface (engineering choice from measurement on recorded replays).
inline constexpr double k_midair_candidate_radius_mm = 700.0;
/// \brief Most time between two consecutive kills of one multi-kill chain, ns.
inline constexpr std::int64_t k_multi_kill_window_ns = 5'000'000'000;
/// \brief Shortest flag catch that counts as a long pass, mm.
inline constexpr std::int32_t k_long_pass_min_mm = 20'000;
/// \brief A midair kill absorbs a candidate of the same shooter and target whose time lies
///   within [kill time - this, kill time + k_midair_kill_match_after_ns], ns.
inline constexpr std::int64_t k_midair_kill_match_before_ns = 1'500'000'000;
/// \brief The upper end of the kill-candidate match window after the kill, ns.
inline constexpr std::int64_t k_midair_kill_match_after_ns = 200'000'000;
/// \brief The largest distance difference, mm, between a midair kill and the candidate it absorbs.
inline constexpr std::int32_t k_midair_kill_match_mm = 1000;
/// \brief How long before a flag denial or clutch return its highlight's watching starts, ns.
inline constexpr std::int64_t k_flag_denial_lead_ns = 2'000'000'000;
/// \brief Score metres added per m/s of relative speed between target and shooter.
inline constexpr double k_midair_speed_weight = 0.5;

/// \brief What a highlight marks.
enum class HighlightKind : std::uint8_t {
    k_midair_kill,       ///< a midair kill from the kill feed (exact)
    k_midair_candidate,  ///< a rebuilt midair hit that did not kill (approximate)
    k_capture,           ///< a flag capture (exact)
    k_multi_kill,        ///< two or more kills by one agent, each within the window (exact)
    k_long_pass,         ///< a flag caught in the air from a throw >= k_long_pass_min_mm (exact)
    k_flag_denial,       ///< a flag denial from a k_flag_denial event, detail 0 (exact)
    k_clutch_return,     ///< a clutch return from a k_flag_denial event, detail 1 (exact)
};

/// \brief One highlight. Times are recording ns (the ReplayReader's clock, the clock of
///   camera tracks and --capture-from).
struct Highlight {
    HighlightKind kind = HighlightKind::k_capture;
    NanosecondI64 time{};   ///< the moment: hit, kill, capture, last kill, catch
    NanosecondI64 start{};  ///< where watching starts: the fire (midairs), first kill, else time
    std::uint64_t subject = 0;        ///< shooter, killer, capper or catcher
    std::uint64_t other = 0;          ///< target or victim (midairs), else 0
    std::int32_t distance_mm = 0;     ///< midairs and long passes, else 0
    std::int32_t count = 1;           ///< kills in a multi-kill, else 1
    double relative_speed_mps = 0.0;  ///< midairs: |v_target - v_shooter| at the hit, else 0
    double score = 0.0;               ///< midairs: midairScore, else 0
    bool exact = true;                ///< false only for k_midair_candidate
    std::int32_t margin_ms = 0;       ///< flag denial kinds: the event's value (ms), else 0
    bool operator==(Highlight const&) const = default;
};

/// \brief The gap from `point_mm` to `agent`'s capsule surface, mm: the distance to the
///   segment from feet + radius to feet + height - radius (vertical, at the feet's x, y) minus
///   the suit's radius (`suit::describe(agent.spawn.suit_type)`); negative inside. Pure.
[[nodiscard]] double capsuleGapMm(PlayerState const& agent, Vec3d const& point_mm);

/// \brief distance_mm / 1000 + k_midair_speed_weight * relative_speed_mps. Pure.
[[nodiscard]] double midairScore(std::int32_t distance_mm, double relative_speed_mps);

/// \brief Every highlight of the replay `reader` holds, ordered by time, then kind (enum
///   order); highlights equal in both keep their order of discovery.
/// \pre reader.hasWorld().
/// \detail Reads every one-shot message of the file once (`oneShotsBetween` over the whole
///   file); a datagram that fails to decode is skipped. A round's event tick maps to recording
///   time as tick - (worldAt(m).tick - m), m = its message's recording time. Kinds:
///   - k_midair_candidate: per projectile id the first k_explosion/k_despawn whose weapon
///     `weapon::countsMidair` and whose k_fire is in the file; T is its mapped tick; the shooter
///     is the fire's owner, its team taken from worldAt(T), else worldAt(T - 60 ms), else 0.
///     The hostile agent (not the shooter; team 0 on either side or different teams) of
///     worldAt(T) nearest by capsuleGapMm to the end position (`endPosition` with the fire; none:
///     no candidate), kept when the gap <= k_midair_candidate_radius_mm and that agent has none of
///     grounded, skiing, ski_locked in worldAt(T); time T, start the mapped fire tick, subject the
///     shooter, other the target, distance |end - muzzle| rounded to mm, relative speed |v_target -
///     v_shooter| in m/s from worldAt(T) (0 when the shooter is not in it), exact false.
///   - k_midair_kill: each k_kill with value k_kill_value_midair and other_agent !=
///     subject_agent; time the message's; subject the killer, other the victim, distance
///     distance_mm; the first candidate (in time order) of the same pair within [time -
///     k_midair_kill_match_before_ns, time + k_midair_kill_match_after_ns] whose distance
///     differs by <= k_midair_kill_match_mm (any distance when distance_mm is 0) is removed and
///     gives its start and relative speed; else start = max(reader.start(), time - 2 s) and
///     relative speed from worldAt(time - 100 ms) (0 when either agent is missing).
///   - k_capture: each k_flag_captured; time = start = the message's; subject the capper.
///   - k_multi_kill: per killer (kills with other_agent != subject_agent, in file order),
///     each maximal chain whose consecutive kills are <= k_multi_kill_window_ns apart, with
///     n >= 2 kills: time the last kill's, start the first's, count n.
///   - k_long_pass: each k_flag_taken with detail 2 and distance_mm >= k_long_pass_min_mm
///     whose catcher in worldAt(time) is on team 0 or a team other than winner_team (a catcher
///     absent from that world is skipped); time = start = the message's, distance distance_mm.
///   - k_flag_denial / k_clutch_return: each k_flag_denial event, detail 0 -> k_flag_denial,
///     1 -> k_clutch_return (a k_flag_denial message with a larger detail fails
///     decodeMatchEvent and is skipped); time the message's; start = max(reader.start(), time -
///     k_flag_denial_lead_ns); subject the event's subject (the grabber or returner), other its
///     other (the denied enemy), margin_ms its value; distance 0, count 1, exact true.
///   Score: midairScore for both midair kinds, 0 otherwise. A file without such messages
///   gives an empty list.
[[nodiscard]] std::vector<Highlight> findHighlights(ReplayReader& reader);

/// \brief The kind's token: "midair_kill", "midair_candidate", "capture", "multi_kill",
///   "long_pass", "flag_denial", "clutch_return". Pure.
[[nodiscard]] std::string_view highlightKindToken(HighlightKind kind);

/// \brief One `replay_info --highlights` line, no trailing newline:
///   "highlight kind=<token> time_ms=<t> start_ms=<s> subject=<id> other=<id>
///   distance_mm=<d> count=<n> rel_mps=<r> score=<x> exact=<yes|no> margin_ms=<m>", one space
///   between fields; t and s are recording ms (ns / 1'000'000, truncated toward zero); r and x with
///   one decimal (printf "%.1f"). Pure.
[[nodiscard]] std::string formatHighlightLine(Highlight const& highlight);

}  // namespace unbound::replay
