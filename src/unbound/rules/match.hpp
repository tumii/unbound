/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "src/unbound/rules/event_distances.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief World edit: take the agent's body out of the world, with its buffered inputs and queued
///   actions (GameServer's removeBody). No body is a no-op.
struct RemoveBody {
    std::uint64_t agent_id = 0;
    [[nodiscard]] bool operator==(RemoveBody const&) const = default;
};
/// \brief World edit: set the body's `spawn.team_id` (no body is a no-op).
struct SetBodyTeam {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    [[nodiscard]] bool operator==(SetBodyTeam const&) const = default;
};
/// \brief World edit: erase every pouch record and refill every live non-flag arm pouch (the
///   round or match boundary pouch reset, see GameServer::carriedPouchFor).
struct RefillPouches {
    [[nodiscard]] bool operator==(RefillPouches const&) const = default;
};
/// \brief World edit: flags back to the map's own stands (initialFlags), and every agent whose
///   arm item is ArmItem::k_flag lets go of it: arm item = armItemForWeapon(its arm weapon),
///   items_ready 0, refill_remaining_ns 0 (what a capture or drop does to the carrier). The
///   match always follows it with RefillPouches in the same edit list.
struct ResetFlags {
    [[nodiscard]] bool operator==(ResetFlags const&) const = default;
};
/// \brief World edit: every deployable removed, without events.
struct ClearDeployables {
    [[nodiscard]] bool operator==(ClearDeployables const&) const = default;
};
/// \brief World edit: add `state` to the world under GameServer::addDeployable's contract.
struct AddDeployable {
    DeployableState state;
};
/// \brief World edit: the session rules the sim reads from the match (`SessionRules`'s
///   friendly_fire and flag_return_ns).
struct SetMatchSessionRules {
    bool friendly_fire = false;
    NanosecondI64 flag_return_ns{};
    [[nodiscard]] bool operator==(SetMatchSessionRules const&) const = default;
};
/// \brief World edit: lower the body's armor by `armor` (> 0), floored at 0; no body is a no-op.
/// \detail A body left at 0 armor dies on the next world step through the ordinary death path
///   (a DeathEvent with killer == victim), as GameServer::killAgent's does. Shield, energy and
///   damage stamps are untouched; armor_damage_reduction does not apply.
struct DrainArmor {
    std::uint64_t agent_id = 0;
    std::int32_t armor = 0;
    [[nodiscard]] bool operator==(DrainArmor const&) const = default;
};
/// \brief A change to the world the match asks for; the server applies a list of them in order.
using WorldEdit = std::variant<RemoveBody, SetBodyTeam, RefillPouches, ResetFlags, ClearDeployables,
                               AddDeployable, SetMatchSessionRules, DrainArmor>;

/// \brief Match action: replace the mode rules (mode preset plus config overrides).
struct SetModeRules {
    ModeRules rules;
};
/// \brief Match action: put `agent_id` on team `team_id`, validated against the mode.
struct AssignTeam {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
};
/// \brief Match action: move `agent_id` to the spectator sentinel.
struct AssignSpectator {
    std::uint64_t agent_id = 0;
};
/// \brief Match action: ChooseAutoTeam with no reservations, then AssignTeam with its answer.
struct AssignAutoTeam {
    std::uint64_t agent_id = 0;
};
/// \brief Match action: choose the team an auto-join lands on, without assigning it.
/// \pre every entry of `reserved` is in [1, team_count] (teams promised to joiners without an
///   id yet).
struct ChooseAutoTeam {
    std::vector<std::uint8_t> reserved;
};
/// \brief Match action: register `agent_id` as a human entrant at the ladder's back.
struct JoinQueue {
    std::uint64_t agent_id = 0;
};
/// \brief Match action: drop `agent_id` from the ladder and the eliminations (and, in k_shootout,
///   from the round's line).
struct LeaveQueue {
    std::uint64_t agent_id = 0;
};
/// \brief Match action: record `agent_id`'s team as the roster has it; team 0 erases the record.
struct RecordTeam {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
};
/// \brief Match action: drop `agent_id`'s team record.
struct ForgetAgent {
    std::uint64_t agent_id = 0;
};
/// \brief Match action: a duelist gives up its slot during warmup (rules in applyMatchAction's
///   "Forfeit"); refused (accepted false, nothing changes) unless the mode runs the ladder
///   (ladderRounds), the phase is warmup, the agent is one of the first team_count ladder entries
///   and at least one entrant waits behind the duelists to take the slot.
struct Forfeit {
    std::uint64_t agent_id = 0;
};
/// \brief Match action: `agent_id` declares itself ready (`ready` true) or not ready.
struct SetReady {
    std::uint64_t agent_id = 0;
    bool ready = true;
};
/// \brief Match action: the warmup counts as ready whoever is ready (`/force ready`).
struct ForceReady {};
/// \brief Match action: the server could not give shootout fighter `agent_id` a body (no spawn on
///   record, or refused).
/// \detail Accepted iff rules.kind == k_shootout, phase live and agent_id is shootoutFighter of
///   some team. Then, unless agent_id is already in `eliminated` (a repeated SkipFighter, or a
///   fighter a death already eliminated: accepted with no change, no edit), agent_id is appended
///   to `eliminated`, one RemoveBody{agent_id} edit is emitted (a body it still holds, e.g. from
///   warmup, leaves the world; no body: a no-op on apply), and a k_elimination (subject agent_id,
///   other 0, winner_team 0, the current round index) goes to pending_events, so the next
///   stepMatch moves that team's line on (or ends the round). Refused: accepted false,
///   next == prev, no edits.
struct SkipFighter {
    std::uint64_t agent_id = 0;
};
/// \brief A between-tick change to the match.
using MatchAction = std::variant<SetModeRules, AssignTeam, AssignSpectator, AssignAutoTeam,
                                 ChooseAutoTeam, JoinQueue, LeaveQueue, RecordTeam, ForgetAgent,
                                 Forfeit, SetReady, ForceReady, SkipFighter>;

