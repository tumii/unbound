#include "src/unbound/app/loadout_panel_model.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/loadout_stats.hpp"

namespace unbound::app {

namespace {

std::string formatInt(double value) {
    return std::to_string(static_cast<long long>(std::llround(value)));
}

std::string formatOneDecimal(double value) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", value);
    return std::string(buf);
}

std::string formatTwoDecimals(double value) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", value);
    return std::string(buf);
}

std::string_view categoryLabel(SlotCategory category) {
    switch (category) {
        case SlotCategory::k_melee:
            return "melee";
        case SlotCategory::k_sidearm:
            return "sidearm";
        case SlotCategory::k_small:
            return "small";
        case SlotCategory::k_medium:
            return "medium";
        case SlotCategory::k_large:
            return "large";
    }
    return "";
}

}  // namespace

LoadoutPanelModel loadoutPanelModel(LoadoutScreenRow const& row,
                                    std::optional<InventorySlot> focused_slot) {
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel model;

    model.suit_lines = {
        std::string(stats.suit_name),
        "Hitpoints " + std::to_string(stats.armor_max),
        "Shield " + std::to_string(stats.shield_max),
        "Energy " + std::to_string(stats.energy_max) + " (+" +
            std::to_string(stats.energy_regen_per_s) + "/s)",
        "Mass " + formatInt(stats.mass_kg) + " kg",
        "Thrusters " + std::to_string(stats.thruster_count),
        "Weapon slots " + std::to_string(stats.weapon_slot_count),
    };

    for (CapacityPipRow const& cap_row : stats.capacity_rows) {
        std::string const number =
            cap_row.position.has_value()
                ? std::to_string(static_cast<int>(*cap_row.position) -
                                 static_cast<int>(InventorySlot::k_weapon_1) + 1)
                : std::string("-");
        model.capacity_rows.push_back(
            CapacityRowView{number + " " + std::string(categoryLabel(cap_row.category)),
                            cap_row.pips, cap_row.filled});
    }

    if (focused_slot.has_value() && *focused_slot == InventorySlot::k_melee) {
        model.weapon_lines =
            meleeStatLines(row.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
    } else if (focused_slot.has_value()) {
        std::optional<WeaponStats> const& weapon =
            stats.weapons[static_cast<std::size_t>(*focused_slot)];
        if (weapon.has_value()) {
            model.weapon_lines.push_back(std::string(weapon->name));
            model.weapon_lines.push_back("dps " + formatInt(weapon->dps));
            model.weapon_lines.push_back("per hit " + formatInt(weapon->shot_damage));
            model.weapon_lines.push_back("rate " + formatTwoDecimals(weapon->shots_per_second) +
                                         "/s");
            model.weapon_lines.push_back("speed " + formatInt(weapon->muzzle_speed_kph) + " km/h");
            if (weapon->splash_radius_m > 0.0) {
                model.weapon_lines.push_back("splash " + formatOneDecimal(weapon->splash_radius_m) +
                                             " m");
            }
            if (weapon->magazine > 0) {
                model.weapon_lines.push_back("magazine " + std::to_string(weapon->magazine) +
                                             ", reload " +
                                             formatOneDecimal(weapon->magazine_reload_s) + " s");
            }
        }
    }

    model.arm_lines = {stats.arm_line};
    if (row.loadout.arm_item == ArmItem::k_grenade) {
        model.grenade_lines = {grenadeChassisDescription(row.loadout.grenade.chassis),
                               grenadePayloadDescription(row.loadout.grenade.payload)};
    }
    if (!stats.arm_can_handle_flag) model.warning = std::string(k_arm_flag_warning);

    return model;
}

}  // namespace unbound::app
