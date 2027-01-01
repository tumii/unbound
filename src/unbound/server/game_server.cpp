/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/game_server.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/rules/awards.hpp"
#include "src/unbound/rules/shootout.hpp"
#include "src/unbound/rules/spot_report.hpp"
#include "src/unbound/server/flag_denials.hpp"
#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/world/callout_area.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/voice_rate.hpp"
#include "unbound/game/voice_rules.hpp"
#include "unbound/kinematics/arm_pouch.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/late_window.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

namespace {
// Per-agent bound on buffered tick-tagged inputs: 64 ticks = 0.64s of lead at
// 100 Hz, far beyond any sane client lead -- past it the oldest queued entry
// is dropped so a runaway/hostile sender can't grow the buffer without limit.
constexpr std::size_t k_max_queued_inputs_per_agent = 64;
static_assert(k_max_queued_inputs_per_agent == static_cast<std::size_t>(k_max_authored_lead_ticks),
              "k_max_authored_lead_ticks is documented as equal to the per-agent queue length");

// Whether `text` has a character postChat will actually show someone --
// sanitizeChatText already strips control bytes, so the only whitespace left
// to reject here is a run of plain spaces.
bool hasVisibleContent(std::string_view text) {
    return std::any_of(text.begin(), text.end(),
                       [](char c) { return std::isspace(static_cast<unsigned char>(c)) == 0; });
}
}  // namespace

std::int64_t blindWindowTicks(TickPoint action_tick, std::optional<TickPoint> acked_tick) {
    if (!acked_tick.has_value()) return k_action_blind_window_cap_ticks;
    std::int64_t const action_ns = toNanos(action_tick);
    std::int64_t const acked_ns = toNanos(*acked_tick);
    if (action_ns <= acked_ns) return 0;
    std::uint64_t const difference_ns =
        static_cast<std::uint64_t>(action_ns) - static_cast<std::uint64_t>(acked_ns);
    std::uint64_t const ticks = difference_ns / static_cast<std::uint64_t>(k_physics_tick_ns);
    return static_cast<std::int64_t>(
        std::min(ticks, static_cast<std::uint64_t>(k_action_blind_window_cap_ticks)));
}

GameServer::GameServer(GameMap map, Slice slice, std::size_t history_capacity)
    : m_map(std::move(map)), m_history(history_capacity) {
    dropSkyboxPixels(m_map);
    m_world.rules.slice = slice;
    m_world.tick = tickFromNanos(0);
    if (m_world.flags.empty()) m_world.flags = seededFlags(m_map, m_match.rules);
    // Baseline (tick 0, before any input) so a rewind can reach the start.
    m_history.record(m_world, WorldInput{});
}

GameServer::GameServer(GameMap map, WorldState initial, std::size_t history_capacity)
    : m_map(std::move(map)), m_world(std::move(initial)), m_history(history_capacity) {
    dropSkyboxPixels(m_map);
    // Continue future id assignment past the highest id already in the world.
    for (PlayerState const& agent : m_world.agents) {
        m_next_agent_id = std::max(m_next_agent_id, agent.spawn.agent_id + 1);
        m_names[agent.spawn.agent_id] = std::string(botDisplayName(agent.spawn.suit_type));
    }
    for (DeployableState const& deployable : m_world.deployables) {
        m_world.next_deployable_id = std::max(m_world.next_deployable_id, deployable.spawn.id + 1);
    }
    // A pre-composed world (the listen-server/host flow) already carries its own flags when given
    // (e.g. a rehydrated snapshot); only a genuinely empty vector is seeded from the map, so a
    // caller's own composed flags are never overwritten.
    if (m_world.flags.empty()) m_world.flags = seededFlags(m_map, m_match.rules);
    recordWorldTeams();
    m_history.record(m_world, WorldInput{});
}

void GameServer::resetWorld(GameMap map, WorldState initial) {
    m_map = std::move(map);
    dropSkyboxPixels(m_map);
    m_world = std::move(initial);
    if (m_world.flags.empty()) m_world.flags = seededFlags(m_map, m_match.rules);
    m_presentation = WorldPresentation{};
    m_spot_memory = SpotMemory{};
    m_history.clear();
    m_history.record(m_world, WorldInput{});
    m_inputs.clear();
    m_authored.clear();
    m_controls.clear();
    m_queued_controls.clear();
    m_queued_actions.clear();
    m_late_actions.clear();
    m_highest_action_seq.clear();
    m_actions_taken.clear();
    m_verdicts.clear();

    m_pending_loadout_changes.clear();
    for (PlayerState const& agent : m_world.agents) {
        recordLoadoutChange(agent.spawn.agent_id, agent.spawn.loadout);
    }
    recordWorldTeams();
    m_late_controls_dropped = 0;
    m_late_coasted_ticks.clear();
    m_late_actions_applied = 0;
    m_actions_rejected = 0;
    m_voice_rate.clear();
    m_grab_calls.clear();
    m_stats.clear();
    m_match_stats = MatchStatsTracker{};
    m_map_table_summarized = false;
    m_event_origins = EventOrigins{};
    for (std::uint64_t const departed_id : m_departed) {
        m_names.erase(departed_id);
    }
    m_departed.clear();
    m_agent_uid.clear();
    m_uid_owner.clear();
    m_pouches.clear();
    m_round_counters.clear();
    setModeRules(m_match.rules);
}

void GameServer::dropDepartedRows() {
    for (std::uint64_t const departed_id : m_departed) {
        m_stats.erase(departed_id);
        m_names.erase(departed_id);
        std::ignore = actOnMatch(ForgetAgent{departed_id});
        if (auto const uid = m_agent_uid.find(departed_id); uid != m_agent_uid.end()) {
            if (auto const owner = m_uid_owner.find(uid->second);
                owner != m_uid_owner.end() && owner->second == departed_id) {
                m_uid_owner.erase(owner);
            }
            m_agent_uid.erase(uid);
        }
    }
    m_departed.clear();
}

