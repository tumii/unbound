# PLAN-server-commands: `/mode`, `/restart`, `/bot spawn`, `/kick`, `/spec`, `/team`

Status: ready
High pair: no (server/session plumbing on the existing `/map` seam; one small wire change)
Backlog source: `docs/backlog/extend-server-commands.md`, verbatim:
```
* extend server chat commands
  * \mode <tdm/ctf/...> -> sets game mode
  * \restart -> restarts the map and stats
  * \bot spawn <team-number> <amount> <optional: l m h <- if not given, rotate through the three as before>
  * \kick <unique substring of playername> -> disconnects player
  * \spec <unique substring of playername> -> moves player to spec
  * \team <team-number X> <unique substring of playername> -> move player to team X
```
Concept sources: `csvs/unbound - gametypes.csv` (the mode list `rulesFor` already encodes); `csvs/unbound - spectating.csv` row `,in-game,"connect with usual client, get server data like usual client, just fly around as ""ghost""; e.g. for admins"`. No CSV row defines chat commands; the draft is the source.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Whoever runs a test session can reshape it from chat, without restarting binaries or editing configs. They can switch the mode, restart the match, add bots to a team, and move or remove players. This builds on the `/map` seam (PLAN-chat-commands). It serves TARGET's "server can run unattended" and the game-modes horizon item: a dedicated server can now be steered into any mode by its players.

## Decisions taken with the developer (2026-09-28)

- **Everyone may run every command**, like `/map` today. Admin rights stay open (ISSUES "Chat-command leftovers" (a)).
- The draft writes `\mode`. The existing grammar is `/` (`isChatCommand`), so the commands are `/mode`, `/restart`, `/bot`, `/kick`, `/spec` and `/team`. No backslash form.

## Scope

- In:
  1. `/mode [<needle>]` switches the running match to another mode on the current map. Every human goes back to the team step of the join funnel. Stats and scores reset.
  2. `/restart` restarts the match on the current map: fresh world, stats and scores cleared, teams kept, everyone back on the spawn picker (as `/map` does).
  3. `/bot spawn <team> <count> [l|m|h]` adds `count` bots on `team`. The optional token sets their suit; without it, the suits rotate light, medium, heavy.
  4. `/kick <player>` removes a player. A joiner is disconnected and told why. A bot is removed from the world and the bot roster. The host's own ego cannot be kicked.
  5. `/spec <player>` moves a human to spectators.
  6. `/team <team> <player>` moves a human to `team`. On a bot it replaces the bot with one of the same suit on `team`.
  7. Bots added by `/bot spawn` persist across `/map`, `/restart` and `/mode`. Every world rebuild respawns the whole bot roster.
  8. The client adopts a Welcome for the map it already holds when the map generation differs. This fixes ISSUES "Client-actions leftovers" (a), which `/restart` and `/mode` would otherwise hit on every use.
  9. All three thread mains (local, listen host, dedicated) run every command. In local play `/kick` reaches only bots, since there are no joiners.
- Out (non-goals, follow-ups; do not add):
  - Admin rights, passwords, a ban list. A kicked client may reconnect by hand.
  - Kicking or moving a joiner that has not spawned yet (it has no agent id).
  - Changing score or time limits by command.
  - Persisting mode or bots into config.
  - A broadcast "X was kicked" line. Everyone already sees the ordinary `k_player_left` feed line.
  - Mode-specific map validation beyond the existing slice-wars layout rule (e.g. ctf without flag stands stays allowed, as at startup).
  - Tutorial key-picker entries, since there are no new keys.

## Current state

- `src/unbound/world/chat_command.hpp`: `isChatCommand`, `parseChatCommand` (lower-cased name, args in original case) and `matchMapNames` (exact case-insensitive match wins, else every substring match, in input order). Pure.
- `src/unbound/server/chat_commands.hpp`:
  - `CommandReply{lines, map_to_load}`.
  - `runChatCommand(command, map_names)` knows only `/map`.
  - `handleChatOrCommand(server, from_agent, scope, text, map_names)` is the single sanitising entry.
  - The private helper `joinNamesIntoLines` wraps lists to `k_max_chat_text_bytes` (128).
- `src/unbound/server/game_host.hpp`:
  - `routeChatOrCommand` latches `map_to_load` into `m_pending_map_change`; the session thread drains it with `takePendingMapChange()`.
  - `changeMap(stem, map, initial)` resets the server world, raises `m_map_generation` and re-Welcomes every joiner bodiless with its kept id.
  - `deliverPrivateChat(agent, lines)` sends lines to one agent.
  - `onHello` refuses with `encodeJoinRefused(k_server_full)` and then `m_link->disconnect(peer)`.
  - `releaseJoiner` frees a slot and queues `k_player_left`.
