/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/game_host.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <exception>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/net/beam_hit.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/round_listing.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/shootout.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_marker_visibility.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/action_intake.hpp"
#include "src/unbound/server/beam_shots.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/record_feed.hpp"
#include "src/unbound/server/round_end_respawn.hpp"
#include "src/unbound/sync/actions_batch.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/world/chat_command.hpp"
#include "src/unbound/world/chat_line_rated.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/player_name.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/mode_change.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/team_playable.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound {

static_assert(k_slack_bin_max_ticks == k_max_authored_lead_ticks,
              "the slack histogram's top bin is the farthest lead the server accepts");

namespace {
// How many cadence snapshots the host's shared ring holds as delta bases, and how many sent
// ticks it remembers per joiner. At 20 Hz this is >3s of history -- an ack older than that (a
// badly stalled client) just falls back to raw snapshots.
constexpr std::size_t k_max_cached_snapshots = 64;

constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_physics_tick_ns;

// A direction's unit horizontal component, quantized to SpawnMarkerData/SpawnRequestData's
// milli-units.
std::int32_t dirMilli(double component) {
    return static_cast<std::int32_t>(std::lround(component * 1000.0));
}

/// \brief Whether two spawn requests pick the same spawn: equal suit, weapons, x_mm, y_mm,
///   dir_x_milli, dir_y_milli and hold_until_release; reserve_only is ignored.
bool sameSpawnPick(SpawnRequestData const& a, SpawnRequestData const& b) {
    return a.loadout.suit == b.loadout.suit && a.loadout.weapons == b.loadout.weapons &&
           a.x_mm == b.x_mm && a.y_mm == b.y_mm && a.dir_x_milli == b.dir_x_milli &&
           a.dir_y_milli == b.dir_y_milli && a.hold_until_release == b.hold_until_release;
}

/// \brief `count` as a u8, 255 for anything above.
std::uint8_t saturatedByte(std::uint32_t count) {
    return static_cast<std::uint8_t>(std::min<std::uint32_t>(count, 255U));
}

std::string clampLine(std::string line) {
    if (line.size() > k_max_chat_text_bytes) line.resize(k_max_chat_text_bytes);
    return line;
}

std::string tallyText(std::vector<ReadyTally> const& tally) {
    if (tally.empty()) return "no players on teams";
    std::string text;
    for (ReadyTally const& row : tally) {
        if (!text.empty()) text += ", ";
        text += teamDisplayName(row.team_id) + " " + std::to_string(row.ready) + "/" +
                std::to_string(row.humans);
    }
    return text;
}

/// \brief The blind window of an authored-action run tagged `action_ns` arriving while the world
///   is at `world_ns`: blindWindowTicks against `last_acked_ns` when the run arrives before its
///   tick,
///   else against the ack `acked_at_produced` holds for the produced tick `action_ns` (none when
///   it holds no entry for it).
std::int64_t actionsBlindWindow(
    std::int64_t action_ns, std::int64_t world_ns, std::optional<std::int64_t> last_acked_ns,
    std::deque<std::pair<std::int64_t, std::optional<std::int64_t>>> const& acked_at_produced) {
    std::optional<std::int64_t> ack;
    if (action_ns > world_ns) {
        ack = last_acked_ns;
    } else {
        auto const entry =
            std::ranges::find(acked_at_produced, action_ns,
                              &std::pair<std::int64_t, std::optional<std::int64_t>>::first);
        if (entry != acked_at_produced.end()) ack = entry->second;
    }
    return blindWindowTicks(tickFromNanos(action_ns),
                            ack.has_value() ? std::optional{tickFromNanos(*ack)} : std::nullopt);
}

}  // namespace

MatchStateData redactedMatchState(MatchStateData state) {
    MatchStateData const blank;
    state.phase = MatchPhase::k_live;
    state.phase_ends_ns = 0;
    state.team_scores = blank.team_scores;
    state.round_index = 0;
    state.zone_owners.clear();
    state.overtime = OvertimeKind::k_none;
    state.shootout_lines = blank.shootout_lines;
    return state;
}

std::vector<SpawnPoint> GameHost::reservationsExcept(
    std::optional<std::uint64_t> exclude_agent_id) const {
    std::vector<SpawnPoint> reservations;
    bool const exclude_ego = exclude_agent_id && *exclude_agent_id == k_ego_agent_id;
    if (m_local_spawn_marker && !exclude_ego) {
        reservations.push_back(SpawnPoint{static_cast<double>(m_local_spawn_marker->x_mm),
                                          static_cast<double>(m_local_spawn_marker->y_mm),
                                          m_server.teamOf(k_ego_agent_id)});
    }
    for (Joiner const& joiner : m_joiners) {
        if (!joiner.spawn_marker) continue;
        if (exclude_agent_id && joiner.agent_id && *joiner.agent_id == *exclude_agent_id) continue;
        std::uint8_t const team =
            joiner.agent_id ? m_server.teamOf(*joiner.agent_id) : joiner.pending_team.value_or(0);
        reservations.push_back(SpawnPoint{static_cast<double>(joiner.spawn_marker->x_mm),
                                          static_cast<double>(joiner.spawn_marker->y_mm), team});
    }
    return reservations;
}

GameHost::GameHost(GameMap map, WorldState initial, Channel* client_link,
                   SpawnFactory spawn_factory, std::size_t history_capacity,
                   int snapshot_period_ticks)
    : m_server(std::move(map), std::move(initial), history_capacity),
      m_link(client_link),
      m_spawn_factory(std::move(spawn_factory)),
      m_snapshot_period_ticks(snapshot_period_ticks < 1 ? 1 : snapshot_period_ticks) {
    // The host's own ego is a human entrant on the match ladder; the bots that
    // share the pre-composed world are not, so they never take a duelist slot.
    bool const has_ego = std::any_of(
        m_server.state().agents.begin(), m_server.state().agents.end(),
        [](PlayerState const& agent) { return agent.spawn.agent_id == k_ego_agent_id; });
    if (has_ego) m_server.joinQueue(k_ego_agent_id);
}

void GameHost::setLocalInput(PlayerInputState input) { m_server.setInput(k_ego_agent_id, input); }

void GameHost::setLocalIdentity(AgentIdentity identity) {
    identity.name = cleanPlayerName(identity.name, k_max_player_name_bytes);
    m_server.setAgentName(k_ego_agent_id, identity.name);
    m_local_identity = std::move(identity);
    m_roster_dirty = true;
}

void GameHost::setBotInput(std::uint64_t agent_id, PlayerInputState input) {
    m_server.setInput(agent_id, input);
}

void GameHost::setBotIdentity(std::uint64_t agent_id, AgentIdentity identity) {
    m_server.setAgentName(agent_id, identity.name);
    m_bot_identities[agent_id] = std::move(identity);
    m_roster_dirty = true;
}

bool GameHost::placeAgent(std::uint64_t agent_id, PlayerState state) {
    return m_server.resetAgent(agent_id, std::move(state));
}

bool GameHost::stageLiveMatch(std::array<std::int64_t, k_max_teams + 1> const& team_scores,
                              std::int64_t clock_left_s) {
    if (!m_server.stageLiveMatch(team_scores, clock_left_s)) return false;
    feedRecord(encodeMatchState(matchState()));
    sendMatchStates();
    return true;
}

bool GameHost::stageFlagCarry(std::uint8_t flag_team, std::uint64_t agent_id) {
    return m_server.stageFlagCarry(flag_team, agent_id);
}

bool GameHost::stageAgentStats(std::uint64_t agent_id, PlayerStats const& stats,
                               std::optional<std::int64_t> banked) {
    if (!m_server.stageAgentStats(agent_id, stats, banked)) return false;
    m_stats_dirty = true;
    return true;
}

bool GameHost::stageAgentRole(std::uint64_t agent_id, PlayerRole role) {
    if (!m_server.setAgentRole(agent_id, role)) return false;
    m_stats_dirty = true;
    return true;
}

void GameHost::configureServerInfo(std::string server_name, std::string map_name, int max_players,
                                   bool local_player_is_playing, int max_spectators) {
    m_server_info_base.server_name = std::move(server_name);
    m_server_info_base.map_name = std::move(map_name);
    m_server_info_base.max_players =
        static_cast<std::uint8_t>(std::clamp(max_players, 0, k_max_players_limit));
    m_server_info_base.max_spectators =
        static_cast<std::uint8_t>(spectatorPlaces(max_players, max_spectators));
    m_local_player_is_playing = local_player_is_playing;
}

int GameHost::occupiedSlots() const {
    return (m_local_player_is_playing ? 1 : 0) + static_cast<int>(m_joiners.size());
}

bool GameHost::holdsPlayerPlace(Joiner const& joiner) const {
    return playingTeam(joiner).has_value() ||
           (joiner.agent_id && m_server.isQueueEntrant(*joiner.agent_id));
}

int GameHost::heldPlayerPlaces() const {
    auto const holders = std::ranges::count_if(
        m_joiners, [&](Joiner const& joiner) { return holdsPlayerPlace(joiner); });
    return (m_local_player_is_playing ? 1 : 0) + static_cast<int>(holders);
}

bool GameHost::playerPlaceRefused(Joiner const& joiner) const {
    int const places = m_server_info_base.max_players;
    return places > 0 && !holdsPlayerPlace(joiner) && heldPlayerPlaces() >= places;
}

bool GameHost::spectatesOutsideLadder(std::uint64_t agent_id) const {
    return m_server.teamOf(agent_id) == k_spectator_team && !m_server.isQueueEntrant(agent_id);
}

void GameHost::dropMarker(std::optional<SpawnMarkerData>& marker) {
    if (!marker) return;
    marker.reset();
    m_spawn_markers_dirty = true;
}

void GameHost::refusePlayerPlace(Joiner& joiner) {
    dropMarker(joiner.spawn_marker);
    joiner.pending_team.reset();
    joiner.pending_role = PlayerRole::k_flex;
    joiner.spectate_requested = true;
    std::string const line(k_players_full_line);
    sendServerLines(joiner, std::span<std::string const>(&line, 1));
    sendTeamAssigned(joiner, TeamAssignedData{k_spectator_team, true});
}

ServerInfoData GameHost::serverInfo() const {
    ServerInfoData info = m_server_info_base;
    // Every connection is counted on one side or the other, whether or not it has picked anything
    // yet: the sum is what admission holds to the places (serverFull), so the browser's numbers
    // and the refusal threshold can never disagree.
    int const connections = occupiedSlots();
    int const held = heldPlayerPlaces();
    int const seated = info.max_players > 0 ? std::min<int>(held, info.max_players) : held;
    int const spectators = std::min<int>(connections - seated, info.max_spectators);
    info.spectator_count = saturatedByte(static_cast<std::uint32_t>(spectators));
    info.player_count = saturatedByte(static_cast<std::uint32_t>(connections - spectators));
    return info;
}

std::vector<std::uint64_t> GameHost::clientIds() const {
    std::vector<std::uint64_t> ids;
    ids.reserve(m_joiners.size());
    for (Joiner const& joiner : m_joiners) {
        if (joiner.agent_id) ids.push_back(*joiner.agent_id);
    }
    return ids;
}

GameHost::Joiner* GameHost::joinerFor(PeerId peer) {
    for (Joiner& joiner : m_joiners) {
        if (joiner.peer == peer) return &joiner;
    }
    return nullptr;
}

GameHost::Joiner* GameHost::joinerForAgent(std::uint64_t agent_id) {
    for (Joiner& joiner : m_joiners) {
        if (joiner.agent_id && *joiner.agent_id == agent_id) return &joiner;
    }
    return nullptr;
}

