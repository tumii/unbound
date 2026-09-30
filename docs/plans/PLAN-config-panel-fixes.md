# PLAN-config-panel-fixes: HUD drag works again, a crosshair tab, deployables in the browser loadouts

Status: ready
High pair: no
Backlog source: the developer's request of 2026-10-01 in the planning conversation: "fix the hud html site not being able to drag anymore (it jumps to the line), make a rider for crosshairs (like we now have player and spectator hud rider)"; "html loadout menu does not yet have the deployables as chasis, ingame has it already, fix the descrepancy".
Concept sources: none changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Three fixes to the browser config panel (`--configure`, the "Edit in browser" button):
- A HUD element can be dragged on the preview again; today the page scrolls to the element's row on mouse-down and the drag jumps.
- The crosshair editor gets its own tab beside "player HUD" / "spectator HUD" instead of sitting under the HUD preview.
- The loadout cards offer the same arm choices as the in-game loadout screen: Utility → chassis (the throwable chassis plus "Deployable") → payload or deployable.

## Scope

- In:
  - `src/unbound/serve/config_server.cpp`: the embedded page's JS/CSS/HTML and `/loadout_tables`.
  - `src/unbound/serve/config_server.hpp`: the route/page doc.
  - New `unbound/game/deployable_choice.hpp` (`//unbound/game:deployable_choice`): the deployable choice rules moved out of `app/loadout_screen.hpp` so `serve` and `app` read one source.
- Out:
  - No in-game drag, no resize handles (ISSUES "HUD layout follow-ups").
  - The crosshair tab still opens the `default` crosshair file on page load; opening the file the layout's `file=` names is a follow-up.
  - No change to the loadout config keys or their grammar; no stats changes in the right column.

## Current state

- HUD drag (`config_server.cpp` JS):
  - `setupHudPreviewDrag` (l. ~693): `mousedown` hit-tests `hudElements`, calls `selectHudElement(hit.key, true)` and starts `hudDrag` at the canvas position of that moment.
  - `selectHudElement(key, fromPreview)` (l. ~656) does `row.scrollIntoView({block: 'nearest'})` when `fromPreview`. The rows (`#form-hud`) sit below the preview **and** the whole crosshair panel, so the page scrolls, the canvas moves under the still-pressed mouse and every `mousemove` offset is measured against the moved canvas: the element jumps.
- HUD kinds: buttons `hud-kind-player` / `hud-kind-spectator` call `setHudLayoutKind(kind)`; `applyHudLayoutKind()` hides the other kind's rows and disables the active button. The crosshair panel `#crosshair-panel` (cfg bar `#cfg-crosshair`, preview `#crosshair-preview`, selectors, `#form-crosshair`) is always visible between the HUD preview and `#form-hud`.
- Loadout cards (`renderLoadoutCard`, l. ~1588):
  - `arm` select over every `loadoutTables.arm_items` entry (grenade shown as "Utility", protector, marker, weapon, grapple);
  - `arm weapon` while `weapon`; `chassis` + `payload` while `grenade`.
  - No "Deployable" chassis, no deployable combo, no suit gating of the protector.
- In-game (`src/unbound/app/loadout_screen.hpp`):
  - "Arm:" category combo (`armCategoryLabel`: Utility/Weapon/Grapple);
  - under Utility, a chassis combo (`utilityChassisOptions()`: every `armThrowBehaviors()` entry, then "Deployable") and beside it the payload combo (throwable chassis) or the deployable combo (`deployableArmItems()` = protector, marker; label `deployableLabel(suit, item)`, "Protector (heavy)" and disabled when `!deployableSelectable(suit, item)`).
  - `applyUtilityChassis`: Deployable → `defaultDeployable()` (= marker) unless a deployable is already held; a throwable chassis → `k_grenade` with that chassis and the row's payload.
  - `isDeployableArmItem`, `defaultDeployable`, `deployableSelectable`, `deployableArmItems`, `deployableLabel` live in `app/loadout_screen.{hpp,cpp}`; `serve` may not depend on `app`.
- `/loadout_tables` (`loadoutTablesJson`, l. ~2269): `arm_items[{token, name, flag_capable, capacity{light,medium,heavy}}]`, `chassis[{token, description}]` (impact, bouncy, sticky, hover, placed; the same set and order as `armThrowBehaviors()`), `payloads[...]`.
- Config keys per card: `loadout_N_arm_item` (grenade|protector|marker|weapon|grapple), `loadout_N_arm_weapon`, `loadout_N_grenade_chassis`, `loadout_N_grenade_payload`.

## Design

### Drag fix

