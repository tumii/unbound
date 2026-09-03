#include "src/unbound/app/loadout_screen.hpp"

#include <imgui.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <system_error>
#include <vector>

#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/app/loadout_stats.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound::app {

namespace {

constexpr std::array<InventorySlot, 4> k_weapon_slots = {
    InventorySlot::k_sidearm, InventorySlot::k_small, InventorySlot::k_medium,
    InventorySlot::k_large};
constexpr std::array<char const*, 4> k_weapon_slot_labels = {"sidearm", "small", "medium", "large"};

void seedRows(LoadoutScreen* screen, GameConfig const& config) {
    for (int i = 1; i <= 9; ++i) {
        screen->rows[i - 1].name = loadoutName(config, i);
        screen->rows[i - 1].loadout = loadoutFromConfig(config, i);
    }
    screen->dirty = false;
}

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
    if (!suitHasSlot(suit, slot)) {
        ImGui::BeginDisabled();
        ImGui::SetNextItemWidth(140.0f);
        if (ImGui::BeginCombo("##w", "-")) ImGui::EndCombo();
        ImGui::EndDisabled();
        ImGui::PopID();
        return false;
    }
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
    for (std::size_t s = 0; s < k_weapon_slots.size(); ++s) {
        ImGui::SameLine();
        ImGui::TextUnformatted(k_weapon_slot_labels[s]);
        ImGui::SameLine();
        changed |=
            drawWeaponCombo(k_weapon_slot_labels[s], row.loadout.suit, k_weapon_slots[s],
                            &row.loadout.weapons[static_cast<std::size_t>(k_weapon_slots[s])]);
    }
    if (changed) {
        row.loadout = sanitizeLoadout(row.loadout);
        screen->dirty = true;
    }
    drawStatsLine(row.loadout);
    if (ImGui::Button("Select")) on_select(i, row.loadout);
    ImGui::PopID();
}

void saveLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir) {
    for (int i = 1; i <= 9; ++i) {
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
