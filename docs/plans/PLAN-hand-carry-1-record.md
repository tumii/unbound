# PLAN-hand-carry-1-record: which gun the hands keep while an arm weapon is selected

Status: ready
Pair: normal (touches the replay codec; `low` excluded by rule)
Backlog source: none; the developer's request in the planning session, verbatim: "While any arm weapon (heavy weapons and utility-arm mounted weapons) like rail is used, the last used in-hand weapon stays in hand and there is no weapon switch time from the arm weapon to the last weapon. If the player switches to another weapon, the usual weapon switch animation (and time)". Decisions taken with the developer after that:
- No instant switch and no sim change. Every switch keeps its current time. The change is presentation only.
- While an arm weapon is selected, the hand gun stays in the hands in a lowered carry: less in the way on screen, still visible, and clear of conflicts at extreme look-down angles. A switch back raises it during the usual draw.
- With no switch yet this life, the hand gun is the best-ranked hand-held numbered slot, else melee.
- The melee slot counts as an in-hand slot.
Concept sources:
- guidance/unbound - gunplay.csv rows "time-to-switch-weapons,really short" and "off-hand reload,weapons you are not currently holding are reloaded at half-speed...". The latter is unchanged: the one selected slot reloads at full speed, every other slot at half; "holding" means "selected".
- guidance/unbound - loadout.csv rows "heavy,...comes with a medium and a large slot..." and "arm-slot,all armors; ... unique choices for replacing the arm are available".
- No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 2: **1 record** (this: the rule and the presentation record, nothing drawn differently) -> 2 carry pose (`PLAN-hand-carry-2-pose`, draft: needs a probe and decisions).

## Goal

To pose the hand gun in a lowered carry while the rail, an arm-slot gun or the heavy's large gun is selected, every viewer must know which slot the hands hold. Viewers are the ego, remotes on a joiner, replays and the scene viewer.

The sim does not need this and does not store it. It is a presentation record, folded from consecutive states like `previous_slot`. This plan adds:
- the pure rule (what is robot-carried, what is in-hand, the fallback);
- the record in `AgentPresentation` and its fold;
- the record in the replay codec.

Nothing reads the record yet; part 2 draws from it.

## Scope

- In:
  - New leaf `unbound/kinematics/hand_slot.hpp`: `robotCarried`, `isHandSlot`, `fallbackHandSlot`, `handSlotOf`, `heldHandSlot`.
  - `AgentPresentation::hand_slot` and its rule in `foldPresentation`.
  - The replay codec field, with `k_snapshot_format_version` 78 -> 79.
  - The doc of `GameClient::presentation` lists the new state-derived value.
- Out:
  - Any pose or drawing change (part 2).
  - Any sim, wire-snapshot or switch-time change.
  - HUD and bots.
  - Moving the robot-carried predicate written out in `slotSwitchDuration` and `slotStowProgress` onto the new one (follow-up).

## Current state

- `unbound/game/loadout.hpp`:
  - `InventorySlot` (`:31-38`): melee, `k_weapon_1..4`, `k_arm`.
  - `carrierClass` (`:150-195`): `k_arm` for an occupied arm slot; `k_large` for the numbered position the heavy's large carrier takes (a medium rides it when two mediums are carried); `k_none` for an empty slot.
  - `defaultSpawnSlot` (`:608-629`): the numbered position of the highest own category (arm category ranked as melee; ties go to the later position), else melee. So a heavy with a large weapon spawns with the large-carrier slot selected.
  - The robot-carried test (`k_arm || k_large`) is written out in `slotSwitchDuration` (`:239-242`) and in `animation/weapon_progress.hpp` `slotStowProgress` (`:67-71`).
- Suit capacities (`common/suit/suits.hpp:45,65,85`): light 1 side arm + 1 small; medium adds 1 medium; heavy adds 1 large.
- `unbound/state/agent_presentation.hpp:15-37` `AgentPresentation`: presentation-only per-agent data, "never in the sim state or a network snapshot". `previous_slot` (u8) is "the slot equipped before the latest slot change".
- `unbound/kinematics/presentation_fold.hpp`:
  - `foldPresentation(prev, before, after, sample, now)` (`:15-59`) sets `previous_slot = before.live.slots.current` when the current slot changed. It also clears `last_shield_block` and `last_dash_at` on its respawn rules.
  - `foldWorldPresentation` (`:95-127`) calls it per agent. An agent new in `after` uses itself as `before`.
  - Target `:presentation_fold` (`kinematics/BUILD.bazel:165-175`).
