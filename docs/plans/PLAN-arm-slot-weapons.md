# PLAN-arm-slot-weapons: side arms fit the side-arm slot and nowhere else

Status: ready
Pair: normal (a decode-range change and a kernel hash update, otherwise a rule in one header and its consumers)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "ball launcher ball gets stuck on self on arm slot", "shotgun on arm slot reloads with left arm (very strange animation)"
Concept sources: guidance/unbound - loadout.csv row "sidearm (sa),all armors; plenty unique weapons to choose from, some (very few) armor specific weapons"; guidance/unbound - armors - public summary.csv row "side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time"; guidance/unbound - weapons - public summary.csv row "general,in this category there are quite some unique choices [...]; side arms are mounted to the right arm, always ready". No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans, in this order: this one, then `PLAN-sidearm-carrier-cases.md`, then `PLAN-wrist-crossbow.md`. The wrist-laser finding moved to the draft `PLAN-wrist-laser-reload.md`.

## Goal

The developer's rule: a side arm is equipped on the side-arm slot and nowhere else. It matches the concept (a side arm lives on the right forearm, always ready) and removes both arm-slot findings at the root: a ball launcher or a shotgun can no longer sit on the utility arm. It also reverses the earlier "a medium may carry three pistols" call, recorded as open item (a) of issue 26-09-07-18.

## Scope

- In:
  - A loadout holds at most `capacity.sidearm` side-arm-category weapons in the numbered positions (every suit: 1), so a side arm always rides the side-arm carrier.
  - The utility arm no longer takes a side arm. It still takes small guns, the railgun and every arm item.
  - The rule holds in every place a loadout is built or checked: in-game loadout screen, config choices, browser config page, server admission, wire decode, tutorial booths.
  - New pure predicate `carrierTakes`, which the next plan reads, so that plan need not edit `loadout.hpp`.
  - Snapshot format bump for the decode-range change, with the kernel hash that follows from it.
  - The info page's slot sentence.
  - Scene scripts that spell a now-invalid loadout.
- Out (non-goals and follow-ups):
  - Removing the now-unreachable side-arm cases from the arm and hold searches: `PLAN-sidearm-carrier-cases.md`.
  - The two new weapons: `PLAN-wrist-crossbow.md`.
  - The wrist laser during a reload: `PLAN-wrist-laser-reload.md` (draft).
  - Deleting code paths for side arms on the arm or on a small carrier. `carrierClass`, the rail and hold code stay general and keep answering raw arrays.
  - A small gun's position relative to a side arm: positions stay unsized.
  - Small guns on the arm stay, including the small impalers.

## Current state

- `unbound/game/loadout.hpp`:
  - `capacityHolds` is a cumulative ladder: side arms may ride any larger carrier. The test `MediumAcceptsThreePistolsAcrossAllThreePositions` pins that, and issue 26-09-07-18 (a) names it.
  - `fitsArmSlot` admits side-arm and small categories. `weaponFitsLoadout`, `validateLoadout` and `sanitizeLoadout` read both, so they follow without code changes.
  - `armWeaponForChoices` already falls back to the railgun for a `fired` weapon the arm rejects. `carrierClass` needs no change: under the new `capacityHolds` every side arm gets `k_side_arm`.
- `src/unbound/config/loadout_config.cpp` (~line 218): the `loadout_N_arm_weapon` choices list side arms explicitly. `loadoutFromTokens` runs `setArmChoices` and `sanitizeLoadout`, so an old `arm_weapon = pistol` reads as the railgun and a second side arm is dropped.
- `src/unbound/serve/config_page/config_page.html`: `loadoutCapacityHolds` mirrors `capacityHolds` in JS (~line 1500), `loadoutArmWeaponOptions` mirrors the arm filter (~line 1545).
- `src/unbound/tutorial/course.cpp` `boothEquip`: a side-arm booth always writes `k_weapon_1`. With the small gun in position 1 and the side arm in position 2 (a legal loadout), the result now holds two side arms and would be refused with a false `k_needs_heavy`.
- `src/unbound/sync/serialization.cpp` (~line 188) rejects an `arm_weapon` that is not `fitsArmSlot`, so this is a decode-range change: `k_snapshot_format_version` 70 goes to 71 (STATUS "Current versions"). The version byte is in the stream `physics/kernel_identity_test.cc` hashes, so `k_kernel_identity_hash` changes with it.
- `src/unbound/server/game_server.cpp` `setAgentArm` guards with `fitsArmSlot` and follows without change.
- Issues touched: 26-09-07-18 (item (a) is decided by this plan), 26-10-18-09 (item (d) names an arm-slot pistol). Both stay open for their other items.

