/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/match_stats.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "src/unbound/rules/enemy.hpp"
#include "src/unbound/rules/grab_timing.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/rules/speed_class.hpp"
#include "src/unbound/rules/stats.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"

namespace unbound {

namespace {

/// \brief Both tables of a tracker, the order every rule updates them in.
std::array<MatchStatsTable*, 2> tablesOf(MatchStatsTracker& tracker) {
    return {&tracker.match, &tracker.map};
}

/// \brief role(id) of foldMatchStatsStep: `id`'s entry of `in.roles`, k_flex when missing or
///   when `in.roles` is null.
PlayerRole roleOf(StatsStepInputs const& in, std::uint64_t id) {
    if (in.roles == nullptr) return PlayerRole::k_flex;
    auto const found = in.roles->find(id);
    return found == in.roles->end() ? PlayerRole::k_flex : found->second;
}

/// \brief credit(id, milli) of foldMatchStatsStep: adds `milli` to `id`'s extra_points_milli in
///   both tables; nothing when `in.roles` is null or `milli` is 0.
void credit(MatchStatsTracker& tracker, StatsStepInputs const& in, std::uint64_t id,
            std::int64_t milli) {
    if (in.roles == nullptr || milli == 0) return;
    for (MatchStatsTable* table : tablesOf(tracker)) table->rows[id].extra_points_milli += milli;
}

/// \brief Step 0b of foldMatchStatsStep: remembers who holds an enemy flag in `world` now (never a
///   zone flag).
void foldCarry(StatsMemory& memory, StatsStepInputs const& in, WorldState const& world,
               TickPoint now) {
    for (FlagState const& flag : world.flags) {
        if (isZoneFlag(flag) || flag.live.phase != FlagPhase::k_carried) continue;
        if (flag.spawn.team_id == teamOf(in.match, flag.live.holder)) continue;
        memory.last_carry[flag.live.holder] = now;
    }
}

/// \brief The agent with `id` in `world`, or empty.
std::optional<std::reference_wrapper<PlayerState const>> findAgent(WorldState const& world,
                                                                   std::uint64_t id) {
    auto const it = std::ranges::find(
        world.agents, id, [](PlayerState const& agent) { return agent.spawn.agent_id; });
    if (it == world.agents.end()) return std::nullopt;
    return std::cref(*it);
}

/// \brief The agent with `id` in `first`, else in `second`, else empty.
std::optional<std::reference_wrapper<PlayerState const>> findAgentIn(WorldState const& first,
                                                                     WorldState const& second,
                                                                     std::uint64_t id) {
    auto agent = findAgent(first, id);
    return agent.has_value() ? agent : findAgent(second, id);
}

/// \brief `id`'s position from `in.before`, else from `in.after`, else empty.
std::optional<Vec3Point<ExactLength>> positionOf(StatsStepInputs const& in, std::uint64_t id) {
    auto const agent = findAgentIn(in.before, in.after, id);
    if (!agent.has_value()) return std::nullopt;
    return agent->get().live.body.position;
}

/// \brief The 3D distance between two points in mm, as a double.
double distanceMm(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    auto const d = a - b;
    auto const x = static_cast<double>(d.x.numerical_value_in(mm));
    auto const y = static_cast<double>(d.y.numerical_value_in(mm));
    auto const z = static_cast<double>(d.z.numerical_value_in(mm));
    return std::sqrt((x * x) + (y * y) + (z * z));
}

/// \brief Whether `position` is within k_near_flag_radius of some flag of `in.before`, zone
///   flags left out, that `team_matches` accepts by its team id.
template <typename TeamPredicate>
bool nearFlag(StatsStepInputs const& in, Vec3Point<ExactLength> const& position,
              TeamPredicate team_matches) {
    double const radius = k_near_flag_radius.numerical_value_in(mm);
    return std::ranges::any_of(in.before.flags, [&](FlagState const& flag) {
        return !isZoneFlag(flag) && team_matches(flag.spawn.team_id) &&
               distanceMm(position, flag.live.position) <= radius;
    });
}

/// \brief Whether `position` is near a flag of `team` (`in.before`).
bool nearTeamFlag(StatsStepInputs const& in, Vec3Point<ExactLength> const& position,
                  std::uint8_t team) {
    return nearFlag(in, position, [team](std::uint8_t flag_team) { return flag_team == team; });
}

/// \brief Replaces `highlight` with the sample when it is unset or `value` is larger.
void keepLarger(StatHighlight& highlight, std::int64_t value, TickPoint tick, std::uint64_t other) {
    if (!highlight.set || value > highlight.value) highlight = {value, tick, other, true};
}

/// \brief Replaces `highlight` with the sample when it is unset or `value` is smaller.
void keepSmaller(StatHighlight& highlight, std::int64_t value, TickPoint tick,
                 std::uint64_t other) {
    if (!highlight.set || value < highlight.value) highlight = {value, tick, other, true};
}

/// \brief `into` takes `from` when `from` is set and `into` is unset or `from` is strictly
///   better (larger when `larger`, else smaller).
void mergeHighlight(StatHighlight& into, StatHighlight const& from, bool larger) {
    if (!from.set) return;
    if (!into.set || (larger ? from.value > into.value : from.value < into.value)) into = from;
}

/// \brief The index of the flag a FlagEvent without a zone names (see foldMatchStatsStep step 4),
/// or
///   empty; never a zone flag.
std::optional<std::size_t> flagIndexOf(StatsStepInputs const& in, FlagEvent const& event) {
    std::optional<std::size_t> fallback;
    std::size_t const count = std::min(in.before.flags.size(), in.after.flags.size());
    for (std::size_t i = 0; i < count; ++i) {
        FlagState const& before = in.before.flags[i];
        FlagState const& after = in.after.flags[i];
        if (isZoneFlag(after) || after.spawn.team_id != event.flag_team) continue;
        if (!fallback.has_value()) fallback = i;
        bool matches = false;
        switch (event.kind) {
            case FlagEventKind::k_grabbed:
                matches =
                    after.live.phase == FlagPhase::k_carried && after.live.holder == event.agent;
                break;
            case FlagEventKind::k_captured:
            case FlagEventKind::k_dropped:
            case FlagEventKind::k_thrown:
                matches =
                    before.live.phase == FlagPhase::k_carried && before.live.holder == event.agent;
                break;
            case FlagEventKind::k_returned:
                matches = after.live.phase == FlagPhase::k_home;
                break;
        }
        if (matches) return i;
    }
    return fallback;
}

/// \brief The rounded midair distance in mm from `round`'s muzzle to `position`.
std::int64_t midairDistance(RoundOrigin const& round, Vec3Point<ExactLength> const& position) {
    return std::llround(distanceMm(position, round.muzzle));
}

/// \brief Step 2 of foldMatchStatsStep: every damage event.
void foldDamage(MatchStatsTracker& tracker, StatsStepInputs const& in, TickPoint now) {
    StatsMemory& memory = tracker.memory;
    std::map<std::uint64_t, bool> carried_before;
    for (auto const& [id, life] : memory.lives) carried_before[id] = life.carried_flag;
    std::set<std::uint64_t> sampled;
    for (DamageEvent const& event : in.events.damage) {
        if (event.amount <= 0 || !isEnemy(in.match, event.source_owner, event.target_agent)) {
            continue;
        }
        LifeRecord& life = memory.lives[event.target_agent];
        life.damagers.insert(event.source_owner);
        auto const carried = carried_before.find(event.target_agent);
        if (carried != carried_before.end() && carried->second) {
            life.carrier_damagers.insert(event.source_owner);
        }
        auto const round = event.projectile_id != 0 ? memory.rounds.find(event.projectile_id)
                                                    : memory.rounds.end();
        bool const known = round != memory.rounds.end();
        if (known && !round->second.hit_counted && countsForAccuracy(round->second.weapon)) {
            round->second.hit_counted = true;
            for (MatchStatsTable* table : tablesOf(tracker)) {
                table->rows[round->second.owner].accuracy[round->second.weapon].hit += 1;
            }
        }
        std::optional<Vec3Point<ExactLength>> const target_position =
            positionOf(in, event.target_agent);
        if (target_position.has_value()) {
            bool const defense =
                nearTeamFlag(in, *target_position, teamOf(in.match, event.target_agent));
            bool const offense =
                nearTeamFlag(in, *target_position, teamOf(in.match, event.source_owner));
            for (MatchStatsTable* table : tablesOf(tracker)) {
                MatchStatsRow& row = table->rows[event.source_owner];
                if (defense) row.damage_on_defense += event.amount;
                if (offense) row.damage_on_offense += event.amount;
            }
            PlayerRole const role = roleOf(in, event.source_owner);
            if (defense) {
                credit(tracker, in, event.source_owner,
                       rolePointsMilli(RoleAction::k_damage_near_enemy_flag, event.amount, role));
            }
            if (offense) {
                credit(tracker, in, event.source_owner,
                       rolePointsMilli(RoleAction::k_damage_near_own_flag, event.amount, role));
            }
        }
        if (event.midair && known) {
            std::int64_t const distance = midairDistance(round->second, event.position);
            for (MatchStatsTable* table : tablesOf(tracker)) {
                keepLarger(table->rows[event.source_owner].longest_midair_hit, distance, now,
                           event.target_agent);
            }
        }
        memory.damage_windows[event.source_owner].push_back({now, event.amount});
        sampled.insert(event.source_owner);
    }
    for (std::uint64_t const attacker : sampled) {
        std::deque<DamageSample>& window = memory.damage_windows[attacker];
        while (!window.empty() && window.front().tick <= now - k_damage_window) window.pop_front();
        std::int64_t sum = 0;
        for (DamageSample const& sample : window) sum += sample.amount;
        for (MatchStatsTable* table : tablesOf(tracker)) {
            keepLarger(table->rows[attacker].best_damage_window, sum, now, 0);
        }
    }
}

/// \brief Step 3 of foldMatchStatsStep: marker-turret and wrist-laser marks.
void foldSpotting(StatsMemory& memory, StatsStepInputs const& in) {
    for (DeployableState const& deployable : in.after.deployables) {
        if (!deployable.live.marked_agent.has_value()) continue;
        std::uint64_t const marked = *deployable.live.marked_agent;
        if (!isEnemy(in.match, deployable.spawn.owner, marked)) continue;
        memory.lives[marked].spotters.insert(deployable.spawn.owner);
    }
    for (PlayerState const& agent : in.after.agents) {
        if (!agent.live.look.laser_mark.has_value()) continue;
        std::uint64_t const marked = *agent.live.look.laser_mark;
        if (!isEnemy(in.match, agent.spawn.agent_id, marked)) continue;
        memory.lives[marked].spotters.insert(agent.spawn.agent_id);
    }
}

/// \brief Step 4a of foldMatchStatsStep: a grab of flag `index`.
void foldGrab(MatchStatsTracker& tracker, StatsStepInputs const& in, FlagEvent const& event,
              std::size_t index, TickPoint now) {
    StatsMemory& memory = tracker.memory;
    std::uint64_t const grabber = event.agent;
    std::uint8_t const grabber_team = teamOf(in.match, grabber);
    if (grabber_team == event.flag_team) return;
    LifeRecord& life = memory.lives[grabber];
    life.carried_flag = true;
    FlagRun& run = memory.flag_runs[index];
    if (in.before.flags[index].live.phase != FlagPhase::k_home) {
        if (std::ranges::find(run.carriers, grabber) == run.carriers.end()) {
            run.carriers.push_back(grabber);
        }
        return;
    }
    run.stand_grab_tick = now;
    run.carriers = {grabber};
    auto const agent = findAgentIn(in.after, in.before, grabber);
    std::int64_t speed = 0;
    if (agent.has_value()) {
        auto const& v = agent->get().live.body.velocity;
        auto const x = static_cast<double>(v.x.numerical_value_in(mm / s));
        auto const y = static_cast<double>(v.y.numerical_value_in(mm / s));
        auto const z = static_cast<double>(v.z.numerical_value_in(mm / s));
        speed = std::llround(std::sqrt((x * x) + (y * y) + (z * z)));
    }
    for (MatchStatsTable* table : tablesOf(tracker)) {
        MatchStatsRow& row = table->rows[grabber];
        row.grabs += 1;
        keepLarger(row.fastest_grab, speed, now, 0);
        keepSmaller(row.slowest_grab, speed, now, 0);
    }
    std::int64_t percent = 100;
    if (in.grab_calls != nullptr) {
        auto const call = in.grab_calls->find(grabber);
        if (call != in.grab_calls->end()) percent = grabTimingPercent(now - call->second);
    }
    credit(tracker, in, grabber,
           rolePointsMilli(RoleAction::k_stand_grab, grabSpeedMultiplier(speedClassOf(speed)),
                           roleOf(in, grabber)) *
               percent / 100);
    for (KillRecord& kill : memory.recent_kills) {
        if (now - kill.tick > k_grab_window) continue;
        if (kill.killer_team == grabber_team && !kill.credited_own_grab) {
            credit(tracker, in, kill.killer,
                   rolePointsMilli(RoleAction::k_kill_around_own_grab, 1, kill.killer_role));
            kill.credited_own_grab = true;
        }
        if (kill.killer_team == event.flag_team && !kill.credited_enemy_grab) {
            credit(tracker, in, kill.killer,
                   rolePointsMilli(RoleAction::k_kill_around_enemy_grab, 1, kill.killer_role));
            kill.credited_enemy_grab = true;
        }
    }
    if (grabber_team < memory.last_grab_by_team.size()) {
        memory.last_grab_by_team[grabber_team] = now;
    }
    if (event.flag_team < memory.last_grab_of_team.size()) {
        memory.last_grab_of_team[event.flag_team] = now;
    }
    for (std::uint64_t const spotter : life.spotters) {
        if (teamOf(in.match, spotter) != event.flag_team) continue;
        if (!life.spotters_credited.insert(spotter).second) continue;
        for (MatchStatsTable* table : tablesOf(tracker)) {
            table->rows[spotter].spotted_carriers += 1;
        }
    }
}

/// \brief Step 4b of foldMatchStatsStep: a capture of flag `index`.
void foldCapture(MatchStatsTracker& tracker, StatsStepInputs const& in, FlagEvent const& event,
                 std::size_t index, TickPoint now) {
    FlagRun& run = tracker.memory.flag_runs[index];
    std::uint64_t const capturer = event.agent;
    if (run.stand_grab_tick.has_value()) {
        std::int64_t const conversion = (now - *run.stand_grab_tick).numerical_value_in(ns);
        for (MatchStatsTable* table : tablesOf(tracker)) {
            MatchStatsRow& row = table->rows[capturer];
            keepSmaller(row.quickest_conversion, conversion, now, 0);
            keepLarger(row.longest_conversion, conversion, now, 0);
        }
    }
    std::uint8_t const capturer_team = teamOf(in.match, capturer);
    for (std::uint64_t const carrier : run.carriers) {
        if (carrier == capturer || teamOf(in.match, carrier) != capturer_team) continue;
        for (MatchStatsTable* table : tablesOf(tracker)) {
            table->rows[carrier].capture_assists += 1;
        }
        credit(tracker, in, carrier,
               k_base_actions[static_cast<std::size_t>(BaseAction::k_capture_assist)] +
                   rolePointsMilli(RoleAction::k_capture_assist, 1, roleOf(in, carrier)));
    }
    run = FlagRun{};
    tracker.memory.last_carry.erase(capturer);
    if (auto const life = tracker.memory.lives.find(capturer); life != tracker.memory.lives.end()) {
        life->second.carried_flag = false;
        life->second.carrier_damagers.clear();
    }
}

/// \brief Step 4d of foldMatchStatsStep: a throw, a catch or a clearing event of flag `index`.
void foldPass(MatchStatsTracker& tracker, StatsStepInputs const& in, FlagEvent const& event,
              std::size_t index, TickPoint now) {
    std::optional<FlagThrow>& last = tracker.memory.flag_throws[index];
    std::uint32_t const launches = in.after.flags[index].live.launches;
    if (event.kind == FlagEventKind::k_thrown) {
        last = FlagThrow{event.agent, now, launches};
        return;
    }
    if (event.kind == FlagEventKind::k_grabbed && event.origin == FlagEventOrigin::k_air &&
        last.has_value() && last->launches == launches) {
        std::uint64_t const thrower = last->thrower;
        std::uint8_t const team = teamOf(in.match, thrower);
        if (event.agent == thrower || (team != 0 && teamOf(in.match, event.agent) == team)) {
            std::int64_t const hang = (now - last->tick).numerical_value_in(ns);
            for (MatchStatsTable* table : tablesOf(tracker)) {
                keepLarger(table->rows[thrower].longest_pass, hang, now, event.agent);
            }
        }
    }
    last.reset();
}

/// \brief Step 4 of foldMatchStatsStep: every flag event of a flag that captures no zone.
void foldFlags(MatchStatsTracker& tracker, StatsStepInputs const& in, TickPoint now) {
    for (FlagEvent const& event : in.events.flags) {
        if (event.zone_index != k_flag_no_zone) continue;
        std::optional<std::size_t> const index = flagIndexOf(in, event);
        if (!index.has_value()) continue;
        if (tracker.memory.flag_runs.size() <= *index) tracker.memory.flag_runs.resize(*index + 1);
        if (tracker.memory.flag_throws.size() <= *index) {
            tracker.memory.flag_throws.resize(*index + 1);
        }
        switch (event.kind) {
            case FlagEventKind::k_grabbed:
                foldGrab(tracker, in, event, *index, now);
                break;
            case FlagEventKind::k_captured:
                foldCapture(tracker, in, event, *index, now);
                break;
            case FlagEventKind::k_returned:
                tracker.memory.flag_runs[*index] = FlagRun{};
                break;
            case FlagEventKind::k_dropped:
            case FlagEventKind::k_thrown:
                break;
        }
        foldPass(tracker, in, event, *index, now);
    }
}

/// \brief Step 4e of foldMatchStatsStep: every flag denial and clutch return of the step.
void foldDenials(MatchStatsTracker& tracker, StatsStepInputs const& in, TickPoint now) {
    for (FlagDenial const& denial : in.denials) {
        std::int64_t const margin = denial.margin.numerical_value_in(ns);
        for (MatchStatsTable* table : tablesOf(tracker)) {
            MatchStatsRow& row = table->rows[denial.actor];
            StatHighlight& highlight = denial.kind == FlagDenialKind::k_denial
                                           ? row.closest_flag_denial
                                           : row.closest_clutch_return;
            keepSmaller(highlight, margin, now, denial.denied);
        }
    }
}

/// \brief Whether `grab` is set and `now - grab <= k_grab_window`.
bool withinGrabWindow(std::optional<TickPoint> const& grab, TickPoint now) {
    return grab.has_value() && now - *grab <= k_grab_window;
}

/// \brief Whether `victim` counts as a flag carrier at `now`: `last_carry[victim]` exists and
///   lies within k_carrier_window. The one carrier test of step 5.
bool countsAsCarrier(StatsMemory const& memory, std::uint64_t victim, TickPoint now) {
    auto const carry = memory.last_carry.find(victim);
    return carry != memory.last_carry.end() && now - carry->second <= k_carrier_window;
}

/// \brief The carrier assisters of `victim`'s death: `carrier_damagers` other than killer and
///   victim.
std::vector<std::uint64_t> carrierAssisters(LifeRecord const& life, std::uint64_t killer,
                                            std::uint64_t victim) {
    std::vector<std::uint64_t> out;
    for (std::uint64_t const damager : life.carrier_damagers) {
        if (damager != killer && damager != victim) out.push_back(damager);
    }
    return out;
}

/// \brief Step 5c of foldMatchStatsStep: the points of one enemy kill, then its recent_kills
///   entry. `carrier` is step 5's carrier test, `life` the victim's life record; the flags are
///   5b's near-flag and after-grab tests for this kill.
void foldDeathPoints(MatchStatsTracker& tracker, StatsStepInputs const& in, DeathEvent const& death,
                     LifeRecord const& life, TickPoint now, bool carrier, bool near_enemy,
                     bool near_own, bool after_own, bool after_enemy) {
    StatsMemory& memory = tracker.memory;
    std::uint64_t const victim = death.victim;
    std::uint64_t const killer = death.killer;
    PlayerRole const killer_role = roleOf(in, killer);
    PlayerRole const victim_role = roleOf(in, victim);
    std::vector<std::uint64_t> assisters;
    for (std::uint64_t const damager : life.damagers) {
        if (damager != killer && damager != victim) assisters.push_back(damager);
    }
    if (carrier) {
        credit(tracker, in, killer,
               k_base_actions[static_cast<std::size_t>(BaseAction::k_carrier_kill)]);
        for (std::uint64_t const assister : carrierAssisters(life, killer, victim)) {
            credit(tracker, in, assister,
                   k_base_actions[static_cast<std::size_t>(BaseAction::k_carrier_assist)]);
        }
    }
    auto const credit_killer = [&](RoleAction action) {
        credit(tracker, in, killer, rolePointsMilli(action, 1, killer_role));
    };
    if (near_enemy) credit_killer(RoleAction::k_kill_near_enemy_flag);
    if (near_own) credit_killer(RoleAction::k_kill_near_own_flag);
    if (victim_role == PlayerRole::k_defense) credit_killer(RoleAction::k_kill_enemy_defense);
    if (victim_role == PlayerRole::k_offense) credit_killer(RoleAction::k_kill_enemy_offense);
    if (victim_role == PlayerRole::k_capper) {
        credit_killer(RoleAction::k_kill_enemy_capper);
        for (std::uint64_t const assister : assisters) {
            credit(tracker, in, assister,
                   rolePointsMilli(RoleAction::k_assist_enemy_capper, 1, roleOf(in, assister)));
        }
    }
    if (after_own) credit_killer(RoleAction::k_kill_around_own_grab);
    if (after_enemy) credit_killer(RoleAction::k_kill_around_enemy_grab);
    memory.recent_kills.push_back(
        KillRecord{now, killer, teamOf(in.match, killer), killer_role, after_own, after_enemy});
}

/// \brief Step 3b of foldMatchStatsStep: the points of this step's spots.
void foldSpotPoints(MatchStatsTracker& tracker, StatsStepInputs const& in) {
    for (Spot const& spot : in.spots) {
        BaseAction const action = roleOf(in, spot.target) == PlayerRole::k_capper
                                      ? BaseAction::k_spot_capper
                                      : BaseAction::k_spot_other;
        std::int64_t const milli = k_base_actions[static_cast<std::size_t>(action)];
        if (milli == 0) continue;
        for (MatchStatsTable* table : tablesOf(tracker)) {
            table->rows[spot.spotter].extra_points_milli += milli;
        }
    }
}

/// \brief Step 5 of foldMatchStatsStep: every death.
void foldDeaths(MatchStatsTracker& tracker, StatsStepInputs const& in, TickPoint now) {
    StatsMemory& memory = tracker.memory;
    for (DeathEvent const& death : in.events.deaths) {
        std::uint64_t const victim = death.victim;
        std::uint64_t const killer = death.killer;
        LifeRecord const life = memory.lives[victim];
        bool const carrier = countsAsCarrier(memory, victim, now);
        memory.last_carry.erase(victim);
        for (std::uint64_t const damager : life.damagers) {
            if (damager == killer || damager == victim) continue;
            for (MatchStatsTable* table : tablesOf(tracker)) table->rows[damager].assists += 1;
        }
        if (carrier) {
            for (std::uint64_t const damager : carrierAssisters(life, killer, victim)) {
                for (MatchStatsTable* table : tablesOf(tracker)) {
                    table->rows[damager].carrier_assists += 1;
                }
            }
        }
        if (!isEnemy(in.match, killer, victim)) continue;
        std::uint8_t const killer_team = teamOf(in.match, killer);
        std::optional<Vec3Point<ExactLength>> const position = positionOf(in, victim);
        bool const near_enemy =
            position.has_value() && nearFlag(in, *position, [killer_team](std::uint8_t team) {
                return team != killer_team;
            });
        bool const near_own = position.has_value() && nearTeamFlag(in, *position, killer_team);
        bool const after_own = killer_team < memory.last_grab_by_team.size() &&
                               withinGrabWindow(memory.last_grab_by_team[killer_team], now);
        bool const after_enemy = killer_team < memory.last_grab_of_team.size() &&
                                 withinGrabWindow(memory.last_grab_of_team[killer_team], now);
        std::optional<std::int64_t> midair_distance;
        if (death.midair) {
            auto const attributed =
                std::ranges::find_if(in.events.damage.rbegin(), in.events.damage.rend(),
                                     [victim](DamageEvent const& event) {
                                         return event.target_agent == victim && event.amount > 0;
                                     });
            if (attributed != in.events.damage.rend() && attributed->projectile_id != 0) {
                auto const round = memory.rounds.find(attributed->projectile_id);
                if (round != memory.rounds.end()) {
                    midair_distance = midairDistance(round->second, attributed->position);
                }
            }
        }
        for (MatchStatsTable* table : tablesOf(tracker)) {
            MatchStatsRow& row = table->rows[killer];
            if (carrier) row.carrier_kills += 1;
            if (near_enemy) row.kills_near_enemy_flag += 1;
            if (near_own) row.kills_near_own_flag += 1;
            if (after_own) row.kills_after_own_grab += 1;
            if (after_enemy) row.kills_after_enemy_grab += 1;
            if (midair_distance.has_value()) {
                keepLarger(row.longest_midair_kill, *midair_distance, now, victim);
            }
        }
        foldDeathPoints(tracker, in, death, life, now, carrier, near_enemy, near_own, after_own,
                        after_enemy);
    }
}

/// \brief Step 6 of foldMatchStatsStep: forgets what `in.after` no longer holds.
void pruneMemory(StatsMemory& memory, StatsStepInputs const& in) {
    std::set<std::uint64_t> projectiles;
    for (ProjectileState const& projectile : in.after.projectiles) {
        projectiles.insert(projectile.spawn.id);
    }
    std::erase_if(memory.rounds,
                  [&](auto const& entry) { return !projectiles.contains(entry.first); });
    std::erase_if(memory.lives,
                  [&](auto const& entry) { return !findAgent(in.after, entry.first).has_value(); });
    memory.flag_runs.resize(in.after.flags.size());
    memory.flag_throws.resize(in.after.flags.size());
    std::erase_if(memory.damage_windows, [](auto const& entry) { return entry.second.empty(); });
    TickPoint const now = in.after.tick;
    std::erase_if(memory.recent_kills,
                  [now](KillRecord const& kill) { return now - kill.tick > k_grab_window; });
    std::erase_if(memory.last_carry,
                  [now](auto const& entry) { return now - entry.second > k_carrier_window; });
}

}  // namespace

bool countsForAccuracy(weapon::WeaponType weapon) {
    auto const& row = weapon::describe(weapon);
    if (row.category == weapon::WeaponCategoryType::k_melee) return false;
    switch (row.projectile) {
        case weapon::ProjectileType::k_none:
        case weapon::ProjectileType::k_grapple_hook:
        case weapon::ProjectileType::k_flag:
        case weapon::ProjectileType::k_mine:
        case weapon::ProjectileType::k_shockwave:
            return false;
        default:
            break;
    }
    return row.payload != weapon::PayloadType::k_rubber &&
           row.payload != weapon::PayloadType::k_deployable_protector &&
           row.payload != weapon::PayloadType::k_deployable_marker;
}

void foldMatchStatsStep(MatchStatsTracker& tracker, StatsStepInputs const& in) {
    TickPoint const now = in.after.tick;
    for (MatchStatsTable* table : tablesOf(tracker)) {
        foldStepStats(table->base, in.events, in.after.agents);
    }
    if (tracker.memory.flag_runs.size() < in.after.flags.size()) {
        tracker.memory.flag_runs.resize(in.after.flags.size());
    }
    if (tracker.memory.flag_throws.size() < in.after.flags.size()) {
        tracker.memory.flag_throws.resize(in.after.flags.size());
    }
    foldCarry(tracker.memory, in, in.before, now);
    foldCarry(tracker.memory, in, in.after, now);
    for (FireEvent const& fire : in.events.fires) {
        tracker.memory.rounds[fire.projectile_id] =
            RoundOrigin{fire.owner, fire.weapon, fire.position, false};
        if (!countsForAccuracy(fire.weapon)) continue;
        for (MatchStatsTable* table : tablesOf(tracker)) {
            table->rows[fire.owner].accuracy[fire.weapon].fired += 1;
        }
    }
    foldDamage(tracker, in, now);
    foldSpotting(tracker.memory, in);
    foldSpotPoints(tracker, in);
    foldFlags(tracker, in, now);
    foldDenials(tracker, in, now);
    foldDeaths(tracker, in, now);
    pruneMemory(tracker.memory, in);
}

void foldMatchStatsRow(MatchStatsRow& into, MatchStatsRow const& from) {
    into.assists += from.assists;
    into.grabs += from.grabs;
    into.capture_assists += from.capture_assists;
    into.carrier_kills += from.carrier_kills;
    into.carrier_assists += from.carrier_assists;
    into.spotted_carriers += from.spotted_carriers;
    into.damage_on_defense += from.damage_on_defense;
    into.damage_on_offense += from.damage_on_offense;
    into.kills_near_enemy_flag += from.kills_near_enemy_flag;
    into.kills_near_own_flag += from.kills_near_own_flag;
    into.kills_after_own_grab += from.kills_after_own_grab;
    into.kills_after_enemy_grab += from.kills_after_enemy_grab;
    into.extra_points_milli += from.extra_points_milli;
    mergeHighlight(into.fastest_grab, from.fastest_grab, true);
    mergeHighlight(into.slowest_grab, from.slowest_grab, false);
    mergeHighlight(into.quickest_conversion, from.quickest_conversion, false);
    mergeHighlight(into.longest_conversion, from.longest_conversion, true);
    mergeHighlight(into.longest_pass, from.longest_pass, true);
    mergeHighlight(into.longest_midair_hit, from.longest_midair_hit, true);
    mergeHighlight(into.longest_midair_kill, from.longest_midair_kill, true);
    mergeHighlight(into.best_damage_window, from.best_damage_window, true);
    mergeHighlight(into.closest_flag_denial, from.closest_flag_denial, false);
    mergeHighlight(into.closest_clutch_return, from.closest_clutch_return, false);
    for (auto const& [weapon, accuracy] : from.accuracy) {
        WeaponAccuracy& target = into.accuracy[weapon];
        target.fired += accuracy.fired;
        target.hit += accuracy.hit;
    }
}

void resetMatchStatsTable(MatchStatsTable& table) {
    table.base.clear();
    table.rows.clear();
}

void clearStatsLivesAndWindows(StatsMemory& memory) {
    memory.lives.clear();
    memory.damage_windows.clear();
    memory.last_grab_by_team.fill(std::nullopt);
    memory.last_grab_of_team.fill(std::nullopt);
    std::ranges::fill(memory.flag_throws, std::nullopt);
    memory.last_carry.clear();
    memory.recent_kills.clear();
}

std::vector<SummaryRow> buildSummaryRows(MatchStatsTable const& table, std::size_t max_rows,
                                         std::map<std::uint64_t, RowIdentity> const& identities) {
    std::set<std::uint64_t> ids;
    for (auto const& [id, stats] : table.base) ids.insert(id);
    for (auto const& [id, row] : table.rows) ids.insert(id);
    std::vector<SummaryRow> rows;
    rows.reserve(ids.size());
    for (std::uint64_t const id : ids) {
        SummaryRow row;
        row.agent_id = id;
        if (auto const base = table.base.find(id); base != table.base.end())
            row.base = base->second;
        if (auto const stats = table.rows.find(id); stats != table.rows.end()) {
            row.stats = stats->second;
        }
        RowIdentity identity;
        if (auto const found = identities.find(id); found != identities.end()) {
            identity = found->second;
        }
        row.name = std::move(identity.name);
        row.team_id = identity.team_id;
        row.present = identity.present;
        row.role = identity.role;
        rows.push_back(std::move(row));
    }
    std::ranges::stable_sort(
        rows, [](SummaryRow const& a, SummaryRow const& b) { return a.present && !b.present; });
    if (rows.size() > max_rows) rows.resize(max_rows);
    return rows;
}

}  // namespace unbound