- Who folds:
  - `GameClient` folds every predict, correction and replayed step (`client/game_client.hpp:179-190`; its doc lists the state-derived values "`previous_slot`, `spin_rising`, the respawn clears"). Remotes on a joiner thus get the record from snapshot to snapshot.
  - The session and replay share the same fold.
- Replay codec (`src/unbound/sync/serialization.cpp:1259-1283`):
  - `putAgentPresentation`/`getAgentPresentation` write, after `last_damage_yaw`, `u8 previous_slot` (decoded with `checkedInventorySlot`, `:144-148`), then `spin_rising`.
  - Only the `k_presentation` section (replay only) carries presentation; the network never does (`serialization.hpp:60-67`).
  - The format is documented in `serialization.hpp:112-118`, and the rejects list at `:261` names "a presentation's `previous_slot` at/past `k_inventory_slot_count`".
  - The version is shared: `k_snapshot_format_version = 78` (`serialization.hpp:42`).
  - The kernel identity hash covers `k_full | k_loadouts` only (`physics/kernel_identity_test.cc:1-4`), so it is not affected.

## Design

### The rule (`unbound/kinematics/hand_slot.hpp`, new, pure)

Terms:
- **Robot-carried slot**: `carrierClass` is `k_arm` or `k_large`.
- **In-hand slot**: occupied and not robot-carried. That is the melee slot and every side-arm, small or medium carrier's position.

The rule:
- **The hands' slot** is `current` when `current` is in-hand. Otherwise it is the recorded slot, when that is in-hand under the loadout. Otherwise it is `fallbackHandSlot`: `defaultSpawnSlot` of the loadout with every robot-carried numbered position read as empty.

### The record (`AgentPresentation::hand_slot`, folded)

`hand_slot` (`std::optional<std::uint8_t>`, after `previous_slot`) is the slot the hands held just before the latest slot change: on each fold where the current slot changes, `handSlotOf(before's suit and weapons, before.current, prev.hand_slot)`.

Consequences, with X the hand gun and R, R' robot-carried slots:
- X -> R: the record is X; the hands keep X while R is selected.
- R -> R': it stays X (`handSlotOf` keeps a valid record while `current` is robot-carried).
- R -> X: the record is X, equal to `current`: the hands raise X (part 2).
- R -> Y (another in-hand slot): the record is X, which differs from `current`: X is put away while Y draws (part 2).
- X -> Y: the record is X, equal to `previous_slot`, as today.

There is no clear rule. After a loadout change or a respawn, the record is read against the loadout as it is now: `handSlotOf` ignores a record that is empty or robot-carried there, and falls back.

A clear rule keyed on a loadout difference would be wrong on a joiner. Network snapshots carry no loadouts (`serialization.hpp:60-63`), and the session re-applies them from its cache, so one folded state could carry a value-initialised loadout and the next the real one.

### Placement

- Target `//unbound/kinematics:hand_slot`.
  - Header-only.
  - Deps: `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/game:loadout`, `//unbound/state:agent`, `//unbound/state:agent_presentation`.
  - Allowed: kinematics -> common, game, state.
- `:presentation_fold` gains `:hand_slot`, plus `//unbound/game:loadout` if it reads the weapons array type directly.
- No new package edge, no cycle.

### Codec

- `putAgentPresentation` writes, after `previous_slot`, a presence byte (0 or 1) and, when present, the slot byte.
- Decode rejects a presence byte above 1 (`std::runtime_error`, "deserialize: bad hand_slot presence") and a slot byte `>= k_inventory_slot_count` (`checkedInventorySlot`).
- `k_snapshot_format_version` goes 78 -> 79. Recordings of version 78 stop loading; the replay version stays 5 (its header stores the snapshot version).

