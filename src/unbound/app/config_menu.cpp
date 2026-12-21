/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/config_menu.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <variant>

#include "src/unbound/app/binding_capture.hpp"
#include "src/unbound/config/fov_order.hpp"

namespace unbound::app {

std::string resolveSaveAsName(std::string_view save_as_text, std::string_view active_name) {
    return std::string(save_as_text.empty() ? active_name : save_as_text);
}

ConfigWidgetKind widgetKindForField(FieldSpec const& spec) {
    return std::visit(
        [](auto const& field) -> ConfigWidgetKind {
            using Field = std::decay_t<decltype(field)>;
            if constexpr (std::is_same_v<Field, IntField>) {
                return ConfigWidgetKind::k_slider_int;
            } else if constexpr (std::is_same_v<Field, BoolField>) {
                return ConfigWidgetKind::k_checkbox;
            } else if constexpr (std::is_same_v<Field, DoubleField>) {
                return ConfigWidgetKind::k_slider_float;
            } else if constexpr (std::is_same_v<Field, StringField>) {
                return ConfigWidgetKind::k_input_text;
            } else if constexpr (std::is_same_v<Field, EnumField>) {
                return ConfigWidgetKind::k_combo;
            } else if constexpr (std::is_same_v<Field, ColorField>) {
                return ConfigWidgetKind::k_color_edit;
            } else {  // BindingField
                return ConfigWidgetKind::k_keybind_capture;
            }
        },
        spec);
}

bool fieldAppliesLive(FieldDescriptor const& field) {
    switch (field.section) {
        case ConfigSection::k_input:
        case ConfigSection::k_player:
        case ConfigSection::k_hud:
        case ConfigSection::k_recording:
        case ConfigSection::k_loadouts:
            return true;
        case ConfigSection::k_sound:
            return !field.key.starts_with("voice_pack_");
        case ConfigSection::k_game:
            return field.key != "view_mode" && field.key != "simulated_ping_ms";
        case ConfigSection::k_graphics:
            return field.key == "window_mode" || field.key == "suit_model" ||
                   field.key == "body_motion" || field.key == "death_debris" ||
                   field.key == "glow_percent" || field.key == "local_lights" ||
                   field.key == "bounds_grid_distance_m" || field.key == "self_view" ||
                   field.key == "vsync" || field.key == "max_render_fps" ||
                   field.key == "screenshot_dir";
        case ConfigSection::k_server:
            return field.key == "spawn_reservation_distance_m";
    }
    return false;
}

DomainSaveAction domainSaveAction(std::string_view resolved_name, std::string_view active_name,
                                  ConfigSection domain, bool domain_unsaved) {
    if (resolved_name == active_name && !domain_unsaved) return DomainSaveAction::k_ignore;
    if (isReadOnlyConfigFile(resolved_name, domain)) return DomainSaveAction::k_prompt;
    if (isValidConfigName(std::string(resolved_name))) return DomainSaveAction::k_write;
    return DomainSaveAction::k_ignore;
}

std::string_view configTabLabel(ConfigSection section) {
    switch (section) {
        case ConfigSection::k_graphics:
            return "gfx";
        case ConfigSection::k_recording:
            return "rec";
        default:
            return configSectionName(section);
    }
}

bool fieldShownInMenu(FieldDescriptor const& field, bool show_advanced) {
    if (field.hidden) return false;
    if (show_advanced) return true;
    return !field.advanced && field.section != ConfigSection::k_hud &&
           field.section != ConfigSection::k_loadouts;
}

bool fieldMattersFor(FieldDescriptor const& field, GameConfig const& config) {
    return field.key != "mesh_quality" || config.suit_model == "mesh";
}

std::string loadoutHintText(GameConfig const& config) {
    std::string const key =
        config.bind_loadout_screen.primary.empty() ? "unbound" : config.bind_loadout_screen.primary;
    return "Raw loadout fields. Edit them in the loadout screen (" + key + ").";
}

void saveConfigDomain(std::string const& config_dir, ConfigSection domain, std::string const& name,
                      GameConfig const& config) {
    if (isReadOnlyConfigFile(name, domain)) return;
    std::error_code ec;
    std::filesystem::create_directories(config_dir, ec);
    std::ofstream file(config_dir + "/" + domainFileName(name, domain), std::ios::trunc);
    file << serializeGameConfigDomain(domain, config);
}

std::vector<ConfigSection> unsavedDomains(GameConfig const& config, GameConfig const& saved) {
    std::vector<ConfigSection> unsaved;
    for (ConfigSection const domain : allConfigSections()) {
        if (domainDiffers(domain, config, saved)) unsaved.push_back(domain);
    }
    return unsaved;
}

namespace {

constexpr float k_label_column_px = 220.0f;

// Drag, not Slider: with io.ConfigDragClickToInputText (set once in main.cpp)
// a click-release with no drag turns the widget into a text box, so an exact
// value can be typed. ImGuiSliderFlags_AlwaysClamp keeps the descriptor's
// min/max in force either way -- typing past it clamps back on commit, same
// as dragging past the end.
bool drawIntField(IntField const& field, GameConfig* config) {
    int value = config->*field.member;
    bool const changed = ImGui::DragInt("##w", &value, 1.0f, field.min, field.max, "%d",
                                        ImGuiSliderFlags_AlwaysClamp);
    if (changed) config->*field.member = value;
    return changed;
}

bool drawDoubleField(DoubleField const& field, GameConfig* config) {
    float value = static_cast<float>(config->*field.member);
    bool const changed =
        ImGui::DragFloat("##w", &value, 1.0f, static_cast<float>(field.min),
                         static_cast<float>(field.max), "%.3f", ImGuiSliderFlags_AlwaysClamp);
    if (changed) config->*field.member = static_cast<double>(value);
    return changed;
}

// Refreshed from `config` every frame and written back on every edit -- safe
// with ImGui::InputText because it returns true (and we commit) on every
// keystroke, so next frame's refresh reproduces exactly what the user typed.
bool drawStringField(StringField const& field, GameConfig* config) {
    char buf[256];
    std::strncpy(buf, (config->*field.member).c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    bool const changed = ImGui::InputText("##w", buf, sizeof(buf));
    if (changed) config->*field.member = buf;
    return changed;
}

bool drawEnumField(EnumField const& field, GameConfig* config) {
    bool changed = false;
    std::string const& current = config->*field.member;
    if (ImGui::BeginCombo("##w", current.c_str())) {
        for (std::string_view choice : field.choices) {
            bool const selected = current == choice;
            std::string const label(choice);
            if (ImGui::Selectable(label.c_str(), selected)) {
                config->*field.member = label;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool drawBoolField(BoolField const& field, GameConfig* config) {
    bool value = config->*field.member;
    bool const changed = ImGui::Checkbox("##w", &value);
    if (changed) config->*field.member = value;
    return changed;
}

bool drawColorField(ColorField const& field, GameConfig* config) {
    float col[3] = {static_cast<float>(config->*field.r) / 255.0f,
                    static_cast<float>(config->*field.g) / 255.0f,
                    static_cast<float>(config->*field.b) / 255.0f};
    bool const changed = ImGui::ColorEdit3("##w", col);
    if (changed) {
        config->*field.r = std::clamp(static_cast<int>(std::lround(col[0] * 255.0f)), 0, 255);
        config->*field.g = std::clamp(static_cast<int>(std::lround(col[1] * 255.0f)), 0, 255);
        config->*field.b = std::clamp(static_cast<int>(std::lround(col[2] * 255.0f)), 0, 255);
    }
    return changed;
}

// Two side-by-side buttons (primary/secondary slot), each a capture target:
// click starts menu->capturing, feedConfigMenuEvent finishes it on a later
// frame's key/mouse-button-down event. Never mutates `config` itself.
void drawBindingField(std::string_view key, BindingField const& field, ConfigMenuState* menu,
                      GameConfig* config) {
    GameConfig::Binding& binding = config->*field.member;
    std::string const key_str(key);
    for (int slot = 0; slot < 2; ++slot) {
        if (slot == 1) ImGui::SameLine();
        std::string& name = slot == 0 ? binding.primary : binding.secondary;
        bool const capturing_this = menu->capturing.has_value() &&
                                    menu->capturing->first == key_str &&
                                    menu->capturing->second == slot;
        std::string const label =
            capturing_this ? "press key/mouse..." : (name.empty() ? "-" : name);
        ImGui::PushID(slot);
        if (ImGui::Button(label.c_str(), ImVec2(140.0f, 0.0f))) {
            menu->capturing = std::make_pair(key_str, slot);
        }
        ImGui::PopID();
    }
}

// Copies just `domain`'s fields from `src` onto `dst`, leaving every other
// domain's fields in `dst` untouched -- the piece parseGameConfigDomain
// doesn't do on its own (it returns a FULL GameConfig assembled onto
// whatever base you gave it).
void copyDomainFields(ConfigSection domain, GameConfig const& src, GameConfig* dst) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != domain) continue;
        std::visit(
            [&](auto const& f) {
                using Field = std::decay_t<decltype(f)>;
                if constexpr (std::is_same_v<Field, ColorField>) {
                    dst->*f.r = src.*f.r;
                    dst->*f.g = src.*f.g;
                    dst->*f.b = src.*f.b;
                } else {
                    dst->*f.member = src.*f.member;
                }
            },
            field.spec);
    }
}

// Loads `name`'s saved file for `domain` (schema defaults if the file isn't
// on disk yet -- e.g. "default" before its first save) and copies just that
// domain's fields into `config`.
void loadDomainInto(std::string const& config_dir, ConfigSection domain, std::string const& name,
                    GameConfig* config) {
    std::ifstream file(config_dir + "/" + domainFileName(name, domain));
    std::ostringstream text;
    if (file) text << file.rdbuf();
    DomainParseResult const result = parseGameConfigDomain(domain, text.str(), GameConfig{});
    copyDomainFields(domain, result.config, config);
}

// The hud domain's `#RRGGBB[AA]` colour-picker button for one hud_element_N row: parses the row's
// current text (StringField), and -- only when it parses -- offers a small button that opens an
// ImGui::ColorEdit4 popup bound to the parsed element's `color` token, writing the edited element
// straight back into the field as serializeHudElement's canonical text on every change. A line
// that does not currently parse (e.g. mid-edit) shows no button -- fixing the text first is what
// the status line above (drawConfigMenu) is for.
void drawHudColorPickerButton(StringField const& field, GameConfig* config) {
    std::string& line = config->*field.member;
    std::variant<render::HudElement, render::HudParseError> parsed =
        render::parseHudElement(line, 0);
    if (!std::holds_alternative<render::HudElement>(parsed)) return;
    render::HudElement element = std::get<render::HudElement>(parsed);
    ImGui::SameLine();
    if (ImGui::SmallButton("color")) ImGui::OpenPopup("hud_color_popup");
    if (ImGui::BeginPopup("hud_color_popup")) {
        float col[4] = {static_cast<float>(element.color.r) / 255.0f,
                        static_cast<float>(element.color.g) / 255.0f,
                        static_cast<float>(element.color.b) / 255.0f,
                        static_cast<float>(element.color.a) / 255.0f};
        if (ImGui::ColorEdit4("##hud_color", col)) {
            element.color = render::HudColor{
                static_cast<std::uint8_t>(std::lround(std::clamp(col[0], 0.0f, 1.0f) * 255.0f)),
                static_cast<std::uint8_t>(std::lround(std::clamp(col[1], 0.0f, 1.0f) * 255.0f)),
                static_cast<std::uint8_t>(std::lround(std::clamp(col[2], 0.0f, 1.0f) * 255.0f)),
                static_cast<std::uint8_t>(std::lround(std::clamp(col[3], 0.0f, 1.0f) * 255.0f))};
            line = render::serializeHudElement(element);
        }
        ImGui::EndPopup();
    }
}

// `name` as it fits in `width` pixels of the current font: whole when it fits, else its longest
// prefix that fits with "..." appended (just "..." when not even one character does).
std::string ellipsizedToWidth(std::string const& name, float width) {
    if (ImGui::CalcTextSize(name.c_str()).x <= width) return name;
    std::string shortened = name;
    while (!shortened.empty()) {
        shortened.pop_back();
        if (ImGui::CalcTextSize((shortened + "...").c_str()).x <= width) break;
    }
    return shortened + "...";
}

// The per-domain "config: [load v] [new name] [save]" bar drawn atop each tab's field list. A load
// or a save also records the domain's fields in menu->saved.
void drawDomainBar(ConfigMenuState* menu, GameConfig* config, ConfigSection domain,
                   bool* input_domain_loaded) {
    ImGui::PushID(static_cast<int>(domain));
    ImGui::TextUnformatted("config:");
    ImGui::SameLine();
    // A name too long for the combo's preview is shortened with an ellipsis; hovering the combo
    // shows it whole.
    float const combo_width = 160.0f;
    ImGui::SetNextItemWidth(combo_width);
    std::string& active = menu->active_selection[domain];
    float const preview_width =
        combo_width - ImGui::GetFrameHeight() - 2.0f * ImGui::GetStyle().FramePadding.x;
    std::string const preview = ellipsizedToWidth(active, preview_width);
    bool const combo_open = ImGui::BeginCombo("##load", preview.c_str());
    if (preview != active && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", active.c_str());
    if (combo_open) {
        for (std::string const& name : menu->discovered_names[domain]) {
            bool const selected = name == active;
            if (ImGui::Selectable(name.c_str(), selected) && name != active) {
                loadDomainInto(menu->config_dir, domain, name, config);
                active = name;
                copyDomainFields(domain, *config, &menu->saved);
                // Prefills the name field with the just-loaded name, so a plain
                // "save" click overwrites it without retyping.
                menu->save_as_name[domain] = name;
                writeActiveSelection(menu->config_dir, menu->active_selection);
                if (domain == ConfigSection::k_input) *input_domain_loaded = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(140.0f);
    char buf[64];
    std::strncpy(buf, menu->save_as_name[domain].c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    if (ImGui::InputTextWithHint("##saveas", "new name (optional)", buf, sizeof(buf)))
        menu->save_as_name[domain] = buf;
    ImGui::SameLine();
    // An empty name field falls back to the active/loaded name, so re-saving
    // over it needs no retyping (the dropdown selection above already
    // prefills this text; this also covers a fresh menu open before any
    // selection is made).
    std::string const resolved_name = resolveSaveAsName(menu->save_as_name[domain], active);
    DomainSaveAction const save_action =
        ImGui::Button("save") ? domainSaveAction(resolved_name, active, domain,
                                                 domainDiffers(domain, *config, menu->saved))
                              : DomainSaveAction::k_ignore;
    if (save_action == DomainSaveAction::k_prompt) {
        menu->save_prompt = SaveAsPrompt{{domain}, {}, {}};
    } else if (save_action == DomainSaveAction::k_write) {
        saveConfigDomain(menu->config_dir, domain, resolved_name, *config);
        menu->discovered_names[domain] = discoverConfigNames(menu->config_dir, domain);
        active = resolved_name;
        menu->save_as_name[domain] = resolved_name;
        copyDomainFields(domain, *config, &menu->saved);
        writeActiveSelection(menu->config_dir, menu->active_selection);
    }
    ImGui::PopID();
}

// Extracts one `key=value` token's value from a serialized HUD element line (see
// render::serializeHudElement's own format) -- used only to compare a line's type/name across
// schema versions, never a full-line compare (an anchor/offset/color/size-only edit is a
// deliberate customization, not staleness).
std::string_view hudLineFieldValue(std::string_view line, std::string_view key) {
    std::size_t pos = 0;
    while (pos <= line.size()) {
        std::size_t const space = line.find(' ', pos);
        std::string_view const token =
            space == std::string_view::npos ? line.substr(pos) : line.substr(pos, space - pos);
        std::size_t const eq = token.find('=');
        if (eq != std::string_view::npos && token.substr(0, eq) == key) return token.substr(eq + 1);
        if (space == std::string_view::npos) break;
        pos = space + 1;
    }
    return {};
}

// True when the personal hud config looks like it predates the currently shipped
// render::defaultHudLines(): either hud_element_14 is missing outright (a pre-crosshair-file
// layout), or one of the first 14 default-seeded lines' type or name no longer matches the
// current default at the same index -- see config_menu.hpp's drawConfigMenu doc for why only
// type/name are compared, not the whole line.
bool hudConfigLooksStale(GameConfig const& config) {
    if (config.hud_element_14.empty()) return true;
    std::array<std::string, 64> const defaults = render::defaultHudLines();
    std::array<std::string const*, 14> const current = {
        &config.hud_element_1,  &config.hud_element_2,  &config.hud_element_3,
        &config.hud_element_4,  &config.hud_element_5,  &config.hud_element_6,
        &config.hud_element_7,  &config.hud_element_8,  &config.hud_element_9,
        &config.hud_element_10, &config.hud_element_11, &config.hud_element_12,
        &config.hud_element_13, &config.hud_element_14};
    for (std::size_t i = 0; i < current.size(); ++i) {
        if (hudLineFieldValue(*current[i], "type") != hudLineFieldValue(defaults[i], "type")) {
            return true;
        }
        if (hudLineFieldValue(*current[i], "name") != hudLineFieldValue(defaults[i], "name")) {
            return true;
        }
    }
    return false;
}

// The "Save as new config" modal for menu->save_prompt: OK -> commitSaveAsPrompt, Cancel -> close
// with nothing written.
void drawSaveAsPrompt(ConfigMenuState* menu, GameConfig const& config) {
    if (!menu->save_prompt.has_value()) return;
    char const* const title = "Save as new config";
    if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    std::string domains;
    for (ConfigSection const domain : menu->save_prompt->domains) {
        if (!domains.empty()) domains += ", ";
        domains += configSectionName(domain);
    }
    ImGui::Text("This config is read-only. Name for your changes to: %s", domains.c_str());
    char buf[64];
    std::strncpy(buf, menu->save_prompt->name.c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    if (ImGui::InputText("name", buf, sizeof(buf))) menu->save_prompt->name = buf;
    if (!menu->save_prompt->error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", menu->save_prompt->error.c_str());
    bool close = false;
    if (ImGui::Button("OK")) close = commitSaveAsPrompt(menu, config);
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        menu->save_prompt.reset();
        close = true;
    }
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

/// \brief The "Quit game" modal while menu->quit_confirm_open: "Quit" sets `*out_quit_game`,
///   "Cancel" clears quit_confirm_open.
void drawQuitConfirm(ConfigMenuState* menu, GameConfig const& config, bool* out_quit_game) {
    if (!menu->quit_confirm_open) return;
    char const* const title = "Quit game";
    if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted(
        quitConfirmText(menu->hosting, unsavedDomains(config, menu->saved)).c_str());
    if (ImGui::Button("Quit")) *out_quit_game = true;
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        menu->quit_confirm_open = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

}  // namespace

std::string quitConfirmText(bool hosting, std::span<ConfigSection const> unsaved) {
    std::string text = "Quit the game?";
    if (hosting) text += "\nPlayers connected to you will be dropped.";
    if (!unsaved.empty()) {
        text += "\nUnsaved changes in: ";
        for (std::size_t i = 0; i < unsaved.size(); ++i) {
            if (i > 0) text += ", ";
            text += configSectionName(unsaved[i]);
        }
        text += ". Save them in their tabs first.";
    }
    return text;
}

bool commitSaveAsPrompt(ConfigMenuState* menu, GameConfig const& config) {
    assert(menu->save_prompt.has_value());
    SaveAsPrompt& prompt = *menu->save_prompt;
    if (!isValidConfigName(prompt.name)) {
        prompt.error = "'" + prompt.name + "' is not a valid name (a-z, 0-9, _ and -)";
        return false;
    }
    if (std::ranges::any_of(prompt.domains, [&](ConfigSection domain) {
            return isReadOnlyConfigFile(prompt.name, domain);
        })) {
        prompt.error = prompt.name + " is read-only; choose another name";
        return false;
    }
    for (ConfigSection const domain : prompt.domains) {
        saveConfigDomain(menu->config_dir, domain, prompt.name, config);
        menu->active_selection[domain] = prompt.name;
        menu->save_as_name[domain] = prompt.name;
        copyDomainFields(domain, config, &menu->saved);
    }
    writeActiveSelection(menu->config_dir, menu->active_selection);
    for (ConfigSection const domain : allConfigSections()) {
        menu->discovered_names[domain] = discoverConfigNames(menu->config_dir, domain);
    }
    menu->save_prompt.reset();
    return true;
}

void openConfigMenu(ConfigMenuState* menu, std::string const& config_dir) {
    menu->open = true;
    menu->config_dir = config_dir;
    menu->active_selection = readActiveSelection(config_dir);
    for (ConfigSection const domain : allConfigSections()) {
        menu->discovered_names[domain] = discoverConfigNames(config_dir, domain);
        auto const it = menu->active_selection.find(domain);
        std::string name =
            it != menu->active_selection.end() ? it->second : std::string(k_protected_config_name);
        // The same fallback loadGameConfigFromDomains takes: an invalid name, or a name whose
        // file is missing, reads default.<domain>.cfg.
        if (!isValidConfigName(name) ||
            (!isProtectedConfigName(name) &&
             !std::filesystem::exists(config_dir + "/" + domainFileName(name, domain)))) {
            name = std::string(k_protected_config_name);
        }
        loadDomainInto(config_dir, domain, name, &menu->saved);
    }
    if (menu->window_mode_fallback.has_value() &&
        menu->saved.window_mode == menu->window_mode_fallback->requested) {
        menu->saved.window_mode = menu->window_mode_fallback->applied;
    }
    menu->capturing.reset();
    menu->quit_confirm_open = false;
}

void recordDomainSaved(ConfigMenuState* menu, ConfigSection domain, GameConfig const& on_disk) {
    copyDomainFields(domain, on_disk, &menu->saved);
}

namespace {

/// \brief Draws the development tab's content: the time-scale slider, the paused checkbox and the
///   reset button, disabled when `!allowed`. Edits land in `*time_scale`.
void drawDevelopmentSection(TimeScale* time_scale, bool allowed) {
    ImGui::TextDisabled("this session only, not saved");
    if (!allowed) ImGui::TextDisabled("local sessions only");
    ImGui::BeginDisabled(!allowed);
    int percent = time_scale->percent;
    if (ImGui::SliderInt("time scale %", &percent, k_time_scale_min_percent,
                         k_time_scale_max_percent)) {
        *time_scale = withTimeScalePercent(*time_scale, percent);
    }
    bool paused = time_scale->paused;
    if (ImGui::Checkbox("paused", &paused)) {
        *time_scale = applyTimeScaleCommand(*time_scale, TimeScaleCommand::k_toggle_pause);
    }
    if (ImGui::Button("reset (100 %)")) {
        *time_scale = applyTimeScaleCommand(*time_scale, TimeScaleCommand::k_reset);
    }
    ImGui::EndDisabled();
}

/// \brief After the int field `key` changed, keeps fov_min_deg <= fov_deg <= fov_max_deg in
///   `config` by moving the other two FOV settings to the edited one (pushFovNeighbours); any
///   other key leaves `config` unchanged.
/// \pre config non-null.
void pushFovOrder(std::string_view key, GameConfig* config) {
    FovField edited{};
    if (key == "fov_min_deg") {
        edited = FovField::k_min;
    } else if (key == "fov_deg") {
        edited = FovField::k_rest;
    } else if (key == "fov_max_deg") {
        edited = FovField::k_max;
    } else {
        return;
    }
    pushFovNeighbours(&config->fov_min_deg, &config->fov_deg, &config->fov_max_deg, edited);
}

/// \brief Draws one field row: the label at x 0, the value widget at k_label_column_px and, when
///   the field is not fieldAppliesLive, "(restart)" after it. Width-taking widgets (int, double,
///   string, enum) stop short of a column reserved for the tag on every row, so the tag never
///   overlaps the value. The `max_render_fps` widget is disabled while `config->vsync` is on (the
///   display then paces the frames and the cap is not used). An edit of `fov_min_deg`, `fov_deg` or
///   `fov_max_deg` pushes the other two along (pushFovOrder), so the trio stays in order.
void drawFieldRow(FieldDescriptor const& field, ConfigMenuState* menu, GameConfig* config) {
    ImGui::PushID(field.key.data(), field.key.data() + field.key.size());
    ImGui::TextUnformatted(field.key.data(), field.key.data() + field.key.size());
    ImGui::SameLine(k_label_column_px);
    float const reserved = ImGui::CalcTextSize("(restart)").x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::BeginDisabled(field.key == "max_render_fps" && config->vsync);
    std::visit(
        [&](auto const& f) {
            using Field = std::decay_t<decltype(f)>;
            if constexpr (std::is_same_v<Field, IntField>) {
                ImGui::SetNextItemWidth(-reserved);
                if (drawIntField(f, config)) pushFovOrder(field.key, config);
            } else if constexpr (std::is_same_v<Field, BoolField>) {
                drawBoolField(f, config);
            } else if constexpr (std::is_same_v<Field, DoubleField>) {
                ImGui::SetNextItemWidth(-reserved);
                drawDoubleField(f, config);
            } else if constexpr (std::is_same_v<Field, StringField>) {
                ImGui::SetNextItemWidth(-reserved);
                drawStringField(f, config);
                if (field.section == ConfigSection::k_hud) drawHudColorPickerButton(f, config);
            } else if constexpr (std::is_same_v<Field, EnumField>) {
                ImGui::SetNextItemWidth(-reserved);
                drawEnumField(f, config);
            } else if constexpr (std::is_same_v<Field, ColorField>) {
                drawColorField(f, config);
            } else {  // BindingField
                drawBindingField(field.key, f, menu, config);
            }
        },
        field.spec);
    ImGui::EndDisabled();
    if (!fieldAppliesLive(field)) {
        ImGui::SameLine();
        ImGui::TextDisabled("(restart)");
    }
    ImGui::PopID();
}

/// \brief Draws one layout's parse status: "<label>: 0 errors" in green, or "<label>: N error(s)"
///   in orange followed by one "  line <index + 1>: <message>" row per error.
void drawLayoutErrors(char const* label, std::vector<render::HudParseError> const& errors) {
    if (errors.empty()) {
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.6f, 1.0f), "%s: 0 errors", label);
        return;
    }
    ImGui::TextColored(ImVec4(0.95f, 0.6f, 0.3f, 1.0f), "%s: %zu error(s)", label, errors.size());
    for (render::HudParseError const& error : errors) {
        ImGui::TextWrapped("  line %zu: %s", error.line_index + 1, error.message.c_str());
    }
}

/// \brief Draws one section tab's content: the domain bar, the hud or loadouts extras, the
///   restart line when a shown field needs a restart, then the field rows in a scrolling child.
void drawSectionTab(ConfigMenuState* menu, GameConfig* config, ConfigSection section,
                    std::vector<render::HudParseError> const& hud_errors,
                    std::vector<render::HudParseError> const& spectator_hud_errors,
                    bool* out_open_hud_browser, bool* out_open_loadout_screen,
                    bool* input_domain_loaded) {
    drawDomainBar(menu, config, section, input_domain_loaded);
    if (section == ConfigSection::k_hud) {
        drawLayoutErrors("layout", hud_errors);
        drawLayoutErrors("spectator layout", spectator_hud_errors);
        if (hudConfigLooksStale(*config)) {
            ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.4f, 1.0f),
                               "this file looks older than the current default.hud.cfg (a missing "
                               "hud_element_14, or a default line's type/name no longer matches) "
                               "-- delete it to pick up the current defaults.");
        }
        if (ImGui::Button("Edit in browser")) *out_open_hud_browser = true;
    }
    if (section == ConfigSection::k_loadouts) {
        ImGui::TextWrapped("%s", loadoutHintText(*config).c_str());
        if (ImGui::Button("Open loadout screen")) *out_open_loadout_screen = true;
    }
    bool any_field = false;
    bool any_restart_shown = false;
    std::vector<FieldDescriptor const*> shown;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != section || field.hidden) continue;
        any_field = true;
        if (!fieldShownInMenu(field, menu->show_advanced) || !fieldMattersFor(field, *config)) {
            continue;
        }
        shown.push_back(&field);
        if (!fieldAppliesLive(field)) any_restart_shown = true;
    }
    if (any_restart_shown) ImGui::TextDisabled("(restart) fields take effect on the next start");
    ImGui::Separator();
    if (ImGui::BeginChild("##rows")) {
        for (FieldDescriptor const* field : shown) drawFieldRow(*field, menu, config);
        if (!any_field) {
            ImGui::TextDisabled("(no fields yet)");
        } else if (shown.empty()) {
            ImGui::TextDisabled("(advanced fields hidden)");
        }
    }
    ImGui::EndChild();
}

}  // namespace

bool drawConfigMenu(ConfigMenuState* menu, GameConfig* config,
                    std::vector<render::HudParseError> const& hud_errors,
                    std::vector<render::HudParseError> const& spectator_hud_errors,
                    bool* out_open_hud_browser, bool* out_open_loadout_screen,
                    TimeScale* time_scale, bool time_scale_allowed, bool* out_quit_game) {
    *out_open_hud_browser = false;
    *out_open_loadout_screen = false;
    *out_quit_game = false;
    if (!menu->open) return false;
    bool input_domain_loaded = false;

    ImGui::SetNextWindowSize(ImVec2(580.0f, 620.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Settings (Esc to close)", &menu->open);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.12f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.16f, 0.16f, 1.0f));
    if (ImGui::Button("Quit game")) menu->quit_confirm_open = true;
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    ImGui::Checkbox("advanced options", &menu->show_advanced);

    std::vector<ConfigSection> const unsaved = unsavedDomains(*config, menu->saved);
    std::optional<std::string> const select_tab = std::move(menu->select_tab);
    menu->select_tab.reset();
    if (ImGui::BeginTabBar("##config_tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
        for (ConfigSection const section : allConfigSections()) {
            std::string const name(configSectionName(section));
            std::string const label(configTabLabel(section));
            ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
            if (std::ranges::find(unsaved, section) != unsaved.end())
                flags |= ImGuiTabItemFlags_UnsavedDocument;
            if (select_tab == name) flags |= ImGuiTabItemFlags_SetSelected;
            if (!ImGui::BeginTabItem(label.c_str(), nullptr, flags)) continue;
            drawSectionTab(menu, config, section, hud_errors, spectator_hud_errors,
                           out_open_hud_browser, out_open_loadout_screen, &input_domain_loaded);
            ImGui::EndTabItem();
        }
        ImGuiTabItemFlags const dev_flags = select_tab == k_development_tab_name
                                                ? ImGuiTabItemFlags_SetSelected
                                                : ImGuiTabItemFlags_None;
        std::string const dev_label(k_development_tab_label);
        if (ImGui::BeginTabItem(dev_label.c_str(), nullptr, dev_flags)) {
            drawDevelopmentSection(time_scale, time_scale_allowed);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    drawSaveAsPrompt(menu, *config);
    drawQuitConfirm(menu, *config, out_quit_game);
    ImGui::End();
    return input_domain_loaded;
}

bool feedConfigMenuEvent(ConfigMenuState* menu, GameConfig* config, SDL_Event const& event) {
    if (!menu->capturing.has_value()) return false;
    auto const& [key, slot] = *menu->capturing;
    std::string* target = nullptr;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != key) continue;
        if (auto const* binding_field = std::get_if<BindingField>(&field.spec)) {
            GameConfig::Binding& binding = config->*binding_field->member;
            target = slot == 0 ? &binding.primary : &binding.secondary;
        }
        break;
    }
    if (target == nullptr) {
        menu->capturing.reset();
        return false;
    }

    BindingCapture const capture = captureBinding(event);
    switch (capture.kind) {
        case BindingCaptureKind::k_none:
            return false;
        case BindingCaptureKind::k_cancel:
            menu->capturing.reset();
            return false;
        case BindingCaptureKind::k_clear:
            *target = "";
            menu->capturing.reset();
            return true;
        case BindingCaptureKind::k_assign:
            *target = capture.name;
            menu->capturing.reset();
            return true;
    }
    return false;
}

}  // namespace unbound::app
