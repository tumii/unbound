# PLAN-spectating-last-fixes: five small defects the series found

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since). Closes ISSUES 26-12-22-02, -07, -11, -13 and -17.
Concept sources: guidance/unbound - spectating.csv row "in-game: connect with usual client, get server data like usual client, just fly around as \"ghost\"; e.g. for admins". Runway `PLAN-RUNWAY-spectating.md` decisions D4, D6, D12, D16.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The reviews of the series left issue files. Five of them are small, sit in code the series wrote or leans on, and touch what a watcher sees, hears or loses. This plan fixes them, so the branch closes with only larger or older issues open.

## Scope

- In: the five fixes below, each closing its issue: delete the issue file and its link comment in the code.
- Out: every other issue the branch filed. They need a measurement, a wire change or a design (-06, -08 to -10, -12, -14 to -16, -18, 26-12-21-23) and stay open.

## Current state (read at b97486f55 on `feature/spectating`)

1. **ISSUE 26-12-22-02.** `src/unbound/shell/routing.cpp`, stage `RouteStage::k_spawn_release` (292): passes the literal `false` as `over_hud_action` to `requestsSpawnRelease`. `RouteContext::over_hud_action` is true when a left press lies on a control of the drawn spectator HUD, also with a captured mouse. So a click on a player in the death cam's list also releases the held body.
2. **ISSUE 26-12-22-07.** `src/unbound/app/world_overlays.cpp`, `assembleOverlays` (94): leaves out the beams of agents in `scene.withheld_agents` and turrets in `scene.withheld_deployables`. Both lists hold only what is in this frame's view, while the beams come from a worker that trails by some ticks. A hidden enemy that dies with its laser on is in neither list, so its beam shows until newer parts come.
3. **ISSUE 26-12-22-11.** `src/unbound/visibility/round_knowledge.cpp`, `stepRoundKnowledge`, step 1: a deployable's entry takes `known` from the old entry with its id. A joiner's predicted turret and an enemy's can get the same id one after the other.
4. **ISSUE 26-12-22-13.** `src/unbound/session/session_sounds.cpp`: `lookAheadExplosions` drops `ExplosionEvent::owner`, and `produceAuthoritativeSounds` queues the led `k_explosion` without `source_id`, so the watcher's filter cannot tell that its owner is known. `SoundDiffer::emit` leaves out `Explosion::owner` too. `sound_types.hpp` already documents `source_id` as the round owner for `k_explosion`.
5. **ISSUE 26-12-22-17.** `src/unbound/session/client_session.cpp`: `adopt_session_info` sets `awaiting_map_welcome` when a map change drops the client. The re-Hello of that wait (1332) goes out once `now - last_hello` reaches 500 ms, and `last_hello` still holds the time of the join. So it goes out at once when the Welcome is not in the same batch of datagrams. The host answers it by restarting the stream and clears `is_admin`.

## Design

1. The stage passes `context.over_hud_action && !context.relative_mouse`.
2. `assembleOverlays` gains a last parameter `bool watcher`. With it, a `parts->agent_beams` entry is drawn only when its owner is in `scene.agents`, and a `parts->turret_beams` entry only when its turret is in `scene.deployables`. That covers the withheld ones, so the two list tests go. Without it, no beam is left out (the lists are empty then anyway). `app/main.cpp` passes `out.frame.watcher`; `tools/bench/client_frame_work.cpp` passes `false`.
3. In step 1 the old entry counts only when its `owner` and `team_id` equal the deployable's; otherwise it is treated as absent. Rounds and explosions keep their rule: a round's id is never given out twice, and a deflected round may change its owner while it stays known.
4. `PredictedExplosion` gains `std::uint64_t owner`, filled from the event. The led `k_explosion` and the explosion of `SoundDiffer::emit` carry it as `source_id`.
5. `adopt_session_info` sets `last_hello = std::chrono::steady_clock::now()` where it sets `awaiting_map_welcome`. The declaration of `last_hello` moves above the lambda. So the first re-Hello comes 500 ms after the wait began, and the reliable stream's own resends have had time to bring the Welcome.

### Public API sketch

- `src/unbound/app/world_overlays.hpp`:

```cpp
///   - With `watcher` (the frame shows only what the viewer's side knows of,
///     FrameAssembly::watcher), a `parts->agent_beams` entry whose `owner_id` is no agent of
///     `scene.agents`, and a `parts->turret_beams` entry whose `deployable_id` is no deployable of
///     `scene.deployables`, are left out: the owner is hidden, or gone from the world since
///     `parts` was built. `frame_part`'s own beams are never left out.
[[nodiscard]] PreviewOverlays assembleOverlays(PreviewOverlays const& frame_part,
                                               WorldOverlayParts const* parts,
                                               FrameScene const& scene,
                                               ColorPalette const& palette, bool watcher);
```

