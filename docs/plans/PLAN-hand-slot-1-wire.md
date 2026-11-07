# PLAN-hand-slot-1-wire: the hand record in `AgentSlots` and on the wire

Status: ready
Pair: normal (a wire change; `low` is excluded by rule)
Backlog source: none; the developer's request in the planning session, verbatim: "While any arm weapon (heavy weapons and utility-arm mounted weapons) like rail is used, the last used in-hand weapon stays in hand and there is no weapon switch time from the arm weapon to the last weapon. If the player switches to another weapon, the usual weapon switch animation (and time)". Decisions taken with the developer: split into a wire plan (this), a rule plan (`PLAN-hand-slot-2-switch-back`) and a later presentation plan; the hand slot at spawn is the best-ranked hand-held numbered slot, else melee; the hand gun keeps the off-hand half-speed reload; the melee slot counts as an in-hand slot.
Concept sources: guidance/unbound - gunplay.csv rows "time-to-switch-weapons,really short" and "what for?,weapon-switching will be really fast, so a skilled player can utilize more than one weapon at the same time"; guidance/unbound - numbers - weapons.csv row 6 "...Weapon switching will be almost instantaneously...". No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 3: **1 wire** (this: data only, no rule) -> 2 switch-back (the rule; needs this merged) -> 3 hand pose (presentation; planned after 2 lands).

## Goal

The switch-back rule in part 2 needs two facts per agent that the state does not hold today: which slot the hands hold while a robot-carried slot (the utility arm's slot or the heavy's large carrier) is current, and whether the current slot's draw was skipped. This plan adds both to `AgentSlots` and to the snapshot codec, so the server, the predicting client and the remote views carry them. The plan changes no behaviour. It is cut off from the rule so that the edit to the header most of the tree includes (`state/agent.hpp`) and the snapshot version bump land in one small step.

## Scope

- In:
  - `AgentSlots::hand_slot` (`std::optional<std::uint8_t>`) and `AgentSlots::draw_skipped` (`bool`).
  - `step()` copies both from `prev`, through `SlotsTick` (`takeSlotSwitch` copies them in, `physics_world.cpp` writes them out), so the rule plan changes only `takeSlotSwitch`.
  - The `AgentSlots::cooldown_remaining` doc hands the draw duration over to `decaySlotCooldowns`, so part 2 does not touch `agent.hpp` again.
  - `GameServer::setAgentWeapons` and `setAgentSuit` clear both.
  - Both fields are encoded in every agent record, owner and public form.
  - `k_snapshot_format_version` goes from 78 to 79.
  - The kernel identity hash is rewritten.
- Out:
  - Any rule that writes or reads the fields; `PLAN-hand-slot-2-switch-back` adds it.
  - Any change to presentation, HUD, bots or `AgentPresentation`.
  - A replay format bump: the replay header stores the snapshot version, so a snapshot bump already invalidates recordings.

## Current state

- `unbound/state/agent.hpp:177-219` `AgentSlots`:
  - `current` (u8);
  - `switched_at` (`std::optional<TickPoint>`, "the tick `current` last changed; empty until the first change of a life");
  - `cooldown_remaining`, `magazine_rounds` and `magazine_reload_remaining` (one entry per slot);
  - `spin_ns`.
  - It has no `operator==`, and no non-test code compares its fields one by one (grep for `switched_at ==` and `spin_ns ==` finds nothing).
- `AgentSlots::cooldown_remaining`'s doc (`agent.hpp:188-199`) spells out the switch gate's duration per carrier ("a tenth of the suit's `slot_switch_duration` ... `k_robot_arm_draw_duration` ... the suit's duration otherwise"). The same rule is documented on `decaySlotCooldowns` (`src/unbound/physics/hand_weapons.hpp:54-71`).
- `src/unbound/physics/hand_weapons.hpp:20-36` `SlotsTick` holds the slots within one tick: `current`, `switched_at`, `switch_performed`, `switch_triggered`, `cooldowns`, `magazines`, `manual_reload_started`.
  - `takeSlotSwitch` (`hand_weapons.cpp:15-48`) fills it from `prev` and the switches.
- `src/unbound/physics/physics_world.cpp:631` builds `PlayerState out;` fresh, not as a copy of `prev`.
  - `:689-695` writes every `out.live.slots` field from `SlotsTick`/`FireTick`.
  - So a new field that is not written there comes out of `step()` as its default.
- `src/unbound/sync/serialization.cpp:690-707`:
  - `putSlots` writes, in order: `current` (u8), `switched_at` (`putOptTick`: a presence byte, then the tick), the six cooldowns, the six magazine rounds, the six reload timers, `spin_ns`.
  - `getSlots` reads `current` with `checkedInventorySlot` (`:144-148`, which throws on `>= k_inventory_slot_count`). Its optional presence is `r.boolean()`, where any non-zero byte means present.
  - `putPlayer`/`getPlayer` (`:852-882`) write the slots in both the owner and the public form.
