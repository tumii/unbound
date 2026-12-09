/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_world.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include "src/unbound/rules/spawn_state.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound {

std::uint8_t resolveBotTeam(int bot_team, std::uint8_t team_count) {
    if (bot_team >= 1 && bot_team <= static_cast<int>(team_count)) {
        return static_cast<std::uint8_t>(bot_team);
    }
    return 0;
}

std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
                                   MovementConstraint const& constraint, std::mt19937& rng,
                                   std::span<BotEntry const> roster, NanosecondI64 spawn_hold,
                                   std::span<SpawnPoint const> initial_occupied) {
    std::optional<Slice> const clamp_plane =
        constraint.clamped() ? std::optional<Slice>(constraint.slice()) : std::nullopt;
    std::uniform_real_distribution<double> offset_dist(-40000.0, 40000.0);
    std::vector<PlayerState> bots;
    bots.reserve(roster.size());
    std::vector<SpawnPoint> occupied(initial_occupied.begin(), initial_occupied.end());
    occupied.reserve(occupied.size() + roster.size());
    for (BotEntry const& entry : roster) {
        double const offset = offset_dist(rng);
        double const requested_x = slice.origin.x + slice.direction.x * offset;
        double const requested_y = slice.origin.y + slice.direction.y * offset;
        SpawnPoint const point = selectSpawn(map, entry.team, {}, requested_x, requested_y,
                                             occupied, k_bot_spawn_separation_mm, clamp_plane);
        PlayerState bot =
            makeSpawnState(map, point.x_mm, point.y_mm, defaultLoadout(entry.suit), spawn_hold);
        bot.spawn.agent_id = entry.agent_id;
        bot.spawn.team_id = entry.team;
        occupied.push_back(SpawnPoint{point.x_mm, point.y_mm, entry.team});
        bots.push_back(bot);
    }
    return bots;
}

WorldState makeWorld(PlayerState const& ego, Slice const& slice,
                     MovementConstraint const& constraint, GameMap const& map,
                     std::mt19937& bot_rng, std::span<BotEntry const> roster,
                     NanosecondI64 spawn_hold) {
    WorldState world;
    world.rules.slice = slice;
    world.agents.push_back(ego);
    std::array<SpawnPoint, 1> const ego_occupied = {SpawnPoint{
        static_cast<double>(toMillimeters(ego.live.body.position.x)),
        static_cast<double>(toMillimeters(ego.live.body.position.y)), ego.spawn.team_id}};
    for (PlayerState const& bot :
         spawnBots(map, slice, constraint, bot_rng, roster, spawn_hold, ego_occupied)) {
        world.agents.push_back(bot);
    }
    return world;
}

std::string stemOfMapPath(std::string const& path) { return std::string(mapStemOfPath(path)); }

WorldState botsOnlyWorld(GameMap const& map, MovementConstraint const& constraint,
                         std::mt19937& bot_rng, std::span<BotEntry const> roster,
                         NanosecondI64 spawn_hold) {
    WorldState world;
    world.rules.slice = Slice{};
    world.rules.constraint = constraint;
    for (PlayerState const& bot :
         spawnBots(map, world.rules.slice, constraint, bot_rng, roster, spawn_hold)) {
        world.agents.push_back(bot);
    }
    return world;
}

std::vector<SpawnPoint> occupiedBy(WorldState const& world) {
    std::vector<SpawnPoint> occupied;
    for (PlayerState const& agent : world.agents) {
        occupied.push_back(SpawnPoint{
            static_cast<double>(toMillimeters(agent.live.body.position.x)),
            static_cast<double>(toMillimeters(agent.live.body.position.y)), agent.spawn.team_id});
    }
    return occupied;
}

std::vector<BotEntry> resolvedRoster(std::span<BotEntry const> roster, std::uint8_t team_count) {
    std::vector<BotEntry> resolved(roster.begin(), roster.end());
    for (BotEntry& entry : resolved) entry.team = resolveBotTeam(entry.team, team_count);
    return resolved;
}

std::uint8_t requestedBotTeam(int bot_team) {
    return static_cast<std::uint8_t>(std::clamp(bot_team, 0, static_cast<int>(k_max_teams)));
}

}  // namespace unbound
