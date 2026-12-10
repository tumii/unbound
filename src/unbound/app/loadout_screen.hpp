/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/app/loadout_screen_row.hpp"
#include "src/unbound/config/game_config.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable_choice.hpp"
#include "unbound/game/loadout.hpp"

// The in-game loadout screen (bind_loadout_screen, default N): edit and select one of the nine
// named loadouts, an ImGui modal window like app/config_menu.hpp's settings menu.
namespace unbound::app {

/// \brief Persistent state for the modal loadout screen across frames: open/closed, a working
///   copy of the nine loadouts (edited in place by `drawLoadoutScreen` -- Save commits it into a
///   `GameConfig` and its file, Revert discards it back to what `config` currently holds), which
///   row (1..9) the left column currently shows combos for (the two-column
///   layout), and which slot's weapon card the right column highlights, if any (set by the
///   last weapon-slot combo edit or closed-combo hover; every card is drawn regardless).
struct LoadoutScreen {
    bool open = false;
    std::array<LoadoutScreenRow, 9> rows;
    bool dirty = false;
    int selected_row = 1;
    std::optional<InventorySlot> focused_slot;
    /// The `focused_slot` the right column last scrolled into view; `drawLoadoutScreen` scrolls
    /// again whenever `focused_slot` differs from it.
    std::optional<InventorySlot> scrolled_to_slot;
    std::optional<std::string> save_prompt;  ///< the name being typed in "Save loadouts as"
    std::string save_error;                  ///< why the last OK was rejected, empty when none
};

/// \brief Called when a row is selected (the row's own Select button, or -- driven by main.cpp's
///   key handling, not this header -- a 1-9 press while the screen is open): the 1-based row index
///   and that row's current (possibly unsaved) `Loadout`. The caller applies it to the pending
///   spawn loadout and the join funnel's loadout step.
using LoadoutSelectCallback = std::function<void(int, Loadout const&)>;

/// \brief Opens the screen: seeds `screen`'s working copy from `config`'s nine loadouts
///   (loadoutFromConfig/loadoutName) and sets `open`/clears `dirty`. Call once on the toggle-open
///   edge, not every frame.
void openLoadoutScreen(LoadoutScreen* screen, GameConfig const& config);

/// \brief Whether `row`'s loadout currently satisfies `validateLoadout` -- the loadout screen's
///   INVALID tag and disabled Select button read this. Pure.
[[nodiscard]] inline bool loadoutRowValid(LoadoutScreenRow const& row) {
    return validateLoadout(row.loadout);
}

/// \brief The combo options for inventory slot `slot` of `row`: `k_none` first, then every
///   `weapon::k_weapons` row (excluding every melee-category row --
///   `k_sword`/`k_shock_baton`/`k_speed_lance`/`k_buckler` today
///   -- plus an arm throwable (`weapon::isArmThrowable`)/`k_none`) that `weaponFitsLoadout(row,
///   slot, ...)` accepts, in table order.
[[nodiscard]] std::vector<weapon::WeaponType> weaponOptionsForSlot(Loadout const& row,
                                                                   InventorySlot slot);

/// \brief The melee slot's own combo options: every `weapon::k_weapons`
///   row that `weaponFitsLoadout(row, InventorySlot::k_melee, ...)` accepts, EXCLUDING `k_none`
///   (that rule's own "k_none always fits" clause would otherwise list it too, but the melee slot
///   may never sit empty) -- in table order, today `k_sword`, `k_shock_baton`, `k_speed_lance`,
///   `k_buckler`.
[[nodiscard]] std::vector<weapon::WeaponType> meleeOptionsForLoadout(Loadout const& row);

/// \brief Records that row `row`'s own weapon-slot combo for `slot` just changed: makes `row` the
///   screen's `selected_row` and `slot` its `focused_slot` -- the pure half of
///   `drawLoadoutScreen`'s per-combo edit handling, exposed so a test can drive it without ImGui. A
///   suit or arm combo change instead clears `focused_slot` to `std::nullopt` (handled inline
///   by `drawLoadoutScreen`, since neither names a particular weapon slot).
/// \pre `1 <= row && row <= 9`.
void noteLoadoutEdit(LoadoutScreen* screen, int row, InventorySlot slot);

/// \brief The three choices of the loadout screen's arm combo.
enum class ArmCategory : std::uint8_t { k_utility, k_weapon, k_grapple };

/// \brief The arm combo entry `item` belongs to: `k_weapon` for `ArmItem::k_weapon`, `k_grapple`
///   for `ArmItem::k_grapple`, `k_utility` for every other item (grenade, protector turret,
///   marker turret, flag). Pure.
[[nodiscard]] constexpr ArmCategory armCategoryOf(ArmItem item) {
    if (item == ArmItem::k_weapon) return ArmCategory::k_weapon;
    if (item == ArmItem::k_grapple) return ArmCategory::k_grapple;
    return ArmCategory::k_utility;
}

/// \brief The arm combo's label: "Utility", "Weapon", "Grapple".
[[nodiscard]] std::string_view armCategoryLabel(ArmCategory category);

using ::unbound::game::defaultDeployable;
using ::unbound::game::deployableArmItems;
using ::unbound::game::deployableLabel;
using ::unbound::game::deployableSelectable;
using ::unbound::game::isDeployableArmItem;

/// \brief One entry of the utility arm's chassis combo: a throwable chassis, or, with `behavior`
///   empty, the "Deployable" entry.
struct UtilityChassisOption {
    std::optional<weapon::ImpactBehavior> behavior;
    constexpr bool operator==(UtilityChassisOption const&) const = default;
};

/// \brief The chassis combo's entries: one per `armThrowBehaviors()` element in that order, then
///   the Deployable entry last (the only entry without a behavior). Size
///   `armThrowBehaviors().size() + 1`.
[[nodiscard]] std::vector<UtilityChassisOption> utilityChassisOptions();

/// \brief The entry's label: the capitalised `weapon::name` of its behavior (first letter upper
///   case, each '_' spelled as a space, the rest as `weapon::name` spells it, so "ground_mine"
///   reads "Ground mine"), or "Deployable" for the entry without one.
[[nodiscard]] std::string utilityChassisLabel(UtilityChassisOption option);

/// \brief The chassis entry the row's arm shows: the Deployable entry when
///   `isDeployableArmItem(armItem(loadout))`; otherwise the behavior of `armWeapon(loadout)` when
///   that is an arm throwable (`weapon::isArmThrowable`), else (an empty arm slot, a fired
///   weapon, the grapple, the flag) the behavior of `weapon::k_default_arm_throw`.
[[nodiscard]] UtilityChassisOption utilityChassisOf(Loadout const& loadout);

/// \brief Applies a chassis combo pick to `loadout`'s arm and sanitizes it.
/// \detail The Deployable entry: the arm item becomes `defaultDeployable()` unless
///   `isDeployableArmItem(armItem(loadout))` already (then `loadout` is left unchanged, not even
///   re-sanitized); the switch is `setArmItem(loadout, defaultDeployable())`, the one rule that
///   keeps the current throwable's behavior and payload across an arm item change. A throwable
///   entry: the arm becomes `ArmItem::k_grenade` with that behavior and `payload` (arm weapon
///   `weapon::armThrowWeapon(behavior, payload)`, stored as an empty arm slot when that is
///   `weapon::k_default_arm_throw`), whatever the arm held before, through `setArmChoices` (fired
///   weapon `k_none`). Every change ends in `sanitizeLoadout`, so the result satisfies
///   `validateLoadout` whenever the input did.
/// \pre `armCategoryOf(armItem(loadout)) == ArmCategory::k_utility`; `payload` is one of
///   `armThrowPayloads()`.
void applyUtilityChassis(Loadout& loadout, UtilityChassisOption option,
                         weapon::PayloadType payload);

/// \brief Renders the modal window as two columns. Left: a selectable
///   list of the nine rows (key, name, a red "INVALID" tag when `!loadoutRowValid`), then, for
///   `screen->selected_row` only: an editable name field, a suit radio (Light/Medium/Heavy), a
///   melee combo (`meleeOptionsForLoadout`: blade/shock baton/speed lance, no `none`
///   entry), one weapon combo per numbered position the row's own suit has
///   (`suit::weaponPositionCount`) -- a position the suit lacks is not drawn at all -- options
///   filtered live by `weaponFitsLoadout`, an arm line "Arm:" with the category combo
///   (`armCategoryLabel`: Utility/Weapon/Grapple, showing `armCategoryOf(armItem(row))`) and a
///   weapon combo next to it while the category is Weapon, then -- only while the category is
///   Utility -- a "Utility:" line with the chassis combo (`utilityChassisOptions`, showing
///   `utilityChassisOf(row)`; a pick runs `applyUtilityChassis` with the payload of the row's
///   throwable, or of `weapon::k_default_arm_throw` while a deployable is held) and beside it the
///   payload combo under a throwable chassis or, under Deployable, the deployable combo
///   (`deployableArmItems`, labelled `deployableLabel`, an entry disabled when
///   `!deployableSelectable`). Picking Utility from Weapon/Grapple arms the remembered throwable
///   (`k_grenade`); every arm pick ends in `setArmChoices` and `sanitizeLoadout`. Then a Select
///   button (calls `on_select`, disabled when
///   `!loadoutRowValid(row)`) and top-level Save/Revert buttons. Every weapon-slot combo change
///   (melee included) calls `noteLoadoutEdit`; a suit or arm combo change instead clears
///   `focused_slot`; every change runs `sanitizeLoadout` on the row immediately, so its other
///   combos never show a weapon/grenade byte the suit or table can't hold. Save writes
///   `sanitizeLoadout(row)` (repairing any row still invalid, e.g. one seeded from a hand-edited
///   file) into `config` (`loadoutToConfig`) and the active loadouts config file under
///   `config_dir` (the same domain writer `app/config_menu.hpp`'s Save uses), clearing `dirty`.
///   A read-only loadouts file (isReadOnlyConfigFile: the shipped "default" and "tutorial" sets)
///   is never written: Save, while the active loadouts name is read-only and the sanitized rows
///   differ from that set's loadouts (domainDiffers against loadGameConfigNamedSet(config_dir,
///   name)), opens the "Save loadouts as" modal (`save_prompt`) instead of writing, `config`
///   untouched; OK with a valid (isValidConfigName) name that is not read-only applies the rows to
///   `config`, writes <name>.loadouts.cfg, makes it the active loadouts selection in active.cfg
///   and clears `dirty` and the prompt; OK with a read-only name sets `save_error` "<name> is
///   read-only; choose another name" and writes nothing; OK with any other invalid name sets
///   `save_error` and keeps the prompt open; Cancel closes it with nothing written and keeps
///   `dirty`. Unchanged rows over a read-only name apply to `config` and clear `dirty` without
///   writing. Revert reloads `screen`'s rows from `config`, discarding unsaved edits. Each frame
///   starts with no hover; while a melee, numbered-position or arm-weapon combo's list is open, the
///   option under the mouse becomes the frame's `SlotPreview{slot, option}`, and hovering a closed
///   one of those combos sets `focused_slot` to its slot. Right, in a child window that scrolls
///   vertically and fills the remaining height: `loadoutPanelModel(screen->rows[ selected_row - 1],
///   screen->focused_slot, hover)`, built after the left column in the same frame -- suit lines,
///   capacity pip rows, one weapon card per entry of `weapon_cards` (title, lines, each delta after
///   its line in green for `k_better` and red for `k_worse`, a preview card's title in amber; the
///   focused card gets a faint tint and a frame spanning the full column width with half an item
///   spacing of margin above and below, and on the first frame `focused_slot` differs from
///   `scrolled_to_slot` the column scrolls to centre that card and records it there), the arm line,
///   the chassis/payload description lines under the grenade arm, the warning line in red when
///   present. No-op while `screen->open` is false.
/// \todo ISSUE 26-09-19-02 Loadout screen focus marker and card polish
void drawLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir,
                       LoadoutSelectCallback const& on_select);

}  // namespace unbound::app
