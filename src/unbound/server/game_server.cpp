#include "src/unbound/server/game_server.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/server/slice_wars.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

namespace {
// Per-agent bound on buffered tick-tagged inputs: 64 ticks = 0.64s of lead at
// 100 Hz, far beyond any sane client lead -- past it the oldest queued entry
// is dropped so a runaway/hostile sender can't grow the buffer without limit.
constexpr std::size_t k_max_queued_inputs_per_agent = 64;

// The phase clock's own tick rate: the fixed physics tick, never a wall
// clock -- ModeRules' *_s fields are seconds, converted here at the boundary.
constexpr std::int64_t k_ticks_per_second = 1'000'000'000LL / k_physics_tick_ns;
std::int64_t secondsToTicks(std::uint32_t seconds) {
    return static_cast<std::int64_t>(seconds) * k_ticks_per_second;
}

// Whether `text` has a character postChat will actually show someone --
// sanitizeChatText already strips control bytes, so the only whitespace left
// to reject here is a run of plain spaces.
bool hasVisibleContent(std::string_view text) {
    return std::any_of(text.begin(), text.end(),
                       [](char c) { return std::isspace(static_cast<unsigned char>(c)) == 0; });
}
}  // namespace

GameServer::GameServer(GameMap map, Slice slice, std::size_t history_capacity)
    : m_map(std::move(map)), m_history(history_capacity) {
    m_world.rules.slice = slice;
    m_world.tick = tickFromNanos(0);
    if (m_world.flags.empty()) m_world.flags = initialFlags(m_map);
    // Baseline (tick 0, before any input) so a rewind can reach the start.
    m_history.record(m_world, WorldInput{});
}

GameServer::GameServer(GameMap map, WorldState initial, std::size_t history_capacity)
    : m_map(std::move(map)), m_world(std::move(initial)), m_history(history_capacity) {
    // Continue future id assignment past the highest id already in the world.
    for (PlayerState const& agent : m_world.agents) {
        m_next_agent_id = std::max(m_next_agent_id, agent.spawn.agent_id + 1);
        if (agent.spawn.team_id != 0) m_teams[agent.spawn.agent_id] = agent.spawn.team_id;
        m_names[agent.spawn.agent_id] = std::string(botDisplayName(agent.spawn.suit_type));
    }
    for (DeployableState const& deployable : m_world.deployables) {
        m_world.next_deployable_id = std::max(m_world.next_deployable_id, deployable.spawn.id + 1);
    }
    // A pre-composed world (the listen-server/host flow) already carries its own flags when given
    // (e.g. a rehydrated snapshot); only a genuinely empty vector is seeded from the map, so a
    // caller's own composed flags are never overwritten.
    if (m_world.flags.empty()) m_world.flags = initialFlags(m_map);
    m_history.record(m_world, WorldInput{});
}

void GameServer::resetWorld(GameMap map, WorldState initial) {
    m_map = std::move(map);
    m_world = std::move(initial);
    if (m_world.flags.empty()) m_world.flags = initialFlags(m_map);
    m_presentation = WorldPresentation{};
    m_history.clear();
    m_history.record(m_world, WorldInput{});
    m_inputs.clear();
    m_authored.clear();
    m_controls.clear();
    m_queued_controls.clear();
    m_queued_actions.clear();
    m_late_actions.clear();
    m_highest_action_seq.clear();
    m_verdicts.clear();

    m_pending_loadout_changes.clear();
    for (PlayerState const& agent : m_world.agents) {
        recordLoadoutChange(agent.spawn.agent_id, agent.spawn.loadout);
        if (agent.spawn.team_id != 0) {
            m_teams[agent.spawn.agent_id] = agent.spawn.team_id;
        } else {
            m_teams.erase(agent.spawn.agent_id);
        }
    }
    m_late_controls_dropped = 0;
    m_late_actions_applied = 0;
    m_actions_rejected = 0;
    m_stats.clear();
    for (std::uint64_t const departed_id : m_departed) {
        m_names.erase(departed_id);
    }
    m_departed.clear();
    m_agent_uid.clear();
    m_uid_owner.clear();
    m_eliminated.clear();
    m_pouches.clear();
    m_match_over = false;
    m_match_winner = 0;
    setModeRules(m_rules);
}

std::uint64_t GameServer::addDeployable(DeployableState state) {
    if (state.spawn.half_extents.x <= 0 * mm || state.spawn.half_extents.y <= 0 * mm ||
        state.spawn.half_extents.z <= 0 * mm) {
        return 0;
    }
    if (state.live.hitpoints < 1 || state.live.hitpoints > state.spawn.hitpoints_max) return 0;
    if (state.spawn.shield_max < 0) return 0;
    if (state.live.shield < 0 || state.live.shield > state.spawn.shield_max) return 0;
    if (state.spawn.team_id != 0 && state.spawn.team_id > k_max_teams) return 0;
    if (static_cast<std::size_t>(state.spawn.kind) >= k_deployable_kind_count) return 0;

    std::uint64_t const id = state.spawn.id != 0 ? state.spawn.id : m_world.next_deployable_id;
    state.spawn.id = id;
    m_world.next_deployable_id = std::max(m_world.next_deployable_id, id + 1);

    for (DeployableState& existing : m_world.deployables) {
        if (existing.spawn.id == id) {
            existing = state;
            return id;
        }
    }
    m_world.deployables.push_back(state);
    return id;
}

bool GameServer::removeDeployable(std::uint64_t id) {
    return std::erase_if(m_world.deployables,
                         [id](DeployableState const& d) { return d.spawn.id == id; }) > 0;
}

std::uint64_t GameServer::addAgent(PlayerState initial, std::uint64_t uid) {
    std::uint64_t const id = m_next_agent_id++;
    initial.spawn.agent_id = id;
    // Its first collision sweep must not start from wherever the default prev_position points.
    initial.live.body.prev_position = initial.live.body.position;
    applyTeam(initial);
    m_names[id] = std::string(botDisplayName(initial.spawn.suit_type));
    recordLoadoutChange(id, initial.spawn.loadout);
    m_world.agents.push_back(std::move(initial));
    setAgentUid(id, uid);
    return id;
}

void GameServer::setAgentName(std::uint64_t agent_id, std::string name) {
    if (name.empty()) return;
    m_names[agent_id] = std::move(name);
}

std::string GameServer::nameOf(std::uint64_t agent_id) const {
    auto const it = m_names.find(agent_id);
    return it != m_names.end() ? it->second : std::string();
}

bool GameServer::isPresent(std::uint64_t agent_id) const {
    return m_departed.find(agent_id) == m_departed.end();
}