/// \brief What the match reads besides its own state: the map and the world as it is now (after
///   the step, for stepMatch; between steps, for applyMatchAction).
struct MatchContext {
    GameMap const& map;
    WorldState const& world;
    /// The current match's per-agent stats (shootout's later-round line order,
    /// shootoutLineOrder); nullptr reads as an empty table.
    StatsTable const* match_stats = nullptr;
    /// This step's distances from foldEventOrigins, aligned with the `events` given to
    /// stepMatch; nullptr or a shorter list reads as 0 for the missing entries.
    StepDistances const* distances = nullptr;
};

/// \brief The result of stepMatch or applyMatchAction.
struct MatchStep {
    MatchState next;
    std::vector<WorldEdit> edits;        ///< in application order
    std::vector<MatchEventData> events;  ///< this step's announcements; always empty from
                                         ///< applyMatchAction (its go to next.pending_events)
    bool accepted = true;                ///< AssignTeam: false = refused, nothing changed
    std::uint8_t team_id = 0;            ///< AssignAutoTeam/ChooseAutoTeam: the team chosen
};

/// \brief Advances the match by the step that produced `ctx.world` (now = ctx.world.tick).
/// \pre Called once per world step, right after it, with that step's `events`; `prev` was
///   produced by the previous stepMatch or a later applyMatchAction.
/// \detail Never mutates the world: every change it needs is a WorldEdit in `edits`, in the order
///   the server must apply them. Every read of "has a body", "no agents" and a body's team goes
///   through the call's working roster: the ids and `spawn.team_id`s of `ctx.world.agents`, minus
///   every id this call already emitted a RemoveBody for, with every SetBodyTeam this call emitted
///   applied. Every other world read (flags, velocities) reads `ctx.world` as given. In order:
///   1. `events` starts with `prev.pending_events`; `next.pending_events` is cleared.
///   2. One k_kill per DeathEvent, in event order: subject victim, other killer, winner_team =
///      teamOf(killer), detail for a self-kill (killer == victim) k_kill_detail_crater when the
///      last DamageEvent of `events.damage` on the victim with amount > 0 has source
///      k_environment, the event's `weapon` byte when that source is k_projectile or
///      k_explosion and the weapon is not k_none (an own round or blast), k_kill_detail_environment
///      for every other self-kill (no such event, or another source), else
///      by cause: k_melee -> the `DeathEvent::weapon` byte when `weapon::isMeleeWeapon` of it
///      (a sword, shock-baton or speed-lance kill names its weapon), else k_kill_detail_melee;
///      k_environment -> k_kill_detail_environment, k_collision -> k_kill_detail_collision,
///      k_projectile/k_explosion -> the weapon byte; value k_kill_value_midair when `midair`, else
///      0; distance_mm = ctx.distances->death_mm[i] for the i-th death, 0 without it.
///   3. Per FlagEvent: k_grabbed -> k_flag_taken (value = the grabber's speed, llround of
///      |velocity| in mm/s, from ctx.world; 0 if it has no body; detail 0 for origin k_stand,
///      1 for k_ground, 2 for k_air); k_returned -> k_flag_returned (detail 1 for origin k_timer,
///      which also sets subject 0; detail 2 for k_air; detail 0 for any other return by an agent,
///      whose id is the subject, 0 included);
///      k_captured -> k_flag_captured; k_dropped/k_thrown -> k_flag_dropped (detail 1 thrown,
///      0 dropped) for every agent, 0 included. Subject the agent, winner_team the flag's team,
///      and for an event with a `zone_index` inside `prev.zone_owners` that zone's owner in `prev`;
///      `zone_index` copied; distance_mm = ctx.distances->flag_mm[i] for the i-th flag event, 0
///      without it.
///      Steps 2 and 3 run in every mode, with the round index of `prev`.
///   4. k_roam: phase live, phase_start_tick = now, return (nothing scores, no clock).
///   5. Scoring, with m(killer) = flagKillMultiplier(rules, ctx.world, killer).
///      ScoringKind::k_kills banks m(killer) for every non-self kill into teamOf(killer) (team 0
///      for a teamless mode); in a teamless mode (team_count == 0) the same kill also adds
///      m(killer) to agent_kills[killer]; a kill with m(killer) == 0 banks nothing and creates no
///      agent_kills entry. Then, teamless k_kills with flag_hold_score > 0 only: for each flag of
///      ctx.world.flags in vector order that is k_carried, flag_hold_ticks[holder] grows by 1;
///      when it reaches one second's ticks (1e9 / k_physics_tick_ns) it returns to 0 and
///      flag_hold_score is added to agent_kills[holder] and to team_scores[0]. A carrier's count
///      is kept while it carries nothing. k_captures banks every k_captured of a flag that
///      captures no zone (zone_index == k_flag_no_zone) into the event's agent_team; a zone capture
///      banks nothing in any mode. All of these bank in every phase (warmup and intermission
///      included); the warmup -> live transition resets team_scores to startingScores and empties
///      agent_kills and flag_hold_ticks, as every other reset of agent_kills does. k_lives: in live
///      only (prev.phase), each DeathEvent whose victim's team v (teamOf) is in [1, team_count]
///      lowers team_scores[v] by the death's cost, never below 0: the cost is m(killer) when killer
///      != victim and teamOf(killer) != v, else 1. No other scoring kind banks anything.
///   6. Ladder (ladderRounds) and live (prev.phase): every victim on the ladder not yet
///      eliminated is eliminated, with a k_elimination event (subject victim, other killer).
///      Shootout (k_shootout) and live (prev.phase) instead: every DeathEvent victim that is a
///      current fighter (shootoutFighter of team 1 or 2) and not yet eliminated is appended to
///      `eliminated`, in event order, with a k_elimination (subject victim, other killer,
///      winner_team 0).
///   7. The phase clock, phase_ticks = (now - phase_start_tick) in physics ticks, seconds of
///      ModeRules converted at 1e9 / k_physics_tick_ns ticks per second:
///      - warmup: ladder modes (ladderRounds) promote the ladder (the front team_count entrants
///        take teams 1..n in ladder order, everyone behind spectates; each change is an AssignTeam
///        or AssignSpectator whose k_team_joined goes to next.pending_events, a promotion to a
///        numbered team also announces k_up_next now). The go-live gates are: the roster is
///        non-empty and, ladder, every duelist slot (the ladder's first team_count entries; fewer
///        entries than team_count fails) has a body; shootout, each of teams 1 and 2 has a ladder
///        entrant recorded on it with a body. Without a counting human (readyTally(next) empty) and
///        no countdown running, the phase goes live (see "round start") when phase_ticks >=
///        warmup_s and the gates hold, with no countdown. With one:
///        - no countdown running (countdown_left == 0): when readyPassed(next), the gates hold
///          and phase_ticks + k_ready_countdown_s >= warmup_s (both in ticks), countdown_left =
///          k_ready_countdown_s, countdown_start_tick = now and a k_countdown event with value
///          k_ready_countdown_s. Otherwise the phase stays warmup, past warmup_s too.
///        - running (countdown_left > 0, whoever counts now): with e = now -
///          countdown_start_tick in ticks, n = k_ready_countdown_s - floor(e / one second).
///          While 1 <= n < countdown_left: countdown_left = n and a k_countdown with value n
///          (one event per step at most). When e >= k_ready_countdown_s seconds and the gates
///          hold: a continuous mode emits a k_countdown with value 0, then the phase goes live; a
///          round-based mode (shootout included) emits no k_countdown 0 and goes live with its
///          k_round_start as below. When e >=
///          k_ready_countdown_s seconds but the gates fail: the phase stays warmup with no
///          event until they hold.
///        Readiness is not read again once the countdown runs. Every k_countdown carries the
///        current round index, subjects 0, winner_team 0, detail 0. The live phase thus starts
///        at max(warmup_s, ready + k_ready_countdown_s). Going live sets countdown_left = 0
///        and first resets team_scores to startingScores(rules), clears agent_kills and
///        flag_hold_ticks, then emits ClearDeployables and ResetFlags, in that order (every
///        mode, continuous and round-based), before the round start's edits (RefillPouches, then
///        slice wars' protector AddDeployable when it applies).
///      - live, shootout: in place of the ladder's round end, after step 6. f_t = the first entry
///        of shootoutLine(next, t) for t = 1, 2, or none. If either is none the round ends, with
///        no k_up_next this step: exactly one team with an f wins (team_scores + 1), none is a
///        draw (winner_team 0, no score); round index + 1; k_round_end (subject 0, winner_team);
///        when the winning team reaches score_limit > 0, match_over with match_winner nullopt and
///        k_match_end (subject 0, detail 0, winner_team); intermission; eliminations cleared;
///        RefillPouches. Each team's fighter becomes its front of this step: a surviving fighter
///        stays the fighter through the intermission; a team whose line ran out has none (after a
///        draw, neither has one). Otherwise, for each t in ascending order whose f_t differs from
///        shootout_fighters[t]: shootout_fighters[t] = f_t and k_up_next (subject f_t, winner_team
///        t); any change sets bout_start_tick = now. Then the bout clock (only when the round did
///        not end): with time_limit_s > 0 and e = (now - bout_start_tick) in ticks - time_limit_s
///        in ticks >= 1, for t = 1, 2 whose fighter has a body in the working roster, a
///        DrainArmor{fighter, shootoutDrainStep(suit::describe(its ctx.world body's
///        spawn.suit_type).armor, e)} when that amount is > 0, team 1 first. A fighter change
///        therefore drains nothing in its step. The ladder's round clock (a round ends as a draw at
///        time_limit_s) does not apply.
///      - live, ladder (ladderRounds): on a valid slice-wars layout a capture (sliceWarsCapturer)
///        gives the capturer's team a point, round index + 1, k_round_end then k_match_end (both
///        subject the capturer, detail k_verdict_detail_winner), match over with that winner,
///        intermission, eliminations cleared, then the slice-wars reset at the current front. Else
///        the round ends when at most one duelist is not eliminated or time_limit_s > 0 has
///        elapsed: one survivor scores for its team, none or several is a draw (no winner: nullopt,
///        the event's subject 0; no score); round index + 1; k_round_end (subject the winner and
///        detail k_verdict_detail_winner, agent 0 included; subject 0 and detail 0 for a draw);
///        match over (k_match_end with subject the winner and detail k_verdict_detail_winner,
///        match_winner, agent 0 included) when the winner's team reaches score_limit > 0;
///        intermission; eliminations cleared; RefillPouches; on slice wars the reset at the front
///        moved by sliceWarsFrontAfterRound. No duelist slots: nothing happens.
///      - map level (ladder with match_limit > 0 or map_time_limit_s > 0; with both 0
///        nothing in this bullet happens): on each k_match_end of a round end (not slice wars'
///        capture) matches_played += 1 and match_wins[winner] += 1 (agent 0 included; nothing
///        without a winner). Then, when map_deciding was set or matches_played >= match_limit > 0,
///        mapVerdict is asked: a decided verdict ends the map, a play-out verdict sets map_deciding
///        (the next match end ends the map). The map clock runs before the phase rules of every
///        phase: with map_time_limit_s > 0, neither map_over nor map_deciding, and (now -
///        map_start_tick) >= map_time_limit_s, mapVerdict is asked; play-out sets map_deciding and
///        the step goes on; decided during live ends the round first (round index + 1, k_round_end
///        with subject 0 and winner_team 0, no score and no match end, intermission, eliminations
///        cleared, RefillPouches, slice wars' reset as for a draw), in warmup or intermission the
///        phase restarts as intermission; then the map ends and the step's phase rules are skipped.
///        Ending the map: map_over, map_deciding false, map_winner = the verdict's winner (nullopt
///        when none), match_over true and match_winner = map_winner (the ladder rotation keeps it
///        at the front), phase intermission (an intermission the round end already entered is kept,
///        not restamped), and k_map_end (subject map_winner and detail k_verdict_detail_winner, or
///        subject 0 and detail 0 without a winner; winner_team its team
///        record or 0 without a winner, value its match wins this map, 0 without a winner, the
///        current round index) after the round's events.
///      - live, continuous, k_lives: the score-limit check does not apply; team t in
///        [1, team_count] is out when team_scores[t] == 0 and no body of the working roster is on
///        t; once at most one team is not out the match ends with k_match_end winner_team = the
///        team not out (0 when none is). The time limit, sudden death and the k_match_end winner
///        of every other end read livesStandings (over the working roster) instead of
///        team_scores, with no carried flags (so never flag held). With team_count == 0 no team
///        is ever out, so lives never end the match (it ends only by the time limit;
///        overtimeVerdict with team_count 0 is k_none).
///      - live, continuous: with team_count == 0 and k_kills, some agent_kills value >=
///        score_limit > 0 ends the match (team_scores[0] is not read for it); with team_count > 0
///        a team score >= score_limit (scoring neither k_none nor k_lives, score_limit > 0) ends
///        it. Else without overtime the elapsed time_limit_s > 0 asks
///        overtimeVerdict (sudden_death_spent false); sudden death ends the match on the first
///        untied score, and with overtime_min > 0 after overtime_min minutes marks the sudden death
///        spent and asks overtimeVerdict again; flag held re-asks overtimeVerdict (with the spent
///        flag) once no deciding flag is carried. A carried zone flag (isZoneFlag) is never
///        deciding: it is not passed to overtimeVerdict or decidingFlagHeld. A k_none verdict ends
///        the match; any other enters it (sudden death stamps overtime_start_tick = now) with a
///        k_overtime event (detail = the kind). Ending the match: intermission, round index + 1,
///        overtime none. Ending a continuous match (score limit, time limit with a k_none verdict,
///        a sudden death that is decided or spent into k_none) also announces k_match_end:
///        winner_team = the one team in [1, team_count] with the highest team score (team 0 for a
///        teamless mode's FFA bucket when team_count == 0), 0 when the highest score is shared,
///        round index = the index after the increment; for team_count == 0 and k_kills, at the
///        score limit and at the time limit alike, subject = bankedLeader(next)'s value and detail
///        k_verdict_detail_winner when it has one, else subject 0 and detail 0 (a tied top
///        tally at the limit therefore ends the match without a winner); every other continuous
///        end: subject 0, detail 0. detail tells the ego's win (subject 0, detail
///        k_verdict_detail_winner) from no winner (subject 0, detail 0). GameServer::tick
///        re-derives the subject and detail of a teamless non-k_kills k_match_end from the top
///        scorer.
///      - intermission, once phase_ticks >= intermission_s (in ticks; earlier the step does
///        nothing in this bullet): ladder and not over -> promote; with at least
///        team_count entrants the next round starts once every duelist has a body (else it
///        waits); with fewer the match is abandoned (match_winner nullopt) and the same transition
///        as a finished match follows. Shootout and not over: when each of teams 1 and 2 has a
///        ladder entrant recorded on it the next round starts (no body gate); else the match is
///        abandoned (match_winner nullopt) and the transition follows. That transition (a
///        finished or abandoned round-based match, or any continuous one): warmup, `ready`
///        cleared, `ready_forced` false and countdown_left 0, scores = startingScores(rules),
///        agent_kills emptied; a ladder mode rotates the ladder (the
///        duelists other than match_winner move to the back in ladder order; an abandoned
///        match leaves the ladder unchanged); round-based (shootout included) clears match
///        over/winner and the round index; shootout also empties shootout_draw and shootout_line,
///        sets every shootout_fighters entry to nullopt and bout_start_tick = now;
///        slice wars resets the owners to the initial front with ResetFlags and ClearDeployables;
///        then RefillPouches. After a map end (map_over) it also resets the map: map_start_tick =
///        now, matches_played 0, match_wins cleared, map_over and map_deciding false, map_winner
///        nullopt.
///      Round start: phase live, phase_start_tick = round_start_tick = now, overtime cleared
///      (incl. spent flag), eliminations cleared, RefillPouches; a ladder mode also announces
///      k_round_start (subject/other = the first two duelists or 0); on slice wars with a
///      defending team at the front an AddDeployable of sliceWarsProtector.
///      Shootout round start, after the common part (no ladder k_round_start): members = every
///      ladder entrant recorded on team 1 or 2, in ladder order. Round index 0 (going live):
///      shootout_draw = shootoutDraw(members, seed) with seed = toNanos(now) / k_physics_tick_ns
///      (the tick index), and shootout_line = shootout_draw. Later rounds: shootout_line =
///      shootoutLineOrder(members, *ctx.match_stats or an empty table, shootout_draw).
///      shootout_fighters = nullopt everywhere, then [t] = the first entry of shootoutLine(next,
///      t) for t = 1, 2 (nullopt when empty); bout_start_tick = now. Then a RemoveBody for every
///      body of the working roster whose agent is neither fighter, in world order (bots and
///      team-0 bodies included). Events: k_round_start (subject the team 1 fighter, other the
///      team 2 fighter, 0 for none, the current round index), then per t = 1, 2 with a fighter
///      k_up_next (subject the fighter, winner_team t).
///      Every phase change stamps phase_start_tick = now.
///   Slice-wars reset at front f: RemoveBody for each duelist in ladder order, ResetFlags,
///   ClearDeployables, owners = sliceWarsZoneOwners(zones, f), RefillPouches, in that order.
///   8. Zone owners, last, in every mode but k_roam (step 4 returned): for each flag of
///      ctx.world.flags with z = spawn.zone_index in [0, zone_owners.size()): zone_owners[z] = 0
///      when this step's edits hold a ResetFlags (the flags go home unowned after the step), else
///      the flag's live.owner_team. Entries without such a flag keep their value.
///   Deterministic: equal inputs give MatchSteps with equal fields.
[[nodiscard]] MatchStep stepMatch(MatchState const& prev, WorldStepEvents const& events,
                                  MatchContext const& ctx);