- `src/unbound/visibility/round_knowledge.hpp`, step 1: "prev entry known" becomes "prev entry known (one with the same id, owner and team_id; an id may be given out again)".
- `src/unbound/session/session_sounds.hpp`: `PredictedExplosion::owner` with `///< who fired the round (`ExplosionEvent::owner`)`. In `SoundDiffer::emit` and `produceAuthoritativeSounds`, "no source_id" for the explosion becomes "its owner as source_id".
- `src/unbound/shell/routing.hpp`, stage `k_spawn_release`: add "a left press on a spectator HUD control (over_hud_action, mouse not relative) is no such event".
- `src/unbound/session/client_session.hpp`: where the map change's wait for the Welcome is described, add "The first Hello of that wait goes out 500 ms after the new map is loaded, the next ones every 500 ms."

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at b97486f55: `//src/unbound/shell:routing` 33, `//src/unbound/app:world_overlays` 21, `//src/unbound/visibility:round_knowledge` 21, `//src/unbound/session:session_sounds` 33. Files: 11 source files in four modules, each change a few lines, plus five deleted issue files. More modules than one plan should touch, but the five steps are independent. About 45 coder turns.

### Derived data

None.

## Acceptance criteria

1. In a posed death cam with a held body and a visible cursor, a left click on a control of the spectator HUD does only what the control does. With a relative mouse, or anywhere else, a click releases or latches as before.
2. For a watcher, no agent beam and no turret beam is drawn whose owner or turret is not drawn in the same frame. For every other viewer the overlays are as before.
3. A deployable whose id an earlier one of another owner or team had is judged as a new one.
4. The led and the differ's explosion sounds carry their owner; a led blast of an enemy the watcher's side knows of is audible although its round is in no list.
5. A joined client that waits for a map's Welcome sends no Hello in the first 500 ms after the map was loaded.
6. The five issue files and their link comments are gone; `python3 scripts/check_docs_refs.py --check` passes. `bazel test //...` is green.

## Test contract

- **Routing:** the death cam with a held body, ready and not ready; a left press with `over_hud_action` and a free mouse (no `SpawnNow`, no `LatchSpawnRelease`), with `over_hud_action` and a relative mouse, and without it; the respawn key with `over_hud_action` set still releases.
- **`assembleOverlays`:** watcher and not; an owner drawn, withheld, and in neither list; the same three for turrets; `frame_part`'s own beam kept for a watcher.
- **`stepRoundKnowledge`:** an own deployable, then an enemy's with its id, unseen (unknown) and inside a sphere (known); the same owner and team again (stays known); a known enemy round that changes its owner stays known.
- **Sounds:** `lookAheadExplosions` and `SoundDiffer::emit` give the owner. A led blast through `soundAudible` with a list that holds the owner but neither the round nor a sphere: audible; without the owner: not.
- **Map wait:** a client thread against a host whose map change reaches it as session info only, the Welcome held back: no Hello within 400 ms of the session info, one within 700 ms. An admin without an agent id whose Welcome comes 200 ms late is still admin.
- **Smoke:** the existing `watcher_sounds_smoke_test` gains the led blast; the existing withheld smoke gains a hidden enemy that dies with its beam on.
- **Must not be tested:** colours, the 500 ms beyond the bounds above.

Existing tests that assert an explosion without a `source_id` (`session_sounds_test.cc`, 847 and 859 among them) state the old contract; the coder updates those that fail to compile or fail for that reason and lists them in the commit message.

## Playtest steps

None: everything is asserted above.

## Sequencing

One commit per fix, in the order above; each builds and is tested on its own (`//src/unbound/shell/...`, `//src/unbound/app/...`, `//src/unbound/visibility/...`, `//src/unbound/session/...`). Then `bazel test //...`.

It may run beside `PLAN-spectating-delay-bodiless.md`, except that both touch `client_session.hpp`'s Doxygen in different paragraphs.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed function has its Doxygen above.
- [x] No new number; 500 ms is today's re-Hello interval.
- [x] Every "Current state" claim is cited from code read at b97486f55. None of the five was reproduced in play; all were found by reading, -02 in a test probe.
- [x] No probe needed.
- [x] No playtest step.
- [x] No new dependency edge.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
