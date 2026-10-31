# PLAN-drop-side-attach: remove the `side` attach mode

Status: in-progress
Pair: low
Backlog source: docs/backlog/ASAP-ski-lock-steering.md, developer's decision in planning: "Side keys and drop the side attach mode entirely"
Concept sources: guidance/unbound - movement.csv row "on wall: forward + ski, wallrun/-slide (accelerate up to normal run speed, slide above)". No row names an attach mode, and no `guidance/deviation-*.md` touches this.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The side keys become the lock's up and down steering in `PLAN-ski-lock-steering.md`. `attach_mode = side` gives them the opposite meaning (the toward key latches, the away key drops you), so it has to go first. This is part 1 of 2: it leaves one attach model, `hold` or `toggle` on an engage signal, and changes no physics.

## Scope

- In:
  - `AttachMode::k_side`, its latch and its config choice are removed.
  - `KeymapSettings::attach_mode` defaults to `k_hold`, the same as the shipped `configs/default.input.cfg`.
  - The tutorial's leg A text stops naming the side key.
- Out:
  - Any change to `step()`, `skiLockLine` or lock behaviour (part 2).
  - `attach_with_direction`, `attach_with_ski`, `ego.facing_face_normal` and the re-arm block all stay; they serve `hold` and `toggle`.
  - No migration of saved configs: a stale `attach_mode = side` line takes the existing bad-value path (a warning, the default kept).
  - Issue 26-10-27-08 stays open.

## Current state

- `src/unbound/input/keymap.hpp`:
  - `k_side_attach_min_cos` (0.5), read by the side latch and by the re-arm lift.
  - `enum class AttachMode { k_hold, k_toggle, k_side }`.
  - `KeymapSettings::attach_mode` defaults to `k_side`, while `GameConfig::attach_mode` and `configs/default.input.cfg` default to `"hold"`.
  - `KeyMapper`'s private `sideLatch` and `m_side_latched`.
- `src/unbound/input/keymap.cpp`: `map()` branches on `k_side` at lines 81-97; `sideLatch` is at lines 215-256; `reset()` clears `m_side_latched`. `m_prev_levels` stays: the weapon-select edges read it too.
- `src/unbound/app/main.cpp` lines 516-518: the config string to `AttachMode` ternary.
- `src/unbound/config/game_config_fields.cpp` line 572: `EnumField{&GameConfig::attach_mode, {"hold", "toggle", "side"}}`.
- `src/unbound/config/game_config.hpp` lines 472-475: the comment describing `"side"`.
- `src/unbound/config/game_config.cpp` `applyField`: a value outside the choices warns `bad value ... keeping the default`.
- Tests that depend on `k_side`:
  - `src/unbound/input/keymap_test.cc` (the `k_side` sections, lines 464-870);
  - `src/unbound/app/attach_flow_test.cc`;
  - `src/unbound/app/ski_lock_smoke_test.cc`;
  - `src/unbound/app/ski_board_smoke_test.cc`;
  - `src/unbound/serve/first_start_test.cc` line 509.
- STATUS "Wall lock" and KEYS "Attach" describe the mode (see "Docs the orchestrator updates").

## Design

Modules: `input` owns the change. `config`, `app`, `serve` (one test word) and `tutorial` (one text) follow it. No new dependency edge, no wire or map format change, no sim change.

`KeyMapper::map()`'s attach block becomes the current `else` body without the branch. `sideLatch` and `m_side_latched` are deleted. `prev_ski` and the local `rose` lambda go with `sideLatch`.

`k_side_attach_min_cos` is renamed `k_rearm_face_min_cos`, because only the re-arm lift reads it now. The value stays 0.5 (60 degrees).

`main.cpp` becomes:

```cpp
keymap_settings.attach_mode = config.attach_mode == "toggle" ? unbound::AttachMode::k_toggle
                                                             : unbound::AttachMode::k_hold;
```

`game_config_fields.cpp`: `EnumField{&GameConfig::attach_mode, {"hold", "toggle"}}`.

`game_config.hpp` comment:

```cpp
// "hold" (the default): attach_held tracks the engage signal directly. "toggle": the engage
// signal's rising edge flips a latch that also clears itself the moment the ego stops being
// attached (input/keymap.hpp's KeyMapper).
```

`src/unbound/tutorial/steps.hpp`, leg A `.message`:

> "A wall floats north of the roof, on the way to pillar A. Climb above its lower edge first, then ride it: hold {down} and {forward} along the wall. Land on pillar A."

`src/unbound/app/BUILD.bazel` line 1437 comment: `# Smoke test: ramp, attach-key lock through KeyMapper (k_hold) with`.

### Public API sketch

