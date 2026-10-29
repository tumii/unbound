#include "src/unbound/app/shell_panels.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <variant>

#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::app {

namespace {

// The wide Auto button's width: 2 * the 120 px team/spectate column width plus ImGui's default
// item spacing (8 px), so it spans exactly both columns of the table below it.
constexpr float k_funnel_auto_button_w_px = 248.0f;

// The key currently bound to `config_key` in `config` -- primary else secondary else
// "(unbound)" -- or "(unbound)" if `config_key` names no BindingField at all.
std::string currentKeyLabel(GameConfig const& config, std::string_view config_key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != config_key) continue;
        if (auto const* binding_field = std::get_if<BindingField>(&field.spec)) {
            GameConfig::Binding const& binding = config.*(binding_field->member);
            if (!binding.primary.empty()) return binding.primary;
            if (!binding.secondary.empty()) return binding.secondary;
        }
        break;
    }
    return "(unbound)";
}

}  // namespace

void drawModalDim() {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("##modal_dim", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize,
                                              IM_COL32(0, 0, 0, 120));
    ImGui::End();
}

void drawConnectingBox(std::string const& host, std::uint16_t port, int window_width,
                       int window_height, ConnectProgress const& progress) {
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, static_cast<float>(window_height) * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("Connecting", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    std::string const title = connectBoxTitle(progress, host, port);
    ImGui::TextUnformatted(title.c_str());
    for (std::string const& line : connectHintLines(progress, port)) {
        ImGui::TextUnformatted(line.c_str());
    }
    ImGui::End();
}

void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect) {
    ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y), ImGuiCond_Always, ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(k_hud_panel_bg_alpha);
    ImGui::Begin("##voice_menu", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    float const bottom = rect.y + rect.h - ImGui::GetStyle().WindowPadding.y;
    float const row_h = ImGui::GetTextLineHeight();
    if (ImGui::GetCursorScreenPos().y + row_h <= bottom) {
        ImGui::TextUnformatted(view.title.c_str());
    }
    for (ui::VoiceMenuRow const& row : view.rows) {
        if (ImGui::GetCursorScreenPos().y + row_h > bottom) break;
        std::string const text = std::string("[") + row.letter + "] " + row.label;
        ImGui::TextUnformatted(text.c_str());
    }
    ImGui::End();
}

