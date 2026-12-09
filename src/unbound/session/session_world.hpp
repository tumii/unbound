/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The bodies and worlds a session builds from its bot roster: placement, the ego's first world,
// the bots-only rebuild shape, and the map stem.

#include <cstdint>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief Resolves `bot_team` (GameConfig::bot_team) against `team_count`: in range means
///   that real team, otherwise bots are teamless.
/// \detail spawnBots is dumb about modes, so every call site resolves before handing it a
///   team id.
[[nodiscard]] std::uint8_t resolveBotTeam(int bot_team, std::uint8_t team_count);

/// \brief How far apart (mm, plan-view) spawnBots keeps two bots sharing a side (sameSide) --
///   including every bot at all in a teamless mode, since sameSide then treats every placed point
///   as on the same side.
/// \detail Pure visual non-overlap, not GameConfig::spawn_reservation_distance_m's human
///   separation rule: bots never contend that reservation search, only this fixed local scatter.
inline constexpr double k_bot_spawn_separation_mm = 2000.0;

/// \brief One body per `roster` entry, with the entry's agent_id, team and suit
///   (defaultLoadout(suit)), each carrying `spawn_hold`, in roster order.
/// \pre Every entry's team is already resolved against the running mode (resolveBotTeam) --
///   this function is dumb about modes, and hands each team straight to `selectSpawn` as-is
///   (including 0, "teamless").
/// \detail Each bot's placement is chosen the same way a human's is: a random offset along `slice`
///   (kept near the action for a map with no zone this team may use) fed to
///   rules/spawn_select.hpp's `selectSpawn`, which pulls it inside the team's spawn zone
///   (world/map_data.hpp's `SpawnZone`) when the map declares one. `constraint` is forwarded to
///   `selectSpawn` as its clamp plane (`constraint.slice()` when `constraint.clamped()`, else
///   free heading) -- it need not equal `slice` (a caller mid-rebuild may pass the OLD constraint
///   against a NEW slice), but every real call site keeps them in step. `initial_occupied` seeds
///   `selectSpawn`'s own reservation list (e.g. the ego's current position/team, when it has a
///   body -- see `makeWorld`) before any bot in this call is placed; every bot placed after it,
///   whether against `initial_occupied` or an earlier entry in this same call, is kept at least
///   `k_bot_spawn_separation_mm` from a body sharing its own team -- including every occupied
///   point at all when its team is 0 (teamless), since `sameSide` then treats every occupied
///   point as on the same side. An empty roster yields no bots.
[[nodiscard]] std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
                                                 MovementConstraint const& constraint,
                                                 std::mt19937& rng,
                                                 std::span<BotEntry const> roster,
                                                 NanosecondI64 spawn_hold,
                                                 std::span<SpawnPoint const> initial_occupied = {});

/// \brief Builds a fresh world: the ego first, then spawnBots' bots for `roster` (each stamped
///   with `spawn_hold` too), all on one shared slice.
/// \detail `roster` is the session's bot roster, its teams already resolved against the mode's
///   team_count. The ego's position and team seed spawnBots' occupied set. `constraint` is passed
///   straight through to spawnBots (see its own doc) -- this function does not itself set
///   `SessionRules::constraint`; every call site does that on the returned world separately.
[[nodiscard]] WorldState makeWorld(PlayerState const& ego, Slice const& slice,
                                   MovementConstraint const& constraint, GameMap const& map,
                                   std::mt19937& bot_rng, std::span<BotEntry const> roster,
                                   NanosecondI64 spawn_hold);

/// \brief The catalogue stem of a map path: "maps/ubd_cave.map.ubd" -> "ubd_cave".
/// \detail `mapStemOfPath(path)` (unbound/common/file_kinds.hpp) as a string: the text after the
///   last '/' or '\\' without a trailing ".map.ubd"; "" for an empty path. Any other dot stays:
///   "maps/a.b" gives "a.b", "a.b.map.ubd" gives "a.b".
[[nodiscard]] std::string stemOfMapPath(std::string const& path);

/// \brief A bots-only world on `map` for the session's `roster`: the shape every server-side
///   rebuild (`/map`, `/restart`, `/mode`) hands GameHost::changeMap or GameServer::resetWorld.
/// \detail The default Slice, `rules.constraint = constraint`, and spawnBots(map, that slice,
///   constraint, bot_rng, roster, spawn_hold) as its agents, in roster order.
[[nodiscard]] WorldState botsOnlyWorld(GameMap const& map, MovementConstraint const& constraint,
                                       std::mt19937& bot_rng, std::span<BotEntry const> roster,
                                       NanosecondI64 spawn_hold);

/// \brief Every body in `world` as a spawn reservation, so bots added mid-match keep clear of it.
/// \detail One SpawnPoint per agent, in agent order: its position in whole mm and its team.
[[nodiscard]] std::vector<SpawnPoint> occupiedBy(WorldState const& world);

/// \brief `roster` with every entry's requested team resolved against `team_count`
///   (resolveBotTeam): the teams its bodies are placed on. The roster itself keeps the requested
///   teams.
[[nodiscard]] std::vector<BotEntry> resolvedRoster(std::span<BotEntry const> roster,
                                                   std::uint8_t team_count);

/// \brief The config `bot_team` as a requested roster team, clamped to [0, k_max_teams].
[[nodiscard]] std::uint8_t requestedBotTeam(int bot_team);

}  // namespace unbound