/// \brief Length of the warmup's ready countdown, announced once per second (k_countdown 3, 2, 1).
inline constexpr std::int32_t k_ready_countdown_s = 3;

/// \brief Applies one between-tick change (now = ctx.world.tick).
/// \pre Between steps.
/// \detail Never mutates the world; reads bodies through the same working roster as stepMatch.
///   `events` is always empty, `accepted` true and `team_id` 0 unless stated. Per action:
///   - SetModeRules: rules replaced, with team_count forced to 2 when rules.kind is k_shootout;
///     shootout_draw and shootout_line emptied, every shootout_fighters entry nullopt and
///     bout_start_tick = now (every mode); phase live for k_roam, else warmup; phase_start_tick =
///     round_start_tick = now; round index, eliminations, pending events, `ready` (and
///     `ready_forced` false), the ready countdown (countdown_left 0), overtime (incl. the spent
///     flag and overtime_start_tick), match over/winner cleared; team_scores =
///     startingScores(the stored rules); agent_kills emptied; the map reset (map_start_tick = now,
///     matches_played 0, match_wins cleared, map_over and map_deciding false, map_winner nullopt);
///     zone owners = the map's authored owners (`zones[i].owner_team`), or sliceWarsZoneOwners at
///     sliceWarsInitialFront when k_slice_wars and sliceWarsLayoutError is nullopt (then
///     slice_wars_active, else false); a flag that stays in the world gives its zone its owner back
///     on the next stepMatch; one SetMatchSessionRules edit (friendly_fire, flag_return_s
///     in ns). Teams, ladder and parity are kept.
///   - AssignTeam: refused (accepted false, next == prev, no edits) when team_id > team_count,
///     or team_id == 0 while team_count > 0. Else the team is recorded and a k_team_joined
///     (subject the agent, winner_team the team, the current round index) is appended to
///     pending_events; a CHANGE of an existing record emits RemoveBody, a first record emits
///     SetBodyTeam, re-assigning the same team emits neither. In k_shootout a CHANGE also erases
///     the agent from shootout_line, so it waits for the next round.
///   - AssignSpectator: always; team k_spectator_team, pending k_team_joined, RemoveBody; the
///     agent is erased from `ready` (and, in k_shootout, from shootout_line).
///   - ChooseAutoTeam: team_id 0 when team_count == 0 (parity untouched); else over teams
///     1..team_count the fewest (teamPopulation + occurrences in reserved), tie -> lowest score,
///     tie -> the tied team at index parity % tied (ascending ids), parity += 1 (only on that
///     last tie-break).
///   - AssignAutoTeam: ChooseAutoTeam({}) then AssignTeam with its answer; team_id = the team.
///   - JoinQueue: appended to the ladder unless already on it (then nothing changes); in a
///     ladder mode (ladderRounds) a fresh entrant is also AssignSpectator'd.
///   - LeaveQueue: removed from the ladder, the eliminations and `ready` (and, in k_shootout,
///     from shootout_line); the team record stays.
///   - RecordTeam: team recorded (team 0 erases the record); no event, no edit.
///   - ForgetAgent: the team record erased; no event, no edit.
///   - Forfeit: accepted iff the mode runs the ladder (ladderRounds), the phase is warmup, the
///     agent is one of the first team_count ladder entries and the ladder has more than team_count
///     entries (someone waits to take the slot; with only the duelists it is refused); then it
///     moves to the ladder's back and nothing else changes (the next stepMatch's warmup promotion
///     re-slots the ladder: the forfeiter is AssignSpectator'd, the newcomer announced with
///     k_up_next). Refused: accepted false, next == prev, no edits.
///   - SetReady: accepted iff prev.phase is warmup and readyCounts(prev, agent_id). ready true
///     appends agent_id to `ready` unless it is there already; false erases it. Refused: accepted
///     false, next == prev. No events, no edits.
///   - ForceReady: accepted iff prev.phase is warmup; ready_forced = true. Refused as above.
///   - SkipFighter: as in its struct doc.
[[nodiscard]] MatchStep applyMatchAction(MatchState const& prev, MatchAction const& action,
                                         MatchContext const& ctx);

