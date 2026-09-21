# PLAN-prenet-identity-and-blast: stats survive a rejoin, the scoreboard remembers names, remote blasts keep their payload colour

Status: ready
High pair: no
Backlog source: docs/backlog/minor-fixes-before-net-test.md (items 5, 6, 7 of 7; items 1-4 are PLAN-prenet-visual-fixes)
Concept sources: none. `csvs/` has no row on scoreboard identity or blast colour; the colour rule is PLAN-night2-color-redesign's landed "payload determines the grenade/mine color" (`world/projectile_palette.hpp`), the identity rule is STATUS "Stable per-player uid from config".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft lines covered, verbatim:

> * gren launcher explosion is red tinted instead of orange?
> * reconnecting player does NOT keep his stats (should be mapped via unique id)
> * bots (and unconnected players) are shown as agent # on the scoreboard -> should remember name -> can be shown greyed out if they are not on the server (between active players and sum)

## Goal

The first internet test must not show three avoidable defects: a player who quits and rejoins starts at zero, the scoreboard fills with "agent 7" rows, and on a joined client every grenade-kind blast is red whatever was fired. All three are server/wire identity gaps; the developer chose a host-owned fix (2026-09-21) so every client, including a late joiner, sees the same names.

## Scope

- In:
  1. A rejoin with the same `player_uid` ends up with ONE scoreboard row holding the old and new totals, whether it arrives after or BEFORE the old connection timed out.
  2. The server owns a display name and a presence flag per stats row; both ride `k_stats`. Bots are named server-side. Rows whose agent left are drawn grey, inside their team block, after the present rows and before the total row.
  3. `ExplosionEvent` and the reliable `k_explosion` net event carry the blast's `GrenadePayload`; `RemoteExplosionFeed` sets it, so a joined client draws a kinetic launcher/thumper blast orange and a shock blast cyan, like host and local play already do.