void foldStats(PlayerStats& into, PlayerStats const& from) {
    into.kills += from.kills;
    into.deaths += from.deaths;
    into.damage_dealt += from.damage_dealt;
    into.damage_taken += from.damage_taken;
    into.captures += from.captures;
    into.returns += from.returns;
    into.midairs += from.midairs;
    into.top_speed_mm_s = std::max(into.top_speed_mm_s, from.top_speed_mm_s);
}

void GameServer::setAgentUid(std::uint64_t agent_id, std::uint64_t uid) {
    if (uid == 0) return;  // no stable identity announced -- keyed by agent_id, as before
    auto const owner_it = m_uid_owner.find(uid);
    if (owner_it != m_uid_owner.end() && owner_it->second != agent_id) {
        std::uint64_t const old = owner_it->second;
        if (!isPresent(old)) {
            // old departed: its row folds into agent_id's (adding into whatever agent_id already
            // earned, never overwriting it) and disappears for good. m_agent_uid[old] is erased
            // too, so old can never later be mistaken for a live survivor by removeAgent's own
            // scan (see m_agent_uid's own comment).
            auto const from_it = m_stats.find(old);
            if (from_it != m_stats.end()) foldStats(m_stats[agent_id], from_it->second);
            m_stats.erase(old);
            m_names.erase(old);
            m_departed.erase(old);
            m_teams.erase(old);
            m_agent_uid.erase(old);
            m_uid_owner[uid] = agent_id;
        }
        // old still present: nothing moves now -- the uid's owner stays `old` until one of the
        // two is removed (see removeAgent).
    } else {
        m_uid_owner[uid] = agent_id;
    }
    m_agent_uid[agent_id] = uid;
}

void GameServer::applyTeam(PlayerState& state) const {
    auto const it = m_teams.find(state.spawn.agent_id);
    state.spawn.team_id = it != m_teams.end() ? it->second : 0;
}

bool GameServer::assignTeam(std::uint64_t agent_id, std::uint8_t team_id) {
    if (team_id > m_rules.team_count) return false;
    // A mode WITH teams has no "no team" slot: everyone belongs somewhere.
    // A mode without them (roam/FFA) has team 0 as its only legal value, which
    // the range check above already enforces.
    if (m_rules.team_count > 0 && team_id == 0) return false;
    // No body survives a team CHANGE (an agent that never had an assignment is
    // taking its first one, so nothing is destroyed there): the server owns
    // this, so a client cannot keep its body by simply not cooperating. The
    // player re-enters the funnel and asks for a new spawn.
    auto const previous = m_teams.find(agent_id);
    bool const switching = previous != m_teams.end() && previous->second != team_id;
    m_teams[agent_id] = team_id;
    m_pending_match_events.push_back(
        MatchEventData{MatchEventKind::k_team_joined, m_round_index, agent_id, 0, team_id});
    if (switching) {
        removeBody(agent_id);
        return true;
    }
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id == agent_id) agent.spawn.team_id = team_id;
    }
    return true;
}

void GameServer::assignSpectator(std::uint64_t agent_id) {
    m_teams[agent_id] = k_spectator_team;
    m_pending_match_events.push_back(MatchEventData{MatchEventKind::k_team_joined, m_round_index,
                                                    agent_id, 0, k_spectator_team});
    // A spectator has no body in the world at all -- the mapping above is what
    // survives, and resetAgent refuses to build a new body while it stands.
    removeBody(agent_id);
}

std::uint8_t GameServer::teamOf(std::uint64_t agent_id) const {
    auto const it = m_teams.find(agent_id);
    return it != m_teams.end() ? it->second : 0;
}

std::size_t GameServer::teamPopulation(std::uint8_t team_id) const {
    std::size_t population = 0;
    for (PlayerState const& agent : m_world.agents) {
        if (agent.spawn.team_id == team_id) ++population;
    }
    for (std::uint64_t const id : m_queue) {
        if (teamOf(id) == team_id && !hasBody(id)) ++population;
    }
    return population;
}

std::uint8_t GameServer::chooseAutoTeam(std::vector<std::uint8_t> const& reserved) {
    if (m_rules.team_count == 0) return 0;

    std::vector<std::uint8_t> by_population;
    std::size_t best_population = 0;
    for (std::uint8_t team = 1; team <= m_rules.team_count; ++team) {
        std::size_t const population =
            teamPopulation(team) +
            static_cast<std::size_t>(std::count(reserved.begin(), reserved.end(), team));
        if (by_population.empty() || population < best_population) {
            best_population = population;
            by_population.assign(1, team);
        } else if (population == best_population) {
            by_population.push_back(team);
        }
    }
    if (by_population.size() == 1) return by_population.front();

    std::vector<std::uint8_t> by_score;
    std::int64_t best_score = 0;
    for (std::uint8_t team : by_population) {
        std::int64_t const score = m_team_scores[team];
        if (by_score.empty() || score < best_score) {
            best_score = score;
            by_score.assign(1, team);
        } else if (score == best_score) {
            by_score.push_back(team);
        }
    }
    if (by_score.size() == 1) return by_score.front();

    std::uint8_t const chosen = by_score[m_auto_join_parity % by_score.size()];
    ++m_auto_join_parity;
    return chosen;
}

std::uint8_t GameServer::assignAutoTeam(std::uint64_t agent_id) {
    std::uint8_t const team = chooseAutoTeam({});
    [[maybe_unused]] bool const assigned = assignTeam(agent_id, team);
    return team;
}

void GameServer::joinQueue(std::uint64_t agent_id) {
    if (isQueued(agent_id)) return;
    m_queue.push_back(agent_id);
    // A round-based entrant watches until a warmup promotes it; in every other
    // mode the ladder is inert and the entrant's team is left exactly as it is.
    if (roundBased()) assignSpectator(agent_id);
}

void GameServer::leaveQueue(std::uint64_t agent_id) {
    std::erase(m_queue, agent_id);
    std::erase(m_eliminated, agent_id);
}

bool GameServer::isQueued(std::uint64_t agent_id) const {
    return std::find(m_queue.begin(), m_queue.end(), agent_id) != m_queue.end();
}

bool GameServer::isEliminated(std::uint64_t agent_id) const {
    return std::find(m_eliminated.begin(), m_eliminated.end(), agent_id) != m_eliminated.end();
}