- `mousedown` on the preview selects the hit element **without** scrolling (`selectHudElement(key, false)`), then starts the drag as today.
- `mouseup` of a press that did not move (`!hudDrag.moved`) calls a new `revealHudRow(key)`.
- `#form-hud` becomes its own scroll box (CSS `max-height: 45vh; overflow-y: auto`), and `revealHudRow` scrolls **only that box** (sets `form.scrollTop` so the row is inside it). It never calls `scrollIntoView`, so the window and the canvas never move.
- A click on empty canvas deselects as today.

### Crosshair tab

- A third kind button `<button class="small" id="hud-kind-crosshair" onclick="setHudLayoutKind('crosshair')">crosshairs</button>` after the two HUD buttons.
- `applyHudLayoutKind()`:
  - kind `crosshair` shows `#crosshair-panel` and hides the HUD preview canvas `#hud-preview`, the undo button `#hud-undo` and `#form-hud`;
  - kinds `player`/`spectator` show those three and hide `#crosshair-panel`;
  - the active kind's button is disabled (all three).
- `hudElementsFromValues` and the drag work only on the two HUD kinds (a crosshair kind yields no HUD elements).
- `#crosshair-panel` moves in the HTML to after `#form-hud`, so the HUD kinds show preview then rows with nothing in between.

### Deployables in the browser loadout

- New leaf `unbound/game/deployable_choice.hpp` (`//unbound/game:deployable_choice`, deps `:arm`, `:arm_item`, `//unbound/common:suit`), in `inline namespace game`. Moved **verbatim in behaviour** from `app/loadout_screen`:
  - `deployableArmItems()`, `isDeployableArmItem(item)`, `defaultDeployable()`, `deployableSelectable(suit, item)`;
  - `deployableLabel(suit, item)` now returns `std::string_view`, since its three values are literals.
  - `app/loadout_screen.hpp` includes it and adds `using` declarations in `unbound::app` for the five names, so every existing caller and test compiles unchanged. `app:loadout_screen` gains the dep.
- `/loadout_tables`:
  - each `arm_items` entry gains `"deployable": isDeployableArmItem(item)`, and only for deployables `"deployable_label": {"light": ..., "medium": ..., "heavy": ...}` (`deployableLabel` per suit);
  - top level gains `"default_deployable": armItemToken(defaultDeployable())`;
  - `serve` gains the dep on `//unbound/game:deployable_choice`.
- `renderLoadoutCard`, the arm rows mirror the in-game screen:
  - `arm` select with three options: `utility` ("Utility"), `weapon` ("Weapon"), `grapple` ("Grapple").
    - Shown value: `utility` when `arm_item` is `grenade` or a deployable.
    - Picking Utility from Weapon/Grapple sets `arm_item = grenade` (chassis/payload keys keep their remembered values).
  - While Weapon: the `arm weapon` select as today.
  - While Utility: a `chassis` select with one option per `loadoutTables.chassis` entry (label `titleCaseToken`) plus a last option `deployable` ("Deployable").
    - Shown value: `deployable` when `arm_item` is a deployable, else `grenade_chassis`.
    - Picking `deployable` sets `arm_item = default_deployable` unless `arm_item` already is a deployable.
    - Picking a throwable chassis sets `arm_item = grenade` and `grenade_chassis` to it.
  - Beside the chassis while it is a throwable: the `payload` select as today.
  - While it is `deployable`: a `deployable` select over the deployable arm items, labelled `deployable_label[suit]`. An option whose `capacity[suit] < 1` is `disabled`. Picking one sets `arm_item` to it.
  - Changing the suit to one that cannot carry the selected deployable sets `arm_item = default_deployable`. This mirrors `sanitizeLoadout` in-game; the game repairs it on load anyway.
- Right column: `loadoutArmLine` already handles protector/marker; `loadoutGrenadeLines` shows nothing under a deployable (unchanged).

### Public API sketch

```cpp
// unbound/game/deployable_choice.hpp
/// \brief The deployables the utility arm can carry instead of grenades, in combo order:
///   k_protector_turret, k_marker_turret.
[[nodiscard]] std::span<ArmItem const> deployableArmItems();

/// \brief Whether `item` is one of deployableArmItems(). Pure.
[[nodiscard]] constexpr bool isDeployableArmItem(ArmItem item);

/// \brief The deployable a switch to the "Deployable" chassis selects: k_marker_turret (every
///   suit carries at least one: armCapacity(suit, k_marker_turret) >= 1 for every suit).
[[nodiscard]] constexpr ArmItem defaultDeployable();

/// \brief Whether `suit` may select `item`: armCapacity(suit, item) >= 1.
/// \pre isDeployableArmItem(item); `suit` valid.
[[nodiscard]] constexpr bool deployableSelectable(suit::SuitType suit, ArmItem item);

/// \brief "Protector" for k_protector_turret, "Marker" for k_marker_turret; the protector reads
///   "Protector (heavy)" instead when !deployableSelectable(suit, item).
/// \pre isDeployableArmItem(item); `suit` valid.
[[nodiscard]] constexpr std::string_view deployableLabel(suit::SuitType suit, ArmItem item);
```

