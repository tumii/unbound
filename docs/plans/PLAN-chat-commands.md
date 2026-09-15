# PLAN-chat-commands: `/`-commands in chat, `/map` lists and changes the map

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("feature: server administration via message system")
Concept sources: csvs/unbound - menus.csv row "how?: ... if you have a server set up, you can link it to your team and manage admin rights and server settings from here, too."; csvs/unbound - spectating.csv row "in-game: ... e.g. for admins"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 4 of 7, after PLAN-scoreboard-event-log (both touch `server/game_host.cpp`; this one adds command handling to the chat paths and a map change).

## Goal

A line starting with `/` is a server command, read by the server only and answered privately to its sender. The first command is `/map`: alone it lists every playable map; with an argument it changes the map when the argument matches exactly one map name (substring, case-insensitive), otherwise it lists the matches. On a change every player drops to the spawn picker of the new map, the match restarts, and roster/teams/chat persist — so the beta session can move from map to map without restarting the server.

## Scope

- In:
  - `world/chat_command.hpp` (pure leaf): `isChatCommand`, `parseChatCommand`, `matchMapNames`.
  - `world/map_catalog.hpp/.cpp`: `discoverMapNames(dir)` over `maps/*.fpsmap`.
  - `server/chat_commands.hpp/.cpp` (`:chat_commands`): `runChatCommand` → private reply lines + optional map to load.
  - `GameServer::resetWorld(map, initial)`; `GameHost::changeMap(name, map, initial)`, `takePendingMapChange()`, private delivery (`deliverPrivateChat`), re-Welcome of every joiner; `k_server_chat_agent_id` sender.
  - Session threads: command dispatch on every chat path (local, host, dedicated, and a joiner's `k_chat` on the host); the map change performed by the session thread; `SessionInfo` published to the main thread on all three paths (the client path already does).
  - Client: on an announced map change, drop the predicting client and rebuild from the re-sent Welcome; main.cpp's existing map-swap block covers rendering.
- Out (non-goals and follow-ups):
  - Admin rights / passwords (every player may run commands; ISSUES follow-up "admin rights").
  - Other commands (score limits, mode switches) — `runChatCommand` is the seam; the draft names only `/map` as the test balloon.
  - Bot re-spawn policy changes (bots are re-spawned exactly as at session start).
  - Persisting the map choice into config.

## Current state

- Chat: `world/chat.hpp` (`ChatScope`, `ChatLine`, `sanitizeChatText`, `k_max_chat_text_bytes` 128); `GameServer::postChat` (nullopt on whitespace-only), `chatVisibleTo`, `recentChat`; `GameHost::postLocalChat`, `deliverChat` (private in `game_host.cpp`), `takeLocalChat`, k_chat handling in `handleDatagram`, ring replay at `k_hello` (`game_host.cpp:310–315`); `runPhysicsThread` chat at `session.cpp:1027`, `runHostThread` at `:1411`, `runClientThread` at `:2151`.
- Maps: `GameServer` owns `GameMap m_map` by value; `GameHost(GameMap, WorldState, ...)`; the three thread mains take `GameMap const* map`; main.cpp loads `config.map_path` (`:443–455`), and for a joining client reloads the map when `SessionInfo::map_name` changes (`main.cpp:1347–1380`: rebuilds renderer, overview, flag stands; drops into the spawn picker when connecting). `runClientThread` keeps `reloaded_map`/`active_map` (`session.cpp:1536–1566`) and builds `GameClient` on `k_welcome` (`:1580`). `SessionInfoData::map_name` rides `k_session_info` (cadence + hello). `ServerInfoData::map_name` for the browser.
- Map names on disk: `maps/<name>.fpsmap` (build products), listed in MAP.md "Data outside src". Directory discovery precedent: `config/game_config.cpp:530–575` (`discoverCrosshairNames`). Runtime path: `platform::resolveRuntimePath("maps/x.fpsmap")`.
- Sentinel ids: `k_ego_agent_id = 0`, `k_unspawned_agent_id = 0xFFFF…FF`, `k_tutor_agent_id = 101` (`physics/tutorial_course.hpp:95`).
- STATUS "Chat (all / team)"; ISSUES "Game modes" — nothing about map changes.

## Design

### Parsing (`world/chat_command.hpp`, deps none)

- `isChatCommand(text)`: after trimming leading whitespace, first byte is `/`.
- `parseChatCommand(text)` → `ChatCommand{name, args}`: `name` = the token after `/` lower-cased; `args` = the remaining whitespace-separated tokens (original case). `/` alone → `name` empty (the caller answers "unknown command").
- `matchMapNames(names, needle)`: `needle` empty → all `names`; else if some name equals `needle` case-insensitively → exactly that one; else every name containing `needle` case-insensitively, in input order.

### Catalogue (`world/map_catalog.hpp`, deps `core` only + std::filesystem)

- `discoverMapNames(dir)`: regular files ending in `.fpsmap`, name = stem, sorted, deduplicated; a missing dir → empty. The session threads call it once at startup with `platform::resolveRuntimePath("maps")` and keep the vector (no per-command I/O).

### Command semantics (`server/chat_commands.hpp`, deps `world:chat_command`)

- `CommandReply { std::vector<std::string> lines; std::optional<std::string> map_to_load; }`.
- `/map` (no args): `lines` = "maps: " + names joined by ", " split so each line ≤ `k_max_chat_text_bytes` (greedy, never splits a name).
- `/map <needle>` → matches: exactly one → `map_to_load = name`, line "changing map to <name>"; several → "matches: a, b, c" (split as above); none → "no map matches '<needle>'".
- `/map a b` (extra args) → the needle is the first arg; extras ignored.
- Unknown name → "unknown command /<name>". Empty name → same with an empty name ("unknown command /").
- Replies are private `ChatLine{from_agent = k_server_chat_agent_id, k_all, text}`; never enter `recentChat`; never broadcast. `k_server_chat_agent_id = 0xFFFFFFFFFFFFFFFE` in `world/chat.hpp`; the overlay's `name_for` names it "server" and colours it light grey (`main.cpp` chat block; the roster never carries it).

### Dispatch

- One helper in `server/chat_commands.hpp`: `handleChatOrCommand(GameServer&, from_agent, scope, text, map_names)` → `std::variant<ChatLine /*to route*/, CommandReply /*private*/, std::monostate /*refused*/>`. Every chat entry point uses it: `GameHost::postLocalChat`, `GameHost::handleDatagram` k_chat, `runPhysicsThread`'s local chat. A `CommandReply` is delivered to the sender only (`GameHost::deliverPrivateChat(agent, lines)`: the local ego → `m_local_chat`, a joiner → its reliable stream; local play → the physics thread's chat ring → `chat_lines_buffer`) and, when `map_to_load` is set, stored as the host's pending change (`GameHost::takePendingMapChange()` returns and clears it; local play keeps it in a local variable).
- The *session thread* (never `GameHost`, which stays I/O-free) performs the change: `loadMap(resolveRuntimePath("maps/" + name + ".fpsmap"))`; on failure → one more private line "failed to load <name>: <what>" and no change; on success → compose `initial = makeWorld-without-ego` (bots via `spawnBots` exactly as at startup: same `bots`/`bot_team`/hold), call `host.changeMap(name, map, initial)` (or, in local play, `server.resetWorld(map, initial)` + `serve_settings.map_name`), publish `SessionInfo{..., map_name = "maps/" + name + ".fpsmap"}` to the main thread, print `[session] map changed to <name>`.

