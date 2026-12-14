# PLAN-blast-toggle-key-out: drop the `dev_blast_push_t2` key and its startup calls

Status: ready
Pair: low
Backlog source: none (developer decision in the planning session: "enable the t2 blast behavior by default and remove the switch and all of its remnants"). Part 1 of 3; parts 2 and 3 are `PLAN-blast-t2-only.md` and `PLAN-disc-jump-execution.md`.
Concept sources: none touched (no rule changes in this part).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer has playtested the Tribes 2 agent blast push and chose it.
This part removes the player-facing switch (config key and the two startup calls) so that part 2 can delete the process-wide rule and make Tribes 2 the only rule inside `physics` alone.
Behaviour does not change in this part: nobody sets the rule any more, so it stays at its default `k_feet` until part 2 lands.

## Scope

- In:
  - Remove the `dev_blast_push_t2` game key: the `GameConfig` field, its descriptor row, its advanced-key entry, its help text, its line in `configs/default.game.cfg`, and its tests.
  - Remove the `setBlastPushRule` calls and the `blast_push_rule.hpp` includes in `src/unbound/app/main.cpp` and `src/unbound/app/server_main.cpp`, and the `//src/unbound/physics:blast_push_rule` deps of both binaries in `src/unbound/app/BUILD.bazel`.
- Out:
  - `src/unbound/physics/blast_push_rule.*`, its tests and the physics rule itself: part 2.
  - The disc-jump execution in `tools/course_dims` and the tutorial tests: part 3.
  - No migration of a user's `configs/active.cfg`: a leftover `dev_blast_push_t2 = …` line parses as an unknown key (warning, then ignored), as `parseGameConfig` documents.

## Current state

- `GameConfig::dev_blast_push_t2` (`src/unbound/config/game_config.hpp:151-155`, comment and field, default `false`).
- `src/unbound/config/game_config_fields.cpp`:
  - `k_advanced_keys` is `std::array<std::string_view, 57>` with `"dev_blast_push_t2"` at :333;
  - `k_field_help` is a 34-entry array with the key's help at :422;
  - the descriptor row `{"dev_blast_push_t2", ConfigSection::k_game, BoolField{&GameConfig::dev_blast_push_t2}}` is at :499.
- `src/unbound/config/game_config_fields.hpp:94-107`: the `FieldDescriptor::advanced` comment says "Exactly these 57 keys" and lists `dev_blast_push_t2` (:103).
- `src/unbound/config/game_config_test.cc`:
  - `ExactlyTheListedKeysAreAdvanced` lists the key (:1199) under the comment "The 57 keys …";
  - the suite `GameConfigDevBlastPushT2Test` (3 tests, :3864-3897).
- `configs/default.game.cfg:16`: `dev_blast_push_t2 = false`. `default_config_files_test` requires every key exactly once in its domain's default file, and no other.
- `src/unbound/app/main.cpp`: include at :77, call at :522-523, right after the config warnings loop.
- `src/unbound/app/server_main.cpp`: include at :13, call at :66-67.
- `src/unbound/app/BUILD.bazel`: dep lines :1180 (`:main`) and :1352 (the dedicated server binary).
- `parseGameConfig` (`game_config.hpp:970-974`): an unknown key keeps the defaults and appends one warning per line.

## Design

Pure deletion in two modules (`config`, `app`) plus one default config file.
No new edge; `app -> physics:blast_push_rule` disappears.
After this part, `setBlastPushRule` has no caller outside physics tests, and `blastPushRule()` stays at `k_feet`, so the game plays the feet rule until part 2 merges.
Parts 1 and 2 merge back to back.

Edits:
- `game_config.hpp`: delete the four comment lines and the field.
- `game_config_fields.cpp`:
  - delete the advanced-key entry and set the array size to 56;
  - delete the help entry and set the array size to 33;
  - delete the descriptor row.
- `game_config_fields.hpp`: the comment says "Exactly these 56 keys" and drops `dev_blast_push_t2, ` from the list. Reflow the comment's lines so that `replay_fidelity, and the 16 colour overrides …` reads as it did before the key was added.
- `configs/default.game.cfg`: delete line 16.
- `main.cpp`, `server_main.cpp`: delete the include and the two-line call.
- `app/BUILD.bazel`: delete both dep lines.