### Numbers

None new.

### Public API sketch

`unbound/kinematics/hand_slot.hpp`:

```cpp
// Which slot the hands hold while the utility arm's or the large arm's gun is selected. Pure
// functions of the loadout tables, the slots datum and the presentation record; presentation
// reads them, the sim does not.
namespace unbound {

/// \brief Whether `slot` is carried by a robot arm: `carrierClass(suit, weapons, slot)` is
///   `k_arm` (the occupied arm slot) or `k_large` (the heavy's large carrier, also when it
///   carries a medium).
/// \detail False for an empty slot (`k_none`), the melee slot and every side-arm, small or medium
///   carrier's position. Pure, constexpr.
/// \pre `suit` valid; `slot < k_inventory_slot_count`; every entry of `weapons` a valid
///   `weapon::WeaponType`.
[[nodiscard]] constexpr bool robotCarried(suit::SuitType suit, SlotWeapons const& weapons,
                                          InventorySlot slot);

/// \brief Whether `slot` is an in-hand slot: `weapons[slot] != k_none` and
///   `!robotCarried(suit, weapons, slot)`.
/// \detail True for an occupied melee slot and every occupied side-arm, small or medium
///   carrier's position; never for `InventorySlot::k_arm`. Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr bool isHandSlot(suit::SuitType suit, SlotWeapons const& weapons,
                                        InventorySlot slot);

/// \brief The hands' slot when none is recorded: `defaultSpawnSlot(masked)`, `masked` being
///   `weapons` with every numbered position (`k_weapon_1..4`) that `robotCarried(suit, weapons,
///   .)` reports replaced by `k_none` (robot-carried judged on `weapons` as given).
/// \detail The best-ranked in-hand numbered position by `defaultSpawnSlot`'s ranking; the melee
///   slot's index when no numbered position is in-hand. Equals `defaultSpawnSlot(weapons)`
///   whenever that slot is in-hand, so on every light and medium loadout. Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr std::uint8_t fallbackHandSlot(suit::SuitType suit,
                                                      SlotWeapons const& weapons);

/// \brief The slot the hands hold: `current` when `isHandSlot(current)`; else `*recorded` when
///   engaged and `isHandSlot(*recorded)`; else `fallbackHandSlot(suit, weapons)`.
/// \detail Never a robot-carried slot. A recorded slot that is empty or robot-carried under
///   `weapons` is ignored. Pure, constexpr.
/// \pre as `robotCarried`; `current < k_inventory_slot_count`; `*recorded <
///   k_inventory_slot_count` when engaged.
[[nodiscard]] constexpr std::uint8_t handSlotOf(suit::SuitType suit, SlotWeapons const& weapons,
                                                std::uint8_t current,
                                                std::optional<std::uint8_t> recorded);

/// \brief The slot the hands of `state` hold now: `handSlotOf(state.spawn.suit_type,
///   state.spawn.loadout.weapons, state.live.slots.current, presentation.hand_slot)`.
/// \detail `current` while an in-hand slot is selected; while a robot-carried slot is selected,
///   the in-hand slot selected before it (or the fallback). Pure.
/// \pre as `handSlotOf` for those fields.
[[nodiscard]] inline std::uint8_t heldHandSlot(PlayerState const& state,
                                               AgentPresentation const& presentation);

}  // namespace unbound
```

`unbound/state/agent_presentation.hpp`, field after `previous_slot`, and its sentence in the struct's `\detail`:

```cpp
///   `hand_slot`: the slot the hands held just before the latest slot change (empty until the
///   first change); read through `heldHandSlot` (kinematics/hand_slot.hpp), which ignores a
///   record that is not an in-hand slot of the loadout as it is now.
    std::optional<std::uint8_t> hand_slot;
