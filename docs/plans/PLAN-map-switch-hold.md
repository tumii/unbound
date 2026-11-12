# PLAN-map-switch-hold: the host announces a map change and holds it for 3 s

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("no message before map change / after successful vote => not really a bug but a missing feature: before changing map, the client should show a "switching map to MAPNAME (MODENAME)""). Developer decision in the planning session: hold the change 3 s with a chat countdown and show it in the poll panel; a client-side loading box comes on top.
Concept sources: none (guidance/ has no row on votes or map changes; `grep -i "vote\|map change"` over guidance/*.csv finds nothing).
Owner of the plan: planner + developer.

Part 1 of 3. Part 2 is `PLAN-map-switch-panel` (the poll panel shows the pending switch; needs this plan merged). Part 3 is `PLAN-map-load-box` (client-side loading box; independent).

## Goal

A map change on a hosted game no longer happens in the tick that decides it.
The host says "switching map to <map> (<mode>) in 3 s" in chat, counts down, and only then rebuilds the world, so nobody is thrown onto a new spawn screen without a word.

## Scope

- In:
  - `GameHost` holds every `ChangeMapCommand` (from `/force map`, `/dev_test_map` and a passed map vote) for `k_map_switch_hold_s` seconds before it becomes visible to `takePendingCommands`.
  - Server chat lines to everyone at the start and at each remaining whole second.
  - A public query for the pending switch (part 2 reads it).
- Out:
  - `/force restart`, `/force mode` and every other command: unchanged, no hold.
  - Local play (`session/local_commands`, no `GameHost`): unchanged, the switch is immediate; part 3 covers its feedback.
  - Any client change, wire change or config key. The hold length is a constant.
  - Cancelling a pending switch by command.

## Current state

Read at `a52f466`.

- `server/server_command.hpp`: `ChangeMapCommand{std::string stem; std::optional<ModeKind> mode;}`, `PendingCommand{from_agent, command}`.
- `server/game_host.cpp`: two places queue commands: `routeChatOrCommand` (line 378, `m_pending_commands.push_back(PendingCommand{from_agent, std::move(*reply->command)})`) and `settleVote` (line 449, a passed vote's proposal). `takePendingCommands()` (line 630) hands the whole vector to the session thread, which runs `session/host_commands.cpp` `executeHostCommand`; its `ChangeMapCommand` arm loads the map and calls `GameHost::changeMap` in the same loop iteration.
- `server/chat_commands.cpp` 133 and 177: the private reply "changing map to <name>" to the sender; line 331: a map vote's question "map <stem> (<mode>)" with `modeName(mode.value_or(context.rules.kind))` (`unbound/game/game_mode.hpp:44`).
- `GameHost::deliverChat(ChatLine{k_server_chat_agent_id, ChatScope::k_all, text})` is the broadcast used for vote lines (`settleVote`, line 447), clamped with `clampLine`; it reaches the listen host's own chat, every joiner with an agent id and the record feed.
- `GameHost::tick` (Doxygen at `game_host.hpp` 490 to 512): after the server tick and after `m_ticks_since_start` advances, the vote verdict is taken once, then per-joiner sends, then snapshots. `m_server.modeRules()` gives the running `ModeRules` (used at line 362).
- `GameHost::changeMap` (line 634) cancels a running vote with "vote cancelled: <question>".
- STATUS "Server, admission, commands" describes commands and votes. No open issue covers this.

## Design

One module, `src/unbound/server`: `game_host.hpp`, `game_host.cpp`. No new dependency edge. Runs on the thread that already calls `poll()` and `tick()`.

- New constant `k_map_switch_hold_s = 3` in `game_host.hpp` (developer decision), the hold in whole seconds; in ticks `k_map_switch_hold_s * 1'000'000'000 / k_physics_tick_ns` (300 at 100 Hz).
- Both queueing sites call one private `queueCommand(PendingCommand)`. A `ChangeMapCommand` becomes the pending switch, replacing an earlier pending one and restarting the hold; any other command is appended to `m_pending_commands` as today.
- On scheduling, broadcast `switching map to <stem> (<mode>) in 3 s`, `<mode>` being `modeName(command.mode.value_or(m_server.modeRules().kind))`, the number being `k_map_switch_hold_s`.
- In `tick()`, right after the vote verdict (so a vote passing in this tick schedules in this tick) and before the per-joiner sends: with `left` the ticks until the due tick, when `left <= 0` the command moves to `m_pending_commands` and the pending switch ends; otherwise, at the first tick where the whole seconds left, `ceil(left / ticks per second)`, is below the last announced number, broadcast `switching map in <n> s` once for that `n`.
- Timeline for a switch scheduled at tick T: line "… in 3 s" at T; "switching map in 2 s" at T + 100; "switching map in 1 s" at T + 200; the command is in `takePendingCommands()` from T + 300.
- The private reply "changing map to <name>" stays. A failed load still reports "failed to load <stem>" to the sender when the command runs.
- `changeMap` (a restart or mode change during the hold) leaves a pending switch pending.

### Public API sketch

```cpp
// server/game_host.hpp

/// \brief Whole seconds GameHost holds a map change after announcing it (developer decision).
inline constexpr int k_map_switch_hold_s = 3;

/// \brief A map change the host has announced and not yet released.
struct PendingMapSwitch {
    std::string map_stem;         ///< the catalogue stem the change loads
    ModeKind mode{};              ///< the mode after the change: the command's, else the running one
    std::int64_t remaining_ns{};  ///< time until the command is released, > 0
};

class GameHost {
public:
    /// \brief The announced map change, or nullopt when none is held.
    /// \detail Set from the moment a ChangeMapCommand is queued (a `/force map` or
    ///   `/dev_test_map` chat command, or a passed map vote) until the tick() that releases it to
    ///   takePendingCommands(). `remaining_ns` is (due tick - ticks since start) *
    ///   k_physics_tick_ns: k_map_switch_hold_s seconds when queued, falling by one tick per
    ///   tick(). `mode` is fixed when the command is queued.
    [[nodiscard]] std::optional<PendingMapSwitch> pendingMapSwitch() const;

    /// \brief (addition to takePendingCommands' Doxygen) A ChangeMapCommand is not returned
    ///   before its hold has run out: it is appended, after every command already waiting, by
    ///   the tick() k_map_switch_hold_s seconds of ticks after it was queued. Every other
    ///   command is returned by the first call after it was queued, as before.

    /// \brief (addition to tick()'s Doxygen) Map switch: after the vote verdict and before the
    ///   per-joiner sends. While a switch is held, with `left` = due tick - ticks since start
    ///   (after this tick's advance) and `n` = ceil(left / ticks per second): `left <= 0`
    ///   releases the command (appended to the pending commands with its original sender) and
    ///   ends the hold; otherwise the first tick at which `n` is below the last announced
    ///   number broadcasts "switching map in <n> s" and announces `n`.
};
```

Class comment, chat line list (next to the vote lines): broadcast with `deliverChat`, `k_server_chat_agent_id`, `ChatScope::k_all`, clamped to `k_max_chat_text_bytes`: `switching map to <stem> (<mode name>) in <k_map_switch_hold_s> s` when a ChangeMapCommand is queued (also when it replaces a held one, whose hold then starts again), then `switching map in <n> s` for each whole second `n` from `k_map_switch_hold_s - 1` down to 1.

### Blast radius

- `//src/unbound/server:game_host`: 42 dependents (sessions, app, tools, tests). One header edit, API additive.
- 2 changed files, 1 module, about 50 coder turns.

### Derived data

None. `docs/KEYS.md`'s chat command list gets a clause on the 3 s hold (orchestrator); STATUS "Server, admission, commands" likewise.

## Acceptance criteria

1. After a `/force map <stem>` chat line that the command parser accepts, `takePendingCommands()` returns no `ChangeMapCommand` for the next 299 calls of `tick()` and returns exactly that command (same stem, mode and sender) after the 300th.
2. The same for a map vote: the hold starts in the tick whose verdict passes; "vote passed: <question>" precedes "switching map to …".
3. The broadcast lines are, in order and once each: `switching map to <stem> (<mode>) in 3 s`, `switching map in 2 s`, `switching map in 1 s`; `<mode>` is the vote's or command's mode name when one is given, else the running mode's.
4. `pendingMapSwitch()` is set from the queueing until the releasing tick, with the stem, the mode of criterion 3 and a `remaining_ns` that falls by `k_physics_tick_ns` per tick from `k_map_switch_hold_s * 1e9`; it is nullopt before and after.
5. A second `ChangeMapCommand` during the hold replaces the first: only the second is ever released, 300 ticks after it was queued, and its "switching map to …" line is broadcast.
6. Every other command (`/force restart`, `/force mode`, bot, kick, spec, team, record, ready) is returned by the next `takePendingCommands()` exactly as before, also while a switch is held.
7. A pending switch survives `changeMap()`.

## Test contract

Through `GameHost` on a `LoopbackLink` (as `net_session_test` does), reading the listen host's own chat and a joiner's chat lines:

- `takePendingCommands`: classes "no map command", "map command inside its hold", "map command at its release tick", "map command replaced during the hold", "other command while a switch is held". Boundaries: tick 299 (absent) and tick 300 (present) after queueing; state the count from `k_map_switch_hold_s` and the tick rate, not as a literal.
- Chat lines: text and order as criterion 3, each exactly once, for a command with a mode and without one; the mode name is the game table's (`modeName`), not a literal list.
- `pendingMapSwitch`: presence, fields, `remaining_ns` monotone and one tick per tick.
- Vote path: verdict tick equals scheduling tick.
- Smoke: host plus one joined client; `/vote <map>` passes; the joiner receives the three lines and its map-change Welcome only after the hold.

Do not test: the hold's length as a literal beyond the constant, private members, the wording of unrelated chat lines.

## Playtest steps

- P-NET-39 Listen host plus one joiner. (a) `/force map <other map>` on the host. Correct: both see "switching map to <map> (<mode>) in 3 s", then "… in 2 s", "… in 1 s" in chat, play goes on for 3 s, then both land on the new map's spawn screen. Wrong: an instant switch, a missing line, the countdown continuing after the switch. (b) The joiner calls `/vote <map> ctf`, the host votes yes: "vote passed" then the same countdown naming ctf. (c) During a countdown `/force map <third map>`: the countdown starts again for the third map and only that one loads.

## Sequencing

1. `game_host.hpp`: constant, `PendingMapSwitch`, `pendingMapSwitch()`, the private member and `queueCommand`, Doxygen. `game_host.cpp`: `queueCommand` used at both queueing sites, the scheduling line, `pendingMapSwitch()`.
2. `game_host.cpp`: the `tick()` step (countdown lines, release).

Step 1 alone would hold a map command forever, so 1 and 2 land in one commit or 2 directly after 1; the tree builds after each. Can run in parallel with `PLAN-loadout-repick-held`, `PLAN-map-load-box` and `PLAN-tutorial-wall-ride`. `PLAN-map-switch-panel` follows it.

## Out of scope / follow-ups

- Part 2 `PLAN-map-switch-panel`, part 3 `PLAN-map-load-box`.
- A command to cancel a held switch; a configurable hold.
- Joiners without an agent id get no chat (existing `deliverChat` rule), so a freshly connected, bodiless joiner misses the countdown.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source (developer decision, tick rate), criteria recomputed: 3 s at 100 Hz is 300 ticks; lines at T, T + 100, T + 200; release at T + 300.
- [x] "Current state" cited from code read for this plan.
- [x] No geometric premise; derived data listed.
- [x] P-NET-39 is free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched (`stepWorld` not involved; the hold counts ticks, no wall clock).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