- Out (non-goals and follow-ups):
  - Authentication of uids (STATUS: a central identity service is the mid-term fix).
  - Bounding `m_stats` for a long-lived dedicated server (ISSUES "never pruned"): this plan removes the uid archive and one source of growth, not the general problem.
  - Payload on `FireEvent`/remote projectile reconstruction (a remote player's thrown grenade BODY colour); note it in ISSUES if the playtest shows it wrong.
  - Hiding bots from the scoreboard; roster (`k_roster`) changes; chat/event-feed naming (they keep `nameFor`'s chain, which now rarely falls through).
  - No back-compat decoders (GUIDELINES: nothing is released; both ends are always the same build).

## Current state

- **Rejoin.** `GameServer::setAgentUid` adopts a row from `m_uid_archive`, which only `removeAgent` fills. There is no leave message: a quit client is removed by `GameHost`'s timeout (`k_client_timeout_ticks = 500`, 5 s). A rejoin inside those 5 s is a new peer -> new `Joiner` -> `addAgent(uid)` while the archive is still empty -> fresh row; the old body's row is archived seconds later and never adopted. Also, adoption copies the row but never erases the old agent id's `m_stats` entry, so even a slow rejoin leaves a stale duplicate. Pinned today by `GameServerTest.ReconnectWithSameUidResumesArchivedStatsWhileADifferentUidStartsFresh`.
- **Names.** `ui/session_derivations.cpp` `nameFor`: roster -> live bot's `bot_<suit>` -> client-local `bot_suit_memory` (`app/main.cpp`) -> `"agent <id>"`. `GameHost::roster()` lists only connected joiners, so every departed human, and every bot a client never saw alive, is "agent N". Rows come from `GameHost::scores()` (`ScoreEntryData`, `k_stats`) for host and client, and from `scoresFromServer` (`app/session.cpp`) for local play; all three build `PlayerScore` (`render/session_types.hpp`), then `ui::scoreRowsFrom` -> `ScoreRow` (`render/view_state.hpp`) -> `ui::layoutScoreboard` -> drawn in `render/hud_common.cpp`. `layoutScoreboard` keeps input order inside a block, and input order is `ui::scoreRowBefore`.
- **Blast colour.** Both renderers colour a blast with `colorForProjectile(explosion.source_projectile_kind, explosion.payload)`. `world_step.cpp` sets `Explosion::payload` correctly. A joined client never shows the sim's explosions: `RemoteExplosionFeed::ingest` builds each `Explosion` from a `NetGameEvent`, which has no payload, so `payload` stays at its default `k_explosive` (red). `ExplosionEvent` (`physics/events.hpp`) lacks the field too; `toNetEvents` (`net/reliable_events.cpp`) maps one to the other.

## Design

Dependency direction unchanged: `physics:types` <- `net` <- `server`/`client`; `ui` and `render` read plain data. No new edge.

### A. Blast payload

- `physics/events.hpp`: `ExplosionEvent` gains `GrenadePayload payload = GrenadePayload::k_explosive;` (include `physics/grenade.hpp`, already a `:types` data header that `explosion.hpp` includes). Both `world_step.cpp` sites that push an `ExplosionEvent` copy `explosion.payload`.
- `net/reliable_events.hpp`: `NetGameEvent` gains the same field, default `k_explosive`. `toNetEvents` copies it for explosions; fire and despawn events leave the default. `encodeEvents` writes it as one `u8` per event, after the existing fields (uniform record size for all kinds); `decodeEvents` treats a byte that is not a `GrenadePayload` as malformed input, with the function's existing malformed outcome (empty result).
- `client/remote_explosion_feed.cpp`: `explosion.payload = e.payload`.

### B. Server-owned name and presence

- New leaf `physics/bot_name.hpp` (`:types`, deps `suit.hpp` only): `botDisplayName(SuitType)`. `ui/session_derivations.cpp`'s private `botName` and `app/main.cpp`'s copy are replaced by it (one source, GUIDELINES "Data, one source of truth").
- `GameServer` keeps `m_names` (agent id -> string) and `m_departed` (set of ids). `addAgent` stores `botDisplayName(initial.suit_type)` as the default name, so anything nobody names is a bot. `setAgentName` overrides it. `removeAgent` inserts into `m_departed` and KEEPS `m_names[id]`, `m_stats[id]` and the team assignment (`m_teams[id]`: verify `removeAgent` does not erase it today; if it does, stop, because `teamPopulation` counts bodies and the queue, not `m_teams`). `resetWorld` clears `m_stats` as today and additionally drops names and departed marks of departed ids; names of present ids survive.
- Who names: `GameHost` calls `m_server.setAgentName(id, identity.name)` at both places it pairs an identity with an id (first spawn in `k_spawn_request`, late `k_player_info`) and in `setLocalIdentity` for `k_ego_agent_id`. `app/session.cpp`'s local thread calls `server.setAgentName(k_ego_agent_id, identity.name)` once after the ego is added. An empty name is ignored (the default stays).
- Wire: `ScoreEntryData` gains `std::string name` and `bool present = true`, appended per row in `encodeStats` as `u8 present`, `u8 name_len`, `name_len` bytes. `decodeStats` throws `std::runtime_error` on `name_len > k_max_player_name_bytes`, on `present > 1` and on truncation, like its other errors. `GameHost::scores()` fills both from the server; the name is truncated to `k_max_player_name_bytes` on encode side by `scores()` (byte truncation; names are already sanitised to that limit on `k_player_info` decode, bot names are shorter).
- `PlayerScore` gains `std::string name; bool present = true;` (trailing, so the tutor's aggregate initialiser still compiles). The three builders in `session.cpp` fill them. `ScoreRow` gains `bool present = true`.
- `ui::scoreRowsFrom`: a row's name is `PlayerScore::name` when non-empty, else the old `nameFor` chain. `ScoreRow::present` is copied. `ui::scoreRowBefore` compares `present` first (present rows before absent), then its existing keys. Because `layoutScoreboard` preserves order inside a block, absent rows land after the present rows and before the block's total with no layout change; totals keep including them (a team's sum does not drop when someone leaves).
- Draw: `render/hud_common.cpp` draws a row with `present == false` with every cell in `IM_COL32(120, 120, 120, 255)` (engineering choice: clearly below the HUD's 165 inactive-caption grey, still readable on the board's dark panel). No strike-through, no suffix.
- `app/main.cpp`'s `bot_suit_memory` stays (chat and event feeds still use it).

### C. Rejoin

- `GameServer`: `m_uid_archive` is deleted. `m_uid_owner` (uid -> the agent id that last announced it) replaces it; `m_agent_uid` stays.
- `setAgentUid(new_id, uid)`, uid != 0: let `old = m_uid_owner[uid]` if any and `old != new_id`. If `old` is departed: fold `m_stats[old]` into `m_stats[new_id]`, then erase `old` from `m_stats`, `m_names`, `m_departed`, `m_teams`. If `old` is still present: do nothing yet. Either way `m_uid_owner[uid] = new_id` only when `old` is absent or departed; while `old` is present it stays the owner and `new_id` is recorded only in `m_agent_uid`.
- `removeAgent(id)` with a uid: if another PRESENT agent carries the same uid (scan `m_agent_uid`, at most player-count entries), fold `m_stats[id]` into that agent's row, erase `id`'s row/name/team and do not mark it departed, and make the survivor the uid's owner. Otherwise mark departed as in B (the row waits for a later rejoin).
- Fold (`foldStats`, public free function): every counter adds, `top_speed_mm_s` takes the max.
- `GameHost`: when it learns a joiner's uid (both pairing sites) and another joiner has the same non-zero uid and `ticks_without_traffic >= k_stale_takeover_ticks`, it releases that joiner immediately (`releaseJoiner` + erase, the timeout path's own two calls). `k_stale_takeover_ticks = 100` (1 s at the 100 Hz sim: an engineering choice, far above any jitter or packet gap a live client shows, far below the 500-tick timeout, and shorter than any process restart). A same-uid joiner that is still talking is left alone, so a forged uid cannot kick or rob a connected player; if it later leaves, its row folds into the other one (the accepted UNAUTHENTICATED limit, now stated in `setAgentUid`'s doc).

### Public API sketch

```cpp
// physics/bot_name.hpp
/// \brief The display name of an agent nobody named: "bot_light", "bot_medium", "bot_heavy" for
///   the three suits, "bot" for any other value. The one source for server and clients.
[[nodiscard]] constexpr std::string_view botDisplayName(SuitType suit);
```

```cpp
// physics/events.hpp -- ExplosionEvent
    /// \brief The exploding round's or mine's payload, copied from `Explosion::payload`:
    ///   `k_explosive` for every non-grenade kind. Presentation and remote reconstruction read
    ///   it; nothing in the sim does.
    GrenadePayload payload = GrenadePayload::k_explosive;

// net/reliable_events.hpp -- NetGameEvent
    /// \brief `ExplosionEvent::payload` for a `k_explosion` event; `k_explosive` (unread) for
    ///   every other kind. Round-trips through encodeEvents/decodeEvents for every kind; a byte
    ///   that names no `GrenadePayload` makes the whole batch malformed (decodeEvents' own
    ///   malformed outcome: an empty result).
    GrenadePayload payload = GrenadePayload::k_explosive;
```

`RemoteExplosionFeed::ingest`'s doc gains: "The Explosion's `payload` is the event's."

```cpp
// server/game_server.hpp

/// \brief Adds `from` into `into`: kills, deaths, damage_dealt, damage_taken, captures and
///   returns add; top_speed_mm_s becomes the larger of the two. Pure.
void foldStats(PlayerStats& into, PlayerStats const& from);

/// \brief Sets the display name the scoreboard shows for `agent_id`.
/// \detail An empty `name` is ignored. Unknown ids are accepted (the name waits for the id).
///   Until called, an agent's name is `botDisplayName` of the suit it was added with.
void setAgentName(std::uint64_t agent_id, std::string name);

/// \brief The scoreboard name of `agent_id`: the last non-empty `setAgentName`, else the
///   `botDisplayName` default from `addAgent`, else "" for an id this server never saw.
///   Survives `removeAgent` until the row is folded away (see setAgentUid) or `resetWorld`.
[[nodiscard]] std::string nameOf(std::uint64_t agent_id) const;

/// \brief False exactly for an id that was removed by `removeAgent` and still has a stats row
///   waiting; true for every added, not-removed id, dead or alive, and for an unknown id.
[[nodiscard]] bool isPresent(std::uint64_t agent_id) const;

/// \brief Associates `agent_id` with a stable per-player uid. uid == 0 is a no-op.
/// \detail Let `old` be the agent that last owned this uid. `old` departed: its stats are folded
///   (`foldStats`) into `agent_id`'s row and `old` disappears from `stats()`, `nameOf` ("") and
///   `isPresent` (true) -- one row per player. `old` still present: nothing moves now; when
///   either of the two is later removed, its row folds into the other (see removeAgent). No
///   previous owner, or `old == agent_id`: only the association is recorded. Calling it twice
///   with the same arguments changes nothing the second time. UNAUTHENTICATED: whoever announces
///   a uid inherits that uid's departed row, and a second live claimant inherits the first's
///   row when the first leaves; a connected player's row is never taken while it is present.
void setAgentUid(std::uint64_t agent_id, std::uint64_t uid);

/// \brief Removes `agent_id` from the world.
/// \detail With a uid that another PRESENT agent also carries: this agent's stats fold into
///   that agent's row and this id vanishes from `stats()`. Otherwise the row, name and team
///   stay, `isPresent(agent_id)` turns false, and a later `setAgentUid` with the same uid folds
///   it. Without a uid the row stays as a departed row for the rest of the match. Removing an
///   unknown id is a no-op.
void removeAgent(std::uint64_t agent_id);
```

```cpp
// net/messages.hpp -- ScoreEntryData
    /// \brief The server's `GameServer::nameOf` for this row, at most k_max_player_name_bytes
    ///   bytes; may be empty (the client then derives a name as before).
    std::string name;
    /// \brief `GameServer::isPresent`: false = the agent left, the row is history.
    bool present = true;

/// encodeStats / decodeStats \detail addition: each row ends with `present` (u8, 0 or 1), a u8
///   name length and that many bytes. decodeStats throws std::runtime_error on a length above
///   k_max_player_name_bytes, a `present` byte above 1, or truncation. encodeStats requires
///   \pre every `name.size() <= k_max_player_name_bytes`.
```

```cpp
// ui/session_derivations.hpp -- scoreRowsFrom \detail replaces its naming sentence:
///   A row's name is `PlayerScore::name` when non-empty, else the old chain (roster, live bot,
///   `bot_suit_memory`, "agent <id>"). `ScoreRow::present` is `PlayerScore::present`. Spectator
///   rows are dropped. Sorted by `scoreRowBefore`.

// ui/scoreboard_layout.hpp
/// \brief The scoreboard's row order: present rows before absent ones; within each, score desc,
///   kills desc, damage_dealt desc, name ascending.
[[nodiscard]] inline bool scoreRowBefore(ScoreRow const& a, ScoreRow const& b);
/// layoutScoreboard \detail addition: rows keep their input order inside a block, so with input
///   sorted by `scoreRowBefore` every block lists present rows, then absent rows, then its
///   total; the total aggregates both.
```

`GameHost` (doc additions on the class / `scores()`): "`scores()` rows carry `nameOf` and `isPresent`. When a joiner's uid becomes known and another joiner with the same non-zero uid has sent nothing for `k_stale_takeover_ticks` (public `inline constexpr int`, 100), that joiner is released at once, as if timed out."

## Acceptance criteria

- A client that quits and rejoins with the same uid within 5 s and after 5 s ends, in both cases, with exactly one row for that player whose counters are the sums; no row for the old agent id remains in `GameServer::stats()`.
- Two live joiners with the same uid both keep accumulating; neither is released while it sends traffic.
- `GameServer` has no `m_uid_archive`; `resetWorld`'s doc no longer names it.
- Every `k_stats` row carries a non-empty name for: the host ego with an identity, a named joiner, a bot of each of the three suits, a departed joiner. `present` is false only for departed rows.
- A client that joins AFTER a player left shows that player's real name, grey, below the present rows of its team block and above the total; the total includes it. Same in a teamless (FFA) board and in local play after a bot is removed.
- `botName` exists once (`physics/bot_name.hpp`); `grep -rn '"bot_' src/unbound --include=*.cpp --include=*.hpp` finds no second table outside tests.
- On a joined client a kinetic grenade-kind blast is `payloadHue(kinetic)`, shock is `k_shock_hue`, explosive is red; mortar/disc blasts unchanged (non-grenade kinds ignore payload).
- `bazel test //...` and `scripts/dependency-graph.sh --check` green.

## Test contract

`foldStats`: counters add (including into a zero row and from a zero row); top speed takes the max in both orders.

`GameServer` names/presence: default name per suit equals `botDisplayName(suit)`; `setAgentName` wins; empty name ignored; `setAgentName` on an unknown id does not throw and `nameOf` then returns that name. `isPresent`: true after add, true while dead/pruned from the world (kill an agent, step), false after remove, true for unknown. `nameOf` after remove still the name; `resetWorld` drops a departed id's name and row, keeps a present id's name.

`setAgentUid` / `removeAgent` classes (replace the old archive test; keep its "different uid starts fresh" half):
- remove then re-add same uid -> new row == old totals; old id absent from `stats()`; exactly one row for the player.
- re-add same uid BEFORE removing the old one, both earn stats, then remove the old -> survivor row == sum, old id absent. Mirror: remove the NEW one instead -> old row == sum, new id absent.
- uid 0: remove leaves a departed row; a later uid-0 agent never inherits.
- different uid: never inherits.
- `setAgentUid` twice with the same arguments: no double fold.
- late `setAgentUid` on an agent that already earned stats with `old` departed: result is the sum, not an overwrite.
- team of a departed row is unchanged (`teamOf`).

`encodeStats`/`decodeStats`: round-trip of name (empty, max length, UTF-8 bytes) and both `present` values in a multi-row batch; rejects length over the limit, `present` byte 2, truncation inside the name and before `present`.

`encodeEvents`/`decodeEvents`: payload round-trips for each `GrenadePayload` on a `k_explosion` event and stays default on fire/despawn events in a mixed batch; an out-of-range payload byte yields the documented malformed outcome. `toNetEvents`: an `ExplosionEvent` with each payload maps through. `RemoteExplosionFeed`: ingested explosion's `payload` equals the event's; dedup unchanged.

Sim: one test that a fired kinetic grenade-kind round's `ExplosionEvent::payload` equals the `Explosion::payload` of the same tick, and a non-grenade blast reports `k_explosive`. `replay_test` must stay green untouched (events are not state).

`scoreRowsFrom`: server name wins over a roster name for the same id; empty server name falls back through the old chain (existing tests keep passing with default-constructed `name`); `present` copied. `scoreRowBefore`: an absent row with a higher score sorts after a present row; among absent rows the old order holds. `layoutScoreboard`: with sorted input, per block the absent rows sit between the last present row and the total; totals include absent rows.

Smoke (`net_session_test`, real `GameHost` + `GameClient` over `LoopbackLink`): client A (uid U, name N) joins, earns a stat, goes silent; a second client with uid U joins more than `k_stale_takeover_ticks` but fewer than the timeout ticks later and spawns. Assert: the host's `scores()` has one row named N with A's totals, present; A's old id is gone; a third client's decoded `k_stats` shows the same. Then a client with uid V leaves by timeout: its row is present == false with its name.

Must not be tested: the grey literal, `k_stale_takeover_ticks`' value (use the constant), bot name spellings beyond equality with `botDisplayName`, colours, the order of `stats()`' map, private members.

## Playtest steps

Two machines or two instances with DIFFERENT player configs (two instances sharing one config share a uid; that is the "two live claimants" case, not a rejoin).

1. Host `./play --host` on `cave` with bots; client joins, scores a kill, quits with the window's close button, rejoins within 3 s. Correct: one row with the kill, on both screens. Wrong: a zero row, or two rows. Repeat waiting 10 s before rejoining.
2. While the client is away (>5 s): its row shows its real name in grey, under the present players of its team and above the team total; the total still counts it. Wrong: "agent N", or the row vanishes, or it sorts among present rows.
3. A third client joining during step 2 sees the same grey named row. Bots read `bot_<suit>` for every viewer even if they died before the viewer joined.
4. On the JOINED client: fire the grenade launcher and the thumper at a wall (orange blast), throw a shock grenade (cyan), an explosive grenade (red), fire the mortar (unchanged green-family blast). Compare with the host's screen: identical colours.

## Sequencing

Each step builds and passes alone; one commit each. A (1-3), then B (4-8), then C (9-10); A is independent of B/C.

1. `ExplosionEvent::payload` + both `world_step.cpp` sites + sim test.
2. `NetGameEvent::payload`, `toNetEvents`, codec + tests.
3. `RemoteExplosionFeed` sets it + test.
4. `physics/bot_name.hpp` (+ BUILD, test); switch `ui/session_derivations.cpp` and `app/main.cpp` to it.
5. `GameServer`: `m_names`, `m_departed`, `setAgentName`, `nameOf`, `isPresent`, `resetWorld` rule + tests (uid behaviour untouched in this step).
6. `ScoreEntryData` fields + codec + tests; `GameHost::scores()` fills them; `GameHost`/local `setAgentName` calls.
7. `PlayerScore`/`ScoreRow` fields, the three `session.cpp` builders, `scoreRowsFrom`, `scoreRowBefore`, layout doc + tests.
8. `hud_common.cpp` grey rows.
9. `foldStats`; `GameServer` uid rework (delete `m_uid_archive`, new `setAgentUid`/`removeAgent` rules, docs) + tests replacing the archive test.
10. `GameHost` stale takeover + `k_stale_takeover_ticks` + the `net_session_test` smoke.

## Open questions

None.

## Checks not done

- Not run: no build or test was executed while planning. The rejoin root cause (no leave message + 5 s timeout + archive filled only on removal) is from reading `game_host.cpp`/`game_server.cpp`; the developer's repro ("quit and rejoin, one client") matches it.
- Not verified: whether `removeAgent` erases `m_teams[id]` today (step 5 tells the coder what to do either way), and whether `net_session_test`'s harness can hold one loopback client silent while ticking the host (if not, the smoke drives `GameHost` directly with hand-encoded datagrams from two peer ids, which its public API allows).
- Not verified: the host-side stats cadence against the larger `k_stats` datagram. Worst case adds 34 bytes per row; at 32 rows that is about 1.1 kB on top of today's rows, under a UDP-safe size only if today's batch is. The coder checks `encodeStats`' current size at the player cap and reports if one datagram exceeds 1200 bytes; splitting is then a follow-up, not silent scope.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (100 ticks and the grey are stated engineering choices; 32 bytes is `k_max_player_name_bytes`).
- [x] No new dependency edge violates MAP.md; no include cycle (`bot_name.hpp` is a `:types` leaf; `events.hpp` -> `grenade.hpp` is inside `:types`).
- [x] Simulation invariants hold: `stepWorld` gains one copied field on an output event, no state, no time arithmetic; names/presence/uids live in `GameServer` bookkeeping, never in `WorldState`.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
