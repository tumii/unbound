# PLAN-loadout-capacity-pips-and-grenade-descriptions: slot pips instead of "2/1", and what each grenade part does

Status: ready
High pair: no
Backlog source: docs/backlog/NOW--list-of-minor-findings.md (item "loadout manager": "add description for explosive types", "taken slots can read, e.g., 2/1 small; visualization could be improved ... x out the blibs ... could also draw the slot number before the category")
Concept sources: csvs/unbound - weapons - public summary.csv rows ",,(impact),explodes on impact", ",,(bouncy),...", ",,(sticky),...", ",,(mine),...", ",,(kinetic),...", ",,(shock),overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)", ",general,grenades are built from a chassis and a payload; all fly the same trajectory"; csvs/unbound - loadout.csv rows ",light,...no additional slot...", ",medium,...an additional medium slot...", ",heavy,...a medium and a large slot..."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The loadout screen's capacity block reads as a fault today: a valid heavy with two mediums shows `medium 2/1` next to `large 0/1`. This plan replaces it with one pip row per capacity slot the suit has, labelled with the weapon position that occupies it. The occupying weapon fills as many pips as its size, so a medium riding the large slot visibly takes 3 of its 4 pips.

The plan also adds a one-line description of the chosen grenade chassis and payload.

Both panels change: the in-game ImGui loadout screen and the browser config tab. The browser mirrors the in-game text (developer decision 2026-09-22), so the two panels never disagree.

## Scope

- In:
  - `capacityPipRows(Loadout)` in `physics/loadout_stats.hpp`: a deterministic assignment of the carried weapons to the suit's capacity slots. It replaces `ClassCount`/`LoadoutStats::class_counts`.
  - `LoadoutPanelModel::capacity_rows` replaces `capacity_lines`. The ImGui right column draws pips with `ImDrawList` circles.
  - `grenadeChassisDescription` / `grenadePayloadDescription` in `physics/loadout_stats.hpp`.
  - `LoadoutPanelModel::grenade_lines`, shown while the arm is the grenade arm. The same text appears as the ImGui tooltip of each chassis/payload combo option.
  - The browser tab: `/loadout_tables` "chassis"/"payloads" become objects carrying the description. The JS mirrors the pip assignment and the grenade lines.
- Out:
  - Any change to the capacity rule itself (`capacityHolds`, `weaponFitsLoadout`).
  - Descriptions for weapons, arm items or melee.
  - Font or DPI scaling of the loadout screen (ISSUES "Loadout-screen-v2 leftovers" (b)).
  - Fixing C++ `capitalized("ground_mine")` versus JS "Ground Mine" in the arm line (pre-existing; a follow-up).
  - Timing numbers in the chassis descriptions. Chassis timings live in `projectile.hpp` (`physics:sim`); `loadout_stats` is `physics:types` and must not reach `:sim` (MAP.md).

## Current state

- `src/unbound/physics/loadout.hpp`:
  - `SuitCapacity {sidearm, small, medium, large}`: light {1,1,0,0}, medium {1,1,1,0}, heavy {1,1,1,1}.
  - `capacityHolds`: nested rule, for each class c the count of weapons ranked ≥ c ≤ the capacity summed over classes ≥ c.
  - `InventorySlot::k_weapon_1..4` are the numbered positions.
- `src/unbound/physics/loadout_stats.hpp/.cpp` (`physics:types`, pure):
  - `ClassCount`, `LoadoutStats::class_counts` (strict per-class used/capacity).
  - `arm_line`; `meleeStatLines` (reads `shock.hpp` constants); a local `capitalized(token)` and a one-decimal seconds formatter.
- `src/unbound/app/loadout_panel_model.hpp/.cpp`:
  - `capacity_lines` built from `class_counts`: "<category> <used>/<capacity>".
  - `loadout_panel_model_test.cc` ~l.51-76 pins that format.
- `src/unbound/app/loadout_screen.cpp`:
  - `drawRightColumn` (~l.368) prints `capacity_lines` as text.
  - `drawGrenadeChassisCombo` / `drawGrenadePayloadCombo` (~l.177 / ~l.201) run under `arm_item == ArmItem::k_grenade` (~l.346).