bool GameServer::hasBody(std::uint64_t agent_id) const {
    return std::any_of(m_world.agents.begin(), m_world.agents.end(),
                       [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
}

std::vector<std::uint64_t> GameServer::duelists() const {
    std::size_t const slots = std::min<std::size_t>(m_rules.team_count, m_queue.size());
    return std::vector<std::uint64_t>(m_queue.begin(),
                                      m_queue.begin() + static_cast<std::ptrdiff_t>(slots));
}

bool GameServer::duelistsPresent() const {
    if (m_queue.size() < static_cast<std::size_t>(m_rules.team_count)) return false;
    std::vector<std::uint64_t> const front = duelists();
    return std::all_of(front.begin(), front.end(), [&](std::uint64_t id) { return hasBody(id); });
}

void GameServer::promoteFromQueue() {
    std::size_t const slots = std::min<std::size_t>(m_rules.team_count, m_queue.size());
    for (std::size_t i = 0; i < m_queue.size(); ++i) {
        std::uint64_t const id = m_queue[i];
        std::uint8_t const slot = i < slots ? static_cast<std::uint8_t>(i + 1) : k_spectator_team;
        if (teamOf(id) == slot) continue;
        if (slot == k_spectator_team) {
            assignSpectator(id);
            continue;
        }
        if (assignTeam(id, slot)) {
            m_match_events.push_back(
                MatchEventData{MatchEventKind::k_up_next, m_round_index, id, 0, slot});
        }
    }
}

void GameServer::rotateQueue(std::uint64_t winner) {
    std::vector<std::uint64_t> const beaten_slots = duelists();
    for (std::uint64_t id : beaten_slots) {
        if (id == winner) continue;
        std::erase(m_queue, id);
        m_queue.push_back(id);
    }
}

std::vector<CarriedFlag> GameServer::carriedFlags() const {
    std::vector<CarriedFlag> carried;
    for (FlagState const& flag : m_world.flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        carried.push_back(CarriedFlag{flag.spawn.team_id, teamOf(flag.live.holder)});
    }
    return carried;
}

OvertimeKind GameServer::currentOvertimeVerdict(bool sudden_death_spent) const {
    std::vector<CarriedFlag> const carried = carriedFlags();
    return overtimeVerdict(OvertimeInputs{m_team_scores, m_rules.team_count, carried,
                                          m_rules.overtime_min, sudden_death_spent});
}

// ISSUE 26-09-28-23 CTF overtime test gaps and stale client overtime state
void GameServer::enterOvertime(OvertimeKind kind) {
    m_overtime = kind;
    if (kind == OvertimeKind::k_sudden_death) m_overtime_started_ticks = m_phase_ticks;
    MatchEventData event{MatchEventKind::k_overtime, m_round_index, 0, 0, 0};
    event.detail = static_cast<std::uint8_t>(kind);
    m_match_events.push_back(event);
}

void GameServer::applyOvertimeVerdict(OvertimeKind verdict) {
    if (verdict == OvertimeKind::k_none) {
        endContinuousMatch();
    } else {
        enterOvertime(verdict);
    }
}

void GameServer::endContinuousMatch() {
    m_world.phase = MatchPhase::k_intermission;
    m_phase_ticks = 0;
    ++m_round_index;
    m_overtime = OvertimeKind::k_none;
}

void GameServer::beginRound() {
    m_world.phase = MatchPhase::k_live;
    m_phase_ticks = 0;
    m_overtime = OvertimeKind::k_none;
    m_sudden_death_spent = false;
    m_overtime_started_ticks = 0;
    m_eliminated.clear();
    refillPouchesForNewRound();
    if (!roundBased()) return;
    std::vector<std::uint64_t> const front = duelists();
    m_match_events.push_back(MatchEventData{MatchEventKind::k_round_start, m_round_index,
                                            front.empty() ? 0 : front[0],
                                            front.size() > 1 ? front[1] : 0, 0});
    if (m_slice_wars_active) {
        if (auto const slice_front = sliceWarsFrontOf(m_zone_owners)) {
            if (sliceWarsDefendingTeam(*slice_front, m_map.zones.size())) {
                std::ignore = addDeployable(sliceWarsProtector(m_map, *slice_front));
            }
        }
    }
}

std::uint8_t GameServer::freeArmSlots(std::uint64_t agent_id, suit::SuitType suit, ArmItem item,
                                      weapon::WeaponType weapon) const {
    std::uint8_t const capacity = armCapacity(suit, item);
    std::uint8_t const live_placed =
        livePlacedCountForArm(m_world.deployables, agent_id, item, weapon);
    return static_cast<std::uint8_t>(capacity > live_placed ? capacity - live_placed : 0);
}

void GameServer::refillPouchesForNewRound() {
    m_pouches.clear();
    for (PlayerState& agent : m_world.agents) {
        if (agent.live.vitals.armor <= 0 || agent.live.arm.item == ArmItem::k_flag) continue;
        agent.live.arm.items_ready = freeArmSlots(agent.spawn.agent_id, agent.spawn.suit_type,
                                                  agent.live.arm.item, agent.spawn.arm_weapon);
        agent.live.arm.refill_remaining_ns = 0 * ns;
    }
}

void GameServer::sliceWarsRoundEndReset(std::uint8_t front) {
    for (std::uint64_t id : duelists()) removeBody(id);
    m_world.flags = initialFlags(m_map);
    m_world.deployables.clear();
    m_zone_owners = sliceWarsZoneOwners(m_map.zones.size(), front);
    refillPouchesForNewRound();
}

void GameServer::sliceWarsHandleCapture(std::uint64_t holder) {
    std::uint8_t const winner_team = teamOf(holder);
    if (winner_team != 0 && winner_team < m_team_scores.size()) m_team_scores[winner_team] += 1;
    ++m_round_index;
    m_match_events.push_back(
        MatchEventData{MatchEventKind::k_round_end, m_round_index, holder, 0, winner_team});
    m_match_events.push_back(
        MatchEventData{MatchEventKind::k_match_end, m_round_index, holder, 0, winner_team});
    m_match_over = true;
    m_match_winner = holder;
    m_world.phase = MatchPhase::k_intermission;
    m_phase_ticks = 0;
    m_eliminated.clear();
    std::uint8_t const front =
        sliceWarsFrontOf(m_zone_owners).value_or(sliceWarsInitialFront(m_map.zones.size()));
    sliceWarsRoundEndReset(front);
}

std::optional<ChatLine> GameServer::postChat(std::uint64_t from_agent, ChatScope scope,
                                             std::string_view text) {
    std::string sanitized = sanitizeChatText(text);
    if (!hasVisibleContent(sanitized)) return std::nullopt;
    ChatLine line{from_agent, scope, std::move(sanitized)};
    m_chat.push_back(line);
    while (m_chat.size() > k_max_chat_backlog) m_chat.pop_front();
    return line;
}

bool GameServer::chatVisibleTo(ChatLine const& line, std::uint64_t viewer_agent) const {
    if (line.scope == ChatScope::k_all) return true;
    // Spectator permission rule (deliberate asymmetry, see the declaration):
    // a spectating viewer is let through for every team's line, where a
    // player is gated to its own team below.
    if (teamOf(viewer_agent) == k_spectator_team) return true;
    return teamOf(viewer_agent) == teamOf(line.from_agent);
}

void GameServer::removeAgent(std::uint64_t agent_id) {
    // An id this server never added (no name row, see addAgent) leaves nothing to mark departed
    // -- removing an unknown id is a no-op.
    bool const known = m_names.find(agent_id) != m_names.end();

    // With a uid: fold into another PRESENT agent already carrying it (a live twin, the
    // UNAUTHENTICATED "second claimant" case), rather than leaving a departed row behind for it.
    // At most one scan over m_agent_uid (player-count entries); the LOWEST agent id among every
    // present claimant wins, deterministically, on the rare chance more than one exists.
    auto const uid_it = m_agent_uid.find(agent_id);
    std::uint64_t survivor = 0;
    std::uint64_t const uid = uid_it != m_agent_uid.end() ? uid_it->second : 0;
    if (uid_it != m_agent_uid.end()) {
        for (auto const& [other_id, other_uid] : m_agent_uid) {
            if (other_id == agent_id || other_uid != uid) continue;
            if (!isPresent(other_id)) continue;
            if (survivor == 0 || other_id < survivor) survivor = other_id;
        }
    }
    if (survivor != 0) {
        auto const from_it = m_stats.find(agent_id);
        if (from_it != m_stats.end()) foldStats(m_stats[survivor], from_it->second);
        m_stats.erase(agent_id);
        m_names.erase(agent_id);
        m_teams.erase(agent_id);
        // Erased too, so this id can never later be mistaken for a live survivor by another
        // removeAgent's own scan (see m_agent_uid's own comment -- the phantom-row bug).
        m_agent_uid.erase(agent_id);
        m_uid_owner[uid] = survivor;
    }
    removeBody(agent_id);
    m_pouches.erase(agent_id);
    m_authored.erase(agent_id);
    m_highest_action_seq.erase(agent_id);
    // With no live twin to fold into, the row (m_stats/m_names/m_teams) stays -- only the body
    // and the input bookkeeping go. isPresent(agent_id) now reads false, matching the
    // scoreboard's grey "departed" row until a later setAgentUid folds this row into a
    // rejoining agent (or resetWorld drops it for good).
    if (survivor == 0 && known) m_departed.insert(agent_id);
}

std::optional<ArmPouch> GameServer::carriedPouchFor(std::uint64_t agent_id, suit::SuitType suit,
                                                    ArmItem item) const {
    auto const it = m_pouches.find(agent_id);
    if (it == m_pouches.end()) return std::nullopt;
    return carriedArmPouch(it->second.pouch, m_world.tick - it->second.at, suit, item);
}

void GameServer::removeBody(std::uint64_t agent_id) {
    std::erase_if(m_world.agents,
                  [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
    m_inputs.erase(agent_id);
    dropAuthoredQueues(agent_id);
}

void GameServer::dropAuthoredQueues(std::uint64_t agent_id) {
    m_controls.erase(agent_id);
    m_queued_controls.erase(agent_id);
    auto const queued_it = m_queued_actions.find(agent_id);
    if (queued_it != m_queued_actions.end()) {
        for (auto const& [tick_ns, actions] : queued_it->second) {
            rejectAll(agent_id, actions, ActionRejectReason::k_no_body);
        }
        m_queued_actions.erase(queued_it);
    }
    auto const late_it = m_late_actions.find(agent_id);
    if (late_it != m_late_actions.end()) {
        rejectAll(agent_id, late_it->second, ActionRejectReason::k_no_body);
        m_late_actions.erase(late_it);
    }
}

void GameServer::rejectAll(std::uint64_t agent_id, std::vector<AgentAction> const& actions,
                           ActionRejectReason reason) {
    for (AgentAction const& action : actions) {
        ActionVerdict verdict;
        verdict.seq = action.seq;
        verdict.kind = VerdictKind::k_rejected;
        verdict.reason = reason;
        m_verdicts.emplace_back(agent_id, verdict);
        ++m_actions_rejected;
    }
}

void GameServer::resetAgent(std::uint64_t agent_id, PlayerState state) {
    if (teamOf(agent_id) == k_spectator_team) return;  // a spectator is never spawned
    if (isEliminated(agent_id)) return;                // out for the rest of the round
    if (!armCarriesMines(state.live.arm.item, state.spawn.arm_weapon)) {
        for (DeployableState& d : m_world.deployables) {
            if (d.spawn.kind == DeployableKind::k_mine && d.spawn.owner == agent_id &&
                d.live.hitpoints > 0) {
                d.live.hitpoints = 0;
            }
        }
    }
    std::uint8_t pouch_items = armCapacity(state.spawn.suit_type, state.live.arm.item);
    if (std::optional<ArmPouch> const carried =
            carriedPouchFor(agent_id, state.spawn.suit_type, state.live.arm.item)) {
        pouch_items = carried->items_ready;
        state.live.arm.refill_remaining_ns = carried->refill_remaining;
    }
    state.live.arm.items_ready = std::min(
        pouch_items,
        freeArmSlots(agent_id, state.spawn.suit_type, state.live.arm.item, state.spawn.arm_weapon));
    state.spawn.agent_id = agent_id;
    state.live.body.prev_position = state.live.body.position;
    applyTeam(state);  // the team outlives the body, like the id
    // The old life's inputs must not drive the fresh spawn (a stale held-fire
    // would make it shoot by itself until the next real input arrives).
    m_inputs.erase(agent_id);
    dropAuthoredQueues(agent_id);

    recordLoadoutChange(agent_id, state.spawn.loadout);
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id == agent_id) {
            agent = std::move(state);
            return;
        }
    }
    m_world.agents.push_back(std::move(state));
}

bool GameServer::setAgentWeapons(
    std::uint64_t agent_id, std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
    std::uint8_t current_slot) {
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        if (current_slot >= k_inventory_slot_count) return false;
        if (weapons[current_slot] == weapon::WeaponType::k_none) return false;
        if (!validateLoadout(Loadout{agent.spawn.suit_type, weapons})) return false;
        agent.spawn.loadout.weapons = weapons;
        agent.live.slots.current = current_slot;
        agent.live.slots.cooldown_remaining.fill(0 * ns);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            agent.live.slots.magazine_rounds[i] = magazineRounds(weapons[i]);
        }
        agent.live.slots.magazine_reload_remaining.fill(0 * ns);
        agent.live.slots.spin_ns = 0 * ns;
        recordLoadoutChange(agent_id, agent.spawn.loadout);
        return true;
    }
    return false;
}

