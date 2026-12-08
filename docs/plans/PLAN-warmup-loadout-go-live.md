# PLAN-warmup-loadout-go-live: the go-live respawn uses the loadout picked during warmup

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-02.md, bullet 1: "respawn after ready/warmup in default loadout instead of selected"
Concept sources: none. This is a spawn-flow defect; no concept row or deviation file names the go-live respawn.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Decisions are the planner's, recorded here; the developer was unattended (orchestrator relay, 12-08):
- The "selected" loadout is the last one the player picked (`FunnelState::pending_loadout`).
- The server learns it through the existing reserve-only spawn request. No wire change.

## Goal

When warmup ends (ready or the warmup clock), the host gives every body a fresh one. Today that respawn rebuilds the body's own loadout. A loadout the player picked while alive in warmup only waits for "the next spawn", and the go-live respawn ignores it. So the player starts the live match in the old loadout (the default one, when they spawned straight away). After this plan, the go-live body is the loadout the player picked.

## Scope

- In:
  1. **Client: send the pick to the server.** A loadout pick taken while the local body is alive is sent to the server at once as a reserve-only spawn request. Alive means: armor > 0, not spawn-held, and no respawn awaited. The request is built at the remembered spawn spot with the picked loadout. The body is left alone.
  2. **Server: use the request's loadout at go-live.** `GameHost`'s go-live respawn builds each body from the agent's last spawn request's loadout (joiner or listen-host ego) when there is one. Fallbacks:
     - no request (bots): the current body's loadout, as today;
     - the request's suit is refused by `spawnRefusalFor`: the current body's loadout;
     - that is refused too: the agent keeps its body, as today.
