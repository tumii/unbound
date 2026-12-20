# PLAN-slice-wars-round-end-bodies: DR-6, every duelist gets a held body at a slice-wars round end

Status: ready
Branch: feature/death-respawn
Pair: normal
Backlog source: the developer's decision in runway `2cc12a6eb` ("Open decisions", now decided), quoted:

> Slice-wars round end: everyone gets a held body at round end (the winner included); goes into DR-5.

The planner split it out of DR-5: it changes server and local-play behaviour, which a Pair-low cleanup must not carry.
Concept sources: none (the runway's D2, "always a body")
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A slice-wars round end takes every duelist's body (`rules/match.hpp`, "Slice-wars reset at front f: RemoveBody for each duelist").
- The loser who died in that tick already gets a held body from the death respawn (D2).
- The winner, and a duelist eliminated earlier in the round, get nothing today. So under D2 they stay bodiless, and the next round, which "starts once every duelist has a body", never starts.

After this plan, every human duelist left bodiless by a round end gets a held body in the same tick, through the same answer as a death respawn. This holds for the listen host, its joiners and local play.

## Scope

- In:
  - a new leaf `src/unbound/server/round_end_respawn.hpp/.cpp` (the shared predicate);
  - `GameHost::tick` (`server/game_host.hpp/.cpp`);
  - local play's physics thread (`session/local_session.hpp` and the `.cpp` holding `runPhysicsThread`);
  - their BUILD deps.
- Out:
  - bots, which get their bodies back as today;
  - duel, whose round end keeps the bodies;
  - the shell: no change. The consequences below follow from DR-3's rules as they stand.
  - shootout waiters (decided: no change on this branch; `main`'s friendly-spectator plan covers them).

## Current state (branch `74f74837f`)

- `rules/match.hpp:276-283`: a ladder round end (a survivor, a draw or the round clock) applies, on slice wars, "the reset at the front moved by sliceWarsFrontAfterRound". A capture (`:273`) and a map-clock end during live (`:292`) also end the round. Each of these emits `k_round_end`, and the reset is "RemoveBody for each duelist in ladder order, ResetFlags, ClearDeployables, owners …, RefillPouches" (`:367-368`). Intermission then waits: "the next round starts once every duelist has a body (else it waits)" (`:335`).
- Only slice wars takes the winner's body. `game_server_test.cc` `SwitchingAwayFromSliceWarsRestoresTheAuthoredOwnersAndDisablesTheHooks` says "an ordinary duel kill afterward keeps the winner's body, unlike slice wars' own round-end reset".
- `GameServer`: `matchEvents()` (`game_server.hpp:810`) holds the last tick's announcements. `isDuelist(id)` (`:641-644`) is true for the first team_count ladder entries of duel and slice wars. `sliceWarsFront()` (`:551-552`) is nullopt outside slice wars or on an invalid layout, where slice wars runs as a duel.
- `GameHost::tick` (`game_host.hpp:1055-1070`), the death respawn: every DeathEvent of the tick whose victim is the ego (once it picked) or a joiner's agent, and that has no body after the step, is answered in this tick:
  - with its last spawn request, the factory's body is placed at selectSpawn with `spawn.hold_until_release` set, through `GameServer::resetAgent`;
  - the spawn marker is updated, and a joiner gets one plain `k_welcome`;
  - the refusals (k_no_spot, k_no_lives, k_suit_full, k_round) go out as `k_respawn_refused`, or as `localRespawnRefusals()` for the ego.
- Local play (`local_session.hpp:56-70`): a tick whose deaths name the ego while it has no body re-serves the last served RespawnRequest with `hold_until_release` forced true. This is skipped in a tutorial and on `k_spectator_team`. Refusals count in `respawn_refusals`.
- Shell (`shell/death.hpp` updateDeath, unchanged by this plan):
  - death edge (a) fires when "last frame's view had a body that was not spawn-held and this frame's is held". So the winner's client runs a death cam down onto its held body, with no death counted.
  - "A body with armor above 0 (spawn-held or not) … leaves a spawn screen for play unless … held". So a duelist eliminated earlier and sitting on the spawn screen stays there, and its next pick re-places the held body.
- `ubd_slice_valley` is the slice-wars map (`docs/status/maps.md`).

## Design

### The shared predicate (new leaf `src/unbound/server/round_end_respawn.hpp`)

```cpp
/// \brief The agents a slice-wars round end left without a body that get a held body this
///   tick: the current duelists (GameServer::isDuelist) with no body after the last tick(), in
///   ladder order (the order MatchState keeps its ladder entries), when the server runs
///   k_slice_wars with a valid layout (sliceWarsFront() has a value) and the last tick()'s
///   matchEvents() hold a k_round_end; empty otherwise.
/// \detail Every slice-wars round end (a survivor, a draw, the round clock, a capture, a
///   map-clock end during live) emits k_round_end in the tick whose reset removes every
///   duelist's body. Bots are included; each caller answers only its humans. "No body" is no
///   agent with that id in state().agents. Pure over the server's public state.
/// \pre Between ticks, after the tick whose round end is asked about.
[[nodiscard]] std::vector<std::uint64_t> roundEndRespawnIds(GameServer const& server);
```

The target is `//src/unbound/server:round_end_respawn`, depending on `:game_server` only. `game_host` and the local session's target add it.

### GameHost::tick

A new `\detail` after "Death respawn":

> Round-end respawn: after the death respawn, each id of roundEndRespawnIds(server) that is the ego (once it has picked: respawnLocal ran) or a joiner's agent, and that has a last spawn request, is answered exactly as the death respawn answers a death. It gets the factory's body at selectSpawn with spawn.hold_until_release set, the spawn marker is updated and a joiner gets one plain k_welcome, with the same refusals and their k_respawn_refused or localRespawnRefusals(). An id without a request is skipped, with no refusal. Bots are never answered. Never fed to the record feed.

The answer is one function shared by both respawns. If the death respawn's answer is inline in `tick()`, the coder moves it into a private member, with no behaviour change, and calls it from both places.

### Local play

`local_session.hpp`'s death-respawn paragraph gains:

> Round-end respawn: right after the death respawn of the same tick, when roundEndRespawnIds(server) names the ego and a request was served before, that request is re-served with `hold_until_release` forced true. The skips (tutorial, `k_spectator_team`) and the refusal counting are the death respawn's. With no served request it is skipped, with no count.

In both places the order is: the death respawn first (the loser), then the round-end respawn. An id the death respawn already re-bodied has a body, so it is no longer named.

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` (runway, at `50a713fc4`): `//src/unbound/server:game_host` has 88, but its header changes in a comment only. The new target is a leaf. The local session's `.cpp` is a leaf. About 7 files, two modules (server, session), 40–70 coder turns.

### Derived data

None: no kernel, wire or snapshot change. `k_welcome` and `k_respawn_refused` already exist.

## Acceptance criteria

- The test-contract cases exist and pass, `bazel test //...` is green, and the smoke stage stays deferred.
- `game_host.hpp` and `local_session.hpp` carry the round-end respawn paragraphs above.
- `//src/unbound/server:round_end_respawn` exists, and `scripts/dependency-graph.sh --check` passes.

## Test contract

- **`roundEndRespawnIds`.** Use a slice-wars `GameServer` on the valid-layout fixture that `game_server_test.cc` uses (`sliceWarsValidMap`, `sliceWarsServer`); the tester may move them into a shared test header.
  - In the tick a duelist's kill ends the round, both duelists are named, in ladder order.
  - The same with a round-clock draw.
  - A tick without `k_round_end` gives empty.
  - Duel rules (and slice wars on an invalid layout) give empty at a round end, since the winner keeps its body.
  - A queued third entrant (not a duelist) is never named.
  - A duelist that already has a body is not named.
- **GameHost** (`ubd_slice_valley` or the fixture, ego and one joiner as duelists, both with spawn requests):
  - After the round-end tick both have bodies with `spawn.hold_until_release` set, each at `selectSpawn`'s answer for its request. The joiner got exactly one `k_welcome` for it.
  - The intermission then ends in the next round's start: the body gate passes.
  - A joiner without a request stays bodiless and gets no `k_respawn_refused`.
  - The loser's death respawn and the round-end respawn never both answer one agent: one `k_welcome` each.
- **Local play** (`LocalSession` through its test harness, as the death-respawn tests in `session/` do):
  - the ego as a slice-wars duelist that wins a round has a held body after the round-end tick;
  - in a tutorial or on `k_spectator_team`, nothing.
- **Smoke:** one slice-wars round end at the host with two humans, through the next round's start.
- Do not test spawn positions as literals, only as `selectSpawn`'s answer.

## Playtest steps

`P-FUNNEL-44` Slice-wars round end: `./play --host` with `game_mode = slice_wars` on `ubd_slice_valley`, plus one `./play --connect` client; both pick a spawn.
- When one kills the other, both screens show the death cam down onto a held body (the winner's too, with no death counted).
- After the intermission both release and the next round runs.
- The front has moved one slice.

## Sequencing

1. `round_end_respawn.hpp/.cpp` and its BUILD target. Commit "Server: the slice-wars round end names its bodiless duelists".
2. `GameHost`: the shared answer (moved out of `tick()` if inline, no behaviour change), the round-end respawn, and the header doc. Commit "Host: a slice-wars round end gives every human duelist a held body".
3. Local play: the round-end respawn in the physics thread, with the header doc. Commit "Local play: the slice-wars round end gives the ego a held body".

## Open questions

None.

## Out of scope / follow-ups

- Bots in slice wars: unchanged; their own respawn brings them back.
- A softer round transition for the winner than the death cam: a presentation question for playtest P-FUNNEL-44.