### `GameServer::resetWorld(GameMap map, WorldState initial)`

- Replaces `m_map`, `m_world` (flags seeded from the map when `initial.flags` is empty, as the constructor does), clears `m_history`, `m_inputs`, `m_queued`, `m_pending_slot_grant`, `m_stats`, `m_uid_archive`, `m_agent_uid` (the developer's "full restart, keep roster": stats reset), `m_team_scores`, `m_eliminated`, `m_match_over`, `m_match_winner`, `m_late_inputs_dropped`; keeps `m_teams` (team assignments), `m_chat`, `m_queue`, `m_next_agent_id`, `m_rules`, `m_auto_join_parity`; then re-applies `setModeRules(m_rules)` (phase to warmup / roam live, zone owners, `flag_return_ns`, round index 0). Between ticks only.

### `GameHost::changeMap(std::string map_name, GameMap map, WorldState initial)`

- `m_server.resetWorld(std::move(map), std::move(initial))`; `m_server_info_base.map_name = map_name`; every `Joiner`: `spawn_marker.reset()`, `last_spawn_request.reset()`, `last_acked_ns.reset()`, `sent_snapshots.clear()`, `snapshots_sent = 0` (next snapshot is a FULL), `event_sender` reset (coder: `ReliableEventSender` — clear its ring or reconstruct; a joiner's client also rebuilds its receiver on the new Welcome); `m_local_spawn_marker.reset()`, `m_local_last_spawn_request.reset()`; `m_spawn_markers_dirty = true`. Then, per joiner (in this order, same tick): `encodeSessionInfo(...)` (unreliable, as the cadence sends it), `encodeWelcome(joiner.agent_id.value_or(k_unspawned_agent_id), state())` — the id is kept (teams and roster stay attached to it) but the body is gone, so the client lands in the picker. The host's own ego is bodiless too (`localTeam()` unchanged) and main.cpp's `has_body == false` + `k_owed` path shows the spawn picker.
- The next `tick()` broadcasts roster/markers/stats/match state on cadence as usual.

### Client (`runClientThread`)

- `adopt_session_info`: when `info.map_name` differs from `loaded_map_name` and `client` exists → after reloading, `client.reset()`, `local_id = k_unspawned_agent_id`, republish the bodiless `LocalPlayerView` (k_owed), and go back to accepting a `k_welcome` (the existing pre-client branch builds `client` with `*active_map` — restructure so the welcome handler is one lambda usable in both loops). A `k_welcome` while `client` exists (the host re-sent it) also rebuilds (`client.emplace(...)`) — if the map name in the last `SessionInfo` is not yet loaded, the client reloads it first (so ordering between the two datagrams does not matter). `ReliableEventReceiver`/`reliable_stream` receivers reset with the client.
- `main.cpp` already reloads the map and renderer on the announced name change (`:1355–1372`) and goes to the picker when `k_connecting`; extend the condition: any announced map change while `k_playing` → `app_mode = k_birds_eye_select_spawn` and `reset_map_view()`.

### Host/local main thread

- `runPhysicsThread` and `runHostThread` gain `SnapshotBuffer<SessionInfo>* session_info_buffer` (published at start with the initial map and on every change); main.cpp reads `session_info_buffer` on every path (today only the client does) — the map swap block moves out of the client-only branch. The host thread's `GameMap const* map` parameter becomes its initial map only; after a change the host thread owns `std::optional<GameMap> owned_map` (the client's `reloaded_map` pattern) and `GameServer` holds its own copy anyway; main.cpp's `map` is reloaded independently from disk on the announcement (no shared mutation across threads).
- Dedicated server (`runDedicatedServer`): same `GameHost` path; no main thread to notify.

### Wire

No new message types. `k_welcome` may now arrive more than once per connection (documented on `MessageType::k_welcome`).

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_server_chat_agent_id` | `0xFFFFFFFFFFFFFFFE` | engineering (never a server-minted id; distinct from `k_unspawned_agent_id`) |
| reply line cap | `k_max_chat_text_bytes` (128) | existing chat bound |

### Public API sketch

```cpp
// world/chat_command.hpp
struct ChatCommand { std::string name; std::vector<std::string> args; };
/// \brief True iff `text`, after leading whitespace, starts with '/'. Pure.
[[nodiscard]] bool isChatCommand(std::string_view text);
/// \brief Splits "/name arg1 arg2" into a lower-cased `name` and its args (original case,
///   whitespace-separated). "/" alone yields an empty name. Pure.
/// \pre `isChatCommand(text)`.
[[nodiscard]] ChatCommand parseChatCommand(std::string_view text);
/// \brief The names matching `needle`: all of them for an empty needle; exactly the one equal to
///   it (ASCII case-insensitive) when such a name exists; else every name containing it
///   (case-insensitive), in input order. Pure.
[[nodiscard]] std::vector<std::string> matchMapNames(std::span<std::string const> names,
                                                     std::string_view needle);

// world/map_catalog.hpp
/// \brief Sorted, unique stems of every regular `*.fpsmap` file directly in `dir`; empty when
///   the directory does not exist or cannot be read. Not pure (reads the filesystem).
[[nodiscard]] std::vector<std::string> discoverMapNames(std::string const& dir);

// server/chat_commands.hpp
struct CommandReply { std::vector<std::string> lines; std::optional<std::string> map_to_load; };
/// \brief Executes `command` against `map_names` (see Design "Command semantics"): `/map`,
///   `/map <needle>`, unknown. Every line is ≤ k_max_chat_text_bytes and a name is never split
///   across lines. `map_to_load` is set only for a unique match. Pure.
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command,
                                          std::span<std::string const> map_names);
