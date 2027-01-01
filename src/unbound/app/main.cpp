/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/app/app_icon.hpp"
#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/binding_resolve.hpp"
#include "src/unbound/app/build_stamp.hpp"
#include "src/unbound/app/build_stamp_text.hpp"
#include "src/unbound/app/capture_run.hpp"
#include "src/unbound/app/cli_args.hpp"
#include "src/unbound/app/config_menu.hpp"
#include "src/unbound/app/drawn_ropes.hpp"
#include "src/unbound/app/frame_pump.hpp"
#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/launch.hpp"
#include "src/unbound/app/live_capture.hpp"
#include "src/unbound/app/loadout_screen.hpp"
#include "src/unbound/app/local_knowledge.hpp"
#include "src/unbound/app/local_round_knowledge.hpp"
#include "src/unbound/app/match_hud_view.hpp"
#include "src/unbound/app/match_summary_screen.hpp"
#include "src/unbound/app/model_shot.hpp"
#include "src/unbound/app/model_viewer.hpp"
#include "src/unbound/app/overlays_worker.hpp"
#include "src/unbound/app/own_look_aim.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/app/replay_capture.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/app/staged_load.hpp"
#include "src/unbound/app/tutorial_front.hpp"
#include "src/unbound/app/ui_script.hpp"
#include "src/unbound/app/ui_script_input.hpp"
#include "src/unbound/app/voice_samples.hpp"
#include "src/unbound/app/watcher_sounds.hpp"
#include "src/unbound/app/window_mode_apply.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/audio/sound_player.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_tap.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/config/server_clamp.hpp"
#include "src/unbound/config/window_mode.hpp"
#include "src/unbound/input/input_sampler.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/process.hpp"
#include "src/unbound/platform/stop_signal.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_element_style.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/imgui_ui_scale.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_backfill.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/first_start.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/dedicated_server.hpp"
#include "src/unbound/session/host_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/local_commands.hpp"
#include "src/unbound/session/local_session.hpp"
#include "src/unbound/session/replay_thread.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/follow_camera_pose.hpp"
#include "src/unbound/shell/frame_assembly.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/frame_pacing.hpp"
#include "src/unbound/shell/funnel.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/load_progress.hpp"
#include "src/unbound/shell/map_load_notice.hpp"
#include "src/unbound/shell/replay_label.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/shell.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/shell/spot_pings.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/shell/voice_timers.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/chat_completion.hpp"
#include "src/unbound/ui/chat_history.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/live_scoreboard.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/ui/role_counts.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/chat_line_rated.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/command_grammar.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/capture_json.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

#if defined(UNBOUND_HAVE_3D)
#include "src/unbound/render/renderer3d_background.hpp"
#endif

// The app shell: SDL/ImGui window, input sampling, the event loop, and the
// per-frame FrameScene assembly it hands to the abstract render:api Renderer.
// The concrete 2D (SDL_Renderer) / 3D (SDL_GPU) backend is a build-time choice
// (see //src/unbound/render:backend); the shell never touches SDL_Renderer,
// SDL_GPU, the cameras, the trails or the pick math -- the backend owns all of
// that behind the Renderer seam. //src/unbound/session holds the per-net-role
// simulation threads; all of them feed the same snapshot buffers, so this file is
// identical for every mode.

using namespace unbound::app;
using namespace unbound::render;

namespace {

// Whether this build links BOTH backends, so the runtime X/Z hot-swap is
// possible. A single-backend build compiles the swap out (make_renderer only
// ever returns the linked backend).
#if defined(UNBOUND_HAVE_2D) && defined(UNBOUND_HAVE_3D)
constexpr bool k_can_hot_swap = true;
#else
constexpr bool k_can_hot_swap = false;
#endif

// Whether this build links the 3D backend, the only one that draws the mouselook views a
// no-slice session forces.
#if defined(UNBOUND_HAVE_3D)
constexpr bool k_has_3d_backend = true;
#else
constexpr bool k_has_3d_backend = false;
#endif

// The ui::ScopeColorFn adapter ui::chatOverlayLinesFrom is injected with: render/visuals.hpp's
// chatLineColor (SDL_FColor, with a numbered sender team's palette effect colour) converted to a
// plain SegmentColor, so ui/session_derivations.hpp stays SDL-free (the
// render:entity_effects/addWeaponBoxes precedent).
[[nodiscard]] unbound::SegmentColor chatScopeColor(unbound::ChatScope scope,
                                                   std::uint8_t sender_team, std::uint8_t own_team,
                                                   unbound::ColorPalette const& palette) {
    std::optional<SDL_FColor> const sender_effect =
        unbound::isNumberedTeam(sender_team)
            ? std::optional<SDL_FColor>(
                  unbound::opaqueSdlColor(unbound::paletteTeam(palette, sender_team).effect))
            : std::nullopt;
    SDL_FColor const c = unbound::chatLineColor(scope, sender_team, own_team, sender_effect);
    return unbound::SegmentColor{static_cast<std::uint8_t>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f),
                                 static_cast<std::uint8_t>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f),
                                 static_cast<std::uint8_t>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f)};
}

[[nodiscard]] unbound::Vec3d feetMm(unbound::PlayerState const& state) {
    return unbound::Vec3d{static_cast<double>(unbound::toMillimeters(state.live.body.position.x)),
                          static_cast<double>(unbound::toMillimeters(state.live.body.position.y)),
                          static_cast<double>(unbound::toMillimeters(state.live.body.position.z))};
}

constexpr float k_time_scale_label_top_px = 64.0f;
constexpr ImU32 k_time_scale_label_color = IM_COL32(255, 191, 64, 255);

/// \brief Draws the development time-scale label on ImGui's foreground draw
///   list, horizontally centred on the main viewport with its top edge
///   `k_time_scale_label_top_px` below the viewport top (below the default `score` element, above
///   `announce`), in amber.
/// \pre An ImGui frame is open.
void drawTimeScaleLabel(std::string const& label) {
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImVec2 const text_size = ImGui::CalcTextSize(label.c_str());
    ImVec2 const position{viewport->Pos.x + ((viewport->Size.x - text_size.x) * 0.5f),
                          viewport->Pos.y + k_time_scale_label_top_px};
    ImGui::GetForegroundDrawList()->AddText(position, k_time_scale_label_color, label.c_str());
}

/// \brief Where the spectator cameras' free fly starts: 200 m south of and 300 m
///   above the map centre, facing +y (the centre), tilted 0.6 rad down.
constexpr unbound::CameraPose k_free_camera_start_pose{unbound::Vec3d{0.0, -200'000.0, 300'000.0},
                                                       std::numbers::pi / 2, -0.6};

constexpr ImU32 k_replay_rec_label_color = IM_COL32(255, 64, 64, 255);

/// \brief The whole file at `path`.
/// \throws std::runtime_error "cannot open the file" when it cannot be opened for reading.
std::vector<std::byte> readReplayFile(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open the file");
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    std::transform(chars.begin(), chars.end(), bytes.begin(),
                   [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

/// \brief Draws the replay label (REC/SAVED, shell/replay_label.hpp) on
///   ImGui's foreground draw list, horizontally centred on the main viewport, one ImGui text line
///   (`GetTextLineHeightWithSpacing`) below the time-scale label's top edge, in `color`.
/// \pre An ImGui frame is open.
void drawReplayLabel(std::string const& label, ImU32 color) {
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImVec2 const text_size = ImGui::CalcTextSize(label.c_str());
    ImVec2 const position{
        viewport->Pos.x + ((viewport->Size.x - text_size.x) * 0.5f),
        viewport->Pos.y + k_time_scale_label_top_px + ImGui::GetTextLineHeightWithSpacing()};
    ImGui::GetForegroundDrawList()->AddText(position, color, label.c_str());
}

/// \brief The colour of a refused loadout notice: the red of the KILLCAM label.
constexpr ImU32 k_loadout_refused_color = IM_COL32(255, 80, 64, 255);

/// \brief Draws the loadout notice (shell/loadout_notice.hpp) on ImGui's foreground draw list: its
///   `text` horizontally centred on the main viewport, two ImGui text lines
///   (`GetTextLineHeightWithSpacing`) below the time-scale label's top edge (the row under the
///   replay label, so it overlaps neither). A non-empty `reason` is a second centred line one text
///   line below it. The colour is `k_loadout_refused_color` when `notice.refused`, else the
///   time-scale amber, with its alpha channel scaled by `notice.alpha`.
/// \pre An ImGui frame is open; `notice.alpha` in [0, 1].
void drawLoadoutNotice(unbound::shell::LoadoutNoticeView const& notice) {
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImU32 const base_color = notice.refused ? k_loadout_refused_color : k_time_scale_label_color;
    ImU32 const base_alpha = (base_color >> IM_COL32_A_SHIFT) & 0xFFu;
    ImU32 const scaled_alpha =
        static_cast<ImU32>(static_cast<float>(base_alpha) * notice.alpha + 0.5f);
    ImU32 const color = (base_color & ~IM_COL32_A_MASK) | (scaled_alpha << IM_COL32_A_SHIFT);
    float const line_height = ImGui::GetTextLineHeightWithSpacing();
    float y = viewport->Pos.y + k_time_scale_label_top_px + (2.0f * line_height);
    for (std::string const* line : {&notice.text, &notice.reason}) {
        if (!line->empty()) {
            ImVec2 const text_size = ImGui::CalcTextSize(line->c_str());
            ImGui::GetForegroundDrawList()->AddText(
                ImVec2{viewport->Pos.x + ((viewport->Size.x - text_size.x) * 0.5f), y}, color,
                line->c_str());
        }
        y += line_height;
    }
}

/// \brief The banner the last 2D frame before the first 2D-to-3D backend swap shows, since that
///   swap blocks the main thread until the 3D backend is up.
constexpr char const* k_loading_3d_banner_text =
    "loading 3d for the first time, please wait... (this might take a minute)";
constexpr float k_loading_3d_banner_padding_px = 16.0f;
constexpr ImU32 k_loading_3d_banner_fill_color = IM_COL32(12, 12, 16, 230);

/// \brief Draws `k_loading_3d_banner_text` in the time-scale amber at
///   `k_killcam_label_font_scale`, centred on the main viewport over a dark box
///   `k_loading_3d_banner_padding_px` wider than the text on every side, on ImGui's foreground
///   draw list.
/// \pre An ImGui frame is open.
void drawLoading3dBanner() {
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    float const size = ImGui::GetFontSize() * k_killcam_label_font_scale;
    ImVec2 const text_size = ImGui::GetFont()->CalcTextSizeA(
        size, std::numeric_limits<float>::max(), 0.0f, k_loading_3d_banner_text);
    float const centre_x = viewport->Pos.x + (viewport->Size.x * 0.5f);
    float const centre_y = viewport->Pos.y + (viewport->Size.y * 0.5f);
    float const half_w = (text_size.x * 0.5f) + k_loading_3d_banner_padding_px;
    float const half_h = (text_size.y * 0.5f) + k_loading_3d_banner_padding_px;
    ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2{centre_x - half_w, centre_y - half_h},
                                                  ImVec2{centre_x + half_w, centre_y + half_h},
                                                  k_loading_3d_banner_fill_color);
    drawCentredText(k_loading_3d_banner_text, k_killcam_label_font_scale, centre_x, centre_y,
                    k_time_scale_label_color);
}

/// \brief The SPAWN NOW label's font size as a multiple of the HUD font ("prominently").
constexpr float k_spawn_button_font_scale = 2.0f;
constexpr ImU32 k_spawn_button_fill_color = IM_COL32(12, 12, 16, 230);
constexpr ImU32 k_spawn_countdown_color = IM_COL32(220, 220, 220, 255);
constexpr float k_spawn_button_border_px = 3.0f;
constexpr float k_spawn_button_key_gap_px = 6.0f;

/// \brief Draws the SPAWN NOW button in `rect` (main-viewport pixels): when
///   `ready`, a dark fill with a `hue` border, "SPAWN NOW" in `hue` at `k_spawn_button_font_scale`
///   and `key_name` in the HUD font just below the box; otherwise the countdown `text` alone,
///   centred in the same place at `k_killcam_label_font_scale`. Nothing for an empty `text`.
/// \pre An ImGui frame is open.
void drawSpawnButton(unbound::app::ScreenRect const& rect, std::string const& text, bool ready,
                     ImU32 hue, std::string const& key_name) {
    if (text.empty()) return;
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImVec2 const min{viewport->Pos.x + rect.x, viewport->Pos.y + rect.y};
    ImVec2 const max{min.x + rect.width, min.y + rect.height};
    float const centre_x = (min.x + max.x) * 0.5f;
    float const centre_y = (min.y + max.y) * 0.5f;
    if (!ready) {
        drawCentredText(text, k_killcam_label_font_scale, centre_x, centre_y,
                        k_spawn_countdown_color);
        return;
    }
    ImDrawList* const draw_list = ImGui::GetForegroundDrawList();
    draw_list->AddRectFilled(min, max, k_spawn_button_fill_color);
    draw_list->AddRect(min, max, hue, 0.0f, 0, k_spawn_button_border_px);
    drawCentredText(text, k_spawn_button_font_scale, centre_x, centre_y, hue);
    if (!key_name.empty()) {
        drawCentredText(key_name, 1.0f, centre_x,
                        max.y + k_spawn_button_key_gap_px + (ImGui::GetFontSize() * 0.5f),
                        k_spawn_countdown_color);
    }
}

/// \brief What the chat field's input callback edits: its history, the Tab cycle and the lists
///   completion offers.
struct ChatFieldState {
    unbound::ui::ChatHistory* history = nullptr;
    std::optional<unbound::ui::CompletionCycle>* cycle = nullptr;
    unbound::ui::CompletionLists lists;
};

/// \brief The chat InputText callback: Up/Down walk the sent-line history (and end any Tab
///   cycle), Tab completes the last word; a changed line replaces the buffer with the cursor at
///   its end. Always returns 0.
/// \pre `data->UserData` points to a ChatFieldState whose pointers are non-null.
int chatFieldCallback(ImGuiInputTextCallbackData* data) {
    auto& state = *static_cast<ChatFieldState*>(data->UserData);
    std::string_view const current{data->Buf, static_cast<std::size_t>(data->BufTextLen)};
    std::string next{current};
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        state.cycle->reset();
        if (data->EventKey == ImGuiKey_UpArrow) {
            next = unbound::ui::historyOlder(*state.history, current);
        } else if (data->EventKey == ImGuiKey_DownArrow) {
            next = unbound::ui::historyNewer(*state.history, current);
        }
    } else if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        next = unbound::ui::completeChatLine(current, state.lists, *state.cycle);
    }
    if (next != current) {
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, next.data(), next.data() + next.size());
        data->CursorPos = data->BufTextLen;
        data->SelectionStart = data->BufTextLen;
        data->SelectionEnd = data->BufTextLen;
    }
    return 0;
}

/// \brief The refusal a hosted session (--host, --serve) prints and exits 1 on, or nullopt.
/// \detail slice_wars without a slice-wars layout: "slice_wars needs a slice-wars map: <err>";
///   otherwise flagModeRefusal(rules, game_mode, map.flag_modes, stemOfMapPath(map_path)).
std::optional<std::string> hostedMapRefusal(unbound::ModeRules const& rules,
                                            std::string const& game_mode,
                                            std::string const& map_path,
                                            unbound::GameMap const& map) {
    if (rules.kind == unbound::ModeKind::k_slice_wars) {
        if (auto const err = unbound::sliceWarsLayoutError(map)) {
            return "slice_wars needs a slice-wars map: " + *err;
        }
    }
    return unbound::flagModeRefusal(rules, game_mode, map.flag_modes,
                                    unbound::stemOfMapPath(map_path));
}

/// \brief The local player's `PlayerIdentity` as `config` currently holds it: name, both
///   colours, the uid parsed by `parsePlayerUid`, and the gender `genderFromName(player_gender)`
///   names (`k_male` when the token is invalid). Pure.
[[nodiscard]] unbound::PlayerIdentity localIdentityOf(unbound::GameConfig const& config) {
    return unbound::PlayerIdentity{
        .name = config.player_name,
        .color_r = config.player_color_r,
        .color_g = config.player_color_g,
        .color_b = config.player_color_b,
        .effect_r = config.effect_color_r,
        .effect_g = config.effect_color_g,
        .effect_b = config.effect_color_b,
        .uid = unbound::parsePlayerUid(config.player_uid),
        .gender = unbound::genderFromName(config.player_gender).value_or(unbound::Gender::k_male)};
}

}  // namespace

