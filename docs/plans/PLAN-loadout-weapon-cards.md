# PLAN-loadout-weapon-cards: every weapon's stats on the loadout screen, with a diff on hover

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - menus.csv row "loadouts,select your armor, your equipment, tune it, name it, put it into one of your unlimited ... slots"; csvs/unbound - loadout.csv row "default,most weapons are available as small, medium and large variant. The larger versions usually grow in dps. This means you have to decide ..."; docs/GUIDELINES.md "Data, one source of truth".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog line, quoted:

> * loadout menu shall give tooltips for all the selected weapons (will lead to scrolling in low resolutions for heavy armor, accepted) and show a diff view while hovering over weapon in slot/in selection menu

Developer decision 2026-09-26: the "tooltips" are stats cards in the right column, one per occupied slot, scrolling when they overflow. Hovering an option in a slot's weapon list previews it in that slot's card with signed deltas against the current occupant.

## Precondition: runs after PLAN-client-actions

Client-actions does not touch the loadout screen, but it renames `PlayerState` loadout fields. Nothing here reads `PlayerState`. **Step 0:** re-read `app/loadout_panel_model.hpp`, `app/loadout_screen.{hpp,cpp}` and `physics/loadout_stats.hpp` on that `main`. If PLAN-client-session-fixes has landed, its Escape handling and window title are in `loadout_screen.cpp` and `main.cpp`: keep them.

## Goal

Choosing a weapon means comparing it. Today the right column shows only the weapon of the last edited slot, so a player can never see the whole loadout's firepower at once or what a swap would change. After this plan the right column lists every equipped weapon's numbers. Hovering a candidate in a slot's list shows that candidate in place, with the change of every number against what the slot holds now, coloured by whether it is an improvement.

## Scope

- In:
  1. `LoadoutPanelModel::weapon_lines` is replaced by `weapon_cards`: one card per occupied weapon slot (melee, each numbered position the suit has, and the arm while it fires a weapon), in slot order.
  2. A `SlotPreview` (slot + hovered weapon) replaces that slot's card with the hovered weapon's lines. Each numeric line carries a signed delta against the current occupant and a better/worse sense.
  3. The loadout screen records the hovered option of each weapon, melee and arm-weapon combo list per frame. Hovering a closed combo highlights (focuses) its card. The right column scrolls vertically when the cards do not fit.
- Out: suit and arm-item radio and combo previews, grenade chassis and payload previews (their description lines stay as today), the browser config page, new stats.

## Current state

- `app/loadout_panel_model.hpp`: `LoadoutPanelModel{suit_lines, capacity_rows, weapon_lines, arm_lines, grenade_lines, warning}`. `weapon_lines` is empty without a focused slot. Otherwise it holds the focused weapon's name, "dps N", "per hit N", "rate R/s" (two decimals), "speed N km/h", "splash S m" (one decimal, omitted at 0), "magazine M, reload R s" (reload one decimal, omitted when no magazine), or `meleeStatLines(...)` for the melee slot. `loadoutPanelModel(row, focused_slot)` is pure.
- `physics/loadout_stats.hpp`: `WeaponStats` (`dps`, `shot_damage`, `shots_per_second`, `muzzle_speed_kph`, `splash_radius_m`, `magazine`, `magazine_reload_s`, `name`), `LoadoutStats::weapons` (per `InventorySlot`, `nullopt` for empty and for the plain melee blade), `weaponStats(t)` (pre: `pellets > 0`), `meleeStatLines(t)`.
- `app/loadout_screen.cpp`: combos `##w` (weapon positions and the arm weapon), `##melee`, `##chassis`, `##payload`, `##arm`, each built from `BeginCombo` + `Selectable`. `noteLoadoutEdit` sets `focused_slot`. `drawRightColumn(row, focused_slot)` draws the model. `LoadoutScreen{open, rows, dirty, selected_row, focused_slot}`.

## Design

Files: `app/loadout_panel_model.{hpp,cpp}`, `app/loadout_screen.{hpp,cpp}`, their tests. No new dependency.