### Public API sketch

Removed: `bool GameConfig::dev_blast_push_t2`. No declaration is added or changed.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `config/game_config.hpp` | `//src/unbound/config:config` | 139 |

The header edit is the field deletion only, one step.
Size: 8 files (`game_config.hpp`, `game_config_fields.hpp/.cpp`, `game_config_test.cc`, `configs/default.game.cfg`, `main.cpp`, `server_main.cpp`, `app/BUILD.bazel`), 2 modules, about 15–25 coder turns.

### Derived data

None. No sim, wire, snapshot, replay or map change. The kernel hash is unchanged, because the rule was never set in tests.

## Acceptance criteria

1. `grep -rn "dev_blast_push_t2" src configs` prints nothing.
2. `grep -rn "blast_push_rule\|BlastPushRule" src/unbound/app` prints nothing.
3. `fieldDescriptors()` has exactly the 56 advanced keys that `FieldDescriptor::advanced`'s comment lists (`ExactlyTheListedKeysAreAdvanced` passes with the key removed from its set and "56" in its comment).
4. `default_config_files_test` passes, and `configs/default.game.cfg` has no `dev_blast_push_t2` line.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass, and `kernel_identity_test` passes with its constants unchanged.

## Test contract

- The coder deletes the suite `GameConfigDevBlastPushT2Test`, and edits `ExactlyTheListedKeysAreAdvanced` (drops the key, says 56); both follow the removal.
- Tester:
  - `parseGameConfig("dev_blast_push_t2 = true\n", &w)` returns a config equal to `GameConfig{}` and gives exactly one warning. This is the unknown-key class, so an old `active.cfg` loads.
  - `serializeGameConfig(GameConfig{})` contains no `dev_blast_push_t2`.
- Smoke: none beyond the existing `default_config_files_test`; the binaries' startup is unchanged apart from the deleted call.
- Do not test the array sizes or the help text.

## Playtest steps

None (no behaviour change).
Supersedes P-WPN-100 and P-WPN-101 (both set `dev_blast_push_t2`, which no longer exists): the orchestrator deletes them at merge.
Docs for the orchestrator at merge:
- `docs/status/combat.md`: the "Agent blast push" bullet drops the key sentence. Part 2 rewrites the bullet.
- `docs/plans/PLAN-RUNWAY-playtest-automation.md:41`: drop "and `dev_blast_push_t2` on a branch-only step" from the unknown-keys note. That file has uncommitted local edits, so the orchestrator applies this by hand.

## Sequencing

1. Config: the field, descriptor row, advanced key, help entry, the `.hpp` comment, `default.game.cfg`, and the config tests named above. Builds on its own only together with step 2, because `main.cpp` reads the field. So steps 1 and 2 are one commit.
2. App: the two includes, the two calls and the two BUILD deps (same commit as step 1).

One commit, 8 files.
Parallel with other plans: disjoint from everything except plans that edit `game_config*.{hpp,cpp}` or `default.game.cfg`.
Part 2 (`PLAN-blast-t2-only.md`) starts after this part merges.

## Out of scope / follow-ups

- Part 2, `PLAN-blast-t2-only.md`: makes Tribes 2 the only agent blast rule, deletes `blast_push_rule.*`, closes issues 26-12-08-13 and 26-12-14-05, and re-derives the tests, kernel hash, tutorial pillar B and raindance route that the change invalidates.
- Part 3, `PLAN-disc-jump-execution.md`: changes the disc-jump searches in `tools/course_dims` and in the tutorial tests to the execution players use.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: one field removed, nothing added.
- [x] Every number has a source (array sizes read from `game_config_fields.cpp`; rdeps from `bazel query`).
- [x] Current state cited from files read for this plan (line numbers at HEAD 2af555a).
- [x] No geometric premise; no derived data.
- [x] No playtest step; P-WPN-100/101 superseded.
- [x] No "with tests" in coder steps.
- [x] No new edge.
- [x] Blast radius filled in; 8 files, 2 modules.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
