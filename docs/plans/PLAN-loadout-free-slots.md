# PLAN-loadout-free-slots: weapon slots as positions, capacity as a per-suit count

Status: ready
High pair: no
Sequence: 7 of 8 from `misc-loadouts-weapons.md` (after PLAN-mine-behaviour; before PLAN-loadout-screen-v2, which builds its counters on it).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("then you have the number of slots -> remember the slots are not bound to the weapon size; the counter on the right shows, e.g., 0/1 heavy weapons (for a heavy that did not select a heavy weapon in any slot)")
Concept sources: csvs/unbound - numbers - armors.csv row "weaponslots: cc--sa--s / cc--sa--s--m / cc--sa--s--m--l"; csvs/unbound - loadout.csv "light ... comes with no additional slot; medium ... an additional medium slot; heavy ... a medium and a large slot", "default: ... do i take a medium disc launcher and a small chaingun with me, or the other way around".
Developer decision (2026-09-15): free placement under a per-suit capacity count, own plan (ISSUES "Config/front-end mini findings" (d)).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A loadout's weapon slots are numbered positions (slot 1..N, N = 2/3/4 for light/medium/heavy); what limits the pick is the suit's capacity -- one sidearm-class, one small-class, plus one medium-class (medium+) and one large-class (heavy) weapon -- wherever they sit. A heavy may put the mortar in slot 1 and a pistol in slot 4; the numbered keys keep selecting by position. The loadout screen can then show "used/capacity" counters per class (next plan). Closes ISSUES "Config/front-end mini findings" (d).

## Scope

- In: `InventorySlot` renamed to positions; `suitWeaponSlotCount`, `suitCapacity`, `capacityHolds`, `weaponFitsLoadout`; `validateLoadout`/`sanitizeLoadout` on the count rule; config keys `loadout_N_weapon_1..4`; `configs/default.loadouts.cfg`; every call site/test that named a category slot; HUD/loadout-screen labels "slot n"; scene_script `--weapons` doc; wire bump; tutorial/net fixtures.
- Out: the loadout screen redesign (next plan); the melee slot (stays fixed, always `k_melee`); the arm slot (unchanged: `k_arm`, capacity small, `arm_only` rule); more than one weapon per class per suit; changing `defaultLoadout`'s contents (only their positions are re-expressed).

## Current state

- `physics/loadout.hpp`: `InventorySlot {k_melee, k_sidearm, k_small, k_medium, k_large, k_arm}`; `categoryOfSlot` (identity for the first five, `k_small` for the arm); `suitHasSlot` (light up to small, medium up to medium, heavy up to large); `weaponCategoryFitsInventoryCategory` (ladder: a weapon fits any non-melee slot ranking at or above its category); `validateLoadout`/`sanitizeLoadout` per slot; `nthWeaponSlot` (n-th occupied non-melee, non-arm); `defaultSpawnSlot` (highest weapon category among occupied slots, ties to the higher index); `defaultLoadout` (light `{melee, pistol, disc_s, none, none, none}`, medium `{melee, pistol, chaingun_s, disc_m, none, none}`, heavy `{melee, shotgun, chaingun_s, disc_m, mortar, none}`).
- `physics/weapon.hpp` `weaponFitsSlot(t, suit, s)`.
- `config/game_config.hpp` `loadout_N_{name,suit,sidearm,small,medium,large,grenade_chassis,grenade_payload,arm_item,arm_weapon}`; `game_config_fields.cpp` descriptor rows; `app/loadout_config.cpp` maps the four members to `InventorySlot::k_sidearm..k_large`; `configs/default.loadouts.cfg`.
- `app/loadout_screen.cpp` labels "slot N (category)" via `slotCategoryLabel`, `k_weapon_slots`, `weaponOptionsForSlot(suit, slot)`; `app/loadout_stats.hpp` per-slot arrays; `render/hud.cpp` weapon rows (by occupied slot, `nthWeaponSlot` order); `serve/config_server.cpp` JS `loadoutGroupLabel`, `isLoadoutWeaponSlotField`.
- Files naming `InventorySlot::k_sidearm/k_small/k_medium/k_large` (grep 2026-09-15): `server/game_host_test.cc`, `server/game_server_test.cc`, `physics/{loadout,weapon_shape,projectile,weapon_pose,weapon,replay,physics_world}_test.cc`, `render/weapon_presentation_snapshot_test.cc`, `sync/{latched_input_buffer,serialization,state_history}_test.cc`, `testing/net_test_util.hpp`, `app/{loadout_config,loadout_stats,loadout_screen,tutorial_director,tutorial_boss,session,ego_context}_test.cc`, `app/tutorial_boss.hpp`, `app/loadout_config.cpp`, `app/loadout_screen.cpp`, `net/{net_session,messages}_test.cc`. `physics/weapon_shape.hpp` `heldMountForSlot`/`idleMountForSlot` key on category (`categoryOfSlot`) -- they must key on the WEAPON's category (`weaponSpec(weapons[slot]).slot`) after this plan.
- Snapshot format 30 after PLAN-mine-behaviour.

