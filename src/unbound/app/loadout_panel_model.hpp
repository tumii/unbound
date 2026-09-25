#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/app/loadout_screen_row.hpp"
#include "src/unbound/physics/loadout.hpp"

// The loadout screen's right column, as plain text lines a renderer (app/loadout_screen.cpp's
// ImGui window, or the browser panel's own JSON-driven DOM) draws verbatim -- pure, no ImGui,
// every number read through physics/loadout_stats.hpp, never re-derived here. PLAN-loadout-
// screen-v2.
namespace unbound::app {

/// \brief One capacity pip row as the right column draws it.
struct CapacityRowView {
    /// "<n> <category>": `n` the occupant's position number (1-4) or "-" when free; `category`
    /// "sidearm"/"small"/"medium"/"large". E.g. "1 medium", "- large".
    std::string label;
    std::uint8_t pips = 0;    ///< `CapacityPipRow::pips`.
    std::uint8_t filled = 0;  ///< `CapacityPipRow::filled`.
};

/// \brief The right column as text lines, one vector per block.
struct LoadoutPanelModel {
    /// Suit name, then "Hitpoints <armor_max>", "Shield <shield_max>", "Energy <energy_max>
    /// (+<energy_regen_per_s>/s)", "Mass <mass_kg> kg", "Thrusters <thruster_count>", "Weapon
    /// slots <weapon_slot_count>" -- `LoadoutStats`' suit block, in that order.
    std::vector<std::string> suit_lines;
    /// One entry per `LoadoutStats::capacity_rows` entry, same order.
    std::vector<CapacityRowView> capacity_rows;
    /// Empty when `focused_slot` is unset or that slot's own `LoadoutStats::weapons` entry is
    /// `nullopt` (an empty slot). Otherwise, for the focused weapon: its name; "dps <dps>"; "per
    /// hit <shot_damage>"; "rate <shots_per_second>/s"; "speed <muzzle_speed_kph> km/h"; "splash
    /// <splash_radius_m> m" (omitted when `splash_radius_m == 0`); "magazine <magazine>, reload
    /// <magazine_reload_s> s" (omitted when `magazine == 0`). Every number is rounded to an
    /// integer except `shots_per_second` (two decimal places -- one decimal rounds a slow-firing
    /// weapon's own rate coarsely enough that rate * per-hit visibly disagrees with dps, e.g. the
    /// mortar's 0.4762/s showing as "0.5") and `magazine_reload_s`/`splash_radius_m` (one decimal
    /// place). `focused_slot == InventorySlot::k_melee` (PLAN-night8-shock-lance) instead reads
    /// `physics/loadout_stats.hpp`'s `meleeStatLines(row.loadout.weapons[k_melee])` verbatim --
    /// empty for the default blade, else its own name plus the shock lance's "Energy cost"/"Hit:"
    /// lines.
    std::vector<std::string> weapon_lines;
    /// One line: `LoadoutStats::arm_line` verbatim -- always starts with "Arm: " (already reads
    /// e.g. "Arm: 3 x Bouncy Explosive", "Arm: 5 shots (middle dot) Railgun", "Arm: Pistol",
    /// "Arm: 1 x Protector turret", "Arm: 5 x Grapple" depending on `arm_item` -- see that
    /// field's own doc for the exact per-item text).
    std::vector<std::string> arm_lines;
    /// `{grenadeChassisDescription(chassis), grenadePayloadDescription(payload)}` of the row's own
    /// grenade while `row.armItem(loadout) == ArmItem::k_grenade`; empty for every other arm item.
    std::vector<std::string> grenade_lines;
    /// `unbound::k_arm_flag_warning` when `!LoadoutStats::arm_can_handle_flag`, else unset.
    std::optional<std::string> warning;
};

/// \brief Builds the model for `row` with the weapon in `focused_slot` highlighted.
/// \detail `focused_slot == std::nullopt`, or a slot whose own `LoadoutStats::weapons` entry is
///   `nullopt` (an empty slot), leaves `weapon_lines` empty; `focused_slot == k_melee` instead
///   fills `weapon_lines` from `meleeStatLines` (see that field's own doc). Every other block is
///   filled regardless of `focused_slot`. Pure.
[[nodiscard]] LoadoutPanelModel loadoutPanelModel(LoadoutScreenRow const& row,
                                                  std::optional<InventorySlot> focused_slot);

}  // namespace unbound::app