bool GameHost::spawnPromoted(std::uint64_t agent_id, bool replace_body) {
    // Never disturb a standing body. The ego is queued at CONSTRUCTION (see
    // GameHost::GameHost), long before any respawnLocal -- so a k_up_next can
    // fire for an entrant that already has one (a pre-composed world's ego,
    // still holding its initial spawn). resetAgent replaces wholesale; calling
    // it here would teleport/re-suit a body nobody asked to move.
    auto const has_body = [&] {
        return std::any_of(m_server.state().agents.begin(), m_server.state().agents.end(),
                           [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
    };
    if (!replace_body && has_body()) return false;

    std::optional<SpawnRequestData> request;
    bool const entrant =
        agent_id == k_ego_agent_id ? m_local_picked_once : joinerForAgent(agent_id) != nullptr;
    if (agent_id == k_ego_agent_id) {
        request = m_local_last_spawn_request;
    } else if (Joiner* const joiner = joinerForAgent(agent_id); joiner != nullptr) {
        request = joiner->last_spawn_request;
    }
    if (!request && entrant && !replace_body) {
        std::uint8_t const team = m_server.teamOf(agent_id);
        SpawnPoint const fallback =
            defaultSpawnRequest(m_server.map(), team, m_server.zoneOwners());
        auto const allowed = std::ranges::find_if(k_unpicked_entrant_suits, [&](suit::SuitType s) {
            return !m_server.spawnRefusalFor(agent_id, team, s).has_value();
        });
        suit::SuitType const entrant_suit =
            allowed != k_unpicked_entrant_suits.end() ? *allowed : k_unpicked_entrant_suits.front();
        request = SpawnRequestData{.loadout = defaultLoadout(entrant_suit),
                                   .x_mm = std::llround(fallback.x_mm),
                                   .y_mm = std::llround(fallback.y_mm)};
    }
    if (!request) return false;
    SpawnPoint const point = selectSpawn(
        m_server.map(), m_server.teamOf(agent_id), m_server.zoneOwners(),
        static_cast<double>(request->x_mm), static_cast<double>(request->y_mm),
        reservationsExcept(agent_id), m_reservation_mm, m_server.state().rules.constraint.plane);
    SpawnMarkerData const marker{static_cast<std::int64_t>(point.x_mm),
                                 static_cast<std::int64_t>(point.y_mm), request->dir_x_milli,
                                 request->dir_y_milli, request->loadout.suit};
    if (agent_id == k_ego_agent_id) {
        m_local_spawn_marker = marker;
    } else if (Joiner* const joiner = joinerForAgent(agent_id); joiner != nullptr) {
        joiner->spawn_marker = marker;
    }
    m_spawn_markers_dirty = true;
    if (std::optional<SpawnRefusal> const refusal =
            m_server.spawnRefusalFor(agent_id, m_server.teamOf(agent_id), request->loadout.suit)) {
        Joiner const* const refused_joiner = joinerForAgent(agent_id);
        std::string const line =
            spawnRefusalLine(*refusal, refused_joiner == nullptr || !refused_joiner->delayed);
        deliverPrivateChat(agent_id, std::span<std::string const>(&line, 1));
        return false;
    }
    bool const built =
        m_server.resetAgent(agent_id, m_spawn_factory(request->loadout, point.x_mm, point.y_mm));
    if (Joiner* const joiner = joinerForAgent(agent_id); joiner != nullptr) {
        sendWelcome(*joiner);
    }
    return built;
}

namespace {
/// \brief The wire reason for a spawnRefusalFor refusal.
RespawnRefusalReason respawnRefusalReasonFor(SpawnRefusal const& refusal) {
    return refusal.kind == SpawnRefusalKind::k_no_lives ? RespawnRefusalReason::k_no_lives
                                                        : RespawnRefusalReason::k_suit_full;
}
}  // namespace

void GameHost::respawnDead() {
    std::vector<std::uint64_t> victims;
    for (DeathEvent const& death : m_server.events().deaths) victims.push_back(death.victim);
    for (std::uint64_t const id : victims) respawnHeld(id, true);
}

void GameHost::dropLostSpawns() {
    struct Dropped {
        bool request = false;
        bool body = false;
    };
    auto const drop = [&](std::optional<std::uint64_t> id, std::uint8_t team,
                          std::optional<SpawnRequestData>& request,
                          std::optional<SpawnMarkerData>& marker) {
        auto const lost = [&](std::int64_t x_mm, std::int64_t y_mm) {
            return spawnSpotLost(m_server.map(), team, m_server.zoneOwners(),
                                 static_cast<double>(x_mm), static_cast<double>(y_mm));
        };
        Dropped dropped;
        if (request && lost(request->x_mm, request->y_mm)) {
            request.reset();
            dropped.request = true;
        }
        if (marker && lost(marker->x_mm, marker->y_mm)) {
            marker.reset();
            m_spawn_markers_dirty = true;
        }
        if (!id) return dropped;
        auto const body =
            std::ranges::find(m_server.state().agents, *id,
                              [](PlayerState const& agent) { return agent.spawn.agent_id; });
        dropped.body = body != m_server.state().agents.end() &&
                       lost(toMillimeters(body->live.body.position.x),
                            toMillimeters(body->live.body.position.y)) &&
                       m_server.withdrawHeldBody(*id);
        return dropped;
    };
    std::string const line(k_spawn_spot_lost_line);
    std::span<std::string const> const lines(&line, 1);
    if (m_local_picked_once) {
        Dropped const dropped = drop(k_ego_agent_id, m_server.teamOf(k_ego_agent_id),
                                     m_local_last_spawn_request, m_local_spawn_marker);
        if (dropped.request || dropped.body) deliverPrivateChat(k_ego_agent_id, lines);
        if (dropped.body) ++m_local_respawn_refusals;
    }
    for (Joiner& joiner : m_joiners) {
        Dropped const dropped = drop(joiner.agent_id, spawnTeam(joiner), joiner.last_spawn_request,
                                     joiner.spawn_marker);
        if (dropped.body || (dropped.request && !joiner.delayed)) sendServerLines(joiner, lines);
        if (dropped.body) {
            joiner.reliable.send(encodeRespawnRefused(RespawnRefusalReason::k_no_spot));
        }
    }
}

void GameHost::respawnRoundEnd() {
    for (std::uint64_t const id : roundEndRespawnIds(m_server)) respawnHeld(id, false);
}

void GameHost::respawnHeld(std::uint64_t id, bool refuse_without_request) {
    bool const ego = id == k_ego_agent_id;
    if (ego && !m_local_picked_once) return;
    Joiner* const joiner = ego ? nullptr : joinerForAgent(id);
    if (!ego && joiner == nullptr) return;
    if (std::ranges::any_of(m_server.state().agents,
                            [&](PlayerState const& agent) { return agent.spawn.agent_id == id; })) {
        return;
    }
    std::optional<SpawnRequestData> const request =
        ego ? m_local_last_spawn_request : joiner->last_spawn_request;
    if (!request && !refuse_without_request) return;
    std::optional<RespawnRefusalReason> refused;
    if (!request) {
        refused = RespawnRefusalReason::k_no_spot;
    } else {
        std::uint8_t const team = m_server.teamOf(id);
        SpawnPoint const point = selectSpawn(
            m_server.map(), team, m_server.zoneOwners(), static_cast<double>(request->x_mm),
            static_cast<double>(request->y_mm), reservationsExcept(id), m_reservation_mm,
            m_server.state().rules.constraint.plane);
        if (std::optional<SpawnRefusal> const refusal =
                m_server.spawnRefusalFor(id, team, request->loadout.suit)) {
            std::string const line =
                spawnRefusalLine(*refusal, joiner == nullptr || !joiner->delayed);
            deliverPrivateChat(id, std::span<std::string const>(&line, 1));
            refused = respawnRefusalReasonFor(*refusal);
        } else {
            PlayerState spawn = m_spawn_factory(request->loadout, point.x_mm, point.y_mm);
            spawn.spawn.hold_until_release = true;
            if (!m_server.resetAgent(id, std::move(spawn))) {
                std::string const line(k_respawn_round_line);
                deliverPrivateChat(id, std::span<std::string const>(&line, 1));
                refused = RespawnRefusalReason::k_round;
            } else {
                SpawnMarkerData const marker{
                    static_cast<std::int64_t>(point.x_mm), static_cast<std::int64_t>(point.y_mm),
                    request->dir_x_milli, request->dir_y_milli, request->loadout.suit};
                if (ego) {
                    m_local_spawn_marker = marker;
                } else {
                    joiner->spawn_marker = marker;
                    sendWelcome(*joiner);
                }
                m_spawn_markers_dirty = true;
            }
        }
    }
    if (!refused) return;
    if (ego) {
        ++m_local_respawn_refusals;
    } else {
        joiner->reliable.send(encodeRespawnRefused(*refused));
    }
}

std::uint32_t GameHost::localRespawnRefusals() const { return m_local_respawn_refusals; }

void GameHost::respawnForLive() {
    std::vector<std::uint64_t> ids;
    ids.reserve(m_server.state().agents.size());
    for (PlayerState const& agent : m_server.state().agents) ids.push_back(agent.spawn.agent_id);
    for (std::uint64_t const id : ids) {
        auto const found =
            std::find_if(m_server.state().agents.begin(), m_server.state().agents.end(),
                         [&](PlayerState const& a) { return a.spawn.agent_id == id; });
        if (found == m_server.state().agents.end()) continue;
        Loadout const current{found->spawn.suit_type, found->spawn.loadout.weapons};
        Joiner* const joiner = id == k_ego_agent_id ? nullptr : joinerForAgent(id);
        std::optional<SpawnRequestData> const request =
            id == k_ego_agent_id ? m_local_last_spawn_request
            : joiner != nullptr  ? joiner->last_spawn_request
                                 : std::nullopt;
        double const hint_x_mm =
            request ? static_cast<double>(request->x_mm)
                    : static_cast<double>(toMillimeters(found->live.body.position.x));
        double const hint_y_mm =
            request ? static_cast<double>(request->y_mm)
                    : static_cast<double>(toMillimeters(found->live.body.position.y));
        SpawnPoint const point = selectSpawn(
            m_server.map(), m_server.teamOf(id), m_server.zoneOwners(), hint_x_mm, hint_y_mm,
            reservationsExcept(id), m_reservation_mm, m_server.state().rules.constraint.plane);
        Loadout loadout = request ? request->loadout : current;
        if (request && m_server.spawnRefusalFor(id, m_server.teamOf(id), loadout.suit)) {
            loadout = current;
        }
        if (m_server.spawnRefusalFor(id, m_server.teamOf(id), loadout.suit)) continue;
        SpawnMarkerData const marker{
            static_cast<std::int64_t>(point.x_mm), static_cast<std::int64_t>(point.y_mm),
            request ? request->dir_x_milli : 0, request ? request->dir_y_milli : 0, loadout.suit};
        if (id == k_ego_agent_id) {
            m_local_spawn_marker = marker;
            m_spawn_markers_dirty = true;
        } else if (joiner != nullptr) {
            joiner->spawn_marker = marker;
            m_spawn_markers_dirty = true;
        }
        m_server.resetAgent(id, m_spawn_factory(loadout, point.x_mm, point.y_mm));
        if (joiner != nullptr) {
            sendWelcome(*joiner);
        }
    }
}

std::vector<AgentIdentity> GameHost::roster() const {
    std::vector<AgentIdentity> entries;
    if (!m_local_identity.name.empty()) {
        AgentIdentity entry = m_local_identity;
        entry.agent_id = k_ego_agent_id;
        entry.uid = 0;
        entries.push_back(std::move(entry));
    }
    for (Joiner const& joiner : m_joiners) {
        if (joiner.agent_id && joiner.identity) {
            AgentIdentity entry = *joiner.identity;
            entry.agent_id = *joiner.agent_id;
            entry.uid = 0;
            entries.push_back(std::move(entry));
        }
    }
    for (auto const& [agent_id, identity] : m_bot_identities) {
        AgentIdentity entry = identity;
        entry.agent_id = agent_id;
        entry.uid = 0;
        entries.push_back(std::move(entry));
    }
    return entries;
}

SpectatorList GameHost::spectators() const {
    SpectatorList list;
    auto const add = [&](std::string name, std::optional<std::uint64_t> agent_id,
                         bool identity_arrived) {
        if (list.total < std::numeric_limits<std::uint8_t>::max()) ++list.total;
        if (list.names.size() == k_max_listed_spectators) return;
        if (name.empty() && agent_id) name = m_server.nameOf(*agent_id);
        if (name.empty()) {
            name = identity_arrived ? k_invalid_player_name : k_connecting_name;
        }
        list.names.push_back(std::move(name));
    };
    if (m_local_player_is_playing && m_server.teamOf(k_ego_agent_id) == k_spectator_team) {
        add(m_local_identity.name, k_ego_agent_id, true);
    }
    for (Joiner const& joiner : m_joiners) {
        if (joiner.agent_id && m_server.teamOf(*joiner.agent_id) != k_spectator_team) continue;
        add(joiner.identity ? joiner.identity->name : std::string{}, joiner.agent_id,
            joiner.identity.has_value());
    }
    return list;
}

std::vector<SpawnMarkerEntryData> GameHost::spawnMarkers() const {
    std::vector<SpawnMarkerEntryData> entries;
    if (m_local_spawn_marker) {
        entries.push_back(SpawnMarkerEntryData{k_ego_agent_id, m_server.teamOf(k_ego_agent_id),
                                               *m_local_spawn_marker});
    }
    for (Joiner const& joiner : m_joiners) {
        if (!joiner.spawn_marker) continue;
        std::uint8_t const team =
            joiner.agent_id ? m_server.teamOf(*joiner.agent_id) : joiner.pending_team.value_or(0);
        entries.push_back(SpawnMarkerEntryData{joiner.agent_id.value_or(k_unspawned_agent_id), team,
                                               *joiner.spawn_marker});
    }
    return entries;
}

std::vector<SpawnMarkerEntryData> GameHost::spawnMarkersFor(PeerId peer) const {
    std::vector<SpawnMarkerEntryData> entries = spawnMarkers();
    std::size_t index = m_local_spawn_marker ? 1 : 0;
    std::optional<std::uint8_t> viewer_team;
    for (Joiner const& joiner : m_joiners) {
        if (joiner.peer == peer) {
            viewer_team = joiner.agent_id ? m_server.teamOf(*joiner.agent_id)
                                          : joiner.pending_team.value_or(0);
        }
        if (!joiner.spawn_marker) continue;
        if (joiner.peer == peer && !joiner.agent_id) {
            entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(index));
            break;
        }
        ++index;
    }
    if (!viewer_team) return entries;
    std::erase_if(entries, [&](SpawnMarkerEntryData const& entry) {
        return !spawnMarkerVisibleTo(entry.team_id, *viewer_team);
    });
    return entries;
}

std::vector<ScoreEntryData> GameHost::scores() const { return scoreEntries(m_server); }

MatchStateData GameHost::matchState() const {
    MatchStateData data = m_server.matchStateData();
    data.mode_changes = m_mode_changes;
    return data;
}

SimRulesData GameHost::simRules() const {
    return SimRulesData{m_server.match().phase, m_server.state().rules.friendly_fire};
}

void GameHost::deliverChat(ChatLine const& line) {
    std::vector<std::byte> const datagram = encodeChatLine(line);
    bool const typed_by_spectator = line.from_agent != k_server_chat_agent_id &&
                                    m_server.teamOf(line.from_agent) == k_spectator_team;
    if (!typed_by_spectator) {
        feedRecord(datagram);
    } else if (m_record_feed_enabled) {
        m_record_feed.push_back(datagram);
    }
    if (m_server.chatVisibleTo(line, k_ego_agent_id)) m_local_chat.push_back(line);
    for (Joiner& joiner : m_joiners) {
        if (joiner.delayed && !typed_by_spectator) continue;
        if (joiner.agent_id && m_server.chatVisibleTo(line, *joiner.agent_id)) {
            joiner.reliable.send(datagram);
        }
    }
}

void GameHost::routeChatOrCommand(std::uint64_t from_agent, ChatScope scope,
                                  std::string_view text) {
    if (isMuted(from_agent) && !isChatCommand(sanitizeChatText(text))) {
        std::array<std::string, 1> const line{"you are muted"};
        deliverPrivateChat(from_agent, line);
        return;
    }
    if (from_agent != k_ego_agent_id) {
        std::string const sanitized = sanitizeChatText(text);
        if (isChatCommand(sanitized)) {
            ChatCommand const command = parseChatCommand(sanitized);
            if (command.name != "admin" && spectatorDelayed(from_agent)) {
                std::array<std::string, 1> const line{
                    std::string(k_delayed_spectator_command_line)};
                deliverPrivateChat(from_agent, line);
                return;
            }
            if (command.name == "admin" && !command.args.empty()) {
                Joiner* const joiner = joinerForAgent(from_agent);
                if (joiner != nullptr && !admitAdminAttempt(*joiner)) return;
            }
        }
    }
    std::vector<CommandPlayer> const players = commandPlayers();
    std::size_t latched_bots = 0;
    for (PendingCommand const& pending : m_pending_commands) {
        if (auto const* spawn = std::get_if<SpawnBotsCommand>(&pending.command)) {
            latched_bots += static_cast<std::size_t>(spawn->count);
        }
    }
    CommandRights rights = CommandRights::k_player;
    if (from_agent == k_ego_agent_id) {
        rights = CommandRights::k_host;
    } else if (isAdmin(from_agent)) {
        rights = CommandRights::k_admin;
    }
    CommandContext const context{m_map_catalog.listed,
                                 m_map_catalog.all,
                                 players,
                                 m_server.modeRules(),
                                 m_server.match().phase,
                                 m_command_bot_count + latched_bots,
                                 m_map_hosts_slice_wars,
                                 m_recording,
                                 m_configured_replay_fidelity,
                                 from_agent,
                                 rights,
                                 m_admin_password,
                                 m_command_rule_overlay,
                                 m_command_running_preset,
                                 m_command_configured_rules,
                                 m_command_ctf_overtime_min,
                                 m_server.map().flag_modes,
                                 std::string(mapStemOfPath(m_server_info_base.map_name)),
                                 &m_map_catalog.flag_modes};
    std::variant<std::monostate, ChatLine, CommandReply> result =
        handleChatOrCommand(m_server, from_agent, scope, text, context);
    if (auto* line = std::get_if<ChatLine>(&result)) {
        deliverChat(*line);
    } else if (auto* reply = std::get_if<CommandReply>(&result)) {
        deliverPrivateChat(from_agent, reply->lines);
        if (auto const* grant =
                reply->command ? std::get_if<GrantAdminCommand>(&*reply->command) : nullptr) {
            grantAdmin(grant->agent_id);
        } else if (auto const* cast =
                       reply->command ? std::get_if<CastVoteCommand>(&*reply->command) : nullptr) {
            castChatBallot(cast->agent_id, cast->yes);
        } else if (reply->command && std::holds_alternative<CallVoteCommand>(*reply->command)) {
            handleVoteCommand(*reply->command);
        } else if (reply->command) {
            queueCommand(PendingCommand{from_agent, std::move(*reply->command)});
        }
    }
}

namespace {
std::vector<std::uint64_t> voteEligible(std::span<CommandPlayer const> players) {
    std::vector<std::uint64_t> ids;
    for (CommandPlayer const& player : players) {
        if (!player.is_bot) ids.push_back(player.agent_id);
    }
    return ids;
}

std::string commandName(std::span<CommandPlayer const> players, std::uint64_t agent,
                        std::string fallback) {
    for (CommandPlayer const& player : players) {
        if (player.agent_id == agent) return player.name;
    }
    return fallback;
}
}  // namespace

void GameHost::handleVoteCommand(ServerCommand const& command) {
    std::int64_t const now_ns = static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
    std::vector<CommandPlayer> const players = commandPlayers();
    std::vector<std::uint64_t> const eligible = voteEligible(players);
    auto const broadcast = [&](std::string line) {
        deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, clampLine(std::move(line))});
    };
    auto const tell = [&](std::uint64_t agent, std::string line) {
        std::string const clamped = clampLine(std::move(line));
        deliverPrivateChat(agent, std::span<std::string const>(&clamped, 1));
    };
    if (auto const* call = std::get_if<CallVoteCommand>(&command)) {
        if (m_vote) {
            tell(call->caller, "a vote is running: " + m_vote->question);
            return;
        }
        std::pair<bool, std::uint64_t> const caller_key = voteCallKey(call->caller);
        if (call->caller != k_ego_agent_id) {
            auto const blocked = m_vote_call_blocked_until.find(caller_key);
            if (blocked != m_vote_call_blocked_until.end() && now_ns < blocked->second) {
                std::int64_t const wait_s = std::max<std::int64_t>(
                    1, (blocked->second - now_ns + 999'999'999) / 1'000'000'000);
                tell(call->caller, "vote call blocked, wait " + std::to_string(wait_s) + " s");
                return;
            }
        }
        m_vote = RunningVote{call->caller, caller_key, call->proposal, call->question,
                             openVote(call->caller, now_ns)};
        VoteCount const count = countVote(m_vote->ballots, eligible);
        broadcast(commandName(players, call->caller, m_server.nameOf(call->caller)) +
                  " called a vote: " + call->question + "; /y or /n (" + std::to_string(count.yes) +
                  "/" + std::to_string(count.needed) + " yes)");
    } else if (auto const* cast = std::get_if<CastVoteCommand>(&command)) {
        if (!m_vote) {
            tell(cast->agent_id, "no vote is running");
            return;
        }
        m_vote->ballots = withBallot(std::move(m_vote->ballots), cast->agent_id, cast->yes, now_ns);
        VoteCount const count = countVote(m_vote->ballots, eligible);
        broadcast(commandName(players, cast->agent_id, m_server.nameOf(cast->agent_id)) +
                  (cast->yes ? " votes yes: " : " votes no: ") + std::to_string(count.yes) + "/" +
                  std::to_string(count.needed) + " yes, " + std::to_string(count.no) + " no");
    }
    settleVote();
}

void GameHost::settleVote() {
    if (!m_vote) return;
    std::int64_t const now_ns = static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
    std::vector<std::uint64_t> const eligible = voteEligible(commandPlayers());
    VoteVerdict const verdict = voteVerdict(m_vote->ballots, eligible, now_ns);
    if (verdict == VoteVerdict::k_open) return;
    RunningVote const vote = std::move(*m_vote);
    m_vote.reset();
    std::string const line =
        (verdict == VoteVerdict::k_passed ? "vote passed: " : "vote failed: ") + vote.question;
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, clampLine(line)});
    if (verdict == VoteVerdict::k_failed && vote.caller != k_ego_agent_id) {
        m_vote_call_blocked_until[vote.caller_key] = now_ns + k_vote_call_cooldown_ns;
    }
    if (verdict == VoteVerdict::k_passed) {
        queueCommand(PendingCommand{
            vote.caller, std::visit([](auto const& proposal) -> ServerCommand { return proposal; },
                                    vote.proposal)});
    }
}

std::vector<CommandPlayer> GameHost::commandPlayers() const {
    std::vector<CommandPlayer> players;
    if (m_local_player_is_playing) {
        players.push_back(CommandPlayer{k_ego_agent_id, m_server.nameOf(k_ego_agent_id),
                                        m_server.teamOf(k_ego_agent_id), false, true});
    }
    for (Joiner const& joiner : m_joiners) {
        if (!joiner.agent_id) continue;
        std::string name = joiner.identity && !joiner.identity->name.empty()
                               ? joiner.identity->name
                               : m_server.nameOf(*joiner.agent_id);
        players.push_back(CommandPlayer{*joiner.agent_id, std::move(name),
                                        m_server.teamOf(*joiner.agent_id), false, false,
                                        joiner.is_admin, isMuted(*joiner.agent_id)});
    }
    for (PlayerState const& agent : m_server.state().agents) {
        if (agent.spawn.agent_id == k_ego_agent_id) continue;
        bool const owned = std::ranges::any_of(m_joiners, [&](Joiner const& joiner) {
            return joiner.agent_id == agent.spawn.agent_id;
        });
        if (owned) continue;
        players.push_back(CommandPlayer{agent.spawn.agent_id, m_server.nameOf(agent.spawn.agent_id),
                                        m_server.teamOf(agent.spawn.agent_id), true, false});
    }
    return players;
}

void GameHost::setCommandSessionFacts(std::size_t bot_count, bool map_hosts_slice_wars) {
    m_command_bot_count = bot_count;
    m_map_hosts_slice_wars = map_hosts_slice_wars;
}

