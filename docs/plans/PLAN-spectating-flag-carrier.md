# PLAN-spectating-flag-carrier: a flag's carrier is always known, and a dead ffa player can follow it

Status: ready
Branch: feature/spectating
Pair: low
Backlog source: none; runway `PLAN-RUNWAY-spectating.md`, D24 (developer, 2026-12-22: "if there is a flag, however, the person holding it is always fully spotted, so you would follow the rabbit / flag holder"; "the flag detects its carrier always").
Concept sources: none; no guidance row covers enemy information.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Whoever carries a flag is fully known to every enemy, always. So a watching team never sees its flag float without a body, and a dead player in a teamless flag mode (rabbit) can follow the carrier.

## Scope

- In:
  1. A living enemy that carries any flag has full information (`k_info_quarters`) for every side.
  2. In a teamless mode a player without a playback may follow the agents that carry a flag, and the spectator HUD's rows list them beside its own.
- Out:
  - Numbered teams: a team watcher follows only its own team, as before (D4), although it sees the enemy carrier.
  - The laser's "tracked" state and its path tube: a carrier is fully known, not tracked.
  - Moving the camera to a carrier by itself. The player picks it with the usual keys, a click on the agent or on its row; when the followed carrier loses the flag, the camera waits for it from the top view as for a dead target.
  - Knowing a flag that nobody carries, and its thrower.

## Current state (read at c57d21b95 on `feature/spectating`)

- `src/unbound/visibility/knowledge.cpp`, `stepKnowledge`: an enemy's `gathered` comes from detection spheres (`floor`), sight and lasers. Carrying a flag plays no part. `world.flags` is filled in the client's knowledge world (`app/preview_overlays.cpp:288`).
- Everything that filters by knowledge reads `infoFor`: nameplates and knowledge markers (`render/renderer3d_impl.cpp:581`), the overview (`overview/overview.cpp:63`), the watcher's filter (`shell/watcher_filter.cpp`), round knowledge (`visibility/round_knowledge.cpp:43`) and the watcher's sounds. All follow the new rule without a change.
- `src/unbound/shell/cameras.cpp`, `refillSpectatorTargets`: erases every `isKnowledgeSubject` of `localSide`, so a teamless player has no target.
- `src/unbound/shell/frame_assembly.cpp:390`: a teamless watcher's `spectator_rows` keep only the row of its own agent id.
- `flagIndexHeldBy(flags, agent_id)` (`unbound/kinematics/flag.hpp`, target `//unbound/kinematics:flag`) finds the flag an agent carries (`k_carried` and `holder`).
- `render/flag_holder.hpp` draws a carried flag although its carrier is withheld. It stays: knowledge is stepped every 100 ms, so a carrier may be withheld for a few frames after the grab.

## Design

1. **Knowledge.** In `stepKnowledge`, a subject for which `flagIndexHeldBy(world.flags, id)` has a value gets `floor = k_info_gathered_max` instead of its spheres' floor. The rest follows from the existing steps: `gathered` is full, and no sight ray is cast for it. After the flag is gone, the information drains like any other: one quarter per 500 ms, none left after 2 s without another source. `sphereQuarters` does not change.
2. **Targets.** In `refillSpectatorTargets`, with a teamless side (`side->team_id == 0`) an agent for which `flagIndexHeldBy(*view.flags, agent.spawn.agent_id)` has a value is not erased. Numbered sides keep the rule they have.
3. **Rows.** In `assembleFrame`, a teamless watcher's rows keep the row of `in.knowledge->side.agent_id` and the rows of the agents in `state.spectator_targets`, so a listed row can always be followed.

No thread, config key, binding, wire or map-format change. No new number.

### Public API sketch

No new function. Doxygen changes:

`src/unbound/visibility/knowledge.hpp`, `stepKnowledge`, the definition of `floor`:

```cpp
///   from `{gathered 0, no track, seen false}`). Per entry, `floor` is `k_info_gathered_max` when
///   the enemy carries a flag of `world.flags`, of whatever team (`flagIndexHeldBy`), else
///   `sphereQuarters(...) * k_info_quarter_duration`:
```

`src/unbound/shell/cameras.hpp`, `spectatorTargets`: "only those that are not `isKnowledgeSubject` of it (the own team; nobody for a teamless player)" becomes:

```cpp
///   only those that are not `isKnowledgeSubject` of it (the own team), and for a teamless side
///   (`team_id == 0`) also every agent that carries a flag of `*view.flags`
///   (`flagIndexHeldBy`), so nobody while no flag is carried;
```

It gains `\pre view.others and view.flags are non-null.`

