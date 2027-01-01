/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/match.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <map>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

#include "src/unbound/rules/overtime.hpp"
#include "src/unbound/rules/shootout.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/game/team_playable.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

namespace unbound {

namespace {

static_assert(std::equality_comparable<MatchState>);

constexpr std::int64_t k_ticks_per_second = 1'000'000'000LL / k_physics_tick_ns;

/// \brief `seconds` of a ModeRules field as physics ticks.
std::int64_t secondsToTicks(std::uint32_t seconds) {
    return static_cast<std::int64_t>(seconds) * k_ticks_per_second;
}

/// \brief Whole physics ticks from `from` to `to`.
std::int64_t ticksBetween(TickPoint from, TickPoint to) {
    return toNanos(to - from) / k_physics_tick_ns;
}

/// \brief llround of |velocity| in mm/s.
std::int32_t speedMmS(PlayerState const& agent) {
    std::int64_t const vx = agent.live.body.velocity.x.numerical_value_in(mm / s);
    std::int64_t const vy = agent.live.body.velocity.y.numerical_value_in(mm / s);
    std::int64_t const vz = agent.live.body.velocity.z.numerical_value_in(mm / s);
    return static_cast<std::int32_t>(
        std::llround(std::sqrt(static_cast<double>(vx * vx + vy * vy + vz * vz))));
}

/// \brief One body of the working roster: its agent id and its `spawn.team_id`.
struct RosterBody {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
};

/// \brief One stepMatch or applyMatchAction call: the match being built, the edits and events it
///   emits, and the working roster those edits keep current.
class MatchCall {
   public:
    /// \brief Starts from `prev` over `ctx`, with the roster built from `ctx.world.agents`.
    MatchCall(MatchState const& prev, MatchContext const& ctx) : m_ctx(ctx), m_now(ctx.world.tick) {
        m_out.next = prev;
        m_roster.reserve(ctx.world.agents.size());
        for (PlayerState const& agent : ctx.world.agents) {
            m_roster.push_back(RosterBody{agent.spawn.agent_id, agent.spawn.team_id});
        }
    }

    /// \brief The finished result.
    MatchStep take() { return std::move(m_out); }

    /// \brief The match being built.
    MatchState& next() { return m_out.next; }

    /// \brief stepMatch's whole body.
    void step(WorldStepEvents const& events);

    /// \brief SetModeRules.
    void setModeRules(ModeRules const& rules);
    /// \brief AssignTeam; returns whether it was accepted.
    bool assignTeam(std::uint64_t agent_id, std::uint8_t team_id);
    /// \brief AssignSpectator.
    void assignSpectator(std::uint64_t agent_id);
    /// \brief ChooseAutoTeam.
    std::uint8_t chooseAutoTeam(std::vector<std::uint8_t> const& reserved);
    /// \brief JoinQueue.
    void joinQueue(std::uint64_t agent_id);
    /// \brief Forfeit; returns whether it was accepted.
    bool forfeit(std::uint64_t agent_id);
    /// \brief LeaveQueue.
    void leaveQueue(std::uint64_t agent_id);
    /// \brief SkipFighter; returns whether it was accepted.
    bool skipFighter(std::uint64_t agent_id);

   private:
    MatchState& match() { return next(); }
    [[nodiscard]] bool roundBasedNow() const { return roundBased(m_out.next); }
    [[nodiscard]] bool ladderNow() const { return ladderRounds(m_out.next); }
    [[nodiscard]] bool shootoutNow() const { return m_out.next.rules.kind == ModeKind::k_shootout; }
    [[nodiscard]] std::int64_t phaseTicks() const {
        return ticksBetween(m_out.next.phase_start_tick, m_now);
    }
    [[nodiscard]] bool hasBody(std::uint64_t agent_id) const;
    [[nodiscard]] bool isQueued(std::uint64_t agent_id) const;
    [[nodiscard]] std::size_t population(std::uint8_t team_id) const;
    [[nodiscard]] std::vector<std::uint64_t> duelists() const;
    [[nodiscard]] bool duelistsPresent() const;
    void removeBody(std::uint64_t agent_id);
    void setBodyTeam(std::uint64_t agent_id, std::uint8_t team_id);
    void enterPhase(MatchPhase phase);
    void promoteFromQueue();
    void rotateQueue(std::optional<std::uint64_t> winner);
    void beginRound();
    [[nodiscard]] bool shootoutTeamsPresent() const;
    [[nodiscard]] bool shootoutTeamsManned() const;
    void clearShootout();
    void beginShootoutRound();
    void eliminateShootoutFighters(WorldStepEvents const& events);
    void advanceShootout();
    void drainShootoutFighters();
    [[nodiscard]] std::vector<CarriedFlag> carriedFlags() const;
    [[nodiscard]] OvertimeKind currentOvertimeVerdict(bool sudden_death_spent) const;
    void enterOvertime(OvertimeKind kind);
    void applyOvertimeVerdict(OvertimeKind verdict);
    [[nodiscard]] std::array<std::int64_t, k_max_teams + 1> standings() const;
    [[nodiscard]] std::array<std::int64_t, k_max_teams + 1> verdictScores() const;
    [[nodiscard]] bool teamOut(std::uint8_t team) const;
    [[nodiscard]] std::optional<std::uint8_t> livesRemainingTeam() const;
    void endContinuousMatch(std::optional<std::uint8_t> winner_override = std::nullopt);
    void finishRound(std::optional<std::uint64_t> winner, std::uint8_t winner_team);
    void endRoundIfDecided();
    [[nodiscard]] bool mapLevel() const;
    void endMap(std::optional<std::uint64_t> winner);
    void recordMatchEnd(std::optional<std::uint64_t> winner);
    [[nodiscard]] bool advanceMapClock();
    void resetMap();
    void goLive();
    [[nodiscard]] bool goLiveGatesHold() const;
    void announceCountdown(std::uint8_t seconds_left);
    void advanceWarmup();
    void sliceWarsRoundEndReset(std::uint8_t front);
    void sliceWarsHandleCapture(std::uint64_t holder);
    void announceStep(WorldStepEvents const& events);
    void advanceClock();