void GameHost::setCommandRuleState(RuleOverlay overlay, std::string running_preset) {
    m_command_rule_overlay = std::move(overlay);
    m_command_running_preset = std::move(running_preset);
}

void GameHost::setCommandConfiguredRules(ModeRules configured_rules,
                                         std::int32_t ctf_overtime_min) {
    m_command_configured_rules = configured_rules;
    m_command_ctf_overtime_min = ctf_overtime_min;
}

void GameHost::broadcastServerLine(std::string_view line) {
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, clampLine(std::string(line))});
}

void GameHost::setAdminPassword(std::string password) { m_admin_password = std::move(password); }

bool GameHost::isAdmin(std::uint64_t agent_id) const {
    return std::ranges::any_of(m_joiners, [&](Joiner const& joiner) {
        return joiner.is_admin && joiner.agent_id == agent_id;
    });
}

void GameHost::setSpectatorDelay(int seconds) {
    m_spectator_delay_s = seconds;
    if (seconds > 0) m_delay_ring.emplace(seconds * k_ticks_per_second + k_delay_ring_slack_ticks);
    m_delay_ring_is_new = m_delay_ring.has_value();
}

bool GameHost::joinerDelayed(Joiner const& joiner) const {
    if (m_spectator_delay_s <= 0 || joiner.is_admin) return false;
    if (playingTeam(joiner)) {
        return matchDelayed() && joiner.bodiless_ticks >= k_team_bodiless_live_ticks;
    }
    return joiner.agent_id ? !m_server.isQueueEntrant(*joiner.agent_id) : matchDelayed();
}

std::optional<std::uint8_t> GameHost::playingTeam(Joiner const& joiner) const {
    if (!joiner.agent_id) return joiner.pending_team;
    std::uint8_t const team = m_server.teamOf(*joiner.agent_id);
    return team == k_spectator_team ? std::nullopt : std::optional(team);
}

// ISSUE 26-12-22-27 A spawn request on record keeps a player live without ever playing
bool GameHost::owedBody(Joiner const& joiner, std::uint8_t team) const {
    if (!joiner.last_spawn_request) return true;
    if (joiner.agent_id && (isEliminated(m_server.match(), *joiner.agent_id) ||
                            !shootoutBodyAllowed(m_server.match(), *joiner.agent_id))) {
        return false;
    }
    std::optional<SpawnRefusal> const refusal =
        m_server.spawnRefusalFor(joiner.agent_id, team, joiner.last_spawn_request->loadout.suit);
    return !refusal || refusal->kind != SpawnRefusalKind::k_no_lives;
}

void GameHost::countBodilessTicks() {
    if (!matchDelayed()) return;
    for (Joiner& joiner : m_joiners) {
        bool const has_body = std::ranges::any_of(
            m_server.state().agents,
            [&](PlayerState const& agent) { return joiner.agent_id == agent.spawn.agent_id; });
        if (has_body) {
            joiner.bodiless_ticks = 0;
            continue;
        }
        std::optional<std::uint8_t> const team = playingTeam(joiner);
        if (team && owedBody(joiner, *team)) {
            joiner.bodiless_ticks = std::min(joiner.bodiless_ticks + 1, k_team_bodiless_live_ticks);
        }
    }
}

bool GameHost::matchDelayed() const {
    return m_spectator_delay_s > 0 && !ladderRounds(m_server.match());
}

void GameHost::turnDelayedWhereDue() {
    if (!m_delay_ring) return;
    for (Joiner& joiner : m_joiners) {
        if (joiner.delayed || !joinerDelayed(joiner)) continue;
        joiner.delayed = true;
        joiner.next_batch.reset();
        joiner.last_redacted_state.clear();
        joiner.loadouts_owed = false;
        joiner.owed_summaries.clear();
        joiner.rounds_owed = false;
        joiner.events_lost_at.reset();
        sendDelayState(joiner);
    }
}

bool GameHost::mayTurnLive(Joiner const& joiner) const {
    if (joinerDelayed(joiner)) return false;
    if (joiner.last_welcome_tick && m_server.state().tick <= *joiner.last_welcome_tick) {
        return false;
    }
    bool const too_soon =
        joiner.last_live_switch_tick &&
        m_ticks_since_start - *joiner.last_live_switch_tick < k_delay_live_switch_min_ticks;
    return !too_soon || std::ranges::any_of(m_server.state().agents, [&](PlayerState const& agent) {
        return joiner.agent_id == agent.spawn.agent_id;
    });
}

void GameHost::turnLive(Joiner& joiner) {
    joiner.delayed = false;
    joiner.last_live_switch_tick = m_ticks_since_start;
    joiner.last_acked_ns.reset();
    joiner.uplink_slack.reset();
    joiner.acked_at_produced.clear();
    joiner.sent.clear();
    joiner.last_poll = PollState{};
    // ISSUE 26-12-11-06 A map change's session info and Welcome are not restated after a full
    // reliable outbox; neither is this sequence.
    sendDelayState(joiner);
    joiner.reliable.send(encodeSessionInfo(sessionInfo()));
    joiner.reliable.send(welcomeFor(joiner));
    joiner.last_welcome_tick = m_server.state().tick;
    joiner.reliable.send(encodeMatchState(matchState()));
    joiner.reliable.send(encodeSimRules(simRules()));
    queueAllLoadouts(joiner);
    if (std::exchange(joiner.team_backlog_owed, false)) sendTeamBacklog(joiner);
    joiner.rounds_owed = true;
    joiner.events_lost_at.reset();
}

void GameHost::sendDelayBatches(Joiner& joiner) {
    std::int64_t const delay_ticks = m_spectator_delay_s * k_ticks_per_second;
    if (!joiner.next_batch) joiner.next_batch = m_delay_ring->startFor(delay_ticks);
    if (!joiner.next_batch) return;
    joiner.next_batch = std::max(*joiner.next_batch, m_delay_ring->oldest().value_or(0));
    int queued = 0;
    while (queued < k_delay_batches_per_tick &&
           joiner.reliable.outboxRoom() > k_delay_outbox_reserve) {
        std::vector<std::byte> const* const batch =
            m_delay_ring->dueBatch(*joiner.next_batch, delay_ticks);
        if (batch == nullptr) return;
        if (batch->size() <= k_max_message_bytes) {
            joiner.reliable.send(*batch);
            ++*joiner.next_batch;
            ++queued;
            continue;
        }
        if (!m_long_delay_batch_logged) {
            m_long_delay_batch_logged = true;
            std::printf(
                "[net] a delayed-stream batch of %zu bytes is too long to send; skipped to "
                "the next key\n",
                batch->size());
        }
        std::optional<std::uint64_t> const key = m_delay_ring->nextKeyAfter(*joiner.next_batch);
        if (!key) return;
        joiner.next_batch = key;
    }
}

void GameHost::sendDelayState(Joiner& joiner) {
    if (!m_delay_ring) return;
    DelayStateData state{.delayed = joiner.delayed,
                         .delay_s = static_cast<std::uint16_t>(m_spectator_delay_s)};
    if (joiner.delayed) {
        std::int64_t const ticks =
            m_delay_ring->ticksUntilStart(m_spectator_delay_s * k_ticks_per_second);
        state.starts_in_s =
            static_cast<std::uint16_t>((ticks + k_ticks_per_second - 1) / k_ticks_per_second);
    }
    // ISSUE 26-12-11-06 A k_delay_state a full reliable outbox refuses is not restated.
    joiner.reliable.send(encodeDelayState(state));
    if (!joiner.delayed) return;
    if (std::optional<std::uint8_t> const team = playingTeam(joiner)) {
        sendTeamAssigned(joiner, TeamAssignedData{*team, false});
    }
}

std::vector<std::byte> GameHost::welcomeFor(Joiner const& joiner) const {
    WorldState bare;
    if (joiner.delayed) {
        bare.tick = m_server.state().tick;
        bare.rules = m_server.state().rules;
    }
    return encodeWelcome(joiner.agent_id.value_or(k_unspawned_agent_id),
                         joiner.delayed ? bare : m_server.state(), m_map_generation,
                         joiner.reliable.epoch(), actionSeqFloor(joiner.action_seq_taken),
                         m_server_info_base.map_name);
}

void GameHost::sendWelcome(Joiner& joiner) {
    m_link->sendTo(joiner.peer, welcomeFor(joiner));
    joiner.last_welcome_tick = m_server.state().tick;
}

std::vector<std::byte> GameHost::redactedState() const {
    MatchStateData state = redactedMatchState(matchState());
    state.team_population = memberPopulation();
    return encodeMatchState(state);
}

std::array<std::uint8_t, k_max_teams + 1> GameHost::memberPopulation() const {
    std::array<std::uint8_t, k_max_teams + 1> population{};
    auto const count = [&](std::uint64_t agent_id) {
        std::size_t const team = m_server.teamOf(agent_id);
        if (team < population.size() && population[team] < 255) ++population[team];
    };
    if (m_local_player_is_playing) count(k_ego_agent_id);
    for (Joiner const& joiner : m_joiners) {
        if (joiner.agent_id) count(*joiner.agent_id);
    }
    for (std::uint64_t const bot : m_known_bots) count(bot);
    for (PlayerState const& agent : m_server.state().agents) {
        std::uint64_t const id = agent.spawn.agent_id;
        if (isBot(id) && !m_known_bots.contains(id)) count(id);
    }
    return population;
}

void GameHost::sendRedactedState(Joiner& joiner, std::vector<std::byte> state) {
    joiner.last_redacted_state = std::move(state);
    m_link->sendTo(joiner.peer, joiner.last_redacted_state);
}

void GameHost::sendMatchStates() { sendToLiveJoiners({encodeMatchState(matchState())}); }

void GameHost::sendToLiveJoiners(std::vector<std::vector<std::byte>> const& datagrams) {
    for (Joiner& joiner : m_joiners) {
        if (joiner.delayed) continue;
        try {
            for (std::vector<std::byte> const& datagram : datagrams) {
                m_link->sendTo(joiner.peer, datagram);
            }
        } catch (std::exception const& e) {
            countSendFailure(joiner, e);
        }
    }
}

void GameHost::sendSpawnMarkers(Joiner const& joiner, std::uint32_t set) {
    for (std::vector<std::byte>& batch :
         encodeSpawnMarkerBatches(spawnMarkersFor(joiner.peer), set)) {
        m_link->sendTo(joiner.peer, std::move(batch));
    }
}

bool GameHost::joinerDelayed(PeerId peer) const {
    auto const joiner = std::ranges::find(m_joiners, peer, &Joiner::peer);
    return joiner != m_joiners.end() && joinerDelayed(*joiner);
}

bool GameHost::spectatorDelayed(std::uint64_t agent_id) const {
    auto const owner = std::ranges::find_if(
        m_joiners, [&](Joiner const& joiner) { return joiner.agent_id == agent_id; });
    return owner != m_joiners.end() && joinerDelayed(*owner);
}

void GameHost::grantAdmin(std::uint64_t agent_id) {
    auto const owner = std::ranges::find_if(
        m_joiners, [&](Joiner const& joiner) { return joiner.agent_id == agent_id; });
    if (owner == m_joiners.end()) return;
    owner->is_admin = true;
    std::string const name = commandName(commandPlayers(), agent_id, m_server.nameOf(agent_id));
    std::string const line = clampLine(name + " is admin");
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, line});
    if (owner->delayed) sendServerLines(*owner, std::span<std::string const>(&line, 1));
}

void GameHost::postLocalChat(ChatScope scope, std::string_view text) {
    routeChatOrCommand(k_ego_agent_id, scope, text);
}

std::vector<ChatLine> GameHost::takeLocalChat() { return std::exchange(m_local_chat, {}); }

GameServer::VoiceAdmissionKind GameHost::routeVoiceCall(std::uint64_t speaker, VoiceCall call) {
    if (isMuted(speaker)) {
        std::array<std::string, 1> const line{"you are muted"};
        deliverPrivateChat(speaker, line);
        return GameServer::VoiceAdmissionKind::k_refused;
    }
    GameServer::VoiceAdmission const admission = m_server.admitVoiceCall(speaker, call);
    switch (admission.kind) {
        case GameServer::VoiceAdmissionKind::k_refused:
            return GameServer::VoiceAdmissionKind::k_refused;
        case GameServer::VoiceAdmissionKind::k_rate_limited: {
            std::array<std::string, 1> const line{GameServer::voiceBlockedLine(admission.wait_ns)};
            deliverPrivateChat(speaker, line);
            return GameServer::VoiceAdmissionKind::k_rate_limited;
        }
        case GameServer::VoiceAdmissionKind::k_said:
            break;
    }
    VoiceDelivery const delivery{speaker, call};
    if (m_local_player_is_playing && m_server.voiceReaches(delivery, k_ego_agent_id)) {
        m_local_voice.push_back(delivery);
    }
    for (Joiner& joiner : m_joiners) {
        if (joiner.delayed) continue;
        if (joiner.agent_id && m_server.voiceReaches(delivery, *joiner.agent_id)) {
            joiner.reliable.send(encodeVoiceLine(delivery));
        }
    }
    feedRecord(encodeVoiceLine(delivery));
    return GameServer::VoiceAdmissionKind::k_said;
}

void GameHost::postLocalVoiceCall(VoiceCall call) { routeVoiceCall(k_ego_agent_id, call); }

std::vector<VoiceDelivery> GameHost::takeLocalVoiceLines() {
    return std::exchange(m_local_voice, {});
}

std::string GameHost::chatBlockedLine(std::int64_t wait_ns) {
    constexpr std::int64_t k_ns_per_s = 1'000'000'000;
    std::int64_t const seconds = std::max<std::int64_t>(1, (wait_ns + k_ns_per_s - 1) / k_ns_per_s);
    return "chat blocked, wait " + std::to_string(seconds) + " s";
}

ChatCooldown& GameHost::chatCooldownOf(Joiner& joiner) {
    if (joiner.identity && joiner.identity->uid != 0)
        return m_chat_cooldowns_by_uid[joiner.identity->uid];
    return joiner.chat_cooldown;
}

void GameHost::sendTeamBacklog(Joiner& joiner) {
    if (!joiner.agent_id) return;
    for (ChatLine const& line : m_server.recentChat()) {
        if (line.scope == ChatScope::k_all) continue;
        if (!m_server.chatVisibleTo(line, *joiner.agent_id)) continue;
        joiner.reliable.send(encodeChatLine(line));
    }
}

void GameHost::deliverPrivateChat(std::uint64_t agent, std::span<std::string const> lines) {
    if (agent == k_ego_agent_id) {
        for (std::string const& line : lines) {
            m_local_chat.push_back(ChatLine{k_server_chat_agent_id, ChatScope::k_all, line});
        }
        return;
    }
    Joiner* const joiner = joinerForAgent(agent);
    if (joiner == nullptr) return;
    sendServerLines(*joiner, lines);
}

void GameHost::replyToRequester(std::uint64_t agent, std::span<std::string const> lines) {
    bool const reachable =
        agent == k_ego_agent_id ? m_local_player_is_playing : joinerForAgent(agent) != nullptr;
    if (reachable) {
        deliverPrivateChat(agent, lines);
        return;
    }
    for (std::string const& line : lines) broadcastServerLine(line);
}

void GameHost::sendServerLines(Joiner& joiner, std::span<std::string const> lines) {
    for (std::string const& line : lines) {
        joiner.reliable.send(
            encodeChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all, line}));
    }
}

bool GameHost::isBot(std::uint64_t agent_id) const {
    if (agent_id == k_ego_agent_id) return false;
    if (std::ranges::any_of(m_joiners,
                            [&](Joiner const& joiner) { return joiner.agent_id == agent_id; })) {
        return false;
    }
    return std::ranges::any_of(m_server.state().agents, [&](PlayerState const& agent) {
        return agent.spawn.agent_id == agent_id;
    });
}

bool GameHost::kickAgent(std::uint64_t agent_id) {
    if (Joiner const* const joiner = joinerForAgent(agent_id)) {
        PeerId const peer = joiner->peer;
        sendKickRefusal(peer);
        releaseJoinerByPeer(peer);
        return true;
    }
    if (!isBot(agent_id)) return false;
    m_server.removeAgent(agent_id);
    m_known_bots.erase(agent_id);
    return true;
}

GameHost::KickBanResult GameHost::kickBan(std::uint64_t agent_id) {
    Joiner const* const joiner = joinerForAgent(agent_id);
    if (joiner == nullptr) return KickBanResult::k_gone;
    std::uint64_t const uid = joiner->identity ? joiner->identity->uid : 0;
    PeerId const peer = joiner->peer;
    sendKickRefusal(peer);
    releaseJoinerByPeer(peer);
    if (uid == 0) return KickBanResult::k_kicked;
    banUid(m_bans, uid, static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns);
    return KickBanResult::k_banned;
}

bool GameHost::isBanned(std::uint64_t uid) const {
    return uidBanned(m_bans, uid,
                     static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns);
}

bool GameHost::setMuted(std::uint64_t agent_id, bool muted) {
    Joiner const* const joiner = joinerForAgent(agent_id);
    if (joiner == nullptr || isMuted(agent_id) == muted) return false;
    std::uint64_t const uid = joiner->identity ? joiner->identity->uid : 0;
    if (muted && uid != 0) {
        m_muted_uids.insert(uid);
    } else if (muted) {
        m_muted_agents.insert(agent_id);
    } else {
        m_muted_uids.erase(uid);
        m_muted_agents.erase(agent_id);
    }
    std::string const name = commandName(commandPlayers(), agent_id, m_server.nameOf(agent_id));
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                         clampLine(name + (muted ? " is muted" : " is unmuted"))});
    return true;
}

bool GameHost::isMuted(std::uint64_t agent_id) const {
    auto const owner = std::ranges::find_if(
        m_joiners, [&](Joiner const& joiner) { return joiner.agent_id == agent_id; });
    if (owner == m_joiners.end()) return false;
    if (m_muted_agents.contains(agent_id)) return true;
    std::uint64_t const uid = owner->identity ? owner->identity->uid : 0;
    return uid != 0 && m_muted_uids.contains(uid);
}

