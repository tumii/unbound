# PLAN-extract-0-game-package: the //unbound/game package, a kernel-identity hash, and the trivial moves

Status: ready (developer approved the extraction series 2026-09-27)
High pair: no
Backlog source: docs/backlog/NEXT--1--investigate-architectural-debt.md
Concept sources: docs/GUIDELINES.md "Architecture" ("physics: simulation shall work independent, deterministically"; "dependencies between modules must be warranted"); backlog "no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!"; docs/reports/2026-09-25-refactor-series.md "Dependency audit" moves (1)–(3).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The extraction series (context, same in every plan of it)

`//src/unbound/physics:types` is one 44-header target. It mixes the kernel's data with game rules, pure definitions and about 2,000 lines of presentation, so 56 targets depend on physics, most of them for things that are not physics. Developer decisions (2026-09-26):
- Game rules go to a **new package `//unbound/game`**. Like `//unbound/common`, it reaches nothing in `//src`, and it depends only on `//unbound/common`. Layering: `common` (tables) ← `game` (rules over the tables) ← `physics` (kernel) ← the rest.
- Pure weapon definitions go to `//unbound/common/weapon`.
- Presentation goes to a **new package `//src/unbound/pose`** (depends on physics, core and common; read by render and tools).
- The palettes in `world` stay until backlog NEXT--4.

Plans, strictly serial: extract-0 (this), extract-1 weapon tables to common, extract-2 arm, shock and shield rules to game, extract-3 loadout, rating and stats to game, extract-4 flag and deployable rules to game, extract-5 pose package, extract-6 weapon-pose split. All run after the nine playtest-fix plans of 2026-09-26 (projectile-pair-contacts, dash-gravity-loss, flag-hit-volume-and-mass, projectile-map-edge, hud-findings, loadout-weapon-cards, client-session-fixes, server-view-policy, tracer-visibility), except the steps this plan marks as safe beside them.

### Move rules (binding for every extraction plan)

1. **Move only.** No behaviour, name, signature or Doxygen change except include paths, `namespace` wrappers and a header's file comment. `git diff -M --stat` shows renames with small deltas.
2. **Names stay.** Code moved into `//unbound/game` is wrapped in `namespace unbound { inline namespace game { ... } }` (the way `common` uses `inline namespace common`), and any nested namespace it had is kept. Call sites therefore compile with only their `#include` changed.
3. **No forwarding headers.** Every include of a moved header is rewritten in the same step. The old path no longer exists. Acceptance greps are **anchored on the full include path with its closing quote**, e.g. `grep -rn 'src/unbound/physics/match_phase.hpp"' src tools tests unbound` is empty. Never grep for a bare word.
4. **BUILD.** Every target that includes a moved header gets a direct dep on the header's new target. A target whose sources no longer include any `src/unbound/physics/` header drops its physics deps. The coder lists those targets in the commit message: this list is the plan's measurable gain.
5. **Edges are explicit.** Every package edge the depgraph reports as new gets its own line in `scripts/dependency_rules.txt` (`game -> common`, `server -> game`, `render:hud -> pose`, ...), named in the commit message. A plan never claims "no new edge". The expected edges are listed in each plan, and the depgraph's report wins.
6. **Checks after every step:** `bazel test //...`; `scripts/dependency-graph.sh --check` reports exactly the 11 known render violations and nothing else; `scripts/check_structural_deps.sh` run **directly** (the wrapper never reaches it while the 11 are red, run log 2026-09-25 O1).
7. **Kernel identity.** From this plan on, `//src/unbound/physics:kernel_identity_test` passes with its committed hash unchanged in every extraction step. Together with the unedited `net_session_test` and `client_actions_smoke_test`, this is each plan's real-path smoke.
8. **Tests move with their header** into a `cc_test` in the new package, named `*_test.cc` (the tester guard cannot write `*.cpp`; run log). Test bodies change only in includes and deps.

## Goal