- `src/unbound/server/game_server.hpp`:
  - `resetWorld` keeps teams, chat, ladder, the id counter and rules; it clears stats, scores, history and inputs.
  - `setModeRules`, `assignTeam` (removes the body on a change; false on a team the mode lacks), `assignSpectator`, `addAgent` (mints ids past the highest present), `removeAgent`, `nameOf`, `teamOf`, `isPresent`.
- `src/unbound/app/session.cpp`:
  - `spawnBots(map, slice, constraint, rng, count, team, hold, occupied)` gives bots ids `k_ego_agent_id + 1 ..` and rotates suits light/medium/heavy.
  - `makeWorld` is the ego plus bots, rebuilt on every local respawn.
  - Each of `runDedicatedServer`, `runHostThread` and the local thread has its own `takePendingMapChange` block that reloads the map, respawns `bots` config bots and calls `changeMap` (local: `resetWorld`).
  - `resolveBotTeam(bot_team, team_count)` returns 0 for a team out of range.
  - The client thread (~L1700–1830, ~L2260–2290) treats a map as changing only when `SessionInfo::map_name` differs. It handles `k_join_refused` by printing "server is full" and returning. It sets `session_team` from `k_team_assigned`.
- `src/unbound/net/messages.hpp`:
  - `JoinRefusalReason{k_server_full = 1}`.
  - `TeamAssignedData{team_id}` (`k_team_assigned`, the answer to an auto-join).
  - `decodeWelcomeMapGeneration`.
- `src/unbound/ui/join_flow.hpp`: `JoinFunnel` (`team_count`, `team`, `loadout_confirmed`, `has_body`, `watching`, `auto_pending`), `teamPlayable`, `pickTeam`, `adoptServerTeam`.
- `src/unbound/config/game_config.cpp` `modeRulesFromConfig` maps the `game_mode` string to `ModeKind` with an if-chain. The same nine names appear in `game_config_fields.cpp`'s `EnumField`.
- `src/unbound/server/slice_wars.hpp` `sliceWarsLayoutError(map)`: both binaries refuse a slice_wars start on a map it rejects.
- STATUS "Chat commands: `/map`"; ISSUES "Chat-command leftovers" ((e) "other commands … `runChatCommand` is the seam" is closed by this plan); ISSUES "Client-actions leftovers" (a) is closed by this plan.

## Design

### Split

1. **Parse and resolve (pure, `server:chat_commands`).** `runChatCommand` turns a `ChatCommand` plus a `CommandContext` snapshot into reply lines for the sender and at most one `ServerCommand`. All validation that can be done from the context happens here: grammar, team validity, player resolution, host and bot rules, the bot cap and the slice-wars layout. This is what the tester covers.
2. **Latch (`GameHost`).** `routeChatOrCommand` delivers the reply privately, as today. It then queues `PendingCommand{from_agent, command}` for the session thread. `takePendingMapChange` is replaced by `takePendingCommands()`.
3. **Execute (session thread, all three mains).** A `std::visit` over the command calls the `GameHost` (or, in local play, the `GameServer`) entry points below. Map, mode, restart and bots need map I/O and the spawn factory, so they stay on the session thread as `/map` does. Kick, spec and team go through the same latch, so every command follows one path and the bot roster, which the session thread owns, stays consistent.

### Data leaf: `src/unbound/server/server_command.hpp` (new target `server:server_command`, deps `world` for `ModeKind`, `//unbound/common:suit`)

```cpp
namespace unbound {
struct ChangeMapCommand { std::string stem; };
struct SetModeCommand { ModeKind kind; };
struct RestartCommand {};
struct SpawnBotsCommand { std::uint8_t team; int count; std::optional<suit::SuitType> suit; };
struct KickCommand { std::uint64_t agent_id; };
struct SpectateCommand { std::uint64_t agent_id; };
struct MoveTeamCommand { std::uint64_t agent_id; std::uint8_t team; };
using ServerCommand = std::variant<ChangeMapCommand, SetModeCommand, RestartCommand,
                                   SpawnBotsCommand, KickCommand, SpectateCommand, MoveTeamCommand>;
/// \brief A command awaiting execution on the session thread, with the agent that issued it
///   (the recipient of any execution-time reply).
struct PendingCommand { std::uint64_t from_agent; ServerCommand command; };
/// \brief One targetable player as the command parser sees it.
struct CommandPlayer {
    std::uint64_t agent_id;
    std::string name;
    std::uint8_t team;   // k_spectator_team while spectating
    bool is_bot;
    bool is_host;        // the listen host's or local player's own ego (k_ego_agent_id)
};
}
```