/// \brief Whether `agent_id` is in `match.ready`. Pure.
[[nodiscard]] bool isReady(MatchState const& match, std::uint64_t agent_id);

/// \brief Whether `agent_id` is a human whose readiness counts: on the ladder (`match.queue`) and
///   teamOf(match, agent_id) is a counted team, i.e. 0 when rules.team_count == 0, else in
///   [1, team_count]. A spectator (k_spectator_team) or a human without a team record in a team
///   mode never counts. Pure.
[[nodiscard]] bool readyCounts(MatchState const& match, std::uint64_t agent_id);

/// \brief One counted team's ready standing.
struct ReadyTally {
    std::uint8_t team_id = 0;
    std::uint32_t humans = 0;  ///< ladder entrants with readyCounts on this team
    std::uint32_t ready = 0;   ///< of those, the ones isReady
    [[nodiscard]] bool operator==(ReadyTally const&) const = default;
};

/// \brief One row per counted team that has at least one counting human, ascending team id
///   (only team 0 in a teamless mode). A team without humans has no row. Pure.
[[nodiscard]] std::vector<ReadyTally> readyTally(MatchState const& match);

/// \brief Whether the warmup counts as ready: ready_forced, or every readyTally row has
///   2 * ready > humans (a strict majority per team). True when there is no row (no counting
///   human at all). Pure. Says nothing about the phase.
[[nodiscard]] bool readyPassed(MatchState const& match);