## Design

- Modules touched: `game` (rule), `config`, `serve`, `tutorial`, `sync`. No new dependency edge.
- Threads: none. `stepWorld` is unchanged for every legal input; the hash moves only through the version byte.
- Config: no new key. `loadout_N_arm_weapon` loses four choices. Personal config files repair on load (railgun or dropped position), as the existing `sanitizeLoadout` path does; no migration code (GUIDELINES "On-disk formats").
- Wire: `k_snapshot_format_version` 71. Old recordings and peers fail, as for every bump.
- `capacityHolds`: the side-arm count gets its own check and leaves the ladder. The old fourth check (total against total) is then implied, so it is deleted.

  ```cpp
  if (n_sidearm > cap.sidearm) return false;
  if (n_large > cap.large) return false;
  if (n_large + n_medium > cap.large + cap.medium) return false;
  if (n_large + n_medium + n_small > cap.large + cap.medium + cap.small) return false;
  return true;
  ```

- `boothEquip`: a side-arm booth fills the numbered position already holding a side arm (lowest such position), else `k_weapon_1`. Every other booth keeps `boothSlot`.
- JS mirror: `used[0] > capacity[0]` fails at once; the summed loop runs over classes 3 down to 1. `loadoutArmWeaponOptions` filters on `weapon.category === 'small'` alone, and both comments say the same.
- Info page text, `info_page.html` card `equipment-stat-slots`: "Every suit carries a sidearm and a small weapon; larger suits add medium and large slots, and a larger slot also takes a smaller weapon, except a sidearm: it fits the sidearm slot only."

### Public API sketch

`unbound/game/loadout.hpp`:

```cpp
/// \brief The capacity rule over `weapons`' four positions (`k_weapon_1..4`; the melee and arm
///   entries are ignored, `k_none` is ignored). Side arms: their count is at most
///   `capacity.sidearm`; a side arm rides the side-arm carrier and no other. Small, medium and
///   large: for each class c from large down to small, the number of carried weapons whose own
///   category ranks >= c is at most the suit's own capacity summed over classes >= c. A
///   melee-category or arm-category weapon parked in a position always fails.
/// \pre Every entry of `weapons` is a valid `weapon::WeaponType`; `suit` is a valid suit.
/// \detail Examples: heavy with two mediums and no large: 2 <= 1 + 1, one medium rides the large
///   carrier; three mediums: 3 <= 2 is false. Any suit with two side arms: false, whatever is free.
[[nodiscard]] constexpr bool capacityHolds(suit::SuitType suit,
                                           SlotWeapons const& weapons);

/// \brief Whether a valid loadout can put a weapon of category `own` on a carrier of class
///   `carrier`, ignoring how many carriers a suit has.
/// \detail `own == k_side_arm`: only `carrier == k_side_arm`. `own == k_small`: `k_small`,
///   `k_medium`, `k_large` or `k_arm`. `own == k_medium`: `k_medium` or `k_large`.
///   `own == k_large`: `k_large`. False for every other `own` (`k_melee`, `k_arm`, `k_none`,
///   `k_count`) and for `carrier` of `k_none`, `k_melee` or `k_count`. Agrees with `carrierClass`
///   on every set `capacityHolds` accepts, and with `fitsArmSlot` on `k_side_arm`, `k_small`,
///   `k_medium` and `k_large` weapons. Pure, constexpr.
[[nodiscard]] constexpr bool carrierTakes(weapon::WeaponCategoryType carrier,
                                          weapon::WeaponCategoryType own);

/// \brief Whether `t` may sit in the arm slot: an arm item (throwable, grapple, protector,
///   marker), the railgun, or a small-category weapon. Never a side arm, a medium or large weapon,
///   `k_none` or `weapon::WeaponType::k_flag_throw`.
[[nodiscard]] constexpr bool fitsArmSlot(weapon::WeaponType t);
```

Doxygen updates with no signature change, each dropping a side-arm-on-the-arm or several-side-arms claim:

- `InventorySlot` and `Loadout`: "the railgun, or a small weapon the arm fires".
- `armItemForWeapon`: same wording.
- `carrierClass`: the example "medium with a pistol in positions 1..3" stays, marked as a raw array `capacityHolds` rejects. Add: "when `capacityHolds` holds, a side arm's class is `k_side_arm`".
- `slotSwitchDuration`: replace the pistol-on-a-small-carrier example with "the slot the side-arm carrier carries is the fast one".
- `defaultSpawnSlot`: the tie example uses two small weapons.
- `armWeaponForChoices`: `k_weapon` keeps `fired` only if it is no arm item and `fitsArmSlot`, so a side arm reads as `k_railgun`.
- `capacityHolds`: drop the link `(ISSUE 26-09-07-18)`.