`serve/config_server.hpp` endpoint comment:
- `GET /` gains: "The hud tab has three kind buttons with ids `hud-kind-player`, `hud-kind-spectator` and `hud-kind-crosshair`; the crosshair editor is the element with id `crosshair-panel`."
- `GET /loadout_tables` gains: "`arm_items` entries carry `"deployable"` (bool, `isDeployableArmItem`) and, when true, `"deployable_label":{"light","medium","heavy"}` (`deployableLabel` per suit); the object carries `"default_deployable"` (`armItemToken(defaultDeployable())`)."

## Acceptance criteria

1. Dragging any HUD element (player and spectator layouts) moves it smoothly under the mouse; the page does not scroll during the press, at any window height.
2. A click without movement highlights the element's row and scrolls only the rows box to show it.
3. The hud tab has three kind buttons. "crosshairs" shows only the crosshair editor; each HUD kind shows only its preview, undo button and rows.
4. For every suit, the browser card offers exactly the in-game choices: Utility/Weapon/Grapple; under Utility the chassis list plus Deployable; under Deployable, Protector and Marker with the protector disabled and labelled "Protector (heavy)" where the suit cannot carry it.
5. Every browser pick writes the same `loadout_N_*` values the in-game screen would, and a file saved from the browser loads in-game with the same arm shown.
6. `app/loadout_screen` tests pass unchanged; `serve` reaches nothing in `app`.

## Test contract

- `deployable_choice`: the moved functions' existing tests move with them or stay in `app` through the using-declarations. Add `game`-level tests: the list and its order, `isDeployableArmItem` over every `ArmItem`, `deployableSelectable` against `armCapacity` for every suit × deployable, the label relation (the "(heavy)" form exactly when not selectable).
- `/loadout_tables` (`config_server_test.cc`): every `arm_items` entry has `deployable` matching `isDeployableArmItem`; deployables carry `deployable_label` per suit equal to `deployableLabel`; `default_deployable` equals the token of `defaultDeployable()`.
- `GET /`: the page contains the three `hud-kind-*` ids and `crosshair-panel`.
- JS behaviour (drag, tab switching, card logic) is not unit-testable in this repo: covered by the playtest steps.
- Do not test: CSS values, layout pixel positions.

## Playtest steps

1. `./play --configure`, hud tab, player HUD. Make the browser window short (about 700 px) so the page scrolls.
   - Drag the health bar and the crosshair marker. Correct: they follow the mouse, the page does not move. Wrong: the page jumps to the rows.
   - Click an element without moving. Correct: its row lights up and the rows box scrolls to it; the preview stays put.
2. Switch player HUD → spectator HUD → crosshairs → player HUD. Correct: each shows only its own editor. Edit a crosshair line and save: the preview and file update as before.
3. Loadouts tab.
   - Card 1 light: Arm Utility, chassis Deployable. Correct: the deployable select shows Marker; Protector reads "Protector (heavy)" and cannot be picked.
   - Switch the suit to heavy: Protector becomes pickable. Pick it, Save.
   - Start a game with that config and open N: the in-game screen shows Utility / Deployable / Protector.

## Sequencing

1. `unbound/game/deployable_choice.hpp` plus BUILD plus tests; `app/loadout_screen` switches to it with using-declarations (green).
2. `/loadout_tables` fields plus serve BUILD dep plus `config_server_test`.
3. JS: loadout card arm rows.
4. JS/CSS: drag fix (scroll box, `revealHudRow`).
5. JS/HTML: crosshair kind button, panel move, `applyHudLayoutKind`; page-id test.

Same file as PLAN-config-default-guard and PLAN-advanced-options (`config_server.cpp`): run this one first, and not in parallel with those two. Parallel with PLAN-fov-sensitivity-and-spawn-key, PLAN-marker-turret-fixes, PLAN-mortar-arming and PLAN-ski-dish-and-disc-glow.
Orchestrator: MAP.md `unbound/game` gains `deployable_choice.hpp`; `scripts/dependency_rules.txt` needs no change (`serve -> game` exists).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (45vh is a layout choice, not a tuning value).
- [x] No new dependency edge at package level (`serve -> game`, `app -> game` exist); new target edges named.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