/// \brief The team of `agent_id` (0 when none is recorded).
[[nodiscard]] std::uint8_t teamOf(MatchState const& match, std::uint64_t agent_id);
/// \brief Whether `agent_id` is out of the current round.
[[nodiscard]] bool isEliminated(MatchState const& match, std::uint64_t agent_id);
/// \brief Whether the mode is round-based (LifeKind::k_round_based).
[[nodiscard]] bool roundBased(MatchState const& match);
/// \brief Whether the mode runs duel's ladder: round-based (LifeKind::k_round_based) and not
///   k_shootout, i.e. k_duel and k_slice_wars among the presets. The ladder's rules (promotion,
///   duelists, rotation, Forfeit, map level) apply only then. Pure.
[[nodiscard]] bool ladderRounds(MatchState const& match);
/// \brief The slice-wars front (sliceWarsFrontOf the zone owners), nullopt unless
///   slice_wars_active.
[[nodiscard]] std::optional<std::uint8_t> sliceWarsFront(MatchState const& match);
/// \brief Bodies in `world` with `spawn.team_id == team_id` plus ladder entrants recorded on
///   `team_id` without a body in `world`.
[[nodiscard]] std::size_t teamPopulation(MatchState const& match, WorldState const& world,
                                         std::uint8_t team_id);
