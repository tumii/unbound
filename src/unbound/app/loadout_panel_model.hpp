/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/app/loadout_screen_row.hpp"
#include "unbound/game/loadout.hpp"

// The loadout screen's right column, as plain text lines a renderer (app/loadout_screen.cpp's
// ImGui window, or the browser panel's own JSON-driven DOM) draws verbatim -- pure, no ImGui,
// every number read through unbound/game/loadout_stats.hpp, never re-derived here.
namespace unbound::app {

/// \brief Whether a stat line's delta is an improvement for the player; the card leads a
///   `k_better` delta with an up arrow and a `k_worse` one with a down arrow.
enum class DeltaSense : std::uint8_t { k_neutral, k_better, k_worse };

/// \brief One capacity pip row as the right column draws it.
struct CapacityRowView {
    /// "<n> <category>": `n` the occupant's position number (1-4) or "-" when free; `category`
    /// "sidearm"/"small"/"medium"/"large". E.g. "1 medium", "- large".
    std::string label;
    std::uint8_t pips = 0;    ///< `CapacityPipRow::pips`.
    std::uint8_t filled = 0;  ///< `CapacityPipRow::filled`.
};

/// \brief One stat line of a weapon card.
struct StatLineView {
    std::string text;  ///< e.g. "dps 120": the value of the weapon the card shows.
    /// Set only on a preview card, for a line whose value differs from the slot's current
    /// occupant at the line's own precision; see `loadoutPanelModel`.
    std::optional<std::string> delta;
    DeltaSense sense = DeltaSense::k_neutral;  ///< `k_neutral` exactly when `delta` is unset.
};

/// \brief One weapon slot's card in the right column.
struct WeaponCardView {
    InventorySlot slot = InventorySlot::k_melee;
    std::string title;  ///< "<label>: <display name>", plus " (preview)" on a preview card.
    std::vector<StatLineView> lines;
    bool focused = false;  ///< `slot == focused_slot`.
    bool preview = false;  ///< The card shows a hovered option rather than the slot's occupant.
};

/// \brief A weapon hovered in one slot's option list.
struct SlotPreview {
    InventorySlot slot = InventorySlot::k_melee;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
};

/// \brief The right column as text lines, one vector per block.
struct LoadoutPanelModel {
    /// Suit name, then "Hitpoints <armor_max>", "Shield <shield_max>", "Energy <energy_max>
    /// (+<energy_regen_per_s>/s)", "Mass <mass_kg> kg", "Thrusters <thruster_count>", "Weapon
    /// slots <weapon_slot_count>" -- `LoadoutStats`' suit block, in that order.
    std::vector<std::string> suit_lines;
    /// One entry per `LoadoutStats::capacity_rows` entry, same order.
    std::vector<CapacityRowView> capacity_rows;
    /// One card per occupied weapon slot, in `InventorySlot` order: the melee slot always, each
    /// numbered position whose weapon is not `k_none`, and `k_arm` only while `armItem(loadout) ==
    /// ArmItem::k_weapon`. Precisely, a non-melee slot has a card exactly when its
    /// `LoadoutStats::weapons` entry is set (a `nullopt` entry -- an empty slot, a `pellets == 0`
    /// weapon, or a non-weapon arm item -- has none). A preview may add or remove one card; see
    /// `loadoutPanelModel`.
    std::vector<WeaponCardView> weapon_cards;
    /// One line: `LoadoutStats::arm_line` verbatim -- always starts with "Arm: " (already reads
    /// e.g. "Arm: 3 x Bouncy Explosive", "Arm: 5 shots (middle dot) Railgun", "Arm: Chaingun S",
    /// "Arm: 1 x Protector turret", "Arm: 5 x Grapple" depending on `arm_item` -- see that
    /// field's own doc for the exact per-item text).
    std::vector<std::string> arm_lines;
    /// `{grenadeChassisDescription(chassis), grenadePayloadDescription(payload),
    /// grenadeBlastLine(chassis, payload)}` of the row's own grenade while `row.armItem(loadout) ==
    /// ArmItem::k_grenade`; empty for every other arm item.
    std::vector<std::string> grenade_lines;
    /// `unbound::k_arm_flag_warning` when `!LoadoutStats::arm_can_handle_flag`, else unset.
    std::optional<std::string> warning;
};

/// \brief Builds the right column for `row`, the card of `focused_slot` highlighted and
///   `preview` (if any) shown in its slot's card.
/// \pre `preview`, when set, names a slot the row's suit has and a weapon that
///   `weaponFitsLoadout` would offer for that slot (`k_none` included for a numbered position or
///   the arm; a melee option for `k_melee`); a non-melee, non-`k_none` preview weapon has
///   `pellets > 0` (`weaponStats`' own precondition).
/// \detail Suit, capacity, arm, grenade and warning blocks never depend on `focused_slot` or
///   `preview`.
///
///   Cards (see `weapon_cards` for which slots get one) are titled "<label>: <display name>",
///   `display name` = `weapon::describe(w).display_name`, label "Melee" for `k_melee`, the
///   position number the left column shows ("1".."4", counting only positions the suit has) for
///   a numbered position, "Arm" for `k_arm`. A non-melee card's lines, read off `weaponStats(w)`,
///   are in order "dps <dps>" (omitted when `shownDps(dps) == 0`), "splash dps <splash_dps>"
///   (omitted when `shownDps(splash_dps) == 0`), "hits <l>/<m>/<h>" (`hits_to_kill`, slash-joined)
///   and "refill <pouch_refill_s> s" (both omitted when `pouch_refill_s == 0`, so only the railgun
///   has them), "per hit <shot_damage>", "knockback <knockback_ns> N·s" (U+00B7), "rate
///   <shots_per_second>/s", "cooldown <cooldown_s> s" (omitted when `cooldown_s == 0`), "speed
///   <muzzle_speed_kph> km/h", "splash <splash_radius_m> m" (omitted
///   when `splash_radius_m == 0`), then "magazine <magazine>" and "reload <magazine_reload_s> s"
///   (both omitted when `magazine == 0`). Every number is rounded to an integer except
///   `shots_per_second` (two decimals), `cooldown_s` (two decimals with the trailing zeros of the
///   fraction and a bare point dropped: "1.8", "1", "0.07") and
///   `splash_radius_m`/`magazine_reload_s` (one decimal), as `snprintf` "%.Nf" prints them; dps and
///   splash dps are first rounded by `shownDps` (half away from zero, so 562.5 prints "563"), and
///   the refill, per-hit, knockback and speed values by `llround` (so 810.5 prints "811"), matching
///   the browser panel's Math.round. The melee card's lines are `meleeStatLines(w)` without its
///   first (name) line, for every melee weapon. A card is `focused` exactly when its slot equals
///   `focused_slot`; a `focused_slot` without a card focuses nothing.
///
///   With `preview`: the card of `preview.slot` (inserted at its slot-order position when the
///   slot has no card) shows `preview.weapon` instead, title suffixed " (preview)", `preview =
///   true`. A `k_none` preview weapon instead removes that slot's card (the slot would be empty).
///   Deltas are set only on a non-melee preview card whose slot would have a card without
///   the preview: each line present for both weapons (matched by stat, not by position) gets
///   `delta` = the preview's displayed value minus the occupant's displayed value (both as printed
///   at the line's precision), printed at that precision with an explicit ASCII sign, `+` or
///   `-` ("+12", "-3", "+0.25"); when that difference is zero the line has no delta. Sense is
///   `k_better` when the change is an increase for dps, splash dps, per hit, knockback, rate,
///   speed, splash and magazine or a decrease for cooldown, reload and refill, else `k_worse`.
///   The cooldown delta prints at two decimals ("-0.30"). The hits line
///   never has a delta. A line present on only one side, every
///   line of a melee preview, and every line of a preview into an empty slot has no delta and
///   `k_neutral` sense; a preview equal to the occupant therefore yields no deltas. Pure.
[[nodiscard]] LoadoutPanelModel loadoutPanelModel(
    LoadoutScreenRow const& row, std::optional<InventorySlot> focused_slot,
    std::optional<SlotPreview> preview = std::nullopt);

}  // namespace unbound::app
