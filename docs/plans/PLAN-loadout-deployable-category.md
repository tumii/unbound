# PLAN-loadout-deployable-category: protector and marker under a "Deployable" chassis

Status: ready
High pair: no
Backlog source: none; developer request in the planning session 2026-09-30: "put protector and marker deployables as category in the inventory menu, like when you select a grenade chasis, there is 'deployable' and then you can select protector (heavy only) or marker."
Concept sources: csvs/unbound - loadout.csv rows "arm-slot, all armors; usually grenades (# carried varies on armor), or deployables but also unique choices for replacing the arm are available" and "deployables, are an alternative to grenades and take up all grenade slots"; csvs/unbound - weapons - public summary.csv rows "(marker)" and "(protector)".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The loadout screen lists Protector and Marker beside Utility, Weapon and Grapple, as if they replaced the arm. They are what the utility arm carries instead of grenades, so they move under the utility arm: the chassis combo gains "Deployable", and the combo beside it then offers Protector (heavy only) and Marker.

## Scope

- In: arm combo options become Utility, Weapon, Grapple; it shows Utility while the arm holds a grenade, a protector or a marker.
- In: under Utility, the chassis combo lists the throwable chassis and, last, "Deployable". With a throwable chassis the second combo is the payload (as today); with Deployable it lists Protector and Marker, Protector disabled and labelled "Protector (heavy)" on a suit whose `armCapacity` for it is 0.
- In: pure helpers for those option lists and transitions, tested without ImGui.
- Out: the `Loadout` data, config keys and tokens (`loadout_N_arm_item` keeps "protector"/"marker"), `validateLoadout`, the right column's arm lines, tooltips for the deployables, the browser config UI.

## Current state

- `src/unbound/app/loadout_screen.cpp`: `drawArmItemCombo` (five options), `drawGrenadeChassisCombo` over `armThrowBehaviors()`, `drawGrenadePayloadCombo`; `drawSelectedRowEditor` writes through `setArmChoices(loadout, item, chassis, payload, fired)` then `sanitizeLoadout`.
- `unbound/game/loadout.hpp`: `armItem`, `armWeapon`, `setArmChoices`, `armThrowBehaviors`, `armThrowPayloads`; `unbound/game/arm.hpp`: `armCapacity` (protector 0/0/1, marker 1/2/2 for light/medium/heavy).
- `src/unbound/app/loadout_screen.hpp`: pure helpers beside `drawLoadoutScreen`, tested in `loadout_screen_test.cc`.
- STATUS: search "Loadout screen".

## Design

- Files: `src/unbound/app/loadout_screen.hpp/.cpp`, `loadout_screen_test.cc`. No new target or edge.
- Left column, arm block: line 1 `Arm: [Utility|Weapon|Grapple]` plus the weapon combo while Weapon. Line 2, only while the category is Utility: `Utility: [chassis...|Deployable] [payload | Protector/Marker]` (the label "Grenade:" becomes "Utility:").
- Transitions (all end in `setArmChoices` + `sanitizeLoadout`, `dirty = true`, `focused_slot.reset()`):
  - category -> Utility from Weapon/Grapple: `ArmItem::k_grenade` with the remembered chassis/payload (today's behaviour of picking "Utility");
  - chassis -> Deployable: `defaultDeployable()` unless the arm already is a deployable;
  - chassis -> a throwable chassis while a deployable is held: `ArmItem::k_grenade` with that chassis and the payload the screen's local `payload` holds (the default throwable's);
  - deployable combo pick: that `ArmItem`.
- Combo widths and Escape handling as the existing chassis combo (`closeComboOnEscape`).

### Public API sketch