bool GameServer::killAgent(std::uint64_t agent_id) {
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        if (agent.live.vitals.armor <= 0) return false;  // already dying this tick
        // Drain the armor and let the ordinary tick do the rest: stepWorld
        // prunes the body and emits the DeathEvent (killer == victim, no damage
        // event to attribute), which is what feeds stats, the ladder and the
        // announcements. No side channel around the death path.
        agent.live.vitals.armor = 0;
        return true;
    }
    return false;
}

bool GameServer::releaseSpawnHold(std::uint64_t agent_id) {
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        if (!agent.spawn.hold_until_release) return false;
        agent.spawn.hold_until_release = false;
        return true;
    }
    return false;
}

void GameServer::setInput(std::uint64_t agent_id, PlayerInputState input) {
    m_inputs[agent_id] = input;
}

void GameServer::setAuthored(std::uint64_t agent_id) { m_authored.insert(agent_id); }

void GameServer::queueControls(std::uint64_t agent_id, PlayerControls controls) {
    std::int64_t const tag_ns = toNanos(controls.tick);
    if (tag_ns <= toNanos(m_world.tick)) {
        // That tick has already been produced -- applying them now would place the controls at
        // a different tick than the client predicted with them.
        ++m_late_controls_dropped;
        return;
    }
    auto& queue = m_queued_controls[agent_id];
    queue[tag_ns] = controls;
    while (queue.size() > k_max_queued_inputs_per_agent) queue.erase(queue.begin());
}