- Out:
  - Round-based intermission → live, shootout fighters (they already use the request's loadout through `spawnPromoted`), duel promotions, local (non-hosted) play: unchanged.
  - Any server chat line for the fallback (the client already refuses an over-cap pick with a notice, `chooseSavedLoadout`).
  - The other five bullets of `playtest-findings-12-02.md` (separate plans).
  - Any change to `SpawnRequestData`, `RespawnRequest`, `publishRespawn`, `chooseLoadout`'s return value or `loadout_repick_pending`.

## Current state

All read at 241c2d8.

### Server

- `src/unbound/server/game_host.cpp:253` `GameHost::respawnForLive()` runs on the tick that moves the match from `k_warmup` to `k_live`, in every mode but shootout (`game_host.cpp:1659`). For each agent with a body, in world order:
  - it builds `Loadout const loadout{found->spawn.suit_type, found->spawn.loadout.weapons}` (line 262), the body's own;
  - it takes `request` = `m_local_last_spawn_request` for `k_ego_agent_id`, `joiner->last_spawn_request` for a joiner, else nullopt (lines 264-267), and uses the request only for the position hint and the facing;
  - `continue`s when `m_server.spawnRefusalFor(id, teamOf(id), loadout.suit)` refuses (line 277), so the agent keeps its body;
  - else it sets the marker (suit `loadout.suit`), calls `resetAgent(id, m_spawn_factory(loadout, x, y))`, and sends a joiner a Welcome.
- The contract is `GameHost::tick()`'s "Go-live respawn" `\detail` (`game_host.hpp:699-711`): "the spawn factory's body for its current body's suit and weapons (Loadout{suit_type, loadout.weapons})". `docs/status/modes.md` says "the same loadout".
- Both stored requests are recorded for every request, reserve-only included, and their loadouts are valid:
  - **Joiner.** `joiner->last_spawn_request = request` (`game_host.cpp:1141`), after `sanitizeLoadout` repaired an invalid loadout (1135-1137).
  - **Ego.** `respawnLocal` records `m_local_last_spawn_request = SpawnRequestData{Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons}, x, y, dir, reserve_only}` (`game_host.cpp:893`). Its loadout comes from the host's own spawn factory body. `host_session.cpp:256-272` forwards every `RespawnRequest`, reserve-only included, to `respawnLocal`.
- **What a reserve-only request does.** For a joiner with an id it updates the reservation and broadcasts the spawn marker with `request.loadout.suit`. It skips the refusal check, builds no body and sends no Welcome (`game_host.cpp:1159-1179`). The ego's reserve-only `respawnLocal` likewise records the reservation and keeps the body (`game_host.hpp:334-346`).
- `spawnRefusal`'s suit cap excludes the requester's own body (`rules/spawn_gate.hpp:37-44`). So an agent re-spawning in its own suit is never refused for the cap.
- `spawnPromoted` (`game_host.cpp:199-251`) already builds from `request->loadout`. Shootout fighters and ladder promotions get the picked loadout today.

### Client

- `shell/funnel.cpp:187` `chooseLoadout`:
  - on a taken pick it sets `pending_loadout`, `pending_loadout_index` and `++loadout_picks`, then `ui::confirmLoadout`;
  - it sets `death.loadout_repick_pending` only when `spawnHeld(view.local) || death.awaiting_respawn` (line 199).
  - A pick while alive and unheld is sent nowhere. It waits for the next published spawn.
  - Callers: `funnel.cpp:337` (loadout screen), `funnel.cpp:347` and `shell.cpp:446` (`chooseSavedLoadout`), and `shell.cpp:422` (keypad row).
- `shell/death.cpp:283-293` `updateDeath` consumes `loadout_repick_pending`. It uses the locals `spawn_held`, `respawn_awaited`, `watching`, `session` and `local` (`death.cpp:210-216`). `forgetSpawnPicks` clears the flag (`death.cpp:117`).
- `shell/funnel_state.cpp:55` `publishRespawn`:
  - it already sends a reserve-only request in map-edit mode (`M` while alive) and in a tutorial;
  - before that it gates on `ui::canRequestSpawn` and `acceptSpawnPick`, and it sets `remembered_spawn`;
  - the request carries `initial_state = context.make_body(*context.map, x, y, pending_loadout, context.respawn_hold)` and `loadout = pending_loadout`.
- `Slice` has `origin` and `direction`; `remembered_spawn` is `std::optional<Slice>` (`funnel_state.hpp:70`).
- `//src/unbound/shell:death` already depends on `:funnel_state` (`shell/BUILD.bazel:809-829`).

No issue file covers this defect.

## Design

Two modules, no new dependency edge, no wire or snapshot change.

### Server (`server/game_host.cpp`, `game_host.hpp` Doxygen only)

In `respawnForLive`, replace line 262's single loadout with a choice. The rest of the loop is unchanged.

```
Loadout const current{found->spawn.suit_type, found->spawn.loadout.weapons};
(request lookup as today)
Loadout loadout = request ? request->loadout : current;
if (request && m_server.spawnRefusalFor(id, teamOf(id), loadout.suit)) loadout = current;
if (m_server.spawnRefusalFor(id, teamOf(id), loadout.suit)) continue;   // as today
```

The marker's suit and the factory call already read `loadout`. The request's loadout is valid by construction, so no further validation is needed: a joiner's is sanitized on receipt, and the ego's comes from the factory.

### Client (`shell/death.hpp/.cpp`, `shell/funnel.hpp/.cpp`, `shell/funnel_state.hpp/.cpp`)

- **New field.** `DeathState::loadout_reservation_pending` (bool), next to `loadout_repick_pending`.
- **Where it is set.** `chooseLoadout`, on a taken pick:

  ```
  if (spawnHeld(view.local) || death.awaiting_respawn) repick = true;                    // unchanged
  else if (view.local.has_body && view.local.state.live.vitals.armor > 0) reservation = true;
  ```

  So the two flags are never both set by one pick. This covers all four call sites, because they all go through `chooseLoadout`.
- **Where it is consumed.** `updateDeath`, right after the repick block (`death.cpp:293`). The flag is cleared. The reservation is published only when all of these hold:
  - not in a tutorial and not watching;
  - `local.has_body` and `local.state.live.vitals.armor > 0`;
  - `!spawn_held` and `!respawn_awaited`.

  Then `publishLoadoutReservation(funnel, in, context, ids, requests)` runs. The death module notes nothing (`noteRespawnPublished` is not called) and changes no screen.
- **New function** in `funnel_state.hpp/.cpp`: `publishLoadoutReservation` (sketch below).
  - Unlike `publishRespawn`, it does not run `acceptSpawnPick`, because the spot was accepted when it was remembered. The server re-places it with `selectSpawn` anyway, and a client refusal would lose the loadout silently.
  - It does not touch `remembered_spawn`, `published_spawn`, `map_edit_mode` or `app_mode`.
- **Clearing.** `forgetSpawnPicks` clears `loadout_reservation_pending` with the other pending flags.

### Downstream effect

The broadcast spawn marker of an alive player now shows the suit of the picked loadout as soon as the pick is made. This is the same as an `M` re-pick today. Accepted: the marker announces the next spawn.

### Public API sketch

```cpp
// shell/death.hpp, in DeathState, after loadout_repick_pending:
    /// A loadout pick while the body was alive (armor above 0, not spawn-held, no respawn
    /// awaited): this frame's updateDeath tells the server through a reserve-only request at the
    /// remembered spot, so the go-live respawn builds the picked loadout.
    bool loadout_reservation_pending = false;
```

`forgetSpawnPicks` `\brief`: add `loadout_reservation_pending` to the list of fields set false in `death`.

`DeathState`'s struct comment, in the list of fields the funnel writes into DeathState: add "loadout_reservation_pending (a loadout pick while the body is alive)".

`updateDeath` `\detail`, after the sentence on `loadout_repick_pending` ("... otherwise nothing is published."), insert:

```
///   A loadout_reservation_pending is consumed here too, after the re-pick, the frame the pick
///   was made, whatever screen is up: it is cleared, and when not in a tutorial, not watching,
///   view.local has a body with armor above 0, and neither spawnHeld(view.local) nor
///   state.awaiting_respawn held when this call began, publishLoadoutReservation runs (nothing
///   is noted with the death module: awaiting_respawn, automatic_respawn_in_flight, app_mode and
///   map_edit_mode are untouched); otherwise nothing is published.
```

In the ordered list, after "- A pending loadout re-pick clears ...", add:

```
///   - A pending loadout reservation clears the frame the pick was made and, as described above,
///     sends a live body's new loadout to the server as a reserve-only request.
```

```cpp
// shell/funnel.hpp, chooseLoadout \detail, replacing its last clause:
/// \detail Sets pending_loadout and pending_loadout_index, adds one to loadout_picks, confirms the
///   funnel's loadout step (ui::confirmLoadout, a no-op before a team pick or while watching),
///   and sets death.loadout_repick_pending when spawnHeld(view.local) or death.awaiting_respawn;
///   otherwise, when view.local has a body with armor above 0, sets
///   death.loadout_reservation_pending. A refused pick sets neither.
bool chooseLoadout(FunnelState& state, DeathState& death, SessionView const& view,
                   std::optional<int> index, Loadout const& loadout);

// shell/funnel_state.hpp, after publishRespawn:
/// \brief Tells the server the loadout the next spawn uses without touching the body: issues one
///   reserve-only RespawnRequest at the remembered spot; returns whether one was issued.
/// \pre `in.view`, `in.session`, `context.map` and `context.make_body` are non-null.
/// \detail Nothing happens (false) when ui::canRequestSpawn refuses the funnel or no spot is
///   remembered. Otherwise, with s = *remembered_spawn, the request has reserve_only true,
///   hold_until_release false, direction s.direction, loadout pending_loadout and initial_state
///   context.make_body(*context.map, s.origin.x, s.origin.y, pending_loadout,
///   context.respawn_hold); its slice is left default. No spawn-pick check runs (the server
///   places the spot), and remembered_spawn, published_spawn, map_edit_mode and every other
///   funnel field are unchanged. The server records the request as the player's last spawn
///   request and moves its spawn marker; the body stays as it is.
[[nodiscard]] bool publishLoadoutReservation(FunnelState const& state, FrameInputs const& in,
                                             FunnelContext const& context, RequestState& ids,
                                             ShellRequests& requests);
```

```cpp
// server/game_host.hpp, GameHost::tick(), the "Go-live respawn" \detail, replacing
// "the spawn factory's body for its current body's suit and weapons (Loadout{suit_type,
// loadout.weapons})":
///   the spawn factory's body for the agent's last spawn request's loadout (the ego's last
///   respawnLocal, a joiner's last k_spawn_request, reserve-only ones included) when it has one
///   and spawnRefusalFor does not refuse that loadout's suit, else for its current body's suit
///   and weapons (Loadout{suit_type, loadout.weapons}); bots have no request,
```

The sentence "An agent whose spawn spawnRefusalFor refuses keeps its body and is sent nothing" stays. It now applies when the current body's loadout is refused as well.

### Blast radius

| changed header | target | rdeps (of 1822) |
|---|---|---|
| `server/game_host.hpp` (Doxygen only) | `//src/unbound/server:game_host` | 59 |
| `shell/funnel_state.hpp` | `//src/unbound/shell:funnel_state` | 18 |
| `shell/death.hpp` | `//src/unbound/shell:death` | 17 |
| `shell/funnel.hpp` (Doxygen only) | `//src/unbound/shell:funnel` | 15 |

No widely shared header is touched. Size: 8 source files in 2 modules, no BUILD change; about 40–60 coder turns.

### Derived data

None, checked:
- no kernel or snapshot change (`GameHost` and the shell are outside the sim);
- no wire format change (`SpawnRequestData` unchanged);
- no config key or binding change.

The docs the orchestrator updates at merge:
- `docs/status/modes.md`, "respawns every body in its spawn hold: the same loadout" becomes "the loadout of its last spawn request";
- `docs/KEYS.md` line 54 ("Pick saved loadout 1..9 for the next spawn") stays true.

## Acceptance criteria

1. **Go-live uses the picked loadout.** `game_host.cpp` `respawnForLive`: an agent with a last spawn request whose suit `spawnRefusalFor` accepts is rebuilt from `request->loadout`. Otherwise it is rebuilt from its current body's loadout, and when that is refused it keeps its body. Bots (no request) behave as before.
2. **Header contract.** `game_host.hpp`'s go-live `\detail` states the rule of criterion 1, word for word as in the sketch.
3. **Client flags.** `chooseLoadout` sets `loadout_reservation_pending` exactly when a taken pick finds the local body with armor > 0, not spawn-held and no respawn awaited; `loadout_repick_pending` keeps today's rule.
4. **Client publish.** `updateDeath` consumes `loadout_reservation_pending` as the sketch says, through `publishLoadoutReservation`. The request it issues has `reserve_only == true` and `loadout == pending_loadout`, at the remembered spot. `forgetSpawnPicks` clears the flag.
5. **Existing tests pass unchanged.** `funnel_test`, `death_test` and `game_host_test` pass. None of today's assertions on `loadout_repick_pending` changes.
6. **Merge gates.** `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests come from the headers above. Use the existing go-live fixtures in `game_host_test.cc` (`goLiveFactory`, `runToGoLive`, `ContinuousGoLive`) and the funnel and death fixtures.

### `GameHost` go-live respawn

Mode tdm or ctf (not shootout, not roam).

- **Joiner, reserve-only pick.** The joiner spawns with loadout A (a non-reserve-only `k_spawn_request`), then sends a reserve-only `k_spawn_request` with loadout B (another suit) while alive. After go-live its body's `spawn.suit_type` and `spawn.loadout.weapons` are B's as the factory builds them, and its Welcome arrives once.
- **Joiner, same suit.** Same as above with B of the same suit and other weapons: the weapons are B's.
- **Ego.** `respawnLocal(spawn with loadout B, dir, /*reserve_only=*/true)` while alive in A: after go-live the ego is B.
- **Bot.** A bot (no request) keeps its body's suit and weapons.
- **Cap fallback.** The team's cap for B's suit is already taken by other bodies, so `spawnRefusalFor` refuses B. The requester is still respawned (fresh hold), in A.
- **Smoke (end to end over the loopback link).** One joiner plus the ego in warmup. Both pick a second loadout while alive, through their spawn-request paths. Both `/ready`. On the go-live tick both bodies carry the picked suit, both are in the spawn hold, and the joiner was welcomed once.

### `chooseLoadout`

| local body | taken pick | refused pick (suit over cap) |
|---|---|---|
| alive (armor > 0), unheld, no respawn awaited | `loadout_reservation_pending` true, repick false | neither flag changes |
| spawn-held | repick true, reservation false | neither flag changes |
| `awaiting_respawn` true | repick true, reservation false | neither flag changes |
| no body | neither flag | neither flag changes |
| body with armor 0 | neither flag | neither flag changes |

### `publishLoadoutReservation`

- `canRequestSpawn` false: returns false and issues nothing.
- No remembered spot: returns false and issues nothing.
- Otherwise: returns true and issues exactly one `RespawnRequest` with `reserve_only` true, `hold_until_release` false, `loadout == pending_loadout`, `direction == remembered_spawn->direction`, and `initial_state` at the remembered origin's x/y with `pending_loadout`'s suit.
- After the call, `remembered_spawn`, `published_spawn` and `map_edit_mode` equal their values before.

### `updateDeath`

With `loadout_reservation_pending` set:
- An alive, unheld body, not awaited, a remembered spot, not tutorial, not watching: one reserve-only request is issued. The flag clears. `awaiting_respawn`, `automatic_respawn_in_flight` and `app_mode` are unchanged.
- In a tutorial, while watching, without a remembered spot, with a held body, with `awaiting_respawn`, without a body: no request is issued, and the flag still clears.

### `forgetSpawnPicks`

It clears `loadout_reservation_pending`.

### Do not test

- the spawn hold length or spawn positions beyond "at `selectSpawn` of the request's spot" (today's go-live tests already cover placement);
- marker pixels;
- the order of the two pending-flag blocks inside `updateDeath` beyond "same frame".

## Playtest steps

**P-MOD-91. Warmup loadout carries into the live match.** Run `./play --host` plus one `./play --connect 127.0.0.1`. The server config has `game_mode = ctf`, map `drop` and the default `warmup_s` (warmup waits for `/ready` while humans are present).

1. On both clients, spawn in warmup with saved loadout 1.
2. While alive, press Keypad 3 (a loadout of another suit) on the host and Keypad 2 on the joiner. Do not die or press M.
3. Both type `/ready` and wait for the countdown.

- **Correct:** at go-live each player respawns in the spawn hold in the suit and weapons of the loadout they picked: host loadout 3, joiner loadout 2. The other player sees the same suits.
- **Wrong:** a go-live body in loadout 1, or a body that changes loadout before go-live (the pick must not respawn a live warmup body).
- **Over-corrected:** a second respawn right after go-live, or a respawn at the moment of the pick.

Repeat once to test the cap fallback:
- Server config `suit_cap_heavy = 1` (one third: `suitCap(1, 2)` = 1 heavy on a two-player team).
- Host and joiner both on one team, both spawned light, both pick a heavy loadout while alive.

Correct: one goes live as heavy, the other goes live light in its old loadout, and neither is left without a body.

## Sequencing

1. **Server.** Change `respawnForLive` in `game_host.cpp` and the go-live `\detail` in `game_host.hpp`. Builds and passes alone: today every stored request's loadout equals the body's, except after an `M` re-pick.
2. **Client function.** Add `publishLoadoutReservation` to `funnel_state.hpp/.cpp`. Builds alone, because nothing calls it yet.
3. **Client wiring.** In one commit:
   - add `DeathState::loadout_reservation_pending` and its comment lines in `death.hpp`;
   - clear it in `forgetSpawnPicks`;
   - consume it in `updateDeath` (`death.cpp`, after line 293);
   - set it in `chooseLoadout` (`funnel.cpp`), with the `funnel.hpp` Doxygen.

Steps 1 and 2–3 touch disjoint files and may be done in either order. The plan's files are disjoint from every other plan in `docs/plans/` today.

## Out of scope / follow-ups

- The rest of `docs/backlog/playtest-findings-12-02.md`:
  - spectator HUD players from in-game;
  - the rabbit flag after reset;
  - the vote GUI after a map change;
  - the chaingun sound.
- The rail minimap bullet of that file has landed (`overview/beams.hpp` `roundBeams`).
- For the developer: `docs/backlog/fix-bug-flag-grabable-throug-floor.md` is implemented by `PLAN-flag-touch-line` (merge f699a55, `physics/flag_line.hpp` `flagLineClear`). The draft can be deleted, unless the raindance_t1 route still grabs through the floor on current `main`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new numbers).
- [x] Every "Current state" claim is cited from code read at 241c2d8.
- [x] No geometric premise; no probe needed. Derived data: none.
- [x] P-MOD-91 is free (last is P-MOD-90); no issue ID named; no "with tests" in coder steps.
- [x] No new dependency edge (`shell:death` → `shell:funnel_state` exists).
- [x] Blast radius filled in; no shared header; 8 files, 2 modules.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover both "In" lines.
- [x] Open questions empty.