float drawFunnelPanel(ui::JoinFunnel const& funnel, MatchViewState const& match,
                      GameConfig const& config, std::optional<int> selected_loadout,
                      std::array<bool, 3> const& suit_open, int window_width,
                      FunnelPanelActions const& actions) {
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) - render::k_loadout_panel_margin_px,
               render::k_loadout_panel_margin_px),
        ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(render::k_funnel_dialog_width_px, 0.0f), ImGuiCond_Always);
    ImGui::Begin("Loadout", nullptr, ImGuiWindowFlags_NoResize);
    ui::JoinPrompt const panel_prompt =
        ui::joinPromptFor(ui::joinStage(funnel), funnel.team_count > 0);
    ImGui::TextUnformatted(panel_prompt.show ? panel_prompt.title : "NEXT SPAWN");
    if (actions.team_choice) {
        std::string const team_heading =
            std::string("Team (") +
            (funnel.team_count > 0 ? ui::k_team_keys_hint : ui::k_play_key_hint) + " / " +
            ui::k_spectate_key_hint + "):";
        ImGui::TextUnformatted(team_heading.c_str());

        // Auto spans both columns, above the team/spectate table -- only meaningful with real
        // teams.
        if (funnel.team_count > 0) {
            bool const auto_selected = funnel.auto_pending;
            if (auto_selected) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.90f, 1.0f));
            }
            if (ImGui::Button("Auto (F5)", ImVec2(k_funnel_auto_button_w_px, 0.0f)) &&
                actions.request_auto_team) {
                actions.request_auto_team();
            }
            if (auto_selected) ImGui::PopStyleColor();
        }

        // Column 1: one team button per row (or the single teamless `F1: MERC`). Column 2: spectate
        // in row 1, nothing below.
        int const team_rows = funnel.team_count > 0 ? funnel.team_count : 1;
        if (ImGui::BeginTable("funnel_teams", 2)) {
            for (int row = 0; row < team_rows; ++row) {
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                std::uint8_t const team =
                    funnel.team_count > 0 ? static_cast<std::uint8_t>(row + 1) : std::uint8_t{0};
                bool const team_selected = !funnel.watching && funnel.team == team;
                if (team_selected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.90f, 1.0f));
                }
                std::string const label = "F" + std::to_string(team == k_merc_team ? 1 : team) +
                                          ": " + teamDisplayName(team);
                ImGui::PushID(0x100 + team);
                if (ImGui::Button(label.c_str(), ImVec2(120.0f, 0.0f)) && actions.request_team) {
                    actions.request_team(team);
                }
                ImGui::PopID();
                if (team_selected) ImGui::PopStyleColor();

                ImGui::TableSetColumnIndex(1);
                if (row == 0) {
                    bool const spectate_selected = funnel.watching;
                    if (spectate_selected) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.90f, 1.0f));
                    }
                    std::string const spectate_label = std::string(ui::k_spectate_key_hint) + ": " +
                                                       std::string(ui::spectateActionWord(match));
                    if (ImGui::Button(spectate_label.c_str(), ImVec2(120.0f, 0.0f)) &&
                        actions.request_spectate) {
                        actions.request_spectate();
                    }
                    if (spectate_selected) ImGui::PopStyleColor();
                }
            }
            ImGui::EndTable();
        }
        ImGui::Separator();
    }
    if (!funnel.has_body && ui::teamOutOfLives(match, funnel.team.value_or(0))) {
        ImGui::TextUnformatted("No lives left: watching until the match ends");
    }
    std::string const loadout_heading = std::string("Loadout (") + ui::k_loadout_keys_hint + ", " +
                                        ui::k_loadout_screen_key_hint + " to edit):";
    ImGui::TextUnformatted(loadout_heading.c_str());
    for (int i = 1; i <= 9; ++i) {
        Loadout const loadout = loadoutFromConfig(config, i);
        bool const open = suit_open[static_cast<std::size_t>(loadout.suit)];
        bool const selected = funnel.loadout_confirmed && selected_loadout == i;
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.90f, 1.0f));
        }
        std::string const label = std::to_string(i) + ": " + loadoutName(config, i) + " (" +
                                  std::string(suit::displayName(loadout.suit)) + ")" +
                                  (open ? "" : " full");
        ImGui::PushID(i);
        ImGui::BeginDisabled(!funnel.team.has_value() || !open);
        if (ImGui::Button(label.c_str(), ImVec2(220.0f, 0.0f)) && actions.choose_loadout) {
            actions.choose_loadout(i, loadout);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
        if (selected) ImGui::PopStyleColor();
    }
    ImGui::Separator();
    if (ImGui::Button("Settings", ImVec2(-1.0f, 0.0f)) && actions.open_settings) {
        actions.open_settings();
    }
    float const height = ImGui::GetWindowHeight();
    ImGui::End();
    return height;
}