void GameServer::queueActions(std::uint64_t agent_id, std::vector<AgentAction> actions) {
    std::uint64_t& highest_seq = m_highest_action_seq[agent_id];
    for (AgentAction const& action : actions) highest_seq = std::max(highest_seq, action.seq);
    if (!hasBody(agent_id)) {
        rejectAll(agent_id, actions, ActionRejectReason::k_no_body);
        return;
    }
    TickPoint const tick = actions.front().tick;
    if (std::ranges::any_of(actions, [&](AgentAction const& a) { return a.tick != tick; })) {
        rejectAll(agent_id, actions, ActionRejectReason::k_gate_closed);
        return;
    }
    if (tick > m_world.tick) {
        auto& queue = m_queued_actions[agent_id];
        std::vector<AgentAction>& slot = queue[toNanos(tick)];
        slot.insert(slot.end(), actions.begin(), actions.end());
        while (queue.size() > k_max_queued_inputs_per_agent) {
            rejectAll(agent_id, queue.begin()->second, ActionRejectReason::k_too_late);
            queue.erase(queue.begin());
        }
        return;
    }
    std::int64_t const lateness_ticks = toNanos(m_world.tick - tick) / k_physics_tick_ns;
    TickPoint const before_tick = tick - k_physics_tick_ns * ns;
    HistoryEntry const* const before = m_history.at(before_tick);
    HistoryEntry const* const at = m_history.at(tick);
    if (lateness_ticks >= k_action_late_window_ticks || before == nullptr || at == nullptr) {
        rejectAll(agent_id, actions, ActionRejectReason::k_too_late);
        return;
    }
    std::size_t author_index = before->state.agents.size();
    for (std::size_t i = 0; i < before->state.agents.size(); ++i) {
        if (before->state.agents[i].spawn.agent_id == agent_id) author_index = i;
    }
    if (author_index == before->state.agents.size()) {
        rejectAll(agent_id, actions, ActionRejectReason::k_no_body);
        return;
    }
    PlayerControls const controls = author_index < at->input.agent_inputs.size()
                                        ? at->input.agent_inputs[author_index].controls
                                        : PlayerControls{};
    MovementConstraint const constraint = before->state.rules.constraint.clamped()
                                              ? clampedTo(before->state.rules.slice)
                                              : freeHeading();
    std::vector<std::optional<ActionRejectReason>> const judged = checkAuthoredActions(
        before->state.agents[author_index], controls, actions, m_map, constraint);
    TickPoint const applied_at = m_world.tick + k_physics_tick_ns * ns;
    for (std::size_t i = 0; i < actions.size(); ++i) {
        ActionVerdict verdict;
        verdict.seq = actions[i].seq;
        if (judged[i].has_value()) {
            verdict.kind = VerdictKind::k_rejected;
            verdict.reason = *judged[i];
            ++m_actions_rejected;
        } else {
            verdict.kind = VerdictKind::k_applied_late;
            verdict.applied_at = applied_at;
            m_late_actions[agent_id].push_back(actions[i]);
            ++m_late_actions_applied;
        }
        m_verdicts.emplace_back(agent_id, verdict);
    }
}

AgentInput GameServer::authoredInput(std::uint64_t agent_id, std::int64_t produced_ns) {
    auto const controls_it = m_queued_controls.find(agent_id);
    if (controls_it != m_queued_controls.end()) {
        auto& queue = controls_it->second;
        while (!queue.empty() && queue.begin()->first < produced_ns) {
            queue.erase(queue.begin());
            ++m_late_controls_dropped;
        }
        if (!queue.empty() && queue.begin()->first == produced_ns) {
            m_controls[agent_id] = queue.begin()->second;
            queue.erase(queue.begin());
        }
    }
    auto const applied_it = m_controls.find(agent_id);
    PlayerControls const controls =
        applied_it != m_controls.end() ? applied_it->second : PlayerControls{};

    std::vector<AgentAction> actions;
    auto const actions_it = m_queued_actions.find(agent_id);
    if (actions_it != m_queued_actions.end()) {
        auto& queue = actions_it->second;
        while (!queue.empty() && queue.begin()->first < produced_ns) {
            rejectAll(agent_id, queue.begin()->second, ActionRejectReason::k_too_late);
            queue.erase(queue.begin());
        }
        if (!queue.empty() && queue.begin()->first == produced_ns) {
            actions = std::move(queue.begin()->second);
            queue.erase(queue.begin());
        }
    }
    auto const late_it = m_late_actions.find(agent_id);
    if (late_it != m_late_actions.end()) {
        actions.insert(actions.end(), late_it->second.begin(), late_it->second.end());
        m_late_actions.erase(late_it);
    }
    return AgentInput{controls, std::move(actions)};
}

std::uint64_t GameServer::highestActionSeq(std::uint64_t agent_id) const {
    auto const it = m_highest_action_seq.find(agent_id);
    return it != m_highest_action_seq.end() ? it->second : 0;
}

std::vector<std::pair<std::uint64_t, ActionVerdict>> GameServer::takeActionVerdicts() {
    std::vector<std::pair<std::uint64_t, ActionVerdict>> out = std::move(m_verdicts);
    m_verdicts.clear();
    return out;
}