### Cards

Slot labels: melee "Melee", weapon positions "1".."4" (the position number the left column shows), arm "Arm". A card exists for melee always (its occupant is never `k_none` in a valid row; a sanitised row always has one), for each weapon position whose weapon is not `k_none`, and for the arm when `armItem(loadout) == ArmItem::k_weapon`. Card title: `"<label>: <display name>"`. Lines: exactly today's `weapon_lines` lines for that weapon, name line excluded (the title carries it). The melee card's lines are `meleeStatLines(melee weapon)` minus its name line (empty for the blade). `focused` is true for the card whose slot equals `focused_slot`.

### Preview and deltas

`SlotPreview{InventorySlot slot; weapon::WeaponType weapon;}`. With a preview, the card of `preview.slot` (created at its slot-order position if the slot is empty) shows `preview.weapon`: title `"<label>: <name> (preview)"`, `preview = true`, lines from `preview.weapon`. For a weapon (not melee) card whose slot has a current occupant with `WeaponStats`, each numeric line gets `delta` = the signed difference `preview − current`, formatted at that line's own precision with an explicit sign ("+12", "−3", "+0.25"). A delta that rounds to zero at that precision is omitted. The sense is `k_better`, `k_worse` or `k_neutral` (no delta): higher is better for dps, per hit, rate, speed, splash and magazine; lower is better for reload. A line present on only one side (splash, magazine/reload) shows no delta. A melee preview shows the hovered melee lines with no deltas. The screen colours better green (`IM_COL32(110, 220, 110, 255)`), worse red (`IM_COL32(235, 90, 80, 255)`), and draws a preview card's title in the HUD's highlight tone.

### Screen

`drawLoadoutScreen` builds a per-frame `std::optional<SlotPreview> hover` (reset at the start of each draw). Inside each open `##w`/`##melee`/arm-weapon list, after each `Selectable`, `ImGui::IsItemHovered()` sets `hover = {slot, option}`. For a closed combo, `IsItemHovered()` sets `LoadoutScreen::focused_slot` to its slot (highlight only). The right column is a `BeginChild` with vertical scrolling filling the remaining height. The model is built after the left column is drawn in the same frame: `loadoutPanelModel(row, screen->focused_slot, hover)`.

### Public API sketch

```cpp
// app/loadout_panel_model.hpp
/// \brief Whether a delta is an improvement for the player.
enum class DeltaSense : std::uint8_t { k_neutral, k_better, k_worse };
/// \brief One stat line of a card; `delta` is set only on a preview card, for a numeric line whose
///   value differs from the slot's current occupant at the line's own precision.
struct StatLineView {
    std::string text;                  ///< e.g. "dps 120" (the preview weapon's value)
    std::optional<std::string> delta;  ///< signed, same precision as `text`, e.g. "+12", "-0.5"
    DeltaSense sense = DeltaSense::k_neutral;
};
/// \brief One weapon slot's card in the right column.
struct WeaponCardView {
    InventorySlot slot = InventorySlot::k_melee;
    std::string title;             ///< "<label>: <name>", plus " (preview)" on a preview card
    std::vector<StatLineView> lines;
    bool focused = false;          ///< slot == focused_slot
    bool preview = false;
};
/// \brief A weapon hovered in a slot's option list.
struct SlotPreview {
    InventorySlot slot = InventorySlot::k_melee;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
};

struct LoadoutPanelModel {
    std::vector<std::string> suit_lines;          // unchanged
    std::vector<CapacityRowView> capacity_rows;   // unchanged
    /// One card per occupied slot in InventorySlot order: melee always; each weapon position with
    /// a weapon; the arm only while `armItem(loadout) == k_weapon`. See loadoutPanelModel.
    std::vector<WeaponCardView> weapon_cards;
    std::vector<std::string> arm_lines;           // unchanged
    std::vector<std::string> grenade_lines;       // unchanged
    std::optional<std::string> warning;           // unchanged
};

/// \brief Builds the right column for `row`, `focused_slot` highlighted, `preview` (if any)
///   shown in its slot's card.
/// \pre `preview`, when set, names a slot the row's suit has, and a weapon that
///   `weaponFitsLoadout` would offer for that slot (or a melee option for the melee slot).
/// \detail Card lines per weapon are the pre-plan `weapon_lines` lines without the name line
///   (numbers rounded as documented there; the melee card uses `meleeStatLines` without its
///   name line). Labels: "Melee", the position number "1".."4", "Arm". With `preview`: that
///   slot's card (inserted at its slot-order position when the slot is empty) shows
///   `preview.weapon`, title suffixed " (preview)", `preview = true`; for a non-melee slot with a
///   current occupant each numeric line present for both weapons gets `delta` = preview minus
///   current at the line's precision with an explicit sign, omitted when it rounds to 0; sense
///   k_better when the change is higher for dps/per hit/rate/speed/splash/magazine or lower for
///   reload, else k_worse. A preview equal to the occupant yields no deltas. Every other block is
///   as before. Pure.
[[nodiscard]] LoadoutPanelModel loadoutPanelModel(LoadoutScreenRow const& row,
                                                  std::optional<InventorySlot> focused_slot,
                                                  std::optional<SlotPreview> preview = std::nullopt);
```