`src/unbound/tutorial/course.hpp`:

```cpp
/// \brief Weapon booth `booth.weapon` taken by a `suit` holding `weapons` (loadout form: the
///   k_arm entry is the arm weapon, k_none for the default throw) with `current_slot` equipped.
/// \detail The slot: k_arm for a k_arm_weapon booth; for a k_weapon booth by weapon::category:
///   side arm the lowest of k_weapon_1..4 already holding a side-arm-category weapon, else
///   k_weapon_1; small k_weapon_2, medium k_weapon_3, large k_weapon_4, melee k_melee, arm k_arm.
///   The rest as today: validateLoadout(Loadout{suit, new}) accepts, or the refusal names the suit
///   that would, weapons and current_slot unchanged. Pure.
/// \pre booth.kind is k_weapon or k_arm_weapon; validateLoadout(Loadout{suit, weapons});
///   weapons[current_slot] != k_none.
[[nodiscard]] BoothResult boothEquip(
    Booth const& booth, suit::SuitType suit,
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
    std::uint8_t current_slot);
```

`src/unbound/sync/serialization.hpp`: `k_snapshot_format_version = 71`. Its Doxygen for the agent decode already says "not `fitsArmSlot`", so it needs no wording change.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/game/loadout.hpp` | `//unbound/game:loadout` | 597 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 108 |

The tree has 979 cc and py targets. `loadout.hpp` reaches most of the tree, so it is edited in steps 1 and 2 only, and every later step works in `config`, `serve`, `tutorial` and `tools`.

Expected size: 8 production files, 5 test files, 3 scene scripts, 2 issue files, about 50 coder turns. That is over the "about a dozen files" guide and spans five modules. Accepted: every change is one to five lines, and the rule cannot land without its consumers or the fixtures that break with it.

## Acceptance criteria

1. On each of light, medium and heavy, a loadout with two side-arm-category weapons in any two positions fails `capacityHolds` and `validateLoadout`, and `sanitizeLoadout` keeps the left one.
2. On each suit, every side-arm-category weapon fails `fitsArmSlot`, `weaponFitsLoadout(…, k_arm, w)` and `validateLoadout` in the arm slot, and `sanitizeLoadout` empties the arm slot.
3. On each suit, every small-category weapon passes `fitsArmSlot`, and the railgun, grapple and every throwable still pass; the protector and marker still follow `armCapacity`.
4. The small, medium and large ladder is unchanged: a heavy may carry three small guns or two medium guns; a light may not carry two small guns.
5. `defaultLoadout` of every suit still validates.
6. `carrierTakes` matches its table, and agrees with `carrierClass` on every loadout `capacityHolds` accepts.
7. `loadout_N_arm_weapon` choices list no side arm. A config with `arm_item = weapon`, `arm_weapon = pistol` loads as the railgun.
8. The in-game loadout screen and the browser config tab offer no second side arm and no side arm on the arm, on every suit.
9. A tutorial side-arm booth, taken by a player whose side arm sits in position 2, replaces that side arm and is not refused.
10. `k_snapshot_format_version` is 71; a snapshot whose agent carries a side arm as `arm_weapon` fails to decode.
11. `k_kernel_identity_hash` is updated, and the commit message says it follows the snapshot format bump.
12. The info page's `equipment-stat-slots` card carries the new sentence.
13. `tools/run_tests.sh` and the three merge gates pass, and each changed scene script parses.

## Test contract

Do not test: suit capacity numbers as literals (read `suit::describe`), tuning values, the exact hash.

- `capacityHolds`
  - Classes: for each suit, side-arm count 0, 1, 2; a side arm plus every filling of the other positions the suit has.
  - Boundaries: exactly `capacity.sidearm` side arms with every carrier full.
  - Small rides up: two smalls on medium, three on heavy. Medium rides up: two mediums on heavy.
  - Rejected: a melee or arm-category weapon in a position.
  - Expect the arm and melee entries to be ignored: a side arm in the raw arm entry does not affect the result.
- `carrierTakes`: every (carrier, own) pair over `WeaponCategoryType`, against the table in its `\detail`. Relation: for every loadout of a generated set with `capacityHolds` true, every occupied position satisfies `carrierTakes(carrierClass(...), category(weapon))`.
- `fitsArmSlot`: every row of `k_weapons`, partitioned by category. `k_none` and `k_flag_throw` are false.
- `weaponFitsLoadout`:
  - `k_arm` with a side arm false on every suit.
  - A second side arm into a free position false.
  - Replacing the only side arm in its own position true.