### Bot roster: `src/unbound/server/bot_roster.hpp` (new target `server:bot_roster`, deps `//unbound/common:suit`, `world`)

```cpp
struct BotEntry { std::uint64_t agent_id; std::uint8_t team; suit::SuitType suit; };
```
The session thread owns a `std::vector<BotEntry>`:
- It is seeded at thread start by `seedBotRoster(config bots, resolveBotTeam(config bot_team, team_count), k_ego_agent_id + 1)`. The ids are the ones `spawnBots` gives today.
- `/bot spawn` appends entries whose ids come from `GameHost::addBot` or `GameServer::addAgent`.
- Kicking a bot erases its entry.
- `/mode` re-resolves every entry's team with `resolveBotTeam(team, new team_count)`.
- `spawnBots` changes signature to place one body per roster entry, carrying the entry's own id, team and suit (see API).

Ids are kept so a rebuild never collides with a joiner's id minted by `addAgent`.

**Cap.** At most `k_max_bots = 32` roster entries (source: the `bots` config field's range, `game_config_fields.cpp` `IntField{&GameConfig::bots, 0, 32}`; the constant moves to `bot_roster.hpp` and the config field reads it). Per command, `count` is in `[1, k_max_bot_spawn_per_command = 16]` (engineering choice: a typo like `/bot spawn 1 100` must not flood the world).

### Mode names: `src/unbound/world/game_mode.hpp`

This header gains `modeName(ModeKind)` and `modeKindFromName(std::string_view)`. The tokens are exactly the config's `game_mode` choices: roam, duel, shootout, arena, tdm, ctf, control, roughball, slice_wars. `modeRulesFromConfig` uses `modeKindFromName` instead of its if-chain. The `EnumField` literal list stays (validation data); a test pins that it equals the `modeName` of every `ModeKind`.

### Rules applied by `/mode`

`SetModeCommand` builds `rulesFor(kind)` and keeps only `friendly_fire` and `flag_return_s` from the session's configured rules. Engineering choice: the config's other overrides (team_count, limits) were chosen for the configured mode and would be wrong for another; e.g. `team_count = 4` breaks duel.

Execution:
1. `setModeRules`.
2. Rebuild the world on the active map (no disk I/O) with the roster, teams re-resolved.
3. `GameHost::changeMap(current stem, map, world)`. In local play, `GameServer::resetWorld`.
4. `GameHost::resetTeamsForNewMode()`. In local play, `server.assignSpectator(k_ego_agent_id)`.

### `/restart`

Rebuild the world on the active map with the roster, then `changeMap(current stem, …)` (local: `resetWorld`). There is no reload from disk. Teams are kept. `resetWorld` already clears stats, scores and eliminations. A restart must carry a new map generation (`changeMap` raises it).

### Kick on the wire

`JoinRefusalReason` gains `k_kicked = 2`. `GameHost::kickAgent` on a joiner:
1. Sends `encodeJoinRefused(k_kicked)` three times as plain datagrams (engineering choice against loss, since the peer's reliable stream dies with the slot).
2. Releases the joiner as the timeout path does: `releaseJoiner`, erase, `k_player_left` on the next tick, roster dirty.

The client's two `k_join_refused` handlers print "kicked by the server" for `k_kicked` ("server is full" for `k_server_full`) and end the session as they do today.

### Forced team moves on the wire

`TeamAssignedData` gains `bool forced`. Its layout is type byte, `u8 team_id`, `u8 forced` (0/1). This is an unversioned dev format, so no reader is kept for the old one. Auto-join answers send `forced = false`.

`GameHost::forceTeam` / `forceSpectate` on a joiner send it `k_team_assigned{team, forced = true}` through its reliable stream. They also send a private line: "you were moved to team <t>" or "you were moved to spectators". The ego gets the same line through `deliverPrivateChat(k_ego_agent_id, …)`.

- Client thread: on `forced`, set `session_team` and increment `LocalPlayerView::forced_team_moves`.
- Host and local threads: increment the same counter when a forced move targets `k_ego_agent_id`.
- `main.cpp`: when `forced_team_moves` changes, call `ui::adoptForcedTeam(&join_funnel, local_view.server_team)`.
- When the published mode kind changes (not on the first value), call `ui::resetFunnelForMode(&join_funnel, team_count)`.

### Client: same-map Welcome (ISSUES "Client-actions leftovers" (a))

In `runClientThread`, a `k_welcome` whose `decodeWelcomeMapGeneration` differs from the generation the client currently holds is adopted as a map change. It bypasses the staleness guard and resets the reliable stream, reconstructor and explosion feed, exactly as `awaiting_map_welcome` does, whether or not `SessionInfo::map_name` changed. The held generation is updated from every adopted Welcome. `tests/stress/stress_client` gets the same rule (its private copy of the guard).

### Bots and `/team`

A bot's team move is `kickAgent(bot)` followed by one `/bot spawn`-style placement: same suit, new team, new id, roster entry replaced. `GameHost::forceTeam` / `forceSpectate` return false for a bot; the parser never produces `SpectateCommand` for a bot.

### Threads

Everything runs on each session thread between `tick()` calls. `GameHost` stays headless and does no I/O. Nothing touches `stepWorld`.

### Dependency edges

`server:chat_commands` → `server:server_command`, `server:bot_roster` (same package). `server:server_command` → `world`, `common`. `app` → both (allowed, `app -> *`). No new package edge.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_max_bots` | 32 | config `bots` range | `server/bot_roster.hpp` |
| `k_max_bot_spawn_per_command` | 16 | engineering (typo guard) | `server/bot_roster.hpp` |
| kick refusal repeats | 3 | engineering (loss) | `game_host.cpp`, local constant |

### Public API sketch

`src/unbound/world/game_mode.hpp`:
```cpp
/// \brief The config token of `kind`: "roam", "duel", "shootout", "arena", "tdm", "ctf",
///   "control", "roughball", "slice_wars".
[[nodiscard]] constexpr std::string_view modeName(ModeKind kind);

/// \brief The ModeKind whose modeName equals `name` exactly (case-sensitive), else nullopt.
[[nodiscard]] constexpr std::optional<ModeKind> modeKindFromName(std::string_view name);
```

`src/unbound/server/bot_roster.hpp`:
```cpp
inline constexpr std::size_t k_max_bots = 32;
inline constexpr int k_max_bot_spawn_per_command = 16;

/// \brief The suit of the `index`-th bot of an unsuited spawn: light, medium, heavy, repeating
///   (index 0 is light).
[[nodiscard]] constexpr suit::SuitType rotatedBotSuit(std::size_t index);

/// \brief `count` entries with ids `first_id, first_id + 1, ...`, all on `team`, suits
///   `rotatedBotSuit(0..count-1)`. Empty for `count <= 0`.
[[nodiscard]] std::vector<BotEntry> seedBotRoster(int count, std::uint8_t team,
                                                  std::uint64_t first_id);
```

`src/unbound/world/chat_command.hpp`: unchanged. `matchMapNames` is reused for mode names.

`src/unbound/server/chat_commands.hpp`:
```cpp
/// \brief Everything runChatCommand reads about the session, captured by the caller between ticks.
struct CommandContext {
    std::span<std::string const> map_names;
    std::span<CommandPlayer const> players;
    ModeRules rules;
    std::size_t bot_count = 0;
    /// sliceWarsLayoutError(active map) has no value.
    bool map_hosts_slice_wars = false;
};

/// \brief The private answer to one command: the lines for its sender and the command to execute.
struct CommandReply {
    std::vector<std::string> lines;
    std::optional<ServerCommand> command;
};

/// \brief The outcome of resolving a player needle.
/// \detail `agent_id` is set exactly when one player was chosen; otherwise `lines` holds the reply.
struct PlayerResolution {
    std::optional<std::uint64_t> agent_id;
    std::vector<std::string> lines;
};

/// \brief Resolves `needle` against `players` by name, ASCII case-insensitive.
/// \detail Candidates are the players whose name equals `needle` (case-insensitive) when at least
///   one does, else those whose name contains it. One candidate: chosen. Several candidates that
///   are all bots with the identical name: the one with the highest agent_id is chosen (so
///   "/kick bot_heavy" repeatedly removes heavies, newest first). Otherwise several: no choice,
///   `lines` is "matches: " + their names joined by ", ", wrapped like /map's list so every line
///   is at most k_max_chat_text_bytes. None: `lines == {"no player matches '<needle>'"}`. An empty
///   needle matches nobody. Pure.
[[nodiscard]] PlayerResolution resolvePlayer(std::span<CommandPlayer const> players,
                                             std::string_view needle);

/// \brief Executes `command` against `context`. Pure. Every reply line is at most
///   k_max_chat_text_bytes. `<mode>` below is modeName(context.rules.kind); `<player>` is the
///   player needle: every arg from its position on, joined with single spaces. Integers are
///   decimal digits only ("+1", "-1", "1.0", "0x1" are not integers), in the range stated.
/// \detail By `command.name`:
///   - "map": unchanged behaviour; a unique match yields ChangeMapCommand{stem} (was map_to_load).
///   - "mode": no args: one line "mode: <mode>; modes: " + every modeName in enum order joined by
///     ", ". With a needle (first arg): matchMapNames over the nine names; unique: SetModeCommand
///     and "changing mode to <name>", except slice_wars when !map_hosts_slice_wars, which replies
///     "slice_wars needs a slice-wars map" and no command; several: "matches: a, b"; none:
///     "no mode matches '<needle>'". Choosing the current mode is allowed (reapplies it).
///   - "restart": RestartCommand and "restarting the match"; args ignored.
///   - "bot": args must be "spawn" (case-insensitive), a team integer, a count integer and at
///     most one suit token "l", "m" or "h" (case-insensitive). A missing or malformed part (fewer
///     than 3 args, first arg not "spawn", non-integer team or count, a 4th arg that is not a
///     suit token, a 5th arg): "usage: /bot spawn <team> <count> [l|m|h]". Team not
///     teamPlayable(team, rules.team_count): "no team <team> in <mode>". Count outside
///     [1, k_max_bot_spawn_per_command]: "count must be 1..16". bot_count + count > k_max_bots:
///     "bot limit is 32 (<bot_count> present)". Else SpawnBotsCommand{team, count, suit} and
///     "spawning <count> bots on team <team>".
///   - "kick": no args: "usage: /kick <player>". resolvePlayer's lines when it chooses nobody.
///     Chosen is_host: "cannot kick the host". Else KickCommand and "kicking <name>".
///   - "spec": no args: "usage: /spec <player>". Unresolved: resolvePlayer's lines. Chosen
///     is_bot: "bots cannot spectate; use /kick". Chosen team == k_spectator_team:
///     "<name> is already spectating". Else SpectateCommand and "moving <name> to spectators".
///   - "team": fewer than 2 args or non-integer first arg: "usage: /team <team> <player>". Team
///     not teamPlayable under rules.team_count: "no team <team> in <mode>". Unresolved player:
///     resolvePlayer's lines. Chosen player already on that team: "<name> is already on team
///     <team>". Else MoveTeamCommand and "moving <name> to team <team>".
///   - anything else, including "": "unknown command /<name>".
///   Exactly one of: a non-empty `lines` with no command (a refusal), or a non-empty `lines`
///   with a command.
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command, CommandContext const& context);

/// \brief The one chat entry point, unchanged except that `context` replaces `map_names`
///   (sanitised text, then runChatCommand for a '/' line, else server.postChat).
[[nodiscard]] std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    CommandContext const& context);
```

`src/unbound/server/game_host.hpp` (changed or new members):
```cpp
/// \brief The targetable players: the host ego (listen host only, is_host), every joiner with an
///   agent id (its identity name, else nameOf), and every other agent in the world (is_bot,
///   nameOf), each with teamOf. Joiners without an id are absent.
[[nodiscard]] std::vector<CommandPlayer> commandPlayers() const;