bool GameHost::forceTeam(std::uint64_t agent_id, std::uint8_t team) {
    Joiner* const joiner = joinerForAgent(agent_id);
    bool const is_local_ego = agent_id == k_ego_agent_id && m_local_player_is_playing;
    if (joiner == nullptr && !is_local_ego) return false;
    if (joiner != nullptr && playerPlaceRefused(*joiner)) return false;
    if (!m_server.assignTeam(agent_id, team)) return false;
    if (joiner != nullptr) {
        sendTeamAssigned(*joiner, TeamAssignedData{team, true});
    }
    std::array<std::string, 1> const line{"you were moved to " + teamDisplayName(team)};
    deliverPrivateChat(agent_id, line);
    return true;
}

bool GameHost::forceSpectate(std::uint64_t agent_id) {
    Joiner* const joiner = joinerForAgent(agent_id);
    bool const is_local_ego = agent_id == k_ego_agent_id && m_local_player_is_playing;
    if (joiner == nullptr && !is_local_ego) return false;
    m_server.assignSpectator(agent_id);
    if (spectatesOutsideLadder(agent_id)) {
        dropMarker(joiner != nullptr ? joiner->spawn_marker : m_local_spawn_marker);
    }
    if (joiner != nullptr) {
        sendTeamAssigned(*joiner, TeamAssignedData{k_spectator_team, true});
    }
    std::array<std::string, 1> const line{"you were moved to spectators"};
    deliverPrivateChat(agent_id, line);
    return true;
}

std::uint64_t GameHost::addBot(PlayerState bot) {
    std::uint8_t const team = bot.spawn.team_id;
    std::uint64_t const id = m_server.addAgent(std::move(bot));
    if (team != 0) (void)m_server.assignTeam(id, team);
    return id;
}

// ISSUE 26-12-22-29 A delayed player's client can keep an old team
void GameHost::resetTeamsForNewMode() {
    ++m_mode_changes;
    ModeRules const& rules = m_server.modeRules();
    auto const kept = [&rules](std::uint8_t team) {
        return teamKeptAcrossModeChange(rules.kind, rules.life, rules.team_count, team);
    };
    for (Joiner& joiner : m_joiners) {
        if (joiner.agent_id && !kept(m_server.teamOf(*joiner.agent_id))) {
            m_server.assignSpectator(*joiner.agent_id);
        }
        if (joiner.pending_team && !kept(*joiner.pending_team)) joiner.pending_team.reset();
        joiner.pending_role = PlayerRole::k_flex;
        joiner.spawn_marker.reset();
        joiner.last_spawn_request.reset();
        joiner.deferred_spawn.reset();
        // The client of a joiner without an id asks again only when its team is not kept.
        bool const drops_held_team =
            joiner.agent_id ||
            (joiner.deferred_team && joiner.deferred_team->kind == TeamRequestKind::k_join_team &&
             !kept(joiner.deferred_team->team_id));
        if (drops_held_team) {
            joiner.deferred_team.reset();
        } else if (joiner.deferred_team) {
            joiner.deferred_team->role = PlayerRole::k_flex;
        }
    }
    if (m_local_player_is_playing && !kept(m_server.teamOf(k_ego_agent_id))) {
        m_server.assignSpectator(k_ego_agent_id);
    }
    m_local_spawn_marker.reset();
    m_local_last_spawn_request.reset();
    m_spawn_markers_dirty = true;
}

std::vector<PendingCommand> GameHost::takePendingCommands() {
    return std::exchange(m_pending_commands, {});
}

namespace {

// A joiner stream's retransmission timeout until its first round-trip sample: one snapshot
// period.
constexpr std::int64_t k_host_stream_initial_rto_ticks = 5;
// Floor of a joiner stream's computed timeout: one tick above k_reliable_rto_granularity_ticks,
// the drain and poll quantization alone, so a near-zero round trip still leaves a tick of slack.
constexpr std::int64_t k_host_stream_min_rto_ticks = 3;
// Ceiling of a joiner stream's timeout and backoff: 1 s, far below the stuck-peer release.
constexpr std::int64_t k_host_stream_max_rto_ticks = 100;
// How many host ticks before a k_inputs the joiner's previous one may lie for the snapshot tick it
// names to give a round-trip sample; jitter alone leaves single ticks empty.
constexpr std::int64_t k_max_inputs_gap_for_rtt_ticks = 2;
// Acks in a row without a round-trip sample after which a joiner stream takes one from a resent
// seq.
constexpr int k_host_stream_resent_sample_acks = 16;
// How many times a kick's refusal datagrams are sent.
constexpr int k_kick_refusal_repeats = 3;

/// \brief The reliable stream config of every joiner: a timeout from the measured round trip,
///   5 ticks until the first sample, between 3 and 100 ticks after it, no early resends, and a
///   sample from a resent seq after 16 acks in a row without one, because a delayed joiner acks no
///   snapshot and its round trip would otherwise never be measured.
ReliableStreamConfig hostJoinerStreamConfig() {
    return ReliableStreamConfig{.initial_rto_ticks = k_host_stream_initial_rto_ticks,
                                .min_rto_ticks = k_host_stream_min_rto_ticks,
                                .max_rto_ticks = k_host_stream_max_rto_ticks,
                                .resent_sample_after_acks = k_host_stream_resent_sample_acks};
}

}  // namespace

void GameHost::sendKickRefusal(PeerId peer) {
    std::vector<std::byte> const refusal = encodeJoinRefused(JoinRefusalReason::k_kicked);
    for (int repeat = 0; repeat < k_kick_refusal_repeats; ++repeat) {
        m_link->sendTo(peer, refusal);
    }
    Joiner* const joiner = joinerFor(peer);
    if (joiner == nullptr) return;
    // An admitted client delivers the refusal in order: the clock one maximum timeout ahead
    // makes every unacked payload due, so the refusal's predecessors go out with it.
    std::ignore = joiner->reliable.send(refusal);
    for (std::vector<std::byte> const& datagram : joiner->reliable.drainOutgoing(
             static_cast<std::int64_t>(m_ticks_since_start) + k_host_stream_max_rto_ticks)) {
        for (int repeat = 0; repeat < k_kick_refusal_repeats; ++repeat) {
            m_link->sendTo(peer, datagram);
        }
    }
}

void GameHost::queueCommand(PendingCommand pending) {
    auto const* change = std::get_if<ChangeMapCommand>(&pending.command);
    if (change == nullptr) {
        m_pending_commands.push_back(std::move(pending));
        return;
    }
    ModeKind const mode = change->mode.value_or(m_server.modeRules().kind);
    std::string line = "switching map to " + change->stem + " (" + std::string(modeName(mode)) +
                       ") in " + std::to_string(k_map_switch_hold_s) + " s";
    m_map_switch = HeldMapSwitch{
        std::move(pending), mode,
        m_ticks_since_start + static_cast<std::uint64_t>(k_map_switch_hold_s * k_ticks_per_second),
        k_map_switch_hold_s};
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, clampLine(std::move(line))});
}

void GameHost::advanceMapSwitch() {
    if (!m_map_switch) return;
    std::int64_t const left = static_cast<std::int64_t>(m_map_switch->due_tick) -
                              static_cast<std::int64_t>(m_ticks_since_start);
    if (left <= 0) {
        m_pending_commands.push_back(std::move(m_map_switch->pending));
        m_map_switch.reset();
        return;
    }
    std::int64_t const seconds = (left + k_ticks_per_second - 1) / k_ticks_per_second;
    if (seconds >= m_map_switch->last_announced_s) return;
    m_map_switch->last_announced_s = seconds;
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                         clampLine("switching map in " + std::to_string(seconds) + " s")});
}

std::optional<PendingMapSwitch> GameHost::pendingMapSwitch() const {
    if (!m_map_switch) return std::nullopt;
    auto const& change = std::get<ChangeMapCommand>(m_map_switch->pending.command);
    std::int64_t const left = static_cast<std::int64_t>(m_map_switch->due_tick) -
                              static_cast<std::int64_t>(m_ticks_since_start);
    return PendingMapSwitch{change.stem, m_map_switch->mode, left * k_physics_tick_ns};
}

void GameHost::changeMap(std::string map_name, GameMap map, WorldState initial) {
    if (m_vote) {
        std::string const line = clampLine("vote cancelled: " + m_vote->question);
        m_vote.reset();
        deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, line});
    }
    m_server.resetWorld(std::move(map), std::move(initial));
    m_bot_identities.clear();
    m_snapshot_ring.clear();
    // The wire/browser file form "maps/<stem>.map.ubd", built from the bare catalogue stem this
    // function takes; ServeSettings::map_name has the same shape because callers wrap the config's
    // map_path (by default a bare stem) in mapFilePath.
    // ISSUE 27-01-01-05 a map served from outside maps/ gets another name at every rebuild
    m_server_info_base.map_name = mapFilePath(map_name);
    for (Joiner& joiner : m_joiners) {
        if (joiner.agent_id) m_server.setAuthored(*joiner.agent_id);
        joiner.spawn_marker.reset();
        joiner.last_spawn_request.reset();
        joiner.deferred_spawn.reset();
        // Without an id the held request stays: its client may not ask again.
        if (joiner.agent_id) joiner.deferred_team.reset();
        joiner.last_welcome_tick.reset();
        joiner.last_acked_ns.reset();
        joiner.uplink_slack.reset();
        joiner.acked_at_produced.clear();
        joiner.sent.clear();
        joiner.last_poll = PollState{};
        joiner.rounds_owed = false;
        joiner.events_lost_at.reset();
    }
    ++m_map_generation;
    m_round_launches.clear();
    m_beam_shots.clearOpen();
    m_long_delay_batch_logged = false;
    m_known_bots.clear();
    m_local_spawn_marker.reset();
    m_local_last_spawn_request.reset();
    m_spawn_markers_dirty = true;
    SessionInfoData const session_info = sessionInfo();
    // Sent once plainly (the fast path) and once through each joiner's reliable stream, so a
    // lossy link cannot lose them for good; the stream delivers this copy after every old-map
    // batch still unacked. A new-map batch may reach a joined client before it: the client holds
    // that batch until this Welcome (session/held_game_events.hpp). The client adopts whichever
    // copy arrives first and ignores the other (same world tick).
    //
    // ISSUE 26-12-11-06 A map change's session info and Welcome are not restated after a full
    // reliable outbox.
    for (Joiner& joiner : m_joiners) {
        std::vector<std::byte> const session_datagram = encodeSessionInfo(session_info);
        m_link->sendTo(joiner.peer, session_datagram);
        if (joiner.delayed) {
            joiner.reliable.send(session_datagram);
            sendRedactedState(joiner, redactedState());
            continue;
        }
        std::vector<std::byte> const welcome = welcomeFor(joiner);
        m_link->sendTo(joiner.peer, welcome);
        joiner.last_welcome_tick = m_server.state().tick;
        joiner.reliable.send(session_datagram);
        joiner.reliable.send(welcome);
        queueAllLoadouts(joiner);
    }
    sendMatchStates();
    if (feedsAnything()) {
        for (std::vector<std::byte> const& datagram : convergentGroup()) feedRecord(datagram);
    }
}

bool GameHost::matchStateChangedSinceBroadcast() const {
    MatchState const& match = m_server.match();
    return match.phase != m_last_broadcast_phase ||
           (match.countdown_left > 0) != m_last_broadcast_countdown ||
           match.overtime != m_last_broadcast_overtime ||
           m_server.shootoutShownLines() != m_last_broadcast_lines ||
           match.team_scores != m_last_broadcast_scores ||
           m_server.zoneOwners() != m_last_broadcast_zone_owners;
}

void GameHost::respawnLocal(PlayerState spawn, Vec3d const& direction, bool reserve_only) {
    // The host's ego picks its spot in the same picker a joiner uses, so it
    // answers to the same authoritative zone/reservation rule: re-place the
    // requested column and rebuild the state when the map moved it.
    double const x_mm = static_cast<double>(toMillimeters(spawn.live.body.position.x));
    double const y_mm = static_cast<double>(toMillimeters(spawn.live.body.position.y));
    Loadout const loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons};
    std::int32_t const dir_x_milli = dirMilli(direction.x);
    std::int32_t const dir_y_milli = dirMilli(direction.y);
    // Remembered, unless its spot is lost, regardless of whether this request lands right now
    // (see resetAgent's spectator gate) -- a later promotion out of spectator replays it via
    // spawnPromoted.
    m_local_picked_once = true;
    if (spawnSpotLost(m_server.map(), m_server.teamOf(k_ego_agent_id), m_server.zoneOwners(), x_mm,
                      y_mm)) {
        m_local_last_spawn_request.reset();
        std::string const line(k_spawn_spot_lost_line);
        deliverPrivateChat(k_ego_agent_id, std::span<std::string const>(&line, 1));
        if (!reserve_only) ++m_local_respawn_refusals;
        return;
    }
    m_local_last_spawn_request = SpawnRequestData{loadout,
                                                  static_cast<std::int64_t>(x_mm),
                                                  static_cast<std::int64_t>(y_mm),
                                                  dir_x_milli,
                                                  dir_y_milli,
                                                  reserve_only};
    SpawnPoint const point =
        selectSpawn(m_server.map(), m_server.teamOf(k_ego_agent_id), m_server.zoneOwners(), x_mm,
                    y_mm, reservationsExcept(k_ego_agent_id), m_reservation_mm,
                    m_server.state().rules.constraint.plane);
    if (!spectatesOutsideLadder(k_ego_agent_id)) {
        m_local_spawn_marker = SpawnMarkerData{static_cast<std::int64_t>(point.x_mm),
                                               static_cast<std::int64_t>(point.y_mm), dir_x_milli,
                                               dir_y_milli, spawn.spawn.suit_type};
        m_spawn_markers_dirty = true;
    }
    if (reserve_only) return;
    if (point.x_mm != x_mm || point.y_mm != y_mm) {
        bool const hold_until_release = spawn.spawn.hold_until_release;
        spawn = m_spawn_factory(loadout, point.x_mm, point.y_mm);
        spawn.spawn.hold_until_release = hold_until_release;
    }
    if (std::optional<SpawnRefusal> const refusal = m_server.spawnRefusalFor(
            k_ego_agent_id, m_server.teamOf(k_ego_agent_id), spawn.spawn.suit_type)) {
        std::string const line = spawnRefusalLine(*refusal);
        deliverPrivateChat(k_ego_agent_id, std::span<std::string const>(&line, 1));
        ++m_local_respawn_refusals;
        return;
    }
    if (!m_server.resetAgent(k_ego_agent_id, std::move(spawn)) &&
        m_server.teamOf(k_ego_agent_id) != k_spectator_team) {
        std::string const line(k_respawn_round_line);
        deliverPrivateChat(k_ego_agent_id, std::span<std::string const>(&line, 1));
        ++m_local_respawn_refusals;
    }
}

bool GameHost::requestLocalSpectate() {
    if (m_server.isDuelist(k_ego_agent_id)) {
        std::ignore = requestForfeit(k_ego_agent_id);
        return false;
    }
    m_server.assignSpectator(k_ego_agent_id);
    if (spectatesOutsideLadder(k_ego_agent_id)) dropMarker(m_local_spawn_marker);
    return true;
}

bool GameHost::requestForfeit(std::uint64_t agent_id) {
    if (m_server.forfeit(agent_id)) return true;
    std::string const line(k_forfeit_refused_line);
    deliverPrivateChat(agent_id, std::span<std::string const>(&line, 1));
    return false;
}

void GameHost::toggleReady(std::uint64_t agent) {
    // ISSUE 26-12-22-09 The /ready chat command has no rate limit
    if (m_server.match().phase != MatchPhase::k_warmup) {
        std::string const line = "ready is only in warmup";
        deliverPrivateChat(agent, std::span<std::string const>(&line, 1));
        return;
    }
    if (!m_server.setReady(agent, !m_server.isReady(agent))) {
        std::string const line = "only players on a team ready up";
        deliverPrivateChat(agent, std::span<std::string const>(&line, 1));
        return;
    }
    std::string name = m_server.nameOf(agent);
    for (CommandPlayer const& player : commandPlayers()) {
        if (player.agent_id == agent) name = player.name;
    }
    std::string const state = m_server.isReady(agent) ? " is ready (" : " is not ready (";
    deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                         clampLine(name + state + tallyText(m_server.readyTally()) + ")")});
}

void GameHost::forceReady(std::uint64_t agent) {
    if (!m_server.forceReady()) {
        std::string const line = "ready is only in warmup";
        deliverPrivateChat(agent, std::span<std::string const>(&line, 1));
        return;
    }
    std::string name = m_server.nameOf(agent);
    for (CommandPlayer const& player : commandPlayers()) {
        if (player.agent_id == agent) name = player.name;
    }
    deliverChat(
        ChatLine{k_server_chat_agent_id, ChatScope::k_all, clampLine(name + " forced ready")});
}

PollState GameHost::pollStateFor(std::uint64_t agent) const {
    std::vector<std::uint64_t> eligible;
    PollState state = sharedPollState(eligible);
    fillOwnPoll(state, agent, eligible);
    return state;
}

PollState GameHost::sharedPollState(std::vector<std::uint64_t>& eligible) const {
    PollState state;
    eligible.clear();
    if (m_vote) {
        std::int64_t const now_ns =
            static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
        eligible = voteEligible(commandPlayers());
        VoteCount const count = countVote(m_vote->ballots, eligible);
        VotePoll vote;
        vote.question = m_vote->question;
        vote.yes = saturatedByte(count.yes);
        vote.no = saturatedByte(count.no);
        vote.eligible = saturatedByte(count.eligible);
        vote.needed = saturatedByte(count.needed);
        std::int64_t const remaining_ns = std::max<std::int64_t>(
            0, k_vote_idle_close_ns - (now_ns - m_vote->ballots.last_ballot_ns));
        vote.idle_remaining_ms = static_cast<std::uint32_t>(remaining_ns / 1'000'000);
        state.vote = std::move(vote);
    }
    if (m_server.match().phase == MatchPhase::k_warmup) {
        std::vector<ReadyTally> const tally = m_server.readyTally();
        if (!tally.empty()) {
            ReadyPoll ready;
            for (ReadyTally const& row : tally) {
                ready.rows.push_back(
                    ReadyPollRow{row.team_id, saturatedByte(row.humans), saturatedByte(row.ready)});
            }
            state.ready = std::move(ready);
        }
    }
    if (std::optional<PendingMapSwitch> const pending = pendingMapSwitch()) {
        state.map_switch =
            MapSwitchPoll{pending->map_stem, std::string(modeName(pending->mode)),
                          static_cast<std::uint32_t>(pending->remaining_ns / 1'000'000)};
    }
    return state;
}