/// \brief Absolute ns the current phase ends at, 0 when no clock runs.
/// \detail With phase_ticks = (now - phase_start_tick) in physics ticks. Warmup: while the
///   ready countdown runs (countdown_left > 0), countdown_start_tick + k_ready_countdown_s
///   seconds, in ns, never before now; else with a counting human (readyTally non-empty) 0 (no
///   clock: waiting for ready); else warmup_s as below. Otherwise: warmup -> warmup_s,
///   live -> time_limit_s, intermission -> intermission_s; a 0 duration gives 0, else
///   now + max(0, duration - phase_ticks) ticks, in ns. Live overtime: flag held gives 0; sudden
///   death gives 0 when overtime_min <= 0, else now + max(0, overtime_min minutes - (now -
///   overtime_start_tick)) ticks, never before now. Live, k_shootout: with time_limit_s > 0 and
///   b = ticks since bout_start_tick < time_limit_s, now + (time_limit_s - b) ticks in ns; else 0
///   (a draining bout, or no bout clock). Live, ladder (ladderRounds), with time_limit_s == 0,
///   map_time_limit_s > 0 and not map_over: the map clock's end, now + max(0, map_time_limit_s -
///   (now - map_start_tick)) ticks, never before now; map_deciding gives 0.
[[nodiscard]] std::int64_t phaseEndsNs(MatchState const& match, TickPoint now);