- `validateLoadout`, `sanitizeLoadout`: each of the two invalid shapes on each suit. `validateLoadout(sanitizeLoadout(x))` holds for each. The left side arm survives, by position order.
- `armWeaponForChoices`: `k_weapon` with every side arm is `k_railgun`; with a small gun it is that gun.
- `boothEquip`:
  - Side arm in position 1: position 1 replaced.
  - Side arm in position 2 with a small gun in position 1: position 2 replaced, `current_slot` that position.
  - No side arm held: position 1 replaced.
  - Small, medium and large booths unchanged, refusals included.
- Serialization: an agent with `arm_weapon` a side arm fails `decode`; with a small gun it round-trips.
- Smoke: tokens for a heavy with `weapon_1 = pistol`, `weapon_2 = shotgun`, `arm_item = weapon`, `arm_weapon = thumper` go through `loadoutFromTokens`. The result validates, holds the pistol alone among side arms, and its arm weapon is the railgun. Spawn it through `GameServer` and assert the agent's `arm_weapon`.

Existing suites this plan forces to change (the coder edits them to follow the rule and lists them for the tester's audit):

- `unbound/game/loadout_test.cc`: `MediumAcceptsThreePistolsAcrossAllThreePositions` becomes a rejection, `ArmSlotAcceptsArmOnlySidearmAndSmallButRejectsMediumAndLarge` flips the side-arm expectation, and the fixture at line ~777 moves its side arm.
- `unbound/game/loadout_stats_test.cc` lines ~141, ~551: the arm pistol becomes `k_disc_launcher_s`.
- `src/unbound/physics/authored_actions_test.cc` line ~1653: `k_pistol` becomes `k_disc_launcher_s`.
- `src/unbound/app/loadout_config_test.cc` line ~131: `pistol` is absent, a small gun present.
- `src/unbound/tutorial/course_test.cc`: gains the booth classes above.

## Playtest steps

- P-WPN (new step), `./play --host`, each suit, loadout screen `L`: the side-arm list shows no second side arm once one is chosen; swapping the chosen one for another side arm in its own row works. Arm row, item Weapon: small guns and the railgun only. Wrong: a side arm offered twice, or on the arm. Over-corrected: small guns gone from the arm, or a heavy unable to carry three small guns.
- Browser config (`./play --configure`), Loadouts tab, each suit: the same lists; the arm-weapon select shows small guns only, with the railgun chosen when an old config said `pistol`.
- Tutorial armory: pick a loadout with a small gun in position 1 and the pistol in position 2, then step on the shotgun booth: the shotgun replaces the pistol, with no "needs heavy" message.

The orchestrator also retires the arm-slot parts of P-WPN-17, P-WPN-38, the medium arm-slot-pistol line in the arm section of PLAYTEST, and the matching STATUS "Loadout" sentence.

## Sequencing

1. `loadout.hpp`: add `carrierTakes` and its test. Green.
2. `loadout.hpp` `capacityHolds`, `fitsArmSlot` and the Doxygen list; `serialization.hpp` version 71; `kernel_identity_test.cc` hash; the four fixture suites above. One commit: the rule, the bump and the fixtures only build green together.
3. `loadout_config.cpp` choices and the `config_page.html` mirror.
4. `boothEquip` with its Doxygen.
5. Info page sentence.
6. Scene scripts:
   - `tools/scene_viewer/scenes/rails_b_medium_pistol_draw.sh`: the arm weapon becomes `disc_launcher_s`, renamed `rails_b_medium_small_draw.sh`, comments rewritten.
   - `weapons_pips_a.sh`: `--weapons melee,pistol,impaler_s,impaler_m`, firing the small impaler where it fired the shotgun, comments rewritten (the pip row checks stay).
   - `held_b_steady_release.sh`: delete the heavy thumper block and its comments. It spells two side arms, and the heavy's thumper has an empty steady interval anyway.
7. Issues: in `docs/issues/low-26-09-07-18-weapon-rule-decisions.md` delete item (a) and its "Where" mention; in `low-26-10-18-09-arm-slot-gun-on-crown-and-hud.md` delete the arm-slot pistol clause of item (d); remove the `ISSUE 26-09-07-18` comment on the rewritten test.

Runs alone: `PLAN-sidearm-carrier-cases.md` and `PLAN-wrist-crossbow.md` both depend on it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan's excess over the size guide is stated and accepted.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