void GameHost::fillOwnPoll(PollState& state, std::uint64_t agent,
                           std::vector<std::uint64_t> const& eligible) const {
    if (state.vote && m_vote) {
        auto const ballot = m_vote->ballots.ballots.find(agent);
        if (ballot != m_vote->ballots.ballots.end() &&
            std::ranges::find(eligible, agent) != eligible.end()) {
            state.vote->own = ballot->second ? PollBallot::k_yes : PollBallot::k_no;
        }
    }
    if (state.ready) {
        state.ready->own_ready = m_server.isReady(agent);
        state.ready->own_counts = readyCounts(m_server.match(), agent);
    }
}

bool GameHost::applyPollAction(std::uint64_t agent, PollAction action) {
    if (action == PollAction::k_toggle_ready) {
        toggleReady(agent);
        return true;
    }
    bool const yes = action == PollAction::k_vote_yes;
    if (m_vote) {
        auto const ballot = m_vote->ballots.ballots.find(agent);
        if (ballot != m_vote->ballots.ballots.end() && ballot->second == yes) return false;
    }
    handleVoteCommand(CastVoteCommand{agent, yes});
    return true;
}

void GameHost::localPollAction(PollAction action) {
    std::ignore = applyPollAction(k_ego_agent_id, action);
}

void GameHost::castChatBallot(std::uint64_t agent, bool yes) {
    PollAction const action = yes ? PollAction::k_vote_yes : PollAction::k_vote_no;
    Joiner* const joiner = joinerForAgent(agent);
    if (joiner == nullptr) {
        std::ignore = applyPollAction(agent, action);
        return;
    }
    std::int64_t const now_ns = static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
    if (joiner->last_poll_action_ns &&
        now_ns - *joiner->last_poll_action_ns < k_poll_action_min_interval_ns) {
        return;
    }
    if (applyPollAction(agent, action)) joiner->last_poll_action_ns = now_ns;
}

std::pair<bool, std::uint64_t> GameHost::voteCallKey(std::uint64_t agent) {
    Joiner const* const joiner = joinerForAgent(agent);
    if (joiner != nullptr && joiner->identity && joiner->identity->uid != 0) {
        return {true, joiner->identity->uid};
    }
    return {false, agent};
}

bool GameHost::admitAdminAttempt(Joiner& joiner) {
    // ISSUE 26-12-22-08 The /admin attempt limit starts over with a new uid or a new connection
    std::deque<std::int64_t>& attempts = joiner.identity && joiner.identity->uid != 0
                                             ? m_admin_attempts_by_uid[joiner.identity->uid]
                                             : joiner.admin_attempts_ns;
    std::int64_t const now_ns = static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
    while (!attempts.empty() && now_ns - attempts.front() >= k_admin_login_window_ns) {
        attempts.pop_front();
    }
    if (attempts.size() < k_admin_login_attempts) {
        attempts.push_back(now_ns);
        return true;
    }
    std::int64_t const wait_ns = attempts.front() + k_admin_login_window_ns - now_ns;
    std::int64_t const wait_s = std::max<std::int64_t>(1, (wait_ns + 999'999'999) / 1'000'000'000);
    std::string const line = "too many admin attempts, wait " + std::to_string(wait_s) + " s";
    sendServerLines(joiner, std::span<std::string const>(&line, 1));
    return false;
}

void GameHost::handleIdlessChat(Joiner& joiner, std::string_view text) {
    std::string const sanitized = sanitizeChatText(text);
    if (!isChatCommand(sanitized)) return;
    ChatCommand const command = parseChatCommand(sanitized);
    if (command.name != "admin") return;
    if (!command.args.empty() && !admitAdminAttempt(joiner)) return;
    AdminAnswer login = adminLogin(command.args, joiner.is_admin, m_admin_password);
    if (login.granted) {
        joiner.is_admin = true;
        login.line = "you are admin";
    }
    sendServerLines(joiner, std::span<std::string const>(&login.line, 1));
}

/// \brief Sends every agent's `{agent_id, spawn.loadout}` of the server state, in state order,
///   as k_agent_loadouts messages of at most 255 rows each on `joiner`'s reliable stream; an
///   empty world sends nothing. Sets `joiner.loadouts_owed` to whether any message was refused:
///   a full set queued whole satisfies anything owed.
void GameHost::queueAllLoadouts(Joiner& joiner) {
    std::vector<AgentLoadoutEntryData> rows;
    for (PlayerState const& agent : m_server.state().agents) {
        rows.push_back(AgentLoadoutEntryData{agent.spawn.agent_id, agent.spawn.loadout});
    }
    bool refused = false;
    for (std::size_t first = 0; first < rows.size(); first += 255) {
        std::size_t const last = std::min(first + 255, rows.size());
        refused |= !joiner.reliable.send(encodeAgentLoadouts(
            std::vector<AgentLoadoutEntryData>(rows.begin() + static_cast<std::ptrdiff_t>(first),
                                               rows.begin() + static_cast<std::ptrdiff_t>(last))));
    }
    joiner.loadouts_owed = refused;
}

/// \brief Sends `data` as k_team_assigned on `joiner`'s reliable stream, keeping team messages in
///   order behind an owed one.
/// \detail While a team message is owed, nothing is sent and `data.forced` is folded into the
///   owed one's forced flag (the restate reads the team itself from joinerTeam). Otherwise `data`
///   is sent; a refusal makes the team owed with `data.forced`.
void GameHost::sendTeamAssigned(Joiner& joiner, TeamAssignedData data) {
    if (joiner.team_owed) {
        joiner.team_owed_forced = joiner.team_owed_forced || data.forced;
        return;
    }
    if (!joiner.reliable.send(encodeTeamAssigned(data))) {
        joiner.team_owed = true;
        joiner.team_owed_forced = data.forced;
    }
}

/// \brief `joiner`'s team as the host has it: its agent's team when it has an id, else its
///   pending pick, else k_spectator_team when its last team request was to spectate or was
///   refused a player place, else 0.
std::uint8_t GameHost::joinerTeam(Joiner const& joiner) const {
    if (joiner.agent_id) return m_server.teamOf(*joiner.agent_id);
    return joiner.pending_team.value_or(joiner.spectate_requested ? k_spectator_team : 0);
}

/// \brief Restates what `joiner`'s full reliable outbox refused, once there is room for it.
/// \detail Does nothing unless something is owed (loadouts, team, summaries, or a refusal since
///   the last hiccup line) and the outbox has k_reliable_restate_room free slots plus the seqs
///   (ReliableStream::chunkCount) of every owed summary. Then queues all
///   loadouts, one k_team_assigned with joinerTeam and the owed forced flag, the owed summaries
///   front to back (stopping at a refusal), then k_network_hiccup_line as a private server line,
///   counts the restate and prints one line. A part refused again stays owed for a later tick.
void GameHost::restateLostState(Joiner& joiner) {
    bool const owed = joiner.loadouts_owed || joiner.team_owed || !joiner.owed_summaries.empty() ||
                      joiner.reliable.refusedSends() > joiner.refusals_at_restate;
    if (!owed) return;
    std::size_t needed_room = k_reliable_restate_room;
    for (std::vector<std::byte> const& summary : joiner.owed_summaries) {
        needed_room += joiner.reliable.chunkCount(summary.size());
    }
    if (joiner.reliable.outboxRoom() < needed_room) return;
    if (joiner.loadouts_owed) queueAllLoadouts(joiner);
    if (joiner.team_owed && joiner.reliable.send(encodeTeamAssigned(
                                TeamAssignedData{joinerTeam(joiner), joiner.team_owed_forced}))) {
        joiner.team_owed = false;
        joiner.team_owed_forced = false;
    }
    std::size_t sent_summaries = 0;
    while (sent_summaries < joiner.owed_summaries.size() &&
           joiner.reliable.send(joiner.owed_summaries[sent_summaries])) {
        ++sent_summaries;
    }
    joiner.owed_summaries.erase(
        joiner.owed_summaries.begin(),
        joiner.owed_summaries.begin() + static_cast<std::ptrdiff_t>(sent_summaries));
    if (joiner.reliable.send(encodeChatLine(ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                                                     std::string(k_network_hiccup_line)}))) {
        joiner.refusals_at_restate = joiner.reliable.refusedSends();
    }
    ++m_reliable_restates;
    std::printf("[host] peer %llu: reliable outbox overflowed, owed messages queued again\n",
                static_cast<unsigned long long>(joiner.peer));
}

void GameHost::noteEventsLost(Joiner& joiner) {
    joiner.rounds_owed = true;
    joiner.events_lost_at = m_ticks_since_start;
}

void GameHost::sendOwedRounds(Joiner& joiner) {
    if (!joiner.rounds_owed || joiner.delayed) return;
    if (joiner.events_lost_at &&
        m_ticks_since_start - *joiner.events_lost_at < std::uint64_t{k_action_late_window_ticks}) {
        return;
    }
    if (joiner.reliable.outboxRoom() < k_round_listing_min_room) return;
    WorldState const& world = m_server.state();
    RoundListing listing{.map_generation = m_map_generation, .tick = world.tick, .rounds = {}};
    std::uint64_t const viewer = joiner.agent_id.value_or(k_unspawned_agent_id);
    std::ranges::copy_if(
        world.projectiles, std::back_inserter(listing.rounds),
        [&](ProjectileState const& round) { return isReconstructedRound(round, viewer); });
    std::vector<std::byte> const datagram = encodeRoundListing(listing);
    // Judged here, not by the stream: a refusal there owes the hiccup line and a restate.
    bool const sendable = datagram.size() <= k_max_message_bytes;
    if (!sendable && !m_long_round_listing_logged) {
        m_long_round_listing_logged = true;
        std::printf("[net] a round listing of %zu bytes is too long to send; skipped\n",
                    datagram.size());
    }
    if (sendable && !joiner.reliable.send(datagram)) return;
    joiner.rounds_owed = false;
    joiner.events_lost_at.reset();
}

void GameHost::onHello(PeerId peer, std::uint32_t nonce) {
    Joiner* joiner = joinerFor(peer);
    bool const admits = joiner == nullptr;
    if (admits) {
        // Admission: the connections, the host's own ego on a listen-server included, are held
        // to the player places plus the spectator places. A full session refuses in a way the
        // client can act on instead of leaving it Helloing into silence. max_players 0 = no limit.
        if (serverFull(serverInfo())) {
            m_link->sendTo(peer, encodeJoinRefused(JoinRefusalReason::k_server_full));
            m_link->disconnect(peer);
            return;
        }
        Joiner fresh;
        fresh.peer = peer;
        fresh.reliable = ReliableStream{hostJoinerStreamConfig(), nonce};
        m_joiners.push_back(std::move(fresh));
        joiner = &m_joiners.back();
    } else if (joiner->last_hello_tick &&
               m_ticks_since_start - *joiner->last_hello_tick < k_hello_repeat_min_ticks) {
        return;
    }
    joiner->last_hello_tick = m_ticks_since_start;
    // A Hello marks this client as having NO delta baselines (fresh join, reconnect or a lost
    // Welcome), so its acks restart from scratch and its next snapshots name no base. Everything
    // reset here is that client's alone.
    joiner->last_acked_ns.reset();
    joiner->uplink_slack.reset();
    joiner->acked_at_produced.clear();
    joiner->sent.clear();
    // A known peer's nonce equal to its stream's epoch repeats the Hello of the connection the
    // stream already serves: the stream and everything queued or owed on it stay.
    bool const restarts_stream = admits || joiner->reliable.epoch() != nonce;
    if (restarts_stream) {
        joiner->reliable.reset(nonce);
        if (joiner->agent_id) m_beam_shots.forget(*joiner->agent_id);
        joiner->team_owed = false;
        joiner->team_owed_forced = false;
        joiner->owed_summaries.clear();
        joiner->refusals_at_restate = joiner->reliable.refusedSends();
        joiner->last_poll = PollState{};
        joiner->is_admin = false;
        joiner->team_backlog_owed = false;
    }
    // A restarted stream takes the delay rule as it is now. A kept one may only turn delayed here:
    // its switch to live, with all that a live joiner needs, is turnLive's.
    joiner->delayed = joinerDelayed(*joiner) || (!restarts_stream && joiner->delayed);
    joiner->next_batch.reset();
    if (joiner->delayed || restarts_stream) {
        joiner->rounds_owed = !joiner->delayed;
        joiner->events_lost_at.reset();
    }
    if (joiner->delayed) {
        joiner->loadouts_owed = false;
        joiner->owed_summaries.clear();
    } else if (restarts_stream) {
        queueAllLoadouts(*joiner);
    }
    // Register the connection; do NOT spawn a body -- the client chooses a
    // spawn via the bird's-eye picker and follows up with a SpawnRequest.
    // Session info BEFORE the welcome: its rules then apply to the GameClient the joiner builds
    // from the welcome, which names its world's map itself.
    m_link->sendTo(peer, encodeSessionInfo(sessionInfo()));
    // Report its id (or the unspawned sentinel) + world.
    sendWelcome(*joiner);
    if (joiner->delayed) {
        sendRedactedState(*joiner, redactedState());
    } else {
        m_link->sendTo(peer, encodeMatchState(matchState()));
        m_link->sendTo(peer, encodeSimRules(simRules()));
    }
    // The roster and spawn markers as they stand, each as the batches of a new set, and the
    // spectators between them: the broadcasts only go out on a change.
    for (std::vector<std::byte>& batch : encodeRosterBatches(roster(), ++m_roster_set)) {
        m_link->sendTo(peer, std::move(batch));
    }
    if (!joiner->delayed) {
        m_link->sendTo(peer, encodeSpectators(spectators()));
        sendSpawnMarkers(*joiner, ++m_spawn_markers_set);
    }
    // Recent chat on a restarted stream, so a joiner is not talking into a void. Team lines only
    // when it already has an id whose team the server knows -- a joiner with no id gets all-chat
    // alone.
    if (restarts_stream && !joiner->delayed) {
        for (ChatLine const& line : m_server.recentChat()) {
            if (line.scope != ChatScope::k_all &&
                !(joiner->agent_id && m_server.chatVisibleTo(line, *joiner->agent_id))) {
                continue;
            }
            joiner->reliable.send(encodeChatLine(line));
        }
    }
    sendDelayState(*joiner);
}

std::uint8_t GameHost::spawnTeam(Joiner const& joiner) const {
    return joiner.agent_id ? m_server.teamOf(*joiner.agent_id) : joiner.pending_team.value_or(0);
}

std::optional<GameHost::PlacedRequest> GameHost::placeSpawnRequest(
    Joiner& joiner, SpawnRequestData const& request) {
    // Remembered regardless of whether THIS request lands right now (resetAgent no-ops while
    // spectating) -- a later ladder promotion replays it via spawnPromoted.
    joiner.last_spawn_request = request;
    // In a mode with teams nobody gets a body (or an id) before a team pick.
    if (!joiner.agent_id && !joiner.pending_team && m_server.modeRules().team_count > 0) {
        return std::nullopt;
    }
    // The requested spot is client-supplied intent: selectSpawn clamps it to the map (so a
    // hostile or buggy client can't spawn at absurd coordinates), holds it to the zones this
    // joiner's team may use, and relocates it only if it crowds a same-team reservation. A joiner
    // with no id yet spawns on the team it picked in the funnel (team 0, the only team, in a
    // teamless mode where it picked none).
    std::uint8_t const team = spawnTeam(joiner);
    SpawnPoint const point =
        selectSpawn(m_server.map(), team, m_server.zoneOwners(), static_cast<double>(request.x_mm),
                    static_cast<double>(request.y_mm), reservationsExcept(joiner.agent_id),
                    m_reservation_mm, m_server.state().rules.constraint.plane);
    // This message IS the reservation announcement: record it regardless of reserve_only, and
    // broadcast the updated set. A spectator that waits on no ladder announces none.
    // ISSUE 27-01-01-01 a spectating joiner's spawn refused for its suit still reserves a spot
    bool const spectating = joiner.agent_id ? spectatesOutsideLadder(*joiner.agent_id)
                                            : joiner.spectate_requested && request.reserve_only;
    if (!spectating) {
        joiner.spawn_marker = SpawnMarkerData{
            static_cast<std::int64_t>(point.x_mm), static_cast<std::int64_t>(point.y_mm),
            request.dir_x_milli, request.dir_y_milli, request.loadout.suit};
        m_spawn_markers_dirty = true;
    }
    return PlacedRequest{point, team};
}

