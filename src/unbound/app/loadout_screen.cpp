/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/loadout_screen.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "src/unbound/app/loadout_panel_model.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/keycaps.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::app {

// The four numbered weapon positions a row may draw a weapon combo for, in InventorySlot order.
constexpr std::array<InventorySlot, 4> k_weapon_slots = {
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4};

std::vector<weapon::WeaponType> weaponOptionsForSlot(Loadout const& row, InventorySlot slot) {
    std::vector<weapon::WeaponType> options = {weapon::WeaponType::k_none};
    for (weapon::WeaponDescription const& table_row : weapon::k_weapons) {
        if (table_row.category == weapon::WeaponCategoryType::k_melee ||
            weapon::isArmItemWeapon(table_row.type) ||
            table_row.type == weapon::WeaponType::k_none) {
            continue;
        }
        if (weaponFitsLoadout(row, slot, table_row.type)) options.push_back(table_row.type);
    }
    return options;
}

std::vector<weapon::WeaponType> meleeOptionsForLoadout(Loadout const& row) {
    std::vector<weapon::WeaponType> options;
    for (weapon::WeaponDescription const& table_row : weapon::k_weapons) {
        if (table_row.type == weapon::WeaponType::k_none) continue;
        if (weaponFitsLoadout(row, InventorySlot::k_melee, table_row.type)) {
            options.push_back(table_row.type);
        }
    }
    return options;
}

void noteLoadoutEdit(LoadoutScreen* screen, int row, InventorySlot slot) {
    screen->selected_row = row;
    screen->focused_slot = slot;
}

