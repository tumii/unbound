# PLAN-slot-path-memory: the presentation remembers where each slot's gun was when a switch interrupted it

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (VF-12 in docs/plans/PLAN-RUNWAY-visual-fidelity.md); ISSUE 26-10-19-00. Developer, 2026-11-16: an interrupted gun "carries on or turns back" on the path it is on, and the memory lives "in the folded presentation".
Concept sources: none. Presentation only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A slot switch that interrupts another one (two wheel steps inside the 150 ms switch) makes the drawn guns jump, because the presentation keeps only the latest switch.
This plan adds the missing memory: for every inventory slot, which switch path its gun was on at the latest switch, how far along, and which way it runs from there.
Nothing draws from it yet; the animation plan that follows reads it. This plan changes no picture.

## Scope

- In:
  - `AgentPresentation::slot_paths`, one `SlotPath` per inventory slot.
  - `slotPathAt`: where a slot's gun is on a switch path at a tick, from the state and the presentation.
  - The fold rule that fills `slot_paths` at every new switch stamp.
  - The three hand-carry slot predicates move from `src/unbound/animation/hand_carry` to a kinematics leaf header, unchanged, so the fold can use them.
  - The presentation section of the snapshot format carries `slot_paths`; `k_snapshot_format_version` 80 -> 81.
- Out (non-goals and follow-ups):
  - Any reader in `src/unbound/animation` or `render`: no pose function reads `slot_paths` in this plan. `ISSUE 26-10-19-00` stays open; do not touch its file or its code link.
  - Paths into and out of the hand carry (the kept gun lowering, rising, put away from the carry): no record is made for them, they restart as today.
  - `slotStowProgress` (`src/unbound/animation/weapon_progress.hpp`) keeps its own duration rule in this plan; the animation plan makes it call `slotStowDuration`.
  - No change to `stepWorld`, `PresentationSample` or any event.

## Current state

- `unbound/state/agent_presentation.hpp`: `AgentPresentation` has `previous_slot` (u8) and `hand_slot` (optional u8) for switches; no `operator==`. Includes only `common/units.hpp`, `common/vec3.hpp`. Target `//unbound/state:agent_presentation`, deps `//unbound/common:units`, `//unbound/common:vec3`.
- `k_inventory_slot_count` (6) and `slotSwitchDuration(suit, weapons, slot)` and `k_robot_arm_draw_duration` are in `unbound/game/loadout.hpp`; `unbound/state/agent.hpp` already includes it (`state -> game` is in `scripts/dependency_rules.txt`).
- `unbound/kinematics/presentation_fold.hpp` `foldPresentation(prev, before, after, sample, now)`: on `after.live.slots.current != before.live.slots.current` it sets `previous_slot`, `hand_slot`, `spin_rising`. Nothing reads `switched_at`.
- `AgentSlots::switched_at` (`unbound/state/agent.hpp`): the stamp of the latest switch, empty until the first change of a life. `takeSlotSwitch` (`src/unbound/physics/hand_weapons.cpp`) sets it to `now` or to a back-dated `action.tick`; a switch is admitted whenever the target slot is occupied and differs from the current one (`slotSwitchGate`), so a switch can interrupt a running one, and one tick can switch away and back (`current` unchanged, stamp changed).
- `unbound/kinematics/hand_slot.hpp`: `robotCarried`, `isHandSlot`, `handSlotOf`, `heldHandSlot`. `unbound/kinematics/left_hand.hpp`: `speedLanceOut`.
- `src/unbound/animation/hand_carry.hpp` declares and `hand_carry.cpp` defines `carriedHandSlot`, `drawnFromCarry`, `carryPutAwaySlot` (lines 61 to 103) with the file-local helper `numberedSlot` (line 35). They read only the state, the presentation, `speedLanceOut`, `robotCarried`, `isHandSlot`, `heldHandSlot`.
- `src/unbound/animation/weapon_progress.hpp` `slotStowProgress`: a put-away lasts `k_robot_arm_draw_duration` for a robot-carried previous slot, else the suit's `slot_switch_duration`.
- `src/unbound/sync/serialization.cpp` `putAgentPresentation` / `getAgentPresentation` (lines 1260 to 1289): the record ends with the `spin_rising` byte. `Reader::boolean()` accepts any non-zero byte; `putNanos` writes an i64. `serialization.hpp`: the layout text above `k_snapshot_format_version = 80` (line 42) and the reject list (the two `presentation` lines near 263).
- `src/unbound/physics/kernel_identity_test.cc`: `k_kernel_identity_hash` (line 62) and `k_ski_lock_identity_hash` (line 486) hash the snapshot header, version byte included (STATUS "Constraints").
- `src/unbound/client/game_client.hpp` line 185 lists the state-derived presentation values a snapshot correction folds.