void GameServer::resetFlags() {
    m_world.flags = seededFlags(m_map, m_match.rules);
    for (PlayerState& agent : m_world.agents) {
        if (agent.live.arm.item == ArmItem::k_flag) releaseFlagArm(agent);
    }
}

void GameServer::recordWorldTeams() {
    for (PlayerState const& agent : m_world.agents) {
        std::ignore = actOnMatch(RecordTeam{agent.spawn.agent_id, agent.spawn.team_id});
    }
}

MatchStep GameServer::actOnMatch(MatchAction const& action) {
    MatchStep step = applyMatchAction(m_match, action, matchContext());
    if (!step.accepted) return step;
    m_match = std::move(step.next);
    applyEdits(step.edits);
    dropStaleRoles();
    return step;
}

void GameServer::dropStaleRoles() {
    std::erase_if(m_roles, [&](auto const& entry) {
        return entry.second.team_id != unbound::teamOf(m_match, entry.first);
    });
}

void GameServer::applyEdits(std::vector<WorldEdit> const& edits) {
    for (WorldEdit const& edit : edits) {
        std::visit(
            [&](auto const& e) {
                using Edit = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<Edit, RemoveBody>) {
                    removeBody(e.agent_id);
                } else if constexpr (std::is_same_v<Edit, SetBodyTeam>) {
                    for (PlayerState& agent : m_world.agents) {
                        if (agent.spawn.agent_id == e.agent_id) agent.spawn.team_id = e.team_id;
                    }
                } else if constexpr (std::is_same_v<Edit, RefillPouches>) {
                    refillPouchesForNewRound();
                } else if constexpr (std::is_same_v<Edit, ResetFlags>) {
                    resetFlags();
                } else if constexpr (std::is_same_v<Edit, ClearDeployables>) {
                    m_world.deployables.clear();
                } else if constexpr (std::is_same_v<Edit, AddDeployable>) {
                    std::ignore = addDeployable(e.state);
                } else if constexpr (std::is_same_v<Edit, SetMatchSessionRules>) {
                    m_world.rules.friendly_fire = e.friendly_fire;
                    m_world.rules.flag_return_ns = e.flag_return_ns;
                } else if constexpr (std::is_same_v<Edit, DrainArmor>) {
                    for (PlayerState& agent : m_world.agents) {
                        if (agent.spawn.agent_id != e.agent_id) continue;
                        agent.live.vitals.armor = std::max(0, agent.live.vitals.armor - e.armor);
                    }
                }
            },
            edit);
    }
}

MatchStateData GameServer::matchStateData() const {
    MatchStateData data;
    data.mode = m_match.rules.kind;
    data.phase = m_match.phase;
    data.phase_ends_ns = phaseEndsNs();
    data.team_scores = m_match.team_scores;
    data.round_index = m_match.round_index;
    data.team_count = m_match.rules.team_count;
    data.queue = m_match.queue;
    data.zone_owners = m_match.zone_owners;
    data.overtime = m_match.overtime;
    data.suit_cap_thirds = m_match.rules.suit_cap_thirds;
    for (std::size_t team = 0; team < data.team_population.size(); ++team) {
        data.team_population[team] = static_cast<std::uint8_t>(std::min<std::size_t>(
            ::unbound::teamPopulation(m_match, m_world, static_cast<std::uint8_t>(team)), 255));
    }
    data.shootout_lines = shootoutShownLines();
    return data;
}