// ISSUE 26-09-02-03 App main.cpp inline comments
int main(int argc, char** argv) {
    // Fills the loadouts domain's enum choices from the game's own weapon/suit tables, before
    // anything touches the schema (config dir seeding just below, /schema, any parse).
    unbound::installLoadoutChoices();
    // A bootstrap parse just for the flags needed before the config loads
    // (config dir/set, --configure): the real net-role parse (below) needs
    // config.net_port as its default, so parseNetConfig runs again once the
    // config is loaded.
    NetConfig early_net = parseNetConfig(argc, argv, 0);
    // --ui-script is checked and loaded before any window, like --capture.
    std::optional<unbound::app::UiScript> ui_script;
    if (early_net.ui_script_path) {
        if (early_net.ui_script_path->empty()) {
            std::printf("--ui-script needs a file\n");
            return 2;
        }
        bool const interactive_mode = early_net.mode == NetMode::k_local ||
                                      early_net.mode == NetMode::k_host ||
                                      early_net.mode == NetMode::k_client;
        if (!interactive_mode || early_net.configure_first || !early_net.capture_args.empty()) {
            std::printf("--ui-script needs local play, --host or --connect\n");
            return 2;
        }
        unbound::app::UiScriptParse loaded = unbound::app::loadUiScript(*early_net.ui_script_path);
        if (!loaded.script) {
            std::printf("%s\n", loaded.error.c_str());
            return 2;
        }
        ui_script = std::move(loaded.script);
    }
    // --ui-capture records the --ui-script run; checked before any window, like --ui-script.
    if (early_net.ui_capture_dir) {
        if (early_net.ui_capture_dir->empty()) {
            std::printf("--ui-capture needs a directory\n");
            return 2;
        }
        if (!early_net.ui_script_path) {
            std::printf("--ui-capture needs --ui-script FILE\n");
            return 2;
        }
        if (std::optional<std::string> const dir_error =
                unbound::app::liveCaptureDirError(*early_net.ui_capture_dir)) {
            std::printf("%s\n", dir_error->c_str());
            return 2;
        }
    }
    // Portable folder support: "unbound.portable" beside the
    // executable marks an unzipped, no-installer run -- a launch that named no mode opens the
    // browser panel first instead of starting local play silently. Applied through one lambda
    // to both this bootstrap parse and the full parse further down (once config.net_port is
    // known), rather than repeating the marker check at each call site.
    bool const portable_launch =
        std::filesystem::exists(unbound::platform::executableDir() + "/unbound.portable");
    auto const apply_portable = [portable_launch](NetConfig config) {
        return applyPortableDefaults(std::move(config), portable_launch);
    };
    early_net = apply_portable(early_net);
    // --capture without --replay exits before the first-start guard can open any window.
    if (!early_net.capture_args.empty() && early_net.mode != NetMode::k_replay) {
        std::printf("--capture needs --replay FILE\n");
        return 2;
    }
    // --camera-track outside a plain replay exits before any window, like --capture.
    if (early_net.camera_track_path && early_net.mode != NetMode::k_replay) {
        std::printf("--camera-track needs --replay FILE\n");
        return 2;
    }
    if (early_net.camera_track_path && !early_net.capture_args.empty()) {
        std::printf("--camera-track cannot be combined with --capture (use --capture-track)\n");
        return 2;
    }
    // Config dir resolution: --config-dir > UNBOUND_CONFIG_DIR > "configs".
    std::string config_dir = early_net.config_dir;
    if (config_dir.empty()) {
        char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        config_dir = (env_dir != nullptr && env_dir[0] != '\0')
                         ? env_dir
                         : unbound::platform::resolveRuntimePath("configs");
    }
    // Config dir first: resolution, map, bindings, identity and the default
    // net port all flow from it. First run seeds the nine domain defaults so
    // every knob is discoverable; a broken
    // value never blocks the launch (warn + default, see game_config.hpp).
    std::string const config_dir_note = unbound::ensureConfigDir(config_dir);
    if (!config_dir_note.empty()) std::printf("[config] %s\n", config_dir_note.c_str());

    // --config <name>: write through to active.cfg (all nine domains) BEFORE
    // anything reads it, so the client, --serve, and the --configure launcher
    // below all resolve the same selection the in-game menu and browser panel
    // later see -- there is no separate in-memory override path anymore. A
    // typo (fails isValidConfigName) is reported and leaves any existing
    // active.cfg untouched rather than clobbering the user's selection.
    if (early_net.config_name.has_value()) {
        std::string const& name = *early_net.config_name;
        if (unbound::writeActiveSelectionForName(config_dir, name)) {
            std::printf("[config] --config %s -> active.cfg (all domains)\n", name.c_str());
            int const created = unbound::ensureNamedConfigFiles(config_dir, name);
            std::printf("[config] --config %s: created %d missing domain files\n", name.c_str(),
                        created);
        } else {
            std::printf("[config] --config '%s' is not a valid config name -- ignoring\n",
                        name.c_str());
        }
    }

    // First start: a config dir without active.cfg has no player yet, so a bare launch opens the
    // browser panel (its setup wizard) instead of playing silently as `default`. The same result
    // is applied to the full parse below.
    bool const setup_needed = unbound::firstStartNeeded(config_dir);
    bool const configure_before_guard = early_net.configure_first;
    early_net = unbound::app::applyFirstStartGuard(std::move(early_net), setup_needed);
    if (early_net.configure_first && !configure_before_guard) {
        std::printf("[config] no active.cfg in %s -- opening first-start setup\n",
                    config_dir.c_str());
    }

    // --configure: run the browser panel as a LAUNCHER and nothing else. It
    // edits the same per-domain config text a hand edit would, and each start
    // action spawns an independent game/server child (this binary with
    // flags), so one window can run a server and join it repeatedly. Returns
    // when the panel is quit. --map-editor opens the same panel on its map editor page.
    if (early_net.configure_first) {
        std::string self_path = unbound::platform::executablePath();
        if (self_path.empty()) self_path = argv[0];
        unbound::ConfigServer config_server(0);
        std::string const url = "http://127.0.0.1:" + std::to_string(config_server.port()) + "/" +
                                (early_net.map_editor ? "#editor" : "");
        std::printf("[config] launcher at %s\n", url.c_str());
        unbound::platform::openUrl(url);
        unbound::app::PanelChildren panel_children;
        config_server.servePanel(
            config_dir,
            [&self_path, &panel_children](unbound::StartAction const& action) {
                return panel_children.launch(self_path, action);
            },
            {}, {},
            [&self_path, &config_dir](unbound::ModelShotSpec const& spec) {
                return unbound::app::renderModelShot(self_path, config_dir, spec,
                                                     unbound::app::modelViewPngPath());
            },
            {}, [&panel_children] { (void)panel_children.runningCount(); });
        panel_children.stopAll(unbound::app::k_panel_child_stop_grace);
        return 0;
    }
    std::vector<std::string> config_warnings;
    // Mutable: the in-game settings menu (config_menu.hpp) edits this
    // directly via the descriptor table's member pointers. The fields
    // fieldAppliesLive names are re-read or republished from here -- bindings via
    // apply_bindings, identity and the volumes via the diff blocks in the render
    // loop, the rest straight off `config` where they are used; every other field
    // is read once at launch.
    unbound::GameConfig config = unbound::loadGameConfigFromDomains(config_dir, &config_warnings);
    for (std::string const& warning : config_warnings) {
        std::printf("[config] %s\n", warning.c_str());
    }
    if (early_net.mode == NetMode::k_model_shot) {
        return unbound::app::runModelShot(early_net.model_shot_args, std::cerr);
    }
    if (early_net.mode == NetMode::k_model_view) {
        return unbound::app::runModelViewer(early_net.model_view_args, std::cerr);
    }
    std::printf("[config] playing as '%s'\n", config.player_name.c_str());
    // The live HUD layouts and crosshair set (shell/hot_reload.hpp): parsed once here, kept up
    // to date each frame from `config` and from the hud and crosshair files on disk.
    unbound::shell::HotReloadState hot_reload =
        unbound::shell::makeHotReloadState(config, config_dir, 0);
    // The HUD and scene assembly (shell/frame_assembly.hpp): the spectator rows and the HUD
    // pointer's drags, the bot suit memory, the fps window and the sub-tick bookkeeping.
    unbound::shell::AssemblyState assembly = unbound::shell::makeAssemblyState(0);
    // The running game's own executable, for the HUD tab's "Edit in browser" button (spawns an
    // independent --configure launcher child -- see the top-level --configure branch above; a
    // second ConfigServer on its own OS-picked port, so it never contends with this process).
    std::string self_path = unbound::platform::executablePath();
    if (self_path.empty()) self_path = argv[0];
    // Mutable: window_mode (below) resizes the live window at startup and on every F11/Alt+Enter/
    // menu-edit switch, so every width/height consumer downstream must follow the current
    // drawable size, not the launch config value.
    int window_width = config.window_width;
    int window_height = config.window_height;
    // Resolve the config's scancode names into live bindings (movement is
    // sampled per frame; weapon selects/toggles are key-down edges in the
    // event loop). Re-run whenever the config menu edits a keybind (either a
    // capture-widget rebind or an `input` domain load), so a rebind takes
    // effect without a restart.
    unbound::InputBindings bindings;
    unbound::HudWeaponKeyLabels weapon_key_labels;
    unbound::HudKeyLabels key_labels;
    unbound::ui::TutorialKeyNames tutorial_key_names;
    unbound::shell::ShellBindings shell_bindings;
    unbound::KeymapSettings keymap_settings;
    auto const action_binding = [&](unbound::InputAction action) {
        return &bindings.actions[static_cast<std::size_t>(action)];
    };
    auto const apply_bindings = [&] {
        resolveAction(config.bind_move_left, action_binding(unbound::InputAction::k_move_left));
        resolveAction(config.bind_move_right, action_binding(unbound::InputAction::k_move_right));
        resolveAction(config.bind_move_forward,
                      action_binding(unbound::InputAction::k_move_forward));
        resolveAction(config.bind_move_back, action_binding(unbound::InputAction::k_move_back));
        resolveAction(config.bind_up, action_binding(unbound::InputAction::k_up));
        resolveAction(config.bind_down, action_binding(unbound::InputAction::k_down));
        resolveAction(config.bind_jump, action_binding(unbound::InputAction::k_jump));
        resolveAction(config.bind_ski, action_binding(unbound::InputAction::k_ski));
        resolveAction(config.bind_attach, action_binding(unbound::InputAction::k_attach));
        resolveAction(config.bind_jet, action_binding(unbound::InputAction::k_jet));
        resolveAction(config.bind_ski_down, action_binding(unbound::InputAction::k_ski_down));
        resolveAction(config.bind_up_jump, action_binding(unbound::InputAction::k_up_jump));
        resolveAction(config.bind_up_jet, action_binding(unbound::InputAction::k_up_jet));
        resolveAction(config.bind_up_jump_jet, action_binding(unbound::InputAction::k_up_jump_jet));
        resolveAction(config.bind_fire, action_binding(unbound::InputAction::k_fire));
        resolveAction(config.bind_throw, action_binding(unbound::InputAction::k_throw));
        resolveAction(config.bind_melee, action_binding(unbound::InputAction::k_melee_attack));
        resolveAction(config.bind_reload, action_binding(unbound::InputAction::k_reload));
        resolveAction(config.bind_weapon_slot_1,
                      action_binding(unbound::InputAction::k_weapon_slot_1));
        resolveAction(config.bind_weapon_slot_2,
                      action_binding(unbound::InputAction::k_weapon_slot_2));
        resolveAction(config.bind_weapon_slot_3,
                      action_binding(unbound::InputAction::k_weapon_slot_3));
        resolveAction(config.bind_weapon_slot_4,
                      action_binding(unbound::InputAction::k_weapon_slot_4));
        resolveAction(config.bind_weapon_slot_melee,
                      action_binding(unbound::InputAction::k_weapon_slot_melee));
        resolveAction(config.bind_weapon_slot_arm,
                      action_binding(unbound::InputAction::k_weapon_slot_arm));
        weapon_key_labels = unbound::app::hudWeaponKeyLabels(config);
        key_labels = unbound::app::hudKeyLabels(config);
        tutorial_key_names = unbound::app::tutorialKeyNames(config);
        resolveAction(config.bind_weapon_next, action_binding(unbound::InputAction::k_weapon_next));
        resolveAction(config.bind_weapon_prev, action_binding(unbound::InputAction::k_weapon_prev));
        resolveAction(config.bind_weapon_last, action_binding(unbound::InputAction::k_weapon_last));
        resolveAction(config.bind_fov_hold_in, action_binding(unbound::InputAction::k_fov_hold_in));
        resolveAction(config.bind_fov_hold_out,
                      action_binding(unbound::InputAction::k_fov_hold_out));
        resolveAction(config.bind_fov_step_in, action_binding(unbound::InputAction::k_fov_step_in));
        resolveAction(config.bind_fov_step_out,
                      action_binding(unbound::InputAction::k_fov_step_out));
        resolveAction(config.bind_fov_min, action_binding(unbound::InputAction::k_fov_set_min));
        resolveAction(config.bind_fov_max, action_binding(unbound::InputAction::k_fov_set_max));
        resolveAction(config.bind_fov_reset, action_binding(unbound::InputAction::k_fov_reset));
        resolveAction(config.bind_trajectory_preview,
                      action_binding(unbound::InputAction::k_trajectory_preview));
        resolveAction(config.bind_marker_laser,
                      action_binding(unbound::InputAction::k_marker_laser));
        // View toggle and the remaining app-level (non-gameplay) bindings stay
        // key-down-edge driven directly in the event loop, matched on their key slots
        // (resolveShellBindings also records any mouse-button names in mouse_mask).
        shell_bindings = resolveShellBindings(config);
        keymap_settings.jet_down_enabled = config.jet_down_enabled;
        keymap_settings.attach_with_ski = config.attach_with_ski;
        keymap_settings.attach_with_direction = config.attach_with_direction;
        keymap_settings.attach_mode = config.attach_mode == "toggle" ? unbound::AttachMode::k_toggle
                                                                     : unbound::AttachMode::k_hold;
        keymap_settings.dash_double_tap_window =
            static_cast<std::int64_t>(config.dash_double_tap_ms) * 1'000'000 * unbound::ns;
        keymap_settings.dash_while_carrying = config.dash_while_carrying;
        keymap_settings.melee_deploy_toggle = config.melee_deploy_toggle;
    };
    apply_bindings();
    // Runtime state, not a launch constant: the X/Z view keys hot-swap the
    // render backend (SDL_Renderer <-> SDL_GPU) on the live window. render_mode
    // in the graphics config is only the launch default; a swap never writes it back.
    bool render3d = config.render_mode == "3d";
    NetConfig const net = unbound::app::applyFirstStartGuard(
        apply_portable(parseNetConfig(argc, argv, static_cast<std::uint16_t>(config.net_port))),
        setup_needed);
    // A bad --connect value is caught here, before any window opens or a thread is spawned --
    // connectTo() would otherwise throw on the net thread, which main.cpp never catches.
    if (net.mode == NetMode::k_client && !unbound::UdpChannel::isIpv4Literal(net.host_address)) {
        std::printf("--connect '%s' is not an IPv4 address (e.g. 10.0.0.5)\n",
                    net.host_address.c_str());
        return 2;
    }
    // First launch always routes to the 2D tutorial course: local play
    // only, either because the player asked for it (--tutorial) or because
    // tutorial_completed is still false. --tutorial with any other net role is ignored (a
    // networked tutorial is out of scope).
    bool const tutorial_active = net.mode == NetMode::k_local && !net.configure_first &&
                                 (net.tutorial || !config.tutorial_completed);
    if (net.tutorial && net.mode != NetMode::k_local) {
        std::printf("[tutorial] --tutorial needs local play -- ignored\n");
    }
    if (tutorial_active) render3d = false;
    // --replay FILE: the whole file is read, its rounds back-filled and indexed before the window
    // opens, and the map comes from its header. A replay is watched with the spectator cameras,
    // which only the 3D backend has, so it launches in 3D whenever this build links it.
    bool const replay_mode = net.mode == NetMode::k_replay;
    std::optional<unbound::replay::ReplayReader> replay_reader;
    if (replay_mode) {
        try {
            unbound::replay::BackfillResult filled = unbound::replay::backfillRounds(
                unbound::replay::decodeReplay(readReplayFile(net.replay_path)));
            std::printf("[replay] back-filled %zu rounds (%zu insertions)\n",
                        filled.stats.seen_rounds + filled.stats.unseen_rounds,
                        filled.stats.insertions);
            replay_reader.emplace(std::move(filled.replay));
        } catch (std::exception const& e) {
            std::printf("replay: %s: %s\n", net.replay_path.c_str(), e.what());
            return 1;
        }
        render3d = true;
    }
    // A no_slice listen host plays in a mouselook view like its joiners, so it launches in 3D;
    // a build without the 3D backend refuses to host such a session at all, and a 3D backend that
    // fails to start ends the launch below (Renderer init failed).
    bool const no_slice_host =
        net.mode == NetMode::k_host && !unbound::sliceViewAllowedByClamp(config.server_clamp);
    if (no_slice_host) {
        if (!unbound::listenHostAllowed(config.server_clamp, k_has_3d_backend)) {
            std::printf(
                "[session] server_clamp = no_slice needs the 3D backend, which this build lacks "
                "-- not hosting\n");
            return 1;
        }
        render3d = true;
    }
    // A replay's recording times, for the start/end jumps (the replay thread takes the reader).
    std::int64_t const replay_start_ns =
        replay_reader ? replay_reader->start().numerical_value_in(unbound::ns) : 0;
    std::int64_t const replay_end_ns =
        replay_reader ? replay_reader->end().numerical_value_in(unbound::ns) : 0;
    std::string const replay_map_stem = replay_reader ? replay_reader->header().map_stem : "";
    // --replay FILE --capture DIR: an offline capture to frame PNGs and audio.wav, its flags and
    // directory checked before any window opens (--capture without --replay exited at the top).
    std::optional<unbound::app::CaptureOptions> capture_options;
    std::shared_ptr<unbound::shell::CameraTrack const> capture_track;
    if (!net.capture_args.empty()) {
        unbound::app::CaptureParse parsed =
            unbound::app::parseCaptureOptions(net.capture_args, replay_start_ns, replay_end_ns);
        if (!parsed.options.has_value()) {
            std::printf("%s\n", parsed.error.c_str());
            return 2;
        }
        if (std::optional<std::string> const dir_error =
                unbound::app::captureDirError(parsed.options->dir)) {
            std::printf("%s\n", dir_error->c_str());
            return 2;
        }
        // ISSUE 26-12-07-17 a fixed-camera capture switches HUD layout at a kill
        if (std::optional<std::string> const hud_error =
                unbound::app::applyCaptureHud(config_dir, parsed.options->hud_set, &config)) {
            std::printf("%s\n", hud_error->c_str());
            return 2;
        }
        unbound::app::applyCaptureColors(&config);
        if (!parsed.options->track_path.empty()) {
            unbound::app::CaptureTrackLoad loaded =
                unbound::app::loadCaptureTrack(parsed.options->track_path);
            if (!loaded.track) {
                std::printf("%s\n", loaded.error.c_str());
                return 2;
            }
            capture_track = std::move(loaded.track);
        }
        std::error_code dir_code;
        std::filesystem::create_directories(parsed.options->dir, dir_code);
        if (dir_code) {
            std::printf("capture: cannot create %s\n", parsed.options->dir.c_str());
            return 1;
        }
        capture_options = std::move(parsed.options);
    }
    std::shared_ptr<unbound::shell::CameraTrack const> preview_track;
    if (net.camera_track_path) {
        if (net.camera_track_path->empty()) {
            std::printf("--camera-track needs a value\n");
            return 2;
        }
        unbound::app::CaptureTrackLoad loaded =
            unbound::app::loadTrackFile(*net.camera_track_path, "--camera-track");
        if (!loaded.track) {
            std::printf("%s\n", loaded.error.c_str());
            return 2;
        }
        preview_track = std::move(loaded.track);
    }
    bool const capture_mode = capture_options.has_value();
    // A recorded run (--capture or --ui-capture) builds every suit skin before its first frame,
    // so no captured frame shows the mannequin stand-in.
    bool const blocking_suit_build = capture_mode || early_net.ui_capture_dir.has_value();
    std::string const replay_map_name =
        replay_mode ? unbound::mapPathForStem(replay_map_stem) : std::string{};
    std::string const map_path =
        tutorial_active
            ? unbound::platform::resolveRuntimePath(unbound::mapPathForStem("ubd_tutorial"))
        : replay_mode
            ? unbound::platform::resolveRuntimePath(replay_map_name)
            : unbound::platform::resolveRuntimePath(unbound::mapFilePath(config.map_path));
    std::string current_map_name = tutorial_active ? unbound::mapPathForStem("ubd_tutorial")
                                   : replay_mode   ? replay_map_name
                                                   : unbound::mapFilePath(config.map_path);
    unbound::shell::MapLoadState map_load_state;
    std::optional<unbound::shell::LoadProgress> load_progress;
    unbound::GameMap map;
    // The knowledge worker's copy of the map: a step still running on an earlier map keeps that
    // map alive, so replacing it never waits for the step.
    std::shared_ptr<unbound::GameMap const> shared_map;
    // The HUD overviews' terrain grids, one per map level -- built once per map (never per
    // frame, never per query), rebuilt below whenever the map changes.
    unbound::OverviewLevels overview_levels;
    // The same overviews' structure lists, one per level, corner bends as ring segments; rebuilt
    // alongside overview_levels whenever the map changes.
    unbound::OverviewStructureLevels overview_structures;
    // The map's own flag stands -- static map data, rebuilt below alongside
    // overview_levels whenever the map changes.
    std::vector<unbound::MapObjective> flag_stands;
    double map_max_terrain_mm = 0.0;

    // The served session's clamp: "y0" gives a shared y=0 slice,
    // anything else (default "none") runs the session unclamped so each client's
    // view drives its heading. Announced to joiners; owned by the serving side.
    unbound::MovementConstraint server_constraint =
        config.server_clamp == "y0" ? unbound::clampedTo(unbound::Slice{}) : unbound::freeHeading();
    // A listen-host rendering the 2D slice view cannot follow an unclamped
    // session (slope forces drift every agent off the visual plane, reading
    // as "falling through the map"), so 2D hosting always clamps to the
    // classic y=0 slice. 3D hosting keeps the configured value, and so does a no_slice host,
    // which always launches in 3D (above).
    if (net.mode == NetMode::k_host && config.render_mode == "2d" && !server_constraint.clamped() &&
        !no_slice_host) {
        std::printf("[session] 2D render can't host unclamped -- clamping to the y=0 slice\n");
        server_constraint = unbound::clampedTo(unbound::Slice{});
    }

    // The match rules this app hands its session, and what the local/host team
    // picker offers (it owns the GameServer, so this IS the mode's own
    // team_count). A pure CLIENT instead learns team_count from the server's
    // k_match_state broadcast -- see SessionView::team_count below.
    // Local play does not run every mode (unbound::localPlayRunsMode): a config naming one starts
    // duel on the configured map instead, a mode that needs no flags.
    // ISSUE 26-12-21-23 Local play starts a flag mode on a map without the flags it needs
    unbound::ModeRules const mode_rules = [&] {
        if (tutorial_active) return unbound::tutorial::tutorialModeRules();
        unbound::ModeRules const configured = unbound::modeRulesFromConfig(config);
        if (net.mode != NetMode::k_local || unbound::localPlayRunsMode(configured.kind)) {
            return configured;
        }
        unbound::GameConfig local_config = config;
        local_config.game_mode = unbound::modeName(unbound::ModeKind::k_duel);
        std::printf("[session] local play does not run %s -- starting %s (host a game for it)\n",
                    std::string(unbound::modeName(configured.kind)).c_str(),
                    local_config.game_mode.c_str());
        return unbound::modeRulesFromConfig(local_config);
    }();
    int const effective_bots = tutorial_active ? 0 : config.bots;
    if (tutorial_active) {
        std::printf(
            "[tutorial] first launch -- starting the tutorial (set tutorial_completed = true in "
            "your player config to skip)\n");
    }

    // Replay recording: the served session's settings (server domain, plus
    // the player's own ring on a listen host) and a joined client's own (player domain).
    std::filesystem::path const replay_directory = unbound::platform::resolveRuntimePath("replays");
    unbound::replay::Settings const server_replay_settings{
        unbound::replay::parseFidelity(config.replay_fidelity)
            .value_or(unbound::replay::Fidelity::k_low),
        config.record_replays, config.replay_ring, replay_directory};
    unbound::replay::Settings const client_replay_settings{
        unbound::replay::parseFidelity(config.client_replay_fidelity)
            .value_or(unbound::replay::Fidelity::k_low),
        config.client_record_replays, config.replay_ring, replay_directory,
        config.spectator_rewind_buffer};
    // A listen host keeps the spectator rewind buffer like a joined client (the
    // dedicated server does not).
    unbound::replay::Settings host_replay_settings = server_replay_settings;
    host_replay_settings.live_buffer = config.spectator_rewind_buffer;
    // Local play records from the player settings like a joined client, without the spectator
    // rewind buffer.
    unbound::replay::Settings local_replay_settings = client_replay_settings;
    local_replay_settings.live_buffer = false;

    // Dedicated server: headless, no SDL, no window -- the pure authoritative
    // side. Runs until Ctrl-C or SIGTERM asks it to stop.
    if (net.mode == NetMode::k_serve) {
        try {
            map = unbound::loadMap(map_path);
        } catch (std::exception const& e) {
            std::printf("Failed to load map '%s': %s\n", map_path.c_str(), e.what());
            std::printf("%s and check `map_path` in the config.\n", unbound::k_map_rebake_hint);
            return 1;
        }
        if (auto const refusal = hostedMapRefusal(mode_rules, config.game_mode,
                                                  unbound::mapFilePath(config.map_path), map)) {
            std::printf("%s\n", refusal->c_str());
            return 1;
        }
        unbound::platform::installStopHandlers();
        return unbound::runDedicatedServer(
            &map,
            unbound::ServeSettings{
                config.server_name, unbound::mapFilePath(config.map_path), config.max_players,
                unbound::sliceViewAllowedByClamp(config.server_clamp), server_replay_settings,
                config.admin_password, config.spectator_delay_s, config.max_spectators},
            net.port, server_constraint, mode_rules, config.ctf_overtime_min,
            config.respawn_delay_s, config.spawn_reservation_distance_m, config.bots,
            config.bot_team, config.upnp,
            unbound::ServeProfile{net.profile_out, net.profile_seconds,
                                  unbound::app::commandLineText("play", argc, argv)});
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // One plain window for the whole run; each backend attaches its own
    // SDL_Renderer / SDL_GPU device to it (and cycles the ImGui backend), so a
    // runtime 2D<->3D swap never re-creates the window.
    // A capture renders into a hidden window of exactly the capture size.
    if (capture_mode) {
        window_width = capture_options->width;
        window_height = capture_options->height;
    }
    SDL_Window* window =
        capture_mode
            ? SDL_CreateWindow("unbound capture", window_width, window_height, SDL_WINDOW_HIDDEN)
            : SDL_CreateWindow("unbound poc", window_width, window_height, 0);
    if (window == nullptr) {
        std::printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    unbound::app::setAppWindowIcon(window);

    // Apply the configured window_mode BEFORE the first renderer is built, so
    // create2dRenderer/create3dRenderer see the real drawable size from the first frame -- never a
    // plain window_width x window_height window later resized. An unrecognized token falls back
    // to k_borderless, the schema's own "unknown value -> default" contract; applyWindowMode's own
    // fallback (an SDL failure lands in k_windowed) is folded back into config.window_mode so the
    // active graphics config never claims a mode that isn't what's actually on screen.
    // A fallback is handed to the settings menu (ConfigMenuState::window_mode_fallback) so the
    // rewritten token does not count as an unsaved graphics edit.
    std::optional<unbound::app::WindowModeFallback> startup_window_mode_fallback;
    if (!capture_mode) {
        unbound::WindowMode const requested_mode = unbound::windowModeFromToken(config.window_mode)
                                                       .value_or(unbound::WindowMode::k_borderless);
        unbound::WindowMode applied_mode = requested_mode;
        unbound::app::WindowPixelSize const size = unbound::app::applyWindowMode(
            window, requested_mode, config.window_width, config.window_height, &applied_mode);
        if (size.width > 0 && size.height > 0) {
            window_width = size.width;
            window_height = size.height;
        }
        std::string applied_token(unbound::windowModeToken(applied_mode));
        if (applied_token != config.window_mode) {
            startup_window_mode_fallback =
                unbound::app::WindowModeFallback{config.window_mode, applied_token};
        }
        config.window_mode = std::move(applied_token);
    }
    // Mutable: tracks the window_mode token last APPLIED to the live window, so the render loop's
    // top-of-frame block (below) can detect an F11/Alt+Enter press or a config-menu edit the same
    // way it detects an identity/master-volume edit -- by diffing against the live `config` field.
    std::string local_window_mode_token = config.window_mode;
    int const ui_scale_percent = config.ui_scale_percent;
    unbound::render::MeshQuality const mesh_quality =
        unbound::render::meshQualityFromToken(config.mesh_quality)
            .value_or(unbound::render::MeshQuality::k_high);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    unbound::render::installUiFont();
    ImGui::StyleColorsDark();
    // Config menu's numeric fields (config_menu.cpp's DragInt/DragFloat):
    // click-release without dragging turns the widget into a text box, so a
    // value can be typed exactly instead of only dragged.
    ImGui::GetIO().ConfigDragClickToInputText = true;

    // Clamp the launch backend to what this build actually links. A single-
    // backend build (--//src/unbound/render:backend=2d|3d) links exactly one;
    // the default `both` keeps the configured default and the X/Z hot-swap.
#if !defined(UNBOUND_HAVE_2D)
    render3d = true;
#endif
#if !defined(UNBOUND_HAVE_3D)
    render3d = false;
#endif
    // The build-time renderer factory: the shell only ever calls the leg that
    // is actually linked (the other #if is compiled out, so its symbol is never
    // referenced in a single-backend build). Each backend owns its SDL device +
    // ImGui backend lifecycle in its ctor/dtor. Every new backend starts with applied_vsync
    // empty, so the frame top applies config.vsync to it before its first beginFrame (outside a
    // capture, which turns vsync off once).
    std::optional<bool> applied_vsync;
    auto const make_renderer = [&](bool want_3d) -> std::unique_ptr<unbound::Renderer> {
        applied_vsync.reset();
#if defined(UNBOUND_HAVE_3D)
        if (want_3d && !blocking_suit_build)
            return unbound::create3dRendererBuildingSuits(window, map, window_width, window_height,
                                                          ui_scale_percent, mesh_quality);
        if (want_3d)
            return unbound::create3dRenderer(window, map, window_width, window_height,
                                             ui_scale_percent, mesh_quality);
#endif
#if defined(UNBOUND_HAVE_2D)
        if (!want_3d)
            return unbound::create2dRenderer(window, map, window_width, window_height,
                                             ui_scale_percent);
#endif
        (void)want_3d;
        return nullptr;
    };
    auto const make_mapless_renderer = [&](bool want_3d) -> std::unique_ptr<unbound::Renderer> {
        applied_vsync.reset();
#if defined(UNBOUND_HAVE_3D)
        if (want_3d && !blocking_suit_build)
            return unbound::create3dRendererBuildingSuits(window, window_width, window_height,
                                                          ui_scale_percent, mesh_quality);
        if (want_3d)
            return unbound::create3dRenderer(window, window_width, window_height, ui_scale_percent,
                                             mesh_quality);
#endif
#if defined(UNBOUND_HAVE_2D)
        if (!want_3d)
            return unbound::create2dRenderer(window, window_width, window_height, ui_scale_percent);
#endif
        (void)want_3d;
        return nullptr;
    };
    std::unique_ptr<unbound::Renderer> renderer;
    try {
        renderer = make_mapless_renderer(render3d);
    } catch (std::exception const& e) {
        std::printf("Renderer init failed: %s\n", e.what());
        if (no_slice_host) {
            std::printf(
                "[session] server_clamp = no_slice needs a working 3D backend -- not hosting\n");
        }
        ImGui::DestroyContext();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    if (capture_mode) renderer->setVsync(false);
    // Whether a 3D backend has stood up in this run; until then the frame that asks for a
    // 2D-to-3D swap shows drawLoading3dBanner, since that first swap blocks for a while.
    bool loaded_3d_once = render3d;

    {
        auto const load_origin = std::chrono::steady_clock::now();
        auto const load_now_ns = [&]() -> std::int64_t {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(
                       std::chrono::steady_clock::now() - load_origin)
                .count();
        };
        bool map_read = false;
        std::vector<std::string> step_names;
        step_names.emplace_back(unbound::shell::k_read_map_step);
        step_names.emplace_back(unbound::shell::k_overview_step);
        for (std::string_view const stage_name : renderer->mapStageNames()) {
            step_names.emplace_back(stage_name);
        }
        unbound::shell::LoadProgress startup_progress = unbound::shell::startLoadProgress(
            current_map_name, std::move(step_names), load_now_ns());
        std::string const startup_title = unbound::shell::mapLoadText(
            current_map_name, net.mode == NetMode::k_client || replay_mode
                                  ? std::string_view{}
                                  : std::string_view{unbound::modeName(mode_rules.kind)});
        std::vector<std::function<void()>> steps;
        steps.emplace_back([&] {
            // ISSUE 26-09-30-42 The replay map-load error path is untested
            map = unbound::loadMap(map_path);
            map_read = true;
        });
        steps.emplace_back([&] {
            shared_map = std::make_shared<unbound::GameMap const>(map);
            overview_levels = unbound::buildOverviewLevels(map, unbound::k_overview_terrain_cells,
                                                           unbound::k_overview_terrain_cells);
            overview_structures =
                unbound::buildOverviewStructureLevels(map, overview_levels.layers);
            flag_stands = flagStandObjectives(map);
            map_max_terrain_mm = unbound::app::maxTerrainHeightMm(map);
        });
        std::vector<unbound::RendererMapStage> const stages = renderer->mapStages(map);
        for (unbound::RendererMapStage const& stage : stages) {
            steps.emplace_back([&stage] { stage.run(); });
        }
        unbound::render::UiViewport const startup_ui =
            unbound::render::uiViewport(window_width, window_height, ui_scale_percent);
        unbound::app::StagedLoadEnd end = unbound::app::StagedLoadEnd::k_done;
        bool failed = false;
        try {
            end = unbound::app::runStagedLoad(*renderer, startup_progress, startup_title, steps,
                                              static_cast<int>(startup_ui.width),
                                              static_cast<int>(startup_ui.height), load_now_ns);
        } catch (std::exception const& e) {
            failed = true;
            if (!map_read && replay_mode) {
                std::printf("replay: map '%s' failed to load: %s\n", replay_map_stem.c_str(),
                            e.what());
            } else if (!map_read) {
                std::printf("Failed to load map '%s': %s\n", map_path.c_str(), e.what());
                std::printf("%s and check `map_path` in the config.\n", unbound::k_map_rebake_hint);
            } else {
                std::printf("Renderer init failed: %s\n", e.what());
            }
        }
        if (failed || end == unbound::app::StagedLoadEnd::k_quit) {
            renderer.reset();
            ImGui::DestroyContext();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return failed ? 1 : 0;
        }
    }
    if (net.mode == NetMode::k_host) {
        if (auto const refusal = hostedMapRefusal(mode_rules, config.game_mode,
                                                  unbound::mapFilePath(config.map_path), map)) {
            std::printf("%s\n", refusal->c_str());
            renderer.reset();
            ImGui::DestroyContext();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 1;
        }
    }

    // The sessions start on the default slice: origin (0,0), direction +x.
    unbound::Slice const initial_slice;
    // Placeholder body: every session joins bodiless (below), so this is never actually played --
    // 0 hold is irrelevant, never used as a real spawn.
    unbound::PlayerState const initial_state = unbound::makeSpawnState(
        map, 0.0, 0.0, unbound::defaultLoadout(unbound::suit::SuitType::k_light),
        unbound::spawnHoldFromDelay(0.0));

    unbound::LatchedInputBuffer input_buffer;
    // Everything the session threads publish about the game this tick, as one atomic value
    // -- world (ego/others/projectiles/explosions/deployables/flags), roster,
    // stats, match, chat, session info, ping, session profile, hit confirmation and the tutorial
    // view.
    unbound::SnapshotBuffer<unbound::SessionView> session_view_buffer;
    unbound::SnapshotBuffer<unbound::RespawnRequest> respawn_buffer;
    // Live identity update channel: the config menu publishes here on a
    // player_name/player_color/effect_color edit so the running session picks
    // it up with no restart (see IdentityRequest in shell/session_datums.hpp).
    unbound::SnapshotBuffer<unbound::IdentityRequest> identity_buffer;
    // Movement-mode switch channel: the view toggle's sim-side half. Local play
    // and the listen-host both read it at their loop top and own their clamp; a
    // pure client has no such channel -- its clamp is fixed by the server's
    // announced session_constraint (SessionInfo).
    unbound::SnapshotBuffer<unbound::ConstraintRequest> constraint_buffer;
    // Team-pick channel: the map/spawn screen publishes here; every session
    // path routes it to the authoritative server (see TeamRequest in
    // shell/session_datums.hpp), which validates it against the mode's team count.
    unbound::SnapshotBuffer<unbound::TeamRequest> team_buffer;
    // Suicide channel (bind_respawn's "die and re-pick"): the kill is always the
    // authoritative server's, never a local body removal -- see SuicideRequest.
    unbound::SnapshotBuffer<unbound::SuicideRequest> suicide_buffer;
    // Chat request channel (shell/session_datums.hpp's ChatRequest): the overlay publishes what the
    // player typed; the session thread republishes the whole recent-lines ring (SessionView::chat)
    // the server delivered back.
    unbound::SnapshotBuffer<unbound::ChatRequest> chat_buffer;
    // Voice request channel (session_datums.hpp's VoiceRequest): the voice menu's calls; the
    // session thread routes them through the server and shows and plays what comes back.
    unbound::SnapshotBuffer<unbound::VoiceRequest> voice_buffer;
    unbound::SnapshotBuffer<unbound::PollActionRequest> poll_buffer;
    // Replay key channel (shell/session_datums.hpp's ReplayRequest): F9/F10 presses for the local,
    // host and client threads, which own the recording.
    unbound::SnapshotBuffer<unbound::ReplayRequest> replay_buffer;
    unbound::SnapshotBuffer<unbound::app::TimeScale> time_scale_buffer;
    // Playback key channel (playback_command.hpp's PlaybackCommand): the speed and jump keys while
    // a replay plays, read by the replay thread, or while a live spectator watches with a rewind
    // buffer, read by the host or client thread.
    unbound::SnapshotBuffer<unbound::PlaybackCommand> playback_command_buffer;
    // SPAWN NOW channel (shell/session_datums.hpp's SpawnReleaseRequest): releases the local
    // body's hold-until-release through whichever session thread owns it.
    unbound::SnapshotBuffer<unbound::SpawnReleaseRequest> spawn_release_buffer;
    // Kill-cam input channel (shell/session_datums.hpp's KillCamRequest): the camera/look/HUD
    // interactions and the skip the host or client thread cannot see as playback commands.
    unbound::SnapshotBuffer<unbound::KillCamRequest> killcam_request_buffer;
    // Sounds are "rendered" on their own thread (like visuals): the session
    // threads push SoundEvents, this thread plays them. Started here, stopped
    // with the physics thread below.
    unbound::SoundQueue sound_queue;
    // 3D placement inputs to the sound thread: the ego's pose (published each
    // frame below, so panning/attenuation track the listener) and the current
    // continuous-loop set (jet/attach, published by the session threads).
    unbound::SnapshotBuffer<unbound::ListenerPose> listener_buffer;
    unbound::SoundSceneQueue scene_queue;
    // Live master-volume channel: seeded from the loaded config, republished
    // below whenever a config-menu edit changes it -- no restart needed. The
    // config carries whole percent; the mixer wants a [0,1] gain.
    auto const volume_gain = [](int percent) { return static_cast<float>(percent) / 100.0F; };
    unbound::SnapshotBuffer<float> master_volume_buffer;
    master_volume_buffer.publish(volume_gain(config.master_volume_percent));
    auto const kind_volumes_of = [&volume_gain](unbound::GameConfig const& c) {
        return unbound::SoundKindVolumes{
            volume_gain(c.hit_sound_percent), volume_gain(c.hit_confirm_sound_percent),
            volume_gain(c.getting_hit_sound_percent), volume_gain(c.voice_line_sound_percent)};
    };
    unbound::SnapshotBuffer<unbound::SoundKindVolumes> kind_volumes_buffer;
    kind_volumes_buffer.publish(kind_volumes_of(config));
    unbound::VoiceBanks const voice_banks = unbound::app::loadVoiceBanks(
        unbound::platform::runtimeSearchRoots(), unbound::app::voicePacksOf(config));
    unbound::SoundTap sound_tap;
    // What a team watcher may hear, published every watcher frame below; not active otherwise.
    unbound::SnapshotBuffer<unbound::SoundKnowledge> sound_knowledge_buffer;
    // A capture mixes its own audio offline (CaptureRun), so it starts no sound thread.
    std::jthread sound_thread;
    if (!capture_mode) {
        sound_thread = std::jthread(unbound::runSoundThread, &sound_queue, &listener_buffer,
                                    &scene_queue, &master_volume_buffer, &kind_volumes_buffer,
                                    &voice_banks, &sound_tap, &sound_knowledge_buffer);
    }
    // Mutable: tracks the last volume PUBLISHED to the sound thread (see
    // master_volume_buffer above), so the render loop can detect a config-menu
    // edit the same way it detects an identity edit below.
    int local_master_volume_percent = config.master_volume_percent;
    std::array<int, 4> local_kind_percents{
        config.hit_sound_percent, config.hit_confirm_sound_percent,
        config.getting_hit_sound_percent, config.voice_line_sound_percent};
    // Mutable: tracks the last identity PUBLISHED to the session thread (see
    // identity_buffer below), so the render loop can detect a config-menu edit
    // by diffing it against the live `config` fields every frame.
    unbound::PlayerIdentity local_identity = localIdentityOf(config);
    // The tutorial run: director, app-state channel, shell latches, name dialog and the config
    // set it writes to. Built only when tutorial_active (local play only), owned here so it
    // outlives both the physics thread and the render loop below.
    std::optional<unbound::app::TutorialFrontEnd> tutorial_front;
    if (tutorial_active) {
        tutorial_front.emplace();
        std::vector<std::string> const course_problems = tutorial_front->begin(
            &map, unbound::readActiveSelection(config_dir).at(unbound::ConfigSection::k_player),
            config.player_name);
        if (!course_problems.empty()) {
            for (std::string const& problem : course_problems) {
                std::fprintf(stderr, "[tutorial] map has no complete course: %s\n",
                             problem.c_str());
            }
            return 1;
        }
    }
    // The physics thread depends on the net role: local single-player, listen-
    // server host, or a client joining a remote host. All three feed the same
    // render buffers, so the main loop below is identical for every mode.
    bool const profile_capture = !net.profile_out.empty();
    std::int64_t const profile_retain_ns = profile_capture ? unbound::profile::k_capture_retain_ns
                                                           : unbound::profile::k_live_window_ns;
    std::int64_t const profile_warmup_ns =
        profile_capture ? unbound::profile::k_capture_warmup_ns : 0;
    unbound::profile::ThreadProfile session_profile(unbound::profile::ThreadProfileSettings{
        "session", profile_retain_ns, profile_warmup_ns, unbound::k_physics_tick_ns});
    std::jthread physics_thread;
    // The offline capture that replaces the replay thread in capture mode.
    std::optional<unbound::app::CaptureRun> capture_run;
    switch (net.mode) {
        case NetMode::k_local:
            physics_thread = std::jthread(
                unbound::runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                &sound_queue, &scene_queue, &map, current_map_name, initial_state, initial_slice,
                local_identity, mode_rules, config.ctf_overtime_min, config.respawn_delay_s,
                effective_bots, config.bot_team, config.simulated_ping_ms,
                tutorial_front.has_value() ? tutorial_front->channels()
                                           : unbound::tutorial::TutorialChannels{},
                &time_scale_buffer, &spawn_release_buffer, &session_profile, &voice_buffer,
                &poll_buffer, &replay_buffer,
                tutorial_active ? std::nullopt : std::optional{local_replay_settings});
            break;
        case NetMode::k_host:
            physics_thread = std::jthread(
                unbound::runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                &sound_queue, &scene_queue, &map, initial_state, initial_slice, local_identity,
                unbound::ServeSettings{
                    config.server_name, unbound::mapFilePath(config.map_path), config.max_players,
                    unbound::sliceViewAllowedByClamp(config.server_clamp), host_replay_settings,
                    config.admin_password, config.spectator_delay_s, config.max_spectators},
                net.port, server_constraint, mode_rules, config.ctf_overtime_min,
                config.respawn_delay_s, config.spawn_reservation_distance_m, config.bots,
                config.bot_team, config.upnp, &replay_buffer, &playback_command_buffer,
                &spawn_release_buffer, &killcam_request_buffer, config.kill_cam, &session_profile,
                &voice_buffer, &poll_buffer);
            break;
        case NetMode::k_client:
            // The host confirms the client's own hits via k_hit_confirm (a client
            // has no per-hit damage events of its own), published on SessionView::hit
            // and played as the pling, or the ka-tching for a midair.
            physics_thread = std::jthread(
                unbound::runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
                &scene_queue, &map, unbound::mapFilePath(config.map_path), net.host_address,
                net.port, local_identity, &replay_buffer, client_replay_settings,
                &playback_command_buffer, &spawn_release_buffer, &killcam_request_buffer,
                config.kill_cam, &session_profile, &voice_buffer, &poll_buffer);
            break;
        case NetMode::k_serve:
        case NetMode::k_model_shot:
        case NetMode::k_model_view:
            break;  // handled above (headless path never reaches here)
        case NetMode::k_replay:
            if (capture_mode) {
                capture_run.emplace(*capture_options, std::move(*replay_reader),
                                    std::filesystem::path(net.replay_path).filename().string(),
                                    voice_banks, kind_volumes_of(config),
                                    volume_gain(config.master_volume_percent),
                                    capture_track ? capture_track->speed_keys
                                                  : std::vector<unbound::replay::SpeedKey>{});
                break;
            }
            physics_thread = std::jthread(
                unbound::runReplayThread, std::move(*replay_reader),
                std::filesystem::path(net.replay_path).filename().string(), &session_view_buffer,
                &playback_command_buffer, &sound_queue, &scene_queue, &session_profile);
            break;
    }

    // This frame's published SessionView -- read ONCE per frame (at the top of the main loop below)
    // and referenced by everything that reads the session state this frame.
    std::shared_ptr<unbound::SessionView const> view = session_view_buffer.readShared();

    auto const start_time = std::chrono::steady_clock::now();

    // The relative mouse mode last handed to SDL; nullopt forces the next frame to re-apply
    // (startup and every renderer re-creation).
    std::optional<bool> applied_relative_mouse;
    // The in-game settings menu (bind_open_menu, default Escape) and the loadout screen
    // (bind_loadout_screen, default N): modal ImGui panels the shell opens and closes through its
    // panel commands.
    unbound::app::ConfigMenuState config_menu;
    config_menu.hosting = net.mode == NetMode::k_host;
    config_menu.window_mode_fallback = startup_window_mode_fallback;
    unbound::app::LoadoutScreen loadout_screen;
    // Publishes each set request of `requests` to its session channel. The constraint goes out
    // before the respawn: the session threads read it first too, so a respawn of the same frame
    // supersedes it even when the two straddle a physics tick.
    auto const publish_requests = [&](unbound::shell::ShellRequests const& requests) {
        if (requests.constraint) constraint_buffer.publish(*requests.constraint);
        if (requests.respawn) respawn_buffer.publish(*requests.respawn);
        if (requests.team) team_buffer.publish(*requests.team);
        if (requests.suicide) suicide_buffer.publish(*requests.suicide);
        if (requests.identity) identity_buffer.publish(*requests.identity);
        if (requests.chat) chat_buffer.publish(*requests.chat);
        if (requests.voice) voice_buffer.publish(*requests.voice);
        if (requests.poll) poll_buffer.publish(*requests.poll);
        if (requests.replay) replay_buffer.publish(*requests.replay);
        if (requests.playback) playback_command_buffer.publish(*requests.playback);
        if (requests.spawn_release) spawn_release_buffer.publish(*requests.spawn_release);
        if (requests.killcam) killcam_request_buffer.publish(*requests.killcam);
        if (requests.time_scale) time_scale_buffer.publish(*requests.time_scale);
    };
    // The id counter of the requests the app issues itself (the live identity edit); no shell
    // module issues that kind.
    unbound::shell::RequestState app_request_ids;
    /// The development time scale: owned here, session-only, published to the local session thread
    /// whenever it changes (a time-scale key through the shell, or the settings menu). It never
    /// leaves its default outside local play.
    unbound::app::TimeScale time_scale;
    std::array<char, unbound::k_max_chat_text_bytes + 1> chat_draft{};
    unbound::ui::ChatHistory chat_history;
    std::optional<unbound::ui::CompletionCycle> chat_completion;
    std::vector<std::string> const completion_maps =
        unbound::discoverMapCatalog(unbound::platform::resolveRuntimePath("maps")).listed;
    std::vector<std::string> const completion_modes = unbound::commandModeNames();
    // Whether this session can show a kill-cam at all: a hosted or joined session with the rewind
    // buffer and the kill-cam setting on (the session threads read both once at start).
    bool const killcam_possible = (net.mode == NetMode::k_host || net.mode == NetMode::k_client) &&
                                  config.spectator_rewind_buffer && config.kill_cam &&
                                  !tutorial_active;
    // Screen pixel -> world spawn point, routed through the active backend, and the world ray
    // under a pixel; both resolved when a frame is pumped.
    auto const pick_world = [&](float px, float py) -> std::optional<unbound::Vec3d> {
        return renderer->pickSpawnWorld(px, py);
    };
    auto const cursor_ray = [&](float px, float py) -> std::optional<unbound::Ray3d> {
        return renderer->cursorRay(px, py);
    };
    // The frame's own previews come from app/preview_overlays.hpp's PreviewOverlayCache; the
    // world's overlays and the ballistic tilts from app/overlays_worker.hpp's OverlaysWorker on
    // its own thread, merged by app/world_overlays.hpp's assembleOverlays.
    unbound::app::PreviewOverlayCache preview_cache;
    unbound::app::MaxRangeElevationCache max_range_cache;
    unbound::app::KnowledgeWorker knowledge_worker(unbound::profile::ThreadProfileSettings{
        "knowledge", profile_retain_ns, profile_warmup_ns,
        unbound::toNanos(unbound::visibility::k_knowledge_period)});
    unbound::app::OverlaysWorker overlays(
        unbound::profile::ThreadProfileSettings{"overlays", profile_retain_ns, profile_warmup_ns,
                                                unbound::profile::k_main_frame_budget_ns});
    std::uint64_t overlays_epoch = 0;

    unbound::shell::ShellSession shell_session;
    shell_session.net_mode =
        net.mode == NetMode::k_local    ? unbound::shell::ShellNetMode::k_local
        : net.mode == NetMode::k_host   ? unbound::shell::ShellNetMode::k_listen_host
        : net.mode == NetMode::k_client ? unbound::shell::ShellNetMode::k_joined_client
                                        : unbound::shell::ShellNetMode::k_none;
    shell_session.replay_mode = replay_mode;
    shell_session.replay_follow_third = capture_mode && capture_options->third_person;
    shell_session.camera_track = capture_track ? capture_track : preview_track;
    shell_session.tutorial_active = tutorial_active;
    shell_session.killcam_possible = killcam_possible;
    shell_session.host_session_unclamped = !server_constraint.clamped();
    shell_session.replay_start_ns = replay_start_ns;
    shell_session.replay_end_ns = replay_end_ns;
    shell_session.free_camera_start_pose = k_free_camera_start_pose;
    shell_session.can_hot_swap = k_can_hot_swap;
    shell_session.config_dir = config_dir;
    shell_session.ego_start_mm = feetMm(initial_state);
    // The shell's frame logic (shell/shell.hpp): the join funnel, the death and kill-cam, every
    // camera, the controls, the hot-reloaded HUD layouts and the HUD and scene assembly.
    unbound::shell::ShellState shell = unbound::shell::makeShellState(shell_session, config);
    // The map/spawn screen always opens at its whole-map fit.
    if (shell.screen.app_mode == unbound::AppMode::k_birds_eye_select_spawn) {
        renderer->resetMapView();
    }
    // The panels' clicks of this frame's draw, performed by the shell next frame.
    unbound::shell::PanelActions next_panel_actions;

    // Opens the settings menu, seeded from disk (the shell's panel command; also the funnel
    // panel's Settings button).
    auto const open_settings_menu = [&] {
        config_menu.open = true;
        unbound::app::openConfigMenu(&config_menu, config_dir);
    };

    // Set by a window pixel-size change the shell reports (the drawable size differs from
    // window_width/window_height), consumed at the TOP of the next frame alongside the backend
    // swap. F11/Alt+Enter and a config-menu edit write straight into config.window_mode, and the
    // same top-of-frame block re-applies whenever that token no longer matches
    // local_window_mode_token.
    bool pending_window_mode_apply = false;
    unbound::profile::ThreadProfile main_profile(unbound::profile::ThreadProfileSettings{
        "main", profile_retain_ns, profile_warmup_ns, unbound::profile::k_main_frame_budget_ns});
    auto const profile_start = std::chrono::steady_clock::now();
    unbound::app::ProfileInstall const main_profile_install(&main_profile);
    unbound::app::LiveProfilePublisher main_profile_publisher;
    bool running = true;
    // The running --ui-script: replaces the real keyboard and mouse from its first frame until it
    // finishes.
    std::optional<unbound::app::UiScriptInjector> ui_script_injector;
    if (ui_script.has_value()) {
        ui_script_injector.emplace(std::move(*ui_script), [](SDL_Scancode scancode) {
            return SDL_GetKeyFromScancode(scancode, SDL_KMOD_NONE, true);
        });
    }
    std::optional<std::int64_t> ui_script_start_ns;
    // The running --ui-capture: from the script's first frame through its finishing or quitting
    // frame. Each captured frame's tag indexes its stamp (frame.epoch_now_ns).
    std::optional<unbound::app::LiveCapture> live_capture;
    std::vector<std::int64_t> live_capture_stamps;
    // Unread frames so far: each renderer's captureFramesSkipped growth while it was the one
    // drawing, so a renderer swap during the capture starts a new baseline instead of wrapping.
    std::int64_t live_capture_unread = 0;
    std::uint64_t live_capture_skipped_seen = 0;
    unbound::Renderer const* live_capture_renderer = nullptr;
    // 0 unless a replay capture failed to write a frame or its audio, or a live capture failed or
    // ended before its script finished.
    int exit_code = 0;
    unbound::shell::KnowledgeFor const knowledge_for =
        [&](std::optional<std::uint64_t> knowledge_pov) {
            return unbound::app::updateLocalKnowledge(
                knowledge_worker, *view, shared_map,
                view->local.agent_id.value_or(unbound::k_ego_agent_id), knowledge_pov);
        };
    unbound::app::LocalRoundKnowledge local_round_knowledge;
    unbound::shell::RoundKnowledgeFor const round_knowledge_for =
        [&](unbound::TeamKnowledge const* agents) {
            return unbound::app::updateLocalRoundKnowledge(
                &local_round_knowledge, *view, view->replay_playback.active ? nullptr : agents);
        };
    // Set while the last frame was a team watcher's.
    std::optional<unbound::app::WatcherSoundState> watcher_sound_state;
    unbound::ui::MatchSummaryLayoutCache match_summary_layouts;
    unbound::shell::FramePacer frame_pacer;
    while (running) {
        unbound::profile::FrameScope const main_frame;
        std::optional<unbound::profile::Scope> phase;
        phase.emplace("main.top");
        auto const frame_start = std::chrono::steady_clock::now();
        if (net.profile_seconds.has_value() &&
            frame_start - profile_start >= std::chrono::seconds(*net.profile_seconds)) {
            running = false;
            continue;
        }
        // A capture frame publishes its recording time's views and takes its virtual clock.
        std::optional<unbound::app::CaptureFrame> capture_frame;
        if (capture_run.has_value()) {
            capture_frame = capture_run->beginFrame(&session_view_buffer, &sound_queue,
                                                    &scene_queue, listener_buffer.read());
        }
        std::int64_t const now_ns =
            capture_frame.has_value()
                ? capture_frame->now_ns
                : std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start - start_time)
                      .count();

        // The one published game-state value everything below reads from -- read once, at the
        // very top, so every read this frame agrees.
        view = session_view_buffer.readShared();

        // Render-backend hot swap (asked for last frame by the cameras). Runs HERE, at the top of
        // the frame before beginFrame -- destroying the old backend cycles its ImGui
        // platform/renderer backends while the shared ImGui context survives, so it must never
        // happen mid-frame. Presentation only: the sim threads and every render buffer are
        // untouched. Compiled dead in a single-backend build (the cameras never ask then).
        std::optional<unbound::shell::BackendSwap> backend_swap;
        if (shell.cameras.pending_backend_swap) {
            bool const want_3d = !render3d;
            // Drop the old backend first: its dtor waits for GPU idle (3D) or destroys the
            // SDL_Renderer (2D) and shuts down its ImGui backend.
            renderer.reset();
            try {
                renderer = make_renderer(want_3d);
            } catch (std::exception const& e) {
                std::printf("[render] %s init failed on swap: %s -- reverting\n",
                            want_3d ? "3D" : "2D", e.what());
                renderer = nullptr;
            }
            bool const swapped = renderer != nullptr;
            if (swapped) {
                render3d = want_3d;
                if (render3d) loaded_3d_once = true;
            } else {
                // Re-stand the previous backend rather than crashing on a device-loss swap.
                renderer = make_renderer(render3d);
            }
            backend_swap = unbound::shell::BackendSwap{swapped, want_3d};
            if (swapped) std::printf("[render] swapped to %s backend\n", render3d ? "3D" : "2D");
            applied_relative_mouse.reset();
        }

        // Window-mode change: F11/Alt+Enter and a config-menu edit both write straight into
        // config.window_mode, so a diff against local_window_mode_token catches either one here,
        // alongside pending_window_mode_apply (an out-of-band drawable-size resync). Runs HERE for
        // the same reason the backend swap above does.
        if (!capture_mode &&
            (pending_window_mode_apply || config.window_mode != local_window_mode_token)) {
            pending_window_mode_apply = false;
            unbound::WindowMode const requested_mode =
                unbound::windowModeFromToken(config.window_mode)
                    .value_or(unbound::WindowMode::k_borderless);
            unbound::WindowMode applied_mode = requested_mode;
            unbound::app::WindowPixelSize const size = unbound::app::applyWindowMode(
                window, requested_mode, config.window_width, config.window_height, &applied_mode);
            if (size.width > 0 && size.height > 0) {
                window_width = size.width;
                window_height = size.height;
            }
            config.window_mode = std::string(unbound::windowModeToken(applied_mode));
            local_window_mode_token = config.window_mode;
            renderer.reset();
            try {
                renderer = make_renderer(render3d);
            } catch (std::exception const& e) {
                std::printf(
                    "[window] renderer re-init failed after a window-mode switch: %s -- falling "
                    "back to windowed\n",
                    e.what());
                unbound::WindowMode fallback_applied_mode = unbound::WindowMode::k_windowed;
                unbound::app::WindowPixelSize const fallback_size = unbound::app::applyWindowMode(
                    window, unbound::WindowMode::k_windowed, config.window_width,
                    config.window_height, &fallback_applied_mode);
                if (fallback_size.width > 0 && fallback_size.height > 0) {
                    window_width = fallback_size.width;
                    window_height = fallback_size.height;
                }
                config.window_mode = std::string(unbound::windowModeToken(fallback_applied_mode));
                local_window_mode_token = config.window_mode;
                try {
                    renderer = make_renderer(render3d);
                } catch (std::exception const& e2) {
                    std::printf(
                        "[window] windowed fallback renderer re-init also failed: %s -- closing\n",
                        e2.what());
                    running = false;
                    continue;
                }
            }
            applied_relative_mouse.reset();
            std::map<unbound::ConfigSection, std::string> const active_graphics =
                unbound::readActiveSelection(config_dir);
            auto const graphics_it = active_graphics.find(unbound::ConfigSection::k_graphics);
            std::string const graphics_name =
                graphics_it != active_graphics.end() ? graphics_it->second : "default";
            // A key-level write: only window_mode goes to the file, so other graphics edits of an
            // open settings menu stay unsaved.
            if (unbound::isProtectedConfigName(graphics_name)) {
                std::printf("[window] mode not saved: the default config is read-only\n");
            } else if (unbound::writeConfigKey(config_dir, graphics_name,
                                               unbound::ConfigSection::k_graphics, "window_mode",
                                               config.window_mode)) {
                config_menu.saved.window_mode = config.window_mode;
                config_menu.window_mode_fallback.reset();
            } else {
                std::printf("[window] mode not saved: could not write the graphics config\n");
            }
            std::printf("[window] mode = %s (%dx%d)\n", config.window_mode.c_str(), window_width,
                        window_height);
        }

        // Latest server-announced session info: a map change reloads the map (the shell then
        // treats the next spawn as a first spawn and follows the session onto the spawn screen).
        bool map_changed = false;
        unbound::shell::MapLoadFrame map_load_frame;
        std::string map_load_title;
        {
            unbound::SessionInfo const& announced = view->session;
            std::string_view const loading = replay_mode || !view->map_loading
                                                 ? std::string_view{}
                                                 : std::string_view{view->map_loading->map_name};
            // A session that left over this map owes no load: its box names the map instead.
            bool const owes_no_load =
                replay_mode || view->connect.refusal == unbound::ConnectRefusal::k_map_missing;
            map_load_frame = unbound::shell::stepSessionMapLoad(
                map_load_state, loading, owes_no_load ? std::string_view{} : announced.map_name,
                current_map_name, now_ns);
            if (!map_load_frame.draw_box) {
                load_progress.reset();
            } else if (!map_load_state.pending.empty() &&
                       (!load_progress || load_progress->map_name != map_load_state.pending)) {
                std::vector<std::string> step_names;
                if (!loading.empty()) {
                    step_names.emplace_back(unbound::shell::k_session_load_step);
                }
                step_names.emplace_back(unbound::shell::k_read_map_step);
                step_names.emplace_back(unbound::shell::k_overview_step);
                for (std::string_view const stage_name : renderer->mapStageNames()) {
                    step_names.emplace_back(stage_name);
                }
                load_progress = unbound::shell::startLoadProgress(map_load_state.pending,
                                                                  std::move(step_names), now_ns);
            }
            map_load_title = unbound::shell::mapLoadText(
                map_load_state.shown,
                view->map_loading            ? std::string_view{view->map_loading->mode_name}
                : view->match.mode_announced ? unbound::modeName(view->match.mode)
                                             : std::string_view{});
            if (map_load_frame.load_now) {
                if (load_progress->step_names.front() == unbound::shell::k_session_load_step &&
                    load_progress->durations_ns.empty()) {
                    unbound::shell::finishLoadStep(*load_progress, now_ns);
                }
                auto const steady_now = [&]() -> std::int64_t {
                    return std::chrono::duration_cast<std::chrono::nanoseconds>(
                               std::chrono::steady_clock::now() - start_time)
                        .count();
                };
                unbound::render::UiViewport const load_ui =
                    unbound::render::uiViewport(window_width, window_height, ui_scale_percent);
                std::optional<unbound::GameMap> loaded;
                bool committed = false;
                std::vector<std::function<void()>> steps;
                steps.emplace_back([&] {
                    loaded =
                        unbound::loadMap(unbound::platform::resolveRuntimePath(announced.map_name));
                });
                steps.emplace_back([&] {
                    // Everything that can throw is built before the old map is released, so a
                    // failure up to here leaves the old map and renderer intact.
                    std::shared_ptr<unbound::GameMap const> next_shared =
                        std::make_shared<unbound::GameMap const>(*loaded);
                    unbound::OverviewLevels next_levels =
                        unbound::buildOverviewLevels(*loaded, unbound::k_overview_terrain_cells,
                                                     unbound::k_overview_terrain_cells);
                    unbound::OverviewStructureLevels next_structures =
                        unbound::buildOverviewStructureLevels(*loaded, next_levels.layers);
                    std::vector<unbound::MapObjective> next_stands = flagStandObjectives(*loaded);
                    double const next_max_terrain_mm = unbound::app::maxTerrainHeightMm(*loaded);
                    renderer->releaseMap();
                    map = std::move(*loaded);
                    shared_map = std::move(next_shared);
                    overview_levels = std::move(next_levels);
                    overview_structures = std::move(next_structures);
                    flag_stands = std::move(next_stands);
                    map_max_terrain_mm = next_max_terrain_mm;
                    current_map_name = announced.map_name;
                    map_changed = true;
                    committed = true;
                });
                std::vector<unbound::RendererMapStage> const stages = renderer->mapStages(map);
                for (unbound::RendererMapStage const& stage : stages) {
                    steps.emplace_back([&stage] { stage.run(); });
                }
                unbound::app::StagedLoadEnd end = unbound::app::StagedLoadEnd::k_done;
                bool failed = false;
                try {
                    end = unbound::app::runStagedLoad(*renderer, *load_progress, map_load_title,
                                                      steps, static_cast<int>(load_ui.width),
                                                      static_cast<int>(load_ui.height), steady_now);
                } catch (std::exception const& e) {
                    if (!committed) {
                        std::printf("[session] failed to load server map '%s': %s\n",
                                    announced.map_name.c_str(), e.what());
                        unbound::shell::noteMapLoadFailed(map_load_state);
                        load_progress.reset();
                        failed = true;
                    } else {
                        std::printf("[session] renderer rebuild on '%s' failed: %s -- recreating\n",
                                    announced.map_name.c_str(), e.what());
                        renderer.reset();
                        try {
                            renderer = make_renderer(render3d);
                        } catch (std::exception const& e2) {
                            // A null renderer can't be left standing: quit cleanly instead.
                            std::printf("[session] renderer re-init also failed: %s -- closing\n",
                                        e2.what());
                            running = false;
                            continue;
                        }
                        std::int64_t const failed_at_ns = steady_now();
                        while (!unbound::shell::loadFinished(*load_progress)) {
                            unbound::shell::finishLoadStep(*load_progress, failed_at_ns);
                        }
                        std::printf("%s\n",
                                    unbound::shell::loadTotalLogLine(*load_progress).c_str());
                    }
                }
                if (end == unbound::app::StagedLoadEnd::k_quit) {
                    running = false;
                    continue;
                }
                if (!failed) {
                    unbound::shell::noteMapLoaded(map_load_state, steady_now());
                    applied_relative_mouse.reset();
                    std::printf("[session] switched to server map '%s'\n",
                                announced.map_name.c_str());
                }
            }
        }

        // This frame's tutorial checklist/prompt/gates. Default-constructed (inactive) outside a
        // tutorial session.
        unbound::ui::TutorialView const tutorial_view =
            view->tutorial.value_or(unbound::ui::TutorialView{});

        // The tutorial's shell-side one-shot latches and the config writes they trigger.
        if (tutorial_front.has_value()) {
            unbound::app::TutorialFrameFacts const facts{
                !render3d ? unbound::tutorial::TutorialViewKind::k_side_2d
                : shell.cameras.view_mode == unbound::ViewMode::k_side
                    ? unbound::tutorial::TutorialViewKind::k_side_3d
                : shell.cameras.view_mode == unbound::ViewMode::k_third
                    ? unbound::tutorial::TutorialViewKind::k_third
                    : unbound::tutorial::TutorialViewKind::k_first,
                tutorial_key_names,
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - start_time)
                    .count(),
                loadout_screen.open,
                shell.funnel.loadout_picks,
                shell.funnel.pending_loadout,
                render3d && shell.cameras.view_mode == unbound::ViewMode::k_third
                    ? static_cast<std::uint8_t>(shell.cameras.mouselook_view)
                    : std::uint8_t{0},
                unbound::shell::thirdPortsEnabled(config)};
            unbound::app::TutorialFrameResult const tutorial_frame =
                tutorial_front->update(*view, facts, config_dir, &config);
            if (tutorial_frame.rebind) apply_bindings();
            if (tutorial_frame.quit_game) running = false;
        }

        // 1. Pump: this frame's events and every pump-time value the shell reads.
        phase.emplace("main.pump");
        unbound::shell::PanelFlags pump_panels;
        pump_panels.settings_open = config_menu.open;
        pump_panels.settings_capturing = config_menu.capturing.has_value();
        pump_panels.loadout_screen_open = loadout_screen.open;
        pump_panels.tutorial_dialog_open =
            tutorial_front.has_value() && tutorial_front->dialogOpen();
        unbound::app::FramePump frame_pump =
            unbound::app::pumpFrame(now_ns, pump_panels, render3d, renderer->supportsMouselook(),
                                    ui_scale_percent, pick_world, cursor_ray, window);
        unbound::shell::FrameInputs& frame = frame_pump.inputs;
        bool const ui_script_frame =
            ui_script_injector.has_value() && ui_script_injector->running();
        bool live_capture_ending = false;
        if (ui_script_frame) {
            unbound::app::UiScriptWindow script_window{SDL_GetWindowID(window), 0, 0};
            SDL_GetWindowSize(window, &script_window.width, &script_window.height);
            if (!ui_script_start_ns) {
                ui_script_start_ns = now_ns;
                auto const [script_w, script_h] = ui_script_injector->scriptSize();
                std::printf("[ui-script] start %s script %dx%d window %dx%d\n",
                            net.ui_script_path->c_str(), script_w, script_h, script_window.width,
                            script_window.height);
                // The backend re-shows the OS cursor every frame unless ImGui may not change it.
                ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
                SDL_HideCursor();
                if (net.ui_capture_dir) {
                    live_capture.emplace(*net.ui_capture_dir);
                    live_capture_renderer = renderer.get();
                    live_capture_skipped_seen = renderer->captureFramesSkipped();
                    sound_tap.setEnabled(true);
                }
            }
            unbound::app::UiScriptFrame const script_frame = ui_script_injector->inject(
                now_ns, script_window, &frame_pump, pick_world, cursor_ray);
            auto const elapsed_ms =
                static_cast<long long>((now_ns - *ui_script_start_ns) / 1'000'000);
            for (unbound::app::UiScriptFrame::Timed const& timed : script_frame.edges) {
                if (timed.edge.kind == unbound::app::UiScriptEdge::Kind::k_mark) {
                    std::printf("[ui-script] mark %lld %s\n",
                                static_cast<long long>(timed.edge.at_ms), timed.edge.text.c_str());
                    if (live_capture.has_value()) {
                        live_capture->addMark({timed.edge.text, timed.edge.at_ms});
                    }
                }
            }
            // Marks log script time; finished and quit log real time since the script's start.
            if (script_frame.finished) {
                std::printf("[ui-script] finished %lld\n", elapsed_ms);
                ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
                SDL_ShowCursor();
            }
            if (script_frame.quit) {
                std::printf("[ui-script] quit %lld\n", elapsed_ms);
                running = false;
            }
            live_capture_ending =
                live_capture.has_value() && (script_frame.finished || script_frame.quit);
        }
        frame.epoch_now_ns = capture_frame.has_value()
                                 ? capture_frame->epoch_now_ns
                                 : std::chrono::duration_cast<std::chrono::nanoseconds>(
                                       frame_start.time_since_epoch())
                                       .count();
        if (capture_frame.has_value()) frame.sub_tick_override = capture_frame->sub_tick;
        SDL_DisplayMode const* display_mode =
            SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        frame.display_refresh_hz =
            display_mode != nullptr ? static_cast<double>(display_mode->refresh_rate) : 0.0;
        frame.levels = unbound::actionLevelsFrom(bindings, frame.held_keys, frame.mouse_buttons,
                                                 unbound::WheelNotches{});
        bool const debug_spectate_flying =
            shell.cameras.debug_spectate &&
            shell.cameras.spectator_camera.mode() != unbound::ui::SpectatorMode::k_follow;
        frame.aim_world =
            renderer->aimWorldPosition(shell.cameras.view_mode, debug_spectate_flying,
                                       shell.active_slice, frame.mouse_x, frame.mouse_y);
        if (shell.cameras.debug_spectate && view->local.has_body &&
            shell.cameras.view_mode != unbound::ViewMode::k_side &&
            unbound::shell::debugSpectateRoute(shell.cameras) ==
                unbound::app::BodyInputRoute::k_full) {
            frame.aim_world =
                unbound::app::ownLookAim(view->local.state, shell.cameras.look_heading_yaw,
                                         shell.cameras.look_view_pitch, map);
        }
        phase.reset();
        frame.applied_relative_mouse = applied_relative_mouse;
        frame.window_width = window_width;
        frame.window_height = window_height;
        frame.third_person_distance_scale = renderer->thirdPersonDistanceScale();
        frame.backend_swap = backend_swap;
        frame.map_changed = map_changed;
        frame.map = unbound::shell::ShellMap{&map, &overview_levels, &overview_structures,
                                             &flag_stands, map_max_terrain_mm};
        if (view->local.has_body) {
            unbound::profile::Scope const ski_lock_face_scope("main.ski_lock_face");
            std::vector<unbound::StructurePrimitive> const deployable_solids =
                unbound::deployableSolids(*view->deployables);
            unbound::SolidSet const solids{map, deployable_solids};
            frame.ego_lock_face = unbound::skiLockFaceNear(view->local.state, map, solids);
        }
        frame.ego_velocity = unbound::toSoundVelocity(view->local.state.live.body.velocity);
        frame.keymap_settings = keymap_settings;
        frame.weapon_key_labels = weapon_key_labels;
        frame.key_labels = key_labels;
        frame.time_scale = time_scale;
        for (std::size_t i = 0; i < loadout_screen.rows.size(); ++i) {
            frame.loadout_screen_rows[i] = loadout_screen.rows[i].loadout;
        }
        frame.view = view;
        frame.config = &config;
        frame.bindings = &shell_bindings;
        frame.input_bindings = &bindings;
        frame.session = &shell_session;
        frame.panel_actions = std::exchange(next_panel_actions, unbound::shell::PanelActions{});
        if (map_changed) knowledge_worker.reset();
        phase.emplace("main.knowledge");
        frame.knowledge_for = &knowledge_for;
        frame.round_knowledge_for = &round_knowledge_for;

        // 2. The shell's frame (shell/shell.hpp).
        phase.emplace("main.shell");
        unbound::shell::ShellOutputs out = unbound::shell::stepShell(shell, frame);
        if (out.frame.watcher) {
            if (!watcher_sound_state.has_value()) watcher_sound_state.emplace();
            sound_knowledge_buffer.publish(unbound::app::watcherSounds(
                &*watcher_sound_state, *view, *out.frame.scene.knowledge,
                local_round_knowledge.knowledge));
        } else if (watcher_sound_state.has_value()) {
            sound_knowledge_buffer.publish(unbound::SoundKnowledge{});
            watcher_sound_state.reset();
        }

        // 3. Routes: ImGui and the binding capture see the raw events in
        // order; the hot-reloaded hud domain lands in the config.
        unbound::render::UiViewport const ui =
            unbound::render::uiViewport(window_width, window_height, ui_scale_percent);
        int const ui_w = static_cast<int>(ui.width);
        int const ui_h = static_cast<int>(ui.height);
        for (std::size_t event_index = 0; event_index < out.routes.size(); ++event_index) {
            unbound::shell::EventRoute const& route = out.routes[event_index];
            SDL_Event& raw_event = frame_pump.raw[event_index];
            if (route.forward_to_imgui) {
                SDL_Event const ui_event = unbound::app::uiScaledMouseEvent(raw_event, ui.scale);
                ImGui_ImplSDL3_ProcessEvent(&ui_event);
            }
            if (route.consumer == unbound::shell::RouteConsumer::k_binding_capture &&
                unbound::app::feedConfigMenuEvent(&config_menu, &config, raw_event)) {
                apply_bindings();
            }
        }
        if (out.reload.hud_domain.has_value()) {
            unbound::shell::copyHudDomainFields(*out.reload.hud_domain, &config);
            unbound::app::recordDomainSaved(&config_menu, unbound::ConfigSection::k_hud,
                                            *out.reload.hud_domain);
        }
        for (unbound::shell::PanelCommand const& command : out.panels) {
            std::visit(
                [&](auto const& c) {
                    namespace sh = unbound::shell;
                    using T = std::decay_t<decltype(c)>;
                    if constexpr (std::is_same_v<T, sh::OpenSettingsPanel>) {
                        open_settings_menu();
                    } else if constexpr (std::is_same_v<T, sh::CloseSettingsPanel>) {
                        config_menu.open = false;
                    } else if constexpr (std::is_same_v<T, sh::OpenLoadoutPanel>) {
                        unbound::app::openLoadoutScreen(&loadout_screen, config);
                    } else if constexpr (std::is_same_v<T, sh::CloseLoadoutPanel>) {
                        loadout_screen.open = false;
                    } else if constexpr (std::is_same_v<T, sh::SelectLoadoutPanelRow>) {
                        loadout_screen.selected_row = c.row;
                    } else if constexpr (std::is_same_v<T, sh::ClearChatDraft>) {
                        chat_draft.fill('\0');
                        unbound::ui::endBrowsing(chat_history);
                        chat_completion.reset();
                    }
                },
                command);
        }

        // 4. Window commands (the window mode and the backend swap apply at the next frame top).
        if (out.window.quit) running = false;
        for (int i = 0; i < out.window.window_mode_cycles; ++i) {
            unbound::WindowMode const current_mode =
                unbound::windowModeFromToken(config.window_mode)
                    .value_or(unbound::WindowMode::k_borderless);
            config.window_mode =
                std::string(unbound::windowModeToken(unbound::nextWindowMode(current_mode)));
        }
        if (out.window.reapply_window_mode) pending_window_mode_apply = true;
        if (!capture_mode && applied_relative_mouse != out.window.relative_mouse) {
            SDL_SetWindowRelativeMouseMode(window, out.window.relative_mouse);
            SDL_GetRelativeMouseState(nullptr, nullptr);
            applied_relative_mouse = out.window.relative_mouse;
        }
        for (unbound::shell::RendererOp const& op : out.renderer) {
            std::visit(
                [&](auto const& o) {
                    namespace sh = unbound::shell;
                    using T = std::decay_t<decltype(o)>;
                    if constexpr (std::is_same_v<T, sh::SliceChanged>) {
                        renderer->onSliceChanged(o.slice);
                    } else if constexpr (std::is_same_v<T, sh::ClearTrails>) {
                        renderer->clearTrails();
                    } else if constexpr (std::is_same_v<T, sh::ResetMapView>) {
                        renderer->resetMapView();
                    } else if constexpr (std::is_same_v<T, sh::GameplayWheel>) {
                        renderer->onMouseWheel(o.notches, o.view_mode);
                    } else if constexpr (std::is_same_v<T, sh::MapViewWheel>) {
                        renderer->onMapWheel(o.notches);
                    } else if constexpr (std::is_same_v<T, sh::MapViewDrag>) {
                        renderer->onMapDrag(o.dx, o.dy);
                    } else if constexpr (std::is_same_v<T, sh::TakeScreenshot>) {
                        renderer->requestScreenshot();
                    }
                },
                op);
        }

        // 5. Publish: the controls, the requests, the listener and the tutorial's app state.
        input_buffer.publish(out.controls.input);
        if (out.requests.time_scale.has_value()) time_scale = *out.requests.time_scale;
        publish_requests(out.requests);
        listener_buffer.publish(out.listener);
        if (tutorial_front.has_value()) tutorial_front->publishAppState();

        unbound::LocalPlayerView const& local_view = view->local;
        unbound::PlayerState const& snapshot = local_view.state;
        std::vector<unbound::PlayerState> const& bots = *view->others;
        std::vector<unbound::DeployableState> const& deployables = *view->deployables;
        std::vector<unbound::FlagState> const& flags = *view->flags;
        std::vector<unbound::AgentIdentity> const& roster = *view->roster;
        bool const playing = shell.screen.app_mode == unbound::AppMode::k_playing;
        bool const connecting = shell.screen.app_mode == unbound::AppMode::k_connecting;
        unbound::shell::FrameLabels const& labels = out.labels;

        // 6. Panels: the backend starts the ImGui frame, the app submits its own windows
        // (settings menu / loadout / chat / funnel / tutorial), then drawFrame draws the HUD +
        // world and runs ImGui::Render internally.
        phase.emplace("main.panels");
        if (!capture_mode && applied_vsync != config.vsync) {
            renderer->setVsync(config.vsync);
            applied_vsync = config.vsync;
        }
        // The script's cursor is the last mouse position ImGui applies this frame, over the
        // backend's global-mouse fallback and mouse-leave event.
        std::optional<std::pair<float, float>> ui_mouse_override;
        if (ui_script_frame && !SDL_GetWindowRelativeMouseMode(window)) {
            auto const [cursor_x, cursor_y] = ui_script_injector->cursorWindow();
            ui_mouse_override = std::pair{cursor_x / ui.scale, cursor_y / ui.scale};
        }
        renderer->setUiMouseOverride(ui_mouse_override);
        renderer->beginFrame();

        if (map_load_frame.draw_box) {
            unbound::app::drawMapLoadBox(
                map_load_title,
                load_progress ? unbound::shell::loadProgressLines(*load_progress, now_ns)
                              : std::vector<std::string>{},
                load_progress ? unbound::shell::loadFraction(*load_progress) : 0.0f, ui_w, ui_h);
            unbound::shell::markMapLoadBoxPresented(map_load_state);
        }
        if ((connecting && !map_load_frame.draw_box) ||
            view->connect.refusal != unbound::ConnectRefusal::k_none) {
            unbound::app::drawConnectingBox(net.host_address, net.port, ui_w, ui_h, view->connect);
        }

        // The end-of-match summary screen: passive (input-transparent) or focused (modal).
        if (labels.match_summary == nullptr) {
            match_summary_layouts.clear();
        } else {
            unbound::ui::MatchSummaryLayout const& summary_layout = match_summary_layouts.layoutFor(
                std::shared_ptr<unbound::MatchSummary const>(labels.match_summary,
                                                             &labels.match_summary->summary),
                unbound::render::speedUnitFromToken(config.speed_unit)
                    .value_or(unbound::render::SpeedUnit::k_kmh));
            if (std::optional<unbound::app::HighlightPick> const pick =
                    unbound::app::drawMatchSummaryScreen(
                        summary_layout, labels.match_summary_focused, labels.rewind_first_tick,
                        labels.highlights_allowed,
                        unbound::app::bindingKeyLabel(config.bind_match_summary), shell.palette,
                        ui_w, ui_h)) {
                next_panel_actions.highlight_pick = *pick;
            }
        }
        if (labels.large_scoreboard) {
            unbound::app::drawLiveScoreboard(
                unbound::ui::layoutLiveScoreboard(out.frame.overlays.scoreboard, view->match.mode,
                                                  view->match.team_scores),
                out.frame.overlays.spectators, false, shell.palette, ui_w, ui_h);
        }

        // The modal settings menu, drawn before the HUD so it always sits on top. A domain LOAD
        // that touches `input` re-applies bindings immediately, same as a capture-widget rebind.
        if (config_menu.open) unbound::app::drawModalDim();
        bool open_hud_browser = false;
        bool open_loadout_screen_from_menu = false;
        unbound::app::TimeScale menu_time_scale = time_scale;
        bool quit_game = false;
        if (unbound::app::drawConfigMenu(&config_menu, &config, shell.reload.hud_layout.errors,
                                         shell.reload.spectator_hud_layout.errors,
                                         &open_hud_browser, &open_loadout_screen_from_menu,
                                         &menu_time_scale, net.mode == NetMode::k_local,
                                         &quit_game)) {
            apply_bindings();
        }
        if (quit_game) running = false;
        if (menu_time_scale != time_scale) {
            time_scale = menu_time_scale;
            time_scale_buffer.publish(time_scale);
        }
        // The loadouts section's "Open loadout screen" button: close this menu and open the
        // loadout screen the same way bind_loadout_screen (N) does. Inert while a replay plays, and
        // in a tutorial until its loadout gate is open or it is completed (the same rule as N).
        if (replay_mode) open_loadout_screen_from_menu = false;
        if (tutorial_front.has_value() &&
            !(tutorial_view.gates.loadout_screen || tutorial_view.completed)) {
            open_loadout_screen_from_menu = false;
        }
        if (open_loadout_screen_from_menu) config_menu.open = false;
        if (open_loadout_screen_from_menu) {
            unbound::app::openLoadoutScreen(&loadout_screen, config);
        }
        if (open_hud_browser) {
            std::optional<std::uint64_t> const pid = unbound::platform::spawnSelf(
                self_path, {"--configure", "--config-dir", config_dir});
            if (pid.has_value()) {
                std::printf("[hud] opened the browser editor (pid %llu)\n",
                            static_cast<unsigned long long>(*pid));
            } else {
                std::printf("[hud] failed to launch the browser editor\n");
            }
        }

        // The modal loadout screen. Select hands the row's own (possibly unsaved) Loadout to the
        // funnel next frame (as the loadout keys).
        if (loadout_screen.open) unbound::app::drawModalDim();
        unbound::app::drawLoadoutScreen(
            &loadout_screen, &config, config_dir, [&](int index, unbound::Loadout const& loadout) {
                next_panel_actions.loadout_screen_select =
                    unbound::shell::PanelLoadoutPick{index, loadout, {}};
            });

        // Chat overlay (top-left, stacked under the fps/ping readout): the recent lines the
        // server delivered, fading out with age, plus the input field while it is open. Every
        // string here is player-authored, so it only ever reaches ImGui as TEXT.
        {
            // Ages on the session's own steady_clock epoch (session/session_feed.hpp's nowNs(), the
            // convention `received_at_ns` is stamped in), never `now_ns`.
            std::vector<unbound::ui::ChatOverlayLine> const chat_lines =
                unbound::ui::chatOverlayLinesFrom(
                    *view->chat, roster, *view->stats, labels.chat_own_team, frame.epoch_now_ns,
                    &chatScopeColor, shell.palette, shell.routing.chat_input_open);
            // The chat window's rect comes from the layout's first ENABLED `chat` element.
            unbound::render::HudLayout const& active_hud_layout =
                unbound::shell::drawnHudLayout(shell.assembly);
            // ISSUE 26-12-19-03 Typed chat is lost when the HUD set has no chat element
            unbound::render::HudElement const* chat_element = nullptr;
            for (unbound::render::HudElement const& element : active_hud_layout.elements) {
                if (element.enabled && element.type == unbound::render::HudElementType::k_chat) {
                    chat_element = &element;
                    break;
                }
            }
            bool const chat_open = shell.routing.chat_input_open;
            bool const any_visible = chat_element != nullptr && (chat_open || !chat_lines.empty());
            if (any_visible) {
                ImVec2 const display_size = ImGui::GetIO().DisplaySize;
                unbound::render::HudRect const chat_rect = unbound::render::resolveHudRect(
                    *chat_element, display_size.x, display_size.y, 0.0f, 0.0f);
                ImGui::SetNextWindowPos(ImVec2(chat_rect.x, chat_rect.y), ImGuiCond_Always,
                                        ImVec2(0.0f, 0.0f));
                ImGui::SetNextWindowSize(ImVec2(chat_rect.w, 0.0f), ImGuiCond_Always);
                ImGui::SetNextWindowBgAlpha(unbound::k_hud_panel_bg_alpha);
                ImGui::Begin("Chat", nullptr,
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize |
                                 (chat_open ? 0 : ImGuiWindowFlags_NoInputs));
                for (unbound::ui::ChatOverlayLine const& line : chat_lines) {
                    float const alpha = line.alpha;
                    ImVec4 const name_color{static_cast<float>(line.name_color.r) / 255.0f,
                                            static_cast<float>(line.name_color.g) / 255.0f,
                                            static_cast<float>(line.name_color.b) / 255.0f, alpha};
                    ImVec4 const line_color{static_cast<float>(line.line_color.r) / 255.0f,
                                            static_cast<float>(line.line_color.g) / 255.0f,
                                            static_cast<float>(line.line_color.b) / 255.0f, alpha};
                    if (line.scope == unbound::ChatScope::k_team) {
                        ImGui::PushStyleColor(ImGuiCol_Text, line_color);
                        ImGui::TextUnformatted("(team)");
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                    } else if (line.spectator_tag) {
                        // A spectator's all-chat line is called out the same way a team line
                        // is -- "(spec)" in the same yellow.
                        ImGui::PushStyleColor(ImGuiCol_Text, line_color);
                        ImGui::TextUnformatted("(spec)");
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                    }
                    ImGui::PushStyleColor(ImGuiCol_Text, name_color);
                    ImGui::TextUnformatted(line.speaker.c_str());
                    ImGui::PopStyleColor();
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Text, line_color);
                    ImGui::TextWrapped("%s", line.text.c_str());
                    ImGui::PopStyleColor();
                }
                if (chat_open) {
                    // While the local cooldown runs and the draft is a rated line, the field greys
                    // and shows the wait; it stays typeable, and Enter keeps a rated draft instead
                    // of sending. A command line is never held.
                    bool const draft_rated = unbound::chatLineRated(
                        std::string_view(chat_draft.data(), std::strlen(chat_draft.data())));
                    std::int64_t const chat_wait_ns =
                        draft_rated
                            ? unbound::chatCooldownRemainingNs(shell.routing.chat_cooldown, now_ns)
                            : 0;
                    std::string chat_prefix =
                        shell.routing.chat_scope == unbound::ChatScope::k_team ? "team" : "all";
                    if (chat_wait_ns > 0) {
                        constexpr std::int64_t k_ns_per_s = 1'000'000'000;
                        chat_prefix +=
                            " (wait " +
                            std::to_string((chat_wait_ns + k_ns_per_s - 1) / k_ns_per_s) + " s)";
                        ImGui::PushStyleColor(ImGuiCol_Text,
                                              ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    }
                    chat_prefix += ":";
                    ImGui::TextUnformatted(chat_prefix.c_str());
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(-1.0f);
                    if (!ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
                    // ISSUE 26-09-20-06 Fix Alt+Enter chat, Escape repeat and mouse capture timing
                    std::vector<std::string> completion_players;
                    for (unbound::AgentIdentity const& identity : roster) {
                        if (!identity.name.empty() &&
                            std::ranges::find(completion_players, identity.name) ==
                                completion_players.end()) {
                            completion_players.push_back(identity.name);
                        }
                    }
                    ChatFieldState chat_field_state{
                        &chat_history, &chat_completion,
                        unbound::ui::CompletionLists{completion_maps, completion_modes,
                                                     completion_players}};
                    if (ImGui::InputText("##chat_input", chat_draft.data(), chat_draft.size(),
                                         ImGuiInputTextFlags_EnterReturnsTrue |
                                             ImGuiInputTextFlags_CallbackHistory |
                                             ImGuiInputTextFlags_CallbackCompletion,
                                         chatFieldCallback, &chat_field_state) &&
                        (!unbound::chatLineRated(
                             std::string_view(chat_draft.data(), std::strlen(chat_draft.data()))) ||
                         unbound::chatCooldownRemainingNs(shell.routing.chat_cooldown, now_ns) ==
                             0)) {
                        next_panel_actions.chat_send =
                            std::string(chat_draft.data(), std::strlen(chat_draft.data()));
                        unbound::ui::recordSentLine(chat_history, *next_panel_actions.chat_send);
                        chat_draft.fill('\0');
                    }
                    if (chat_wait_ns > 0) ImGui::PopStyleColor();
                }
                ImGui::End();
            }
        }

        // The open voice menu, or while it is closed the poll panel, in the layout's voice_menu
        // element (or the shipped default one).
        if (labels.voice_menu.has_value() || labels.poll_panel.has_value()) {
            unbound::render::HudElement const voice_element =
                unbound::render::voiceMenuElement(unbound::shell::drawnHudLayout(shell.assembly));
            if (voice_element.enabled) {
                ImVec2 const display_size = ImGui::GetIO().DisplaySize;
                unbound::render::HudRect const voice_rect = unbound::render::resolveHudRect(
                    voice_element, display_size.x, display_size.y, 0.0f, 0.0f);
                unbound::render::VoiceBoxStyle const voice_style = unbound::render::voiceBoxStyle(
                    voice_element, shell.palette, view->local.server_team);
                if (labels.voice_menu.has_value()) {
                    unbound::app::drawVoiceMenu(*labels.voice_menu, voice_rect, voice_style);
                } else {
                    unbound::app::drawPollPanel(*labels.poll_panel, voice_rect, voice_style);
                }
            }
        }

        // The spawn screen's column: team, loadout and spawn panels and Settings. Every control
        // reaches the shell next frame through next_panel_actions; hidden under the settings menu
        // and the loadout editor.
        if (!config_menu.open && !loadout_screen.open && !playing && !connecting) {
            unbound::shell::FunnelState const& funnel = shell.funnel;
            std::uint8_t const funnel_team = funnel.join_funnel.team.value_or(0);
            std::optional<std::uint8_t> const local_body_team =
                unbound::ui::localBodyTeam(view->local.has_body, view->local.state);
            std::optional<unbound::suit::SuitType> const local_body_suit =
                view->local.has_body
                    ? std::optional<unbound::suit::SuitType>(view->local.state.spawn.suit_type)
                    : std::nullopt;

            unbound::app::FunnelColumnView column;
            column.panels = unbound::shell::funnelPanelsOf(funnel, shell_session);
            column.layout = unbound::shell::funnelColumnLayoutFor(
                static_cast<float>(ui_w), view->team_count, funnel.join_funnel.roles);
            column.funnel = funnel.join_funnel;
            column.match = &view->match;
            column.config = &config;
            column.palette = &shell.palette;
            column.selected_loadout = funnel.pending_loadout_index;
            for (std::size_t s = 0; s < column.suit_open.size(); ++s) {
                auto const suit = static_cast<unbound::suit::SuitType>(s);
                std::size_t const others_in_suit =
                    unbound::ui::bodiesInSuit(*view->others, funnel_team, suit);
                column.suit_open[s] = unbound::ui::suitAllowedForTeam(
                    view->match, local_body_team, funnel_team, suit, others_in_suit);
                column.suit_counts[s] =
                    unbound::ui::suitCountFor(view->match, local_body_team, local_body_suit,
                                              funnel_team, suit, others_in_suit);
            }
            if (column.panels.role_step) {
                std::size_t const role_team_size =
                    unbound::ui::suitCapTeamSize(view->match, local_body_team, funnel_team);
                for (auto const role :
                     {unbound::PlayerRole::k_capper, unbound::PlayerRole::k_offense,
                      unbound::PlayerRole::k_defense, unbound::PlayerRole::k_on_flag}) {
                    column.role_counts[static_cast<std::size_t>(role)] = unbound::ui::roleCountFor(
                        *view->stats, funnel_team, role, view->local.agent_id, role_team_size);
                }
            }
            column.spawn_text = unbound::ui::spawnPanelText(
                !view->local.has_body && unbound::ui::teamOutOfLives(view->match, funnel_team),
                funnel.spawn_pick_refused);
            if (labels.spawn_exit_nagging) {
                column.nag_panel = unbound::ui::owedPanel(column.panels, funnel.join_funnel);
                column.nag_blink_on =
                    unbound::ui::spawnZoneBlinkOn(now_ns - *funnel.spawn_exit_refused_at_ns);
            }
            column.edit_key = unbound::app::bindingKeyLabel(config.bind_loadout_screen);
            column.edit_loadouts_enabled =
                !replay_mode && (!tutorial_front.has_value() ||
                                 tutorial_view.gates.loadout_screen || tutorial_view.completed);

            unbound::app::FunnelColumnActions const column_actions{
                .request_team = [&](std::uint8_t team) { next_panel_actions.pick_team = team; },
                .request_auto_team = [&] { next_panel_actions.auto_team = true; },
                .request_spectate = [&] { next_panel_actions.spectate = true; },
                .request_role =
                    [&](unbound::PlayerRole role) { next_panel_actions.pick_role = role; },
                .choose_loadout =
                    [&](int index, unbound::Loadout const&) {
                        next_panel_actions.funnel_loadout = unbound::shell::PanelLoadoutPick{
                            index, unbound::loadoutFromConfig(config, index),
                            unbound::loadoutName(config, index)};
                    },
                .open_team_panel = [&] { next_panel_actions.open_team_panel = true; },
                .open_loadout_editor =
                    [&] { unbound::app::openLoadoutScreen(&loadout_screen, config); },
                .open_settings = open_settings_menu,
                .hovered_team =
                    [&](std::optional<std::uint8_t> team) {
                        next_panel_actions.hovered_team = team;
                    }};
            unbound::app::drawFunnelColumn(column, column_actions);
            if (column.panels.scoreboard_over_lower) {
                std::vector<unbound::ui::ScoreboardColumn> const board_columns =
                    unbound::ui::compactScoreboardColumns(view->match.mode);
                unbound::render::drawScoreboardIn(
                    out.frame.overlays.scoreboard, board_columns, shell.palette,
                    column.layout.scoreboard.x, column.layout.scoreboard.y,
                    column.layout.scoreboard.w, column.layout.scoreboard.h);
            }
        }

        // The tutorial checklist panel; the pressed-keys overlay is the `keymap` HUD element.
        if (tutorial_active) {
            unbound::render::drawTutorialPanel(tutorial_view, tutorial_key_names, ui_w, ui_h);
        }

        // The tutorial's WELCOME dialog and teaching popups, over the modal dim; their results
        // reach TutorialShell::update on the next frame.
        if (tutorial_front.has_value()) {
            tutorial_front->drawDialogs(config, !config_menu.open && !loadout_screen.open, ui_w,
                                        ui_h);
        }

        // Spawn-hold countdown: the authoritative hold while the (possibly held) body exists, or
        // "Spawning..." between a confirmed RespawnRequest and its first body. Centered near the
        // bottom.
        if (!config_menu.open &&
            (labels.spawn_countdown_s.has_value() || labels.spawning_in_flight)) {
            ImGui::SetNextWindowPos(ImVec2(ui.width * 0.5f, ui.height - k_loadout_panel_margin_px),
                                    ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("SpawnCountdown", nullptr,
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoInputs);
            if (labels.spawn_countdown_s.has_value()) {
                ImGui::Text("Spawning in %.1f s", *labels.spawn_countdown_s);
            } else {
                ImGui::TextUnformatted("Spawning...");
            }
            ImGui::End();
        }

        // Live identity: a menu edit to name/color/effect_color/gender (or a `player` domain
        // load) diffs against the last-published local_identity, so it takes effect immediately
        // -- the ego's own tint, and (via identity_buffer) the running session's roster.
        if (unbound::PlayerIdentity const wanted = localIdentityOf(config);
            wanted != local_identity) {
            local_identity = wanted;
            unbound::shell::ShellRequests identity_request;
            unbound::shell::issue(app_request_ids, identity_request,
                                  unbound::IdentityRequest{0, local_identity});
            publish_requests(identity_request);
        }

        // Live master volume and the per-cue volumes: republished to the sound thread the moment
        // they differ from what was last published.
        if (config.master_volume_percent != local_master_volume_percent) {
            local_master_volume_percent = config.master_volume_percent;
            master_volume_buffer.publish(volume_gain(local_master_volume_percent));
        }
        if (config.hit_sound_percent != local_kind_percents[0] ||
            config.hit_confirm_sound_percent != local_kind_percents[1] ||
            config.getting_hit_sound_percent != local_kind_percents[2] ||
            config.voice_line_sound_percent != local_kind_percents[3]) {
            local_kind_percents = {config.hit_sound_percent, config.hit_confirm_sound_percent,
                                   config.getting_hit_sound_percent,
                                   config.voice_line_sound_percent};
            kind_volumes_buffer.publish(kind_volumes_of(config));
        }

        // The match HUD view: every number is the server's own (render/session_types.hpp's
        // MatchViewState, from session/session_feed.hpp's makeMatchView); app/match_hud_view.hpp
        // resolves the team names, the shootout strip and the banners, so the app fills this part
        // of the shell's frame in itself.
        auto const name_for = [&](std::uint64_t id) -> std::string {
            return unbound::shell::displayName(shell.assembly, roster, bots, id);
        };
        unbound::MatchHudView const match_view = unbound::app::matchHudViewFrom(
            view->match,
            {.allowed = !tutorial_active || tutorial_view.show_teams,
             .spectating = shell.cameras.spectating && !shell.death.killcam_on &&
                           !shell.death.death_cam_posed,
             .now_ns = frame.epoch_now_ns,
             .flags = flags,
             .ego = local_view.has_body ? &snapshot : nullptr,
             .others = bots,
             .scores = *view->stats},
            name_for);
        out.frame.hud.match = &match_view;
        out.frame.overlays.match = match_view;

        // 7. The HUD state and the scene from the shell's frame, then the draw.
        phase.emplace("main.profile");
        std::shared_ptr<unbound::profile::LiveProfile const> main_live_profile =
            main_profile_publisher.refresh(&main_profile, unbound::profile::nowNs());
        phase.emplace("main.scene");
        unbound::HudState hud_state =
            unbound::app::buildHudState(unbound::app::hudStateInputFrom(*view, out.frame.hud));
        hud_state.main_profile = std::move(main_live_profile);
        // A capture or a hidden spectator HUD draws no build stamp and no follow announcement.
        if (capture_mode || out.frame.hud_hidden) {
            hud_state.follow_announcement.reset();
        } else {
            hud_state.build_stamp = unbound::app::buildStampLine(
                unbound::formatGameVersion(unbound::k_game_version), unbound::app::buildCommit(),
                unbound::app::buildOsTag());
            hud_state.build_map = unbound::app::buildStampMapLine(
                current_map_name, view->match.mode_announced ? unbound::modeName(view->match.mode)
                                                             : std::string_view{});
            hud_state.build_note = std::string(unbound::app::buildNote());
        }
        if (std::shared_ptr<unbound::profile::LiveProfile const> knowledge_profile =
                knowledge_worker.liveProfile()) {
            hud_state.worker_profiles.push_back(std::move(knowledge_profile));
        }
        if (std::shared_ptr<unbound::profile::LiveProfile const> overlays_profile =
                overlays.liveProfile()) {
            hud_state.worker_profiles.push_back(std::move(overlays_profile));
        }
        for (std::shared_ptr<unbound::profile::LiveProfile const>& renderer_profile :
             renderer->workerProfiles()) {
            hud_state.worker_profiles.push_back(std::move(renderer_profile));
        }
        hud_state.death_prompt = out.frame.death_prompt;
        unbound::FrameScene scene = unbound::shell::buildAssembledScene(out.frame, shell.palette);
        hud_state.spot_pings =
            unbound::shell::spotPingsFrom(*view->chat, *view->stats, hud_state.local_team, scene,
                                          shell.palette, frame.epoch_now_ns);
        auto const timer_mark_for = [&](std::uint64_t id) {
            bool const has_body = (local_view.has_body && snapshot.spawn.agent_id == id) ||
                                  std::ranges::any_of(bots, [id](unbound::PlayerState const& bot) {
                                      return bot.spawn.agent_id == id;
                                  });
            return unbound::shell::voiceTimerMark(has_body, flags, id);
        };
        // The player layout's boxes: the followed player's team's timers while one is followed,
        // every team's otherwise and in a first- or third-person kill-cam or highlight.
        hud_state.offense_timers = unbound::shell::voiceTimerRows(
            shell.voice_timers, unbound::shell::VoiceTimerSide::k_offense, frame.epoch_now_ns,
            name_for, timer_mark_for, shell.assembly.followed_team);
        hud_state.defense_timers = unbound::shell::voiceTimerRows(
            shell.voice_timers, unbound::shell::VoiceTimerSide::k_defense, frame.epoch_now_ns,
            name_for, timer_mark_for, shell.assembly.followed_team);
        for (std::uint8_t team = 1; team <= unbound::render::k_hud_max_team; ++team) {
            hud_state.team_offense_timers[team - 1U] = unbound::shell::voiceTimerRows(
                shell.voice_timers, unbound::shell::VoiceTimerSide::k_offense, frame.epoch_now_ns,
                name_for, timer_mark_for, team);
            hud_state.team_defense_timers[team - 1U] = unbound::shell::voiceTimerRows(
                shell.voice_timers, unbound::shell::VoiceTimerSide::k_defense, frame.epoch_now_ns,
                name_for, timer_mark_for, team);
        }
        bool const ego_in_world = out.frame.ego_in_world;
        phase.reset();

        // The own path tube (C), the own laser beam (V) on the live look and the grapple aim help
        // every frame; the other agents' and turrets' beams, the tracked tubes, the lasered
        // agent's path and the tilts from the overlays worker, which may trail a few ticks.
        if (playing) {
            unbound::app::PreviewFrame preview_frame;
            preview_frame.tick = view->world_tick;
            preview_frame.map = &map;
            preview_frame.constraint = view->constraint;
            preview_frame.ego_has_body = ego_in_world;
            preview_frame.ego = snapshot;
            preview_frame.others = &bots;
            preview_frame.deployables = &deployables;
            preview_frame.flags = &flags;
            preview_frame.presentation = view->presentation.get();
            preview_frame.knowledge = out.frame.scene.knowledge;
            preview_frame.held = out.controls.input.controls;
            preview_frame.show_path = out.controls.trajectory_preview_on;
            if (scene.follow_active) {
                preview_frame.first_person_follow = unbound::app::crosshairOwner(scene);
            }
            phase.emplace("main.previews");
            if (view->round_epoch != overlays_epoch || map_changed) {
                overlays.reset();
                overlays_epoch = view->round_epoch;
            }
            unbound::app::PreviewOverlays const& frame_part =
                preview_cache.update(preview_frame, scene, shell.palette);
            overlays.collect();
            if (overlays.wants(view->world_tick)) {
                std::optional<unbound::TeamKnowledge> knowledge;
                if (out.frame.scene.knowledge != nullptr) {
                    knowledge = *out.frame.scene.knowledge;
                }
                overlays.submit(unbound::app::previewWorld(preview_frame), shared_map,
                                view->constraint, ego_in_world, snapshot.spawn.agent_id,
                                view->presentation, std::move(knowledge), frame_part.lasered_agent);
            }
            unbound::app::PreviewOverlays const previews = unbound::app::assembleOverlays(
                frame_part, overlays.held(), scene, shell.palette, out.frame.watcher);
            scene.trajectory_tubes = previews.tubes;
            if (previews.beam.has_value()) scene.marker_beams.push_back(*previews.beam);
            scene.marker_beams.insert(scene.marker_beams.end(), previews.turret_beams.begin(),
                                      previews.turret_beams.end());
            scene.marker_beams.insert(scene.marker_beams.end(), previews.agent_beams.begin(),
                                      previews.agent_beams.end());
            scene.grapple_aim = previews.grapple_aim;
            phase.emplace("main.ballistic_tilt");
            unbound::app::WorldOverlayParts const* const held_parts = overlays.held();
            scene.ballistic_tilts =
                held_parts != nullptr ? held_parts->tilts : std::vector<unbound::BallisticTilt>{};
            scene.crosshair_launch_elevation_rad = unbound::app::crosshairLaunchElevation(
                scene.ballistic_tilts, unbound::app::crosshairOwner(scene));
            scene.crosshair_out_of_reach = unbound::app::crosshairOutOfReach(
                scene.ballistic_tilts, unbound::app::crosshairOwner(scene));
            scene.crosshair_max_range_elevation_rad =
                unbound::app::crosshairMaxRangeElevation(scene, max_range_cache);
            phase.reset();
        } else {
            preview_cache.reset();
            overlays.reset();
        }

        // Hit markers: drawn (by the backend, at the aim point) per stage for
        // k_hitmarker_duration_ns after its own time: the predicted stage (a joined client's
        // prediction saw a hit) and the confirmed stage (the server's word), on the session's
        // steady_clock epoch.
        auto const hit_markers_shown = hitMarkersShown(view->hit, frame.epoch_now_ns);
        scene.show_hit_marker = playing && hit_markers_shown.confirmed;
        scene.show_predicted_hit_marker = playing && hit_markers_shown.predicted;
        scene.hit_marker_blocked = view->hit.blocked;

        // The app's own labels; a capture draws none of them.
        if (!capture_mode) {
            if (view->delay.delayed && !view->local.has_body &&
                view->local.bodiless_kind == unbound::ui::BodilessKind::k_watching) {
                drawTimeScaleLabel(unbound::app::delayLabel(view->delay, view->replay_playback,
                                                            frame.epoch_now_ns));
            } else if (replay_mode ||
                       (view->replay_playback.active && view->replay_playback.live)) {
                // ISSUE 26-09-29-05 Fix time-scale label z-order and numpad notice position
                drawTimeScaleLabel(unbound::app::playbackLabel(view->replay_playback));
            } else if (std::string const time_label = unbound::app::timeScaleLabel(time_scale);
                       !time_label.empty()) {
                drawTimeScaleLabel(time_label);
            }
            if (labels.replay_label.has_value()) {
                drawReplayLabel(*labels.replay_label, labels.replay_label_saved
                                                          ? k_time_scale_label_color
                                                          : k_replay_rec_label_color);
            }
            if (labels.loadout_notice.has_value()) {
                drawLoadoutNotice(*labels.loadout_notice);
            }
            // The 2D-to-3D swap runs at the next frame top and blocks until the backend is up, so
            // this is the last frame on screen before it.
            if (shell.cameras.pending_backend_swap && !render3d && !loaded_3d_once) {
                drawLoading3dBanner();
            }
            // The way back to the summary while a highlight replays.
            if (labels.highlight_hint) {
                unbound::app::drawHighlightHint(
                    unbound::app::bindingKeyLabel(config.bind_match_summary), ui_w, ui_h);
            }
            // The KILLCAM label while one runs, and the SPAWN NOW button (or its countdown) on the
            // spawn screen while the body waits for it, in the local team's hue.
            if (!config_menu.open && !loadout_screen.open) {
                if (labels.killcam_label.has_value()) drawKillCamLabel(*labels.killcam_label);
                if (labels.spawn_button.has_value()) {
                    unbound::shell::SpawnButtonView const& button = *labels.spawn_button;
                    ImU32 const hue = IM_COL32(button.hue.r, button.hue.g, button.hue.b, 255);
                    drawSpawnButton(button.rect, button.text, button.ready, hue, button.key_hint);
                }
            }
        }
        if (ui_script_frame && !SDL_GetWindowRelativeMouseMode(window)) {
            auto const [cursor_x, cursor_y] = ui_script_injector->cursorWindow();
            unbound::app::drawUiScriptCursor(ImGui::GetForegroundDrawList(),
                                             ImVec2(cursor_x / ui.scale, cursor_y / ui.scale));
        }
        if (capture_mode) renderer->requestScreenshot();
        // The tap stops before the capture's last draw, which waits for every frame in flight; a
        // chunk the sound thread was still pushing almost always lands during that wait, before
        // the queue is drained below. A chunk that misses it is lost and the tail is padded
        // with silence.
        if (live_capture.has_value()) {
            renderer->requestCaptureFrame(live_capture_stamps.size());
            live_capture_stamps.push_back(frame.epoch_now_ns);
            if (live_capture_ending) {
                renderer->finishCaptureFrames();
                sound_tap.setEnabled(false);
            }
        }
        phase.emplace("main.draw");
        unbound::app::drawRopesFromLaunchers(&scene, map);
        renderer->drawFrame(scene, hud_state, shell.palette);
        if (live_capture.has_value()) {
            std::vector<unbound::CaptureFramePtr> captured = renderer->takeCaptureFrames();
            std::vector<std::int64_t> stamps;
            stamps.reserve(captured.size());
            for (unbound::CaptureFramePtr const& shot : captured) {
                stamps.push_back(live_capture_stamps[shot->tag]);
            }
            live_capture->addFrames(std::move(captured), std::move(stamps));
            std::uint64_t const skipped_now = renderer->captureFramesSkipped();
            if (renderer.get() != live_capture_renderer ||
                skipped_now < live_capture_skipped_seen) {
                live_capture_renderer = renderer.get();
                live_capture_unread += static_cast<std::int64_t>(skipped_now);
            } else {
                live_capture_unread +=
                    static_cast<std::int64_t>(skipped_now - live_capture_skipped_seen);
            }
            live_capture_skipped_seen = skipped_now;
            if (live_capture_ending) {
                if (!live_capture->finish(live_capture_unread, sound_tap.drain(),
                                          live_capture_stamps.front())) {
                    exit_code = 1;
                }
                live_capture.reset();
            }
        }

        phase.emplace("main.screenshot");
        if (capture_run.has_value()) {
            unbound::ScreenshotPtr const shot = renderer->takeScreenshot();
            if (!capture_run->endFrame(shot.get(), &session_view_buffer, &sound_queue, &scene_queue,
                                       listener_buffer.read())) {
                std::printf("%s\n", capture_run->error().c_str());
                exit_code = 1;
                running = false;
            } else if (capture_run->done()) {
                std::printf("%s\n", capture_run->summary().c_str());
                running = false;
            }
            continue;
        }
        if (auto shot = renderer->takeScreenshot()) {
            unbound::app::saveScreenshot(*shot, config.screenshot_dir);
        }

        phase.emplace("main.sleep");
        bool const window_shows_nothing =
            !capture_mode &&
            (SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) != 0;
        // ISSUE 26-12-16-01 Capture mode runs uncapped when the config has vsync on
        std::optional<double> const frame_cap =
            unbound::shell::frameRateCap(config.max_render_fps, config.vsync, window_shows_nothing);
        if (frame_cap.has_value()) {
            std::int64_t const deadline_ns = unbound::shell::frameDeadlineNs(
                &frame_pacer, *frame_cap,
                std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start.time_since_epoch())
                    .count());
            std::int64_t const wait_ns =
                deadline_ns - std::chrono::duration_cast<std::chrono::nanoseconds>(
                                  std::chrono::steady_clock::now().time_since_epoch())
                                  .count();
            if (wait_ns > 0) SDL_DelayPrecise(static_cast<Uint64>(wait_ns));
        } else {
            frame_pacer = unbound::shell::FramePacer{};
        }
    }

    if (physics_thread.joinable()) {
        physics_thread.request_stop();
        physics_thread.join();
    }
    if (profile_capture) {
        std::string const profile_source = unbound::app::commandLineText("play", argc, argv);
        std::vector<unbound::profile::ThreadCapture> captures = {
            main_profile.capture(), session_profile.capture(), knowledge_worker.capture(),
            overlays.capture()};
        for (unbound::profile::ThreadCapture& capture : renderer->captureWorkers()) {
            captures.push_back(std::move(capture));
        }
        if (unbound::profile::writeCapture(net.profile_out, profile_source, captures)) {
            std::printf("[profile] wrote %s/trace.json and %s/summary.json\n",
                        net.profile_out.c_str(), net.profile_out.c_str());
        }
    }
    // A run that ends before its script finished (window closed, a quit from the game, a failed
    // renderer) leaves its live capture unfinished: no capture.mp4, a failure line and exit 1.
    if (live_capture.has_value()) {
        sound_tap.setEnabled(false);
        std::printf("[ui-capture] failed: run ended before the script finished\n");
        live_capture.reset();
        exit_code = 1;
    }
    if (sound_thread.joinable()) {
        sound_thread.request_stop();
        sound_thread.join();
    }

    // The backend releases its SDL device + ImGui backend in its destructor;
    // the shared ImGui context is destroyed last, after it is gone.
    renderer.reset();
    ImGui::DestroyContext();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exit_code;
}