- `agentRecordLayout` (`serialization.cpp:1579-1601`) cuts a record by replaying `getPlayer` through a field-tracing reader, so a new field shows up in the layout and in `AgentEntryCoding::k_fields` (`sync/record_delta.cpp:129-174`, generic over `layout.fields`) without further edits.
  - Position and velocity sit before the slots (`layout.position = form + 4 + loadout`), so their indices stay.
- Precedent for a codec field addition: the melee `deployed_at` field (`serialization.cpp` put/get plus the version line; test `src/unbound/sync/deployed_at_wire_test.cc`).
- `src/unbound/sync/serialization.hpp:42`: `k_snapshot_format_version = 78`. Its doc says to bump on any added wire field.
- `src/unbound/physics/kernel_identity_test.cc:48`: `k_kernel_identity_hash = 0x36b658b71a91a8c6ULL`. Its header says a plan that changes the serialized layout may edit it and must name the change in the commit message.
- `src/unbound/server/game_server.cpp:568-588` `setAgentWeapons` and `:617-650` `setAgentSuit`:
  - They set `slots.current`, zero the cooldowns, re-stamp the magazines and zero `spin_ns`.
  - They leave `switched_at` as it is.
  - Their doc is `game_server.hpp:225-275`.
  - The tutorial director calls them.
- `rules/spawn_state.cpp:15-45` builds a fresh `PlayerState`, so the new fields come out default (empty, false) with no edit.
- STATUS "Current versions": snapshot 78; replay 5 (stores the snapshot version).

## Design

- Modules touched:
  - `state`: two fields in an existing struct.
  - `sync`: codec and version.
  - `physics`: two `SlotsTick` fields copied from `prev` in `takeSlotSwitch`, two lines in `physics_world.cpp`, and the hash constant in `kernel_identity_test.cc`.
  - `server`: two-line clears and a doc clause.
- No new target, no new dependency edge.
- Field position: right after `switched_at` in `AgentSlots`, and in the same place on the wire. A designated initializer that skips the new fields stays valid.
- Wire encoding (both forms; not a countdown, so `k_expiry_ticks` does not touch them):
  - `hand_slot`: a presence byte, 0 or 1, then the slot byte when present.
  - `draw_skipped`: one byte, 0 or 1.
- Decode rules:
  - A presence byte above 1 throws `std::runtime_error`.
  - A slot byte `>= k_inventory_slot_count` throws, through `checkedInventorySlot`.
  - A `draw_skipped` byte above 1 throws.
  - These are strict like `hold_until_release` (`serialization.cpp:681-684`), not lenient like `r.boolean()`. A hostile record is therefore rejected, and `agentRecordLayout` returns nullopt for it.
- Record size: every agent record grows by 2 bytes (empty `hand_slot`) or 3 bytes (engaged), in both forms. So the "public record is 33/57 bytes shorter than the owner record" statement in `serialization.hpp` stays true.

### Public API sketch

`unbound/state/agent.hpp`, inside `AgentSlots`, after `switched_at`:

```cpp
    /// The hand record: an in-hand slot (one whose carrier is neither the utility arm,
    /// `InventorySlot::k_arm`, nor the heavy's large arm), or empty. Empty on a fresh body and
    /// after a server loadout change (`GameServer::setAgentWeapons`, `setAgentSuit`). step() owns
    /// it: `takeSlotSwitch` (physics/hand_weapons.hpp) states when a switch writes it. On the wire
    /// in every agent record (owner and public form): a presence byte (0 or 1) and, when present,
    /// the slot byte (`< k_inventory_slot_count`); any other byte is rejected.
    std::optional<std::uint8_t> hand_slot;
    /// Whether the current slot's draw takes no time. False on a fresh body and after a server
    /// loadout change. step() owns it: `takeSlotSwitch` (physics/hand_weapons.hpp) states when a
    /// switch sets it. On the wire in every agent record as one byte, 0 or 1; any other byte is
    /// rejected.
    bool draw_skipped = false;
```

The doc of `cooldown_remaining` in the same struct: the text from "after that tick's recovery s's entry is raised to at least" to the end of the comment becomes:

```cpp
    /// ... after that tick's recovery s's entry is raised to at least the rest of s's draw since
    /// `switched_at`, so s cannot fire before that draw ends (a larger remaining fire cooldown
    /// keeps governing). `decaySlotCooldowns` (physics/hand_weapons.hpp) states the draw's
    /// duration.
```

`src/unbound/physics/hand_weapons.hpp`, `SlotsTick`, after `switched_at`:

```cpp
    /// The hand record after this tick's switches (`AgentSlots::hand_slot`):
    /// `prev.live.slots.hand_slot`; a switch does not change it.
    std::optional<std::uint8_t> hand_slot;
    /// Whether the current slot's draw takes no time after this tick's switches
    /// (`AgentSlots::draw_skipped`): `prev.live.slots.draw_skipped`; a switch does not change it.
    bool draw_skipped = false;
```

In the `\detail` of `takeSlotSwitch`, after "`cooldowns` are `prev.live.slots.cooldown_remaining`;", add "`hand_slot` and `draw_skipped` are `prev.live.slots`'s;".

`src/unbound/sync/serialization.hpp`:

```cpp
inline constexpr std::uint8_t k_snapshot_format_version = 79;
```

`src/unbound/server/game_server.hpp`, doc of `setAgentWeapons` (append to the sentence that lists what it sets) and of `setAgentSuit` (in its "the inventory as setAgentWeapons ... would set it" clause):

```cpp
    ///   ... `slots.hand_slot` empty and `slots.draw_skipped` false (the hand record cleared);
    ///   `switched_at` is left as it is.
```

### Blast radius

| Changed header | Target | rdeps (of 1236 in `//...`) |
|---|---|---|
| `unbound/state/agent.hpp` | `//unbound/state:agent` | 591 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 155 |
| `src/unbound/physics/hand_weapons.hpp` | in `//src/unbound/physics:sim` | 238 |
| `src/unbound/server/game_server.hpp` (doc only) | `//src/unbound/server:game_server` | 69 |

`physics_world.cpp`, `hand_weapons.cpp` and `game_server.cpp` change no header of their own. `agent.hpp` is the header most of the tree includes. Its edit is two defaulted fields and one doc sentence, with no API change, done in step 1 alone. Part 2 does not touch it again.

Size: 9 files (including the hash constant) in 4 modules (state, sync, physics, server). The `physics` and `server` edits are copies and clears of a few lines each. About 40 coder turns.

The plan has four modules because a field on the wire needs its codec (sync), its writer (physics) and its server setters in the same merge. Otherwise a `main` between merges would hold a field that the server keeps stale.

### Derived data

- Snapshot version 78 -> 79: in scope. Recordings from version 78 stop loading; the replay version stays 5. STATUS's version block is the orchestrator's.
- Kernel identity hash: in scope, rewritten once (every agent record grows).
- Hold tables, layouts, baked maps: none (no geometry).
- Relation tests: none touched.

## Acceptance criteria

1. `AgentSlots` has `hand_slot` (`std::optional<std::uint8_t>`, default empty) and `draw_skipped` (`bool`, default false), right after `switched_at`, with the doc of the sketch. The `cooldown_remaining` doc hands the duration over to `decaySlotCooldowns`.
2. `stepWorld` carries both fields unchanged for every agent on every tick: `takeSlotSwitch` copies them from `prev` into `SlotsTick`, and `physics_world.cpp` writes them out. The `takeSlotSwitch` doc says so.
3. `serializeWorldState` followed by `deserializeWorldState` gives back both fields exactly, for every slot value `0..k_inventory_slot_count - 1` and for empty, with `draw_skipped` both true and false. This holds in both the owner and the public form, with and without `k_expiry_ticks` and `k_loadouts`, and through the keyed record delta (`AgentEntryCoding::k_fields` and the XOR coding).
4. Decoding throws `std::runtime_error` (and `agentRecordLayout` returns nullopt) for a `hand_slot` presence byte above 1, a present `hand_slot` byte `>= k_inventory_slot_count`, or a `draw_skipped` byte above 1.
5. `k_snapshot_format_version == 79`.
6. After `GameServer::setAgentWeapons` or `setAgentSuit` returns true, the agent's `hand_slot` is empty and `draw_skipped` is false. After a refused call, both are unchanged.
7. `kernel_identity_test` passes with the rewritten constant. The commit that rewrites it names the cause ("hand record added to the agent slots wire").
8. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **Codec round trip** (`serializeWorldState` / `deserializeWorldState`, `snapshotRecords`, the record delta). Equivalence classes:
  - `hand_slot` empty, and engaged at each boundary: the first slot and `k_inventory_slot_count - 1`.
  - `draw_skipped` false and true.
  - Owner form and public form (`k_per_viewer`).
  - Full and lean sections; with and without `k_expiry_ticks`.
  - A delta from a base where both fields differ from the target, and one where they are equal.
  - Assert field equality after decode. Assert that `agentRecordLayout` of each written record has a value and that its `position` and `velocity` indices still read the agent's position and velocity (the pattern of `deployed_at_wire_test.cc`).