## Design

Data in `unbound/state` (leaf), rules in a new kinematics leaf header, one call added to the fold, one layout change in `sync`. No thread, config, key or map-format change.

A slot's gun has two switch paths: its **draw** (stow to hands) and its **stow** (hands to stow). Each has a duration and a path time in `[0, duration]`.
A record says: at the latest switch stamp the gun was `at` into path `kind`, and from then on it runs forward (toward the path's end) or reversed (toward its start), one nanosecond of path per nanosecond.
A gun whose goal did not change carries on; a gun whose goal flipped turns back on the same path. A gun with no record follows today's rule (a fresh draw of the current slot, a fresh stow of the previous one).

Wire format: after the `spin_rising` byte, per inventory slot in index order: `u8 kind` (0 none, 1 draw, 2 stow); when `kind != 0`, `u8 reversed` (0 or 1) and `i64 at` (ns). No back-compat reader.

Files:

| File | Change |
|---|---|
| `unbound/state/agent_presentation.hpp` | `SlotPathKind`, `SlotPath`, member `slot_paths`; include `unbound/game/loadout.hpp`, `<array>` |
| `unbound/state/BUILD.bazel` | `:agent_presentation` gains `//unbound/game:loadout` |
| `unbound/kinematics/hand_carry_slot.hpp` (new) | `carriedHandSlot`, `drawnFromCarry`, `carryPutAwaySlot`, inline, bodies and Doxygen moved verbatim; `numberedSlot` as `detail::numberedSlot` |
| `unbound/kinematics/slot_path.hpp` (new) | `slotStowDuration`, `slotPathDuration`, `SlotPathPoint`, `slotPathAt`, `foldSlotPaths` |
| `unbound/kinematics/BUILD.bazel` | targets `:hand_carry_slot` (deps `:hand_slot`, `:left_hand`, `//unbound/game:loadout`, `//unbound/state:agent`, `//unbound/state:agent_presentation`), `:slot_path` (deps `:hand_carry_slot`, `:hand_slot`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/game:loadout`, `//unbound/state:agent`, `//unbound/state:agent_presentation`); `:presentation_fold` gains `:slot_path` |
| `unbound/kinematics/presentation_fold.hpp` | `foldPresentation` ends with `next.slot_paths = foldSlotPaths(prev, before, after, next)`; Doxygen sentence |
| `src/unbound/animation/hand_carry.hpp`, `.cpp`, `BUILD.bazel` | the three declarations and definitions and `numberedSlot` removed; the header includes `unbound/kinematics/hand_carry_slot.hpp`; dep `//unbound/kinematics:hand_carry_slot` added, deps the move leaves unused dropped (`scripts/unused_deps.py --check` names them) |
| `src/unbound/sync/serialization.hpp`, `.cpp` | layout, reject list, version 81 |
| `src/unbound/physics/kernel_identity_test.cc` | both hash constants, from the failing test's output |
| `src/unbound/client/game_client.hpp` | `slot_paths` added to the list of state-derived values (comment only) |

### Public API sketch

```cpp
// unbound/state/agent_presentation.hpp

/// \brief Which switch path of a slot a `SlotPath` is on: none, the draw (stow to hands) or the
///   stow (hands to stow).
enum class SlotPathKind : std::uint8_t { k_none, k_draw, k_stow };

/// \brief Where one slot's gun was on a switch path at the agent's latest switch stamp
///   (`AgentSlots::switched_at`), and which way it runs from there.
/// \detail `kind == k_none`: the gun rested at that stamp, or a hand-carry rule poses it; the
///   other fields are then unread. Else it was `at` into its `kind` path (path time, 0 the
///   path's start) and runs toward the path's end (`reversed` false) or back toward its start
///   (`reversed` true), one nanosecond of path per nanosecond. Read through `slotPathAt`
///   (kinematics/slot_path.hpp).
struct SlotPath {
    SlotPathKind kind = SlotPathKind::k_none;
    bool reversed = false;
    NanosecondI64 at{};
    constexpr bool operator==(SlotPath const&) const = default;
};

// AgentPresentation, new last member; added to the struct's \detail:
//   `slot_paths[s]`: slot `s`'s interrupted switch path (`SlotPath`); all `k_none` until a switch
//   interrupts another.
std::array<SlotPath, k_inventory_slot_count> slot_paths{};
```

```cpp
// unbound/kinematics/slot_path.hpp

/// \brief How long `slot`'s stow path lasts: `k_robot_arm_draw_duration` when
///   `robotCarried(suit, weapons, slot)`, else `suit::describe(suit).slot_switch_duration`.
///   Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr NanosecondI64 slotStowDuration(suit::SuitType suit,
                                                       SlotWeapons const& weapons,
                                                       InventorySlot slot);

/// \brief The duration of `slot`'s `kind` path: `slotSwitchDuration(suit, weapons, slot)` for
///   `k_draw`, `slotStowDuration(suit, weapons, slot)` for `k_stow`. Pure, constexpr.
/// \pre as `robotCarried`; `kind != k_none`.
[[nodiscard]] constexpr NanosecondI64 slotPathDuration(suit::SuitType suit,
                                                       SlotWeapons const& weapons,
                                                       InventorySlot slot, SlotPathKind kind);

/// \brief A gun on a switch path at one instant: the path, its path time (strictly inside
///   `(0, duration)` when `reversed`, in `[0, duration)` otherwise) and its direction.
struct SlotPathPoint {
    SlotPathKind kind;
    NanosecondI64 time;
    bool reversed;
    constexpr bool operator==(SlotPathPoint const&) const = default;
};

/// \brief Where `slot`'s gun is on a switch path at `now`; nullopt while it rests (in the hands
///   when `slot` is current, else stowed) or while a hand-carry rule poses it.
/// \pre `slot`, `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`; `state.spawn.suit_type`
///   valid; `now >= *state.live.slots.switched_at` when set.
/// \detail nullopt when `switched_at` is empty or the slot holds `k_none`. Else, with `e = now -
///   *switched_at`, `r = presentation.slot_paths[slot]` and `D(k) = slotPathDuration(suit,
///   weapons, slot, k)`:
///   - Record (`r.kind != k_none` and `0 <= r.at <= D(r.kind)`): forward, `t = r.at + e`, on the
///     path while `t < D(r.kind)`; reversed, `t = r.at - e`, on the path while `t > 0`. On the
///     path the result is `{r.kind, t, r.reversed}`, off it nullopt.
///   - No such record (a record with `at` outside that range counts as none), fresh rule:
///     - `slot` is the current slot: nullopt when `drawnFromCarry(state, presentation)`; else
///       `{k_draw, e, false}` while `e < D(k_draw)`, nullopt after.
///     - `slot` is `presentation.previous_slot` and not the current slot: nullopt when
///       `carriedHandSlot(state, presentation) == slot`; else `{k_stow, e, false}` while `e <
///       D(k_stow)`, nullopt after.
///     - any other slot: nullopt.
///   The speed lance is not considered beyond what the two carry predicates do. With every record
///   `k_none` the current slot's result is `slotSwitchProgress`'s clock and the previous slot's is
///   `slotStowProgress`'s. Pure.
[[nodiscard]] inline std::optional<SlotPathPoint> slotPathAt(PlayerState const& state,
                                                             AgentPresentation const& presentation,
                                                             InventorySlot slot, TickPoint now);

/// \brief `slot_paths` after the change from `before` to `after`.
/// \pre `before` and `after` are the same agent; `next` is the presentation of `after` with
///   `previous_slot` and `hand_slot` already folded; slots as `slotPathAt`.
/// \detail With `T1 = before.live.slots.switched_at`, `T2 = after.live.slots.switched_at`:
///   - `T2` empty: every record `k_none`.
///   - `T2 == T1`: `prev.slot_paths` unchanged.
///   - `T1` set and `*T2 < *T1` (a correction to an earlier switch): every record `k_none`.
///   - otherwise (a new switch stamp; also one that leaves `current` unchanged): per slot `s`,
///     with `P = slotPathAt(before, prev, s, *T2)`: `k_none` when `P` is empty or
///     `carriedHandSlot(after, next) == s`; else `{P->kind, reversed, P->time}` with `reversed`
///     false when the gun's goal is the path's end and true when it is the path's start: the goal
///     of the current slot of `after` is the hands (a draw's end, a stow's start), every other
///     slot's is its stow (a stow's end, a draw's start).
///   So a gun mid-path keeps its path and path time across the switch, carries on when its goal
///   is unchanged and turns back when it flipped; under the new records the current slot's gun
///   is off its path no later than the longer of its `slotSwitchDuration` and `slotStowDuration`
///   after `*T2` (they differ only for the side-arm carrier's slot, whose draw is shorter than
///   its stow: turned back late in its stow, it is still on its way when the switch gate
///   lifts). Pure.
[[nodiscard]] inline std::array<SlotPath, k_inventory_slot_count> foldSlotPaths(
    AgentPresentation const& prev, PlayerState const& before, PlayerState const& after,
    AgentPresentation const& next);
```

```cpp
// unbound/kinematics/presentation_fold.hpp, foldPresentation, added to \detail:
///   Last, `slot_paths = foldSlotPaths(prev, before, after, next)` (kinematics/slot_path.hpp),
///   `next` being the result so far: at every new switch stamp each slot's interrupted path is
///   recorded, and a state whose `switched_at` is empty has none.
```

```cpp
// src/unbound/sync/serialization.hpp, presentation layout text: after "the `spin_rising` byte":
/// then per inventory slot in index order `slot_paths[i]`: `u8 kind` (0 none, 1 draw, 2 stow)
/// and, when `kind` is not 0, `u8 reversed` and `i64 at` (ns). A `k_none` record is written as
/// the one byte and decodes as a default `SlotPath`.
// reject list, added:
///   - a presentation's `slot_paths` `kind` above 2, `reversed` byte above 1, or negative `at`
inline constexpr std::uint8_t k_snapshot_format_version = 81;
```

`hand_carry_slot.hpp`: the three functions keep their names, signatures, namespace and Doxygen; only the file changes and they become `inline`.

### Blast radius

| Header | Target | rdeps (of 1404 targets) |
|---|---|---|
| `unbound/state/agent_presentation.hpp` | `//unbound/state:agent_presentation` | 575 |
| `unbound/kinematics/presentation_fold.hpp` | `//unbound/kinematics:presentation_fold` | 134 |
| `src/unbound/animation/hand_carry.hpp` | `//src/unbound/animation:hand_carry` | 166 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 172 |
| `unbound/kinematics/hand_slot.hpp` | `//unbound/kinematics:hand_slot` | 268 (not edited) |

`agent_presentation.hpp` is the shared header; this plan exists to make that edit once, small and additive (one trailing member), so the animation plan after it stays inside `src/unbound/animation`.
Size: 13 files (two new), across state, kinematics and sync plus a mechanical move in animation and two one-line edits (physics test constants, client comment); about 60 coder turns. Over the dozen-file mark by one because of the predicate move; that move is what lets the fold share the carry rule instead of restating it.

### Derived data

- Snapshot format version 80 -> 81: in scope. Recordings and peers of the old version are rejected (no reader kept).
- `k_kernel_identity_hash`, `k_ski_lock_identity_hash`: change with the version byte; in scope (step 5). If another plan changed them on `main` in between, the values are re-read from the test after the merge.
- STATUS "Constraints" (snapshot version, kernel hashes), STATUS's presentation bullet, MAP's kinematics and animation lines: the orchestrator's, when the plan lands.
- Hold tables, layouts, baked maps: none (no geometry changes).

## Acceptance criteria

- `AgentPresentation{}` has six `SlotPath{}` records; `SlotPath{} == SlotPath{k_none, false, 0 ns}`.
- `unbound/kinematics/hand_carry_slot.hpp` defines `carriedHandSlot`, `drawnFromCarry`, `carryPutAwaySlot`; `src/unbound/animation/hand_carry.cpp` no longer does; `hand_carry_test` passes unchanged.
- For every suit and every loadout, with every record `k_none`: `slotPathAt` of the current slot is `{k_draw, now - switched_at, false}` exactly while `slotSwitchProgress(state, now) < 1` and the draw is not out of the carry; of an occupied previous slot other than the current one `{k_stow, now - switched_at, false}` exactly while `slotStowProgress(state, presentation, now) < 1` and it is not the kept gun.
- Folding a switch A -> B at `T1` and a switch B -> C at `T1 + e` (`0 < e` below both of B's draw and A's stow durations; A, B, C distinct occupied in-hand slots, C not robot-carried): B's record is `{k_draw, true, e}`, A's `{k_stow, false, e}`, C's and every other `k_none`.
- Folding A -> B at `T1` and B -> A at `T1 + e` (same bounds): A's record is `{k_stow, true, e}`, B's `{k_draw, true, e}`.
- A step whose `switched_at` is unchanged leaves `slot_paths` unchanged; a state with `switched_at` empty has all `k_none`.
- The slot that becomes the kept hand gun (`carriedHandSlot(after, next)`) gets `k_none`, whatever path it was on.
- `serializeWorldState` with `k_presentation` round-trips `slot_paths` for records of each kind and direction; `k_snapshot_format_version == 81`; a version-80 buffer is rejected.
- No file under `src/unbound/animation` or `src/unbound/render` reads `slot_paths` (`grep -rn slot_paths src/unbound/animation src/unbound/render` is empty); ISSUE 26-10-19-00's file and code link are untouched.
- `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `scripts/check_docs_refs.py --check` pass.

## Test contract

`slotStowDuration`, `slotPathDuration`: per suit, a robot-carried slot (the occupied arm slot; the heavy's large carrier) against an in-hand slot (side arm, small, medium, melee); `k_draw` equals `slotSwitchDuration`. `k_none` is a precondition violation, undefined, not tested.

`slotPathAt`:
- `switched_at` empty; an empty slot: nullopt.
- Fresh rule, current slot: `e = 0` (on the path, time 0), one tick before the duration (on), at the duration (nullopt); a current slot that is `drawnFromCarry` (nullopt at every `e`).
- Fresh rule, previous slot: same three instants against `slotStowDuration`; the kept gun (`carriedHandSlot == slot`): nullopt; `previous_slot == current`: only the current rule applies.
- Any other slot: nullopt.
- Record forward: on the path while `at + e < D`, nullopt from `at + e == D`. Record reversed: on while `at - e > 0`, nullopt from `at - e == 0`. `at == 0` reversed and `at == D` forward: nullopt at `e = 0`.
- A record with `at < 0` or `at > D` is treated as none (the fresh rule's result).
- A record wins over the fresh rule: the previous slot with a reversed draw record reports that record, not a fresh stow.
- `now < switched_at` is undefined, not tested.

`foldSlotPaths` / `foldPresentation`:
- `T2` empty; `T2 == T1` (records kept as given, also non-default ones); `T1` empty and `T2` set (all `k_none`); `*T2 < *T1` (all `k_none`).
- Interruption with a third slot, and switch back (the two acceptance examples), for at least one suit with two tube-carried guns and one with a side arm.
- A second interruption: a gun on a reversed path whose goal flips again runs forward from its path time at that stamp (`at` equals the first record's `at` minus the time between the stamps, for a reversed first record).
- A switch stamp that leaves `current` unchanged: the current slot's record is `{k_draw, false, e}`, the previous slot's `{k_stow, false, e}`.
- An interrupting switch whose earlier paths have ended (`e` at or past the durations): all `k_none`.
- An interrupting switch into a robot-carried slot: the kept gun's record `k_none`, the other mid-path gun's record kept.
- A switch out of a robot-carried slot back to the kept gun, interrupted: the raised gun (`drawnFromCarry` before) gets `k_none`.
- Relation to assert after any fold with a new stamp: for the current slot, `slotPathAt(after, next, current, *T2 + max(slotSwitchDuration(current), slotStowDuration(current)))` is nullopt; for a current slot whose two durations are equal (every carrier but the side arm's) that instant is `*T2 + slotSwitchDuration(current)`.

Serialization: round trip of a presentation with a forward draw, a reversed draw, a forward stow, a reversed stow and `k_none` records; a `k_none` record with non-default `reversed`/`at` decodes as `SlotPath{}`; `kind` cast from 3 and a negative `at` (kind not none) throw `std::runtime_error` on decode. The `reversed` byte above 1 cannot be produced through the encoder and needs no test.

Smoke: `stepWorld` with two `select_slot` inputs between in-hand slots a few ticks apart (less than the first target's switch duration), folded with `foldWorldPresentation`; the interrupted slot's record has `kind == k_draw` and `reversed`, and survives a `k_presentation` snapshot round trip.

Do not test: the 150 ms and 400 ms values, the byte offsets of the layout, the hash constants, how `foldPresentation` orders its internal steps.

## Playtest steps

None: nothing on screen changes. The animation plan that reads `slot_paths` brings the step.

## Sequencing

Each step builds and passes `bazel test //...` on its own. Disjoint from `PLAN-throw-in-view` and `PLAN-tube-handover-low` except `kernel_identity_test.cc`'s constants (throw-in-view may change them too; see Derived data).

1. `agent_presentation.hpp` and its BUILD dep: the enum, the struct, the member. Nothing reads it.
2. `hand_carry_slot.hpp` and `:hand_carry_slot`; `hand_carry.hpp`, `.cpp` and BUILD switched over. Behaviour unchanged.
3. `slot_path.hpp` and `:slot_path`.
4. `presentation_fold.hpp` calls `foldSlotPaths`; BUILD dep; the `game_client.hpp` comment.
5. `serialization.cpp` and `.hpp`: layout, reject rules, version 81; then both constants in `kernel_identity_test.cc` from the test's output.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan (no geometry).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`state -> game`, `kinematics -> state`, `kinematics -> game`, `animation -> kinematics` all exist; `left_hand.hpp` does not include `hand_slot.hpp`).
- [x] Blast radius filled in; the shared-header edit is step 1; size stated (one file over the mark, reason given).
- [x] Simulation invariants in GUIDELINES.md hold (`stepWorld` untouched; the fold is pure and integer-timed).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