/// \brief Sets what runChatCommand sees as context besides players and map names: the bot
///   roster size and whether the active map hosts slice wars. Called by the session thread after
///   every roster or map change.
void setCommandSessionFacts(std::size_t bot_count, bool map_hosts_slice_wars);

/// \brief Every command a chat line produced since the last call, in arrival order, cleared on
///   read. Replaces takePendingMapChange.
[[nodiscard]] std::vector<PendingCommand> takePendingCommands();

/// \brief Removes `agent_id` from the session.
/// \detail A joiner: sends it k_join_refused(k_kicked) three times, then releases it as a
///   timeout does (k_player_left on the next tick, roster re-broadcast); true. A bot (in the world,
///   owned by no joiner, not k_ego_agent_id): GameServer::removeAgent; true. k_ego_agent_id or an
///   unknown id: false, nothing changes.
/// \pre Between ticks.
[[nodiscard]] bool kickAgent(std::uint64_t agent_id);

/// \brief Moves a human to `team` through GameServer::assignTeam (the body is removed on a
///   change) and tells them: a joiner gets k_team_assigned{team, forced = true} on its reliable
///   stream and the private line "you were moved to team <team>"; k_ego_agent_id gets the line.
/// \detail false, and nothing is sent, for a bot, an unknown id, or a team assignTeam refuses.
/// \pre Between ticks.
[[nodiscard]] bool forceTeam(std::uint64_t agent_id, std::uint8_t team);

