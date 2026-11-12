# PLAN-loadout-repick-held: a loadout pick re-spawns a held or pending body

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-11.md ("change loadout flow sometimes feels buggy: when L menu, and clicking SELECT, the spawn request should be updated to take that loadout for its body, even when in spawnhold already, same with M loadout selection and while in spawn hold.")
Concept sources: guidance/unbound - gameplay.csv rows ",loadout (quick/graphical),choose the loadout you are going to spawn in next (either with graphical mouse interface or quick)" and ",spawn-where-you-want,after death choose spawn location inside your spawnzone; you will spawn shortly in chosen loadout". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer.

## Goal

A loadout picked while the own body is still in its spawn hold, or while a spawn request is still under way, is the loadout that body plays with.
Today that holds only on the spawn screen and only for a body waiting for SPAWN NOW; from the L screen and during a timed hold the pick silently applies to the spawn after next, which reads as a bug.

## Scope

- In:
  - A pick in the loadout screen (L, "Select") and a pick in the spawn screen's SELECT LOADOUT panel (M) both re-spawn the body at the remembered spot with the new loadout when the local body is spawn-held (any hold, timed or until release) or a published respawn has not arrived yet.
  - The re-spawned body keeps the hold kind of the body it replaces.
  - `DeathState::loadout_repick_closed_screen` goes away (the screen no longer matters).