```

`unbound/kinematics/presentation_fold.hpp`, `foldPresentation`'s `\detail`, after the `previous_slot` clause:

```cpp
///   `hand_slot = handSlotOf(before.spawn.suit_type, before.spawn.loadout.weapons,
///   before.live.slots.current, prev.hand_slot)` (kinematics/hand_slot.hpp) when the current
///   slot changed, else `prev`'s.
```

`src/unbound/sync/serialization.hpp`:
- `k_snapshot_format_version = 79`.
- In the `k_presentation` format paragraph, "`u8 previous_slot`, the `spin_rising` byte" becomes "`u8 previous_slot`, `hand_slot` (presence byte, then `u8` when present), the `spin_rising` byte".
- In the rejects list, add "a presentation's `hand_slot` presence byte above 1 or its slot at/past `k_inventory_slot_count`".

`src/unbound/client/game_client.hpp:185`: "`previous_slot`, `spin_rising`, the respawn clears" becomes "`previous_slot`, `hand_slot`, `spin_rising`, the respawn clears".

### Blast radius

| Changed header | Target | rdeps (of 1236) |
|---|---|---|
| `unbound/kinematics/hand_slot.hpp` (new) | `//unbound/kinematics:hand_slot` | new |
| `unbound/state/agent_presentation.hpp` | `//unbound/state:agent_presentation` | 513 |
| `unbound/kinematics/presentation_fold.hpp` | `//unbound/kinematics:presentation_fold` | 115 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 155 |
| `src/unbound/client/game_client.hpp` (doc only) | `//src/unbound/client:game_client` | 28 |

`agent_presentation.hpp` is widely included. Its edit is one defaulted field and one doc sentence, as Sequencing step 1 alone. Every existing `AgentPresentation{}` and aggregate initializer stays valid.

Size: 8 files:
- `hand_slot.hpp`, `kinematics/BUILD.bazel`, `presentation_fold.hpp`;
- `agent_presentation.hpp`;
- `serialization.hpp`, `serialization.cpp`;
- `game_client.hpp`.

Modules: kinematics, state, sync, plus a one-line doc in client. About 40 coder turns. The client line is a doc listing that would otherwise read as exhaustive and wrong.

### Derived data

- Snapshot format version 78 -> 79 (presentation section; recordings invalidated): in scope. STATUS's version block is the orchestrator's.
- Kernel identity hash: not affected (sections `k_full | k_loadouts`, no presentation); the coder confirms it passes.
- Network snapshots, wire messages: not affected.
- Hold tables, layouts, maps, relation tests: none.

## Acceptance criteria