std::array<std::vector<std::uint64_t>, k_max_teams + 1> GameServer::shootoutShownLines() const {
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> lines;
    for (std::size_t team = 1; team <= k_max_teams; ++team) {
        lines[team] = ::unbound::shootoutShownLine(m_match, m_match_stats.match.base,
                                                   static_cast<std::uint8_t>(team));
    }
    return lines;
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

void GameServer::setAgentUid(std::uint64_t agent_id, std::uint64_t uid) {
    if (uid == 0) return;  // no stable identity announced -- keyed by agent_id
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
            foldMatchStatsRows(agent_id, old);
            m_names.erase(old);
            m_departed.erase(old);
            std::ignore = actOnMatch(ForgetAgent{old});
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
    state.spawn.team_id = unbound::teamOf(m_match, state.spawn.agent_id);
}

bool GameServer::assignTeam(std::uint64_t agent_id, std::uint8_t team_id) {
    return actOnMatch(AssignTeam{agent_id, team_id}).accepted;
}

void GameServer::assignSpectator(std::uint64_t agent_id) {
    std::ignore = actOnMatch(AssignSpectator{agent_id});
}

std::optional<SpawnRefusal> GameServer::spawnRefusalFor(std::optional<std::uint64_t> agent_id,
                                                        std::uint8_t team_id,
                                                        suit::SuitType suit) const {
    return spawnRefusal(m_match, m_world, agent_id, team_id, suit);
}

bool GameServer::forfeit(std::uint64_t agent_id) { return actOnMatch(Forfeit{agent_id}).accepted; }

bool GameServer::setReady(std::uint64_t agent_id, bool ready) {
    return actOnMatch(SetReady{agent_id, ready}).accepted;
}

bool GameServer::forceReady() { return actOnMatch(ForceReady{}).accepted; }

bool GameServer::isReady(std::uint64_t agent_id) const {
    return unbound::isReady(m_match, agent_id);
}

std::vector<ReadyTally> GameServer::readyTally() const { return unbound::readyTally(m_match); }

bool GameServer::skipFighter(std::uint64_t agent_id) {
    return actOnMatch(SkipFighter{agent_id}).accepted;
}

bool GameServer::withdrawWaitingBody(std::uint64_t agent_id) {
    if (shootoutBodyAllowed(m_match, agent_id)) return false;
    bool const has_body =
        std::any_of(m_world.agents.begin(), m_world.agents.end(),
                    [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
    if (!has_body) return false;
    removeBody(agent_id);
    return true;
}

bool GameServer::withdrawHeldBody(std::uint64_t agent_id) {
    bool const held =
        std::any_of(m_world.agents.begin(), m_world.agents.end(), [&](PlayerState const& a) {
            return a.spawn.agent_id == agent_id && a.live.vitals.spawn_hold_remaining_ns > 0 * ns;
        });
    if (!held) return false;
    removeBody(agent_id);
    return true;
}

bool GameServer::isDuelist(std::uint64_t agent_id) const {
    if (!ladderRounds(m_match)) return false;
    std::size_t const slots = std::min<std::size_t>(m_match.rules.team_count, m_match.queue.size());
    return std::find(m_match.queue.begin(),
                     m_match.queue.begin() + static_cast<std::ptrdiff_t>(slots),
                     agent_id) != m_match.queue.begin() + static_cast<std::ptrdiff_t>(slots);
}

bool GameServer::isQueueEntrant(std::uint64_t agent_id) const {
    return ladderRounds(m_match) &&
           std::find(m_match.queue.begin(), m_match.queue.end(), agent_id) != m_match.queue.end();
}

std::uint8_t GameServer::teamOf(std::uint64_t agent_id) const {
    return unbound::teamOf(m_match, agent_id);
}

bool GameServer::setAgentRole(std::uint64_t agent_id, PlayerRole role) {
    if (!modeHasRoles(m_match.rules.kind)) return false;
    std::uint8_t const team = teamOf(agent_id);
    if (team < 1 || team > m_match.rules.team_count) return false;
    m_roles[agent_id] = RoleRecord{team, role};
    return true;
}

std::optional<PlayerRole> GameServer::agentRole(std::uint64_t agent_id) const {
    if (!modeHasRoles(m_match.rules.kind)) return std::nullopt;
    auto const found = m_roles.find(agent_id);
    if (found == m_roles.end()) return PlayerRole::k_flex;
    return found->second.role;
}

std::size_t GameServer::teamPopulation(std::uint8_t team_id) const {
    return unbound::teamPopulation(m_match, m_world, team_id);
}

std::uint8_t GameServer::chooseAutoTeam(std::vector<std::uint8_t> const& reserved) {
    return actOnMatch(ChooseAutoTeam{reserved}).team_id;
}

std::uint8_t GameServer::assignAutoTeam(std::uint64_t agent_id) {
    return actOnMatch(AssignAutoTeam{agent_id}).team_id;
}

void GameServer::joinQueue(std::uint64_t agent_id) {
    std::ignore = actOnMatch(JoinQueue{agent_id});
}

void GameServer::leaveQueue(std::uint64_t agent_id) {
    std::ignore = actOnMatch(LeaveQueue{agent_id});
}

bool GameServer::isEliminated(std::uint64_t agent_id) const {
    return unbound::isEliminated(m_match, agent_id);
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

namespace {

/// \brief The body of `agent_id` in `world`; nullptr without one.
PlayerState const* voiceBodyOf(WorldState const& world, std::uint64_t agent_id) {
    auto const found = std::ranges::find_if(
        world.agents, [agent_id](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
    return found != world.agents.end() ? &*found : nullptr;
}

}  // namespace

bool GameServer::acceptsVoiceCall(std::uint64_t speaker, VoiceCall call) const {
    if (teamOf(speaker) == k_spectator_team) return false;
    if (!voiceCallAllowed(call, agentRole(speaker))) return false;
    bool const needs_body =
        call.placement == VoicePlacement::k_positional || call.audience == VoiceAudience::k_nearby;
    return !needs_body || voiceBodyOf(m_world, speaker) != nullptr;
}

GameServer::VoiceAdmission GameServer::admitVoiceCall(std::uint64_t speaker, VoiceCall call) {
    if (!acceptsVoiceCall(speaker, call)) return {VoiceAdmissionKind::k_refused, 0};
    std::int64_t const now_ns = toNanos(m_world.tick);
    VoiceRateState& rate = m_voice_rate[speaker];
    std::int64_t const wait_ns = voiceRateWaitNs(rate, now_ns);
    if (wait_ns > 0) return {VoiceAdmissionKind::k_rate_limited, wait_ns};
    recordVoiceLine(rate, now_ns);
    if (std::optional<std::int64_t> const seconds = voiceGrabCallSeconds(call)) {
        m_grab_calls[speaker] = m_world.tick + fromNanos(*seconds * 1'000'000'000);
    }
    return {VoiceAdmissionKind::k_said, 0};
}

std::optional<TickPoint> GameServer::grabCallZero(std::uint64_t speaker) const {
    auto const it = m_grab_calls.find(speaker);
    if (it == m_grab_calls.end()) return std::nullopt;
    return it->second;
}

bool GameServer::voiceReaches(VoiceDelivery const& delivery, std::uint64_t viewer) const {
    switch (delivery.call.audience) {
        case VoiceAudience::k_all:
            return true;
        case VoiceAudience::k_team:
            return chatVisibleTo(ChatLine{delivery.speaker, ChatScope::k_team, {}}, viewer);
        case VoiceAudience::k_nearby:
        case VoiceAudience::k_count:
            break;
    }
    if (viewer == delivery.speaker || teamOf(viewer) == k_spectator_team) return true;
    PlayerState const* const speaker_body = voiceBodyOf(m_world, delivery.speaker);
    PlayerState const* const viewer_body = voiceBodyOf(m_world, viewer);
    if (speaker_body == nullptr || viewer_body == nullptr) return false;
    Vec3Point<ExactLength> const& a = speaker_body->live.body.position;
    Vec3Point<ExactLength> const& b = viewer_body->live.body.position;
    std::array<std::int64_t, 3> const delta{toMillimeters(a.x) - toMillimeters(b.x),
                                            toMillimeters(a.y) - toMillimeters(b.y),
                                            toMillimeters(a.z) - toMillimeters(b.z)};
    std::int64_t distance_sq = 0;
    for (std::int64_t const d : delta) {
        if (d > k_voice_hearing_radius_mm || d < -k_voice_hearing_radius_mm) return false;
        distance_sq += d * d;
    }
    return distance_sq <= k_voice_hearing_radius_mm * k_voice_hearing_radius_mm;
}

std::string GameServer::voiceBlockedLine(std::int64_t wait_ns) {
    constexpr std::int64_t k_ns_per_s = 1'000'000'000;
    std::int64_t const seconds = (wait_ns + k_ns_per_s - 1) / k_ns_per_s;
    return "voice lines blocked, wait " + std::to_string(seconds) + " s";
}

void GameServer::removeAgent(std::uint64_t agent_id) {
    // An id this server never added (no name row, see addAgent) leaves nothing to mark departed
    // -- removing an unknown id is a no-op.
    bool const known = m_names.find(agent_id) != m_names.end();
    m_roles.erase(agent_id);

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
        foldMatchStatsRows(survivor, agent_id);
        m_names.erase(agent_id);
        std::ignore = actOnMatch(ForgetAgent{agent_id});
        // Erased too, so this id can never later be mistaken for a live survivor by another
        // removeAgent's own scan (see m_agent_uid's own comment -- the phantom-row bug).
        m_agent_uid.erase(agent_id);
        m_uid_owner[uid] = survivor;
    }
    removeBody(agent_id);
    m_pouches.erase(agent_id);
    m_round_counters.erase(agent_id);
    m_authored.erase(agent_id);
    m_highest_action_seq.erase(agent_id);
    m_late_coasted_ticks.erase(agent_id);
    // With no live twin to fold into, the row (m_stats/m_names and the team record) stays -- only
    // the body and the input bookkeeping go. isPresent(agent_id) now reads false, matching the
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
    m_actions_taken.erase(agent_id);
    m_controls.erase(agent_id);
    m_queued_controls.erase(agent_id);
    auto const queued_it = m_queued_actions.find(agent_id);
    if (queued_it != m_queued_actions.end()) {
        for (auto const& [tick_ns, queued] : queued_it->second) {
            rejectAll(agent_id, queued.actions, ActionRejectReason::k_no_body);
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

bool GameServer::stageLiveMatch(std::array<std::int64_t, k_max_teams + 1> const& team_scores,
                                std::int64_t clock_left_s) {
    if (m_match.phase != MatchPhase::k_live || clock_left_s < 0) return false;
    if (clock_left_s > 0 &&
        (m_match.rules.time_limit_s == 0 ||
         clock_left_s > static_cast<std::int64_t>(m_match.rules.time_limit_s))) {
        return false;
    }
    m_match.team_scores = team_scores;
    if (clock_left_s > 0) {
        std::int64_t const elapsed_s =
            static_cast<std::int64_t>(m_match.rules.time_limit_s) - clock_left_s;
        m_match.phase_start_tick =
            tickFromNanos(toNanos(m_world.tick) - elapsed_s * 1'000'000'000LL);
    }
    return true;
}

bool GameServer::stageFlagCarry(std::uint8_t flag_team, std::uint64_t agent_id) {
    auto const agent =
        std::find_if(m_world.agents.begin(), m_world.agents.end(),
                     [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
    if (agent == m_world.agents.end()) return false;
    if (flagIndexHeldBy(m_world.flags, agent_id).has_value()) return false;
    auto const flag =
        std::find_if(m_world.flags.begin(), m_world.flags.end(), [&](FlagState const& f) {
            return f.spawn.team_id == flag_team && f.live.phase == FlagPhase::k_home;
        });
    if (flag == m_world.flags.end()) return false;
    agent->live.arm.item = ArmItem::k_flag;
    agent->live.arm.items_ready = 1;
    agent->live.arm.refill_remaining_ns = 0 * ns;
    agent->live.arm.charge_ns = 0 * ns;
    agent->live.arm.cooldown_remaining = 0 * ns;
    flag->live.phase = FlagPhase::k_carried;
    flag->live.holder = agent_id;
    flag->live.position = agent->live.body.position;
    flag->live.velocity = Vec3<ExactSpeed>{};
    flag->live.return_remaining_ns = 0 * ns;
    return true;
}

bool GameServer::stageAgentStats(std::uint64_t agent_id, PlayerStats const& stats,
                                 std::optional<std::int64_t> banked) {
    if (m_match.phase != MatchPhase::k_live) return false;
    if (stats.kills < 0 || stats.deaths < 0 || stats.damage_dealt < 0 || stats.damage_taken < 0 ||
        stats.top_speed_mm_s < 0 || stats.captures < 0 || stats.returns < 0 || stats.midairs < 0) {
        return false;
    }
    bool const teamless_kills =
        m_match.rules.team_count == 0 && m_match.rules.scoring == ScoringKind::k_kills;
    if (banked.has_value() != teamless_kills) return false;
    if (banked.has_value()) {
        if (*banked < 0) return false;
        if (m_match.rules.score_limit != 0 &&
            *banked >= static_cast<std::int64_t>(m_match.rules.score_limit)) {
            return false;
        }
        m_match.agent_kills[agent_id] = *banked;
    }
    m_stats[agent_id] = stats;
    return true;
}

bool GameServer::resetAgent(std::uint64_t agent_id, PlayerState state) {
    // A spectator is never spawned.
    if (teamOf(agent_id) == k_spectator_team) return false;
    // Out for the rest of the round.
    if (isEliminated(agent_id)) return false;
    // Waiting players of a shootout stay bodiless.
    if (!shootoutBodyAllowed(m_match, agent_id)) return false;
    // Refused by the spawn gate: a k_lives team out of lives, or a suit over the team's cap.
    if (spawnRefusalFor(agent_id, teamOf(agent_id), state.spawn.suit_type).has_value())
        return false;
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
    if (auto const it = m_round_counters.find(agent_id); it != m_round_counters.end()) {
        state.live.projectiles_spawned = std::max(state.live.projectiles_spawned, it->second);
    }
    for (PlayerState const& agent : m_world.agents) {
        if (agent.spawn.agent_id == agent_id) {
            state.live.projectiles_spawned =
                std::max(state.live.projectiles_spawned, agent.live.projectiles_spawned);
        }
    }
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
            return true;
        }
    }
    m_world.agents.push_back(std::move(state));
    return true;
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

bool GameServer::setAgentArm(std::uint64_t agent_id, weapon::WeaponType arm_entry) {
    constexpr auto k_arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        if (agent.live.arm.item == ArmItem::k_flag) return false;
        if (agent.live.slots.current == k_arm_index) return false;
        if (arm_entry != weapon::WeaponType::k_none && !fitsArmSlot(arm_entry)) return false;
        Loadout loadout{agent.spawn.suit_type, agent.spawn.loadout.weapons};
        loadout.weapons[k_arm_index] = arm_entry;
        if (!validateLoadout(loadout)) return false;
        agent.spawn.arm_weapon = armWeapon(loadout);
        ArmItem const item = armItemForWeapon(agent.spawn.arm_weapon);
        if (item != ArmItem::k_weapon) loadout.weapons[k_arm_index] = weapon::WeaponType::k_none;
        agent.spawn.loadout.weapons = loadout.weapons;
        agent.live.arm = AgentArm{.item = item,
                                  .charge_ns = 0 * ns,
                                  .cooldown_remaining = 0 * ns,
                                  .items_ready = armCapacity(agent.spawn.suit_type, item),
                                  .refill_remaining_ns = 0 * ns};
        if (agent.live.grapple.phase != GrapplePhase::k_idle) agent.live.grapple = AgentGrapple{};
        recordLoadoutChange(agent_id, agent.spawn.loadout);
        return true;
    }
    return false;
}

bool GameServer::setAgentSuit(std::uint64_t agent_id, suit::SuitType suit,
                              std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
                              std::uint8_t current_slot) {
    constexpr auto k_arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    for (PlayerState& agent : m_world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        if (agent.live.arm.item == ArmItem::k_flag) return false;
        if (current_slot >= k_inventory_slot_count || current_slot == k_arm_index) return false;
        if (weapons[current_slot] == weapon::WeaponType::k_none) return false;
        Loadout loadout{suit, weapons};
        if (!validateLoadout(loadout)) return false;
        agent.spawn.suit_type = suit;
        agent.spawn.arm_weapon = armWeapon(loadout);
        ArmItem const item = armItemForWeapon(agent.spawn.arm_weapon);
        if (item != ArmItem::k_weapon) loadout.weapons[k_arm_index] = weapon::WeaponType::k_none;
        agent.spawn.loadout.weapons = loadout.weapons;
        agent.live.slots.current = current_slot;
        agent.live.slots.cooldown_remaining.fill(0 * ns);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            agent.live.slots.magazine_rounds[i] = magazineRounds(loadout.weapons[i]);
        }
        agent.live.slots.magazine_reload_remaining.fill(0 * ns);
        agent.live.slots.spin_ns = 0 * ns;
        agent.live.arm = AgentArm{.item = item,
                                  .charge_ns = 0 * ns,
                                  .cooldown_remaining = 0 * ns,
                                  .items_ready = armCapacity(suit, item),
                                  .refill_remaining_ns = 0 * ns};
        if (agent.live.grapple.phase != GrapplePhase::k_idle) agent.live.grapple = AgentGrapple{};
        suit::SuitDescription const& desc = suit::describe(suit);
        agent.live.vitals.armor = desc.armor;
        agent.live.vitals.energy = desc.energy;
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
        // a different tick than the client predicted with them. A coast on that tick was
        // counted when it was produced (authoredInput).
        return;
    }
    if (tag_ns > toNanos(m_world.tick) + k_max_authored_lead_ticks * k_physics_tick_ns) return;
    auto& queue = m_queued_controls[agent_id];
    queue[tag_ns] = controls;
    while (queue.size() > k_max_queued_inputs_per_agent) queue.erase(queue.begin());
}

void GameServer::queueActions(std::uint64_t agent_id, std::vector<AgentAction> actions,
                              std::int64_t blind_window_ticks) {
    std::uint64_t& highest_seq = m_highest_action_seq[agent_id];
    for (AgentAction const& action : actions) highest_seq = std::max(highest_seq, action.seq);
    if (std::ranges::none_of(m_world.agents,
                             [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; })) {
        rejectAll(agent_id, actions, ActionRejectReason::k_no_body);
        return;
    }
    TickPoint const tick = actions.front().tick;
    if (std::ranges::any_of(actions, [&](AgentAction const& a) { return a.tick != tick; })) {
        rejectAll(agent_id, actions, ActionRejectReason::k_gate_closed);
        return;
    }
    // Range first, on raw nanoseconds, so no arithmetic below can overflow on a hostile tick: the
    // world tick is small and non-negative, so both bounds are representable.
    std::int64_t const tick_ns = toNanos(tick);
    std::int64_t const world_ns = toNanos(m_world.tick);
    std::int64_t const oldest_ns = world_ns - k_action_late_window_ticks * k_physics_tick_ns;
    if (tick_ns > world_ns + k_max_authored_lead_ticks * k_physics_tick_ns) {
        rejectAll(agent_id, actions, ActionRejectReason::k_gate_closed);
        return;
    }
    if (actionPastLateWindow(tick, m_world.tick)) {
        rejectAll(agent_id, actions, ActionRejectReason::k_too_late);
        return;
    }
    std::map<std::int64_t, std::size_t>& taken = m_actions_taken[agent_id];
    taken.erase(taken.begin(), taken.upper_bound(oldest_ns));
    std::size_t& taken_at_tick = taken[tick_ns];
    if (taken_at_tick + actions.size() > k_max_authored_actions_per_tick) {
        rejectAll(agent_id, actions, ActionRejectReason::k_gate_closed);
        return;
    }
    taken_at_tick += actions.size();
    if (tick > m_world.tick) {
        auto& queue = m_queued_actions[agent_id];
        QueuedActions& slot = queue[toNanos(tick)];
        slot.actions.insert(slot.actions.end(), actions.begin(), actions.end());
        slot.blind_window_ticks = std::max(slot.blind_window_ticks, blind_window_ticks);
        while (queue.size() > k_max_queued_inputs_per_agent) {
            rejectAll(agent_id, queue.begin()->second.actions, ActionRejectReason::k_too_late);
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
    std::vector<AuthoredJudgement> const judged = checkAuthoredActions(
        before->state.agents[author_index], controls, actions, m_map, constraint,
        before->state.deployables, before->state.rubber_patches, blind_window_ticks);
    TickPoint const applied_at = m_world.tick + k_physics_tick_ns * ns;
    for (std::size_t i = 0; i < actions.size(); ++i) {
        ActionVerdict verdict;
        verdict.seq = actions[i].seq;
        if (judged[i].reason.has_value()) {
            verdict.kind = VerdictKind::k_rejected;
            verdict.reason = *judged[i].reason;
            ++m_actions_rejected;
        } else {
            verdict.kind = VerdictKind::k_applied_late;
            verdict.applied_at = applied_at;
            AgentAction applied = actions[i];
            applied.basis = judged[i].basis;
            m_late_actions[agent_id].push_back(applied);
            ++m_late_actions_applied;
        }
        m_verdicts.emplace_back(agent_id, verdict);
    }
}

std::int64_t GameServer::lateCoastedTicks(std::uint64_t agent_id) const {
    auto const it = m_late_coasted_ticks.find(agent_id);
    return it != m_late_coasted_ticks.end() ? it->second : 0;
}

AgentInput GameServer::authoredInput(std::uint64_t agent_id, std::int64_t produced_ns,
                                     std::int64_t* blind_window_ticks_out) {
    bool tagged = false;
    auto const controls_it = m_queued_controls.find(agent_id);
    if (controls_it != m_queued_controls.end()) {
        auto& queue = controls_it->second;
        while (!queue.empty() && queue.begin()->first < produced_ns) {
            queue.erase(queue.begin());
        }
        if (!queue.empty() && queue.begin()->first == produced_ns) {
            m_controls[agent_id] = queue.begin()->second;
            queue.erase(queue.begin());
            tagged = true;
        }
    }
    // No controls tagged for this tick: the agent coasts, an input that was never applied.
    if (!tagged) {
        ++m_late_controls_dropped;
        if (m_controls.contains(agent_id)) ++m_late_coasted_ticks[agent_id];
    }
    auto const applied_it = m_controls.find(agent_id);
    PlayerControls const controls =
        applied_it != m_controls.end() ? applied_it->second : PlayerControls{};

    std::vector<AgentAction> actions;
    *blind_window_ticks_out = 0;
    auto const actions_it = m_queued_actions.find(agent_id);
    if (actions_it != m_queued_actions.end()) {
        auto& queue = actions_it->second;
        while (!queue.empty() && queue.begin()->first < produced_ns) {
            rejectAll(agent_id, queue.begin()->second.actions, ActionRejectReason::k_too_late);
            queue.erase(queue.begin());
        }
        if (!queue.empty() && queue.begin()->first == produced_ns) {
            actions = std::move(queue.begin()->second.actions);
            *blind_window_ticks_out = queue.begin()->second.blind_window_ticks;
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
    // Each agent's blind window, parallel to input.agent_inputs (0 for a non-authored agent).
    std::vector<std::int64_t> blind_windows;
    blind_windows.reserve(m_world.agents.size());
    for (PlayerState const& agent : m_world.agents) {
        // An authored agent's controls tagged for exactly the tick being produced win and become
        // its coasting controls; a non-authored agent coasts on its latest setInput.
        if (m_authored.contains(agent.spawn.agent_id)) {
            std::int64_t blind_window = 0;
            input.agent_inputs.push_back(
                authoredInput(agent.spawn.agent_id, produced_ns, &blind_window));
            blind_windows.push_back(blind_window);
            continue;
        }
        blind_windows.push_back(0);
        auto const it = m_inputs.find(agent.spawn.agent_id);
        // No input on record yet (a brand-new agent's very first tick, or the tick right after
        // resetAgent -- which deliberately erases the old life's input so a stale held-fire can't
        // drive the fresh spawn) falls back to a neutral PlayerInputState: its select_slot is an
        // edge and empty, so it never switches.
        input.agent_inputs.push_back(it != m_inputs.end() ? it->second : PlayerInputState{});
    }
    std::size_t const agents_before = m_world.agents.size();
    std::vector<LateJudgeFrame> late_frames;
    late_frames.reserve(m_history.size());
    for (HistoryEntry const& entry : m_history) {
        late_frames.push_back(LateJudgeFrame{entry.state.tick, entry.state.agents});
    }
    WorldStepEvents events;
    WorldState next = stepWorld(m_world, input, m_map, timing_out, &events, debug_out, std::nullopt,
                                late_frames, blind_windows);
    StepDistances const distances = foldEventOrigins(m_event_origins, m_world, next, events);
    m_presentation = foldWorldPresentation(m_presentation, m_world, next, events);
    collectSpotLines(next);
    if (m_match.phase == MatchPhase::k_live && m_match.rules.kind != ModeKind::k_roam) {
        bool const with_roles = modeHasRoles(m_match.rules.kind);
        std::map<std::uint64_t, PlayerRole> roles;
        if (with_roles) {
            for (auto const& [id, record] : m_roles) roles[id] = record.role;
        }
        m_flag_denials = findFlagDenials(m_map, m_world, next, events, m_match);
        foldMatchStatsStep(m_match_stats, StatsStepInputs{m_world, next, events, m_match,
                                                          with_roles ? &roles : nullptr, m_spots,
                                                          m_flag_denials, &m_grab_calls});
    } else {
        m_flag_denials.clear();
    }
    for (FlagEvent const& flag : events.flags) {
        if (flag.kind == FlagEventKind::k_grabbed && flag.zone_index == k_flag_no_zone) {
            m_grab_calls.erase(flag.agent);
        }
    }
    m_world = std::move(next);
    for (FireEvent const& fire : events.fires) {
        std::uint64_t& counter = m_round_counters[fire.owner];
        counter = std::max(counter, (fire.projectile_id & std::uint64_t{0xFFFF'FFFF}) + 1);
    }
    for (PlayerState const& agent : m_world.agents) {
        std::uint64_t& counter = m_round_counters[agent.spawn.agent_id];
        counter = std::max<std::uint64_t>(counter, agent.live.projectiles_spawned);
    }
    m_history.record(m_world, input);
    for (RejectedAction const& rejected : events.rejected_actions) {
        ActionVerdict verdict;
        verdict.seq = rejected.seq;
        verdict.kind = VerdictKind::k_rejected;
        verdict.reason = rejected.reason;
        m_verdicts.emplace_back(rejected.agent_id, verdict);
        ++m_actions_rejected;
    }

    foldStepStats(m_stats, events, m_world.agents);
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
        std::erase_if(m_actions_taken, [&](auto const& entry) { return !is_present(entry.first); });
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
                for (auto const& [tick_ns, queued] : queued_it->second) {
                    rejectAll(id, queued.actions, ActionRejectReason::k_no_body);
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
    MatchPhase const phase_before = m_match.phase;
    MatchContext context = matchContext();
    context.distances = &distances;
    MatchStep match_step = stepMatch(m_match, events, context);
    m_match = std::move(match_step.next);
    dropStaleRoles();
    m_match_events = std::move(match_step.events);
    for (FlagDenial const& denial : m_flag_denials) {
        MatchEventData event;
        event.kind = MatchEventKind::k_flag_denial;
        event.round_index = m_match.round_index;
        event.subject_agent = denial.actor;
        event.other_agent = denial.denied;
        event.winner_team = denial.flag_team;
        event.detail = denial.kind == FlagDenialKind::k_clutch_return ? 1 : 0;
        event.value = static_cast<std::int32_t>(denial.margin.numerical_value_in(ns) / 1'000'000);
        m_match_events.push_back(event);
    }
    if (phase_before != MatchPhase::k_live && m_match.phase == MatchPhase::k_live) {
        if (phase_before == MatchPhase::k_warmup) {
            resetMatchStatsTable(m_match_stats.match);
            if (m_map_table_summarized) {
                resetMatchStatsTable(m_match_stats.map);
                m_map_table_summarized = false;
            }
            dropDepartedRows();
            for (auto& row : m_stats) row.second = PlayerStats{};
        }
        clearStatsLivesAndWindows(m_match_stats.memory);
        m_grab_calls.clear();
    }
    m_match_summaries.clear();
    for (MatchEventData& event : m_match_events) {
        if (event.kind != MatchEventKind::k_match_end && event.kind != MatchEventKind::k_map_end) {
            continue;
        }
        if (event.kind == MatchEventKind::k_match_end && !roundBased(m_match) &&
            m_match.rules.team_count == 0 && m_match.rules.scoring != ScoringKind::k_kills) {
            std::optional<std::uint64_t> const top = matchTopScorer();
            event.subject_agent = top.value_or(0);
            event.detail = top ? k_verdict_detail_winner : std::uint8_t{0};
        }
        m_match_summaries.push_back(buildMatchSummary(event));
        if (m_match_summaries.back().kind == MatchSummaryKind::k_map) {
            m_map_table_summarized = true;
        }
    }
    applyEdits(match_step.edits);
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

void GameServer::foldMatchStatsRows(std::uint64_t into, std::uint64_t from) {
    for (MatchStatsTable* table : {&m_match_stats.match, &m_match_stats.map}) {
        auto const base_it = table->base.find(from);
        if (base_it != table->base.end()) {
            foldStats(table->base[into], base_it->second);
            table->base.erase(from);
        }
        auto const row_it = table->rows.find(from);
        if (row_it != table->rows.end()) {
            foldMatchStatsRow(table->rows[into], row_it->second);
            table->rows.erase(from);
        }
    }
}

std::int64_t GameServer::scoreboardScore(std::uint64_t agent_id) const {
    if (m_match.rules.team_count == 0 && m_match.rules.scoring == ScoringKind::k_kills) {
        auto const it = m_match.agent_kills.find(agent_id);
        return it == m_match.agent_kills.end() ? 0 : it->second;
    }
    std::int64_t score = 0;
    if (auto const it = m_stats.find(agent_id); it != m_stats.end()) {
        auto const& s = it->second;
        score = scoreFor(s.kills, s.damage_dealt, s.captures, s.returns,
                         scoreWeightsFor(m_match.rules.scoring));
    }
    auto const row = m_match_stats.map.rows.find(agent_id);
    if (row != m_match_stats.map.rows.end()) score += row->second.extra_points_milli / 1000;
    return score;
}

std::optional<std::uint64_t> GameServer::matchTopScorer() const {
    ScoreWeights const weights = scoreWeightsFor(m_match.rules.scoring);
    std::uint64_t best_id = 0;
    std::int64_t best_score = 0;
    bool any = false;
    bool shared = false;
    for (auto const& [id, s] : m_match_stats.match.base) {
        std::int64_t const score =
            scoreFor(s.kills, s.damage_dealt, s.captures, s.returns, weights);
        if (!any || score > best_score) {
            best_id = id;
            best_score = score;
            any = true;
            shared = false;
        } else if (score == best_score) {
            shared = true;
        }
    }
    if (!any || shared) return std::nullopt;
    return best_id;
}

MatchSummary GameServer::buildMatchSummary(MatchEventData const& event) {
    MatchSummary summary;
    summary.kind = roundBased(m_match) && event.kind == MatchEventKind::k_match_end
                       ? MatchSummaryKind::k_match
                       : MatchSummaryKind::k_map;
    summary.mode = m_match.rules.kind;
    summary.round_index = event.round_index;
    summary.tick = m_world.tick;
    if (event.detail == k_verdict_detail_winner) summary.winner_agent = event.subject_agent;
    summary.winner_team = event.winner_team;
    summary.team_scores = m_match.team_scores;
    MatchStatsTable const& table =
        summary.kind == MatchSummaryKind::k_map ? m_match_stats.map : m_match_stats.match;
    std::map<std::uint64_t, RowIdentity> identities;
    auto const identify = [&](std::uint64_t id) {
        std::string name = nameOf(id);
        if (name.size() > k_max_player_name_bytes) name.resize(k_max_player_name_bytes);
        identities[id] = RowIdentity{std::move(name), teamOf(id), isPresent(id),
                                     agentRole(id).value_or(PlayerRole::k_flex)};
    };
    for (auto const& [id, stats] : table.base) identify(id);
    for (auto const& [id, row] : table.rows) identify(id);
    summary.rows = buildSummaryRows(table, k_max_summary_rows, identities);
    bool const banked =
        m_match.rules.team_count == 0 && m_match.rules.scoring == ScoringKind::k_kills;
    ScoreWeights const weights = scoreWeightsFor(m_match.rules.scoring);
    for (SummaryRow& row : summary.rows) {
        if (banked) {
            auto const it = m_match.agent_kills.find(row.agent_id);
            row.score = it == m_match.agent_kills.end() ? 0 : it->second;
        } else {
            row.score = scoreFor(row.base.kills, row.base.damage_dealt, row.base.captures,
                                 row.base.returns, weights);
        }
        row.score += row.stats.extra_points_milli / 1000;
    }
    if (summary.kind == MatchSummaryKind::k_map) {
        summary.awards = pickAwards(summary.mode, summary.rows);
    }
    return summary;
}

void GameServer::collectSpotLines(WorldState const& next) {
    m_spots.clear();
    m_spot_lines.clear();
    if (m_match.rules.team_count == 0) return;
    for (Spot const& spot : foldSpots(m_spot_memory, next, m_match)) {
        auto const target =
            std::ranges::find(next.agents, spot.target,
                              [](PlayerState const& agent) { return agent.spawn.agent_id; });
        if (target == next.agents.end()) continue;
        std::int64_t const vx = target->live.body.velocity.x.numerical_value_in(mm / s);
        std::int64_t const vy = target->live.body.velocity.y.numerical_value_in(mm / s);
        std::int64_t const vz = target->live.body.velocity.z.numerical_value_in(mm / s);
        auto const& position = target->live.body.position;
        SpotFacts const facts{
            .speed_mm_s = std::llround(std::sqrt(static_cast<double>(vx * vx + vy * vy + vz * vz))),
            .armor = target->live.vitals.armor,
            .suit = target->spawn.suit_type,
            .role = agentRole(spot.target),
            .where = calloutAt(m_map, static_cast<double>(position.x.numerical_value_in(mm)),
                               static_cast<double>(position.y.numerical_value_in(mm))),
        };
        m_spots.push_back(spot);
        m_spot_lines.push_back(ChatLine{.from_agent = spot.spotter,
                                        .scope = ChatScope::k_team,
                                        .text = spotLineText(facts),
                                        .spotted_agent = spot.target});
    }
}

void GameServer::setModeRules(ModeRules const& rules) {
    if (rules.kind != m_match.rules.kind) m_roles.clear();
    m_spot_memory = SpotMemory{};
    m_match_events.clear();
    m_match_stats = MatchStatsTracker{};
    m_map_table_summarized = false;
    m_event_origins = EventOrigins{};
    ModeRules const before = m_match.rules;
    std::ignore = actOnMatch(SetModeRules{rules});
    if (flagSeedChanges(m_map, before, m_match.rules)) resetFlags();
}

bool GameServer::setZoneOwners(std::vector<std::uint8_t> owners) {
    if (m_match.rules.kind == ModeKind::k_slice_wars || owners.size() != m_map.zones.size()) {
        return false;
    }
    bool const valid = std::ranges::all_of(
        owners, [](std::uint8_t owner) { return owner <= k_max_teams || owner == k_zone_closed; });
    if (!valid) {
        return false;
    }
    m_match.zone_owners = std::move(owners);
    return true;
}

std::optional<std::uint8_t> GameServer::sliceWarsFront() const {
    return unbound::sliceWarsFront(m_match);
}

std::int64_t GameServer::phaseEndsNs() const { return unbound::phaseEndsNs(m_match, m_world.tick); }

std::vector<std::byte> GameServer::snapshot() const { return serializeWorldState(m_world); }

}  // namespace unbound