// ISSUE 26-09-26-10 Late-action ordering and fallbacks in step()
WorldState const& GameServer::tick(WorldStepTiming* timing_out,
                                   std::vector<AgentDebugSample>* debug_out) {
    std::int64_t const produced_ns = toNanos(m_world.tick) + k_physics_tick_ns;
    // WorldInput is parallel to WorldState::agents by index, so assemble it in
    // agent order, looking each agent's buffered input up by its stable id.
    WorldInput input;
    input.agent_inputs.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        // An authored agent's controls tagged for exactly the tick being produced win and become
        // its coasting controls; a non-authored agent coasts on its latest setInput.
        if (m_authored.contains(agent.spawn.agent_id)) {
            input.agent_inputs.push_back(authoredInput(agent.spawn.agent_id, produced_ns));
            continue;
        }
        auto const it = m_inputs.find(agent.spawn.agent_id);
        // No input on record yet (a brand-new agent's very first tick, or the tick right after
        // resetAgent -- which deliberately erases the old life's input so a stale held-fire can't
        // drive the fresh spawn) falls back to a neutral PlayerInputState: its select_slot is an
        // edge and empty, so it never switches.
        input.agent_inputs.push_back(it != m_inputs.end() ? it->second : PlayerInputState{});
    }
    std::size_t const agents_before = m_world.agents.size();
    WorldStepEvents events;
    WorldState const before = m_world;
    m_world = stepWorld(m_world, input, m_map, timing_out, &events, debug_out);
    m_presentation = foldWorldPresentation(m_presentation, before, m_world, events);
    m_history.record(m_world, input);
    for (RejectedAction const& rejected : events.rejected_actions) {
        ActionVerdict verdict;
        verdict.seq = rejected.seq;
        verdict.kind = VerdictKind::k_rejected;
        verdict.reason = rejected.reason;
        m_verdicts.emplace_back(rejected.agent_id, verdict);
        ++m_actions_rejected;
    }

    // Authoritative stats from the tick's events + a top-speed sample. Keyed by
    // stable id (persists across respawn); m_stats[...] lazily creates entries.
    for (DamageEvent const& d : events.damage) {
        m_stats[d.target_agent].damage_taken += d.amount;
        if (d.source_owner != d.target_agent) m_stats[d.source_owner].damage_dealt += d.amount;
    }
    for (DamageEvent const& d : events.damage) {
        if (!d.midair) continue;
        if (d.source == DamageSource::k_projectile) {
            m_stats[d.source_owner].midairs += 1;
        } else if (d.source == DamageSource::k_explosion &&
                   std::ranges::none_of(events.damage, [&d](DamageEvent const& other) {
                       return other.midair && other.source == DamageSource::k_projectile &&
                              other.source_owner == d.source_owner &&
                              other.target_agent == d.target_agent;
                   })) {
            m_stats[d.source_owner].midairs += 1;
        }
    }
    for (DeathEvent const& e : events.deaths) {
        m_stats[e.victim].deaths += 1;
        if (e.killer != e.victim) m_stats[e.killer].kills += 1;
    }
    for (FlagEvent const& e : events.flags) {
        if (e.kind == FlagEventKind::k_captured) {
            m_stats[e.agent].captures += 1;
        } else if (e.kind == FlagEventKind::k_returned && e.agent != 0) {
            m_stats[e.agent].returns += 1;
        }
    }
    for (PlayerState const& agent : m_world.agents) {
        std::int64_t const vx = agent.live.body.velocity.x.numerical_value_in(mm / s);
        std::int64_t const vy = agent.live.body.velocity.y.numerical_value_in(mm / s);
        std::int64_t const vz = agent.live.body.velocity.z.numerical_value_in(mm / s);
        auto const speed = static_cast<std::int32_t>(
            std::llround(std::sqrt(static_cast<double>(vx * vx + vy * vy + vz * vz))));
        PlayerStats& stats = m_stats[agent.spawn.agent_id];
        stats.top_speed_mm_s = std::max(stats.top_speed_mm_s, speed);
    }
    // stepWorld prunes dead agents directly (bypassing removeAgent), so sweep
    // their buffered inputs and any still-pending slot grant whenever the
    // roster shrank -- otherwise the maps grow one dead entry per kill.
    // resetAgent re-clears on respawn anyway.
    if (m_world.agents.size() < agents_before) {
        auto const is_present = [&](std::uint64_t id) {
            for (PlayerState const& agent : m_world.agents) {
                if (agent.spawn.agent_id == id) return true;
            }
            return false;
        };
        std::erase_if(m_inputs, [&](auto const& entry) { return !is_present(entry.first); });
        std::erase_if(m_controls, [&](auto const& entry) { return !is_present(entry.first); });
        std::erase_if(m_queued_controls,
                      [&](auto const& entry) { return !is_present(entry.first); });
        std::vector<std::uint64_t> departed_authors;
        for (auto const& [id, queue] : m_queued_actions) {
            if (!is_present(id)) departed_authors.push_back(id);
        }
        for (auto const& [id, late] : m_late_actions) {
            if (!is_present(id)) departed_authors.push_back(id);
        }
        for (std::uint64_t const id : departed_authors) {
            auto const queued_it = m_queued_actions.find(id);
            if (queued_it != m_queued_actions.end()) {
                for (auto const& [tick_ns, actions] : queued_it->second) {
                    rejectAll(id, actions, ActionRejectReason::k_no_body);
                }
                m_queued_actions.erase(queued_it);
            }
            auto const late_it = m_late_actions.find(id);
            if (late_it != m_late_actions.end()) {
                rejectAll(id, late_it->second, ActionRejectReason::k_no_body);
                m_late_actions.erase(late_it);
            }
        }
    }
    for (PlayerState const& agent : m_world.agents) {
        if (agent.live.vitals.armor <= 0) continue;
        ArmPouch const pouch =
            agent.live.arm.item == ArmItem::k_flag
                ? ArmPouch{0, 0 * ns}
                : ArmPouch{agent.live.arm.items_ready, agent.live.arm.refill_remaining_ns};
        m_pouches[agent.spawn.agent_id] = PouchRecord{pouch, m_world.tick};
    }
    advanceMatchPhase(events);
    // Retain the tick's events for consumers (sound) after stats folded them in.
    m_last_events = std::move(events);
    m_loadout_changes.clear();
    for (auto const& [id, loadout] : m_pending_loadout_changes) {
        m_loadout_changes.push_back(AgentLoadoutEntryData{id, loadout});
    }
    m_pending_loadout_changes.clear();
    return m_world;
}

void GameServer::recordLoadoutChange(std::uint64_t agent_id, AgentLoadout const& loadout) {
    m_pending_loadout_changes[agent_id] = loadout;
}

void GameServer::setModeRules(ModeRules const& rules) {
    m_rules = rules;
    m_phase_ticks = 0;
    m_round_index = 0;
    m_team_scores.fill(0);
    m_eliminated.clear();
    m_match_events.clear();
    m_pending_match_events.clear();
    m_match_over = false;
    m_match_winner = 0;
    m_overtime = OvertimeKind::k_none;
    m_sudden_death_spent = false;
    m_overtime_started_ticks = 0;
    // roam is pinned live with no clock (today's free play, unchanged);
    // every other mode starts its match at warmup.
    m_world.phase = m_rules.kind == ModeKind::k_roam ? MatchPhase::k_live : MatchPhase::k_warmup;
    m_world.rules.friendly_fire = m_rules.friendly_fire;
    m_world.rules.flag_return_ns =
        static_cast<std::int64_t>(m_rules.flag_return_s) * 1'000'000'000 * ns;

    m_zone_owners.resize(m_map.zones.size());
    for (std::size_t i = 0; i < m_map.zones.size(); ++i) {
        m_zone_owners[i] = m_map.zones[i].owner_team;
    }
    m_slice_wars_active =
        m_rules.kind == ModeKind::k_slice_wars && !sliceWarsLayoutError(m_map).has_value();
    if (m_slice_wars_active) {
        m_zone_owners =
            sliceWarsZoneOwners(m_map.zones.size(), sliceWarsInitialFront(m_map.zones.size()));
    }
}