/// \brief forceTeam's twin for GameServer::assignSpectator: k_team_assigned{k_spectator_team,
///   forced = true} and "you were moved to spectators". false for a bot or an unknown id.
/// \pre Between ticks.
[[nodiscard]] bool forceSpectate(std::uint64_t agent_id);

/// \brief Adds a bot body through GameServer::addAgent and returns its new id.
/// \pre Between ticks; `bot` placed by the caller (spawnBots).
std::uint64_t addBot(PlayerState bot);

/// \brief After a mode change: every joiner with an id and the host ego go to
///   k_spectator_team (bodiless); every joiner's pending team and spawn reservation are
///   cleared. No forced notice is sent (the clients react to the mode change itself).
/// \pre Between ticks, after changeMap.
void resetTeamsForNewMode();
```
`takePendingMapChange` and `m_pending_map_change` are deleted.

`src/unbound/net/messages.hpp`:
```cpp
enum class JoinRefusalReason : std::uint8_t {
    k_server_full = 1,  ///< max_players reached
    k_kicked = 2,       ///< a /kick removed this client
};
/// \brief The team the server put a joiner on. `forced` is false for the answer to its own
///   auto-join request, true when a /team or /spec command moved it.
/// \detail Wire layout: type byte, u8 team_id, u8 forced (0 or 1; any other value throws on decode).
struct TeamAssignedData { std::uint8_t team_id = 0; bool forced = false; };
```

`src/unbound/app/session.hpp`:
```cpp
/// \brief One body per `roster` entry, with the entry's agent_id, team and suit
///   (defaultLoadout(suit)), placed by selectSpawn as today (clearance from `initial_occupied`
///   and from every earlier entry).
/// \pre Every entry's team is already resolved against the running mode (resolveBotTeam).
[[nodiscard]] std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
    MovementConstraint const& constraint, std::mt19937& rng, std::span<BotEntry const> roster,
    NanosecondI64 spawn_hold, std::span<SpawnPoint const> initial_occupied = {});