Make the series safe and give the game package its home. The kernel-identity hash turns "the kernel did not change" into a checked fact rather than a claim (run log "Kernel identity": the last refactor's bit-identity rested on an uncommitted patch). The two trivial moves (`match_phase`, `bot_name`) prove the package end to end before the large moves.

## Scope

- In:
  1. Drop the stale `physics:types -> //src/unbound/world:projectile_palette` dep, and `loadout.hpp`'s unused `constants.hpp` include (audit move 1).
  2. Create `//unbound/game`: `unbound/game/BUILD.bazel` with the same `default_visibility` as `//unbound/common`, a `:game` umbrella `cc_library` exporting nothing yet, and the rules lines `game -> common`. Add a new structural assertion 7 to `scripts/check_structural_deps.sh`: `//unbound/game/...` matches at least one target, and `deps(//unbound/game/...) intersect //src/...` is empty (copy assertion 6's shape).
  3. `//src/unbound/physics:kernel_identity_test` with a committed hash.
  4. Move `physics/match_phase.hpp` → `unbound/game/match_phase.hpp` (`//unbound/game:match_phase`) and `physics/bot_name.hpp` → `unbound/game/bot_name.hpp` (`//unbound/game:bot_name`, dep `//unbound/common:suit`), with `bot_name_test`.
  5. MAP.md is the orchestrator's; the commit message gives it the new package entry text.
- Out: every other move (extract-1..6); the palettes; the 11 red render edges; `tutorial_course` (it needs `GameMap`, which is in `//src`).

## Current state

- `src/unbound/physics/BUILD.bazel` `:types` deps include `//src/unbound/world:projectile_palette`, which no physics header includes (audit).
- `physics/loadout.hpp` includes `physics/constants.hpp` without using it (audit).
- `physics/match_phase.hpp` (17 lines, `enum class MatchPhase`), included by `physics/world_state.hpp`, `server/game_server.hpp`, `server/game_server_test.cc`, `render/session_types.hpp`, `ui/duel_spawn.hpp`, `client/game_client.hpp`, `app/session.hpp`, `net/messages.hpp`.
- `physics/bot_name.hpp` (25 lines, `botDisplayName(suit::SuitType)`), included by `server/game_server.cpp`, `server/game_host_test.cc`, `server/game_server_test.cc`, `ui/session_derivations.cpp`, `ui/session_derivations_test.cc`, `app/frame_scene.cpp`, `app/frame_scene_test.cc`, `app/main.cpp`; test `physics:bot_name_test`.
- `scripts/check_structural_deps.sh` assertion 6 (lines ~66–80) is the model for assertion 7. `scripts/depgraph.py` maps `//unbound/<path>:<t>` to package `<path>`, so `//unbound/game:x` appears as `game`.
- `physics/replay_test.cc` checks self-consistency only (a run re-simulates identically to itself), not identity across code changes.

## Design

### Kernel-identity test

`src/unbound/physics/kernel_identity_test.cc`, `cc_test` `kernel_identity_test`, deps `:sim`, `//src/unbound/sync` (serialization), `//src/unbound/testing:net_test_util`, `//unbound/common:suit`, gtest. `target_compatible_with = ["@platforms//os:linux"]`: the hash covers double arithmetic and is pinned for the Linux clang toolchain only (the Windows build skips it). Scenario, all deterministic:
- The flat test map from `net_test_util` (or the fixture `replay_test.cc` uses), three agents, one per suit, spawned by the same factory the tests use, at fixed distinct positions.
- Loadouts chosen so that across the run the agents fire a disc, a chaingun, a grenade launcher and the shotgun, throw an arm grenade, cast the grapple and place a protector (pick rows by property from the tables; do not hardcode names that could vanish).
- 1,000 ticks. Inputs are a pure function of `(tick, agent index)`: movement and jet patterns, a fire edge every 37 ticks, a throw every 211, a dash every 173, a grapple cast at tick 400 and slot switches every 97.
- After every tick, fold `serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts)` into an FNV-1a 64 hash (offset basis `0xcbf29ce484222325`, prime `0x100000001b3`). Compare it with `k_kernel_identity_hash`, a `constexpr std::uint64_t` in the test file.

On failure the test prints the computed hash. Its file comment says: **only a plan that intends to change simulation behaviour may edit the constant, and it names the change in its commit message**; extraction plans never edit it.

### Package skeleton

```
unbound/game/BUILD.bazel
  package(default_visibility = [same list as //unbound/common])
  cc_library(name = "game", hdrs = [], deps = [])   # umbrella; later plans add deps
  cc_library(name = "match_phase", hdrs = ["match_phase.hpp"])
  cc_library(name = "bot_name", hdrs = ["bot_name.hpp"], deps = ["//unbound/common:suit"])
  cc_test(name = "bot_name_test", srcs = ["bot_name_test.cc"], deps = [":bot_name", "//unbound/common:suit", gtest])
```

### Expected new edges (rules file; the depgraph's report wins)

`game -> common`; `physics -> game`; `server -> game`; `client -> game`; `net -> game`; `ui -> game`; the `render:<target>` that owns `session_types.hpp` `-> game`; `app` is covered by `app -> *`.

### Public API sketch

No API change. Moved declarations keep their Doxygen verbatim:

```cpp
// unbound/game/match_phase.hpp
namespace unbound { inline namespace game {
enum class MatchPhase : std::uint8_t { /* unchanged */ };
} }
// unbound/game/bot_name.hpp
namespace unbound { inline namespace game {
[[nodiscard]] constexpr std::string_view botDisplayName(suit::SuitType suit); // unchanged body
} }
```

## Acceptance criteria

1. `physics:types` has no `world:projectile_palette` dep; `physics/loadout.hpp` does not include `constants.hpp`.
2. `//unbound/game` exists; `scripts/check_structural_deps.sh` (run directly) passes with the new assertion 7 and fails if a `//src` dep is added to any game target (the coder shows this once locally and reverts; mention it in the report).
3. `kernel_identity_test` passes on Linux with the committed hash; running it twice gives the same hash.
4. `grep -rn 'src/unbound/physics/match_phase.hpp"' src tools tests unbound` and the same for `bot_name.hpp"` are empty; the two headers exist under `unbound/game/` in `inline namespace game`.
5. Move rules 4–8 hold; the commit message lists the new rules lines and every target that dropped physics.

## Test contract

- `kernel_identity_test`: the tester reviews that its scenario exercises every listed action (fire, throw, dash, grapple, placement) by reading the test, and does not add hash tests of its own.
- `bot_name_test` moves unchanged. There is no new test for `match_phase` (an enum).
- Do not test: file layout or BUILD contents (the structural script covers them).

## Playtest steps

None (no behaviour change).

## Sequencing

1. Scope 1 (the stale dep and the unused include). BUILD and one include line; **safe to run beside the nine playtest plans**.
2. Scope 2 (package skeleton, structural assertion 7, `game -> common` line). Scripts and a new directory; **safe beside the nine**.
3. Scope 3 (kernel-identity test). **Only after all nine playtest plans have merged**: they change simulation behaviour, and the hash must be taken after them.
4. Scope 4 (move `match_phase` and `bot_name`). After the nine: it rewrites includes in `net/messages.hpp`, `app/main.cpp` and render files that those plans edit.

Every step builds and passes alone.

## Open questions

None. The developer approved the series on 2026-09-27.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