`src/unbound/shell/frame_assembly.hpp`, paragraph "Team watcher": "spectator_rows keep only the row with in.knowledge->side.agent_id" becomes "spectator_rows keep only the row with in.knowledge->side.agent_id and those of the agents in state.spectator_targets (a flag's carrier)"; the sentence further up, "a teamless one its own", becomes "a teamless one its own and the flag carriers'". The comment at `AssemblyState::spectator_rows` says the same.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at c57d21b95: `//src/unbound/visibility:knowledge` 36, `//src/unbound/shell:cameras` 30, `//src/unbound/shell:frame_assembly` 18. Eight files: the three headers, their `.cpp` files, `visibility/BUILD.bazel` and `shell/BUILD.bazel` (each target that calls `flagIndexHeldBy` gains `//unbound/kinematics:flag`; the edges `visibility -> kinematics` and `shell -> kinematics` are allowed). About 25 coder turns.

### Derived data

None: no sim, snapshot, hash or layout change. `team_watcher_withheld_smoke_test` builds its knowledge by hand and stays valid.

## Acceptance criteria

1. `stepKnowledge` gives a living enemy carrying a flag `gathered == k_info_gathered_max`, at any distance and without sight, for numbered and teamless sides.
2. It does not set `tracked_until` for it.
3. A teamless player's `spectatorTargets` are exactly the agents of `*view.others` that carry a flag; a numbered team's are its own team, whoever carries a flag.
4. A teamless watcher's rows are its own and the carriers'.
5. The Doxygen above is in the headers, and `tools/merge_gate.sh --config=quiet` passes.

## Test contract

- **`stepKnowledge`**, the enemy far outside every sphere, no sensor facing it:
  - carries the side's flag, another team's flag, a team-0 flag; numbered side and teamless side: full information, `infoFor(...)->tracked` false;
  - `holder` is the enemy's id but the phase is `k_home`, `k_flying` or `k_dropped`: no information;
  - another enemy carries the flag: this one has none;
  - holder id 0 is a valid carrier;
  - a dead enemy named as holder has no entry;
  - the flag is dropped: the next updates drain one quarter per `k_info_quarter_duration`;
  - a team-mate that carries a flag still has no entry.
- **`spectatorTargets`**: teamless side with no carrier (empty, with and without a body), with one, with two, in the view's order; numbered side with an enemy carrier (own team only); playback, debug spectate and spectators unchanged.
- **`assembleFrame`**, teamless watcher: with a carrier the rows are the own one and the carrier's, the followed carrier's row is marked `followed`; without a carrier the own row only; a numbered watcher's rows do not gain an enemy carrier.
- **Smoke:** a teamless view, the player dead, the carrier far away and out of sight: step the knowledge with `KnowledgeTracker`, press the next-player command through `updateWatching` and `stepSpectatorCamera`, then `assembleFrame`: the camera follows the carrier, its body is in `scene.bots` and on the overview, a second enemy without a flag is in neither.
- **Must not be tested:** the durations' values, the vision cursor.

## Playtest steps

- P-SPEC-08 Following the rabbit. `server = rabbit` in `configs/active.cfg`, `./play --host` and a second client `./play --connect 127.0.0.1`, 3D, 1280x720. The client takes the flag and moves away behind cover; die on the host (kill bind or a fall) and, under the death cam, press the next-player key.
  - Correct: the camera goes to the carrier and shows it with its flag; the list shows you and the carrier; when the carrier throws the flag, the camera rises to the top view. While alive, the host sees the carrier's nameplate and minimap dot at any distance.
  - Wrong: the key does nothing while a flag is carried; the flag moves without a body for longer than a blink.
  - Over-corrected: players without the flag can be followed or are listed.
- Changes the held step P-SPEC-01: its "your own flag stays visible in the hands of an enemy whose body is hidden" becomes "an enemy that carries your flag is always drawn, with the flag".

## Sequencing

1. `stepKnowledge`, its Doxygen and the BUILD dependency. Test `//src/unbound/visibility/...` and `//src/unbound/app/...`.
2. Targets and rows with their Doxygen and the BUILD dependency. Test `//src/unbound/shell/...`. The existing test `ATeamlessPlayerFollowsNobodyWithOrWithoutABody` has no flag in its view and must still pass.

It shares no file with `PLAN-spectating-delay-bodiless.md` and may run beside it. It runs before `PLAN-spectating-cleanup.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] No new function; changed contracts are written out.
- [x] No new number; 2 s is `k_info_quarters` times `k_info_quarter_duration`.
- [x] "Current state" was read at c57d21b95.
- [x] No probe: the rule rests on no geometry or timing.
- [x] Playtest step is absolute and names the step it changes.
- [x] P-SPEC-08 is free.
- [x] New BUILD dependencies follow allowed edges.
- [x] Blast radius filled in.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