```cpp
/// \brief The least cosine between a lock face's horizontal direction now and the one stored when
///   the re-arm block was set for the face to count as the same face (60 degrees). A face turned
///   further lifts the block.
inline constexpr double k_rearm_face_min_cos = 0.5;

/// \brief How an engaged attach signal turns into `attach_held`.
enum class AttachMode : std::uint8_t {
    k_hold,    ///< the engage level itself, blocked after a jump-off until re-armed
    k_toggle,  ///< toggles on the engage level's rising edge; clears when the ego stops being
               ///< attached or jumps off
};

struct KeymapSettings {
    bool jet_down_enabled = true;
    bool attach_with_ski = true;
    bool attach_with_direction = false;
    /// The shipped default (`configs/default.input.cfg`).
    AttachMode attach_mode = AttachMode::k_hold;
    // the other fields unchanged
};
```

`KeyMapper`'s `\detail`:
- Drop the "side-key attach latch" from the stateful list.
- Delete the `In k_side ...` paragraph.
- The re-arm paragraph reads:

```cpp
///   Attach engages by `k_attach`, by `k_ski`/`k_ski_down` when `attach_with_ski`, or by a
///   movement direction (rotated by `view`'s yaw) into `ego.facing_face_normal` when
///   `attach_with_direction`; `attach_mode` selects between reporting that engage level directly
///   (`k_hold`) or toggling on its rising edge and clearing itself the frame the ego stops being
///   attached (`k_toggle`).
///   Re-arm block (both modes): set by a lost lock or a jump while attached; it stores the face
///   normal of that frame (or, with none, the last one seen). While set, `attach_held` is false.
///   It lifts on the first frame where `ego.facing_face_normal` is empty (or has no horizontal
///   part), its horizontal part has `dot(n_h, stored) < k_rearm_face_min_cos`, or the engage level
///   rises; the lift is judged before the frame's set, so a rising engage both lifts and engages.
///   In `k_hold`, `attach_held = engage && !block`; in `k_toggle`, setting the block clears the
///   toggle, and the toggle edge that lifts the block also toggles. `reset()` clears toggle and
///   block.
```

`liftRearmBlock`'s `\brief` names `k_rearm_face_min_cos`.

Config contract (`GameConfig::attach_mode`): the values are `hold` and `toggle`. Any other value, `side` included, is a bad value: a warning, and the field keeps its default `hold`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `input/keymap.hpp` | `//src/unbound/input:keymap` | 47 |
| `config/game_config.hpp` (comment only) | `//src/unbound/config:config` | 85 |
| `tutorial/steps.hpp` (text only) | `//src/unbound/tutorial:steps` | 45 |

No header the whole tree includes is touched.

Expected size: 12 changed files, about 40 coder turns, most of the diff deleted lines. The `.cpp` and `.hpp` work is four files in `input` and `app`. This exceeds the "three modules" guide only because removing a config choice reaches its readers: `config`, `serve` and `tutorial` are a line each, so splitting them would leave a stale choice or stale text on `main`.

## Acceptance criteria

- `AttachMode` has exactly `k_hold` and `k_toggle`; `grep -rn 'k_side\b' src/unbound/input src/unbound/config src/unbound/app/attach_flow_test.cc` finds nothing in attach code (`ViewMode::k_side` elsewhere is unrelated).
- `sideLatch`, `m_side_latched` and `k_side_attach_min_cos` no longer exist.
- `KeymapSettings{}.attach_mode == AttachMode::k_hold`.
- A config line `attach_mode = side` produces a bad-value warning and `attach_mode == "hold"`.
- With the default settings, ski held at a lock face locks for every suit; releasing ski or a jump lets go; after a jump the same wall does not catch the rider again.
- `hold` and `toggle` behave as before, including the re-arm block.
- The two app smoke tests pass through `KeyMapper` with their scenarios intact.
- The leg A tutorial text no longer mentions a side key.
- `tools/run_tests.sh` and the merge gate scripts pass.

## Test contract

The coder converts or deletes existing tests as listed under "Sequencing". The tester adds the following.

- `KeymapSettings`:
  - default is `k_hold`, `attach_with_ski` true.
  - Must not be tested: the numeric value of `k_rearm_face_min_cos`.
- `KeyMapper::map`, `k_hold`:
  - Input classes: engage by ski, by `k_attach`, by direction; block off and on.
  - A side key with the ski engage off never sets `attach_held` (with `attach_with_direction` off).
  - A side key away from the face, with ski held in `attach_with_ski`, leaves `attach_held` true. This is the old `side` drop, gone.
  - Re-arm block, replacing the `k_side` cases deleted from `KeyMapperAttachRearmTest`:
    - after a jump-off the held engage stays blocked at the same face;
    - a face turned to `dot` just below `k_rearm_face_min_cos` lifts it and one at it does not (boundary);
    - an opposed face lifts it;
    - a rising engage lifts and engages on the same frame.
