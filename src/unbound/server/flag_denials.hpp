/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/world.hpp"

// Which flag grabs and returns of a world step beat an enemy's predicted touch.
namespace unbound {

/// \brief How far ahead findFlagDenials predicts; its samples all lie before it.
inline constexpr NanosecondI64 k_flag_denial_window = 500'000'000 * ns;

/// \brief The step of findFlagDenials's coarse samples: t = 0, step, 2 step, ... while t <
///   k_flag_denial_window (0 to 450 ms). Ties between enemies are refined in k_physics_tick_ns.
inline constexpr NanosecondI64 k_flag_denial_step = 50'000'000 * ns;

/// \brief The prediction's horizontal touch radius: 1.5 x k_flag_grab_radius_mm, so an enemy
///   that steers a little at the end still counts. The vertical bound stays
///   k_flag_grab_half_height_mm.
inline constexpr MilliMeterF64 k_flag_denial_radius_mm = k_flag_grab_radius_mm * 1.5;

/// \brief The flag denials and clutch returns of one world step, one per qualifying FlagEvent of
///   `events.flags`, in event order.
/// \pre `after` is the step from `before` on `map` that produced `events` (flag indices agree);
///   flagLineClear's preconditions hold for every agent of `after` (valid suits, finite layer
///   heights).
/// \detail Per FlagEvent e:
///   1. Kind: e.kind k_grabbed -> k_denial; k_returned with e.origin != k_timer ->
///      k_clutch_return; every other event (captured, dropped, thrown, a timer return) gives none,
///      and an event of a zone flag (`zone_index` other than k_flag_no_zone) gives none.
///   2. Flag, zone flags (isZoneFlag) left out: the lowest index i with
///      flags[i].spawn.team_id == e.flag_team whose `after` state matches (grabbed: k_carried with
///      holder == e.agent; returned: k_home), else the lowest index with that team; no such index,
///      or i >= before.flags.size(), gives none. F = before.flags[i], the flag as it was before the
///      step.
///   3. Candidates: every agent a of `after.agents` with a.spawn.agent_id != e.agent,
///      isEnemy(match, e.agent, a.spawn.agent_id), a.live.vitals.armor > 0,
///      a.live.vitals.spawn_hold_remaining_ns == 0, !isOvercharged(a),
///      armCanHandleFlag(a.live.arm.item), and F.live.phase == k_flying or
///      flagHandleable(F, a.spawn.team_id). So in two-team CTF a stand grab never qualifies (the
///      defenders cannot touch their own flag at home), a dropped flag does, and in rabbit (team 0
///      flag, team 0 players) every other armed, live player is a candidate.
///   4. Touch at time t: the agent's feet at P(t) = a.live.body.position + a.live.body.velocity *
///      t, each axis rounded to the nearest whole mm; the flag's base at B(t) =
///      F.live.position + F.live.velocity * (dt + t), rounded the same way, with dt = after.tick -
///      before.tick, when F is k_flying, else B(t) = F.live.position. It touches when the
///      horizontal distance from P(t) to B(t) <= k_flag_denial_radius_mm, the vertical distance <=
///      k_flag_grab_half_height_mm (both inclusive), and flagLineClear(map, a with its
///      body.position set to P(t), B(t)). No catch grace.
///   5. Coarse margin c(a): the first t of 0, k_flag_denial_step, 2 k_flag_denial_step, ... (t <
///      k_flag_denial_window) at which a touches; a candidate without one drops out.
///   6. With m the smallest c among the candidates and T the candidates with c == m: one
///      candidate in T -> it is denied, margin m. Several and m == 0 -> the lowest agent id of T,
///      margin 0. Several and m > 0 -> each a in T gets f(a) = the first t of m - 40 ms, m - 30
///      ms, m - 20 ms, m - 10 ms (k_physics_tick_ns steps) at which a touches, else m; the
///      smallest f is denied with margin f, ties to the lowest agent id.
///   No candidate left: none. Pure; positions are read as mm and mm/s in double.
[[nodiscard]] std::vector<FlagDenial> findFlagDenials(GameMap const& map, WorldState const& before,
                                                      WorldState const& after,
                                                      WorldStepEvents const& events,
                                                      MatchState const& match);

}  // namespace unbound