- `src/unbound/physics/grenade.hpp`: `GrenadeChassis {impact, bouncy, sticky, mine, ground_mine}`, `GrenadePayload {explosive, kinetic, shock}`, with behaviour documented on each enum.
- `src/unbound/serve/config_server.cpp`:
  - `loadoutTablesJson()` (~l.2025) emits `"chassis":[tokens…]` and `"payloads":[tokens…]` (~l.2105-2120).
  - Browser JS: `loadoutClassCounts` (~l.1313), `capacityLines` (~l.1417), `appendLoadoutBlock` (~l.1391), the chassis/payload select rows (~l.1526-1530, reading `loadoutTables.chassis` as tokens).
  - The JSON shape is documented in `config_server.hpp` ~l.54-70.
- ISSUES closed by this plan: "Loadout-screen-v2 leftovers" (c) (over-capacity counters read as a fault) and the zero-capacity-line half of (e) (`medium 0/0` on a light).

## Design

Modules: `physics:types` (`loadout_stats`), `app` (`loadout_panel_model`, `loadout_screen`), `serve` (`config_server`). No new BUILD edges: `app:loadout_panel_model` and `serve` already depend on `physics:types`.

### Pip assignment (`capacityPipRows`)

- **Pip count per class:** sidearm 1, small 2, medium 3, large 4, melee 0 (`capacityPipCount`). This is the draft's triangle: a row's pips are the sizes it can hold.
- **Rows:** one per unit of `suitCapacity(loadout.suit)`, ordered sidearm, small, medium, large. So light has 2 rows, medium 3, heavy 4. A class with capacity 0 has no row.
- **Assignment:**
  1. Take the weapons in positions `k_weapon_1..4` that are not `k_none` and not melee-category.
  2. Order them by class descending (large first), ties by position ascending.
  3. Each weapon takes the smallest-class row that is still free and whose class ≥ its own class.
  4. A weapon with no such row is left out. That only happens on a loadout that fails `capacityHolds`; the screen never produces one, but a hand-edited config can.