- Config parse (`config/game_config_test.cc`):
  - `attach_mode = hold` and `toggle` round-trip.
  - `attach_mode = side` gives a warning and the default.
- Smoke: `src/unbound/app/attach_flow_test.cc` with `KeymapSettings{}`, every suit: lock on ski, ride, jump off, next wall locks. It runs through `KeyMapper`, `egoContextFrom`-shaped context and `step()`.
- Must not be tested: tutorial message wording, comment text.

## Playtest steps

Nothing new beyond part 2's steps. The orchestrator drops the `side` passes from P-MOV-13 (see below).

## Docs the orchestrator updates when this lands

- `docs/KEYS.md`, Attach row: remove "read only with `attach_mode = hold` or `toggle`." and the sentence "In the `side` option ...". The row keeps "After a jump the same wall does not catch you again".
- `docs/STATUS.md` "Wall lock": remove "`k_side`: ski + forward or the side key toward it".
- `docs/PLAYTEST.md`:
  - P-MOV-13: remove "each step in `attach_mode = side`, then", keep the default `hold` pass.
  - P-MOV-13: remove the "Press the away side key while locked: you drop off" bullet.
  - P-MOV-13: "Fly at a wall with ski and the side key toward it already held" becomes "with ski already held".
  - P-MOV-05: "ski + side key toward each of the six walls" becomes "hold ski beside each of the six walls"; "away key drops you" is deleted (part 2 rewrites the step).

## Sequencing

Each step builds and passes on its own. This plan runs before `PLAN-ski-lock-steering.md`, which needs the side keys free. Do not run the two in parallel: both change `attach_flow_test.cc` and the smoke tests.

1. App tests off `k_side`, with `KeyMapper` still unchanged:
   - `ski_lock_smoke_test.cc` and `ski_board_smoke_test.cc`:
     - `KeymapSettings settings; settings.attach_mode = AttachMode::k_hold; settings.attach_with_ski = false;`, in place of the `const` default.
     - Delete the `ASSERT_EQ(..., k_side)`.
     - Keep the press condition (`face->y < -0.9 && !pressed`) as the moment the attach starts, but `k_attach` must now be held. Once `pressed` is set, every later `levels` holds `k_attach` too: `{k_ski, k_attach}`, and `{k_ski, k_attach, k_jump}` on the jump tick.
     - With `attach_with_ski` on, the ramp lip's one-tick face (issue 26-10-01-05) would lock and set the re-arm block, which is why `attach_with_ski` is off here.
     - Update the file comments ("side-key lock", "k_side mode") to "attach key" and the `BUILD.bazel` comment.
   - `attach_flow_test.cc`:
     - Delete `sideSettings()`, the `"side"` `ModeCell`, `TheAwayKeyHeldNeverLocks` and `PressingTheAwayKeyWhileLockedUnlocksWithinTwoTicks`.
     - Rename `AttachFlowSideTest` to `AttachFlowHoldTest`; `SkiAndTheTowardKeyHeldBeforeReachLockEverySuit`, `SkiAndForwardAlongTheWallLockEverySuit` and `SkiAndForwardLookingAtTheWallLockEverySuit` use `holdSki()`.
     - Rename `AJumpLeavesTheWallAndTheNextWallLocksWithTheSameKeysSideEverySuit` to `...SameKeysEverySuit` with `holdSki()`.
     - Remove `k_right` if nothing reads it.
2. `keymap_test.cc`: delete `KeyMapperAttachSideTest`, `KeyMapperAttachSideForwardTest` and the `KeyMapperAttachRearmTest` cases that use the `k_side` default (lines 802-858: `AfterAJumpOffHeldKeysStayBlockedAtTheSameFace` through `AnAwayKeyRiseBlocksUntilARise`). `ResetClearsTheBlock` and the `Hold...`/`Toggle...` rearm cases already set their mode and stay; move any fixture they still read.
3. `input`: remove the enum value, `sideLatch`, `m_side_latched` and the branch in `map()`; set the default to `k_hold`; rename to `k_rearm_face_min_cos` (including `keymap_test.cc`); rewrite the Doxygen as above. `main.cpp`: the two-way ternary. `game_config_fields.cpp` and `game_config.hpp`: the choices and the comment. These must land together, since `main.cpp` names `k_side`.
4. `first_start_test.cc` line 509: `d.attach_mode = "toggle";`. `tutorial/steps.hpp`: the leg A text.
5. Run `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check`.

If a test with default settings fails because `KeymapSettings{}` now holds attach with ski, set that test's settings explicitly to what it meant; do not change the default back.

## Out of scope / follow-ups

- Part 2: `PLAN-ski-lock-steering.md` (the side keys steer a locked rider up and down).
- `attach_mode` values in personal configs are left to the warning.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (the module overrun is one-line followers, stated above).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