std::optional<PeerId> GameHost::applySpawnRequest(Joiner& joiner, SpawnRequestData request) {
    if (spawnSpotLost(m_server.map(), spawnTeam(joiner), m_server.zoneOwners(),
                      static_cast<double>(request.x_mm), static_cast<double>(request.y_mm))) {
        joiner.last_spawn_request.reset();
        std::string const line(k_spawn_spot_lost_line);
        sendServerLines(joiner, std::span<std::string const>(&line, 1));
        if (!request.reserve_only) {
            joiner.reliable.send(encodeRespawnRefused(RespawnRefusalReason::k_no_spot));
            sendWelcome(joiner);
        }
        return std::nullopt;
    }
    if (!request.reserve_only && joiner.agent_id) {
        auto const body =
            std::ranges::find(m_server.state().agents, *joiner.agent_id,
                              [](PlayerState const& agent) { return agent.spawn.agent_id; });
        if (body != m_server.state().agents.end() && body->live.vitals.armor > 0) {
            if (joiner.last_spawn_request && sameSpawnPick(*joiner.last_spawn_request, request)) {
                sendWelcome(joiner);
                return std::nullopt;
            }
            if (body->live.vitals.spawn_hold_remaining_ns == 0 * ns) {
                request.reserve_only = true;
                std::ignore = placeSpawnRequest(joiner, request);
                return std::nullopt;
            }
        }
    }
    bool const asks_for_place =
        !joiner.agent_id && !joiner.pending_team && m_server.modeRules().team_count == 0;
    if (asks_for_place && playerPlaceRefused(joiner)) {
        if (!request.reserve_only) {
            refusePlayerPlace(joiner);
            sendWelcome(joiner);
        }
        return std::nullopt;
    }
    std::optional<PeerId> stale_uid_twin;
    std::optional<PlacedRequest> const placed = placeSpawnRequest(joiner, request);
    if (!placed) {
        if (!request.reserve_only) {
            std::string const line(k_pick_team_first_line);
            sendServerLines(joiner, std::span<std::string const>(&line, 1));
            sendWelcome(joiner);
        }
        return std::nullopt;
    }
    std::uint8_t const team = placed->team;
    SpawnPoint const point = placed->point;
    std::optional<SpawnRefusal> const refusal =
        request.reserve_only
            ? std::nullopt
            : m_server.spawnRefusalFor(joiner.agent_id, team, request.loadout.suit);
    if (refusal) {
        std::string const line = spawnRefusalLine(*refusal, !joiner.delayed);
        sendServerLines(joiner, std::span<std::string const>(&line, 1));
        joiner.reliable.send(encodeRespawnRefused(respawnRefusalReasonFor(*refusal)));
        sendWelcome(joiner);
    } else if (!request.reserve_only) {
        PlayerState spawn = m_spawn_factory(request.loadout, point.x_mm, point.y_mm);
        if (!joiner.agent_id) {
            // The identity (and its uid, if any) usually arrives before the
            // first spawn request -- see session/client_session.cpp's join order --
            // but a uid learned later still attaches via k_player_info.
            std::uint64_t const uid = joiner.identity ? joiner.identity->uid : 0;
            stale_uid_twin = staleUidTwin(joiner.peer, uid);
            joiner.agent_id = m_server.addAgent(std::move(spawn), uid);  // first spawn: new id
            m_server.setAuthored(*joiner.agent_id);
            m_server.setAgentName(*joiner.agent_id,
                                  joiner.identity ? joiner.identity->name : std::string());
            m_roster_dirty = true;  // this joiner's identity now has an id
            // The funnel's team pick, held until there was an id to hang it
            // on. Applied BEFORE joinQueue, so a ladder mode's own
            // spectators-until-promoted rule still has the last word.
            if (joiner.pending_team) {
                (void)m_server.assignTeam(*joiner.agent_id, *joiner.pending_team);
                std::ignore = m_server.setAgentRole(*joiner.agent_id, joiner.pending_role);
            }
            // A joiner is a human entrant: on a ladder mode it lands in
            // spectators until a warmup promotes it.
            m_server.joinQueue(*joiner.agent_id);
            (void)m_server.withdrawWaitingBody(*joiner.agent_id);
            if (joiner.delayed) {
                joiner.team_backlog_owed = true;
            } else {
                sendTeamBacklog(joiner);
            }
        } else {
            spawn.spawn.hold_until_release = request.hold_until_release;
            if (!m_server.resetAgent(*joiner.agent_id, std::move(spawn)) &&
                m_server.teamOf(*joiner.agent_id) != k_spectator_team) {
                std::string const line(k_respawn_round_line);
                sendServerLines(joiner, std::span<std::string const>(&line, 1));
                joiner.reliable.send(encodeRespawnRefused(RespawnRefusalReason::k_round));
            }
        }
        sendWelcome(joiner);
    }
    return stale_uid_twin;
}

void GameHost::applyTeamRequest(Joiner& joiner, TeamRequestData const& request) {
    bool const asks_for_place = request.kind == TeamRequestKind::k_auto_team ||
                                (request.kind == TeamRequestKind::k_join_team &&
                                 teamPlayable(request.team_id, m_server.modeRules().team_count));
    if (asks_for_place && playerPlaceRefused(joiner)) {
        refusePlayerPlace(joiner);
        return;
    }
    joiner.spectate_requested = request.kind == TeamRequestKind::k_spectate;
    if (request.kind == TeamRequestKind::k_auto_team) {
        if (!joiner.agent_id) {
            // Reserve against every OTHER id-less joiner's already-
            // chosen pending team, so two joiners auto-requesting back
            // to back land on different teams even though neither has
            // a body (and so no population) yet.
            std::vector<std::uint8_t> reserved;
            for (Joiner const& other : m_joiners) {
                if (&other == &joiner || other.agent_id || !other.pending_team) continue;
                reserved.push_back(*other.pending_team);
            }
            std::uint8_t const team = m_server.chooseAutoTeam(reserved);
            joiner.pending_team = team;
            joiner.pending_role = request.role;
            sendTeamAssigned(joiner, TeamAssignedData{team});
        } else {
            std::uint8_t const team = m_server.assignAutoTeam(*joiner.agent_id);
            std::ignore = m_server.setAgentRole(*joiner.agent_id, request.role);
            sendTeamAssigned(joiner, TeamAssignedData{team});
        }
        return;
    }
    if (!joiner.agent_id) {
        if (request.kind == TeamRequestKind::k_join_team &&
            !teamPlayable(request.team_id, m_server.modeRules().team_count)) {
            return;
        }
        joiner.pending_team = request.kind == TeamRequestKind::k_spectate
                                  ? std::optional<std::uint8_t>{}
                                  : std::optional<std::uint8_t>{request.team_id};
        joiner.pending_role =
            request.kind == TeamRequestKind::k_spectate ? PlayerRole::k_flex : request.role;
        if (request.kind == TeamRequestKind::k_spectate) dropMarker(joiner.spawn_marker);
    } else if (request.kind == TeamRequestKind::k_spectate &&
               m_server.isDuelist(*joiner.agent_id)) {
        std::ignore = requestForfeit(*joiner.agent_id);
    } else if (request.kind == TeamRequestKind::k_spectate) {
        m_server.assignSpectator(*joiner.agent_id);
        if (spectatesOutsideLadder(*joiner.agent_id)) dropMarker(joiner.spawn_marker);
    } else {
        bool const on_team = m_server.assignTeam(*joiner.agent_id, request.team_id) ||
                             m_server.teamOf(*joiner.agent_id) == request.team_id;
        if (on_team) std::ignore = m_server.setAgentRole(*joiner.agent_id, request.role);
    }
    if (joiner.delayed) sendTeamAssigned(joiner, TeamAssignedData{joinerTeam(joiner), false});
}

void GameHost::flushDeferredRequests() {
    std::int64_t const now_ns = static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
    std::vector<PeerId> stale_uid_twins;
    for (Joiner& joiner : m_joiners) {
        if (joiner.deferred_team && joiner.team_bucket.take(now_ns)) {
            TeamRequestData const team_request = *joiner.deferred_team;
            joiner.deferred_team.reset();
            applyTeamRequest(joiner, team_request);
        }
        if (!joiner.deferred_spawn || joiner.deferred_team) continue;
        bool const reserve_only = joiner.deferred_spawn->reserve_only;
        std::optional<std::int64_t>& admitted_ns =
            reserve_only ? joiner.last_reserve_ns : joiner.last_spawn_ns;
        std::int64_t const interval_ns =
            reserve_only ? k_reserve_request_min_interval_ns : k_spawn_request_min_interval_ns;
        if (admitted_ns && now_ns - *admitted_ns < interval_ns) continue;
        admitted_ns = now_ns;
        SpawnRequestData const request = *joiner.deferred_spawn;
        joiner.deferred_spawn.reset();
        try {
            if (std::optional<PeerId> const twin = applySpawnRequest(joiner, request)) {
                stale_uid_twins.push_back(*twin);
            }
        } catch (std::exception const& e) {
            countSendFailure(joiner, e);
        }
    }
    for (PeerId const twin : stale_uid_twins) releaseJoinerByPeer(twin);
}

VersionRefusals GameHost::takeVersionRefusals() { return std::exchange(m_version_refusals, {}); }

void GameHost::handleDatagram(PeerId peer, std::vector<std::byte> const& datagram) {
    MessageType const type = messageType(datagram);
    if (type == MessageType::k_hello) {
        std::optional<GameVersion> const hello_version = decodeHelloVersion(datagram);
        if (hello_version != k_game_version) {
            ++m_version_refusals.count;
            m_version_refusals.last_version = hello_version;
            m_link->sendTo(peer, encodeJoinRefused(JoinRefusalReason::k_version_mismatch));
            if (joinerFor(peer) != nullptr) {
                releaseJoinerByPeer(peer);
            } else {
                m_link->disconnect(peer);
            }
            return;
        }
        std::optional<std::uint32_t> const nonce = decodeHelloNonce(datagram);
        if (!nonce) {
            // A stranger keeps no transport peer for a Hello nobody answers.
            if (joinerFor(peer) == nullptr) m_link->disconnect(peer);
            return;
        }
        onHello(peer, *nonce);  // may admit a new joiner: no Joiner& may be held across it
        return;
    }
    Joiner* const joiner = joinerFor(peer);
    // An unadmitted peer only ever gets a hearing for its Hello; anything else
    // is a stray datagram or traffic from a slot already released.
    if (joiner == nullptr) return;
    // A stale twin found below (k_spawn_request's first spawn, or k_player_info) is released
    // only after the switch: erasing it from m_joiners could shift or invalidate `joiner` itself
    // while the cases below are still reading/writing it.
    std::optional<PeerId> stale_uid_twin;
    std::optional<PeerId> banned_peer;
    bool leaves = false;
    switch (type) {
        // ISSUE 26-08-04-11 Join funnel: spawner id and spawn refusal
        case MessageType::k_spawn_request: {
            SpawnRequestData request = decodeSpawnRequest(datagram);
            // A client-supplied loadout is untrusted: repair it (rather than discard it) whenever
            // it fails validateLoadout (wrong slot for the suit, an empty melee slot, an arm
            // throwable in a slot, ...), so `spawn` below is always built from a legal one.
            // sanitizeLoadout keeps every slot that already fits and only clears the ones that
            // don't, so a benign mismatch (e.g. a stale large-slot weapon on a suit that no longer
            // has that slot) loses just that slot instead of the whole loadout.
            if (!validateLoadout(request.loadout)) {
                request.loadout = sanitizeLoadout(request.loadout);
            }
            if (joiner->deferred_team) {
                joiner->deferred_spawn = request;
                break;
            }
            std::int64_t const now_ns =
                static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
            std::optional<std::int64_t>& admitted_ns =
                request.reserve_only ? joiner->last_reserve_ns : joiner->last_spawn_ns;
            std::int64_t const interval_ns = request.reserve_only
                                                 ? k_reserve_request_min_interval_ns
                                                 : k_spawn_request_min_interval_ns;
            if (admitted_ns && now_ns - *admitted_ns < interval_ns) {
                joiner->deferred_spawn = request;
                break;
            }
            admitted_ns = now_ns;
            joiner->deferred_spawn.reset();
            stale_uid_twin = applySpawnRequest(*joiner, request);
            break;
        }
        case MessageType::k_inputs: {
            InputsMessage const message = decodeInputsMessage(datagram);
            bool const current_map = message.map_generation == m_map_generation;
            // The acks first: an action of this datagram is judged against the snapshot it names.
            joiner->reliable.onAck(message.acks.reliable);
            std::int64_t const coming_tick = static_cast<std::int64_t>(m_ticks_since_start) + 1;
            if (current_map && message.acks.snapshot_tick_ns) {
                bool const feeds_rtt =
                    joiner->last_inputs_tick &&
                    coming_tick - *joiner->last_inputs_tick <= k_max_inputs_gap_for_rtt_ticks;
                noteSnapshotAck(*joiner, *message.acks.snapshot_tick_ns, feeds_rtt);
            }
            joiner->last_inputs_tick = coming_tick;
            if (joiner->agent_id) {
                // Tick-tagged redundant controls batch: the server applies each at
                // exactly its tagged tick; duplicate tags from the redundancy
                // collapse inside queueControls. The carried actions and the slack sample count
                // only from a sender of the host's map generation.
                if (current_map && !message.controls.empty()) {
                    auto const newest = std::ranges::max_element(
                        message.controls, {},
                        [](PlayerControls const& controls) { return controls.tick; });
                    noteInputSlack(*joiner, newest->tick);
                }
                for (PlayerControls const& controls : message.controls) {
                    m_server.queueControls(*joiner->agent_id, controls);
                }
                if (current_map) {
                    for (std::span<AgentAction const> const run : tickRuns(message.actions)) {
                        takeActionRun(*joiner, run);
                    }
                }
            }
            break;
        }
        case MessageType::k_ping:
            // Latency probe: echo the opaque stamp straight back, to the peer
            // that asked. The client measures RTT on the echo and adapts its
            // prediction lead from it. A ping past the joiner's own limit gets no answer.
            if (!joiner->ping_bucket.take(static_cast<std::int64_t>(m_ticks_since_start) *
                                          k_physics_tick_ns)) {
                break;
            }
            m_link->sendTo(peer, encodePong(decodePing(datagram)));
            break;
        // ISSUE 26-12-22-36 A joiner can make the host send to everybody by changing its name every
        // tick
        case MessageType::k_player_info:
            // This joiner's display identity; broadcast to every screen via the
            // roster (its id attaches once it spawns). If it's already spawned
            // (a late or re-announced k_player_info), attach the uid now too --
            // the common case (uid known before the first spawn) is handled by
            // addAgent itself above.
            joiner->identity = decodePlayerInfo(datagram);
            joiner->identity->name =
                cleanPlayerName(joiner->identity->name, k_max_player_name_bytes);
            if (isBanned(joiner->identity->uid)) {
                sendKickRefusal(peer);
                banned_peer = peer;
                break;
            }
            stale_uid_twin = staleUidTwin(peer, joiner->identity->uid);
            if (joiner->agent_id) {
                m_server.setAgentUid(*joiner->agent_id, joiner->identity->uid);
                m_server.setAgentName(*joiner->agent_id, joiner->identity->name);
            }
            m_roster_dirty = true;
            break;
        case MessageType::k_team_request: {
            // A joiner's team pick (reliable). The accepted assignment reaches
            // it on the next snapshot, a rejected one leaves it where it was.
            // Before its first spawn it has no id yet -- the funnel picks the
            // team first -- so the pick is held until addAgent mints one.
            TeamRequestData const request = decodeTeamRequest(datagram);
            if (joiner->deferred_team ||
                !joiner->team_bucket.take(static_cast<std::int64_t>(m_ticks_since_start) *
                                          k_physics_tick_ns)) {
                joiner->deferred_team = request;
            } else {
                applyTeamRequest(*joiner, request);
            }
            break;
        }
        case MessageType::k_suicide_request:
            // "Die and re-pick" (reliable). The kill lands on the next tick
            // through the ordinary death path; a joiner with no body yet has
            // nothing to kill and is simply ignored.
            if (joiner->agent_id) (void)m_server.killAgent(*joiner->agent_id);
            break;
        case MessageType::k_spawn_release:
            // SPAWN NOW (reliable): only ever the sender's own agent; a joiner with no agent,
            // or a body not held until release, changes nothing.
            if (joiner->agent_id) (void)m_server.releaseSpawnHold(*joiner->agent_id);
            break;
        case MessageType::k_chat: {
            // A joiner's line (reliable). The SERVER decides the scope's
            // recipients and owns the sanitized text -- the client's own bytes
            // are never forwarded verbatim. A line `isChatCommand` accepts is a server command,
            // answered privately to this joiner alone (see routeChatOrCommand).
            // The sender's cooldown (chatCooldownOf) judges every rated line first; a command
            // line skips it. Without an agent id only `/admin` is read (handleIdlessChat).
            ChatMessage const message = decodeChat(datagram);
            if (!joiner->agent_id) {
                handleIdlessChat(*joiner, message.text);
                break;
            }
            if (message.text.empty()) break;
            std::int64_t const now_ns =
                static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
            if (chatLineRated(message.text) &&
                !tryChatLine(chatCooldownOf(*joiner), now_ns, k_chat_server_tolerance_ns)) {
                std::string const wait_line =
                    chatBlockedLine(chatCooldownRemainingNs(chatCooldownOf(*joiner), now_ns));
                deliverPrivateChat(*joiner->agent_id, std::span<std::string const>(&wait_line, 1));
                break;
            }
            routeChatOrCommand(*joiner->agent_id, message.scope, message.text);
            break;
        }
        case MessageType::k_voice_call:
            if (joiner->agent_id) routeVoiceCall(*joiner->agent_id, decodeVoiceCall(datagram));
            break;
        case MessageType::k_hello:
        case MessageType::k_welcome:
        case MessageType::k_snapshot:
        case MessageType::k_pong:
        case MessageType::k_roster:
        case MessageType::k_server_info_request:
        case MessageType::k_server_info:
        case MessageType::k_stats:
        case MessageType::k_stats_batch:
        case MessageType::k_roster_batch:
        case MessageType::k_spawn_markers_batch:
        case MessageType::k_session_info:
        case MessageType::k_hit_confirm:
        case MessageType::k_damage_taken:
        case MessageType::k_spawn_markers:
        case MessageType::k_game_events:
        case MessageType::k_match_state:
        case MessageType::k_sim_rules:
        case MessageType::k_chat_line:
        case MessageType::k_match_event:
        case MessageType::k_join_refused:
        case MessageType::k_team_assigned:
        case MessageType::k_overview_request:
        case MessageType::k_overview:
        case MessageType::k_overview_terrain_request:
        case MessageType::k_overview_terrain:
        case MessageType::k_agent_loadouts:
        case MessageType::k_actions:
        case MessageType::k_action_verdicts:
        case MessageType::k_voice_line:
        case MessageType::k_match_summary:
        case MessageType::k_snapshot_part:
        case MessageType::k_poll_state:
        case MessageType::k_respawn_refused:
        case MessageType::k_delay_batch:
        case MessageType::k_delay_state:
        case MessageType::k_spectators:
        case MessageType::k_round_listing:
            // Server-authored, out-of-band or recording-only: a host never receives them here.
            break;
        case MessageType::k_poll_action: {
            if (!joiner->agent_id) break;
            if (spectatorDelayed(*joiner->agent_id)) break;
            PollAction const action = decodePollAction(datagram);
            std::int64_t const now_ns =
                static_cast<std::int64_t>(m_ticks_since_start) * k_physics_tick_ns;
            if (joiner->last_poll_action_ns &&
                now_ns - *joiner->last_poll_action_ns < k_poll_action_min_interval_ns) {
                break;
            }
            if (applyPollAction(*joiner->agent_id, action)) joiner->last_poll_action_ns = now_ns;
            break;
        }
        case MessageType::k_beam_hit:
            if (joiner->agent_id) {
                m_beam_shots.clientHit(*joiner->agent_id, decodeBeamHit(datagram),
                                       static_cast<std::int64_t>(m_ticks_since_start));
            }
            break;
        case MessageType::k_reliable:
            break;  // consumed by the sub-stream in the unwrap pass above
        case MessageType::k_leave:
            leaves = decodeLeave(datagram) == joiner->reliable.epoch();
            break;
        case MessageType::k_num_messages:
            break;  // the enum's bound, never a datagram
    }
    // `joiner` is done being read/written for this datagram -- safe to erase now (see the
    // declaration above).
    if (stale_uid_twin) releaseJoinerByPeer(*stale_uid_twin);
    if (banned_peer) releaseJoinerByPeer(*banned_peer);
    if (leaves) {
        std::printf("[host] peer %llu left\n", static_cast<unsigned long long>(peer));
        releaseJoinerByPeer(peer);
    }
}