std::optional<std::uint8_t> GameServer::sliceWarsFront() const {
    if (!m_slice_wars_active) return std::nullopt;
    return sliceWarsFrontOf(m_zone_owners);
}

std::int64_t GameServer::phaseEndsNs() const {
    std::uint32_t duration_s = 0;
    switch (m_world.phase) {
        case MatchPhase::k_warmup:
            duration_s = m_rules.warmup_s;
            break;
        case MatchPhase::k_live:
            if (m_overtime == OvertimeKind::k_flag_held) return 0;
            if (m_overtime == OvertimeKind::k_sudden_death) {
                if (m_rules.overtime_min <= 0) return 0;
                std::int64_t const overtime_ticks =
                    secondsToTicks(static_cast<std::uint32_t>(m_rules.overtime_min) * 60U);
                std::int64_t const remaining = std::max<std::int64_t>(
                    0, m_overtime_started_ticks + overtime_ticks - m_phase_ticks);
                return toNanos(m_world.tick) + remaining * k_physics_tick_ns;
            }
            duration_s = m_rules.time_limit_s;
            break;
        case MatchPhase::k_intermission:
            duration_s = m_rules.intermission_s;
            break;
    }
    if (duration_s == 0) return 0;  // no clock running (e.g. a score-limit-only live phase)
    std::int64_t const duration_ticks = secondsToTicks(duration_s);
    std::int64_t const remaining_ticks = std::max<std::int64_t>(0, duration_ticks - m_phase_ticks);
    return toNanos(m_world.tick) + remaining_ticks * k_physics_tick_ns;
}