- Out:
  - A live, released body: the pick stays "next spawn", unchanged.
  - Tutorial sessions (the director owns the ego's body and loadout): unchanged.
  - A notice text for the L screen's Select, the M key's map-edit rule for a timed hold, the host's acceptance of a spawn request for a released body. See follow-ups.
  - No session, net or server change: every session thread already serves a non-reserve `RespawnRequest` for an existing body.

## Current state

Read at `a52f466`.

- `shell/funnel.cpp` `chooseLoadout` (line 143): sets `pending_loadout`, and `if (heldForRelease(view.local)) death.loadout_repick_pending = true;`. `chooseSavedLoadout` (the M panel row) additionally sets `death.loadout_repick_closed_screen = death.loadout_repick_pending` when the pick closes the spawn screen.
- `applyFunnelPanelActions` (funnel.cpp 284 to 296): `loadout_screen_select` (the L screen's Select, `app/loadout_screen.cpp:455`) calls `chooseLoadout`; `funnel_loadout` (the M panel) calls `chooseSavedLoadout`. It runs before the frame's events and before `updateDeath`.
- `shell/death.cpp` `heldForRelease` (line 70): `has_body && spawn.hold_until_release && spawn_hold_remaining_ns > 0`. A first spawn and the go-live respawn carry a timed hold with `hold_until_release == false`, so they never count.
- `updateDeath` (death.cpp 257 to 267) consumes the flag and publishes the held re-spawn only when `held && funnel.remembered_spawn && from_spawn_screen && !funnel.map_edit_mode`, where `from_spawn_screen` is `app_mode == k_birds_eye_select_spawn || loadout_repick_closed_screen`. The L screen is open in `k_playing`, so its pick never re-spawns.
- `publishHeldRespawn` (death.cpp, anonymous namespace): clears `map_edit_mode`, then `publishRespawn(funnel, screen, in, context, state.had_real_spawn, spot.origin, spot.direction, ids, requests, AfterPick::k_close)`.
- `shell/funnel_state.cpp` `publishRespawn`: builds the body through `context.make_body` with `pending_loadout`; `respawn.hold_until_release = had_real_spawn && !tutorial_active && initial hold > 0`; in a tutorial session or in map-edit mode the request is reserve-only and the result false.
- Sessions: `session/local_session.cpp:393` (`respawnLocalEgo`), `session/host_session.cpp:247` (`host.respawnLocal`, stamping `hold_until_release` from the request), `session/client_session.cpp:1007` (`spawnRequestFor`), and `server/game_host.cpp:1000` (`spawn.spawn.hold_until_release = request.hold_until_release; resetAgent`) all replace an existing body on a non-reserve request. Nothing there changes.
- STATUS "Server, admission, commands" (spawn hold, SPAWN NOW) and "HUD, menus, UI" (join funnel) describe the area. Related open issues, not closed by this plan: `26-09-30-03` (spawn-hold latch in menus), `26-09-30-35` (held re-spawn published without a death or stale), `26-10-03-07` (refused respawn).

## Design

One module, `src/unbound/shell`: `death.hpp`, `death.cpp`, `funnel.hpp`, `funnel.cpp`. No new file, no new dependency edge, no thread, config, key or wire change.

Rule: a loadout pick that `chooseLoadout` accepts marks a re-pick as pending when the body is spawn-held or a respawn is awaited. `updateDeath`, later in the same frame, turns the pending re-pick into one respawn at the remembered spot with the new loadout, wherever the pick was made.

- "Spawn-held" is the new `spawnHeld(local)`: a body whose `spawn_hold_remaining_ns > 0`, whatever `hold_until_release` says. `heldForRelease` stays as it is for SPAWN NOW, the release latch and the screen rules.
- "A respawn is awaited" is `DeathState::awaiting_respawn` (set by `noteRespawnPublished`, cleared by the next live body).
- The hold kind of the new body: `spawnHeld(local) ? local.state.spawn.hold_until_release : state.had_real_spawn`. It is passed as `publishRespawn`'s `had_real_spawn` argument, which already means "ask for hold until release when the body has a hold". A timed hold therefore stays timed and starts again at its full length (the spawn factory stamps it; engineering choice: a pinned, invulnerable body gains nothing from the restart).
- The re-pick ends map-edit mode (the body is replaced, not preserved) and leaves `app_mode` alone, as the held re-spawn does today.
- No re-pick respawn in a tutorial session, without a remembered spot, or while `funnel.join_funnel.watching`.

### Public API sketch

```cpp
// shell/death.hpp

/// \brief Whether the published local body is still in its spawn hold: it exists and
///   local.state.live.vitals.spawn_hold_remaining_ns > 0. hold_until_release is not read, so a
///   timed hold (a first spawn, the go-live respawn) counts as much as one waiting for SPAWN NOW.
/// \detail False without a body and for a hold of exactly 0. heldForRelease(local) implies
///   spawnHeld(local).
[[nodiscard]] bool spawnHeld(LocalPlayerView const& local);

struct DeathState {
    // ... unchanged fields ...
    /// A loadout pick while the body was spawn-held or a respawn was awaited: this frame's
    /// updateDeath re-spawns the body with the new loadout.
    bool loadout_repick_pending = false;
    // loadout_repick_closed_screen is removed.
};

/// \brief (unchanged signature) ... the loadout re-pick ...
/// \detail (replaces the two sentences on the re-pick) A loadout_repick_pending is consumed here,
///   the frame the pick was made, whatever screen is up: it is cleared, and when
///   !in.session->tutorial_active, !funnel.join_funnel.watching, funnel.remembered_spawn is set,
///   and (spawnHeld(view.local) or state.awaiting_respawn as it stood when this call began), it
///   ends map-edit mode and calls publishRespawn at the remembered spot and direction with
///   `had_real_spawn` = (spawnHeld(view.local) ? view.local.state.spawn.hold_until_release
///   : state.had_real_spawn) and AfterPick::k_close; a published one is noted
///   (noteRespawnPublished). app_mode is not changed by the re-pick itself. Otherwise nothing is
///   published. The step keeps its place in the documented order (after the release latch,
///   before "A body sets had_real_spawn").
CameraRequest updateDeath(/* unchanged */);
```

```cpp
// shell/funnel.hpp

/// \brief (unchanged first paragraph)
/// \detail Sets pending_loadout and pending_loadout_index, adds one to loadout_picks, confirms the
///   funnel's loadout step (ui::confirmLoadout, a no-op before a team pick or while watching), and
///   sets death.loadout_repick_pending when spawnHeld(view.local) or death.awaiting_respawn.
bool chooseLoadout(FunnelState& state, DeathState& death, SessionView const& view,
                   std::optional<int> index, Loadout const& loadout);

/// \brief (unchanged up to the screen close) ... the exit nag ends, leaveSpawnPicks and app_mode
///   becomes k_playing. Nothing else is recorded: updateDeath re-spawns a pending re-pick on any
///   screen.
void chooseSavedLoadout(/* unchanged */);
```

`applyFunnelPanelActions`' Doxygen keeps "loadout_screen_select is chooseLoadout with its row and never leaves the screen".
`DeathState`'s struct comment and `funnel.hpp`'s `beginFunnelFrame` comment drop `loadout_repick_closed_screen` from their lists of cross-written fields.

### Blast radius

- `//src/unbound/shell:death`: 15 dependents. `//src/unbound/shell:funnel`: 13 dependents. Neither is a tree-wide header.
- 4 changed files, 1 module, about 40 coder turns.

### Derived data

None: no sim, wire, snapshot, map, hold table or kernel hash is touched. STATUS "Server, admission, commands" gains one clause (orchestrator).

## Acceptance criteria

1. `shell/death.hpp` declares `spawnHeld` with the Doxygen above; `grep -rn loadout_repick_closed_screen src/` finds nothing.
2. With a body in a timed hold (`hold_until_release == false`, hold > 0), a remembered spot and `app_mode == k_playing`, a `loadout_screen_select` action makes that frame's `ShellRequests` carry one `RespawnRequest` that is not reserve-only, whose `loadout` is the picked one, whose spot is the remembered one and whose `hold_until_release` is false.
3. The same with a body waiting for SPAWN NOW (`hold_until_release == true`): the request's `hold_until_release` is true.
4. The same two cases through `funnel_loadout` on the spawn screen, with and without `auto_close_spawn_screen`: one such request each.
5. With no body, `awaiting_respawn` set and `had_real_spawn` false (a first spawn under way), a pick publishes one request with `hold_until_release` false; with `had_real_spawn` true (the death's automatic re-spawn under way) it is true.
6. With a live, released body (hold 0) and nothing awaited, a pick publishes no `RespawnRequest`, from either screen.
7. In a tutorial session, while watching, and without a remembered spot, a pick publishes no `RespawnRequest`.
8. A re-pick made in map-edit mode leaves `funnel.map_edit_mode` false and the request is not reserve-only.
9. Criteria 2 to 5 hold for each suit as the picked loadout's suit (the suit-cap refusal of `chooseLoadout` still returns false and publishes nothing when the cap is full).

## Test contract

`spawnHeld(local)`: classes no body; body with hold 0; body with hold > 0 and `hold_until_release` false; the same with it true. Boundary: a hold of one nanosecond is held, 0 is not. Relation: `heldForRelease` true implies `spawnHeld` true.

`chooseLoadout`: `loadout_repick_pending` after the call is true exactly for (accepted pick) and (`spawnHeld` or `awaiting_respawn`); a refused pick (suit cap) leaves it as it was.

`updateDeath` re-pick step, over the product of {timed hold, hold until release, no body + awaited, live released body} x {`k_playing`, spawn screen} x {remembered spot, none}: whether a non-reserve `RespawnRequest` is issued, its `loadout`, spot and `hold_until_release` as in the criteria; the flag is false after every call; tutorial session and watching issue none.

Smoke: drive `stepShell` (or the funnel and death entry points in its order) through "body arrives in a timed hold, L pick" and "death, held re-spawn arrives, M pick", and read the frame's `ShellRequests`.

Do not test: the notice text, hold durations, the session threads' handling of the request (covered where they live), private helpers of `death.cpp`.

## Playtest steps

- P-FUNNEL-17 Hosted game, `respawn_delay_s = 5`, two saved loadouts of different suits. (a) First spawn: during the 5 s hold press L, Select the other loadout, close. Correct: the body is replaced at once at the same spot in the other suit and its hold starts again; it releases by itself. Wrong: the old suit plays. (b) Die, wait in the held body for SPAWN NOW, press L, Select: correct: the held body changes suit and still waits for SPAWN NOW. (c) The same two through M and the SELECT LOADOUT panel. (d) Alive and released, L, Select: correct: nothing happens until the next death. Repeat (a) and (b) as a joiner and in local play.

## Sequencing

1. `death.hpp` / `death.cpp`: add `spawnHeld`; rewrite the re-pick step of `updateDeath` to the rule above, still reading `loadout_repick_closed_screen` nowhere; keep the field declared so `funnel.cpp` builds.
2. `funnel.hpp` / `funnel.cpp`: `chooseLoadout` sets the flag by the new condition; `chooseSavedLoadout` stops writing `loadout_repick_closed_screen`.
3. Remove `loadout_repick_closed_screen` from `DeathState` and from the two cross-write comments.

Each step builds. Disjoint from every other open plan except `PLAN-map-load-box` (no shared file).

## Out of scope / follow-ups

- The L screen's Select shows no "Loadout X selected" notice; the M panel does.
- M pressed during a timed hold opens the spawn screen in map-edit mode (a spot pick only reserves), because `mapKeyReopen` is fed `has_body && !heldForRelease`. Whether a spot pick during a timed hold should move the held body is undecided.
- The host honours a non-reserve `k_spawn_request` for a released, living body (`game_host.cpp` about line 1000): a free reset for a modified client. Worth an issue.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data is listed (none).
- [x] P-FUNNEL-17 is free; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