/// \brief The one chat entry: a command → its private reply (never stored/broadcast); otherwise
///   `server.postChat(...)`'s routed line, or refused (whitespace-only).
[[nodiscard]] std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    std::span<std::string const> map_names);

// server/game_server.hpp
/// \brief Replaces the map and world for a new match on `map`: history, buffered/queued inputs,
///   stats, uid archive, team scores, eliminations and the match-over flag are cleared; team
///   assignments, chat ring, ladder, rules and the id counter persist; then `setModeRules(m_rules)`
///   re-seeds phase/zone owners/flag return. `initial.flags` empty → seeded from `map`.
/// \pre Between ticks.
void resetWorld(GameMap map, WorldState initial);

// server/game_host.hpp
/// \brief Switches the served session to `map` (see Design): resets the server world, clears
///   every reservation/delta baseline/event ring, then sends each joiner a k_session_info and a
///   fresh k_welcome carrying its kept id (or the unspawned sentinel) and the new world.
/// \pre Between ticks; `map_name` is the catalogue stem (no path, no extension).
void changeMap(std::string map_name, GameMap map, WorldState initial);
/// \brief Delivers `lines` to `agent` only (local ego queue or that joiner's reliable stream),
///   as `k_server_chat_agent_id`, never entering the recent ring. Unknown agent → dropped.
void deliverPrivateChat(std::uint64_t agent, std::span<std::string const> lines);
/// \brief The map stem a command asked for since the last call, cleared on read.
[[nodiscard]] std::optional<std::string> takePendingMapChange();
```

## Acceptance criteria

- Typing `/map` in chat (Y) shows only to the sender a "server:" line listing every `maps/*.fpsmap` stem; nothing is broadcast; the line does not appear on a later joiner's replayed ring.
- `/map arx` on a listen host changes every connected client and the host to `arx_novena_ta`: bodies gone, spawn picker on the new map, roster and team assignments kept, Tab board zeroed, match in warmup (or live for roam).
- `/map crossing` replies with the matching names; `/map zzz` replies "no map matches 'zzz'"; `/foo` replies "unknown command /foo".
- Works in local play, listen host, and `--serve` (a joiner's `/map` changes a dedicated server).
- `GameServer::resetWorld` and `GameHost::changeMap` behave per their Doxygen; `net_session_test` covers a change with two clients.
- `bazel test //...` green; dependency check green (`server` → `world` exists; `world:map_catalog` depends on `core` only).

## Test contract

- `isChatCommand`: "/map", "  /map", "/" → true; "map", "", " a/b" → false.
- `parseChatCommand`: "/Map ARX x" → name "map", args ["ARX", "x"]; "/" → name "", no args; "/map   " → name "map", no args.
- `matchMapNames`: empty needle → all; exact (case-insensitive) → that one even if it is a substring of others; substring → in input order; no match → empty.
- `discoverMapNames`: a temp dir with `a.fpsmap`, `b.fpsmap`, `c.txt`, a subdir `d.fpsmap/` → ["a", "b"]; missing dir → empty.
- `runChatCommand`: `/map` with 15 names → lines each ≤ 128 bytes, every name appears once, no name split; unique → `map_to_load`; several → no `map_to_load`, names listed; none/unknown → the exact texts.
- `handleChatOrCommand`: a command never touches `server.recentChat()`; a plain line routes as before; whitespace → monostate.
- `GameServer::resetWorld`: after a kill and a capture, reset → `stats()` empty, `teamScores()` zero, `teamOf(id)` unchanged, `recentChat()` unchanged, `state().agents` == `initial.agents`, flags seeded from the new map's stands, phase per rules.
- `GameHost::changeMap` (net_session_test, two joiners): both receive a `k_welcome` with their previous ids and a world without their bodies; the next snapshot is FULL; `spawnMarkers()` empty; a subsequent spawn request works on the new map; `serverInfo().map_name` updated.
- Client thread: a second `k_welcome` rebuilds the predicting client on the announced map (assert via the published `LocalPlayerView` bodiless then spawnable).
- Smoke: host + client through `LoopbackLink`; client sends `k_chat` "/map <unique stem of a second test map>"; assert the private reply reached only that client, the host's `state()` runs the new map, both ends' `SessionInfo` name match.
- Must not be tested: the reply wording beyond the four fixed forms, sort order of the catalogue beyond "sorted", timing of the cadence broadcasts.

## Playtest steps

1. Host (`./play --host`) + one joiner. Joiner types `/map` → only the joiner sees "server: maps: arx_novena_ta, cave, …". Host sees nothing.
2. Joiner types `/map arx`: within a second both screens go to the spawn picker of Arx Novena; names/colours in the roster unchanged; Tab board empty; chat history still there. Both spawn and play.
3. `/map crossing` → "matches: dangerous_crossing_t1, dangerous_crossing_t2, dangerous_crossing_ta"; `/map crossing_t2` changes the map.
4. Wrong: the reply broadcast to everyone; a client stuck in "connecting"; the old map still rendered; bots missing after the change (they must respawn as at start).

## Sequencing

1. `world/chat_command.hpp` + `world/map_catalog` + tests + BUILD. Green, unused.
2. `k_server_chat_agent_id`; `server/chat_commands` (`runChatCommand`, `handleChatOrCommand`) + tests. Green.
3. `GameServer::resetWorld` + test; `GameHost::changeMap`, `deliverPrivateChat`, `takePendingMapChange`, chat entry points switched to `handleChatOrCommand`; `k_welcome` doc. `net_session_test`.
4. Session threads: `session_info_buffer` on all three mains, command dispatch + map change in local/host/dedicated loops; client rebuild on re-Welcome; main.cpp generalised map-swap block and "server" name/colour. Manual host+client check.

Runs after PLAN-scoreboard-event-log (both edit `game_host.cpp`). Disjoint from plans 1, 2, 5, 6.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md (`world:map_catalog` → std only; `server:chat_commands` → `world`, `server:game_server`).
- [x] Simulation invariants hold: `resetWorld` is between ticks; map loading is I/O on the session thread, never in `stepWorld`.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