void drawKeyPickerPanel(KeyPickerState const& state, GameConfig const& config, int window_width,
                        int window_height, KeyPickerActions const& actions) {
    if (!keyPickerOpen(state)) return;
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, static_cast<float>(window_height) * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("CONTROLS", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted("CONTROLS");
    ImGui::Separator();

    if (state.stage == KeyPickerStage::k_offer) {
        ImGui::TextUnformatted("Keep the recommended keys, or choose your own?");
        if (ImGui::Button("Keep the recommended keys") && actions.answer_offer) {
            actions.answer_offer(false);
        }
        ImGui::SameLine();
        if (ImGui::Button("Choose my own keys") && actions.answer_offer) {
            actions.answer_offer(true);
        }
    } else if (state.stage == KeyPickerStage::k_offer_rest) {
        std::string const question =
            "Set the remaining " + std::to_string(keyPickerExtras().size()) + " keys too?";
        ImGui::TextUnformatted(question.c_str());
        if (ImGui::Button("Set them") && actions.answer_offer_rest) {
            actions.answer_offer_rest(true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Keep the defaults") && actions.answer_offer_rest) {
            actions.answer_offer_rest(false);
        }
    } else if (state.stage == KeyPickerStage::k_essentials ||
               state.stage == KeyPickerStage::k_rest) {
        KeyPickerStep const* step = keyPickerCurrentStep(state);
        std::size_t const count = state.stage == KeyPickerStage::k_essentials
                                      ? keyPickerEssentials().size()
                                      : keyPickerExtras().size();
        if (step != nullptr) {
            ImGui::TextUnformatted(std::string(step->title).c_str());
            ImGui::TextWrapped("%s", std::string(step->detail).c_str());
            std::string const current = "Currently: " + currentKeyLabel(config, step->config_key);
            ImGui::TextUnformatted(current.c_str());
            std::string const progress =
                std::to_string(state.index + 1) + " / " + std::to_string(count);
            ImGui::TextUnformatted(progress.c_str());
            ImGui::TextWrapped(
                "Press a key or mouse button. Escape keeps the current one, Backspace goes "
                "back.");
            if (!state.stolen_from.empty()) {
                std::string const stolen_note = "(taken from " + state.stolen_from + ")";
                ImGui::TextUnformatted(stolen_note.c_str());
            }
        }
    }

    ImGui::End();
}

namespace {

/// \brief The body wrap width of a tutorial popup, px.
constexpr float k_tutorial_popup_wrap_px = 520.0f;

/// \brief `channel` (0..1) as a 0..255 integer, rounded.
int byteChannel(float channel) {
    return static_cast<int>(std::lround(std::clamp(channel, 0.0f, 1.0f) * 255.0f));
}

/// \brief Whether Enter (either Enter key) was pressed this frame.
bool enterPressed() {
    return ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
           ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
}

/// \brief Positions the next window at the centre of the viewport, pivot at its own centre.
void centreNextWindow(int window_width, int window_height) {
    ImGui::SetNextWindowPos(
        ImVec2(static_cast<float>(window_width) * 0.5f, static_cast<float>(window_height) * 0.5f),
        ImGuiCond_Always, ImVec2(0.5f, 0.5f));
}

}  // namespace

std::optional<tutorial::NameDialogResult> drawTutorialNameDialog(NameDialogState* state,
                                                                 int window_width,
                                                                 int window_height) {
    centreNextWindow(window_width, window_height);
    ImGui::Begin("WELCOME", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted("WELCOME");
    ImGui::Separator();
    ImGui::TextUnformatted("What should we call you?");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputText("##tutorial_name", state->name.data(), state->name.size());
    ImGui::ColorEdit3("Suit colour", state->suit_rgb.data());
    ImGui::ColorEdit3("Effect colour", state->effect_rgb.data());
    bool const valid = ui::tutorialNameFromInput(state->name.data()).has_value();
    ImGui::BeginDisabled(!valid);
    bool const start_clicked = ImGui::Button("Start");
    ImGui::EndDisabled();
    bool const confirmed = valid && (start_clicked || enterPressed());
    ImGui::End();
    if (!confirmed) return std::nullopt;
    return tutorial::NameDialogResult{
        std::string(state->name.data()),
        {byteChannel(state->suit_rgb[0]), byteChannel(state->suit_rgb[1]),
         byteChannel(state->suit_rgb[2])},
        {byteChannel(state->effect_rgb[0]), byteChannel(state->effect_rgb[1]),
         byteChannel(state->effect_rgb[2])}};
}

bool drawTutorialPopup(ui::TutorialPopup const& popup, bool dismissible, int window_width,
                       int window_height) {
    centreNextWindow(window_width, window_height);
    ImGui::Begin("##tutorial_popup", nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted(popup.title.c_str());
    ImGui::Separator();
    ImGui::PushTextWrapPos(k_tutorial_popup_wrap_px);
    ImGui::TextUnformatted(popup.body.c_str());
    ImGui::PopTextWrapPos();
    ImGui::BeginDisabled(!dismissible);
    bool const clicked = ImGui::Button("Got it");
    ImGui::EndDisabled();
    bool const dismissed = dismissible && (clicked || enterPressed());
    ImGui::End();
    return dismissed;
}

}  // namespace unbound::app