namespace {

/// \brief Inside an open combo, closes its popup when Escape was pressed this frame.
/// \detail ImGui closes popups on Escape only with keyboard navigation enabled, which this
///   project leaves off; main.cpp leaves an Escape to ImGui while a popup is open, so the
///   loadout screen's combos close themselves. Call only between a true BeginCombo and EndCombo.
void closeComboOnEscape() {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
}

// The window's own sizing (drawLoadoutScreen) fits the viewport with a fixed margin on every
// side (never runs off a short screen, e.g. 720px tall); the left column is
// k_left_column_fraction of the window's own content width, the right column the rest.
constexpr float k_loadout_window_margin_px = 24.0f;
constexpr float k_loadout_window_max_width_px = 900.0f;
constexpr float k_left_column_fraction = 0.55f;
// Room a weapon combo's own dropdown arrow and frame padding take beyond the label text itself
// (ImGui's combo box has no public "size to content" helper).
constexpr float k_weapon_combo_chrome_px = 40.0f;
// Weapon card colours: an improving delta, a worsening one, and a
// preview card's title (the HUD's warning amber).
constexpr ImU32 k_delta_better_color = IM_COL32(110, 220, 110, 255);
constexpr ImU32 k_delta_worse_color = IM_COL32(235, 90, 80, 255);
constexpr ImU32 k_preview_title_color = render::k_hud_warning_amber;
// The focused card's full-width background tint, under its NavHighlight frame.
constexpr ImU32 k_focused_card_tint = IM_COL32(255, 255, 255, 18);

// The width every weapon-slot combo (a numbered position, the arm's own weapon slot, or the melee
// slot) uses: the longest `weapon::describe(...).display_name` in
// `weapon::k_weapons` (arm_throw/none excluded -- never a combo option anywhere) plus
// k_weapon_combo_chrome_px, so no option's label -- including a size suffix like "Shuriken Launcher
// L" or "Grenade Launcher M", or the melee slot's own "Shock Baton" -- is ever clipped. Computed
// once (the font never changes size mid-session) on first call, which only ever happens inside a
// live ImGui frame (drawWeaponCombo/drawMeleeCombo are only reachable from drawLoadoutScreen).
float weaponComboWidthPx() {
    static float const k_width = [] {
        float longest = 0.0f;
        for (weapon::WeaponDescription const& row : weapon::k_weapons) {
            if (weapon::isArmItemWeapon(row.type) || row.type == weapon::WeaponType::k_none)
                continue;
            longest =
                std::max(longest, ImGui::CalcTextSize(std::string(row.display_name).c_str()).x);
        }
        return longest + k_weapon_combo_chrome_px;
    }();
    return k_width;
}

std::string capitalizedToken(std::string_view token) {
    std::string out(token);
    std::ranges::replace(out, '_', ' ');
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

void seedRows(LoadoutScreen* screen, GameConfig const& config) {
    for (int i = 1; i <= 9; ++i) {
        screen->rows[i - 1].name = loadoutName(config, i);
        screen->rows[i - 1].loadout = loadoutFromConfig(config, i);
    }
    screen->dirty = false;
    screen->focused_slot.reset();
}

std::string weaponOptionLabel(weapon::WeaponType t) {
    if (t == weapon::WeaponType::k_none) return "none";
    return std::string(weapon::describe(t).display_name);
}

bool drawSuitRadio(suit::SuitType* suit) {
    bool changed = false;
    for (std::size_t i = 0; i < suit::k_suits.size(); ++i) {
        if (i != 0) ImGui::SameLine();
        suit::SuitType const type = suit::k_suits[i].type;
        std::string const label(suit::k_suits[i].display_name);
        if (ImGui::RadioButton(label.c_str(), *suit == type)) {
            *suit = type;
            changed = true;
        }
    }
    return changed;
}

/// \brief Where a weapon-slot combo reports this frame's mouse hover.
struct ComboHover {
    std::optional<SlotPreview>& preview;         ///< Set by a hovered open-list option.
    std::optional<InventorySlot>& focused_slot;  ///< Set by a hovered closed combo.
};

/// \brief A weapon-slot combo over `options` for `slot`, writing the picked option to `*weapon`.
/// \detail While the list is open, a hovered option sets `hover.preview` to `{slot, option}`;
///   while it is closed, hovering the combo itself sets `hover.focused_slot` to `slot`.
bool drawSlotCombo(char const* combo_id, InventorySlot slot,
                   std::vector<weapon::WeaponType> const& options, weapon::WeaponType* weapon,
                   ComboHover hover) {
    bool changed = false;
    std::string const current_label = weaponOptionLabel(*weapon);
    ImGui::SetNextItemWidth(weaponComboWidthPx());
    if (ImGui::BeginCombo(combo_id, current_label.c_str())) {
        closeComboOnEscape();
        for (weapon::WeaponType const option : options) {
            bool const selected = option == *weapon;
            std::string const label = weaponOptionLabel(option);
            if (ImGui::Selectable(label.c_str(), selected)) {
                *weapon = option;
                changed = true;
            }
            if (ImGui::IsItemHovered()) hover.preview = SlotPreview{slot, option};
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    } else if (ImGui::IsItemHovered()) {
        hover.focused_slot = slot;
    }
    return changed;
}

bool drawWeaponCombo(char const* imgui_id, Loadout const& row, InventorySlot slot,
                     weapon::WeaponType* weapon, ComboHover hover) {
    ImGui::PushID(imgui_id);
    bool const changed = drawSlotCombo("##w", slot, weaponOptionsForSlot(row, slot), weapon, hover);
    ImGui::PopID();
    return changed;
}

// The melee slot's own combo -- meleeOptionsForLoadout's short list
// (today: the blade, the shock baton), no k_none entry (the melee slot may never sit empty).
bool drawMeleeCombo(Loadout const& row, weapon::WeaponType* weapon, ComboHover hover) {
    ImGui::PushID("melee");
    bool const changed = drawSlotCombo("##melee", InventorySlot::k_melee,
                                       meleeOptionsForLoadout(row), weapon, hover);
    ImGui::PopID();
    return changed;
}

bool drawUtilityChassisCombo(UtilityChassisOption* chassis) {
    bool changed = false;
    ImGui::PushID("chassis");
    ImGui::SetNextItemWidth(110.0f);
    std::string const current = utilityChassisLabel(*chassis);
    if (ImGui::BeginCombo("##chassis", current.c_str())) {
        closeComboOnEscape();
        for (UtilityChassisOption const option : utilityChassisOptions()) {
            bool const selected = option == *chassis;
            std::string const label = utilityChassisLabel(option);
            if (ImGui::Selectable(label.c_str(), selected) && !selected) {
                *chassis = option;
                changed = true;
            }
            if (option.behavior) {
                ImGui::SetItemTooltip("%s", grenadeChassisDescription(*option.behavior).c_str());
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

bool drawGrenadePayloadCombo(weapon::PayloadType* payload) {
    bool changed = false;
    ImGui::PushID("payload");
    ImGui::SetNextItemWidth(110.0f);
    std::string const current = capitalizedToken(weapon::name(*payload));
    if (ImGui::BeginCombo("##payload", current.c_str())) {
        closeComboOnEscape();
        for (weapon::PayloadType const option : armThrowPayloads()) {
            bool const selected = option == *payload;
            std::string const label = capitalizedToken(weapon::name(option));
            if (ImGui::Selectable(label.c_str(), selected) && !selected) {
                *payload = option;
                changed = true;
            }
            ImGui::SetItemTooltip("%s", grenadePayloadDescription(option).c_str());
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

/// \brief The arm's category combo: Utility, Weapon, Grapple, all always selectable. Returns
///   true only when a different category was picked.
bool drawArmCategoryCombo(ArmCategory* category) {
    static constexpr std::array<ArmCategory, 3> k_categories = {
        ArmCategory::k_utility, ArmCategory::k_weapon, ArmCategory::k_grapple};
    bool changed = false;
    ImGui::PushID("arm");
    ImGui::SetNextItemWidth(120.0f);
    std::string const current(armCategoryLabel(*category));
    if (ImGui::BeginCombo("##arm", current.c_str())) {
        closeComboOnEscape();
        for (ArmCategory const option : k_categories) {
            bool const selected = option == *category;
            std::string const label(armCategoryLabel(option));
            if (ImGui::Selectable(label.c_str(), selected) && !selected) {
                *category = option;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

/// \brief The deployable combo beside the Deployable chassis: Protector and Marker, each disabled
///   on a suit that cannot carry it (`deployableSelectable`, labelled by `deployableLabel`).
///   Returns true only when a different deployable was picked.
bool drawDeployableCombo(suit::SuitType suit, ArmItem* item) {
    bool changed = false;
    ImGui::PushID("deployable");
    ImGui::SetNextItemWidth(140.0f);
    std::string const current{deployableLabel(suit, *item)};
    if (ImGui::BeginCombo("##deployable", current.c_str())) {
        closeComboOnEscape();
        for (ArmItem const option : deployableArmItems()) {
            bool const selected = option == *item;
            std::string const label{deployableLabel(suit, option)};
            ImGui::BeginDisabled(!deployableSelectable(suit, option));
            if (ImGui::Selectable(label.c_str(), selected) && !selected) {
                *item = option;
                changed = true;
            }
            ImGui::EndDisabled();
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

// The left column's selectable list of all nine rows: key, name, a red INVALID tag. Clicking a
// row makes it screen->selected_row; does not touch focused_slot (only a weapon-slot combo edit or
// a hover over a closed weapon-slot combo does that).
void drawRowList(LoadoutScreen* screen) {
    ImGui::PushID("rows");
    for (int i = 1; i <= 9; ++i) {
        LoadoutScreenRow const& row = screen->rows[i - 1];
        ImGui::PushID(i);
        std::string const number = std::to_string(i);
        render::Keycap const cap{number, {}, screen->selected_row == i, 0, 0};
        // ISSUE 26-11-02-09 Menu key caps soft at a fractional UI scale
        float const cap_px = std::round(ImGui::GetTextLineHeight());
        ImVec2 const cap_origin = ImGui::GetCursorScreenPos();
        render::drawKeycaps(
            ImGui::GetWindowDrawList(), ImVec2(std::round(cap_origin.x), std::round(cap_origin.y)),
            cap_px, 0.0f, std::span(&cap, 1), false,
            ImGui::ColorConvertFloat4ToU32(render::k_keycap_glow_fill), ImGui::GetStyle().Alpha);
        ImGui::Dummy(ImVec2(cap_px, cap_px));
        ImGui::SameLine();
        if (ImGui::Selectable(row.name.c_str(), screen->selected_row == i)) {
            screen->selected_row = i;
        }
        if (!loadoutRowValid(row)) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "INVALID");
        }
        ImGui::PopID();
    }
    ImGui::PopID();
}

// The left column's editor for screen->selected_row only: name, suit, the suit's own weapon
// positions, the arm item (plus its own weapon combo/grenade submenus), Select.
void drawSelectedRowEditor(LoadoutScreen* screen, LoadoutSelectCallback const& on_select,
                           std::optional<SlotPreview>& hover) {
    ComboHover const combo_hover{hover, screen->focused_slot};
    int const i = screen->selected_row;
    LoadoutScreenRow& row = screen->rows[i - 1];
    ImGui::PushID("editor");
    ImGui::PushID(i);

    char name_buf[64];
    std::strncpy(name_buf, row.name.c_str(), sizeof(name_buf) - 1);
    name_buf[sizeof(name_buf) - 1] = '\0';
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::InputText("##name", name_buf, sizeof(name_buf))) {
        row.name = name_buf;
        screen->dirty = true;
    }

    if (drawSuitRadio(&row.loadout.suit)) {
        row.loadout = sanitizeLoadout(row.loadout);
        screen->dirty = true;
        screen->focused_slot.reset();
    }

    // The melee slot's own combo, ahead of the numbered positions (it is
    // always present, on every suit).
    ImGui::TextUnformatted("Melee:");
    ImGui::SameLine();
    if (drawMeleeCombo(row.loadout,
                       &row.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
                       combo_hover)) {
        row.loadout = sanitizeLoadout(row.loadout);
        screen->dirty = true;
        noteLoadoutEdit(screen, i, InventorySlot::k_melee);
    }

    int slot_number = 0;
    for (InventorySlot const slot : k_weapon_slots) {
        if (!suitHasSlot(row.loadout.suit, slot)) continue;
        ++slot_number;
        std::string const label = "Slot " + std::to_string(slot_number);
        ImGui::TextUnformatted(label.c_str());
        ImGui::SameLine();
        if (drawWeaponCombo(label.c_str(), row.loadout, slot,
                            &row.loadout.weapons[static_cast<std::size_t>(slot)], combo_hover)) {
            row.loadout = sanitizeLoadout(row.loadout);
            screen->dirty = true;
            noteLoadoutEdit(screen, i, slot);
        }
    }

    // The arm slot holds one weapon per combination; the screen edits it through the separate
    // choices that name it (category, then the chassis with its payload or deployable, or the
    // fired weapon).
    auto const commit_arm = [&] {
        row.loadout = sanitizeLoadout(row.loadout);
        screen->dirty = true;
        screen->focused_slot.reset();
    };
    weapon::WeaponType const arm = armWeapon(row.loadout);
    weapon::WeaponType const throwable =
        weapon::isArmThrowable(arm) ? arm : weapon::k_default_arm_throw;
    weapon::ImpactBehavior const remembered_chassis = weapon::behavior(throwable);
    weapon::PayloadType payload = weapon::payload(throwable);
    weapon::WeaponType fired = armItem(row.loadout) == ArmItem::k_weapon
                                   ? armWeapon(row.loadout)
                                   : weapon::WeaponType::k_none;

    ImGui::TextUnformatted("Arm:");
    ImGui::SameLine();
    ArmCategory category = armCategoryOf(armItem(row.loadout));
    if (drawArmCategoryCombo(&category)) {
        ArmItem const item = category == ArmCategory::k_weapon    ? ArmItem::k_weapon
                             : category == ArmCategory::k_grapple ? ArmItem::k_grapple
                                                                  : ArmItem::k_grenade;
        setArmChoices(row.loadout, item, remembered_chassis, payload, fired);
        commit_arm();
    }
    if (category == ArmCategory::k_weapon) {
        ImGui::SameLine();
        if (drawWeaponCombo("arm_weapon", row.loadout, InventorySlot::k_arm, &fired, combo_hover)) {
            setArmChoices(row.loadout, ArmItem::k_weapon, remembered_chassis, payload, fired);
            commit_arm();
        }
    }
    if (category == ArmCategory::k_utility) {
        ImGui::TextUnformatted("Utility:");
        ImGui::SameLine();
        UtilityChassisOption chassis = utilityChassisOf(row.loadout);
        if (drawUtilityChassisCombo(&chassis)) {
            applyUtilityChassis(row.loadout, chassis, payload);
            screen->dirty = true;
            screen->focused_slot.reset();
        }
        ImGui::SameLine();
        ArmItem deployable = armItem(row.loadout);
        if (isDeployableArmItem(deployable)) {
            if (drawDeployableCombo(row.loadout.suit, &deployable)) {
                setArmChoices(row.loadout, deployable, remembered_chassis, payload,
                              weapon::WeaponType::k_none);
                commit_arm();
            }
        } else {
            weapon::WeaponType const shown = armWeapon(row.loadout);
            weapon::ImpactBehavior const shown_chassis = weapon::behavior(
                weapon::isArmThrowable(shown) ? shown : weapon::k_default_arm_throw);
            if (drawGrenadePayloadCombo(&payload)) {
                setArmChoices(row.loadout, ArmItem::k_grenade, shown_chassis, payload,
                              weapon::WeaponType::k_none);
                commit_arm();
            }
        }
    }

    bool const valid = loadoutRowValid(row);
    if (!valid) {
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "INVALID");
    }
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Select")) on_select(i, row.loadout);
    ImGui::EndDisabled();
    ImGui::PopID();
    ImGui::PopID();
}

// The capacity block: each row's label, then its pips in one aligned column -- the first `filled`
// drawn solid in the text colour, the rest as hollow outlines in the disabled-text colour.
void drawCapacityRows(std::vector<CapacityRowView> const& rows) {
    float const font_size = ImGui::GetFontSize();
    float label_width = 0.0f;
    for (CapacityRowView const& cap_row : rows) {
        label_width = std::max(label_width, ImGui::CalcTextSize(cap_row.label.c_str()).x);
    }
    float const pip_x = ImGui::GetCursorPosX() + label_width + font_size;
    float const radius = 0.3f * font_size;
    ImU32 const filled_colour = ImGui::GetColorU32(ImGuiCol_Text);
    ImU32 const hollow_colour = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    ImDrawList* const draw_list = ImGui::GetWindowDrawList();
    for (CapacityRowView const& cap_row : rows) {
        ImGui::TextUnformatted(cap_row.label.c_str());
        ImGui::SameLine(pip_x);
        ImVec2 const origin = ImGui::GetCursorScreenPos();
        float const line_height = ImGui::GetTextLineHeight();
        ImGui::Dummy(ImVec2(static_cast<float>(cap_row.pips) * font_size, line_height));
        for (std::uint8_t p = 0; p < cap_row.pips; ++p) {
            ImVec2 const centre(origin.x + (static_cast<float>(p) + 0.5f) * font_size,
                                origin.y + 0.5f * line_height);
            if (p < cap_row.filled) {
                draw_list->AddCircleFilled(centre, radius, filled_colour);
            } else {
                draw_list->AddCircle(centre, radius, hollow_colour, 0, 1.5f);
            }
        }
    }
}

/// \brief Draws the non-colour cue in front of a delta at the cursor: a filled triangle in
///   `color`, pointing up for a `k_better` delta and down otherwise, one text line tall and
///   reserving its own width so the delta text follows on the same line.
void drawDeltaArrow(DeltaSense sense, ImU32 color) {
    float const line_h = ImGui::GetTextLineHeight();
    ImVec2 const origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(0.7f * line_h, line_h));
    float const center_x = origin.x + (0.35f * line_h);
    float const half_w = 0.3f * line_h;
    float const top = origin.y + (0.2f * line_h);
    float const bottom = origin.y + (0.8f * line_h);
    ImDrawList* const draw_list = ImGui::GetWindowDrawList();
    if (sense == DeltaSense::k_better) {
        draw_list->AddTriangleFilled(ImVec2(center_x, top), ImVec2(center_x + half_w, bottom),
                                     ImVec2(center_x - half_w, bottom), color);
    } else {
        draw_list->AddTriangleFilled(ImVec2(center_x - half_w, top), ImVec2(center_x + half_w, top),
                                     ImVec2(center_x, bottom), color);
    }
}

/// \brief One weapon card: title (highlight tone on a preview), lines with coloured deltas, each
///   led by its up/down arrow (drawDeltaArrow), and a
///   full-width tinted frame around it while the card is focused, scrolling it into view when
///   `scroll_into_view`.
void drawWeaponCard(WeaponCardView const& card, bool scroll_into_view) {
    ImGui::BeginGroup();
    if (card.preview) {
        ImGui::PushStyleColor(ImGuiCol_Text, k_preview_title_color);
        ImGui::TextUnformatted(card.title.c_str());
        ImGui::PopStyleColor();
    } else {
        ImGui::TextUnformatted(card.title.c_str());
    }
    ImGui::Indent();
    for (StatLineView const& line : card.lines) {
        ImGui::TextUnformatted(line.text.c_str());
        if (!line.delta.has_value()) continue;
        ImGui::SameLine();
        ImU32 const color =
            line.sense == DeltaSense::k_better ? k_delta_better_color : k_delta_worse_color;
        drawDeltaArrow(line.sense, color);
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(line.delta->c_str());
        ImGui::PopStyleColor();
    }
    ImGui::Unindent();
    ImGui::EndGroup();
    if (card.focused) {
        float const margin = 0.5f * ImGui::GetStyle().ItemSpacing.y;
        float const left = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMin().x;
        float const right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
        ImVec2 const min(left, ImGui::GetItemRectMin().y - margin);
        ImVec2 const max(right, ImGui::GetItemRectMax().y + margin);
        ImDrawList* const draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(min, max, k_focused_card_tint);
        draw_list->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_NavHighlight));
        if (scroll_into_view) {
            ImGui::SetScrollFromPosY(0.5f * (min.y + max.y) - ImGui::GetWindowPos().y, 0.5f);
        }
    }
}

// The right column: the LoadoutPanelModel blocks, the warning line in red.
void drawRightColumn(LoadoutScreenRow const& row, std::optional<InventorySlot> focused_slot,
                     std::optional<SlotPreview> hover, bool scroll_to_focus) {
    LoadoutPanelModel const model = loadoutPanelModel(row, focused_slot, hover);
    for (std::string const& line : model.suit_lines) ImGui::TextUnformatted(line.c_str());
    ImGui::Separator();
    drawCapacityRows(model.capacity_rows);
    for (WeaponCardView const& card : model.weapon_cards) {
        ImGui::Separator();
        drawWeaponCard(card, scroll_to_focus);
    }
    ImGui::Separator();
    for (std::string const& line : model.arm_lines) ImGui::TextUnformatted(line.c_str());
    for (std::string const& line : model.grenade_lines) ImGui::TextWrapped("%s", line.c_str());
    if (model.warning.has_value()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
        ImGui::TextWrapped("%s", model.warning->c_str());
        ImGui::PopStyleColor();
    }
}

// Sanitizes every row and folds the rows into `config`'s loadouts fields.
void applyRowsToConfig(LoadoutScreen* screen, GameConfig* config) {
    for (int i = 1; i <= 9; ++i) {
        screen->rows[i - 1].loadout = sanitizeLoadout(screen->rows[i - 1].loadout);
        loadoutToConfig(*config, i, screen->rows[i - 1].name, screen->rows[i - 1].loadout);
    }
}

// Writes `config`'s loadouts domain to `<name>.loadouts.cfg` under `config_dir`.
void writeLoadoutsFile(std::string const& config_dir, std::string const& name,
                       GameConfig const& config) {
    if (isReadOnlyConfigFile(name, ConfigSection::k_loadouts)) return;
    std::error_code ec;
    std::filesystem::create_directories(config_dir, ec);
    std::ofstream file(config_dir + "/" + domainFileName(name, ConfigSection::k_loadouts),
                       std::ios::trunc);
    file << serializeGameConfigDomain(ConfigSection::k_loadouts, config);
}

// Save: writes the active loadouts file, or -- over a read-only one -- opens the "Save loadouts
// as" prompt when the rows changed and only clears `dirty` when they did not.
void saveLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir) {
    std::map<ConfigSection, std::string> const selection = readActiveSelection(config_dir);
    auto const it = selection.find(ConfigSection::k_loadouts);
    std::string const name =
        it != selection.end() ? it->second : std::string(k_protected_config_name);
    if (isReadOnlyConfigFile(name, ConfigSection::k_loadouts)) {
        GameConfig candidate = *config;
        applyRowsToConfig(screen, &candidate);
        GameConfig const read_only_config = loadGameConfigNamedSet(config_dir, name);
        if (domainDiffers(ConfigSection::k_loadouts, candidate, read_only_config)) {
            screen->save_prompt = std::string();
            screen->save_error.clear();
            return;
        }
        *config = candidate;
        screen->dirty = false;
        return;
    }
    applyRowsToConfig(screen, config);
    writeLoadoutsFile(config_dir, name, *config);
    screen->dirty = false;
}

// The "Save loadouts as" modal: OK with a valid name that is not read-only writes and activates
// it.
void drawSaveLoadoutsPrompt(LoadoutScreen* screen, GameConfig* config,
                            std::string const& config_dir) {
    if (!screen->save_prompt.has_value()) return;
    char const* const title = "Save loadouts as";
    if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("These loadouts are read-only. Name for your loadouts:");
    char buf[64];
    std::strncpy(buf, screen->save_prompt->c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    if (ImGui::InputText("name", buf, sizeof(buf))) *screen->save_prompt = buf;
    if (!screen->save_error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", screen->save_error.c_str());
    bool close = false;
    if (ImGui::Button("OK")) {
        std::string const name = *screen->save_prompt;
        if (!isValidConfigName(name)) {
            screen->save_error = "'" + name + "' is not a valid name (a-z, 0-9, _ and -)";
        } else if (isReadOnlyConfigFile(name, ConfigSection::k_loadouts)) {
            screen->save_error = name + " is read-only; choose another name";
        } else {
            applyRowsToConfig(screen, config);
            writeLoadoutsFile(config_dir, name, *config);
            std::map<ConfigSection, std::string> selection = readActiveSelection(config_dir);
            selection[ConfigSection::k_loadouts] = name;
            writeActiveSelection(config_dir, selection);
            screen->dirty = false;
            screen->save_prompt.reset();
            screen->save_error.clear();
            close = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        screen->save_prompt.reset();
        screen->save_error.clear();
        close = true;
    }
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

}  // namespace

std::string_view armCategoryLabel(ArmCategory category) {
    switch (category) {
        case ArmCategory::k_utility:
            return "Utility";
        case ArmCategory::k_weapon:
            return "Weapon";
        case ArmCategory::k_grapple:
            return "Grapple";
    }
    return "Utility";
}

std::vector<UtilityChassisOption> utilityChassisOptions() {
    std::vector<UtilityChassisOption> options;
    for (weapon::ImpactBehavior const behavior : armThrowBehaviors()) {
        options.push_back(UtilityChassisOption{behavior});
    }
    options.push_back(UtilityChassisOption{std::nullopt});
    return options;
}

std::string utilityChassisLabel(UtilityChassisOption option) {
    if (!option.behavior) return "Deployable";
    return capitalizedToken(weapon::name(*option.behavior));
}

UtilityChassisOption utilityChassisOf(Loadout const& loadout) {
    if (isDeployableArmItem(armItem(loadout))) return UtilityChassisOption{std::nullopt};
    weapon::WeaponType const arm = armWeapon(loadout);
    weapon::WeaponType const throwable =
        weapon::isArmThrowable(arm) ? arm : weapon::k_default_arm_throw;
    return UtilityChassisOption{weapon::behavior(throwable)};
}

void applyUtilityChassis(Loadout& loadout, UtilityChassisOption option,
                         weapon::PayloadType payload) {
    if (!option.behavior) {
        if (isDeployableArmItem(armItem(loadout))) return;
        setArmChoices(loadout, defaultDeployable(), weapon::ImpactBehavior::k_bouncy,
                      weapon::PayloadType::k_explosive, weapon::WeaponType::k_none);
    } else {
        setArmChoices(loadout, ArmItem::k_grenade, *option.behavior, payload,
                      weapon::WeaponType::k_none);
    }
    loadout = sanitizeLoadout(loadout);
}

void openLoadoutScreen(LoadoutScreen* screen, GameConfig const& config) {
    screen->open = true;
    seedRows(screen, config);
}

void drawLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir,
                       LoadoutSelectCallback const& on_select) {
    if (!screen->open) return;
    // Sized to the viewport (minus a fixed margin) rather than a flat 760x560 -- a 720px-tall
    // screen must never see the window run off its bottom.
    ImVec2 const display_size = ImGui::GetIO().DisplaySize;
    float const window_w =
        std::min(k_loadout_window_max_width_px, display_size.x - 2.0f * k_loadout_window_margin_px);
    float const window_h = display_size.y - 2.0f * k_loadout_window_margin_px;
    ImGui::SetNextWindowPos(ImVec2(display_size.x * 0.5f, display_size.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(window_w, window_h), ImGuiCond_Always);
    ImGui::Begin("Loadouts (N or Esc to close)", &screen->open, ImGuiWindowFlags_NoResize);
    if (ImGui::Button("Save")) saveLoadoutScreen(screen, config, config_dir);
    ImGui::SameLine();
    if (ImGui::Button("Revert")) seedRows(screen, *config);
    ImGui::SameLine();
    ImGui::TextUnformatted(screen->dirty ? "(unsaved edits)" : "");
    ImGui::Separator();

    float const content_w = ImGui::GetContentRegionAvail().x;
    float const left_w = content_w * k_left_column_fraction;
    float const right_w = content_w - left_w - ImGui::GetStyle().ItemSpacing.x;
    ImGui::BeginChild("##left", ImVec2(left_w, 0.0f), ImGuiChildFlags_Borders);
    drawRowList(screen);
    ImGui::Separator();
    std::optional<SlotPreview> hover;
    drawSelectedRowEditor(screen, on_select, hover);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##right", ImVec2(right_w, 0.0f), ImGuiChildFlags_Borders);
    drawRightColumn(screen->rows[static_cast<std::size_t>(screen->selected_row - 1)],
                    screen->focused_slot, hover, screen->focused_slot != screen->scrolled_to_slot);
    screen->scrolled_to_slot = screen->focused_slot;
    ImGui::EndChild();
    drawSaveLoadoutsPrompt(screen, config, config_dir);
    ImGui::End();
}

}  // namespace unbound::app