/// \brief The scores a phase starts with: for ScoringKind::k_lives, rules.score_limit at every
///   index in [1, team_count] and 0 elsewhere; for every other kind all 0. Pure.
[[nodiscard]] std::array<std::int64_t, k_max_teams + 1> startingScores(ModeRules const& rules);

/// \brief The teamless points leader: with team_count == 0 and ScoringKind::k_kills, the one
///   agent holding the highest agent_kills value when that value is > 0 and no other agent
///   holds it. nullopt in every other case: another team_count or scoring kind, an empty
///   agent_kills, a top value <= 0, or a top value shared by two or more agents. score_limit is
///   not read. Agent 0 (k_ego_agent_id) is a valid result. Pure.
[[nodiscard]] std::optional<std::uint64_t> bankedLeader(MatchState const& match);

/// \brief What a kill by `killer` is worth under `rules`: `rules.flag_kill_holder` when `killer`
///   carries a flag in `world` (`flagIndexHeldBy(world.flags, killer)` has a value), else
///   `rules.flag_kill_others`.
/// \detail Reads only `world.flags`: a killer with no body, or one whose flag left it earlier in
///   the same step (death, forced drop, throw), is a non-holder. Agent 0 is a valid killer. Pure.
[[nodiscard]] std::uint32_t flagKillMultiplier(ModeRules const& rules, WorldState const& world,
                                               std::uint64_t killer);

/// \brief Each team's standing in a k_lives match: team_scores[t] plus the bodies in `world` on
///   t, for t in [1, team_count] with teamPopulation(match, world, t) > 0; 0 for every other
///   index. Pure.
[[nodiscard]] std::array<std::int64_t, k_max_teams + 1> livesStandings(MatchState const& match,
                                                                       WorldState const& world);

/// \brief The verdict on a map: decided with a winner, or play the current set out.
struct MapVerdict {
    bool play_out = false;                ///< the tied leaders are all current duelists
    std::optional<std::uint64_t> winner;  ///< nullopt for a play-out and when there are no
                                          ///< candidates; agent 0 is a valid winner
};

/// \brief Who wins the map now.
/// \detail Candidates: every agent in `match_wins` plus every ladder entrant (0 wins when
///   absent). Leaders: the candidates with the most wins. One leader -> it wins. Several, all
///   among the first team_count ladder entries (the current duelists) -> play_out, no winner.
///   Otherwise the leader with the lowest ladder index wins; leaders not on the ladder rank after
///   every entrant, lower agent id first. No candidates -> no winner (nullopt). Agent 0 is an agent
///   like any other. Pure.
[[nodiscard]] MapVerdict mapVerdict(MatchState const& match);

}  // namespace unbound
