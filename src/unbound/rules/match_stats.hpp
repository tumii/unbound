/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/rules/spotting.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/world.hpp"

// The server's match and map stats: folding world steps into a MatchStatsTracker and projecting a
// table into summary rows.
namespace unbound {

inline constexpr MilliMeterF64 k_near_flag_radius = k_flag_stand_detection.full_range;
inline constexpr NanosecondI64 k_grab_window = 5'000'000'000 * ns;
inline constexpr NanosecondI64 k_carrier_window = 5'000'000'000 * ns;
inline constexpr NanosecondI64 k_damage_window = 3'000'000'000 * ns;

/// \brief Whether `weapon`'s fired or thrown rounds count for accuracy: the weapon puts a round
///   into the world that can damage an agent on contact or by its own blast. Read from the weapon
///   table: false for a melee-category weapon, for a weapon whose projectile is k_none (melee,
///   placed turrets), k_grapple_hook, k_flag (the flag throw), k_mine (ground mines: a mine's
///   blast carries no round id) or k_shockwave (the boom blaster), and for a payload of
///   k_rubber, k_deployable_protector or k_deployable_marker; true for every other weapon (pistol,
///   shotgun per pellet, ball launcher, chainguns, discs, shurikens, impalers, grenade launchers,
///   mortar, railgun, the non-rubber grenades). k_protector (turret rounds) is false. Pure.
[[nodiscard]] bool countsForAccuracy(weapon::WeaponType weapon);

/// \brief What one fold reads: the world before and after the step, the step's events, and the
///   match as it was before this tick's stepMatch (for teamOf), and for the CTF points the chosen
///   roles and this step's spots.
struct StatsStepInputs {
    WorldState const& before;
    WorldState const& after;
    WorldStepEvents const& events;
    MatchState const& match;
    /// \brief The chosen roles by agent (GameServer's record; a missing id is k_flex); null =
    ///   no role points and no CTF base extras this step (every mode without roles). Spot points
    ///   (rule 3b) are paid either way.
    std::map<std::uint64_t, PlayerRole> const* roles = nullptr;
    /// \brief This step's spots (GameServer::spots()).
    std::span<Spot const> spots = {};
    /// \brief This step's flag denials (GameServer::flagDenials()).
    std::span<FlagDenial const> denials = {};
    /// \brief Each agent's announced grab time on the server's world clock
    ///   (GameServer::grabCallZero); null = no timing bonus this step. The fold only reads it.
    std::map<std::uint64_t, TickPoint> const* grab_calls = nullptr;
};

/// \brief Folds one world step into `tracker`: both tables and the memory, in place.
/// \pre `in.after` was produced by stepWorld from `in.before` with `in.events`; called once per
///   step, in tick order.
/// \detail Every rule below updates BOTH tables (`tracker.match` and `tracker.map`) the same way;
///   a row is created the first time a rule names its id. "Enemy" is defined on `in.match`
///   (`teamOf`): different team ids, or both team 0; never self. Positions are read from
///   `in.before` (falling back to `in.after` for an agent absent from `before`; an agent in
///   neither is skipped by positional rules). "Near flag F" = 3D distance from a position to
///   `F.live.position` <= k_near_flag_radius; a team's own flag is a flag with
///   `spawn.team_id == team`. The current tick is `in.after.tick`. "role(x)" = `(*in.roles)[x]`,
///   k_flex when x is missing; "credit(x, m)" = `extra_points_milli += m` on x's row of both
///   tables. Credits (steps 2g, 4a+, 4b+, 5c) happen only while `in.roles` is set, and a credit
///   of 0 creates no row; spot points (3b) are paid either way; every memory rule applies either
///   way. Zone flags (`isZoneFlag`, kinematics/flag.hpp) and their events do not exist for this
///   fold: they are skipped in 0b, in every "near flag" test, and in all of step 4, passes
///   included. Their events still reach 0 (foldStepStats), which skips them too. In this order:
///   0. `foldStepStats(table.base, in.events, in.after.agents)` for each table.
///   0b. Carry: for each flag i, when `in.before.flags[i]` is k_carried and its spawn.team_id !=
///      teamOf(holder), `last_carry[holder] = current`; the same for `in.after.flags[i]`.
///   1. Fires: each FireEvent adds `rounds[projectile_id] = {owner, weapon, position, false}`;
///      when countsForAccuracy(weapon), the owner's `accuracy[weapon].fired += 1`.
///   2. Damage, per DamageEvent with amount > 0, source != target and the target an enemy of the
///      source (others skip 2a-2e):
///      a. `lives[target].damagers` gains the source; also `carrier_damagers` when
///         `lives[target].carried_flag` as it stood before this fold (a grab in step 4 of this
///         tick counts from the next tick on).
///      b. Accuracy: projectile_id != 0, the round is in `rounds`, not yet `hit_counted`, and
///         countsForAccuracy(its weapon): its owner's `accuracy[weapon].hit += 1`, hit_counted.
///      c. Role damage: target near its own team's flag -> source's damage_on_defense += amount;
///         target near the source's team's flag -> source's damage_on_offense += amount (both can
///         apply).
///      d. Midair hit: `midair` set and the round known: distance = llround(|position - muzzle|)
///         mm; it replaces the source's longest_midair_hit when unset or larger (tick, other =
///         target).
///      e. The amount joins `damage_windows[source]` at the current tick.
///   2g. Damage points, per DamageEvent passing 2's enemy test: target near its own team's flag ->
///      credit(source, rolePointsMilli(k_damage_near_enemy_flag, amount, role(source))); target
///      near the source's team's flag -> credit(source, rolePointsMilli(k_damage_near_own_flag,
///      amount, role(source))) (both can apply, as in 2c).
///   2f. Damage windows: for every attacker with a sample this tick, samples with
///      `tick <= current - k_damage_window` are dropped and the remaining sum replaces that
///      attacker's best_damage_window when unset or larger (tick = current, other = 0).
///   3. Spotting: each deployable of `in.after` with `marked_agent` set adds its owner, and each
///      agent of `in.after` with `live.look.laser_mark` set adds itself, to
///      `lives[marked].spotters` when that spotter is an enemy of the marked agent. A turret mark
///      and a laser mark by the same agent on the same life are one spotter.
///   3b. Spot points, per Spot in `in.spots`, also when `in.roles` is null: extra_points_milli +=
///      k_base_actions[k_spot_capper] when role(target) == k_capper, else
///      k_base_actions[k_spot_other], on the spotter's row of both tables (with roles null,
///      role(target) is k_flex, so every spot pays k_spot_other).
///   4. Flags, per FlagEvent in order. The event's flag is the lowest index i with
///      `spawn.team_id == flag_team` whose state matches (grabbed: `after` holder == agent;
///      captured/dropped/thrown: `before` holder == agent; returned: `after` k_home), else the
///      lowest index with that team; no such flag skips the event.
///      a. k_grabbed by agent g of a flag of another team: `lives[g].carried_flag = true`; the
///         run's carriers gain g (no repeat). If `before` had the flag k_home (a stand grab): the
///         run restarts (stand_grab_tick = current, carriers = {g}); g's grabs += 1; speed =
///         llround |g's after velocity| mm/s replaces fastest_grab when unset or larger and
///         slowest_grab when unset or smaller (tick, other 0); last_grab_by_team[team of g] and
///         last_grab_of_team[flag_team] = current. Spotting: every spotter in
///         `lives[g].spotters` whose team == flag_team and not in spotters_credited gets
///         spotted_carriers += 1 and is credited. A grab of a flag of g's own team (a return by
///         touch reports k_returned, not this) changes nothing.
///      a+. Stand grab points, on that stand grab by g (team T) of a flag of team U: credit(g,
///         rolePointsMilli(k_stand_grab, grabSpeedMultiplier(speedClassOf(speed)), role(g)) * p
///         / 100), where p = grabTimingPercent(current - (*in.grab_calls)[g]) when
///         `in.grab_calls` is set and holds g, else 100 (exact: every stand-grab credit is a
///         multiple of 90000). Then each `recent_kills` entry with current - tick <= k_grab_window:
///         killer_team == T and not credited_own_grab -> credit(killer,
///         rolePointsMilli(k_kill_around_own_grab, 1, killer_role)), credited_own_grab = true;
///         killer_team == U and not credited_enemy_grab
///         -> credit(killer, rolePointsMilli(k_kill_around_enemy_grab, 1, killer_role)),
///         credited_enemy_grab = true.
///      b. k_captured by agent c: with stand_grab_tick set, conversion = current -
///         stand_grab_tick (ns) replaces c's quickest_conversion when unset or smaller and
///         longest_conversion when unset or larger (tick, other 0); every carrier of the run
///         other than c whose team equals c's gets capture_assists += 1 and (4b+)
///         credit(carrier, k_base_actions[k_capture_assist] + rolePointsMilli(k_capture_assist, 1,
///         role(carrier))). The run is cleared, and c is no carrier any more: `last_carry[c]` is
///         erased, `lives[c].carried_flag` false and its `carrier_damagers` emptied.
///      c. k_returned: the run is cleared. k_dropped / k_thrown: nothing.
///      d. Passes, per event of flag i, after a-c: k_thrown by t sets `flag_throws[i] =
///         {t, current, in.after.flags[i].live.launches}`. A k_grabbed by g with origin k_air,
///         while `flag_throws[i]` is set, its `launches` equals `in.after.flags[i].live.launches`
///         (the same flight), and g is the thrower itself (a self pass: thrown up and caught, or
///         caught again after a respawn; the agent id survives death) or g and the thrower are on
///         the same team that is not team 0 (`teamOf` on `in.match`), is a completed pass: hang =
///         current - its tick (ns), which replaces the thrower's longest_pass when unset or larger
///         (tick = current, other = g). Every k_grabbed, k_returned, k_captured and k_dropped of
///         flag i then clears `flag_throws[i]` (a k_thrown sets it, as above).
///   4e. Denials, per FlagDenial d of `in.denials` in order: k_denial -> d.actor's
///      closest_flag_denial, k_clutch_return -> d.actor's closest_clutch_return; value =
///      d.margin in ns, tick = current, other = d.denied; it replaces the highlight when unset or
///      strictly smaller (an equal margin keeps the earlier one). Applies in every mode the fold
///      runs in, with or without `in.roles`.
///   5. Deaths, per DeathEvent (victim v, killer k). "Carrier" = `last_carry[v]` exists and
///      current - it <= k_carrier_window, read before this death erases `last_carry[v]`; the
///      counts and the points share it. "Carrier assisters" = `lives[v].carrier_damagers` other
///      than k and v.
///      a. Every agent in `lives[v].damagers` other than k and v: assists += 1. Carrier: every
///         carrier assister: carrier_assists += 1.
///      b. k an enemy of v (so never a self-kill): carrier -> k's carrier_kills += 1; v near a
///         flag of a team other than k's -> kills_near_enemy_flag += 1; v near k's team's flag ->
///         kills_near_own_flag += 1; last_grab_by_team[k's team] within k_grab_window
///         (current - it <= k_grab_window) -> kills_after_own_grab += 1; last_grab_of_team[k's
///         team] within it -> kills_after_enemy_grab += 1; `midair` set: the attributed
///         DamageEvent (the last of the tick on v with amount > 0) with a known round gives
///         distance = llround(|its position - muzzle|) mm, which replaces k's longest_midair_kill
///         when unset or larger (tick, other = v).
///      c. Death points, for the same enemy kills; "assisters" = `lives[v].damagers` other than k
///         and v: carrier -> credit(k, k_base_actions[k_carrier_kill]) and each carrier assister
///         credit(a, k_base_actions[k_carrier_assist]); v near a flag of a team other than k's ->
///         credit(k, rolePointsMilli(k_kill_near_enemy_flag, 1, role(k))); v near k's team's flag
///         -> credit(k, rolePointsMilli(k_kill_near_own_flag, 1, role(k))); role(v) == k_defense
///         -> credit(k, rolePointsMilli(k_kill_enemy_defense, 1, role(k))); role(v) == k_offense
///         -> credit(k, rolePointsMilli(k_kill_enemy_offense, 1, role(k))); role(v) == k_capper
///         -> credit(k, rolePointsMilli(k_kill_enemy_capper, 1, role(k))) and each assister
///         credit(a, rolePointsMilli(k_assist_enemy_capper, 1, role(a))); the after-grab windows
///         of 5b -> credit(k, rolePointsMilli(k_kill_around_own_grab, 1, role(k))) and credit(k,
///         rolePointsMilli(k_kill_around_enemy_grab, 1, role(k))) respectively. The kill is then
///         appended to `recent_kills` with killer_role = role(k) and each credited_* flag set
///         when its after-window applied. A grab and a kill on the same tick: step 4 runs first,
///         so 5c's after-window credits that kill, never twice.
///   6. Memory pruning: `rounds` entries whose id is not in `in.after.projectiles`; `lives`
///      entries whose agent is not in `in.after.agents` (a death or a removed body ends the
///      life); `flag_runs` and `flag_throws` resized to `in.after.flags.size()` (new entries
///      empty); empty damage windows; `recent_kills` entries with current - tick > k_grab_window
///      and `last_carry` entries with current - tick > k_carrier_window.
///   Deterministic (ordered containers only).
void foldMatchStatsStep(MatchStatsTracker& tracker, StatsStepInputs const& in);

/// \brief Adds `from` into `into`: every count adds (extra_points_milli included); each
///   StatHighlight keeps the better one (larger for fastest_grab, longest_conversion,
///   longest_pass, longest_midair_hit, longest_midair_kill, best_damage_window; smaller for
///   slowest_grab, quickest_conversion, closest_flag_denial, closest_clutch_return; an unset one
///   never wins; equal values keep `into`'s); accuracy adds per weapon. Pure.
void foldMatchStatsRow(MatchStatsRow& into, MatchStatsRow const& from);

/// \brief Empties `table` (base and rows).
void resetMatchStatsTable(MatchStatsTable& table);

/// \brief Empties the life records (`lives`: damagers, spotters, carried flag), every damage
///   window, the grab ticks (`last_grab_by_team`, `last_grab_of_team`) and every remembered flag
///   throw (each `flag_throws` entry reset to empty), and empties last_carry and recent_kills;
///   rounds and flag runs are kept. GameServer calls it whenever a live phase begins, so nothing
///   done or suffered outside a folded phase credits anyone later.
void clearStatsLivesAndWindows(StatsMemory& memory);

/// \brief Who a summary row is: name, team, presence and role (GameServer::nameOf, teamOf,
///   isPresent, agentRole with k_flex for none).
struct RowIdentity {
    std::string name;
    std::uint8_t team_id = 0;
    bool present = true;
    PlayerRole role = PlayerRole::k_flex;
};

/// \brief A table as summary rows: one per agent id that has a base or a stats row, `base` and
///   `stats` from the table (default when only one exists), name, team, presence and role from
///   `identities` (an id missing there reads as RowIdentity{}, so role k_flex); ordered present
///   rows first, then by agent id ascending; at most `max_rows` rows (the rest dropped from the
///   end). Pure.
[[nodiscard]] std::vector<SummaryRow> buildSummaryRows(
    MatchStatsTable const& table, std::size_t max_rows,
    std::map<std::uint64_t, RowIdentity> const& identities);

}  // namespace unbound