```cpp
// app/loadout_screen.hpp
/// \brief The three choices of the loadout screen's arm combo.
enum class ArmCategory : std::uint8_t { k_utility, k_weapon, k_grapple };

/// \brief The arm combo entry `item` belongs to: `k_weapon` for `ArmItem::k_weapon`, `k_grapple`
///   for `ArmItem::k_grapple`, `k_utility` for every other item (grenade, protector turret,
///   marker turret, flag). Pure.
[[nodiscard]] constexpr ArmCategory armCategoryOf(ArmItem item);

/// \brief The arm combo's label: "Utility", "Weapon", "Grapple".
[[nodiscard]] std::string_view armCategoryLabel(ArmCategory category);

/// \brief The deployables the utility arm can carry instead of grenades, in combo order:
///   `k_protector_turret`, `k_marker_turret`.
[[nodiscard]] std::span<ArmItem const> deployableArmItems();

/// \brief Whether `item` is one of `deployableArmItems()`. Pure.
[[nodiscard]] constexpr bool isDeployableArmItem(ArmItem item);

/// \brief The deployable a switch to the "Deployable" chassis selects: `k_marker_turret` (every
///   suit carries at least one; `armCapacity(suit, k_marker_turret) >= 1` for every suit).
[[nodiscard]] constexpr ArmItem defaultDeployable();

/// \brief One entry of the utility arm's chassis combo: a throwable chassis, or, with `behavior`
///   empty, the "Deployable" entry.
struct UtilityChassisOption {
    std::optional<weapon::ImpactBehavior> behavior;
    constexpr bool operator==(UtilityChassisOption const&) const = default;
};

/// \brief The chassis combo's entries: one per `armThrowBehaviors()` element in that order, then
///   the Deployable entry last. Size `armThrowBehaviors().size() + 1`.
[[nodiscard]] std::vector<UtilityChassisOption> utilityChassisOptions();

/// \brief The entry's label: the capitalised `weapon::name` of its behavior (first letter upper
///   case, as the combo shows today), or "Deployable" for the entry without one.
[[nodiscard]] std::string utilityChassisLabel(UtilityChassisOption option);

/// \brief The chassis entry the row's arm shows: the Deployable entry when
///   `isDeployableArmItem(armItem(loadout))`; otherwise the behavior of `armWeapon(loadout)` when
///   that is an arm throwable, else of `weapon::k_default_arm_throw`.
[[nodiscard]] UtilityChassisOption utilityChassisOf(Loadout const& loadout);

/// \brief Whether `suit` may select `item` in the deployable combo: `armCapacity(suit, item) >= 1`.
/// \pre `isDeployableArmItem(item)`; `suit` valid.
[[nodiscard]] constexpr bool deployableSelectable(suit::SuitType suit, ArmItem item);

/// \brief The deployable combo's label for `item` on `suit`: "Protector" / "Marker"; the
///   protector reads "Protector (heavy)" when `!deployableSelectable(suit, item)`.
/// \pre `isDeployableArmItem(item)`; `suit` valid.
[[nodiscard]] std::string deployableLabel(suit::SuitType suit, ArmItem item);

/// \brief Applies a chassis combo pick to `loadout`'s arm and sanitizes it.
/// \detail The Deployable entry: the arm item becomes `defaultDeployable()` unless
///   `isDeployableArmItem(armItem(loadout))` already (then nothing changes). A throwable entry:
///   the arm becomes `ArmItem::k_grenade` with that behavior and `payload`. In both cases through
///   `setArmChoices` (fired weapon `k_none`) followed by `sanitizeLoadout`, so the result
///   satisfies `validateLoadout` whenever the input did.
/// \pre `armCategoryOf(armItem(loadout)) == ArmCategory::k_utility`.
void applyUtilityChassis(Loadout& loadout, UtilityChassisOption option,
                         weapon::PayloadType payload);
```

`drawLoadoutScreen`'s Doxygen replaces "an arm combo (Utility/Protector/Marker/Weapon/Grapple, a turret disabled on a suit whose `armCapacity` for it is 0) ... the grenade chassis and payload combos" by the layout in Design.

## Acceptance criteria

1. The arm combo offers exactly Utility, Weapon, Grapple on each of the three suits.
2. With Utility, the chassis combo's last entry is "Deployable" on each suit; the others are the throwable chassis in `armThrowBehaviors()` order.
3. Picking Deployable on light, medium and heavy yields a valid loadout holding the marker; the second combo then lists Protector and Marker.
4. Protector is disabled and labelled "Protector (heavy)" on light and medium, selectable and labelled "Protector" on heavy.
5. Picking a throwable chassis while a deployable is held returns to a grenade of that chassis; the payload combo is back.
6. A saved loadout with `arm_item` protector or marker opens showing Arm: Utility, chassis Deployable and that deployable.
7. Switching a heavy row holding the protector to light or medium leaves a valid row (existing `sanitizeLoadout` behaviour) and the combos show what the row then holds.
8. The modal fits without clipping at 720p and 1080p for the heavy suit (four weapon rows plus the two arm lines).
9. Config files written by Save are byte-compatible with today's keys and tokens.

## Test contract

`loadout_screen_test.cc`, no ImGui:
- `armCategoryOf`: every `ArmItem` value (six), one class per result.
- `utilityChassisOptions`: size relation to `armThrowBehaviors()`, order, Deployable last and exactly once.
- `utilityChassisLabel`: Deployable entry reads "Deployable"; a throwable entry equals the capitalised `weapon::name`.
- `utilityChassisOf`: default loadout (empty arm slot), each throwable chassis, protector, marker, a weapon arm (falls back to the default throwable's behavior).
- `deployableSelectable` / `deployableLabel`: every suit x both deployables; the relation to `armCapacity`.
- `applyUtilityChassis`: from a grenade to Deployable on each suit (result valid, `armItem == defaultDeployable()`); Deployable while already holding the protector on heavy (unchanged); from marker to each throwable chassis with each payload (arm weapon equals `weapon::armThrowWeapon(behavior, payload)`); result always passes `validateLoadout`. Precondition violation (weapon or grapple arm) is undefined, not tested.
- Smoke: heavy row whose arm holds the default throwable: Utility -> Deployable -> Protector (through `setArmItem`) -> chassis of the default throwable: every intermediate row valid, the final one equal to the starting row.
- Do not test: label strings other than the ones named above, combo widths, ImGui calls.

## Playtest steps

1. N, heavy row: Arm shows Utility; the Utility line's first combo ends with Deployable. Pick it: the second combo shows Marker; open it and pick Protector. Select, spawn, F places a protector.
2. Light row: Deployable -> the second combo lists "Protector (heavy)" greyed and Marker.
3. Pick chassis Sticky again: payload combo returns, arm line on the right reads a grenade count.
4. Save, reopen the game: the row still shows the deployable.
Wrong: Protector or Marker still listed in the Arm combo; an INVALID tag after any of these picks.

## Sequencing

1. Header declarations and definitions of the pure helpers; tests can be written against them. Builds alone.
2. `loadout_screen.cpp`: replace `drawArmItemCombo` and the chassis/payload block by the new layout; update `drawLoadoutScreen`'s Doxygen.
3. Art-critic picture of the loadout menu for a heavy row holding the protector and a light row holding the marker, 720p and 1080p.

Disjoint from every other 2026-09-30 plan; can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