1. `unbound/kinematics/hand_slot.hpp` exists with the declarations and docs of the sketch, in `//unbound/kinematics:hand_slot`.
2. `AgentPresentation::hand_slot` exists (default empty) with its doc. `foldPresentation` follows the sketch's rule, and its doc says so.
3. For every suit and every robot-carried slot R the suit can hold (the arm slot with `k_railgun`, the arm slot with a small weapon, the heavy's large carrier), and every in-hand slot X the suit offers (melee, side arm, small, medium on medium and heavy), folding the states of `stepWorld` through the switches below gives:
   - X -> R: `heldHandSlot` is X.
   - X -> R -> R' (heavy with both): `heldHandSlot` is X.
   - X -> R -> X: `heldHandSlot` is X, and `hand_slot` equals `current`.
   - X -> R -> Y: `heldHandSlot` is Y, and `hand_slot` is X.
4. On a heavy spawned with its large-carrier slot selected and no switch yet, `heldHandSlot` is `fallbackHandSlot`.
5. After a server loadout change (`GameServer::setAgentWeapons`) that leaves a robot-carried slot selected and empties the recorded slot, `heldHandSlot` is `fallbackHandSlot` of the new loadout.
6. Replay codec:
   - `hand_slot` round-trips (empty, `0`, `k_inventory_slot_count - 1`).
   - A presence byte above 1 or a slot byte `>= k_inventory_slot_count` throws `std::runtime_error`.
   - `k_snapshot_format_version == 79`.
7. Nothing drawn changes: the existing animation, render and scene-viewer tests pass unchanged.
8. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`unbound/kinematics/hand_slot.hpp`. Run every suit, with loadouts that `validateLoadout` accepts:

- `robotCarried` / `isHandSlot`:
  - `robotCarried` true: the occupied arm slot; the heavy's large-carried position, also a medium on it (heavy with two mediums: the position `carrierClass` reports `k_large`).
  - `isHandSlot` true: a medium on the medium carrier, a small, a side arm, an occupied melee slot.
  - Both false: an empty numbered position; an empty arm slot (a grenade or grapple arm leaves `weapons[k_arm]` `k_none`).
  - Relation: for an occupied slot exactly one is true.
- `fallbackHandSlot`:
  - Equals `defaultSpawnSlot` for every light and medium loadout.
  - Heavy with a large weapon and in-hand positions: the in-hand position `defaultSpawnSlot` ranks best among them.
  - Heavy whose only numbered weapon is large-carried: the melee index.
  - Heavy with two mediums: the one on the medium carrier.
  - Always in-hand or the melee index.
- `handSlotOf`:
  - Current in-hand: current, whatever is recorded.
  - Current robot-carried with an in-hand record: the record.
  - Current robot-carried with an empty, robot-carried or empty-position record: `fallbackHandSlot`.
  - Record boundaries: `0` (melee) and `k_inventory_slot_count - 1` (the arm slot: never in-hand, so fallback).
- `heldHandSlot` equals `handSlotOf` of its fields.

`foldPresentation` / `foldWorldPresentation`:
- The classes of criteria 3-5, built from `stepWorld` states (`select_slot` intents).
- A fold without a slot change keeps `prev.hand_slot`.
- An agent new in `after` (it is its own `before`) keeps `prev`'s (empty) record.
- A fold whose `before` carries a value-initialised loadout (`AgentLoadout{}`) and whose `after` the real one, without a slot change, keeps the record.

Codec:
- Round trip of a `WorldPresentation` with records empty and engaged at both boundaries.
- Hostile bytes: presence 2; slot `k_inventory_slot_count` rejected and `k_inventory_slot_count - 1` accepted. Find the bytes through the published field order (after `previous_slot`), not a literal offset.

Smoke: an in-process host and joiner (the `client_session_test` or `net_session_test` pattern).
- The joiner is a light with a small gun and `k_railgun` in the arm slot, and switches gun -> arm slot.
- The joiner's `GameClient::presentation()` gives `heldHandSlot` = the gun's slot, for its own agent.
- A second joiner sees the same for that remote agent after the next snapshots.

Do not test: draw times, pose values, the version literal beyond the constant naming it.

## Playtest steps

None; nothing visible changes.

## Sequencing

1. `unbound/state/agent_presentation.hpp`: the field and its doc sentence. Builds alone. Commit.
2. `unbound/kinematics/hand_slot.hpp` and its `cc_library` in `unbound/kinematics/BUILD.bazel`. Builds alone; nothing uses it. Commit.
3. `unbound/kinematics/presentation_fold.hpp`: the fold rule and doc; the BUILD dep on `:hand_slot`. Commit.
4. `src/unbound/sync/serialization.{hpp,cpp}`: the codec field, version 79, docs. `src/unbound/client/game_client.hpp`: the doc listing. Run `bazel test //src/unbound/sync/... //src/unbound/replay/...`; fix existing tests that pin a presentation byte count, keeping their intent. Commit.
5. Run `tools/run_tests.sh` and the three merge-gate scripts.

Each step leaves a green tree. Not parallel with a plan that edits `agent_presentation.hpp`, `presentation_fold.hpp` or `serialization.*`.

## Open questions

None.

## Out of scope / follow-ups

- `PLAN-hand-carry-2-pose` (draft): the lowered carry and the switch paths that read `heldHandSlot`.
- A robot-carried predicate shared by `slotSwitchDuration`, `slotStowProgress` and `hand_slot.hpp`.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] No new numbers; criteria checked against the suit capacities (light no medium, only heavy has a large carrier).
- [x] Current-state claims cited from code read for this plan.
- [x] No geometric premise; derived data listed (snapshot version via the presentation section; kernel hash not affected).
- [x] No playtest step; no issue IDs; no "with tests" in coder steps.
- [x] No new package edge.
- [x] Blast radius filled; the shared-header edit is step 1 alone; 8 files.
- [x] Simulation invariants untouched (no sim change).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
