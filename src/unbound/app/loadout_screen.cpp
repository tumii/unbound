#include "src/unbound/app/loadout_screen.hpp"

#include <imgui.h>

#include <array>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string_view>
#include <system_error>
#include <vector>

#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/app/loadout_stats.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound::app {

// The non-melee inventory slots a row may draw a weapon combo for, in InventorySlot order.
constexpr std::array<InventorySlot, 4> k_weapon_slots = {
    InventorySlot::k_sidearm, InventorySlot::k_small, InventorySlot::k_medium,
    InventorySlot::k_large};

std::vector<WeaponType> weaponOptionsForSlot(SuitType suit, InventorySlot slot) {
    std::vector<WeaponType> options = {WeaponType::k_none};
    for (WeaponSpec const& row : k_weapon_table) {
        if (row.type == WeaponType::k_melee || row.type == WeaponType::k_arm_throw ||
            row.type == WeaponType::k_none) {
            continue;
        }
        if (weaponFitsSlot(row.type, suit, slot)) options.push_back(row.type);
    }
    return options;
}

namespace {

std::string capitalizedToken(std::string_view token) {
    std::string out(token);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

char const* slotCategoryLabel(SlotCategory category) {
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
    return "sidearm";
}

void seedRows(LoadoutScreen* screen, GameConfig const& config) {
    for (int i = 1; i <= 9; ++i) {
        screen->rows[i - 1].name = loadoutName(config, i);
        screen->rows[i - 1].loadout = loadoutFromConfig(config, i);
    }
    screen->dirty = false;
}

std::string weaponOptionLabel(WeaponType t) {
    if (t == WeaponType::k_none) return "none";
    return std::string(weaponSpec(t).name);
}

bool drawSuitCombo(SuitType* suit) {
    static constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                                        SuitType::k_heavy};
    bool changed = false;
    ImGui::SetNextItemWidth(100.0f);
    std::string const current(suitDisplayName(*suit));
    if (ImGui::BeginCombo("##suit", current.c_str())) {
        for (SuitType const option : k_suits) {
            bool const selected = option == *suit;
            std::string const label(suitDisplayName(option));
            if (ImGui::Selectable(label.c_str(), selected)) {
                *suit = option;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool drawWeaponCombo(char const* imgui_id, SuitType suit, InventorySlot slot, WeaponType* weapon) {
    bool changed = false;
    ImGui::PushID(imgui_id);
    std::vector<WeaponType> const options = weaponOptionsForSlot(suit, slot);
    std::string const current_label = weaponOptionLabel(*weapon);
    ImGui::SetNextItemWidth(140.0f);
    if (ImGui::BeginCombo("##w", current_label.c_str())) {
        for (WeaponType const option : options) {
            bool const selected = option == *weapon;
            std::string const label = weaponOptionLabel(option);
            if (ImGui::Selectable(label.c_str(), selected)) {
                *weapon = option;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

bool drawGrenadeChassisCombo(GrenadeChassis* chassis) {
    static constexpr std::array<GrenadeChassis, 4> k_chassis_options = {
        GrenadeChassis::k_impact, GrenadeChassis::k_bouncy, GrenadeChassis::k_sticky,
        GrenadeChassis::k_mine};
    bool changed = false;
    ImGui::PushID("chassis");
    ImGui::SetNextItemWidth(110.0f);
    std::string const current = capitalizedToken(grenadeChassisToken(*chassis));
    if (ImGui::BeginCombo("##chassis", current.c_str())) {
        for (GrenadeChassis const option : k_chassis_options) {
            bool const selected = option == *chassis;
            std::string const label = capitalizedToken(grenadeChassisToken(option));
            if (ImGui::Selectable(label.c_str(), selected)) {
                *chassis = option;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

bool drawGrenadePayloadCombo(GrenadePayload* payload) {
    static constexpr std::array<GrenadePayload, 2> k_payload_options = {GrenadePayload::k_explosive,
                                                                        GrenadePayload::k_kinetic};
    bool changed = false;
    ImGui::PushID("payload");
    ImGui::SetNextItemWidth(110.0f);
    std::string const current = capitalizedToken(grenadePayloadToken(*payload));
    if (ImGui::BeginCombo("##payload", current.c_str())) {
        for (GrenadePayload const option : k_payload_options) {
            bool const selected = option == *payload;
            std::string const label = capitalizedToken(grenadePayloadToken(option));
            if (ImGui::Selectable(label.c_str(), selected)) {
                *payload = option;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

void drawStatsLine(Loadout const& loadout) {
    LoadoutStats const stats = loadoutStats(loadout);
    std::string line = stats.suit_name + "  mass " +
                       std::to_string(static_cast<int>(stats.mass_kg)) + "kg  energy " +
                       std::to_string(stats.energy_max) + "  armor " +
                       std::to_string(stats.armor_max);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (stats.weapon_names[i].empty()) continue;
        line += "  " + stats.weapon_names[i] + " (" +
                std::to_string(static_cast<int>(stats.dps_estimate[i])) + " dps)";
    }
    line += "  grenades: " + stats.grenade_line;
    ImGui::TextWrapped("%s", line.c_str());
}

void drawRow(LoadoutScreen* screen, int i, LoadoutSelectCallback const& on_select) {
    LoadoutScreenRow& row = screen->rows[i - 1];
    ImGui::PushID(i);
    ImGui::Separator();
    ImGui::Text("%d:", i);
    ImGui::SameLine();
    char name_buf[64];
    std::strncpy(name_buf, row.name.c_str(), sizeof(name_buf) - 1);
    name_buf[sizeof(name_buf) - 1] = '\0';
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::InputText("##name", name_buf, sizeof(name_buf))) {
        row.name = name_buf;
        screen->dirty = true;
    }
    ImGui::SameLine();
    bool changed = drawSuitCombo(&row.loadout.suit);
    int slot_number = 0;
    for (InventorySlot const slot : k_weapon_slots) {
        if (!suitHasSlot(row.loadout.suit, slot)) continue;
        ++slot_number;
        std::string const label = "slot " + std::to_string(slot_number) + " (" +
                                  slotCategoryLabel(categoryOfSlot(slot)) + ")";
        ImGui::SameLine();
        ImGui::TextUnformatted(label.c_str());
        ImGui::SameLine();
        changed |= drawWeaponCombo(label.c_str(), row.loadout.suit, slot,
                                   &row.loadout.weapons[static_cast<std::size_t>(slot)]);
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("grenade");
    ImGui::SameLine();
    changed |= drawGrenadeChassisCombo(&row.loadout.grenade.chassis);
    ImGui::SameLine();
    changed |= drawGrenadePayloadCombo(&row.loadout.grenade.payload);
    if (changed) {
        row.loadout = sanitizeLoadout(row.loadout);
        screen->dirty = true;
    }
    drawStatsLine(row.loadout);
    bool const valid = loadoutRowValid(row);
    if (!valid) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "INVALID");
    }
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Select")) on_select(i, row.loadout);
    ImGui::EndDisabled();
    ImGui::PopID();
}

void saveLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir) {
    for (int i = 1; i <= 9; ++i) {
        screen->rows[i - 1].loadout = sanitizeLoadout(screen->rows[i - 1].loadout);
        loadoutToConfig(*config, i, screen->rows[i - 1].name, screen->rows[i - 1].loadout);
    }
    std::map<ConfigSection, std::string> const selection = readActiveSelection(config_dir);
    auto const it = selection.find(ConfigSection::k_loadouts);
    std::string const name = it != selection.end() ? it->second : "default";
    std::error_code ec;
    std::filesystem::create_directories(config_dir, ec);
    std::ofstream file(config_dir + "/" + domainFileName(name, ConfigSection::k_loadouts),
                       std::ios::trunc);
    file << serializeGameConfigDomain(ConfigSection::k_loadouts, *config);
    screen->dirty = false;
}

}  // namespace

void openLoadoutScreen(LoadoutScreen* screen, GameConfig const& config) {
    screen->open = true;
    seedRows(screen, config);
}

void drawLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir,
                       LoadoutSelectCallback const& on_select) {
    if (!screen->open) return;
    ImGui::SetNextWindowSize(ImVec2(760.0f, 560.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Loadouts (N to close)", &screen->open);
    if (ImGui::Button("Save")) saveLoadoutScreen(screen, config, config_dir);
    ImGui::SameLine();
    if (ImGui::Button("Revert")) seedRows(screen, *config);
    ImGui::SameLine();
    ImGui::TextUnformatted(screen->dirty ? "(unsaved edits)" : "");
    for (int i = 1; i <= 9; ++i) drawRow(screen, i, on_select);
    ImGui::End();
}

}  // namespace unbound::app