void GameHost::noteSnapshotAck(Joiner& joiner, std::int64_t tick_ns, bool feeds_rtt) {
    auto const entry = std::ranges::find(joiner.sent, tick_ns, &SentSnapshot::tick_ns);
    if (entry == joiner.sent.end()) return;
    if (!entry->rtt_sampled) {
        if (feeds_rtt) {
            joiner.reliable.addRttSample(static_cast<std::int64_t>(m_ticks_since_start) + 1 -
                                         entry->sent_host_tick);
        }
        entry->rtt_sampled = true;
    }
    if (!joiner.last_acked_ns || tick_ns > *joiner.last_acked_ns) joiner.last_acked_ns = tick_ns;
}

void GameHost::poll() {
    for (Datagram& raw : m_link->receive()) {
        // Unwrap first, on the SENDING peer's own sub-stream: reliable
        // bundles are consumed there, which hands back the inner
        // datagrams it has completed in order. Everything then takes the one
        // dispatch below, reliable or not.
        std::vector<std::vector<std::byte>> datagrams;
        if (Joiner* const joiner = joinerFor(raw.from); joiner != nullptr) {
            // Any datagram but a raw Hello proves this peer alive: a peer that only Hellos is
            // released by the liveness timeout like a silent one.
            if (raw.bytes.empty() ||
                raw.bytes.front() != std::byte{static_cast<std::uint8_t>(MessageType::k_hello)}) {
                joiner->ticks_without_traffic = 0;
            }
            try {
                joiner->reliable.unwrap(std::move(raw.bytes), &datagrams);
            } catch (std::exception const&) {
                // Malformed bundle from anyone who can reach this port: drop it.
            }
        } else {
            // No slot yet: no sub-stream to unwrap on either, and only a Hello
            // will be answered.
            datagrams.push_back(std::move(raw.bytes));
        }
        for (std::vector<std::byte> const& datagram : datagrams) {
            try {
                handleDatagram(raw.from, datagram);
            } catch (std::exception const&) {
                // Anyone can send UDP to this port: a malformed/stray datagram
                // (unknown type byte, truncated payload) must be dropped, never
                // allowed to unwind the host's thread.
            }
        }
    }
    // Owed acks leave now rather than after the tick's simulation; the coming tick's drain then
    // owes none for what arrived here.
    std::int64_t const coming_tick = static_cast<std::int64_t>(m_ticks_since_start) + 1;
    for (Joiner& joiner : m_joiners) {
        try {
            if (std::optional<std::vector<std::byte>> ack = joiner.reliable.drainAck(coming_tick)) {
                m_link->sendTo(joiner.peer, std::move(*ack));
            }
        } catch (std::exception const& e) {
            countSendFailure(joiner, e);
        }
    }
}

std::vector<JoinerRtt> GameHost::joinerRtts() const {
    std::vector<JoinerRtt> rtts;
    for (Joiner const& joiner : m_joiners) {
        if (std::optional<RttEstimate> const estimate = joiner.reliable.rttEstimate()) {
            rtts.push_back(
                JoinerRtt{.peer = joiner.peer, .agent_id = joiner.agent_id, .estimate = *estimate});
        }
    }
    return rtts;
}

BeamTally const& GameHost::beamTally() const { return m_beam_shots.tally(); }

void GameHost::countBeamShots() {
    auto const now = static_cast<std::int64_t>(m_ticks_since_start);
    for (FireEvent const& fire : m_server.events().fires) {
        if (!isBeamProjectile(weapon::projectile(fire.weapon))) continue;
        Joiner const* const joiner = joinerForAgent(fire.owner);
        if (joiner == nullptr) continue;
        std::optional<double> ping_ms;
        if (std::optional<RttEstimate> const estimate = joiner->reliable.rttEstimate()) {
            ping_ms = estimate->srtt_ticks * static_cast<double>(k_physics_tick_ns) / 1e6;
        }
        m_beam_shots.fired(fire.owner, fire.projectile_id, ping_ms, now);
    }
    for (ProjectileState const& round : m_server.state().projectiles) {
        if (isBeamHit(round)) m_beam_shots.serverHit(round.spawn.owner, round.spawn.id);
    }
    m_beam_shots.settle(now);
    BeamTally const& tally = m_beam_shots.tally();
    if (tally == m_beam_tally_printed) return;
    if (m_beam_printed_at && now - *m_beam_printed_at < k_beam_print_interval_ticks) return;
    std::printf("[host] %s\n", beamTallyLine(tally).c_str());
    m_beam_tally_printed = tally;
    m_beam_printed_at = now;
}

std::vector<JoinerInputTiming> GameHost::takeJoinerInputTimings() {
    std::vector<JoinerInputTiming> timings;
    for (Joiner& joiner : m_joiners) {
        if (joiner.agent_id) {
            std::uint64_t const id = *joiner.agent_id;
            std::int64_t const now = m_server.lateCoastedTicks(id);
            auto const& baseline = joiner.coasted_baseline;
            joiner.input_timing.coasted_ticks =
                baseline && baseline->first == id && now >= baseline->second
                    ? now - baseline->second
                    : now;
            joiner.coasted_baseline = std::pair{id, now};
            timings.push_back(JoinerInputTiming{
                .peer = joiner.peer, .agent_id = id, .window = joiner.input_timing});
        }
        joiner.input_timing = InputTimingWindow{};
    }
    return timings;
}

void GameHost::takeActionRun(Joiner& joiner, std::span<AgentAction const> run) {
    if (!joiner.agent_id || !takeIfFresh(run, joiner.action_seq_taken)) return;
    std::int64_t const blind_window =
        actionsBlindWindow(toNanos(run.front().tick), toNanos(m_server.state().tick),
                           joiner.last_acked_ns, joiner.acked_at_produced);
    m_server.queueActions(*joiner.agent_id, std::vector<AgentAction>(run.begin(), run.end()),
                          blind_window);
}

void GameHost::noteInputSlack(Joiner& joiner, TickPoint newest_tag) {
    std::int64_t const sample = inputArrivalSlackTicks(newest_tag, m_server.state().tick);
    addSlackSample(&joiner.input_timing.slack, sample);
    joiner.uplink_slack.observe(m_ticks_since_start, sample);
}

std::uint64_t GameHost::gameEventBatchesShed() const { return m_event_batches_shed; }

std::uint64_t GameHost::reliableSendsRefused() const {
    std::uint64_t total = m_released_reliable_refusals;
    for (Joiner const& joiner : m_joiners) total += joiner.reliable.refusedSends();
    return total;
}

void GameHost::releaseJoiner(Joiner const& joiner) {
    m_released_reliable_refusals += joiner.reliable.refusedSends();
    if (joiner.agent_id) {
        m_server.removeAgent(*joiner.agent_id);
        m_server.leaveQueue(*joiner.agent_id);
        m_beam_shots.forget(*joiner.agent_id);
    }
    m_link->disconnect(joiner.peer);
}

std::optional<PeerId> GameHost::staleUidTwin(PeerId exclude_peer, std::uint64_t uid) const {
    if (uid == 0) return std::nullopt;
    for (Joiner const& other : m_joiners) {
        if (other.peer == exclude_peer) continue;
        if (!other.identity || other.identity->uid != uid) continue;
        if (other.ticks_without_traffic < k_stale_takeover_ticks) continue;
        return other.peer;
    }
    return std::nullopt;
}

void GameHost::releaseJoinerByPeer(PeerId peer) {
    for (std::size_t i = 0; i < m_joiners.size(); ++i) {
        if (m_joiners[i].peer != peer) continue;
        // "As if timed out": the same two side effects the ordinary timeout release has,
        // queued/set here and consumed on the very next tick() (a match event can only be built
        // there; m_roster_dirty is read at the top of the next broadcast pass).
        if (m_joiners[i].agent_id) {
            m_released_left_agent_ids.push_back(*m_joiners[i].agent_id);
        }
        releaseJoiner(m_joiners[i]);
        m_joiners.erase(m_joiners.begin() + static_cast<std::ptrdiff_t>(i));
        m_roster_dirty = true;
        return;
    }
}

void GameHost::sendSnapshotTo(Joiner& joiner, SnapshotGroups& groups) {
    // The highest action seq the host had taken from this joiner when it produced this state
    // (read after tick(), so every run taken in the polls before it counts).
    std::uint64_t const actions_received =
        joiner.agent_id ? joiner.action_seq_taken : k_every_action_received;
    SharedSnapshot const& current = m_snapshot_ring.back();
    // Parts against THIS client's acked tick, when the ring still holds it, as the viewer that
    // client was then; otherwise against empty records with no base tick.
    std::optional<SnapshotDeltaBase> base;
    if (joiner.last_acked_ns) {
        std::int64_t const base_ns = *joiner.last_acked_ns;
        auto const sent_entry = std::ranges::find(joiner.sent, base_ns, &SentSnapshot::tick_ns);
        auto const ring_entry =
            std::ranges::find(m_snapshot_ring, base_ns, &SharedSnapshot::tick_ns);
        if (sent_entry != joiner.sent.end() && ring_entry != m_snapshot_ring.end()) {
            base.emplace(SnapshotDeltaBase{.snapshot = *ring_entry, .viewer = sent_entry->viewer});
        }
    }
    SnapshotPartHeader header{
        .tick_ns = current.tick_ns,
        .actions_received = actions_received,
        .map_generation = m_map_generation,
        .uplink_slack_ticks = joiner.uplink_slack.minimum(m_ticks_since_start)};
    if (base) header.base_tick_ns = base->snapshot.tick_ns;
    // The parts for this joiner, cut for the header they are sent with; nullopt when they would
    // be more than the 255 a part header can count.
    std::optional<std::vector<std::vector<std::byte>>> const parts = groups.parts(
        joiner.agent_id, base, k_max_whole_payload_bytes - snapshotPartHeaderBytes(header));
    if (!parts) {
        // Nothing goes out this cadence and nothing is recorded, so the next snapshot is cut
        // against the last acked base as usual.
        ++m_snapshots_skipped_for_size;
        if (m_snapshots_skipped_for_size == 1) {
            std::printf("[net] a snapshot needed over 255 parts; skipped it\n");
        }
        return;
    }
    header.count = static_cast<std::uint8_t>(parts->size());
    for (std::size_t i = 0; i < parts->size(); ++i) {
        header.index = static_cast<std::uint8_t>(i);
        m_link->sendTo(joiner.peer, encodeSnapshotPart(header, (*parts)[i]));
    }
    joiner.sent.push_back(
        SentSnapshot{.tick_ns = current.tick_ns,
                     .viewer = joiner.agent_id,
                     .sent_host_tick = static_cast<std::int64_t>(m_ticks_since_start)});
    while (joiner.sent.size() > k_max_cached_snapshots) {
        joiner.sent.pop_front();
    }
}

void GameHost::routeActionVerdicts() {
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
        m_server.takeActionVerdicts();
    if (verdicts.empty()) return;
    for (Joiner& joiner : m_joiners) {
        if (!joiner.agent_id) continue;
        std::vector<ActionVerdict> mine;
        for (auto const& [agent_id, verdict] : verdicts) {
            if (agent_id != *joiner.agent_id) continue;
            mine.push_back(verdict);
            if (verdict.kind == VerdictKind::k_applied_late) {
                ++joiner.input_timing.late_actions;
            } else if (verdict.reason == ActionRejectReason::k_too_late) {
                ++joiner.input_timing.refused_late;
            }
        }
        for (std::size_t first = 0; first < mine.size(); first += 255) {
            std::size_t const last = std::min(first + 255, mine.size());
            joiner.reliable.send(encodeActionVerdicts(
                std::vector<ActionVerdict>(mine.begin() + static_cast<std::ptrdiff_t>(first),
                                           mine.begin() + static_cast<std::ptrdiff_t>(last))));
        }
    }
}

void GameHost::feedRecord(std::vector<std::byte> const& datagram) {
    if (m_record_feed_enabled) m_record_feed.push_back(datagram);
    if (m_delay_ring) m_delay_ring->observe(datagram);
}

void GameHost::broadcastAndFeed(std::vector<std::byte> datagram) {
    feedRecord(datagram);
    m_link->broadcast(std::move(datagram));
}

void GameHost::setRecordFeed(bool enabled) {
    if (enabled == m_record_feed_enabled) return;
    m_record_feed_enabled = enabled;
    m_record_feed = enabled ? convergentGroup() : std::vector<std::vector<std::byte>>{};
}

SessionInfoData GameHost::sessionInfo() const {
    MovementConstraint const& constraint = m_server.state().rules.constraint;
    return SessionInfoData{constraint, m_respawn_delay_s, m_reservation_mm / 1000.0,
                           m_server_info_base.map_name,
                           m_slice_view_allowed || constraint.clamped()};
}

std::vector<std::vector<std::byte>> GameHost::convergentGroup() const {
    return {encodeRoster(roster()),         encodeSpawnMarkers(spawnMarkers()),
            encodeStats(scores()),          encodeSessionInfo(sessionInfo()),
            encodeMatchState(matchState()), encodeSimRules(simRules()),
            encodeSpectators(spectators())};
}

std::vector<std::vector<std::byte>> GameHost::takeRecordFeed() {
    return std::exchange(m_record_feed, {});
}

WorldInput const* GameHost::lastAppliedInput() const {
    if (m_ticks_since_start == 0) return nullptr;
    return &m_server.history().newest().input;
}

void GameHost::setRecordingStatus(std::optional<replay::Fidelity> recording,
                                  replay::Fidelity configured) {
    m_recording = recording;
    m_configured_replay_fidelity = configured;
}