    MatchContext const& m_ctx;
    TickPoint m_now;
    MatchStep m_out;
    std::vector<RosterBody> m_roster;
};

bool MatchCall::hasBody(std::uint64_t agent_id) const {
    return std::ranges::any_of(m_roster,
                               [&](RosterBody const& body) { return body.agent_id == agent_id; });
}

bool MatchCall::isQueued(std::uint64_t agent_id) const {
    return std::ranges::find(m_out.next.queue, agent_id) != m_out.next.queue.end();
}

std::size_t MatchCall::population(std::uint8_t team_id) const {
    auto const on_team = std::ranges::count_if(
        m_roster, [&](RosterBody const& body) { return body.team_id == team_id; });
    auto const waiting = std::ranges::count_if(m_out.next.queue, [&](std::uint64_t id) {
        return teamOf(m_out.next, id) == team_id && !hasBody(id);
    });
    return static_cast<std::size_t>(on_team + waiting);
}

std::vector<std::uint64_t> MatchCall::duelists() const {
    std::vector<std::uint64_t> const& queue = m_out.next.queue;
    std::size_t const slots = std::min<std::size_t>(m_out.next.rules.team_count, queue.size());
    return {queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(slots)};
}

bool MatchCall::duelistsPresent() const {
    if (m_out.next.queue.size() < static_cast<std::size_t>(m_out.next.rules.team_count)) {
        return false;
    }
    return std::ranges::all_of(duelists(), [&](std::uint64_t id) { return hasBody(id); });
}

void MatchCall::removeBody(std::uint64_t agent_id) {
    std::erase_if(m_roster, [&](RosterBody const& body) { return body.agent_id == agent_id; });
    m_out.edits.emplace_back(RemoveBody{agent_id});
}

void MatchCall::setBodyTeam(std::uint64_t agent_id, std::uint8_t team_id) {
    for (RosterBody& body : m_roster) {
        if (body.agent_id == agent_id) body.team_id = team_id;
    }
    m_out.edits.emplace_back(SetBodyTeam{agent_id, team_id});
}

void MatchCall::enterPhase(MatchPhase phase) {
    match().phase = phase;
    match().phase_start_tick = m_now;
}

void MatchCall::setModeRules(ModeRules const& rules) {
    MatchState& m = match();
    m.rules = rules;
    if (rules.kind == ModeKind::k_shootout) m.rules.team_count = 2;
    m.phase = rules.kind == ModeKind::k_roam ? MatchPhase::k_live : MatchPhase::k_warmup;
    m.phase_start_tick = m_now;
    m.round_start_tick = m_now;
    m.round_index = 0;
    m.team_scores = startingScores(m.rules);
    m.agent_kills.clear();
    m.flag_hold_ticks.clear();
    m.eliminated.clear();
    m.pending_events.clear();
    clearShootout();
    m.ready.clear();
    m.ready_forced = false;
    m.countdown_left = 0;
    m.match_over = false;
    m.match_winner.reset();
    resetMap();
    m.overtime = OvertimeKind::k_none;
    m.sudden_death_spent = false;
    m.overtime_start_tick = tickFromNanos(0);
    m_out.edits.emplace_back(SetMatchSessionRules{
        rules.friendly_fire, static_cast<std::int64_t>(rules.flag_return_s) * 1'000'000'000 * ns});

    GameMap const& map = m_ctx.map;
    m.zone_owners.resize(map.zones.size());
    for (std::size_t i = 0; i < map.zones.size(); ++i) {
        m.zone_owners[i] = map.zones[i].owner_team;
    }
    m.slice_wars_active =
        rules.kind == ModeKind::k_slice_wars && !sliceWarsLayoutError(map).has_value();
    if (m.slice_wars_active) {
        m.zone_owners =
            sliceWarsZoneOwners(map.zones.size(), sliceWarsInitialFront(map.zones.size()));
    }
}

bool MatchCall::assignTeam(std::uint64_t agent_id, std::uint8_t team_id) {
    MatchState& m = match();
    if (!teamPlayable(team_id, m.rules.team_count)) return false;
    auto const previous = m.teams.find(agent_id);
    bool const switching = previous != m.teams.end() && previous->second != team_id;
    bool const first = previous == m.teams.end();
    m.teams[agent_id] = team_id;
    m.pending_events.push_back(
        MatchEventData{MatchEventKind::k_team_joined, m.round_index, agent_id, 0, team_id});
    if (switching) {
        if (shootoutNow()) std::erase(m.shootout_line, agent_id);
        removeBody(agent_id);
    } else if (first) {
        setBodyTeam(agent_id, team_id);
    }
    return true;
}

void MatchCall::assignSpectator(std::uint64_t agent_id) {
    MatchState& m = match();
    m.teams[agent_id] = k_spectator_team;
    std::erase(m.ready, agent_id);
    if (shootoutNow()) std::erase(m.shootout_line, agent_id);
    m.pending_events.push_back(MatchEventData{MatchEventKind::k_team_joined, m.round_index,
                                              agent_id, 0, k_spectator_team});
    removeBody(agent_id);
}

std::uint8_t MatchCall::chooseAutoTeam(std::vector<std::uint8_t> const& reserved) {
    MatchState& m = match();
    if (m.rules.team_count == 0) return 0;

    std::vector<std::uint8_t> by_population;
    std::size_t best_population = 0;
    for (std::uint8_t team = 1; team <= m.rules.team_count; ++team) {
        std::size_t const count =
            population(team) + static_cast<std::size_t>(std::ranges::count(reserved, team));
        if (by_population.empty() || count < best_population) {
            best_population = count;
            by_population.assign(1, team);
        } else if (count == best_population) {
            by_population.push_back(team);
        }
    }
    if (by_population.size() == 1) return by_population.front();

    std::vector<std::uint8_t> by_score;
    std::int64_t best_score = 0;
    for (std::uint8_t const team : by_population) {
        std::int64_t const score = m.team_scores[team];
        if (by_score.empty() || score < best_score) {
            best_score = score;
            by_score.assign(1, team);
        } else if (score == best_score) {
            by_score.push_back(team);
        }
    }
    if (by_score.size() == 1) return by_score.front();

    std::uint8_t const chosen = by_score[m.auto_join_parity % by_score.size()];
    ++m.auto_join_parity;
    return chosen;
}

void MatchCall::joinQueue(std::uint64_t agent_id) {
    if (isQueued(agent_id)) return;
    match().queue.push_back(agent_id);
    if (ladderNow()) assignSpectator(agent_id);
}

bool MatchCall::forfeit(std::uint64_t agent_id) {
    MatchState& m = match();
    if (!ladderNow() || m.phase != MatchPhase::k_warmup) return false;
    std::vector<std::uint64_t> const slots = duelists();
    if (std::ranges::find(slots, agent_id) == slots.end()) return false;
    if (m.queue.size() <= static_cast<std::size_t>(m.rules.team_count)) return false;
    std::erase(m.queue, agent_id);
    m.queue.push_back(agent_id);
    return true;
}

void MatchCall::leaveQueue(std::uint64_t agent_id) {
    MatchState& m = match();
    std::erase(m.queue, agent_id);
    std::erase(m.eliminated, agent_id);
    std::erase(m.ready, agent_id);
    if (shootoutNow()) std::erase(m.shootout_line, agent_id);
}

bool MatchCall::skipFighter(std::uint64_t agent_id) {
    MatchState& m = match();
    if (!shootoutNow() || m.phase != MatchPhase::k_live) return false;
    if (shootoutFighter(m, 1) != agent_id && shootoutFighter(m, 2) != agent_id) return false;
    if (isEliminated(m, agent_id)) return true;
    m.eliminated.push_back(agent_id);
    removeBody(agent_id);
    m.pending_events.push_back(
        MatchEventData{MatchEventKind::k_elimination, m.round_index, agent_id, 0, 0});
    return true;
}

void MatchCall::promoteFromQueue() {
    std::vector<std::uint64_t> const queue = match().queue;
    std::size_t const slots = std::min<std::size_t>(match().rules.team_count, queue.size());
    for (std::size_t i = 0; i < queue.size(); ++i) {
        std::uint64_t const id = queue[i];
        std::uint8_t const slot = i < slots ? static_cast<std::uint8_t>(i + 1) : k_spectator_team;
        if (teamOf(match(), id) == slot) continue;
        if (slot == k_spectator_team) {
            assignSpectator(id);
            continue;
        }
        if (assignTeam(id, slot)) {
            m_out.events.push_back(
                MatchEventData{MatchEventKind::k_up_next, match().round_index, id, 0, slot});
        }
    }
}

void MatchCall::rotateQueue(std::optional<std::uint64_t> winner) {
    std::vector<std::uint64_t>& queue = match().queue;
    for (std::uint64_t const id : duelists()) {
        if (winner && id == *winner) continue;
        std::erase(queue, id);
        queue.push_back(id);
    }
}

void MatchCall::beginRound() {
    MatchState& m = match();
    enterPhase(MatchPhase::k_live);
    m.round_start_tick = m_now;
    m.overtime = OvertimeKind::k_none;
    m.sudden_death_spent = false;
    m.overtime_start_tick = tickFromNanos(0);
    m.eliminated.clear();
    m_out.edits.emplace_back(RefillPouches{});
    if (shootoutNow()) {
        beginShootoutRound();
        return;
    }
    if (!ladderNow()) return;
    std::vector<std::uint64_t> const front = duelists();
    m_out.events.push_back(MatchEventData{MatchEventKind::k_round_start, m.round_index,
                                          front.empty() ? 0 : front[0],
                                          front.size() > 1 ? front[1] : 0, 0});
    if (!m.slice_wars_active) return;
    if (auto const slice_front = sliceWarsFrontOf(m.zone_owners)) {
        if (sliceWarsDefendingTeam(*slice_front, m_ctx.map.zones.size())) {
            m_out.edits.emplace_back(AddDeployable{sliceWarsProtector(m_ctx.map, *slice_front)});
        }
    }
}

bool MatchCall::shootoutTeamsPresent() const {
    std::vector<std::uint64_t> const members = shootoutMembers(m_out.next);
    for (std::uint8_t team = 1; team <= 2; ++team) {
        bool const bodied = std::ranges::any_of(members, [&](std::uint64_t id) {
            return teamOf(m_out.next, id) == team && hasBody(id);
        });
        if (!bodied) return false;
    }
    return true;
}

bool MatchCall::shootoutTeamsManned() const {
    std::vector<std::uint64_t> const members = shootoutMembers(m_out.next);
    for (std::uint8_t team = 1; team <= 2; ++team) {
        bool const manned = std::ranges::any_of(
            members, [&](std::uint64_t id) { return teamOf(m_out.next, id) == team; });
        if (!manned) return false;
    }
    return true;
}

void MatchCall::clearShootout() {
    MatchState& m = match();
    m.shootout_draw.clear();
    m.shootout_line.clear();
    m.shootout_fighters.fill(std::nullopt);
    m.bout_start_tick = m_now;
}

void MatchCall::beginShootoutRound() {
    MatchState& m = match();
    std::vector<std::uint64_t> const members = shootoutMembers(m_out.next);
    if (m.round_index == 0) {
        auto const seed = static_cast<std::uint64_t>(toNanos(m_now) / k_physics_tick_ns);
        m.shootout_draw = shootoutDraw(members, seed);
        m.shootout_line = m.shootout_draw;
    } else {
        StatsTable const empty;
        StatsTable const& stats = m_ctx.match_stats != nullptr ? *m_ctx.match_stats : empty;
        m.shootout_line = shootoutNextLine(m, stats);
    }
    m.shootout_fighters.fill(std::nullopt);
    for (std::uint8_t team = 1; team <= 2; ++team) {
        std::vector<std::uint64_t> const line = shootoutLine(m, team);
        if (!line.empty()) m.shootout_fighters[team] = line.front();
    }
    m.bout_start_tick = m_now;
    std::vector<std::uint64_t> doomed;
    for (RosterBody const& body : m_roster) {
        if (body.agent_id != m.shootout_fighters[1] && body.agent_id != m.shootout_fighters[2]) {
            doomed.push_back(body.agent_id);
        }
    }
    for (std::uint64_t const id : doomed) removeBody(id);
    m_out.events.push_back(MatchEventData{MatchEventKind::k_round_start, m.round_index,
                                          m.shootout_fighters[1].value_or(0),
                                          m.shootout_fighters[2].value_or(0), 0});
    for (std::uint8_t team = 1; team <= 2; ++team) {
        if (!m.shootout_fighters[team]) continue;
        m_out.events.push_back(MatchEventData{MatchEventKind::k_up_next, m.round_index,
                                              *m.shootout_fighters[team], 0, team});
    }
}

void MatchCall::eliminateShootoutFighters(WorldStepEvents const& events) {
    MatchState& m = match();
    for (DeathEvent const& e : events.deaths) {
        bool const fighter = shootoutFighter(m, 1) == e.victim || shootoutFighter(m, 2) == e.victim;
        if (!fighter || isEliminated(m, e.victim)) continue;
        m.eliminated.push_back(e.victim);
        m_out.events.push_back(
            MatchEventData{MatchEventKind::k_elimination, m.round_index, e.victim, e.killer, 0});
    }
}

void MatchCall::advanceShootout() {
    MatchState& m = match();
    std::array<std::optional<std::uint64_t>, 3> up{};
    for (std::uint8_t team = 1; team <= 2; ++team) {
        std::vector<std::uint64_t> const line = shootoutLine(m, team);
        if (!line.empty()) up[team] = line.front();
    }
    if (!up[1] || !up[2]) {
        std::uint8_t winner_team = 0;
        if (up[1]) winner_team = 1;
        if (up[2]) winner_team = 2;
        m.shootout_fighters[1] = up[1];
        m.shootout_fighters[2] = up[2];
        finishRound(std::nullopt, winner_team);
        return;
    }
    bool changed = false;
    for (std::uint8_t team = 1; team <= 2; ++team) {
        if (up[team] == m.shootout_fighters[team]) continue;
        m.shootout_fighters[team] = up[team];
        m_out.events.push_back(
            MatchEventData{MatchEventKind::k_up_next, m.round_index, *up[team], 0, team});
        changed = true;
    }
    if (changed) m.bout_start_tick = m_now;
    drainShootoutFighters();
}

void MatchCall::drainShootoutFighters() {
    MatchState const& m = m_out.next;
    if (m.rules.time_limit_s == 0) return;
    std::int64_t const drain_tick =
        ticksBetween(m.bout_start_tick, m_now) - secondsToTicks(m.rules.time_limit_s);
    if (drain_tick < 1) return;
    for (std::uint8_t team = 1; team <= 2; ++team) {
        std::optional<std::uint64_t> const fighter = m.shootout_fighters[team];
        if (!fighter || !hasBody(*fighter)) continue;
        auto const body = std::ranges::find_if(
            m_ctx.world.agents, [&](PlayerState const& a) { return a.spawn.agent_id == *fighter; });
        if (body == m_ctx.world.agents.end()) continue;
        std::int32_t const amount =
            shootoutDrainStep(suit::describe(body->spawn.suit_type).armor, drain_tick);
        if (amount > 0) m_out.edits.emplace_back(DrainArmor{*fighter, amount});
    }
}

std::vector<CarriedFlag> MatchCall::carriedFlags() const {
    std::vector<CarriedFlag> carried;
    if (m_out.next.rules.scoring == ScoringKind::k_lives) return carried;
    for (FlagState const& flag : m_ctx.world.flags) {
        if (isZoneFlag(flag) || flag.live.phase != FlagPhase::k_carried) continue;
        carried.push_back(CarriedFlag{flag.spawn.team_id, teamOf(m_out.next, flag.live.holder)});
    }
    return carried;
}

OvertimeKind MatchCall::currentOvertimeVerdict(bool sudden_death_spent) const {
    std::vector<CarriedFlag> const carried = carriedFlags();
    MatchState const& m = m_out.next;
    std::array<std::int64_t, k_max_teams + 1> const scores = verdictScores();
    return overtimeVerdict(OvertimeInputs{scores, m.rules.team_count, carried, m.rules.overtime_min,
                                          sudden_death_spent});
}

void MatchCall::enterOvertime(OvertimeKind kind) {
    MatchState& m = match();
    m.overtime = kind;
    if (kind == OvertimeKind::k_sudden_death) m.overtime_start_tick = m_now;
    MatchEventData event{MatchEventKind::k_overtime, m.round_index, 0, 0, 0};
    event.detail = static_cast<std::uint8_t>(kind);
    m_out.events.push_back(event);
}

void MatchCall::applyOvertimeVerdict(OvertimeKind verdict) {
    if (verdict == OvertimeKind::k_none) {
        endContinuousMatch();
    } else {
        enterOvertime(verdict);
    }
}

std::array<std::int64_t, k_max_teams + 1> MatchCall::standings() const {
    std::array<std::int64_t, k_max_teams + 1> out{};
    MatchState const& m = m_out.next;
    for (std::uint8_t team = 1; team <= m.rules.team_count && team < out.size(); ++team) {
        if (population(team) == 0) continue;
        auto const bodies = std::ranges::count_if(
            m_roster, [&](RosterBody const& body) { return body.team_id == team; });
        out[team] = m.team_scores[team] + static_cast<std::int64_t>(bodies);
    }
    return out;
}

std::array<std::int64_t, k_max_teams + 1> MatchCall::verdictScores() const {
    if (m_out.next.rules.scoring == ScoringKind::k_lives) return standings();
    return m_out.next.team_scores;
}

bool MatchCall::teamOut(std::uint8_t team) const {
    return m_out.next.team_scores[team] == 0 &&
           std::ranges::none_of(m_roster,
                                [&](RosterBody const& body) { return body.team_id == team; });
}

std::optional<std::uint8_t> MatchCall::livesRemainingTeam() const {
    MatchState const& m = m_out.next;
    if (m.rules.team_count == 0) return std::nullopt;
    std::size_t standing = 0;
    std::uint8_t remaining = 0;
    for (std::uint8_t team = 1; team <= m.rules.team_count && team < m.team_scores.size(); ++team) {
        if (teamOut(team)) continue;
        ++standing;
        remaining = team;
    }
    if (standing > 1) return std::nullopt;
    return remaining;
}

void MatchCall::endContinuousMatch(std::optional<std::uint8_t> winner_override) {
    std::array<std::int64_t, k_max_teams + 1> const scores = verdictScores();
    enterPhase(MatchPhase::k_intermission);
    MatchState& m = match();
    ++m.round_index;
    m.overtime = OvertimeKind::k_none;
    std::uint8_t winner_team = 0;
    bool shared = false;
    for (std::uint8_t team = 1; team <= m.rules.team_count && team < scores.size(); ++team) {
        if (winner_team == 0 || scores[team] > scores[winner_team]) {
            winner_team = team;
            shared = false;
        } else if (scores[team] == scores[winner_team]) {
            shared = true;
        }
    }
    if (shared) winner_team = 0;
    if (winner_override) winner_team = *winner_override;
    std::optional<std::uint64_t> const leader = bankedLeader(m);
    m_out.events.push_back(MatchEventData{MatchEventKind::k_match_end, m.round_index,
                                          leader.value_or(0), 0, winner_team,
                                          leader ? k_verdict_detail_winner : std::uint8_t{0}});
}

void MatchCall::sliceWarsRoundEndReset(std::uint8_t front) {
    for (std::uint64_t const id : duelists()) removeBody(id);
    m_out.edits.emplace_back(ResetFlags{});
    m_out.edits.emplace_back(ClearDeployables{});
    match().zone_owners = sliceWarsZoneOwners(m_ctx.map.zones.size(), front);
    m_out.edits.emplace_back(RefillPouches{});
}

void MatchCall::sliceWarsHandleCapture(std::uint64_t holder) {
    MatchState& m = match();
    std::uint8_t const winner_team = teamOf(m, holder);
    if (winner_team != 0 && winner_team < m.team_scores.size()) m.team_scores[winner_team] += 1;
    ++m.round_index;
    m_out.events.push_back(MatchEventData{MatchEventKind::k_round_end, m.round_index, holder, 0,
                                          winner_team, k_verdict_detail_winner});
    m_out.events.push_back(MatchEventData{MatchEventKind::k_match_end, m.round_index, holder, 0,
                                          winner_team, k_verdict_detail_winner});
    m.match_over = true;
    m.match_winner = holder;
    enterPhase(MatchPhase::k_intermission);
    m.eliminated.clear();
    std::uint8_t const front =
        sliceWarsFrontOf(m.zone_owners).value_or(sliceWarsInitialFront(m_ctx.map.zones.size()));
    sliceWarsRoundEndReset(front);
}

void MatchCall::endRoundIfDecided() {
    MatchState& m = match();
    std::vector<std::uint64_t> const front = duelists();
    if (front.empty()) return;
    std::vector<std::uint64_t> survivors;
    for (std::uint64_t const id : front) {
        if (!isEliminated(m, id)) survivors.push_back(id);
    }
    bool const time_reached =
        m.rules.time_limit_s > 0 && phaseTicks() >= secondsToTicks(m.rules.time_limit_s);
    if (survivors.size() > 1 && !time_reached) return;

    std::optional<std::uint64_t> const winner =
        survivors.size() == 1 ? std::optional{survivors.front()} : std::nullopt;
    std::uint8_t const winner_team = winner ? teamOf(m, *winner) : 0;
    finishRound(winner, winner_team);
}

void MatchCall::finishRound(std::optional<std::uint64_t> winner, std::uint8_t winner_team) {
    MatchState& m = match();
    if (winner_team != 0 && winner_team < m.team_scores.size()) m.team_scores[winner_team] += 1;
    ++m.round_index;
    m_out.events.push_back(MatchEventData{MatchEventKind::k_round_end, m.round_index,
                                          winner.value_or(0), 0, winner_team,
                                          winner ? k_verdict_detail_winner : std::uint8_t{0}});
    bool const set_won =
        winner_team != 0 && m.rules.score_limit > 0 &&
        m.team_scores[winner_team] >= static_cast<std::int64_t>(m.rules.score_limit);
    if (set_won) {
        m.match_over = true;
        m.match_winner = winner;
        m_out.events.push_back(MatchEventData{MatchEventKind::k_match_end, m.round_index,
                                              winner.value_or(0), 0, winner_team,
                                              winner ? k_verdict_detail_winner : std::uint8_t{0}});
    }
    enterPhase(MatchPhase::k_intermission);
    m.eliminated.clear();
    m_out.edits.emplace_back(RefillPouches{});
    if (m.slice_wars_active) {
        std::size_t const zone_count = m_ctx.map.zones.size();
        std::uint8_t const current_front =
            sliceWarsFrontOf(m.zone_owners).value_or(sliceWarsInitialFront(zone_count));
        sliceWarsRoundEndReset(sliceWarsFrontAfterRound(current_front, zone_count, winner_team));
    }
    if (set_won) recordMatchEnd(winner);
}

bool MatchCall::mapLevel() const {
    ModeRules const& rules = m_out.next.rules;
    return ladderNow() && (rules.match_limit > 0 || rules.map_time_limit_s > 0);
}

void MatchCall::recordMatchEnd(std::optional<std::uint64_t> winner) {
    if (!mapLevel()) return;
    MatchState& m = match();
    ++m.matches_played;
    if (winner) ++m.match_wins[*winner];
    bool const limit_reached = m.rules.match_limit > 0 && m.matches_played >= m.rules.match_limit;
    if (!m.map_deciding && !limit_reached) return;
    MapVerdict const verdict = mapVerdict(m);
    if (verdict.play_out) {
        m.map_deciding = true;
        return;
    }
    endMap(verdict.winner);
}

void MatchCall::endMap(std::optional<std::uint64_t> winner) {
    MatchState& m = match();
    m.map_over = true;
    m.map_deciding = false;
    m.map_winner = winner;
    m.match_over = true;
    m.match_winner = winner;
    if (m.phase != MatchPhase::k_intermission) enterPhase(MatchPhase::k_intermission);
    MatchEventData event{MatchEventKind::k_map_end,
                         m.round_index,
                         winner.value_or(0),
                         0,
                         winner ? teamOf(m, *winner) : std::uint8_t{0},
                         winner ? k_verdict_detail_winner : std::uint8_t{0}};
    if (winner) {
        auto const wins = m.match_wins.find(*winner);
        event.value = wins != m.match_wins.end() ? static_cast<std::int32_t>(wins->second) : 0;
    }
    m_out.events.push_back(event);
}

bool MatchCall::advanceMapClock() {
    MatchState& m = match();
    if (!mapLevel() || m.rules.map_time_limit_s == 0 || m.map_over || m.map_deciding) {
        return false;
    }
    if (ticksBetween(m.map_start_tick, m_now) < secondsToTicks(m.rules.map_time_limit_s)) {
        return false;
    }
    MapVerdict const verdict = mapVerdict(m);
    if (verdict.play_out) {
        m.map_deciding = true;
        return false;
    }
    if (m.phase == MatchPhase::k_live) {
        finishRound(std::nullopt, 0);
    } else {
        enterPhase(MatchPhase::k_intermission);
    }
    endMap(verdict.winner);
    return true;
}

void MatchCall::resetMap() {
    MatchState& m = match();
    m.map_start_tick = m_now;
    m.matches_played = 0;
    m.match_wins.clear();
    m.map_over = false;
    m.map_deciding = false;
    m.map_winner.reset();
}

bool MatchCall::goLiveGatesHold() const {
    if (m_roster.empty()) return false;
    if (shootoutNow()) return shootoutTeamsPresent();
    return !ladderNow() || duelistsPresent();
}

void MatchCall::announceCountdown(std::uint8_t seconds_left) {
    MatchEventData event{MatchEventKind::k_countdown, match().round_index, 0, 0, 0};
    event.value = seconds_left;
    m_out.events.push_back(event);
}

void MatchCall::advanceWarmup() {
    MatchState& m = match();
    std::int64_t const warmup_ticks = secondsToTicks(m.rules.warmup_s);
    std::int64_t const countdown_ticks =
        secondsToTicks(static_cast<std::uint32_t>(k_ready_countdown_s));
    if (m.countdown_left == 0) {
        if (readyTally(m).empty()) {
            if (phaseTicks() >= warmup_ticks && goLiveGatesHold()) goLive();
            return;
        }
        if (readyPassed(m) && goLiveGatesHold() && phaseTicks() + countdown_ticks >= warmup_ticks) {
            m.countdown_left = static_cast<std::uint8_t>(k_ready_countdown_s);
            m.countdown_start_tick = m_now;
            announceCountdown(m.countdown_left);
        }
        return;
    }
    std::int64_t const elapsed = ticksBetween(m.countdown_start_tick, m_now);
    if (elapsed >= countdown_ticks) {
        if (!goLiveGatesHold()) return;
        if (!roundBasedNow()) announceCountdown(0);
        goLive();
        return;
    }
    std::int64_t const left = k_ready_countdown_s - elapsed / secondsToTicks(1);
    if (left >= 1 && left < m.countdown_left) {
        m.countdown_left = static_cast<std::uint8_t>(left);
        announceCountdown(m.countdown_left);
    }
}

void MatchCall::goLive() {
    MatchState& m = match();
    m.countdown_left = 0;
    m.team_scores = startingScores(m.rules);
    m.agent_kills.clear();
    m.flag_hold_ticks.clear();
    m_out.edits.emplace_back(ClearDeployables{});
    m_out.edits.emplace_back(ResetFlags{});
    beginRound();
}

void MatchCall::announceStep(WorldStepEvents const& events) {
    MatchState const& m = m_out.next;
    StepDistances const* const distances = m_ctx.distances;
    for (std::size_t i = 0; i < events.deaths.size(); ++i) {
        DeathEvent const& e = events.deaths[i];
        std::uint8_t detail = k_kill_detail_environment;
        if (e.killer == e.victim) {
            auto const attributed = std::ranges::find_if(
                events.damage.rbegin(), events.damage.rend(), [&](DamageEvent const& damage) {
                    return damage.target_agent == e.victim && damage.amount > 0;
                });
            if (attributed != events.damage.rend()) {
                bool const own_round = attributed->source == DamageSource::k_projectile ||
                                       attributed->source == DamageSource::k_explosion;
                if (attributed->source == DamageSource::k_environment) {
                    detail = k_kill_detail_crater;
                } else if (own_round && attributed->weapon != weapon::WeaponType::k_none) {
                    detail = static_cast<std::uint8_t>(attributed->weapon);
                }
            }
        } else {
            switch (e.cause) {
                case DamageSource::k_melee:
                    detail = weapon::isMeleeWeapon(e.weapon) ? static_cast<std::uint8_t>(e.weapon)
                                                             : k_kill_detail_melee;
                    break;
                case DamageSource::k_environment:
                    detail = k_kill_detail_environment;
                    break;
                case DamageSource::k_collision:
                    detail = k_kill_detail_collision;
                    break;
                case DamageSource::k_projectile:
                case DamageSource::k_explosion:
                    detail = static_cast<std::uint8_t>(e.weapon);
                    break;
            }
        }
        MatchEventData kill{MatchEventKind::k_kill, m.round_index, e.victim, e.killer,
                            teamOf(m, e.killer)};
        kill.detail = detail;
        kill.value = e.midair ? k_kill_value_midair : 0;
        if (distances != nullptr && i < distances->death_mm.size()) {
            kill.distance_mm = distances->death_mm[i];
        }
        m_out.events.push_back(kill);
    }
    for (std::size_t i = 0; i < events.flags.size(); ++i) {
        FlagEvent const& e = events.flags[i];
        MatchEventKind kind;
        std::uint8_t detail = 0;
        switch (e.kind) {
            case FlagEventKind::k_grabbed:
                kind = MatchEventKind::k_flag_taken;
                if (e.origin == FlagEventOrigin::k_ground) detail = 1;
                if (e.origin == FlagEventOrigin::k_air) detail = 2;
                break;
            case FlagEventKind::k_returned:
                kind = MatchEventKind::k_flag_returned;
                if (e.origin == FlagEventOrigin::k_timer) detail = 1;
                if (e.origin == FlagEventOrigin::k_air) detail = 2;
                break;
            case FlagEventKind::k_captured:
                kind = MatchEventKind::k_flag_captured;
                break;
            case FlagEventKind::k_dropped:
            case FlagEventKind::k_thrown:
                kind = MatchEventKind::k_flag_dropped;
                detail = e.kind == FlagEventKind::k_thrown ? 1 : 0;
                break;
            default:
                continue;
        }
        std::uint64_t const subject = e.origin == FlagEventOrigin::k_timer ? 0 : e.agent;
        bool const owned_by_zone =
            e.zone_index >= 0 && static_cast<std::size_t>(e.zone_index) < m.zone_owners.size();
        std::uint8_t const flag_team =
            owned_by_zone ? m.zone_owners[static_cast<std::size_t>(e.zone_index)] : e.flag_team;
        MatchEventData event{kind, m.round_index, subject, 0, flag_team, detail};
        event.zone_index = e.zone_index;
        if (kind == MatchEventKind::k_flag_taken) {
            auto const grabber = std::ranges::find_if(
                m_ctx.world.agents,
                [&](PlayerState const& a) { return a.spawn.agent_id == e.agent; });
            if (grabber != m_ctx.world.agents.end()) event.value = speedMmS(*grabber);
        }
        if (distances != nullptr && i < distances->flag_mm.size()) {
            event.distance_mm = distances->flag_mm[i];
        }
        m_out.events.push_back(event);
    }
}

void MatchCall::advanceClock() {
    MatchState& m = match();
    if (advanceMapClock()) return;
    switch (m.phase) {
        case MatchPhase::k_warmup:
            if (ladderNow()) promoteFromQueue();
            advanceWarmup();
            break;
        case MatchPhase::k_live: {
            if (roundBasedNow()) {
                if (shootoutNow()) {
                    advanceShootout();
                    break;
                }
                if (!ladderNow()) break;
                if (m.slice_wars_active) {
                    if (auto const capturer =
                            sliceWarsCapturer(m_ctx.map, m.zone_owners, m_ctx.world)) {
                        sliceWarsHandleCapture(*capturer);
                        break;
                    }
                }
                endRoundIfDecided();
                break;
            }
            if (m.rules.scoring == ScoringKind::k_lives) {
                if (std::optional<std::uint8_t> const remaining = livesRemainingTeam()) {
                    endContinuousMatch(remaining);
                    break;
                }
            }
            if (m.rules.team_count == 0) {
                if (m.rules.scoring == ScoringKind::k_kills && m.rules.score_limit > 0) {
                    bool const reached = std::ranges::any_of(m.agent_kills, [&](auto const& entry) {
                        return entry.second >= static_cast<std::int64_t>(m.rules.score_limit);
                    });
                    if (reached) {
                        // ISSUE 26-11-03-20 a tied top tally should go to sudden death.
                        endContinuousMatch();
                        break;
                    }
                }
            } else {
                bool const score_reached =
                    m.rules.scoring != ScoringKind::k_none &&
                    m.rules.scoring != ScoringKind::k_lives && m.rules.score_limit > 0 &&
                    std::ranges::any_of(m.team_scores, [&](std::int64_t score) {
                        return score >= static_cast<std::int64_t>(m.rules.score_limit);
                    });
                if (score_reached) {
                    endContinuousMatch();
                    break;
                }
            }
            switch (m.overtime) {
                case OvertimeKind::k_none:
                    if (m.rules.time_limit_s > 0 &&
                        phaseTicks() >= secondsToTicks(m.rules.time_limit_s)) {
                        applyOvertimeVerdict(currentOvertimeVerdict(false));
                    }
                    break;
                case OvertimeKind::k_sudden_death:
                    if (!scoresTied(verdictScores(), m.rules.team_count)) {
                        endContinuousMatch();
                        break;
                    }
                    if (m.rules.overtime_min > 0 &&
                        ticksBetween(m.overtime_start_tick, m_now) >=
                            secondsToTicks(static_cast<std::uint32_t>(m.rules.overtime_min) *
                                           60U)) {
                        m.sudden_death_spent = true;
                        applyOvertimeVerdict(currentOvertimeVerdict(true));
                    }
                    break;
                case OvertimeKind::k_flag_held:
                    if (!decidingFlagHeld(m.team_scores, m.rules.team_count, carriedFlags())) {
                        applyOvertimeVerdict(currentOvertimeVerdict(m.sudden_death_spent));
                    }
                    break;
            }
            break;
        }
        case MatchPhase::k_intermission:
            if (phaseTicks() < secondsToTicks(m.rules.intermission_s)) break;
            if (ladderNow() && !m.match_over) {
                promoteFromQueue();
                if (m.queue.size() >= static_cast<std::size_t>(m.rules.team_count)) {
                    if (duelistsPresent()) beginRound();
                    break;
                }
                m.match_winner.reset();
            }
            if (shootoutNow() && !m.match_over) {
                if (shootoutTeamsManned()) {
                    beginRound();
                    break;
                }
                m.match_winner.reset();
            }
            enterPhase(MatchPhase::k_warmup);
            m.ready.clear();
            m.ready_forced = false;
            m.countdown_left = 0;
            m.team_scores = startingScores(m.rules);
            m.agent_kills.clear();
            m.flag_hold_ticks.clear();
            if (roundBasedNow()) {
                if (ladderNow()) rotateQueue(m.match_winner);
                m.match_winner.reset();
                m.match_over = false;
                m.round_index = 0;
            }
            if (shootoutNow()) clearShootout();
            if (m.map_over) resetMap();
            if (m.slice_wars_active) {
                std::uint8_t const front = sliceWarsInitialFront(m_ctx.map.zones.size());
                m.zone_owners = sliceWarsZoneOwners(m_ctx.map.zones.size(), front);
                m_out.edits.emplace_back(ResetFlags{});
                m_out.edits.emplace_back(ClearDeployables{});
            }
            m_out.edits.emplace_back(RefillPouches{});
            break;
    }
}

void MatchCall::step(WorldStepEvents const& events) {
    MatchState& m = match();
    m_out.events = std::move(m.pending_events);
    m.pending_events.clear();
    announceStep(events);
    if (m.rules.kind == ModeKind::k_roam) {
        m.phase = MatchPhase::k_live;
        m.phase_start_tick = m_now;
        return;
    }
    if (m.rules.scoring == ScoringKind::k_kills) {
        for (DeathEvent const& e : events.deaths) {
            if (e.killer == e.victim) continue;
            std::uint32_t const points = flagKillMultiplier(m.rules, m_ctx.world, e.killer);
            if (points == 0) continue;
            std::uint8_t const team = teamOf(m, e.killer);
            if (team < m.team_scores.size()) m.team_scores[team] += points;
            if (m.rules.team_count == 0) m.agent_kills[e.killer] += points;
        }
        if (m.rules.team_count == 0 && m.rules.flag_hold_score > 0) {
            for (FlagState const& flag : m_ctx.world.flags) {
                if (flag.live.phase != FlagPhase::k_carried) continue;
                std::uint32_t& ticks = m.flag_hold_ticks[flag.live.holder];
                if (++ticks < k_ticks_per_second) continue;
                ticks = 0;
                m.agent_kills[flag.live.holder] += m.rules.flag_hold_score;
                m.team_scores[0] += m.rules.flag_hold_score;
            }
        }
    }
    if (m.rules.scoring == ScoringKind::k_captures) {
        for (FlagEvent const& e : events.flags) {
            if (e.kind != FlagEventKind::k_captured || e.zone_index != k_flag_no_zone) continue;
            if (e.agent_team < m.team_scores.size()) m.team_scores[e.agent_team] += 1;
        }
    }
    if (m.rules.scoring == ScoringKind::k_lives && m.phase == MatchPhase::k_live) {
        for (DeathEvent const& e : events.deaths) {
            std::uint8_t const team = teamOf(m, e.victim);
            if (team == 0 || team > m.rules.team_count || team >= m.team_scores.size()) continue;
            std::int64_t const cost = e.killer != e.victim && teamOf(m, e.killer) != team
                                          ? flagKillMultiplier(m.rules, m_ctx.world, e.killer)
                                          : 1;
            m.team_scores[team] = std::max<std::int64_t>(0, m.team_scores[team] - cost);
        }
    }
    if (ladderNow() && m.phase == MatchPhase::k_live) {
        for (DeathEvent const& e : events.deaths) {
            if (!isQueued(e.victim) || isEliminated(m, e.victim)) continue;
            m.eliminated.push_back(e.victim);
            m_out.events.push_back(MatchEventData{MatchEventKind::k_elimination, m.round_index,
                                                  e.victim, e.killer, 0});
        }
    }
    if (shootoutNow() && m.phase == MatchPhase::k_live) eliminateShootoutFighters(events);
    advanceClock();
    bool const flags_reset = std::ranges::any_of(m_out.edits, [](WorldEdit const& edit) {
        return std::holds_alternative<ResetFlags>(edit);
    });
    for (FlagState const& flag : m_ctx.world.flags) {
        std::int32_t const zone = flag.spawn.zone_index;
        if (zone < 0 || static_cast<std::size_t>(zone) >= m.zone_owners.size()) continue;
        m.zone_owners[static_cast<std::size_t>(zone)] = flags_reset ? 0 : flag.live.owner_team;
    }
}

}  // namespace

// ISSUE 27-01-01-10 A CTF with kill scoring would pay for side base flags
std::uint32_t flagKillMultiplier(ModeRules const& rules, WorldState const& world,
                                 std::uint64_t killer) {
    return flagIndexHeldBy(world.flags, killer).has_value() ? rules.flag_kill_holder
                                                            : rules.flag_kill_others;
}

std::optional<std::uint64_t> bankedLeader(MatchState const& m) {
    if (m.rules.team_count != 0 || m.rules.scoring != ScoringKind::k_kills) return std::nullopt;
    std::int64_t best = 0;
    std::uint64_t leader = 0;
    bool shared = false;
    for (auto const& [agent, kills] : m.agent_kills) {
        if (kills > best) {
            best = kills;
            leader = agent;
            shared = false;
        } else if (kills == best) {
            shared = true;
        }
    }
    if (shared || best <= 0) return std::nullopt;
    return leader;
}

MatchStep stepMatch(MatchState const& prev, WorldStepEvents const& events,
                    MatchContext const& ctx) {
    MatchCall call(prev, ctx);
    call.step(events);
    return call.take();
}

MatchStep applyMatchAction(MatchState const& prev, MatchAction const& action,
                           MatchContext const& ctx) {
    MatchCall call(prev, ctx);
    bool accepted = true;
    std::uint8_t team_id = 0;
    std::visit(
        [&](auto const& a) {
            using Action = std::decay_t<decltype(a)>;
            if constexpr (std::is_same_v<Action, SetModeRules>) {
                call.setModeRules(a.rules);
            } else if constexpr (std::is_same_v<Action, AssignTeam>) {
                accepted = call.assignTeam(a.agent_id, a.team_id);
            } else if constexpr (std::is_same_v<Action, AssignSpectator>) {
                call.assignSpectator(a.agent_id);
            } else if constexpr (std::is_same_v<Action, AssignAutoTeam>) {
                team_id = call.chooseAutoTeam({});
                std::ignore = call.assignTeam(a.agent_id, team_id);
            } else if constexpr (std::is_same_v<Action, ChooseAutoTeam>) {
                team_id = call.chooseAutoTeam(a.reserved);
            } else if constexpr (std::is_same_v<Action, JoinQueue>) {
                call.joinQueue(a.agent_id);
            } else if constexpr (std::is_same_v<Action, LeaveQueue>) {
                call.leaveQueue(a.agent_id);
            } else if constexpr (std::is_same_v<Action, RecordTeam>) {
                if (a.team_id != 0) {
                    call.next().teams[a.agent_id] = a.team_id;
                } else {
                    call.next().teams.erase(a.agent_id);
                }
            } else if constexpr (std::is_same_v<Action, ForgetAgent>) {
                call.next().teams.erase(a.agent_id);
            } else if constexpr (std::is_same_v<Action, Forfeit>) {
                accepted = call.forfeit(a.agent_id);
            } else if constexpr (std::is_same_v<Action, SetReady>) {
                accepted = prev.phase == MatchPhase::k_warmup && readyCounts(prev, a.agent_id);
                if (accepted) {
                    std::vector<std::uint64_t>& ready = call.next().ready;
                    if (!a.ready) {
                        std::erase(ready, a.agent_id);
                    } else if (std::ranges::find(ready, a.agent_id) == ready.end()) {
                        ready.push_back(a.agent_id);
                    }
                }
            } else if constexpr (std::is_same_v<Action, ForceReady>) {
                accepted = prev.phase == MatchPhase::k_warmup;
                if (accepted) call.next().ready_forced = true;
            } else if constexpr (std::is_same_v<Action, SkipFighter>) {
                accepted = call.skipFighter(a.agent_id);
            }
        },
        action);
    if (!accepted) {
        MatchStep refused;
        refused.next = prev;
        refused.accepted = false;
        return refused;
    }
    MatchStep out = call.take();
    out.team_id = team_id;
    return out;
}

std::array<std::int64_t, k_max_teams + 1> startingScores(ModeRules const& rules) {
    std::array<std::int64_t, k_max_teams + 1> scores{};
    if (rules.scoring != ScoringKind::k_lives) return scores;
    for (std::size_t team = 1; team <= rules.team_count && team < scores.size(); ++team) {
        scores[team] = static_cast<std::int64_t>(rules.score_limit);
    }
    return scores;
}

std::array<std::int64_t, k_max_teams + 1> livesStandings(MatchState const& match,
                                                         WorldState const& world) {
    std::array<std::int64_t, k_max_teams + 1> out{};
    for (std::uint8_t team = 1; team <= match.rules.team_count && team < out.size(); ++team) {
        if (teamPopulation(match, world, team) == 0) continue;
        auto const bodies = std::ranges::count_if(
            world.agents, [&](PlayerState const& a) { return a.spawn.team_id == team; });
        out[team] = match.team_scores[team] + static_cast<std::int64_t>(bodies);
    }
    return out;
}

MapVerdict mapVerdict(MatchState const& match) {
    std::vector<std::uint64_t> candidates;
    for (auto const& entry : match.match_wins) candidates.push_back(entry.first);
    for (std::uint64_t const id : match.queue) {
        if (std::ranges::find(candidates, id) == candidates.end()) candidates.push_back(id);
    }
    if (candidates.empty()) return MapVerdict{};
    auto const wins_of = [&](std::uint64_t id) -> std::uint32_t {
        auto const it = match.match_wins.find(id);
        return it != match.match_wins.end() ? it->second : 0;
    };
    std::uint32_t best = 0;
    for (std::uint64_t const id : candidates) best = std::max(best, wins_of(id));
    std::vector<std::uint64_t> leaders;
    for (std::uint64_t const id : candidates) {
        if (wins_of(id) == best) leaders.push_back(id);
    }
    if (leaders.size() == 1) return MapVerdict{false, leaders.front()};
    std::size_t const slots = std::min<std::size_t>(match.rules.team_count, match.queue.size());
    auto const ladder_index = [&](std::uint64_t id) {
        return static_cast<std::size_t>(std::ranges::find(match.queue, id) - match.queue.begin());
    };
    if (std::ranges::all_of(leaders, [&](std::uint64_t id) { return ladder_index(id) < slots; })) {
        return MapVerdict{true, std::nullopt};
    }
    std::uint64_t const winner =
        *std::ranges::min_element(leaders, [&](std::uint64_t a, std::uint64_t b) {
            return std::pair{ladder_index(a), a} < std::pair{ladder_index(b), b};
        });
    return MapVerdict{false, winner};
}

bool isReady(MatchState const& match, std::uint64_t agent_id) {
    return std::ranges::find(match.ready, agent_id) != match.ready.end();
}

bool readyCounts(MatchState const& match, std::uint64_t agent_id) {
    if (std::ranges::find(match.queue, agent_id) == match.queue.end()) return false;
    std::uint8_t const team = teamOf(match, agent_id);
    if (match.rules.team_count == 0) return team == 0;
    return team >= 1 && team <= match.rules.team_count;
}

std::vector<ReadyTally> readyTally(MatchState const& match) {
    std::map<std::uint8_t, ReadyTally> rows;
    for (std::uint64_t const id : match.queue) {
        if (!readyCounts(match, id)) continue;
        std::uint8_t const team = teamOf(match, id);
        ReadyTally& row = rows[team];
        row.team_id = team;
        ++row.humans;
        if (isReady(match, id)) ++row.ready;
    }
    std::vector<ReadyTally> out;
    for (auto const& entry : rows) out.push_back(entry.second);
    return out;
}

bool readyPassed(MatchState const& match) {
    if (match.ready_forced) return true;
    return std::ranges::all_of(readyTally(match),
                               [](ReadyTally const& row) { return 2 * row.ready > row.humans; });
}

std::uint8_t teamOf(MatchState const& match, std::uint64_t agent_id) {
    auto const it = match.teams.find(agent_id);
    return it != match.teams.end() ? it->second : 0;
}

bool isEliminated(MatchState const& match, std::uint64_t agent_id) {
    return std::ranges::find(match.eliminated, agent_id) != match.eliminated.end();
}

bool roundBased(MatchState const& match) { return match.rules.life == LifeKind::k_round_based; }

bool ladderRounds(MatchState const& match) {
    return usesLadder(match.rules.kind, match.rules.life);
}

std::optional<std::uint8_t> sliceWarsFront(MatchState const& match) {
    if (!match.slice_wars_active) return std::nullopt;
    return sliceWarsFrontOf(match.zone_owners);
}

std::size_t teamPopulation(MatchState const& match, WorldState const& world, std::uint8_t team_id) {
    auto const has_body = [&](std::uint64_t id) {
        return std::ranges::any_of(world.agents,
                                   [&](PlayerState const& a) { return a.spawn.agent_id == id; });
    };
    auto const on_team = std::ranges::count_if(
        world.agents, [&](PlayerState const& a) { return a.spawn.team_id == team_id; });
    auto const waiting = std::ranges::count_if(match.queue, [&](std::uint64_t id) {
        return teamOf(match, id) == team_id && !has_body(id);
    });
    return static_cast<std::size_t>(on_team + waiting);
}

std::int64_t phaseEndsNs(MatchState const& match, TickPoint now) {
    std::uint32_t duration_s = 0;
    switch (match.phase) {
        case MatchPhase::k_warmup:
            if (match.countdown_left > 0) {
                std::int64_t const remaining = std::max<std::int64_t>(
                    0, secondsToTicks(static_cast<std::uint32_t>(k_ready_countdown_s)) -
                           ticksBetween(match.countdown_start_tick, now));
                return toNanos(now) + remaining * k_physics_tick_ns;
            }
            if (!readyTally(match).empty()) return 0;
            duration_s = match.rules.warmup_s;
            break;
        case MatchPhase::k_live:
            if (match.overtime == OvertimeKind::k_flag_held) return 0;
            if (match.overtime == OvertimeKind::k_sudden_death) {
                if (match.rules.overtime_min <= 0) return 0;
                std::int64_t const overtime_ticks =
                    secondsToTicks(static_cast<std::uint32_t>(match.rules.overtime_min) * 60U);
                std::int64_t const remaining = std::max<std::int64_t>(
                    0, overtime_ticks - ticksBetween(match.overtime_start_tick, now));
                return toNanos(now) + remaining * k_physics_tick_ns;
            }
            if (match.rules.kind == ModeKind::k_shootout) {
                if (match.rules.time_limit_s == 0) return 0;
                std::int64_t const bout = ticksBetween(match.bout_start_tick, now);
                std::int64_t const limit = secondsToTicks(match.rules.time_limit_s);
                if (bout >= limit) return 0;
                return toNanos(now) + (limit - bout) * k_physics_tick_ns;
            }
            if (ladderRounds(match) && match.rules.time_limit_s == 0 &&
                match.rules.map_time_limit_s > 0 && !match.map_over) {
                if (match.map_deciding) return 0;
                std::int64_t const remaining =
                    std::max<std::int64_t>(0, secondsToTicks(match.rules.map_time_limit_s) -
                                                  ticksBetween(match.map_start_tick, now));
                return toNanos(now) + remaining * k_physics_tick_ns;
            }
            duration_s = match.rules.time_limit_s;
            break;
        case MatchPhase::k_intermission:
            duration_s = match.rules.intermission_s;
            break;
    }
    if (duration_s == 0) return 0;
    std::int64_t const remaining_ticks = std::max<std::int64_t>(
        0, secondsToTicks(duration_s) - ticksBetween(match.phase_start_tick, now));
    return toNanos(now) + remaining_ticks * k_physics_tick_ns;
}

}  // namespace unbound