```
`makeWorld` takes the roster instead of `bot_count`/`bot_team`. `LocalPlayerView` gains `std::uint32_t forced_team_moves = 0;` (incremented per forced move of the local player; published by all three thread mains).

`src/unbound/ui/join_flow.hpp`:
```cpp
/// \brief The server moved this player: to a playable team (teamPlayable under
///   funnel->team_count), the funnel takes that team with pickTeam's switching rules and
///   watching cleared, so it lands on the loadout step (has_body false, loadout_confirmed
///   false) whenever the team differs; to k_spectator_team, watching true, has_body false, team
///   kept. Any other value (a team the funnel's count does not have) changes nothing. Clears
///   auto_pending in both accepted cases. Returns whether the funnel changed.
[[nodiscard]] bool adoptForcedTeam(JoinFunnel* funnel, std::uint8_t team);

/// \brief The mode changed: team_count = `team_count`; team unset; loadout_confirmed, has_body,
///   watching and auto_pending false, so joinStage is k_pick_team.
void resetFunnelForMode(JoinFunnel* funnel, std::uint8_t team_count);
```

## Acceptance criteria

1. `/mode`, `/restart`, `/bot`, `/kick`, `/spec` and `/team` behave as `runChatCommand`'s Doxygen states, in local play, on a listen host and on a dedicated server. The one exception is `/kick <joiner>` in local play, which cannot occur.
2. `/mode tdm` on a roam session: every client's HUD shows tdm and every human lands on the team step. Scores and stats are zero. Bots are present on their re-resolved teams. After picking teams, a round of tdm plays with kills counted.
3. `/mode slice_wars` on a map without the layout replies "slice_wars needs a slice-wars map" and changes nothing.
4. `/restart` on a listen host with a joiner: both land on the spawn picker on the same map with their teams, stats read zero, and the joiner spawns and plays without reconnecting (the same-map Welcome is adopted).
5. `/map <current map>` also works on a joiner without a reconnect (ISSUES "Client-actions leftovers" (a) closed).
6. `/bot spawn 2 3 h` in tdm adds three heavy bots on team 2, and they survive a following `/restart`, `/mode` and `/map`. `/bot spawn 1 3` adds light, medium and heavy.
7. `/kick <joiner>`: the joiner's client stops with "kicked by the server" on its console, and every other screen shows the ordinary left feed line. `/kick <bot>` removes that bot, and it does not return on `/restart`. `/kick <host>` refuses.
8. `/spec <joiner>`: the joiner's body disappears and its screen switches to the watching state (spectator cameras), and it can rejoin a team with F1–F4. `/team 1 <joiner>` from team 2: its body disappears and it lands on the loadout step with team 1 picked.
9. `/team 2 <bot>` replaces the bot with a bot of the same suit on team 2.
10. The tree builds and `bazel test //...` passes after every sequencing step. `scripts/dependency-graph.sh --check` passes.
11. `stepWorld` and every `physics` file are unchanged.