void GameHost::tick(WorldStepTiming* timing_out, std::vector<AgentDebugSample>* debug_out) {
    if (m_delay_ring_is_new) {
        for (std::vector<std::byte> const& datagram : convergentGroup()) {
            m_delay_ring->observe(datagram);
        }
        m_delay_ring_is_new = false;
    }
    if (m_delay_ring) {
        for (PlayerState const& agent : m_server.state().agents) {
            std::uint64_t const id = agent.spawn.agent_id;
            if (isBot(id)) m_known_bots.insert(id);
        }
    }
    // Client-liveness, per joiner: a healthy client sends input batches every
    // tick, so a long silence means it's gone -- remove its body and free its
    // slot (a returning client Hellos and spawns fresh with a new id via the
    // picker). One client timing out leaves every other one untouched.
    std::vector<MatchEventData> host_events;
    // A stale-uid takeover already released its joiner during poll() (releaseJoinerByPeer) --
    // its own k_player_left rides this exact tick's batch, "as if timed out".
    for (std::uint64_t const agent_id : m_released_left_agent_ids) {
        host_events.push_back(MatchEventData{MatchEventKind::k_player_left, 0, agent_id});
    }
    m_released_left_agent_ids.clear();
    std::int64_t const liveness_now = static_cast<std::int64_t>(m_ticks_since_start);
    for (std::size_t i = 0; i < m_joiners.size();) {
        Joiner& joiner = m_joiners[i];
        ++joiner.ticks_without_traffic;
        bool const silent = joiner.ticks_without_traffic > k_client_timeout_ticks;
        std::optional<std::int64_t> const oldest_unacked = joiner.reliable.oldestUnackedFirstSent();
        bool const stuck =
            oldest_unacked && liveness_now - *oldest_unacked > k_client_timeout_ticks;
        if (silent || stuck) {
            if (!silent) {
                std::printf("[host] peer %llu released: reliable messages unacked for 5 s\n",
                            static_cast<unsigned long long>(joiner.peer));
            }
            // A joiner that never spawned was never announced joined either -- no left to match.
            if (joiner.agent_id) {
                host_events.push_back(
                    MatchEventData{MatchEventKind::k_player_left, 0, *joiner.agent_id});
            }
            releaseJoiner(joiner);
            m_joiners.erase(m_joiners.begin() + static_cast<std::ptrdiff_t>(i));
            m_roster_dirty = true;
        } else {
            ++i;
        }
    }
    turnDelayedWhereDue();
    std::int64_t const produced_ns = toNanos(m_server.state().tick) + k_physics_tick_ns;
    for (Joiner& joiner : m_joiners) {
        joiner.acked_at_produced.emplace_back(produced_ns, joiner.last_acked_ns);
        while (joiner.acked_at_produced.size() > k_server_history_capacity) {
            joiner.acked_at_produced.pop_front();
        }
    }
    MatchPhase const phase_before = m_server.match().phase;
    m_server.tick(timing_out, debug_out);
    countBodilessTicks();
    turnDelayedWhereDue();
    for (ChatLine const& line : m_server.spotLines()) deliverChat(line);
    ++m_ticks_since_start;
    countBeamShots();
    settleVote();
    advanceMapSwitch();
    // Loadouts do not ride snapshots (the Welcome and queueAllLoadouts carry the full set): every
    // change this tick goes to every joiner reliably, at most 255 rows per k_agent_loadouts
    // message.
    std::vector<AgentLoadoutEntryData> const& loadout_changes = m_server.loadoutChanges();
    for (std::size_t first = 0; first < loadout_changes.size(); first += 255) {
        std::size_t const last = std::min(first + 255, loadout_changes.size());
        std::vector<std::byte> const message =
            encodeAgentLoadouts(std::vector<AgentLoadoutEntryData>(
                loadout_changes.begin() + static_cast<std::ptrdiff_t>(first),
                loadout_changes.begin() + static_cast<std::ptrdiff_t>(last)));
        feedRecord(message);
        for (Joiner& joiner : m_joiners) {
            if (joiner.delayed || joiner.loadouts_owed) continue;
            if (!joiner.reliable.send(message)) joiner.loadouts_owed = true;
        }
    }
    routeActionVerdicts();
    // k_player_joined fires the tick a joiner's roster entry first has BOTH an id (its first
    // spawn) and an identity (its own k_player_info) -- whichever of the two arrives last.
    for (Joiner& joiner : m_joiners) {
        if (!joiner.joined_announced && joiner.agent_id && joiner.identity) {
            host_events.push_back(
                MatchEventData{MatchEventKind::k_player_joined, 0, *joiner.agent_id});
            joiner.joined_announced = true;
        }
    }
    m_match_events = m_server.matchEvents();
    m_match_events.insert(m_match_events.end(), host_events.begin(), host_events.end());
    // Spawn-on-promotion: a warmup/intermission tick can hand an entrant (the
    // ego or a joiner) a duelist slot, but the match rules' ladder promotion only
    // reassigns its team -- it builds no body (GameServer is pure and owns no spawn
    // factory). Replaying that entrant's last requested spot the moment the
    // promotion fires is what opens resetAgent's spectator gate and lets
    // warmup/intermission actually end -- without it the rules' round start, which
    // waits for every duelist to have a body, never sees one and the round never goes live.
    bool const shootout = m_server.modeRules().kind == ModeKind::k_shootout;
    for (MatchEventData const& event : m_match_events) {
        if (event.kind != MatchEventKind::k_up_next) continue;
        if (!shootout) {
            std::ignore = spawnPromoted(event.subject_agent, false);
        } else if (!spawnPromoted(event.subject_agent, true)) {
            std::ignore = m_server.skipFighter(event.subject_agent);
        }
    }
    if (!shootout && phase_before == MatchPhase::k_warmup &&
        m_server.match().phase == MatchPhase::k_live) {
        respawnForLive();
    }
    if (!shootout) dropLostSpawns();
    if (!shootout) respawnDead();
    if (!shootout) respawnRoundEnd();
    std::vector<NetGameEvent> const tick_events = m_round_launches.withLaunchOffsets(
        toNetEvents(m_server.events()), m_server.state().projectiles);
    std::vector<std::vector<std::byte>> summary_datagrams;
    summary_datagrams.reserve(m_server.matchSummaries().size());
    for (MatchSummary const& summary : m_server.matchSummaries()) {
        summary_datagrams.push_back(encodeMatchSummary(summary));
    }
    // Each match event encoded once, for the record feed and every joiner alike.
    std::vector<std::vector<std::byte>> match_event_datagrams;
    match_event_datagrams.reserve(m_match_events.size());
    for (MatchEventData const& event : m_match_events) {
        match_event_datagrams.push_back(encodeMatchEvent(event));
    }
    if (feedsAnything()) {
        for (std::vector<std::byte> const& datagram : match_event_datagrams) feedRecord(datagram);
        for (std::vector<std::byte> const& datagram : summary_datagrams) feedRecord(datagram);
        for (std::vector<std::byte> const& datagram :
             recordedGameEventDatagrams(m_server.events(), m_map_generation)) {
            feedRecord(datagram);
        }
    }
    // The poll's shared part once per tick; each joiner only fills in its own fields.
    std::vector<std::uint64_t> poll_eligible;
    PollState const shared_poll = m_joiners.empty() ? PollState{} : sharedPollState(poll_eligible);
    for (Joiner& joiner : m_joiners) {
        if (joiner.delayed) continue;
        for (std::vector<std::byte> const& datagram : summary_datagrams) {
            if (!joiner.owed_summaries.empty() || !joiner.reliable.send(datagram)) {
                joiner.owed_summaries.push_back(datagram);
            }
        }
        if (joiner.agent_id) {
            // Match announcements (round transitions, promotions, eliminations, kills, team
            // picks, joins/leaves) are one-shots: nothing restates them later, so they ride each
            // client's reliable stream. The local ego reads the same set from matchEvents().
            for (std::vector<std::byte> const& datagram : match_event_datagrams) {
                joiner.reliable.send(datagram);
            }
            // Tell a joiner when ITS shot damaged another agent this tick, so it
            // can flash its hit marker -- a pure client has no per-hit damage
            // events of its own (the host reads its own straight from events()).
            // One marker per tick is enough; carried reliably, so a dropped
            // datagram costs no flash. `amount > 0` excludes a zero-amount event
            // (a flag-forcing shock hit on an empty-energy target) from flashing a hit marker for a
            // hit
            // that dealt no damage.
            if (std::optional<HitConfirmData> const confirm =
                    hitConfirmFor(m_server.events(), *joiner.agent_id)) {
                joiner.reliable.send(encodeHitConfirm(*confirm));
            }
            std::int32_t pool_after = 0;
            bool const died = std::ranges::any_of(
                m_server.events().deaths,
                [&](DeathEvent const& death) { return death.victim == *joiner.agent_id; });
            for (PlayerState const& agent : m_server.state().agents) {
                if (died || agent.spawn.agent_id != *joiner.agent_id) continue;
                pool_after = agent.live.vitals.shield + agent.live.vitals.armor;
                break;
            }
            if (std::optional<DamageTakenData> const taken =
                    damageTakenBy(m_server.events(), *joiner.agent_id, pool_after)) {
                joiner.reliable.send(encodeDamageTaken(*taken));
            }
            PollState poll = shared_poll;
            fillOwnPoll(poll, *joiner.agent_id, poll_eligible);
            if (!samePollStanding(poll, joiner.last_poll) &&
                joiner.reliable.send(encodePollState(poll))) {
                joiner.last_poll = std::move(poll);
            }
        }
    }
    // This tick's events go to EVERY joiner in this tick, through its reliable stream, in batches
    // that each fit one unfragmented datagram, encoded once -- including a bodiless spectator (no
    // agent_id yet, e.g. one that chose to watch before ever spawning): it has no shots of its
    // own, but this is the only channel it has for reconstructing OTHER agents'
    // projectiles/explosions client-side. A joiner whose outbox room is down to
    // k_event_outbox_reserve gets none of them (shed, counted): the reserve keeps the outbox for
    // the payloads that must not be lost. A joiner whose send threw is marked, so it gets no
    // snapshot this tick. Whoever did not get them all is owed a round listing.
    std::vector<bool> events_threw(m_joiners.size(), false);
    if (!tick_events.empty() && !m_joiners.empty()) {
        std::vector<std::vector<std::byte>> batches;
        std::optional<std::runtime_error> encode_error;
        try {
            batches =
                encodeGameEventBatches(tick_events, m_map_generation, k_live_game_events_max_bytes);
        } catch (std::exception const& e) {
            encode_error.emplace(e.what());
        }
        for (std::size_t i = 0; i < m_joiners.size(); ++i) {
            Joiner& joiner = m_joiners[i];
            if (joiner.delayed) continue;
            if (encode_error) {
                countSendFailure(joiner, *encode_error);
                events_threw[i] = true;
                noteEventsLost(joiner);
                continue;
            }
            if (joiner.reliable.outboxRoom() <= k_event_outbox_reserve) {
                m_event_batches_shed += batches.size();
                noteEventsLost(joiner);
                continue;
            }
            try {
                for (std::vector<std::byte> const& batch : batches) {
                    if (!joiner.reliable.send(batch)) noteEventsLost(joiner);
                }
            } catch (std::exception const& e) {
                countSendFailure(joiner, e);
                events_threw[i] = true;
                noteEventsLost(joiner);
            }
        }
    }
    bool const cadence_tick =
        m_ticks_since_start % static_cast<std::uint64_t>(m_snapshot_period_ticks) == 0;
    // With no joiner nothing is sent and no ring entry can ever become a base (a Hello resets the
    // joiner's sent ticks), so the cadence cuts nothing and the ring is let go.
    if (cadence_tick && m_joiners.empty()) {
        m_snapshot_ring.clear();
    }
    if (cadence_tick && !m_joiners.empty()) {
        // The tick's reliable messages first, for all joiners: in the router of a slow uplink they
        // would otherwise wait behind everybody's snapshots.
        for (Joiner& joiner : m_joiners) {
            if (joiner.delayed) continue;
            try {
                std::ignore = drainReliable(joiner);
            } catch (std::exception const& e) {
                countSendFailure(joiner, e);
            }
        }
        // Cut into shared records once per tick, plus the owner record and own rounds of each
        // joiner agent, and pushed into the shared ring, the delta base of every joiner that acks
        // this tick; each joiner's parts are put together from it in sendSnapshotTo, and each part
        // carries its joiner's own actions-received marker in its header.
        std::vector<std::uint64_t> viewers;
        for (Joiner const& joiner : m_joiners) {
            if (joiner.agent_id) viewers.push_back(*joiner.agent_id);
        }
        m_snapshot_ring.push_back(makeSharedSnapshot(m_server.state(), viewers));
        while (m_snapshot_ring.size() > k_max_cached_snapshots) {
            m_snapshot_ring.pop_front();
        }
        SnapshotGroups groups{m_snapshot_ring.back()};
        for (std::size_t i = 0; i < m_joiners.size(); ++i) {
            Joiner& joiner = m_joiners[i];
            if (joiner.delayed || events_threw[i]) continue;
            try {
                sendSnapshotTo(joiner, groups);
                joiner.send_failures = 0;
            } catch (std::exception const& e) {
                countSendFailure(joiner, e);
            }
        }
    }
    flushDeferredRequests();
    // The slow re-broadcasts: the stats and the roster have ticks of their own, so that no single
    // tick sends every kind.
    bool const convergent_tick = m_ticks_since_start % k_roster_rebroadcast_ticks == 0;
    bool const stats_tick =
        m_ticks_since_start % k_roster_rebroadcast_ticks == k_stats_broadcast_offset_ticks;
    bool const roster_tick =
        m_ticks_since_start % k_roster_rebroadcast_ticks == k_roster_broadcast_offset_ticks;
    // Roster: when it changed, plus a slow re-broadcast so a lost
    // datagram heals (a broadcast with no peers is a no-op).
    if (m_roster_dirty || roster_tick) {
        std::vector<std::byte> roster_bytes = encodeRoster(roster());
        if (roster_tick || roster_bytes != m_last_roster_bytes) {
            feedRecord(roster_bytes);
            m_last_roster_bytes = std::move(roster_bytes);
            for (std::vector<std::byte>& batch : encodeRosterBatches(roster(), ++m_roster_set)) {
                m_link->broadcast(std::move(batch));
            }
        }
        m_roster_dirty = false;
    }
    // Spectators: compared every tick, so no change of a team, a name or a connection needs a flag.
    std::vector<std::byte> spectators_bytes = encodeSpectators(spectators());
    if (convergent_tick || spectators_bytes != m_last_spectators_bytes) {
        feedRecord(spectators_bytes);
        sendToLiveJoiners({spectators_bytes});
        m_last_spectators_bytes = std::move(spectators_bytes);
    }
    // Spawn markers on the same policy as the roster: when they changed,
    // plus the slow re-broadcast so a lost datagram heals. The feed gets the
    // full list as one k_spawn_markers; each joiner its own view of it as the batches of one new
    // set shared by the whole pass.
    if (m_spawn_markers_dirty || convergent_tick) {
        std::vector<std::byte> markers_bytes = encodeSpawnMarkers(spawnMarkers());
        if (convergent_tick || markers_bytes != m_last_spawn_markers_bytes) {
            feedRecord(markers_bytes);
            std::uint32_t const set = ++m_spawn_markers_set;
            for (Joiner& joiner : m_joiners) {
                if (joiner.delayed) continue;
                try {
                    sendSpawnMarkers(joiner, set);
                } catch (std::exception const& e) {
                    countSendFailure(joiner, e);
                }
            }
            m_last_spawn_markers_bytes = std::move(markers_bytes);
        }
        m_spawn_markers_dirty = false;
    }
    // Stats scoreboard: broadcast on a slow tick of their own (they change every
    // tick, but the scoreboard is a low-rate overlay -- no need for 100 Hz).
    // A staged row goes out on the next tick, once.
    if (stats_tick || m_stats_dirty) {
        m_stats_dirty = false;
        std::vector<ScoreEntryData> const rows = scores();
        ++m_stats_set;
        sendToLiveJoiners(encodeStatsBatches(rows, m_stats_set));
        feedRecord(encodeStats(rows));
    }
    if (convergent_tick) {
        // Session info (clamp + respawn delay) on the common tick: heals a
        // lost join-time announce (both are fixed for the session, so
        // re-sending is cheap).
        broadcastAndFeed(encodeSessionInfo(sessionInfo()));
        // Match state + sim rules on the common tick: convergent, so a lost
        // datagram heals itself.
        feedRecord(encodeMatchState(matchState()));
        sendMatchStates();
        std::vector<std::byte> const sim_rules = encodeSimRules(simRules());
        feedRecord(sim_rules);
        sendToLiveJoiners({sim_rules});
    } else {
        // A phase flip between cadence broadcasts must go out immediately --
        // a late k_sim_rules is a mispredicted tick on every client.
        if (m_server.match().phase != m_last_broadcast_phase) {
            std::vector<std::byte> const sim_rules = encodeSimRules(simRules());
            feedRecord(sim_rules);
            sendToLiveJoiners({sim_rules});
        }
        // So must a phase flip, a ready countdown starting or stopping, an overtime change,
        // a shootout line change, a team score change and a zone changing owner on k_match_state:
        // the clock, the score row and the spawn pick read them.
        if (matchStateChangedSinceBroadcast()) {
            feedRecord(encodeMatchState(matchState()));
            sendMatchStates();
        }
    }
    m_last_broadcast_phase = m_server.match().phase;
    m_last_broadcast_countdown = m_server.match().countdown_left > 0;
    m_last_broadcast_overtime = m_server.match().overtime;
    m_last_broadcast_lines = m_server.shootoutShownLines();
    m_last_broadcast_scores = m_server.match().team_scores;
    m_last_broadcast_zone_owners = m_server.zoneOwners();
    if (m_delay_ring) {
        m_delay_ring->tick(m_server.state(), m_server.presentation(), m_map_generation);
        // After everything plain this tick sends: a joiner that turns live here gets nothing plain
        // of the live match before the drain below has sent its live sequence.
        for (Joiner& joiner : m_joiners) {
            if (joiner.delayed && mayTurnLive(joiner)) turnLive(joiner);
        }
        std::vector<std::byte> const redacted = std::ranges::any_of(m_joiners, &Joiner::delayed)
                                                    ? redactedState()
                                                    : std::vector<std::byte>{};
        for (Joiner& joiner : m_joiners) {
            if (!joiner.delayed) continue;
            try {
                if (convergent_tick || redacted != joiner.last_redacted_state) {
                    sendRedactedState(joiner, redacted);
                }
            } catch (std::exception const& e) {
                countSendFailure(joiner, e);
            }
            sendDelayBatches(joiner);
        }
    }
    // Reliable sub-streams: what was queued since the drain before the snapshots, or since the last
    // tick. Empty on a healthy link once everything queued is acked.
    for (Joiner& joiner : m_joiners) {
        try {
            sendOwedRounds(joiner);
            restateLostState(joiner);
            bool const sent = drainReliable(joiner);
            if (joiner.delayed && sent) joiner.send_failures = 0;
            if (joiner.last_live_switch_tick == m_ticks_since_start) {
                sendSpawnMarkers(joiner, ++m_spawn_markers_set);
            }
        } catch (std::exception const& e) {
            countSendFailure(joiner, e);
        }
    }
    std::vector<PeerId> failing_peers;
    for (Joiner const& joiner : m_joiners) {
        if (joiner.send_failures < k_send_failure_release_count) continue;
        std::printf("[host] peer %llu released: sending to it failed %d times in a row\n",
                    static_cast<unsigned long long>(joiner.peer), joiner.send_failures);
        failing_peers.push_back(joiner.peer);
    }
    for (PeerId const peer : failing_peers) releaseJoinerByPeer(peer);
}

bool GameHost::drainReliable(Joiner& joiner) {
    std::vector<std::vector<std::byte>> outgoing =
        joiner.reliable.drainOutgoing(static_cast<std::int64_t>(m_ticks_since_start));
    for (std::vector<std::byte>& datagram : outgoing) {
        m_link->sendTo(joiner.peer, std::move(datagram));
    }
    return !outgoing.empty();
}

void GameHost::countSendFailure(Joiner& joiner, std::exception const& error) {
    ++m_send_path_exceptions;
    ++joiner.send_failures;
    if (!joiner.send_failure_logged) {
        joiner.send_failure_logged = true;
        std::printf("[host] peer %llu send failed: %s\n",
                    static_cast<unsigned long long>(joiner.peer), error.what());
    }
}

}  // namespace unbound