## Acceptance criteria

1. For every suit, the right column shows one card per occupied slot as specified, scrolling when needed at 720p and 1080p (a full heavy loadout may overflow at 720p; accepted by the developer).
2. Hovering an option in any weapon position's list, the arm-weapon list or the melee list shows the preview card with deltas and colours as specified; moving the mouse off restores the card.
3. Numbers on cards equal the pre-plan `weapon_lines` numbers for the same weapon (no second source; GUIDELINES "Data, one source of truth").
4. `bazel test //...` green after each step.

## Test contract

Names the tester may use: `loadoutPanelModel`, `LoadoutScreenRow`, `weaponStats`, `meleeStatLines`, `weaponFitsLoadout`, `suit::weaponPositionCount`, `armItem`, `InventorySlot`.

- Cards, no preview: for each suit with a full loadout (every position filled from `weaponFitsLoadout` options) → card count = 1 + positions + (arm is k_weapon ? 1 : 0), in `InventorySlot` order, titles "<label>: <display name>". A row with an empty position → no card for it. `focused_slot` set → exactly that card `focused`.
- Card lines: for a weapon card, the line texts equal the pre-plan formatting of `weaponStats(w)` (build the expected text from the struct at the documented precision), with no name line; splash line absent when `splash_radius_m == 0`; magazine line absent when `magazine == 0`.
- Preview on an occupied position with a different weapon: title ends " (preview)"; each numeric line's delta sign matches the sign of (preview − current) of that stat; sense matches the table (reload inverted); a stat equal at precision has no delta. Preview equal to the occupant: no deltas at all. Preview on an empty position: a card appears at that position's order, no deltas. Melee preview: melee lines of the hovered option, no deltas. A stat present on only one side (e.g. a magazine weapon previewed over a non-magazine one): that line has no delta.
- Do not test: colours, ImGui hover handling, scrolling.

## Playtest steps

1. N, heavy loadout with four weapons plus a railgun arm: the right column lists Melee, 1–4 and Arm cards; at 720p it scrolls.
2. Open position 2's list and hover a larger disc: the card shows "(preview)", dps "+x" in green and reload "+y" in red. Hover the current weapon: no deltas.
3. Hover a closed combo: its card is highlighted.

## Sequencing

1. Model types and the new `loadoutPanelModel` (cards, no preview) with tests; `drawRightColumn` draws cards (scrolling child). Builds alone.
2. Preview and deltas in the model with tests.
3. Hover capture in the combos and highlight on closed-combo hover.

Parallel-safe with every sim, HUD and tracer plan. Not parallel with PLAN-client-session-fixes step 4 (`loadout_screen.cpp`).

## Open questions

None. Developer 2026-09-26: right-column cards.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