## Test contract

Tests only from public headers; never pin team colours, spawn coordinates or tuning values.

- **`modeName` / `modeKindFromName`:**
  - Round trip for every `ModeKind`.
  - Unknown names ("", "TDM", "dm", "slice-wars") give nullopt.
  - The names are distinct.
  - The config `game_mode` `EnumField` choices equal `modeName` over every kind, in enum order.
  - `modeRulesFromConfig` with each name gives `rulesFor` of that kind (overrides zero).
- **`rotatedBotSuit` / `seedBotRoster`:** index 0/1/2/3 give light/medium/heavy/light. Count 0 and negative give an empty roster. Ids are consecutive from `first_id`, every entry is on `team`, and the suits rotate.
- **`resolvePlayer`:** equivalence classes are:
  - Exact (different case) wins over substring: "Ann" vs "Annabel", needle "ann" chooses Ann.
  - A unique substring chooses.
  - Several humans give "matches: …" lines, none longer than `k_max_chat_text_bytes`, including with long names.
  - Identical bot names choose the highest id.
  - Bots with different names that both contain the needle give a matches reply.
  - An identical human and bot name is ambiguous.
  - No match gives the exact "no player matches '<needle>'".
  - An empty needle matches nobody.
  - An empty player list gives no match.
- **`runChatCommand`:** per command, per Doxygen branch, assert the lines (exact strings where the Doxygen gives them) and the command variant with its fields. Also:
  - `/mode` list line starts "mode: <current>; modes: " and names all nine.
  - A mode needle matching several ("r": roam, arena, roughball) gives a matches reply.
  - `/bot`:
    - Boundaries: count 0 and 17 are refused, 1 and 16 accepted.
    - Team 0 is accepted in roam and refused in tdm; team 3 is refused in tdm (team_count 2).
    - Cap: bot_count 30 + 2 is accepted, 30 + 3 is refused.
    - "spawn" in upper case is accepted, and "H" as a suit.
    - "x" as a suit and a 5th arg give usage.
    - "+1" and "1.0" are not integers.
  - `/kick` of the host is refused.
  - `/spec` of a bot is refused, and of a spectator gives "already spectating".
  - `/team` to the current team gives "already on team".
  - A multi-word player needle ("/kick big bob") resolves "big bob".
  - `/map` still behaves as before.
  - Unknown and empty names give "unknown command /…".
  - Every reply has non-empty lines, and every line is ≤ `k_max_chat_text_bytes`.
- **`handleChatOrCommand`:** a '/' line returns the `CommandReply` and never reaches `recentChat()`. A plain line routes through `postChat`. Control bytes are stripped before parsing.
- **`GameHost`** (over the loopback/UDP test link as `game_host_test` does):
  - A joiner's `/restart` chat yields one `PendingCommand` with its `from_agent` and `RestartCommand`, and the next `takePendingCommands` is empty.
  - `kickAgent(joiner)`: the joiner's peer receives `k_join_refused` with `k_kicked`, `joinerCount()` drops, and the next tick's `matchEvents()` has its `k_player_left`.
  - `kickAgent(bot)` removes the body.
  - `kickAgent(k_ego_agent_id)` and unknown ids return false.
  - `forceTeam(joiner, t)`: the joiner receives `k_team_assigned{t, forced = true}` and a private server line. False for a bot and for a team the mode lacks.
  - `forceSpectate` gives `teamOf == k_spectator_team`.
  - `addBot` returns an id no present agent had.
  - `resetTeamsForNewMode` puts every joiner with an id and the ego on `k_spectator_team`.
  - `commandPlayers` lists the ego as host, joiners by identity name and bots as `is_bot`.
  - A `changeMap` to the same stem raises the generation carried by the re-sent Welcome.
- **Codecs:**
  - `TeamAssignedData` round trips both `forced` values.
  - A `forced` byte of 2 throws.
  - `JoinRefusalReason::k_kicked` round trips.