// Warmup -> live -> intermission -> warmup, driven by tick count only (no
// wall-clock -- the server's clock is the tick, as everywhere else). roam is
// the single most important exception: pinned live, no clock at all, so
// today's free play is untouched by this machine entirely.
void GameServer::advanceMatchPhase(WorldStepEvents const& events) {
    m_match_events.clear();
    // Team picks made between ticks (assignTeam/assignSpectator/assignAutoTeam) announce on the
    // very next tick, in every mode -- unlike the round/score machine below, this runs before the
    // roam early-return.
    m_match_events.insert(m_match_events.end(), m_pending_match_events.begin(),
                          m_pending_match_events.end());
    m_pending_match_events.clear();
    // The combat log runs in every mode too: a kill is a kill whether or not this mode scores
    // anything from it. Self-kill (including every environmental death) always reads as detail
    // k_kill_detail_environment, regardless of the actual DamageEvent it was attributed from.
    for (DeathEvent const& e : events.deaths) {
        std::uint8_t detail = k_kill_detail_environment;
        if (e.killer != e.victim) {
            switch (e.cause) {
                case DamageSource::k_melee:
                    detail = k_kill_detail_melee;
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
        MatchEventData kill{MatchEventKind::k_kill, m_round_index, e.victim, e.killer,
                            teamOf(e.killer)};
        kill.detail = detail;
        kill.value = e.midair ? k_kill_value_midair : 0;
        m_match_events.push_back(kill);
    }
    // Flag announcements ride the match-event feed in EVERY mode (a flag stand present in tdm
    // still announces, and so does one in roam free play) -- like the combat log above, and for
    // the same reason, this runs before the roam early-return rather than after it; the gate on
    // whether a capture actually SCORES stays below, on m_rules.scoring alone.
    for (FlagEvent const& e : events.flags) {
        MatchEventKind kind;
        std::uint8_t detail = 0;
        switch (e.kind) {
            case FlagEventKind::k_grabbed:
                kind = MatchEventKind::k_flag_taken;
                break;
            case FlagEventKind::k_returned:
                kind = MatchEventKind::k_flag_returned;
                break;
            case FlagEventKind::k_captured:
                kind = MatchEventKind::k_flag_captured;
                break;
            case FlagEventKind::k_dropped:
            case FlagEventKind::k_thrown:
                // A timed return names no agent (e.agent == 0 there); a drop/throw always names
                // the carrier it left, but the guard mirrors that convention rather than assuming
                // it.
                if (e.agent == 0) continue;
                kind = MatchEventKind::k_flag_dropped;
                detail = e.kind == FlagEventKind::k_thrown ? 1 : 0;
                break;
            default:
                continue;
        }
        MatchEventData event{kind, m_round_index, e.agent, 0, e.flag_team, detail};
        if (kind == MatchEventKind::k_flag_taken) {
            // value = the grabber's speed at the event tick, mm/s -- 0 if it can't be found
            // (should not happen: the grabber has a body the same tick it grabs).
            for (PlayerState const& agent : m_world.agents) {
                if (agent.spawn.agent_id != e.agent) continue;
                std::int64_t const vx = agent.live.body.velocity.x.numerical_value_in(mm / s);
                std::int64_t const vy = agent.live.body.velocity.y.numerical_value_in(mm / s);
                std::int64_t const vz = agent.live.body.velocity.z.numerical_value_in(mm / s);
                event.value = static_cast<std::int32_t>(
                    std::llround(std::sqrt(static_cast<double>(vx * vx + vy * vy + vz * vz))));
                break;
            }
        }
        m_match_events.push_back(event);
    }
    if (m_rules.kind == ModeKind::k_roam) {
        m_world.phase = MatchPhase::k_live;
        return;
    }
    // Kill-scoring modes bank every non-suicide kill into the KILLER's team;
    // a teamless mode (team_count == 0, e.g. arena) lands them all in bucket 0,
    // the shared FFA tally. A spectator can never be a killer, so its sentinel
    // team never indexes the table.
    if (m_rules.scoring == ScoringKind::k_kills) {
        for (DeathEvent const& e : events.deaths) {
            if (e.killer == e.victim) continue;
            std::uint8_t const team = teamOf(e.killer);
            if (team < m_team_scores.size()) m_team_scores[team] += 1;
        }
    }
    // Capture-scoring modes (ctf, roughball) bank each k_captured flag event into the CAPTURER's
    // own team (physics/flag_step.hpp's resolveFlagTouches already stamped it); a capture under
    // any other scoring kind (e.g. a flag stand present in tdm, or roam) never
    // scores.
    if (m_rules.scoring == ScoringKind::k_captures) {
        for (FlagEvent const& e : events.flags) {
            if (e.kind != FlagEventKind::k_captured) continue;
            if (e.agent_team < m_team_scores.size()) m_team_scores[e.agent_team] += 1;
        }
    }
    // Round-based elimination: an entrant that dies inside a live round is out
    // of it. Warmup is free play (a death there costs nothing), and only ladder
    // entrants are eliminated -- a bot dying never ends a round.
    if (roundBased() && m_world.phase == MatchPhase::k_live) {
        for (DeathEvent const& e : events.deaths) {
            if (!isQueued(e.victim) || isEliminated(e.victim)) continue;
            m_eliminated.push_back(e.victim);
            m_match_events.push_back(MatchEventData{MatchEventKind::k_elimination, m_round_index,
                                                    e.victim, e.killer, 0});
        }
    }
    ++m_phase_ticks;
    switch (m_world.phase) {
        case MatchPhase::k_warmup:
            // The ladder's front takes the duelist slots while warmup runs, so a
            // promotion can never land mid-round.
            if (roundBased()) promoteFromQueue();
            // Free play until warmup elapses AND someone is actually here --
            // a match must not go live against an empty server. A round-based
            // mode additionally waits for every duelist slot to have a body.
            if (m_phase_ticks >= secondsToTicks(m_rules.warmup_s) && !m_world.agents.empty() &&
                (!roundBased() || duelistsPresent())) {
                beginRound();
            }
            break;
        case MatchPhase::k_live: {
            if (roundBased()) {
                if (m_slice_wars_active) {
                    if (auto const capturer = sliceWarsCapturer(m_map, m_zone_owners, m_world)) {
                        sliceWarsHandleCapture(*capturer);
                        break;
                    }
                }
                endRoundIfDecided();
                break;
            }
            bool const score_reached =
                m_rules.scoring != ScoringKind::k_none && m_rules.score_limit > 0 &&
                std::any_of(m_team_scores.begin(), m_team_scores.end(), [&](std::int64_t score) {
                    return score >= static_cast<std::int64_t>(m_rules.score_limit);
                });
            if (score_reached) {
                endContinuousMatch();
                break;
            }
            switch (m_overtime) {
                case OvertimeKind::k_none:
                    if (m_rules.time_limit_s > 0 &&
                        m_phase_ticks >= secondsToTicks(m_rules.time_limit_s)) {
                        applyOvertimeVerdict(currentOvertimeVerdict(false));
                    }
                    break;
                case OvertimeKind::k_sudden_death:
                    if (!scoresTied(m_team_scores, m_rules.team_count)) {
                        endContinuousMatch();
                        break;
                    }
                    if (m_rules.overtime_min > 0 &&
                        m_phase_ticks - m_overtime_started_ticks >=
                            secondsToTicks(static_cast<std::uint32_t>(m_rules.overtime_min) *
                                           60U)) {
                        m_sudden_death_spent = true;
                        applyOvertimeVerdict(currentOvertimeVerdict(true));
                    }
                    break;
                case OvertimeKind::k_flag_held:
                    if (!decidingFlagHeld(m_team_scores, m_rules.team_count, carriedFlags())) {
                        applyOvertimeVerdict(currentOvertimeVerdict(m_sudden_death_spent));
                    }
                    break;
            }
            break;
        }
        case MatchPhase::k_intermission:
            if (m_phase_ticks < secondsToTicks(m_rules.intermission_s)) break;
            // Between rounds of a match still running: back to live as soon as
            // every duelist has spawned again (the intermission IS the respawn
            // window -- an eliminated player is spawnable the moment the round
            // it lost ends). A duelist released meanwhile shifts the ladder, so the
            // entrants behind take the vacated slots here; with fewer entrants than
            // slots the match is abandoned and warmup follows.
            if (roundBased() && !m_match_over) {
                promoteFromQueue();
                if (m_queue.size() >= static_cast<std::size_t>(m_rules.team_count)) {
                    if (duelistsPresent()) beginRound();
                    break;
                }
                m_match_winner = 0;
            }
            m_world.phase = MatchPhase::k_warmup;
            m_phase_ticks = 0;
            m_team_scores.fill(0);  // fresh scores for the next match
            if (roundBased()) {
                rotateQueue(m_match_winner);
                m_match_winner = 0;
                m_match_over = false;
                m_round_index = 0;
            }
            if (m_slice_wars_active) {
                std::uint8_t const front = sliceWarsInitialFront(m_map.zones.size());
                m_zone_owners = sliceWarsZoneOwners(m_map.zones.size(), front);
                m_world.flags = initialFlags(m_map);
                m_world.deployables.clear();
            }
            refillPouchesForNewRound();
            break;
    }
}

void GameServer::endRoundIfDecided() {
    std::vector<std::uint64_t> const front = duelists();
    if (front.empty()) return;  // no duelist slots: there is no round to decide
    std::vector<std::uint64_t> survivors;
    for (std::uint64_t id : front) {
        if (!isEliminated(id)) survivors.push_back(id);
    }
    bool const time_reached =
        m_rules.time_limit_s > 0 && m_phase_ticks >= secondsToTicks(m_rules.time_limit_s);
    if (survivors.size() > 1 && !time_reached) return;

    // One survivor takes the round; a time-out with both still standing (or a
    // double knockout) is a draw and scores nothing.
    std::uint64_t const winner = survivors.size() == 1 ? survivors.front() : 0;
    std::uint8_t const winner_team = winner != 0 ? teamOf(winner) : 0;
    if (winner_team != 0 && winner_team < m_team_scores.size()) m_team_scores[winner_team] += 1;
    ++m_round_index;
    m_match_events.push_back(
        MatchEventData{MatchEventKind::k_round_end, m_round_index, winner, 0, winner_team});
    m_match_over = winner_team != 0 && m_rules.score_limit > 0 &&
                   m_team_scores[winner_team] >= static_cast<std::int64_t>(m_rules.score_limit);
    if (m_match_over) {
        m_match_winner = winner;
        m_match_events.push_back(
            MatchEventData{MatchEventKind::k_match_end, m_round_index, winner, 0, winner_team});
    }
    m_world.phase = MatchPhase::k_intermission;
    m_phase_ticks = 0;
    // The round is over, so nobody is out of it any more: the intermission is
    // when the beaten player spawns back in.
    m_eliminated.clear();
    refillPouchesForNewRound();
    if (m_slice_wars_active) {
        std::size_t const zone_count = m_map.zones.size();
        std::uint8_t const current_front =
            sliceWarsFrontOf(m_zone_owners).value_or(sliceWarsInitialFront(zone_count));
        std::uint8_t const new_front =
            sliceWarsFrontAfterRound(current_front, zone_count, winner_team);
        sliceWarsRoundEndReset(new_front);
    }
}

std::vector<std::byte> GameServer::snapshot() const { return serializeWorldState(m_world); }

}  // namespace unbound