## Design

Modules: `physics` (`loadout.hpp`, `weapon.hpp`, `weapon_shape.hpp`, `weapon_pose.hpp` callers), `config`, `app` (`loadout_config`, `loadout_screen`, `loadout_stats` docs, `tutorial_boss.hpp`), `render/hud.cpp` (labels only), `serve` JS labels, `sync` (version), `configs/default.loadouts.cfg`, `tools/scene_viewer` docs, tests. No new dependency edge.

Slot model:
- `InventorySlot {k_melee, k_weapon_1, k_weapon_2, k_weapon_3, k_weapon_4, k_arm}`; `k_inventory_slot_count` stays 6, wire width unchanged.
- `suitWeaponSlotCount(suit)`: light 2, medium 3, heavy 4 (CSV weaponslots minus cc).
- `suitHasSlot(suit, s)`: melee/arm always; `k_weapon_n` iff `n <= suitWeaponSlotCount`.
- Capacity (`SuitCapacity{sidearm, small, medium, large}` counts): light {1,1,0,0}, medium {1,1,1,0}, heavy {1,1,1,1}.
- `capacityHolds(suit, weapons)`: for every class c in {large, medium, small, sidearm}: `count of non-melee, non-arm weapons with category >= c` `<=` `sum of capacity counts for classes >= c` (the cumulative ladder rule; melee weapons never count, `k_none` never counts). Example: heavy with two mediums and no large: mediums+larges = 2 <= 1 + 1 -> OK (one medium rides the large slot); three mediums: 3 <= 2 -> rejected.
- `validateLoadout`: per slot as before minus the category-per-slot test (range, `k_arm_throw`, suit has the slot, `arm_only` outside `k_arm`), plus `capacityHolds`; melee/arm/grenade/protector rules unchanged.
- `sanitizeLoadout`: per-slot clears as before; then walks `k_weapon_1..4` in order and clears any weapon whose addition breaks `capacityHolds` given the weapons kept so far (greedy, deterministic); rest unchanged.
- `weaponFitsLoadout(loadout, slot, t)`: `validateLoadout` of `loadout` with `weapons[slot] = t` restricted to the per-slot and capacity rules (ignores the melee/arm/grenade rules) -- the screen's live option filter.
- `weaponFitsSlot(t, suit, s)` is removed (its callers move to `weaponFitsLoadout`); `categoryOfSlot` is removed; `weaponCategoryFitsInventoryCategory` is removed.
- `nthWeaponSlot`/`defaultSpawnSlot`: unchanged bodies (they already iterate indices 1..4 by occupancy and weapon category).
- Mounts: `heldMountForSlot(slot, weapons)`/`idleMountForSlot(slot, weapons)` take the weapon array and key on `weaponSpec(weapons[slot]).slot` (a mortar in slot 1 still hangs on the back like a large weapon); `weaponBoxPoses` passes it. Pin: the default heavy loadout renders byte-identically (`weapon_presentation_snapshot_test`).
- Config: members `loadout_N_weapon_1..loadout_N_weapon_4` replace `_sidearm/_small/_medium/_large` (same count, same enum-choice fill: every table row's token plus "none" for all four -- filtering happens in the screen/JS, not in the schema); `default.loadouts.cfg` rewritten with the default loadouts at their old positions; the JS `loadoutGroupLabel` unchanged, `isLoadoutWeaponSlotField` unchanged (still "not `_suit`").
- Labels: loadout screen "slot 1".."slot 4" (no category); HUD unchanged (keys by occupancy).
- Wire: `k_snapshot_format_version = 31` (semantics of slot bytes changed; readers must not mix builds).
- `defaultLoadout` arrays keep the same weapons at the same indices (they satisfy the new rule).

### Public API sketch

```cpp
// physics/loadout.hpp
/// \brief One of a suit's six inventory slots: the melee slot, four numbered weapon POSITIONS
///   (`k_weapon_1..4`, no size of their own -- capacity is a per-suit count, `suitCapacity`),
///   and the arm slot. Declaration order is the wire/array index. A suit exposes
///   `suitWeaponSlotCount` of the four positions, always the lowest ones.
enum class InventorySlot : std::uint8_t { k_melee, k_weapon_1, k_weapon_2, k_weapon_3, k_weapon_4, k_arm };

/// \brief Weapon positions a suit has: light 2, medium 3, heavy 4 (armors CSV "weaponslots").
[[nodiscard]] constexpr std::uint8_t suitWeaponSlotCount(SuitType suit);

/// \brief Whether `suit` has slot `s`: melee and arm always; `k_weapon_n` iff `n <= suitWeaponSlotCount(suit)`.
[[nodiscard]] constexpr bool suitHasSlot(SuitType suit, InventorySlot s);

/// \brief How many weapons of each class a suit may carry across its positions.
struct SuitCapacity { std::uint8_t sidearm; std::uint8_t small; std::uint8_t medium; std::uint8_t large; };
/// \brief light {1,1,0,0}, medium {1,1,1,0}, heavy {1,1,1,1} (loadout CSV).
[[nodiscard]] constexpr SuitCapacity suitCapacity(SuitType suit);

/// \brief The capacity rule over `weapons`' four positions (melee and arm entries ignored,
///   `k_none` ignored): for each class c from large down to sidearm, the number of carried
///   weapons whose own `weaponSpec(w).slot` ranks >= c is at most the suit's capacity summed
///   over classes >= c. A melee-category weapon in a position always fails.
/// \pre Every entry is a valid WeaponType.
[[nodiscard]] constexpr bool capacityHolds(SuitType suit, std::array<WeaponType, k_inventory_slot_count> const& weapons);

/// \brief Whether putting `t` into `slot` of `loadout` keeps the per-slot rules (suit has the
///   slot; `k_none` always fits a slot the suit has; not `k_arm_throw`; `arm_only` only in
///   `k_arm`; a melee-category weapon only in `k_melee`) and `capacityHolds` -- the loadout
///   screen's live option filter. For `slot == k_arm`: `k_none`, an `arm_only` row, or a
///   sidearm/small-category row (unchanged from before this plan). Ignores the melee-not-empty,
///   grenade, protector and arm_item rules.
/// \pre `loadout.weapons` entries and `t` are valid WeaponTypes.
[[nodiscard]] constexpr bool weaponFitsLoadout(Loadout const& loadout, InventorySlot slot, WeaponType t);

// validateLoadout / sanitizeLoadout: docs rewritten per Design (per-slot rules + capacityHolds;
// sanitize's greedy left-to-right clear).

// physics/weapon_shape.hpp
/// \brief `heldMount(weaponSpec(weapons[slot]).slot)`, except `slot == k_arm` -> `k_right_shoulder`.
[[nodiscard]] constexpr WeaponMount heldMountForSlot(InventorySlot slot, std::array<WeaponType, k_inventory_slot_count> const& weapons);
/// \brief `idleMount(weaponSpec(weapons[slot]).slot)`, except `slot == k_arm` -> `k_back`.
[[nodiscard]] constexpr WeaponMount idleMountForSlot(InventorySlot slot, std::array<WeaponType, k_inventory_slot_count> const& weapons);

// config/game_config.hpp: std::string loadout_N_weapon_1 .. loadout_N_weapon_4 (N = 1..9),
//   replacing loadout_N_sidearm/small/medium/large; keys "loadout_N_weapon_k".
// app/loadout_screen.hpp: weaponOptionsForSlot(Loadout const& row, InventorySlot slot) --
//   k_none first, then every table row (excluding melee/arm_throw/none) with
//   weaponFitsLoadout(row, slot, t), table order.
```

## Acceptance criteria

- `InventorySlot` positions; `suitWeaponSlotCount` 2/3/4; `suitHasSlot` per position.
- `capacityHolds` accepts: heavy {mortar, pistol, chaingun_s, disc_m}, heavy {disc_m, disc_m, pistol, none} (one medium rides the large), medium {disc_m, pistol, chaingun_s}; rejects: light {disc_m, pistol}, medium {disc_m, disc_m, none}, heavy {mortar, mortar, none, none}, medium {pistol, pistol, pistol} (sidearms 3 > 3? -- three sidearms on a medium: count(>= sidearm) = 3 <= 1+1+1 = 3 -> ACCEPTED, this is the ISSUES (g) "a medium may carry three pistols" behaviour, kept).
- `validateLoadout`/`sanitizeLoadout` implement the rule; every `defaultLoadout` validates; sanitize of heavy {mortar, mortar, none, none} yields {mortar, none, none, none}.
- `weaponFitsLoadout` filters the screen's combos live (a medium in slot 1 of a medium suit leaves only sidearm/small options for slots 2-3).
- Mounts key on the weapon's own category; `weapon_presentation_snapshot_test` byte-identical for the default loadouts.
- Config keys renamed; `default.loadouts.cfg` rewritten; `default_config_files_test` green; `loadoutFromConfig`/`loadoutToConfig` round trip positions.
- Loadout screen labels "slot n"; the browser panel shows the new keys grouped as before.
- Wire 31; every listed test file compiles against the new enum names; `replay_test` byte-identical (the default loadouts' positions did not move).
- scene_script `--weapons` doc says "positions".
- ISSUES (d) closed by the orchestrator; (g) noted as kept by rule.

## Test contract

- `suitWeaponSlotCount`, `suitHasSlot` (all 18 suit x slot pairs), `suitCapacity` (3 rows) -- these are the contract.
- `capacityHolds`: the accept/reject list above plus: all-`k_none` true; melee weapon in a position false; `k_arm` entry ignored (a railgun in `k_arm` does not count against small).
- `validateLoadout`: each per-slot rule still rejects (out-of-range byte, `k_arm_throw`, a weapon in a position the suit lacks, `arm_only` outside arm); capacity rejects; melee/arm/grenade rules unchanged (existing tests adapted).
- `sanitizeLoadout`: greedy order (the FIRST over-capacity weapon survives, later ones clear); idempotent; output validates for a fuzz of all 27^4 position combinations on each suit (or a sampled subset of 2000, seeded).
- `weaponFitsLoadout`: the medium-in-slot-1 filter example; arm slot classes unchanged; `k_none` always fits an existing slot; a slot the suit lacks never fits anything but is irrelevant (returns false even for `k_none` -- document and test).
- `heldMountForSlot`/`idleMountForSlot`: a mortar in `k_weapon_1` -> the large mount; a pistol in `k_weapon_4` -> the sidearm mount; arm slot exceptions.
- `loadout_config_test`: round trip of a heavy with the mortar in slot 1; unknown token -> `k_none`.
- Must NOT be tested: the default loadouts' exact contents beyond "validate", the config file's text layout.

## Playtest steps

PLAYTEST "Free slots": `./play`, open N, heavy row: put the mortar in slot 1 and a pistol in slot 4; Save; spawn; confirm key 1 selects the mortar, key 4 the pistol, the mortar idles on the back and the pistol on the hip like before; the browser loadouts tab shows `loadout_3_weapon_1 = mortar`. Wrong: a second mortar accepted on a heavy; over-corrected: three pistols refused on a medium (they are allowed).

## Sequencing

1. `loadout.hpp` new model + `weapon.hpp` (`weaponFitsSlot` removed) + `loadout_test` rewrite + serialization version 31. Every other file that names the old enumerators is updated in the SAME commit (list in Current state) -- the tree must build.
2. `weapon_shape.hpp` mounts by weapon category + `weapon_pose` callers + snapshot test.
3. Config members/keys/descriptors + `loadout_config` + `default.loadouts.cfg` + tests.
4. Loadout screen labels/`weaponOptionsForSlot(Loadout, slot)` + JS (no change expected beyond keys) + scene_script doc + ISSUES/KEYS (KEYS row "Weapon slot 1-4" wording: "n-th occupied position").

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every new declaration.
- [x] Numbers sourced (CSV slot rows; capacity counts from the loadout CSV).
- [x] No new dependency edge.
- [x] `stepWorld` unaffected beyond the enum rename (no behaviour change; `replay_test` pins it).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