- **`adoptForcedTeam` / `resetFunnelForMode`:**
  - Playable different team: loadout step.
  - Same team: no body change.
  - Spectator: watching.
  - Unplayable team: unchanged and false.
  - Auto_pending is cleared.
  - Reset puts the funnel at `k_pick_team` with the new count.
- **Must not be tested:** the three kick repeats, the placement coordinates of bots, `k_max_bots`/`k_max_bot_spawn_per_command` other than through the documented boundary replies, and message byte offsets beyond the documented layout.
- **Smoke:** a `GameHost` with two loopback joiners on a tdm map with a seeded roster of 2.
  1. Joiner A's chat `/bot spawn 1 2 m`.
  2. The test acts as the session thread and executes the drained commands through `addBot`.
  3. Joiner B sends `/team 1 <A's name>`, executed through `forceTeam`.
  4. Joiner A sends `/restart`, executed by rebuilding with the roster and `changeMap`.
  5. Finally `/kick <B's name>`, executed through `kickAgent`.
  6. Assert, in order:
     - four bots present, of which two are medium on team 1;
     - A on team 1, with a forced notice received;
     - after the restart, stats empty and the four bot ids unchanged;
     - B refused with `k_kicked`, and one `k_player_left`.

## Playtest steps

Setup: `bazel build //...`. Host `./play --host` with `game_mode = roam`, `bots = 2`; a second machine or instance `./play --connect <ip>`. Chat with Y.

1. `/mode` lists the current mode and all nine. `/mode td` answers "changing mode to tdm". Both screens return to CHOOSE YOUR TEAM, the HUD reads tdm and the scoreboard is zeroed. The two bots stand on the field.
   - Wrong: a player keeps a body, or the joiner freezes.
   - Over-corrected: the joiner is disconnected.
2. Both pick teams and play; kill once. `/restart`: both are back on the spawn picker with teams kept and scores at zero. The joiner spawns without reconnecting; a watched `[net]` console line must not show a re-Hello loop.
3. `/bot spawn 2 3 h`: three heavies appear on team 2. `/restart`, then `/map <other map>`: the heavies are still there each time.
4. `/team 1 <joiner name part>`: the joiner's body vanishes, its screen shows the loadout step with team 1 and the line "you were moved to team 1". `/spec <joiner>`: spectator cameras (F6/F7 work). F2 rejoins team 2.
5. `/kick bot_heavy` three times removes the three heavies, newest first. `/kick <joiner>`: the joiner's game ends with "kicked by the server" in its console, and the host's feed shows it left. `/kick <host name>` answers "cannot kick the host".
6. On a dedicated server (`./play --serve`), repeat 1 and 5 from a joiner.
7. Local play (`./play`, `bots = 3`): `/kick bot_light`, `/bot spawn 0 2`, `/restart`. The bots match the roster after each respawn (K).

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. **Leaves.**
   - `world/game_mode.hpp` gains `modeName` and `modeKindFromName`; `config/game_config.cpp` uses them.
   - New `server:server_command` and `server:bot_roster` targets with tests.
   - Tests for the name table.
2. **Pure parser.**
   - `CommandContext`, `PlayerResolution`, `resolvePlayer` and the new `runChatCommand`/`handleChatOrCommand` signatures; `CommandReply::command` replaces `map_to_load`.
   - Adapt the three callers so only `ChangeMapCommand` executes. The other commands are parsed and answered, and the session thread's visitor ignores them until step 4.
   - `GameHost::takePendingCommands` replaces `takePendingMapChange`; `commandPlayers` and `setCommandSessionFacts` are added.
   - Tests.
3. **Wire.** `JoinRefusalReason::k_kicked`, `TeamAssignedData::forced` and codecs; the client handlers print the reason. `GameHost::kickAgent`, `forceTeam`, `forceSpectate`, `addBot` and `resetTeamsForNewMode`, with tests.
4. **Session execution.**
   - Bot roster in all three mains; the `spawnBots`/`makeWorld` signatures.
   - The `std::visit` executor for every command, with `/restart` and `/mode` rebuilding on the active map.
   - The same-map Welcome rule in `runClientThread` and `stress_client`.
   - `LocalPlayerView::forced_team_moves`.
5. **Shell.** `ui::adoptForcedTeam` and `ui::resetFunnelForMode` with tests; `main.cpp` calls them.

This plan can run in parallel with PLAN-trajectory-preview, with one conflict to expect: both touch `app/main.cpp` and `app/session.hpp` (different blocks). Merge this one first if both are in flight.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`server:server_command` → `world`, `common` only).
- [x] Simulation invariants hold (no sim change; all execution between ticks on the session thread).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