- This greedy assignment succeeds for every loadout `capacityHolds` accepts, because the rows are nested.
- **Row fields:** `category` (the row's class), `pips = capacityPipCount(category)`, `filled` (`capacityPipCount` of the occupying weapon's class, 0 when free), `position` (the occupant's `InventorySlot`, `nullopt` when free).
- **Examples** (these define the behaviour, and tests assert them through relations):
  - Heavy with a medium in positions 1 and 2: medium row ← position 1, filled 3 of 3; large row ← position 2, filled 3 of 4.
  - Medium with pistols in positions 1–3: sidearm row ← 1 (1 of 1); small ← 2 (1 of 2); medium ← 3 (1 of 3).
- `LoadoutStats::capacity_rows = capacityPipRows(loadout)` replaces `class_counts`. Delete `ClassCount`: its only readers are the panel model and tests.

### Panel model and ImGui

- `CapacityRowView { std::string label; std::uint8_t pips; std::uint8_t filled; }`.
  - `label` = "<n> <category>", with n the position number 1–4 of the occupant, or "-" when free. Category is the existing `categoryLabel` word ("sidearm"/"small"/"medium"/"large").
  - Examples: "1 medium", "- large".
- `LoadoutPanelModel::capacity_rows` (vector, one per `capacity_rows` entry, same order) replaces `capacity_lines`.
- `drawRightColumn`, for each row:
  1. `ImGui::TextUnformatted(label)`, then `SameLine` at a fixed x = the widest label's `CalcTextSize` + one font size.
  2. Reserve the pip area with `ImGui::Dummy`.
  3. Draw `pips` circles on `ImGui::GetWindowDrawList()`, centres one font size apart, radius `0.3 × font size`.
  4. The first `filled` pips are `AddCircleFilled` in the text colour (`ImGuiCol_Text`). The rest are `AddCircle` outlines in `ImGuiCol_TextDisabled`, 1.5 px.

  These are ImGui layout choices (engineering), sized off the font so they follow any later DPI scale.

### Grenade descriptions

`grenadeChassisDescription(chassis)` / `grenadePayloadDescription(payload)` each return one full line, "<Name>: <sentence>". The text states behaviour as the code implements it; the enum Doxygen in `grenade.hpp` and `stepMine` / `placedDeployable` in `deployable_step.hpp` are the reference. Wording:

| value | line |
|---|---|
| impact | "Impact: explodes on its first contact with a surface or a player." |
| bouncy | "Bouncy: bounces off surfaces at first, then explodes on its next contact, when a player comes close, or when its fuse runs out." |
| sticky | "Sticky: sticks to the first surface it hits and explodes shortly after." |
| mine | "Mine: thrown; stops and hovers where it comes to rest (also mid-air), arms after a moment and explodes when anyone comes close, friend or foe." |
| ground_mine | "Ground mine: placed within the arm's reach instead of thrown; arms after a moment and explodes when anyone comes close, friend or foe." |
| explosive | "Explosive: pure damage." |
| kinetic | "Kinetic: half damage, stronger knockback; a direct hit knocks a carried flag away." |
| shock | "Shock: damage equal to <pct> % of the target's current energy; overcharges it for <s> s (no energy regen, arm disabled); a direct hit drops a carried flag." |

- In the shock line, `<pct>` = `k_shock_damage_percent_of_energy` and `<s>` = `k_overcharge_ns` in seconds, formatted exactly as `meleeStatLines` formats it. Both come from `physics/shock.hpp`; never write a literal.
- If a sentence contradicts the documented behaviour, the code wins: adjust the sentence and name the change in the report.
- `LoadoutPanelModel::grenade_lines`:
  - `{grenadeChassisDescription(row.loadout.grenade.chassis), grenadePayloadDescription(row.loadout.grenade.payload)}` while `row.loadout.arm_item == ArmItem::k_grenade`.
  - Empty otherwise. The chassis/payload combos are hidden then too.
- ImGui:
  - `drawRightColumn` shows `grenade_lines` with `ImGui::TextWrapped` right after `arm_lines`.
  - Each combo option gets `ImGui::SetItemTooltip("%s", description)` after its `Selectable`.

### Browser (`config_server.cpp`)

- JSON:
  - `"chassis":[{"token":"impact","description":"Impact: …"},…]` and `"payloads":[{"token":…,"description":…},…]`, in enum order. `description` comes from the two functions above.
  - Update the `config_server.hpp` endpoint comment to this shape.
- JS:
  - Every reader of `loadoutTables.chassis` / `.payloads` switches to `.token`.
  - `loadoutCapacityPipRows(suit, tokens)` replaces `loadoutClassCounts`. It mirrors the assignment rule above, with the same class order and the same tie-break. Its comment names `physics/loadout_stats.hpp`'s `capacityPipRows` as the source.
  - Each row renders as a text line: label + " " + "●" × filled + "○" × (pips − filled), with the same label as C++.
  - The grenade lines are the two `description` strings, looked up by the current tokens, appended as a block after the arm line only while the arm item is "grenade".

### Public API sketch

```cpp
// src/unbound/physics/loadout_stats.hpp

/// \brief The pip count of a capacity row or a weapon of `category`: sidearm 1, small 2,
///   medium 3, large 4, melee 0. Pure.
[[nodiscard]] constexpr std::uint8_t capacityPipCount(SlotCategory category);

/// \brief One of the suit's capacity slots with the weapon (if any) the pip view assigns to it.
struct CapacityPipRow {
    SlotCategory category = SlotCategory::k_sidearm;  ///< The row's own class.
    std::uint8_t pips = 0;    ///< `capacityPipCount(category)`.
    std::uint8_t filled = 0;  ///< `capacityPipCount` of the occupant's class; 0 when free.
    std::optional<InventorySlot> position;  ///< The occupant's `k_weapon_n`; `nullopt` when free.
};

/// \brief `loadout`'s capacity as pip rows: one row per unit of `suitCapacity(loadout.suit)`, in
///   sidearm/small/medium/large order (a class with capacity 0 has no row), each carrying the
///   weapon the pip view assigns to it.
/// \detail The carried weapons are those in `k_weapon_1..4` that are neither `k_none` nor
///   melee-category. Taken in order of class descending (large first), ties by position
///   ascending, each takes the smallest-class row that is still free and whose class is at least
///   its own. For every loadout `capacityHolds` accepts, every carried weapon gets a row; a weapon
///   left without one (a loadout `capacityHolds` rejects) is simply absent from the result. Each
///   position appears at most once; `filled <= pips` on every row. The melee and arm slots are
///   never counted. Pure.
/// \pre `loadout.weapons`' entries are valid `WeaponType`s.
[[nodiscard]] std::vector<CapacityPipRow> capacityPipRows(Loadout const& loadout);

// in LoadoutStats (replacing `class_counts`):
/// `capacityPipRows(loadout)`.
std::vector<CapacityPipRow> capacity_rows;

/// \brief One display line for `chassis`: "<Name>: <what it does>" -- "Impact: ...",
///   "Bouncy: ...", "Sticky: ...", "Mine: ...", "Ground mine: ...". Behaviour only, no timing
///   numbers. Pure.
[[nodiscard]] std::string grenadeChassisDescription(GrenadeChassis chassis);

/// \brief One display line for `payload`: "Explosive: ...", "Kinetic: ...", "Shock: ...". The
///   shock line carries `k_shock_damage_percent_of_energy` and `k_overcharge_ns` in seconds
///   (physics/shock.hpp), formatted like `meleeStatLines`, never literals. Pure.
[[nodiscard]] std::string grenadePayloadDescription(GrenadePayload payload);
```

```cpp
// src/unbound/app/loadout_panel_model.hpp

/// \brief One capacity pip row as the right column draws it.
struct CapacityRowView {
    /// "<n> <category>": `n` the occupant's position number (1-4) or "-" when free; `category`
    /// "sidearm"/"small"/"medium"/"large". E.g. "1 medium", "- large".
    std::string label;
    std::uint8_t pips = 0;    ///< `CapacityPipRow::pips`.
    std::uint8_t filled = 0;  ///< `CapacityPipRow::filled`.
};

// in LoadoutPanelModel, replacing `capacity_lines`:
/// One entry per `LoadoutStats::capacity_rows` entry, same order.
std::vector<CapacityRowView> capacity_rows;
/// `{grenadeChassisDescription(chassis), grenadePayloadDescription(payload)}` of the row's own
/// grenade while `row.loadout.arm_item == ArmItem::k_grenade`; empty for every other arm item.
std::vector<std::string> grenade_lines;
```

`/loadout_tables` (`config_server.hpp` comment): `"chassis":[{"token","description"}…]`, `"payloads":[{"token","description"}…]`, in enum order; `description` is `grenadeChassisDescription` / `grenadePayloadDescription` verbatim.

## Acceptance criteria

1. For each suit and every loadout `capacityHolds` accepts (the tests sweep all position fillings from a representative weapon per class):
   - `capacityPipRows` has exactly one row per unit of `suitCapacity`, in class order;
   - every carried weapon's position appears exactly once;
   - each occupant's class ≤ its row's class;
   - `filled == capacityPipCount(occupant class)`.
2. The heavy with two mediums shows "1 medium" 3/3 and "2 large" 3/4. The light shows no medium or large row.
3. A loadout `capacityHolds` rejects never crashes and never lists a position twice.
4. The ImGui right column draws the pip rows with filled and hollow circles, labels aligned, at 1280×720 and 1920×1080 (screenshots through the loadout screen).
5. With the grenade arm, the right column shows the chassis line and the payload line, wrapped within the column. Hovering a combo option shows the same text. With any other arm item, neither line appears.
6. The shock line's percent and seconds equal the `shock.hpp` constants.
7. `/loadout_tables` carries the new chassis/payload objects. The browser tab shows the same labels, pip counts and grenade lines as the ImGui panel for the same loadout (checked by comparing the JS mirror's output rules with the C++ in review, and by a `config_server_test` JSON assertion).
8. `class_counts`, `ClassCount`, `capacity_lines` and `loadoutClassCounts` are gone. No reader remains (`grep`).
9. `bazel test //...` is green.

## Test contract

- `capacityPipCount`: one assertion per enum value (this is the documented contract: 1/2/3/4/0).
- `capacityPipRows` (`loadout_stats_test.cc`):
  - Classes:
    - (a) empty loadout: all rows free, `filled 0`, `position nullopt`, row count and order from `suitCapacity`;
    - (b) one weapon per class in its own class's row;
    - (c) a smaller weapon borrowing a bigger row (heavy, two mediums; medium, three sidearms);
    - (d) the tie-break: equal classes, lower position gets the smaller row;
    - (e) positions out of order (the large weapon in position 1, sidearm in 4) still assign by class;
    - (f) a loadout failing `capacityHolds` (e.g. light with a medium): no crash, no duplicate position, the unfit weapon absent.
  - For each suit, assert the invariants of criterion 1 over a sweep of legal fillings.
  - Express expectations through `suitCapacity` and `weaponSpec(w).slot`. Never name a weapon's pip count by literal except through `capacityPipCount`.
- `grenadeChassisDescription` / `grenadePayloadDescription`:
  - Every enum value returns a non-empty line starting with its name and ": ".
  - The shock line contains `std::to_string(k_shock_damage_percent_of_energy)` and the seconds text `meleeStatLines` produces for `k_overcharge_ns`.
  - Do not pin the sentences.
- `loadoutPanelModel` (`loadout_panel_model_test.cc`):
  - `capacity_rows` mirrors `loadoutStats(row.loadout).capacity_rows` one to one, with `label` = position digit or "-", a space, and the category word.
  - `grenade_lines` has 2 entries equal to the two description functions for the grenade arm, and is empty for protector/weapon/grapple arms.
  - Replace the old `capacity_lines` tests.
- `loadoutTablesJson` (`config_server_test.cc`): "chassis" and "payloads" arrays of objects with "token" and "description", one per enum value, in enum order. Each description equals the C++ function's output.
- Smoke: a scene with the loadout screen open on a heavy with two mediums and a shock grenade (screenshot key or `scene_viewer` if it can open the modal; else note it for PLAYTEST).
- Must not be tested: pip pixel sizes and colours, sentence wording, JS (no JS test harness; the review compares the mirror).

## Playtest steps

1. **Pips** (`./play`, open the loadout screen, 1080p then 720p). Heavy: put a medium in positions 1 and 2.
   - Correct: rows "1 medium ●●●" and "2 large ●●●○" (drawn circles). "- sidearm" and "- small" are hollow.
   - Switch to light: only a sidearm and a small row.
   - Medium with a pistol in every position: "1 sidearm ●", "2 small ●○", "3 medium ●○○".
   - Wrong: a "2/1" text, a row for a class the suit lacks, or misaligned pip columns.
2. **Grenade lines.** Utility arm, then each chassis and payload.
   - Correct: two wrapped lines under the arm line describing the pick. The combo options show the same text on hover. The shock line says 25 % and 1 s (today's constants).
   - Switching the arm to Protector hides both lines.
3. **Browser tab** (`./play --configure`, Loadouts). The same loadout shows the same labels, ●/○ counts and grenade lines as in game.

## Sequencing

Each step builds and tests green on its own.

1. `loadout_stats.hpp/.cpp`: add `capacityPipCount`, `CapacityPipRow`, `capacityPipRows`, the two description functions and `LoadoutStats::capacity_rows`, with tests. Keep `class_counts` for now.
2. `loadout_panel_model`: `CapacityRowView`, `capacity_rows` and `grenade_lines` (replacing `capacity_lines`), with tests. `loadout_screen.cpp`: pip drawing, grenade lines and combo tooltips.
3. `config_server.cpp/.hpp`: JSON objects, the JS pip mirror, grenade lines and `.token` readers, plus `config_server_test`.
4. Delete `ClassCount` / `class_counts` and their tests. `grep` for leftovers (criterion 8).
5. Screenshots for the art critic (criterion 4).

No file overlap with the other plans of the night.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (pip counts from the draft's triangle; shock numbers from `shock.hpp`; pip geometry is ImGui layout sized off the font).
- [x] No new dependency edge violates MAP.md (`loadout_stats` stays off `physics:sim`); no include cycle.
- [x] Simulation invariants hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