- **Hostile bytes**: forge a record by flipping exactly the new bytes. Find them as the fields `agentRecordLayout` reports between `switched_at`'s fields and the first cooldown. Use the published `fields` order, not a literal offset.
  - Presence 2: rejected.
  - Slot byte `k_inventory_slot_count`: rejected.
  - Slot byte `k_inventory_slot_count - 1`: accepted.
  - `draw_skipped` byte 2: rejected; 1: accepted.
  - For each: `deserializeWorldState` throws `std::runtime_error`, and `agentRecordLayout` returns nullopt on rejected input and has a value on accepted input.
- **Carry** (`stepWorld`, and `takeSlotSwitch` directly): a two-agent world, one agent with `hand_slot` engaged and `draw_skipped` true, the other default. `stepWorld` for several ticks with and without fire or move input and without a slot switch: both agents keep their values. `takeSlotSwitch` on a tick without a switch returns `prev`'s two values. Do not test a tick with a slot switch; part 2 defines that.
- **Server setters**: through `GameServer`, set the fields on a body (write the world between ticks, as the existing `game_server` tests seed state). Then:
  - `setAgentWeapons` with a valid loadout clears both fields.
  - `setAgentSuit` with a valid suit and loadout clears both fields.
  - A refused call (current slot `k_none`, invalid loadout, flag carrier for `setAgentSuit`) leaves both fields unchanged.
- **Smoke**: an in-process host and joiner (the existing `net_session_test` or `game_host` fixture pattern). Seed one agent's `hand_slot` and `draw_skipped` on the host. After the next applied snapshot, the joiner's copy of that agent has the same values, in both the owner form (its own agent) and the public form (a remote).
- Do not test: the version number's literal beyond `k_snapshot_format_version` naming it, the hash value, exact byte offsets, record sizes.

## Playtest steps

None. The change is invisible.

## Sequencing

1. `unbound/state/agent.hpp`: the two fields with their docs, and the `cooldown_remaining` doc sentence. Builds alone: nothing reads the fields, and every existing aggregate initializer stays valid. Commit.
2. `src/unbound/physics/hand_weapons.hpp` and `.cpp`, and `physics_world.cpp`:
   - The two `SlotsTick` fields.
   - `takeSlotSwitch` sets `slots.hand_slot = prev.live.slots.hand_slot; slots.draw_skipped = prev.live.slots.draw_skipped;` next to where it copies `cooldowns`; add the doc clause.
   - `physics_world.cpp`: after `out.live.slots.switched_at = slots.switched_at;` add `out.live.slots.hand_slot = slots.hand_slot;` and `out.live.slots.draw_skipped = slots.draw_skipped;`.
   - Commit.
3. `src/unbound/sync/serialization.cpp`:
   - `putSlots`: after `putOptTick(b, slots.switched_at)`, write the presence byte, then the slot byte when engaged, then `draw_skipped`.
   - `getSlots`: read in the same order with the checks of the Design section. Error texts: "deserialize: bad hand_slot presence", "deserialize: bad draw_skipped".
   - `serialization.hpp`: version 79.
   - Run `bazel test //src/unbound/sync/...` and fix existing tests that pin a record size or a field count, if any, keeping their intent.
   - Commit.
4. `src/unbound/server/game_server.cpp`: in `setAgentWeapons` and `setAgentSuit`, next to `spin_ns = 0`, add `hand_slot = std::nullopt; draw_skipped = false;`. Add the doc clause to `game_server.hpp`. Commit.
5. Run `bazel test //src/unbound/physics:kernel_identity_test`. Replace `k_kernel_identity_hash` with the value the failure prints. Commit with the message of criterion 7.
6. Run `tools/run_tests.sh` and the three merge-gate scripts.

Steps 1-5 each leave a green tree, except the kernel test, which is red from step 3 until step 5 (the codec change alters the hashed bytes). Run 3 to 5 in one sitting. This plan cannot run in parallel with any plan that edits `agent.hpp`, `serialization.*` or the kernel hash.

## Open questions

None.

## Out of scope / follow-ups

- `PLAN-hand-slot-2-switch-back` (next): the rule that writes and reads the fields.
- Part 3, hand pose (to be planned after part 2 lands): the hand gun stays posed in the hands while a robot-carried slot is current; the usual put-away when switching on to another hand slot.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has its doc; no function is added.
- [x] Every number has a source (version 78 -> 79, the field widths of the codec).
- [x] Current-state claims cited from code read for this plan (line ranges above).
- [x] No geometric premise; derived data listed (snapshot version, kernel hash, recordings).
- [x] No playtest step; no issue IDs named.
- [x] No new dependency edge.
- [x] Blast radius filled; the shared-header edit is step 1 alone; 9 files in 4 modules, with the reason stated.
- [x] Simulation invariants hold (the fields are plain data copied by a pure `step`).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
