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
#include <variant>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/binding_resolve.hpp"
#include "src/unbound/app/cli_args.hpp"
#include "src/unbound/app/config_menu.hpp"
#include "src/unbound/app/ego_context.hpp"
#include "src/unbound/app/follow_camera_pose.hpp"
#include "src/unbound/app/fov_input.hpp"
#include "src/unbound/app/frame_pump.hpp"
#include "src/unbound/app/frame_scene.hpp"
#include "src/unbound/app/hold_or_toggle.hpp"
#include "src/unbound/app/hud_state.hpp"
#include "src/unbound/app/hud_weapon_keys.hpp"
#include "src/unbound/app/key_picker.hpp"
#include "src/unbound/app/killcam.hpp"
#include "src/unbound/app/launch.hpp"
#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/app/loadout_notice.hpp"
#include "src/unbound/app/loadout_screen.hpp"
#include "src/unbound/app/mouse_mode.hpp"
#include "src/unbound/app/mouse_sensitivity.hpp"
#include "src/unbound/app/mouselook_pitch.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/app/replay_label.hpp"
#include "src/unbound/app/replay_thread.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/app/session.hpp"
#include "src/unbound/app/session_feed.hpp"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/app/sim_input_gate.hpp"
#include "src/unbound/app/sound_feed.hpp"
#include "src/unbound/app/tutorial_director.hpp"
#include "src/unbound/app/tutorial_input.hpp"
#include "src/unbound/app/tutorial_shell.hpp"
#include "src/unbound/app/view_cycle.hpp"
#include "src/unbound/app/view_policy.hpp"
#include "src/unbound/app/window_mode_apply.hpp"
#include "src/unbound/audio/sound_player.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/config/window_mode.hpp"
#include "src/unbound/input/input_sampler.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/process.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/first_start.hpp"
#include "src/unbound/server/slice_wars.hpp"
#include "src/unbound/server/spawn_select.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/event_log.hpp"
#include "src/unbound/ui/flag_announcement.hpp"
#include "src/unbound/ui/follow_announcement.hpp"
#include "src/unbound/ui/funnel_dialog_layout.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/ui/spawn_marker.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/ui/spectate.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/spectator_rows.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// The app shell: SDL/ImGui window, input sampling, the event loop, and the
// per-frame FrameScene assembly it hands to the abstract render:api Renderer.
// The concrete 2D (SDL_Renderer) / 3D (SDL_GPU) backend is a build-time choice
// (see //src/unbound/render:backend); the shell never touches SDL_Renderer,
// SDL_GPU, the cameras, the trails or the pick math -- the backend owns all of
// that behind the Renderer seam. app/session.{hpp,cpp} holds the per-net-role
// simulation threads; all three feed the same snapshot buffers, so this file is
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

[[nodiscard]] unbound::RenderColor rgbColor(int r, int g, int b) {
    return unbound::RenderColor{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                                static_cast<float>(b) / 255.0f, 1.0f};
}

// The ui::ScopeColorFn adapter ui::chatOverlayLinesFrom is injected with: render/visuals.hpp's
// chatLineColor (SDL_FColor) converted to a plain SegmentColor, so ui/session_derivations.hpp
// stays SDL-free (the render:entity_effects/addWeaponBoxes precedent).
[[nodiscard]] unbound::SegmentColor chatScopeColor(unbound::ChatScope scope,
                                                   std::uint8_t sender_team,
                                                   std::uint8_t own_team) {
    SDL_FColor const c = unbound::chatLineColor(scope, sender_team, own_team);
    return unbound::SegmentColor{static_cast<std::uint8_t>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f),
                                 static_cast<std::uint8_t>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f),
                                 static_cast<std::uint8_t>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f)};
}

[[nodiscard]] unbound::Vec3d feetMm(unbound::PlayerState const& state) {
    return unbound::Vec3d{static_cast<double>(unbound::toMillimeters(state.live.body.position.x)),
                          static_cast<double>(unbound::toMillimeters(state.live.body.position.y)),
                          static_cast<double>(unbound::toMillimeters(state.live.body.position.z))};
}

// Roster lookup by agent id (names/colors for real players; nullptr => a bot).
[[nodiscard]] unbound::AgentIdentity const* findTag(
    std::vector<unbound::AgentIdentity> const& roster, std::uint64_t agent_id) {
    for (unbound::AgentIdentity const& tag : roster) {
        if (tag.agent_id == agent_id) return &tag;
    }
    return nullptr;
}

// Prints one line per HudParseError to the log (main.cpp's usual [config]-style note) -- a broken
// hud_element_N line never blanks the HUD (the caller keeps the last good HudLayout), it just
// stays reported here.
void logHudLayoutErrors(std::vector<unbound::render::HudParseError> const& errors) {
    for (unbound::render::HudParseError const& error : errors) {
        std::printf("[hud] line %zu: %s\n", error.line_index + 1, error.message.c_str());
    }
}

// Prints one line per crosshair HudParseError to the log, same shape as logHudLayoutErrors.
void logCrosshairErrors(std::vector<unbound::render::HudParseError> const& errors) {
    for (unbound::render::HudParseError const& error : errors) {
        std::printf("[crosshair] line %zu: %s\n", error.line_index + 1, error.message.c_str());
    }
}

// Reads and parses a crosshair file, logging every rejected line; an unreadable file logs once and
// returns an empty set (drawCrosshairElement then draws nothing for it).
unbound::render::CrosshairSet loadCrosshairSet(std::string const& path) {
    std::ifstream file(path);
    if (!file) {
        std::printf("[crosshair] cannot read %s\n", path.c_str());
        return {};
    }
    std::ostringstream text;
    text << file.rdbuf();
    unbound::render::CrosshairSet set = unbound::render::parseCrosshairFile(text.str());
    logCrosshairErrors(set.errors);
    return set;
}

// Copies just the hud domain's fields (hud_element_1..64) from `src` onto `dst`, same spirit as
// config_menu.cpp's own copyDomainFields -- used by the live re-read below to fold an externally
// (browser-panel-)edited hud file back into the running `config` without touching any other
// domain's fields.
void copyHudDomainFields(unbound::GameConfig const& src, unbound::GameConfig* dst) {
    for (unbound::FieldDescriptor const& field : unbound::fieldDescriptors()) {
        if (field.section != unbound::ConfigSection::k_hud) continue;
        if (auto const* string_field = std::get_if<unbound::StringField>(&field.spec)) {
            dst->*string_field->member = src.*string_field->member;
        }
    }
}

/// \brief The tutorial's spawn hold in seconds: fixed, independent of
///   `respawn_delay_s`, because the tutorial's pacing was built on it.
constexpr double k_tutorial_spawn_hold_s = 1.0;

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

/// \brief Where the free fly (F5 and the spectator cameras) starts: 200 m south of and 300 m
///   above the map centre, facing +y (the centre), tilted 0.6 rad down.
constexpr unbound::CameraPose k_free_camera_start_pose{unbound::Vec3d{0.0, -200'000.0, 300'000.0},
                                                       std::numbers::pi / 2, -0.6};
/// \brief The longest frame time, in seconds, the free fly and the spectator camera integrate in
///   one step (a stall does not fling the camera).
constexpr double k_max_camera_dt_s = 0.1;

/// \brief One spectator camera key press (the ten `bind_spec_*` bindings).
enum class SpectatorCommandKind : std::uint8_t {
    k_next_team_1,
    k_next_team_2,
    k_prev_team_1,
    k_prev_team_2,
    k_top,
    k_first_person,
    k_third_person,
    k_freelook,
    k_toggle_free,
    k_next,
};

/// \brief A spectator camera key press and whether Shift was held with it.
struct SpectatorCommand {
    SpectatorCommandKind kind = SpectatorCommandKind::k_next;
    bool shift = false;
};

/// \brief The free-fly keys: forward, back, right, left, up (two), down (two), boost -- the one
///   set flyKeysHeld reads and a kill-cam counts as camera keys while flying free.
constexpr std::array<SDL_Scancode, 9> k_fly_keys{
    SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_A,     SDL_SCANCODE_SPACE,
    SDL_SCANCODE_E, SDL_SCANCODE_C, SDL_SCANCODE_Q, SDL_SCANCODE_LSHIFT};

/// \brief The free-fly keys (`k_fly_keys`) held right now (W/S forward, D/A right, Space or E up,
///   C or Q down, Left Shift boost), as a FlyInput with no look and no wheel.
[[nodiscard]] unbound::ui::FlyInput flyKeysHeld() {
    bool const* const keys = SDL_GetKeyboardState(nullptr);
    auto const held = [&](std::size_t i) { return keys[k_fly_keys[i]] ? 1 : 0; };
    unbound::ui::FlyInput input;
    input.forward = held(0) - held(1);
    input.right = held(2) - held(3);
    input.up = std::max(held(4), held(5)) - std::max(held(6), held(7));
    input.boost = held(8) != 0;
    return input;
}

/// \brief The spectator camera tuning from the graphics config's five `spectator_*` fields.
[[nodiscard]] unbound::ui::CameraTuning cameraTuningFrom(unbound::GameConfig const& config) {
    return unbound::ui::CameraTuning{config.spectator_fly_speed_mps, config.spectator_fly_boost,
                                     config.spectator_flyto_max_speed_mps,
                                     config.spectator_flyto_accel_mps2,
                                     config.spectator_flyto_turn_dps};
}

constexpr std::int64_t k_saved_label_ms = 3000;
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

/// \brief Draws the replay label (REC/SAVED, app/replay_label.hpp) on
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

/// \brief Draws the saved-loadout pick notice (app/loadout_notice.hpp) on ImGui's foreground draw
///   list, horizontally centred on the main viewport, two ImGui text lines
///   (`GetTextLineHeightWithSpacing`) below the time-scale label's top edge (the row under the
///   replay label, so it overlaps neither), in the time-scale amber with its alpha channel scaled
///   by `alpha`.
/// \pre An ImGui frame is open; `alpha` in [0, 1].
void drawLoadoutNotice(std::string const& text, float alpha) {
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    ImVec2 const text_size = ImGui::CalcTextSize(text.c_str());
    ImVec2 const position{viewport->Pos.x + ((viewport->Size.x - text_size.x) * 0.5f),
                          viewport->Pos.y + k_time_scale_label_top_px +
                              (2.0f * ImGui::GetTextLineHeightWithSpacing())};
    ImU32 const base_alpha = (k_time_scale_label_color >> IM_COL32_A_SHIFT) & 0xFFu;
    ImU32 const scaled_alpha = static_cast<ImU32>(static_cast<float>(base_alpha) * alpha + 0.5f);
    ImU32 const color =
        (k_time_scale_label_color & ~IM_COL32_A_MASK) | (scaled_alpha << IM_COL32_A_SHIFT);
    ImGui::GetForegroundDrawList()->AddText(position, color, text.c_str());
}

/// \brief The KILLCAM label's top edge as a fraction of the viewport height (below the score,
///   time-scale and replay labels, above the player lists).
constexpr float k_killcam_label_top_fraction = 0.18f;
/// \brief The KILLCAM label's and the countdown's font size as a multiple of the HUD font.
constexpr float k_killcam_label_font_scale = 1.5f;
/// \brief The SPAWN NOW label's font size as a multiple of the HUD font ("prominently").
constexpr float k_spawn_button_font_scale = 2.0f;
constexpr ImU32 k_killcam_label_color = IM_COL32(255, 80, 64, 255);
constexpr ImU32 k_spawn_button_fill_color = IM_COL32(12, 12, 16, 230);
constexpr ImU32 k_spawn_countdown_color = IM_COL32(220, 220, 220, 255);
constexpr float k_spawn_button_border_px = 3.0f;
constexpr float k_spawn_button_key_gap_px = 6.0f;

/// \brief Draws `text` on ImGui's foreground draw list at `font_scale` times the HUD font,
///   horizontally centred on `centre_x` with its vertical centre at `centre_y`.
/// \pre An ImGui frame is open.
void drawCentredText(std::string const& text, float font_scale, float centre_x, float centre_y,
                     ImU32 color) {
    float const size = ImGui::GetFontSize() * font_scale;
    ImVec2 const text_size = ImGui::GetFont()->CalcTextSizeA(
        size, std::numeric_limits<float>::max(), 0.0f, text.c_str());
    ImVec2 const position{centre_x - (text_size.x * 0.5f), centre_y - (text_size.y * 0.5f)};
    ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, position, color, text.c_str());
}

/// \brief Draws the kill-cam label (app/killcam.hpp's killCamLabel), horizontally
///   centred on the main viewport, `k_killcam_label_top_fraction` of its height from the top.
/// \pre An ImGui frame is open.
void drawKillCamLabel(std::string const& label) {
    ImGuiViewport const* const viewport = ImGui::GetMainViewport();
    float const size = ImGui::GetFontSize() * k_killcam_label_font_scale;
    drawCentredText(
        label, k_killcam_label_font_scale, viewport->Pos.x + (viewport->Size.x * 0.5f),
        viewport->Pos.y + (viewport->Size.y * k_killcam_label_top_fraction) + (size * 0.5f),
        k_killcam_label_color);
}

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

}  // namespace

// ISSUE 26-09-16-05 main.cpp is about 2820 lines against the < 2000 target
int main(int argc, char** argv) {
    // Fills the loadouts domain's enum choices from the game's own weapon/suit tables, before
    // anything touches the schema (config dir seeding just below, /schema, any parse).
    unbound::app::installLoadoutChoices();
    // A bootstrap parse just for the flags needed before the config loads
    // (config dir/set, --configure): the real net-role parse (below) needs
    // config.net_port as its default, so parseNetConfig runs again once the
    // config is loaded.
    NetConfig early_net = parseNetConfig(argc, argv, 0);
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
    // Config dir resolution: --config-dir > UNBOUND_CONFIG_DIR > "configs".
    std::string config_dir = early_net.config_dir;
    if (config_dir.empty()) {
        char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        config_dir = (env_dir != nullptr && env_dir[0] != '\0')
                         ? env_dir
                         : unbound::platform::resolveRuntimePath("configs");
    }
    // Config dir first: resolution, map, bindings, identity and the default
    // net port all flow from it. First run seeds the six domain defaults (or
    // migrates a legacy unbound.cfg) so every knob is discoverable; a broken
    // value never blocks the launch (warn + default, see game_config.hpp).
    std::string const config_dir_note = unbound::ensureConfigDir(config_dir, "unbound.cfg");
    if (!config_dir_note.empty()) std::printf("[config] %s\n", config_dir_note.c_str());

    // --config <name>: write through to active.cfg (all six domains) BEFORE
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
    // when the panel is quit.
    if (early_net.configure_first) {
        std::string self_path = unbound::platform::executablePath();
        if (self_path.empty()) self_path = argv[0];
        unbound::ConfigServer config_server(0);
        std::string const url = "http://127.0.0.1:" + std::to_string(config_server.port()) + "/";
        std::printf("[config] launcher at %s\n", url.c_str());
        unbound::platform::openUrl(url);
        config_server.servePanel(config_dir, [&self_path](unbound::StartAction const& action) {
            return launchGameProcess(self_path, action);
        });
        return 0;
    }
    std::vector<std::string> config_warnings;
    // Mutable: the in-game settings menu (config_menu.hpp) edits this
    // directly via the descriptor table's member pointers. Most fields are
    // launch constants regardless (read into local variables below and never
    // re-read); the live ones re-read or republish from here -- bindings via
    // apply_bindings, identity/master_volume_percent via the diff blocks in the render
    // loop, mouse sensitivity straight off `config` at the mouselook site.
    unbound::GameConfig config = unbound::loadGameConfigFromDomains(config_dir, &config_warnings);
    for (std::string const& warning : config_warnings) {
        std::printf("[config] %s\n", warning.c_str());
    }
    std::printf("[config] playing as '%s'\n", config.player_name.c_str());
    // The active HUD layout (render/hud_layout.hpp), parsed once here and kept up to date by the
    // live file-poll below (main loop) and by the in-game HUD tab's edits; a broken line is
    // reported and the LAST GOOD layout stays in place rather than blanking the HUD.
    std::array<std::string, 64> last_hud_lines = hudLinesFromConfig(config);
    unbound::render::HudLayout hud_layout = unbound::render::parseHudLayout(last_hud_lines);
    logHudLayoutErrors(hud_layout.errors);
    // The spectator layout (spectator_element_*), parsed and re-read like the
    // player layout; drawn while watching or in a replay.
    std::array<std::string, 64> last_spectator_hud_lines =
        unbound::app::spectatorHudLinesFromConfig(config);
    unbound::render::HudLayout spectator_hud_layout =
        unbound::render::parseHudLayout(last_spectator_hud_lines);
    logHudLayoutErrors(spectator_hud_layout.errors);
    // The spectator player-list rows last built (the HUD's clicks hit what was drawn) and whether
    // a timeline scrub is in progress (the element index it drags on, the last time sent).
    std::vector<unbound::render::SpectatorRow> spectator_rows;
    std::optional<std::size_t> scrub_timeline_index;
    std::int64_t scrub_last_ns = 0;
    // A speed-bar drag in progress (the speed_dial element index it drags on, the last speed
    // sent), the speed counterpart of the timeline scrub.
    std::optional<std::size_t> scrub_speed_index;
    int scrub_last_percent = 0;
    // The crosshair file the layout's `crosshair` element names (render/hud_layout.hpp's
    // CrosshairSet), loaded next to the HUD layout and kept up to date the same way: a once-a-
    // second mtime poll below, plus a recompute whenever the layout's own crosshair `file=` name
    // changes (a `hud` domain load/edit picking a different file).
    std::string crosshair_name = unbound::app::crosshairNameFromLayout(hud_layout);
    std::string crosshair_path = config_dir + "/" + unbound::crosshairFileName(crosshair_name);
    unbound::render::CrosshairSet crosshair_set = loadCrosshairSet(crosshair_path);
    std::filesystem::file_time_type crosshair_file_last_write{};
    {
        std::error_code ec;
        crosshair_file_last_write = std::filesystem::last_write_time(crosshair_path, ec);
    }
    // The on-disk file the live poll below watches: the hud domain's active file, re-resolved
    // from active.cfg at every poll. A
    // config-menu domain LOAD (drawDomainBar) instead applies live straight into `config`'s
    // hud_element_* fields (like every other domain), which the per-frame recompute below already
    // picks up -- this path is only for an external edit (the browser panel) landing on disk.
    auto const active_hud_file_path = [&config_dir] {
        std::map<unbound::ConfigSection, std::string> const active =
            unbound::readActiveSelection(config_dir);
        auto const it = active.find(unbound::ConfigSection::k_hud);
        std::string const name = it != active.end() ? it->second : std::string("default");
        return config_dir + "/" + unbound::domainFileName(name, unbound::ConfigSection::k_hud);
    };
    std::string hud_file_path = active_hud_file_path();
    std::filesystem::file_time_type hud_file_last_write{};
    {
        std::error_code ec;
        hud_file_last_write = std::filesystem::last_write_time(hud_file_path, ec);
    }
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
    std::chrono::duration<double> const min_frame_duration{1.0 / config.max_render_fps};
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
                                      : config.attach_mode == "hold" ? unbound::AttachMode::k_hold
                                                                     : unbound::AttachMode::k_side;
        keymap_settings.dash_double_tap_window =
            static_cast<std::int64_t>(config.dash_double_tap_ms) * 1'000'000 * unbound::ns;
        keymap_settings.dash_while_carrying = config.dash_while_carrying;
    };
    apply_bindings();
    unbound::KeyMapper key_mapper;
    // Mutable: refreshed on a config-menu identity edit (see the local_identity
    // diff, right after drawConfigMenu below) so the ego's own capsule/trail
    // tint updates live, with no restart. SDL-free RenderColor -- the backend
    // converts to its own color type.
    unbound::RenderColor player_color =
        rgbColor(config.player_color_r, config.player_color_g, config.player_color_b);
    unbound::RenderColor player_effect_color =
        rgbColor(config.effect_color_r, config.effect_color_g, config.effect_color_b);

    // Runtime state, not a launch constant: the X/Z view keys hot-swap the
    // render backend (SDL_Renderer <-> SDL_GPU) on the live window. render_mode
    // in unbound.cfg is only the launch default; a swap never writes it back.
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
    // tutorial_completed is still 0. --tutorial with any other net role is ignored (a
    // networked tutorial is out of scope).
    bool const tutorial_active = net.mode == NetMode::k_local && !net.configure_first &&
                                 (net.tutorial || config.tutorial_completed == 0);
    if (net.tutorial && net.mode != NetMode::k_local) {
        std::printf("[tutorial] --tutorial needs local play -- ignored\n");
    }
    if (tutorial_active) render3d = false;
    // --replay FILE: the whole file is read and indexed before the window
    // opens, and the map comes from its header. A replay is watched with the spectator cameras,
    // which only the 3D backend has, so it launches in 3D whenever this build links it.
    bool const replay_mode = net.mode == NetMode::k_replay;
    std::optional<unbound::replay::ReplayReader> replay_reader;
    if (replay_mode) {
        try {
            replay_reader.emplace(unbound::replay::decodeReplay(readReplayFile(net.replay_path)));
        } catch (std::exception const& e) {
            std::printf("replay: %s: %s\n", net.replay_path.c_str(), e.what());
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
    std::string const replay_map_name =
        replay_mode ? unbound::mapPathForStem(replay_map_stem) : std::string{};
    std::string const map_path =
        tutorial_active ? unbound::platform::resolveRuntimePath("maps/tutorial.fpsmap")
        : replay_mode   ? unbound::platform::resolveRuntimePath(replay_map_name)
                        : unbound::platform::resolveRuntimePath(config.map_path);
    std::string current_map_name = tutorial_active ? "maps/tutorial.fpsmap"
                                   : replay_mode   ? replay_map_name
                                                   : config.map_path;
    unbound::GameMap map;
    try {
        // ISSUE 26-09-30-42 main.cpp reports any loadMap failure as map not found
        map = unbound::loadMap(map_path);
    } catch (std::exception const& e) {
        if (replay_mode) {
            std::printf("replay: map '%s' not found\n", replay_map_stem.c_str());
            return 1;
        }
        std::printf("Failed to load map '%s': %s\n", map_path.c_str(), e.what());
        std::printf(
            "Run `bazel build //...` (the maps are baked into the binary's runfiles) and check "
            "`map_path` in the config.\n");
        return 1;
    }
    // The HUD minimap / 2D bird's-eye / browser watch view's one shared terrain grid -- built
    // once per map (never per frame, never per query), rebuilt below whenever the map changes.
    unbound::OverviewTerrain overview_terrain = unbound::buildOverviewTerrain(
        map, unbound::k_overview_terrain_cells, unbound::k_overview_terrain_cells);
    // The same overviews' once-per-map visible structure footprints, rebuilt alongside
    // overview_terrain whenever the map changes.
    unbound::OverviewStructures overview_structures = unbound::buildOverviewStructures(map);
    // The map's own flag stands -- static map data, rebuilt below alongside
    // overview_terrain whenever the map changes.
    std::vector<unbound::MapObjective> flag_stands = flagStandObjectives(map);
    double map_max_terrain_mm = unbound::app::maxTerrainHeightMm(map);

    // The served session's clamp: "y0" gives a shared y=0 slice,
    // anything else (default "none") runs the session unclamped so each client's
    // view drives its heading. Announced to joiners; owned by the serving side.
    unbound::MovementConstraint server_constraint =
        config.server_clamp == "y0" ? unbound::clampedTo(unbound::Slice{}) : unbound::freeHeading();
    // A listen-host rendering the 2D slice view cannot follow an unclamped
    // session (slope forces drift every agent off the visual plane, reading
    // as "falling through the map"), so 2D hosting always clamps to the
    // classic y=0 slice. 3D hosting keeps the configured value.
    // A no_slice host never shows the slice view: when this build can
    // swap to 3D it does so instead and keeps its session unclamped; a 2D-only build cannot
    // honour no_slice and clamps as before.
    bool const host_swaps_to_3d =
        k_can_hot_swap && !unbound::app::sliceViewAllowedByClamp(config.server_clamp);
    if (net.mode == NetMode::k_host && config.render_mode == "2d" && !server_constraint.clamped() &&
        !host_swaps_to_3d) {
        if (!unbound::app::sliceViewAllowedByClamp(config.server_clamp)) {
            std::printf(
                "[session] server_clamp = no_slice can't be honoured on this 2D-only "
                "build\n");
        }
        std::printf("[session] 2D render can't host unclamped -- clamping to the y=0 slice\n");
        server_constraint = unbound::clampedTo(unbound::Slice{});
    }

    // The match rules this app hands its session, and what the local/host team
    // picker offers (it owns the GameServer, so this IS the mode's own
    // team_count). A pure CLIENT instead learns team_count from the server's
    // k_match_state broadcast -- see SessionView::team_count below.
    unbound::ModeRules const mode_rules = tutorial_active
                                              ? unbound::rulesFor(unbound::ModeKind::k_roam)
                                              : unbound::modeRulesFromConfig(config);
    int const effective_bots = tutorial_active ? 0 : config.bots;
    // A hosted slice_wars match needs the map's four-rule layout (server/slice_wars.hpp) -- local
    // play (no host) is left alone: it behaves like a plain duel over the authored owners, which
    // is a legitimate way to free-play the mode's assets without a second player.
    if ((net.mode == NetMode::k_host || net.mode == NetMode::k_serve) &&
        mode_rules.kind == unbound::ModeKind::k_slice_wars) {
        if (auto const err = unbound::sliceWarsLayoutError(map)) {
            std::printf("slice_wars needs a slice-wars map: %s\n", err->c_str());
            return 1;
        }
    }
    if (tutorial_active) {
        std::printf(
            "[tutorial] first launch -- starting the tutorial (set tutorial_completed = 1 in "
            "your player config to skip)\n");
    }

    // Replay recording: the served session's settings (server domain, plus
    // the player's own ring on a listen host) and a joined client's own (player domain).
    std::filesystem::path const replay_directory = unbound::platform::resolveRuntimePath("replays");
    unbound::replay::Settings const server_replay_settings{
        unbound::replay::parseFidelity(config.replay_fidelity)
            .value_or(unbound::replay::Fidelity::k_low),
        config.record_replays != 0, config.replay_ring, replay_directory};
    unbound::replay::Settings const client_replay_settings{
        unbound::replay::parseFidelity(config.client_replay_fidelity)
            .value_or(unbound::replay::Fidelity::k_low),
        config.client_record_replays, config.replay_ring, replay_directory,
        config.spectator_rewind_buffer};
    // A listen host keeps the spectator rewind buffer like a joined client (the
    // dedicated server does not).
    unbound::replay::Settings host_replay_settings = server_replay_settings;
    host_replay_settings.live_buffer = config.spectator_rewind_buffer;

    // Dedicated server: headless, no SDL, no window -- the pure authoritative
    // side. Runs until the process is terminated.
    if (net.mode == NetMode::k_serve) {
        unbound::runDedicatedServer(
            &map,
            unbound::ServeSettings{config.server_name, config.map_path, config.max_players,
                                   unbound::app::sliceViewAllowedByClamp(config.server_clamp),
                                   server_replay_settings},
            net.port, server_constraint, mode_rules, config.ctf_overtime_min,
            config.respawn_delay_s, config.spawn_reservation_distance_m, config.bots,
            config.bot_team, config.upnp != 0);
        return 0;  // unreachable
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // One plain window for the whole run; each backend attaches its own
    // SDL_Renderer / SDL_GPU device to it (and cycles the ImGui backend), so a
    // runtime 2D<->3D swap never re-creates the window.
    SDL_Window* window = SDL_CreateWindow("unbound poc", window_width, window_height, 0);
    if (window == nullptr) {
        std::printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    // Apply the configured window_mode BEFORE the first renderer is built, so
    // create2dRenderer/create3dRenderer see the real drawable size from the first frame -- never a
    // plain window_width x window_height window later resized. An unrecognized token falls back
    // to k_borderless, the schema's own "unknown value -> default" contract; applyWindowMode's own
    // fallback (an SDL failure lands in k_windowed) is folded back into config.window_mode so the
    // active graphics config never claims a mode that isn't what's actually on screen.
    {
        unbound::WindowMode const requested_mode = unbound::windowModeFromToken(config.window_mode)
                                                       .value_or(unbound::WindowMode::k_borderless);
        unbound::WindowMode applied_mode = requested_mode;
        unbound::app::WindowPixelSize const size = unbound::app::applyWindowMode(
            window, requested_mode, config.window_width, config.window_height, &applied_mode);
        if (size.width > 0 && size.height > 0) {
            window_width = size.width;
            window_height = size.height;
        }
        config.window_mode = std::string(unbound::windowModeToken(applied_mode));
    }
    // Mutable: tracks the window_mode token last APPLIED to the live window, so the render loop's
    // top-of-frame block (below) can detect an F11/Alt+Enter press or a config-menu edit the same
    // way it detects an identity/master-volume edit -- by diffing against the live `config` field.
    std::string local_window_mode_token = config.window_mode;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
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
    // ImGui backend lifecycle in its ctor/dtor.
    auto const make_renderer = [&](bool want_3d) -> std::unique_ptr<unbound::Renderer> {
#if defined(UNBOUND_HAVE_3D)
        if (want_3d) return unbound::create3dRenderer(window, map, window_width, window_height);
#endif
#if defined(UNBOUND_HAVE_2D)
        if (!want_3d) return unbound::create2dRenderer(window, map, window_width, window_height);
#endif
        (void)want_3d;
        return nullptr;
    };
    std::unique_ptr<unbound::Renderer> renderer;
    try {
        renderer = make_renderer(render3d);
    } catch (std::exception const& e) {
        std::printf("Renderer init failed: %s\n", e.what());
        ImGui::DestroyContext();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    unbound::Slice active_slice;  // origin (0,0), direction +x: the original default
    // Placeholder body: every session joins bodiless (below), so this is never actually played --
    // 0 hold is irrelevant, never used as a real spawn.
    unbound::PlayerState const initial_state = unbound::makeSpawnState(
        map, 0.0, 0.0, unbound::defaultLoadout(unbound::suit::SuitType::k_light),
        unbound::spawnHoldFromDelay(0.0));

    unbound::LatchedInputBuffer input_buffer;
    // Everything the session threads publish about the game this tick, as one atomic value
    // -- world (ego/others/projectiles/explosions/deployables/flags), roster,
    // stats, match, chat, session info, ping, timing, hit confirmation and the tutorial view.
    unbound::SnapshotBuffer<unbound::SessionView> session_view_buffer;
    unbound::SnapshotBuffer<unbound::RespawnRequest> respawn_buffer;
    // Live identity update channel: the config menu publishes here on a
    // player_name/player_color/effect_color edit so the running session picks
    // it up with no restart (see IdentityRequest in session.hpp).
    unbound::SnapshotBuffer<unbound::IdentityRequest> identity_buffer;
    // Movement-mode switch channel: the view toggle's sim-side half. Local play
    // and the listen-host both read it at their loop top and own their clamp; a
    // pure client has no such channel -- its clamp is fixed by the server's
    // announced session_constraint (SessionInfo).
    unbound::SnapshotBuffer<unbound::ConstraintRequest> constraint_buffer;
    // Team-pick channel: the map/spawn screen publishes here; every session
    // path routes it to the authoritative server (see TeamRequest in
    // session.hpp), which validates it against the mode's team count.
    unbound::SnapshotBuffer<unbound::TeamRequest> team_buffer;
    // Suicide channel (bind_respawn's "die and re-pick"): the kill is always the
    // authoritative server's, never a local body removal -- see SuicideRequest.
    unbound::SnapshotBuffer<unbound::SuicideRequest> suicide_buffer;
    // Chat request channel (session.hpp's ChatRequest): the overlay publishes what the player
    // typed; the session thread republishes the whole recent-lines ring (SessionView::chat) the
    // server delivered back.
    unbound::SnapshotBuffer<unbound::ChatRequest> chat_buffer;
    // Replay key channel (session.hpp's ReplayRequest): F9/F10 presses for the host and client
    // threads, which own the recording; local play has no reader.
    unbound::SnapshotBuffer<unbound::ReplayRequest> replay_buffer;
    unbound::SnapshotBuffer<unbound::app::TimeScale> time_scale_buffer;
    // Playback key channel (playback_command.hpp's PlaybackCommand): the speed and jump keys while
    // a replay plays, read by the replay thread, or while a live spectator watches with a rewind
    // buffer, read by the host or client thread.
    unbound::SnapshotBuffer<unbound::PlaybackCommand> playback_command_buffer;
    // SPAWN NOW channel (session.hpp's SpawnReleaseRequest): releases the local
    // body's hold-until-release through whichever session thread owns it.
    unbound::SnapshotBuffer<unbound::SpawnReleaseRequest> spawn_release_buffer;
    // Kill-cam input channel (session.hpp's KillCamRequest): the camera/look/HUD interactions and
    // the skip the host or client thread cannot see as playback commands.
    unbound::SnapshotBuffer<unbound::KillCamRequest> killcam_request_buffer;
    // Bot suit memory, client-local and scoreboard-only: a bot has no roster
    // entry (AgentIdentity), so its display name is derived from `suit_type` on
    // its live `bots` row -- which disappears the moment the bot is pruned
    // (killed and not yet respawned), leaving name_for's scoreboard lookup
    // nothing to read and falling back to "agent <id>". Remembered here
    // instead: every frame's live bots upsert this map (below), and the
    // scoreboard falls back to it before "agent <id>". Never erased, so a
    // bot keeps its bot_<suit> name for the rest of the session, the same
    // way a human keeps theirs via the roster.
    std::unordered_map<std::uint64_t, unbound::suit::SuitType> bot_suit_memory;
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
        return unbound::SoundKindVolumes{volume_gain(c.hit_sound_percent),
                                         volume_gain(c.hit_confirm_sound_percent),
                                         volume_gain(c.getting_hit_sound_percent)};
    };
    unbound::SnapshotBuffer<unbound::SoundKindVolumes> kind_volumes_buffer;
    kind_volumes_buffer.publish(kind_volumes_of(config));
    std::jthread sound_thread(unbound::runSoundThread, &sound_queue, &listener_buffer, &scene_queue,
                              &master_volume_buffer, &kind_volumes_buffer);
    // Mutable: tracks the last volume PUBLISHED to the sound thread (see
    // master_volume_buffer above), so the render loop can detect a config-menu
    // edit the same way it detects an identity edit below.
    int local_master_volume_percent = config.master_volume_percent;
    std::array<int, 3> local_kind_percents{config.hit_sound_percent,
                                           config.hit_confirm_sound_percent,
                                           config.getting_hit_sound_percent};
    // Mutable: tracks the last identity PUBLISHED to the session thread (see
    // identity_buffer below), so the render loop can detect a config-menu edit
    // by diffing it against the live `config` fields every frame.
    unbound::PlayerIdentity local_identity{
        config.player_name,    config.player_color_r,
        config.player_color_g, config.player_color_b,
        config.effect_color_r, config.effect_color_g,
        config.effect_color_b, unbound::parsePlayerUid(config.player_uid)};
    // The tutorial's phase machine and its cross-thread channel: constructed
    // only when tutorial_active (local play only), owned here so it outlives both the physics
    // thread and the render loop below. The director's view reaches main.cpp
    // only through the published SessionView's `tutorial` field.
    std::optional<unbound::app::TutorialDirector> tutorial_director;
    unbound::SnapshotBuffer<unbound::app::TutorialAppState> tutorial_app_buffer;
    if (tutorial_active) {
        std::vector<std::string> const course_problems =
            unbound::tutorial::resolveCourseMap(map).problems;
        if (!course_problems.empty()) {
            for (std::string const& problem : course_problems) {
                std::fprintf(stderr, "[tutorial] map has no complete course: %s\n",
                             problem.c_str());
            }
            return 1;
        }
        tutorial_director.emplace(k_tutorial_spawn_hold_s, &map);
    }
    unbound::app::TutorialChannels const tutorial_channels =
        tutorial_active ? unbound::app::TutorialChannels{&*tutorial_director, &tutorial_app_buffer}
                        : unbound::app::TutorialChannels{};
    // The key walkthrough's own state; opened by the shell on the
    // rising edge of tutorial_view.awaiting_keys (see TutorialShellActions::open_key_picker).
    unbound::app::KeyPickerState key_picker;
    // The tutorial's shell-side state machine:
    // the name dialog, the teaching popups, the key walkthrough's open/finish latch and the
    // completion write, each firing at most once.
    unbound::app::TutorialShell tutorial_shell;
    // The name dialog's edit buffer and colours (seeded from the running config the first frame
    // the dialog shows), and the dialog/popup results a frame's draw hands to the next frame's
    // TutorialShell::update.
    unbound::app::NameDialogState tutorial_name_dialog;
    bool tutorial_name_dialog_seeded = false;
    std::optional<unbound::app::NameDialogResult> tutorial_name_confirmed;
    bool tutorial_popup_dismissed = false;
    // The config set the name dialog installed (its slug), where the key walkthrough and the
    // completion write save; unset until the install succeeds.
    std::optional<std::string> tutorial_config_name;
    // A player set of one's own already active (the first-start wizard's, or a later pick):
    // the tutorial adopts it instead of asking for a name, and its key save and completion land
    // there.
    if (tutorial_active) {
        std::string const active_player =
            unbound::readActiveSelection(config_dir).at(unbound::ConfigSection::k_player);
        if (!unbound::isProtectedConfigName(active_player)) {
            tutorial_shell.adoptPlayer(config.player_name);
            tutorial_config_name = active_player;
            tutorial_name_dialog_seeded = true;
            std::printf("[tutorial] playing as config '%s'\n", active_player.c_str());
        }
    }

    // The physics thread depends on the net role: local single-player, listen-
    // server host, or a client joining a remote host. All three feed the same
    // render buffers, so the main loop below is identical for every mode.
    std::jthread physics_thread;
    switch (net.mode) {
        case NetMode::k_local:
            physics_thread = std::jthread(
                unbound::runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                &sound_queue, &scene_queue, &map, current_map_name, initial_state, active_slice,
                local_identity, mode_rules, config.ctf_overtime_min, config.respawn_delay_s,
                effective_bots, config.bot_team, tutorial_channels, &time_scale_buffer,
                &spawn_release_buffer);
            break;
        case NetMode::k_host:
            physics_thread = std::jthread(
                unbound::runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                &sound_queue, &scene_queue, &map, initial_state, active_slice, local_identity,
                unbound::ServeSettings{config.server_name, config.map_path, config.max_players,
                                       unbound::app::sliceViewAllowedByClamp(config.server_clamp),
                                       host_replay_settings},
                net.port, server_constraint, mode_rules, config.ctf_overtime_min,
                config.respawn_delay_s, config.spawn_reservation_distance_m, config.bots,
                config.bot_team, config.upnp != 0, &replay_buffer, &playback_command_buffer,
                &spawn_release_buffer, &killcam_request_buffer, config.kill_cam);
            break;
        case NetMode::k_client:
            // The host confirms the client's own hits via k_hit_confirm (a client
            // has no per-hit damage events of its own), published on SessionView::hit
            // and played as the pling, or the ka-tching for a midair.
            physics_thread = std::jthread(
                unbound::runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
                &scene_queue, &map, config.map_path, net.host_address, net.port, local_identity,
                &replay_buffer, client_replay_settings, &playback_command_buffer,
                &spawn_release_buffer, &killcam_request_buffer, config.kill_cam);
            break;
        case NetMode::k_serve:
            break;  // handled above (headless path never reaches here)
        case NetMode::k_replay:
            physics_thread = std::jthread(
                unbound::runReplayThread, std::move(*replay_reader),
                std::filesystem::path(net.replay_path).filename().string(), &session_view_buffer,
                &playback_command_buffer, &sound_queue, &scene_queue);
            break;
    }

    // This frame's published SessionView -- read ONCE per frame (at the top of the main loop below)
    // and referenced by everything that reads the session state, including the lambdas below
    // (defined before the loop, capturing this by reference) so a click/keypress handled off the
    // event queue sees the same snapshot the frame's own draw calls do.
    std::shared_ptr<unbound::SessionView const> view = session_view_buffer.readShared();

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    auto const start_time = std::chrono::steady_clock::now();
    auto last_hud_poll_time = start_time;

    // Sub-tick interpolation seam handed to the backend each frame: when the
    // currently-displayed snapshot's tick first arrived (steady, via now_ns)
    // and the tick it names. The backend glides projectile heads across the
    // tick from these; it owns the trail history itself.
    std::int64_t snapshot_arrival_ns = -1;
    std::int64_t last_snapshot_ns = -1;
    // The snapshot the last drawn sub-tick fraction belongs to, and that fraction: a lower time
    // scale mid-tick must not pull the drawn poses back within one snapshot.
    std::int64_t sub_tick_frac_snapshot_ns = -1;
    double last_sub_tick_frac = 0.0;

    // The minimap's per-frame agent source (ego, when it has a body, plus every bot) -- reused
    // across frames so only genuine growth reallocates, per buildOverviewFrame's own span input.
    std::vector<unbound::PlayerState> overview_agents;

    // A joiner waits for the server's session announcement before showing the
    // map; every other mode starts in the bird's-eye picker directly.
    unbound::AppMode app_mode = tutorial_active || replay_mode ? unbound::AppMode::k_playing
                                : net.mode == NetMode::k_client
                                    ? unbound::AppMode::k_connecting
                                    : unbound::AppMode::k_birds_eye_select_spawn;
    // The map/spawn screen always opens at its whole-map fit -- explicit here too, since the
    // renderer above may already be starting in k_birds_eye_select_spawn.
    if (app_mode == unbound::AppMode::k_birds_eye_select_spawn) renderer->resetMapView();
    // The in-game settings menu (bind_open_menu, default Escape): modal --
    // gameplay input and mouselook capture are suppressed while open (see
    // wantsRelativeMouse and the input-sampling block below).
    // The relative mouse mode last handed to SDL; nullopt forces the next frame to re-apply
    // (startup and every renderer re-creation).
    std::optional<bool> applied_relative_mouse;
    unbound::app::ConfigMenuState config_menu;
    // The in-game loadout screen (bind_loadout_screen, default N): modal, same as the settings
    // menu -- gameplay input and mouselook capture are suppressed while open (simInputLive's
    // fourth argument).
    unbound::app::LoadoutScreen loadout_screen;
    // Chat input capture (bind_chat / bind_chat_team): while the field owns the
    // keyboard it releases mouselook and swallows every key exactly as the
    // settings menu does, so nothing typed leaks into gameplay input.
    bool chat_input_open = false;
    // The request id counters, and this frame's cross-thread requests: every handler issues into
    // frame_requests, which is published to the session channels once at the end of the frame and
    // then cleared.
    unbound::shell::RequestState request_ids;
    unbound::shell::ShellRequests frame_requests;
    // ISSUE 26-10-17-05 Requests of one frame apply in the session's read order
    auto const publish_frame_requests = [&] {
        if (frame_requests.respawn) respawn_buffer.publish(*frame_requests.respawn);
        if (frame_requests.team) team_buffer.publish(*frame_requests.team);
        if (frame_requests.suicide) suicide_buffer.publish(*frame_requests.suicide);
        if (frame_requests.identity) identity_buffer.publish(*frame_requests.identity);
        if (frame_requests.chat) chat_buffer.publish(*frame_requests.chat);
        if (frame_requests.replay) replay_buffer.publish(*frame_requests.replay);
        if (frame_requests.playback) playback_command_buffer.publish(*frame_requests.playback);
        if (frame_requests.spawn_release) {
            spawn_release_buffer.publish(*frame_requests.spawn_release);
        }
        if (frame_requests.killcam) killcam_request_buffer.publish(*frame_requests.killcam);
        if (frame_requests.constraint) constraint_buffer.publish(*frame_requests.constraint);
        if (frame_requests.time_scale) time_scale_buffer.publish(*frame_requests.time_scale);
        frame_requests = unbound::shell::ShellRequests{};
    };
    // The development time scale: owned here, session-only, published to the local session thread
    // (at frame end) whenever it changes. It never leaves its default outside local play.
    unbound::app::TimeScale time_scale;
    auto const set_time_scale = [&](unbound::app::TimeScale const next) {
        if (next == time_scale) return;
        time_scale = next;
        frame_requests.time_scale = time_scale;
    };
    unbound::ChatScope chat_scope = unbound::ChatScope::k_all;
    std::array<char, unbound::k_max_chat_text_bytes + 1> chat_draft{};
    // Whether the replay's first frame with a followable viewer has put the camera on it yet.
    bool replay_follow_started = false;
    // The replay label's SAVED phase: the last Status::saves seen and until when SAVED shows.
    std::uint32_t seen_replay_saves = 0;
    std::chrono::steady_clock::time_point replay_saved_until{};
    // The mouse-down anchor of a live drag on the map screen (ui/spawn_marker.hpp's click/drag
    // gesture); meaningful only while have_live_pick is true.
    unbound::Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    // The screen-pixel coordinates the drag started at, for spawnDirectionFromDrag's moved_px.
    float drag_anchor_px_x = 0.0f;
    float drag_anchor_px_y = 0.0f;
    bool have_live_pick = false;
    // A right-button drag is in progress on the map/spawn screen (panning the map view); set on
    // right-button-down and cleared on right-button-up, both gated on k_birds_eye_select_spawn.
    bool map_pan_active = false;
    // The last CONFIRMED spawn point + facing (client intent, not sim state --
    // the sim only ever sees the RespawnRequest a confirm publishes). Persists
    // across deaths/respawns for the whole session: the map screen shows it as
    // a marker and a confirm with no click reuses it, so a click is only
    // needed to pick a genuinely NEW spot. Unset until the first respawn ever
    // confirms one.
    std::optional<unbound::Slice> remembered_spawn;
    // Persists across respawns (only changed by pressing 1-9, the map-screen
    // panel, or the loadout screen's Select), not reset every time the
    // bird's-eye flow is entered. choose_loadout sets it to whichever
    // unbound/game/loadout.hpp Loadout the caller resolved (a saved config entry
    // via loadoutFromConfig, or the loadout screen's own working copy).
    unbound::Loadout pending_loadout = unbound::defaultLoadout(unbound::suit::SuitType::k_light);
    // The saved loadout row (1..9) `pending_loadout` last came from, if any -- unset for a
    // loadout chosen through the in-game editor (app/loadout_screen.hpp), which has no row of its
    // own. Drives the funnel panel's highlight (app/shell_panels.hpp's drawFunnelPanel), so two
    // identical saved loadouts never both light up.
    std::optional<int> pending_loadout_index;
    // The join funnel (ui/join_flow.hpp): which of team -> loadout -> spawn is
    // still owed before anything may ask for a body. Its `team_count` follows
    // the server's broadcast and its `has_body` the authoritative snapshot, so
    // the only local part is the ordering itself. A team pick is intent -- the
    // server validates it and the truth arrives as AgentSpawn::team_id.
    unbound::ui::JoinFunnel join_funnel;
    // A replay watcher is bodiless by choice from the start: the spectator cameras, never the
    // map/spawn screen.
    if (replay_mode) unbound::ui::pickWatch(&join_funnel);
    std::uint32_t seen_forced_team_moves = 0;
    std::uint32_t seen_mode_changes = 0;
    // The team the server has this player on, refreshed from every snapshot --
    // what picking_team falls back to for a mid-life re-pick, when the funnel
    // holds no pick of its own.
    std::uint8_t server_team = 0;
    // Latched by a refused mouse-down (outside the team's zone, or too close to a same-team
    // reservation): no pick is placed and the join prompt says why (ui/join_prompt.hpp). Cleared
    // by the next accepted pick or by re-opening the picker.
    unbound::SpawnPickRefusal spawn_pick_refused = unbound::SpawnPickRefusal::k_none;
    // Drives key_mapper.reset() on a has_body transition (spawn or death), so
    // a key held across the transition fires no stale edge.
    bool prev_ego_has_body = false;
    // The server-assigned id of this client's OWN agent, refreshed from every embodied snapshot
    // -- what accept_spawn_pick excludes from SessionView::spawn_markers before checking
    // reservationBlocks, so a re-pick (M) is never refused by the player's own existing
    // reservation. Stale (from a prior life) while bodiless, which is harmless: a fresh join has
    // no reservation of its own yet to collide with.
    std::uint64_t local_agent_id = unbound::k_ego_agent_id;
    // The map-select screen was opened via bind_map (default M) while alive:
    // confirming there re-picks the NEXT spawn/loadout non-destructively (no
    // RespawnRequest, no countdown), leaving the current ego untouched. False
    // for the death/bind_respawn path, which respawns.
    bool map_edit_mode = false;
    // Death is a *level* check (no body, or armor <= 0, while playing), gated
    // by this latch rather than a falling edge. A falling-edge check
    // (was-alive-now-isn't) could *miss* the transition -- if the dead state
    // first reads in a frame where the previous state was already dead (e.g.
    // it died during the bird's-eye/stale-respawn window), no edge ever
    // fires and the ego is stuck dead-but-unkillable. Instead: fire
    // whenever playing and dead and not already awaiting an in-flight
    // respawn. `awaiting_respawn` is set the moment a respawn is published
    // (app_mode flips to k_playing synchronously, but the published SessionView can
    // still return the stale pre-respawn dead snapshot for a frame or two)
    // and cleared by the first genuinely-alive snapshot, so the
    // stale window is skipped without ever masking a real death.
    bool awaiting_respawn = false;
    // Whether this join has had a body since the funnel last (re)started (the join,
    // a map change, a /mode reset): only then does a respawn hold until SPAWN NOW -- the first
    // spawn of a join never does.
    bool had_real_spawn = false;
    // Set when a death published the held re-spawn and a kill-cam may still arrive (it rides the
    // kill event, which may trail the body's disappearance): until then the player stays in play;
    // past it without a kill-cam, the death lands as land_after_death says.
    std::optional<std::int64_t> killcam_grace_until_ns;
    // Set when the pending respawn (awaiting_respawn) is the automatic held re-spawn a death or K
    // published rather than a spawn the player confirmed: the server may refuse it (an eliminated
    // round-based player, a queued ladder loser), so it never shows the "Spawning..." in-flight
    // text. Cleared by any later publish and by the next body.
    // ISSUE 26-10-03-07 Spawn loop and kill-cam: refused respawn, zoom, grace
    bool automatic_respawn_in_flight = false;
    // Whether the published local body existed last frame: the death edge's memory.
    bool ego_had_body_last_frame = false;
    // The kill-cam (by its death time) the shell left itself -- skipped or released -- whose
    // published view may still read active for a frame or two.
    std::optional<std::int64_t> dismissed_killcam_death_ns;
    // The kill-cam (by its death time) whose camera is on screen, and the spectator camera as it
    // was before, restored when the kill-cam goes.
    std::optional<std::int64_t> shown_killcam_death_ns;
    std::optional<unbound::ui::SpectatorCamera> camera_before_killcam;
    // The wall time the first after-death view of this death (a kill-cam or
    // the death zoom-out) appeared on screen; no input but K and
    // M leaves one before app::killCamSkipDelay of the session's respawn delay has passed. A
    // crater's hand-over from its replay to the zoom keeps it.
    std::optional<std::int64_t> killcam_shown_at_ns;
    // The death zoom-out on screen (ui/death_zoom.hpp): its
    // start pose, the wall time it started, and whether the dead body has gone (or is held) since
    // -- a live body after that is the respawn, which ends the zoom.
    struct DeathZoom {
        unbound::CameraPose start;
        std::int64_t started_ns = 0;
        bool body_gone = false;
    };
    std::optional<DeathZoom> death_zoom;
    // A crater's zoom-out start pose, waiting for its replay to end on its own (or for the grace
    // to pass without one).
    std::optional<unbound::CameraPose> pending_crater_zoom;
    // SessionView::local_death.count as last seen: a rise is a death of the local player.
    std::uint32_t seen_local_deaths = 0;
    // The local body's last view yaw (the mouselook heading, or the slice direction in the side
    // view), beside last_ego_pos_mm: where a death zoom-out starts from.
    double last_body_yaw = 0.0;
    // The wall time M or Escape last tried to leave the spawn screen without a selected spawn
    // position (ui::spawnScreenExit's k_refuse): the nag prompt and the own zones' blink run for
    // ui::k_spawn_exit_nag_ns from it.
    std::optional<std::int64_t> spawn_exit_refused_at_ns;
    // Whether the spawn screen on screen was opened by M (open_map_screen, or M leaving an
    // after-death view): M wins over a kill-cam that arrives afterwards (one queued during the
    // death's grace is dropped instead of closing the screen). Cleared whenever the screen is not
    // on screen.
    bool spawn_screen_by_map_key = false;
    // Whether the last death edge published the held re-spawn at the remembered spot and loadout
    // (app::afterDeathView); outlives the held body's arrival, which clears
    // automatic_respawn_in_flight long before the kill-cam ends. Read by land_after_death only
    // when no body was published this frame or last frame; until the death edge has run, it may
    // still be the previous death's.
    bool death_respawn_published = false;
    // The running followed-player name announcement and last frame's follow
    // target (nullopt = not following an agent), stepped by ui::nextFollowAnnouncement.
    // ISSUE 26-09-30-05 Kill-cam and follow announcement UI gaps
    std::optional<unbound::ui::FollowAnnouncement> follow_announcement;
    std::optional<std::uint64_t> last_follow_target;
    // SessionView::killcam.ends as last seen: a rise is a kill-cam that ended on its own.
    std::uint32_t seen_killcam_ends = 0;
    // Whether this session can show a kill-cam at all: a hosted or joined session with the rewind
    // buffer and the kill-cam setting on (the session threads read both once at start). Without
    // one (or with a kill-cam lead of 0, see the death edge), a death lands at once
    // (land_after_death) instead of waiting out the grace.
    bool const killcam_possible = (net.mode == NetMode::k_host || net.mode == NetMode::k_client) &&
                                  config.spectator_rewind_buffer && config.kill_cam &&
                                  !tutorial_active;
    // Whether the spectator camera SET applies (ui/join_flow.hpp's
    // usesSpectatorCameras, keyed off the session's authoritative
    // LocalPlayerView::bodiless_kind, not the local pick): a watcher has no
    // body at all, so the death check must leave it alone and the camera
    // falls back to free-fly. False for the OTHER bodiless case (a funnel
    // step still owed) -- that one belongs on the map screen instead.
    bool spectating = false;
    // Whether the spectator CAMERAS are the ones on screen -- true only for a
    // player who asked to watch (F8). A player still walking the join funnel is
    // a server-side spectator too, but belongs in the map overview instead.
    bool watching_cameras = false;
    // The spectator cameras, render-only: ui::SpectatorCamera owns the
    // mode (free fly, top view, follow first/third/freelook, fly-to); `spectate` mirrors whom it
    // follows this frame for the HUD panels and the sound listener. The third-person and freelook
    // follow views use the rig of third-person port `spectate_port` (the Z cycle picks it).
    unbound::ui::SpectatorCamera spectator_camera{k_free_camera_start_pose};
    unbound::ui::SpectateState spectate;
    std::int64_t last_spectator_ns = -1;
    std::optional<std::uint64_t> last_followed_id;
    double spectator_look_yaw = 0.0;
    double spectator_wheel_notches = 0.0;

    // Debug free-fly camera, 3D path only. Controls (while active):
    //   F5           toggle fly mode (grabs the mouse via relative mode)
    //   F3           toggle the 3D debug overlay (force widget + ground normal)
    //   mouse        look (yaw/pitch)
    //   W/A/S/D      forward / left / back / right, relative to yaw
    //   Space / E    up;  C / Q  down
    //   Left Shift   speed boost; the wheel scales the base speed
    // The shell integrates it with ui::FreeFly and hands the pose to the
    // renderer as FrameScene::camera_override.
    bool fly_active = false;
    unbound::ui::FreeFly free_fly;
    unbound::CameraPose fly_pose = k_free_camera_start_pose;
    std::int64_t last_fly_ns = -1;
    double fly_wheel_notches = 0.0;
    // F3-toggled debug overlay: the corner force widget + at-ego ground-normal
    // line in 3D, the force arrows in 2D. Starts hidden; F3
    // shows it in both backends now.
    bool debug_overlay_visible = false;

    // Last valid slice the aim plane / cameras track; the ego's last known live
    // position (render mm) anchors the re-clamp plane when leaving a mouselook
    // view (see leave_mouselook).
    unbound::Vec3d last_ego_pos_mm = feetMm(initial_state);

    // Screen pixel -> world spawn point, routed through the active backend
    // (2D birds-eye inverse transform or 3D map-camera terrain raymarch), already
    // clamped to the map half-extents. Always resolves in practice: a click past
    // the map edge clamps to the nearest edge rather than being rejected.
    auto const pick_world = [&](float px, float py) -> std::optional<unbound::Vec3d> {
        return renderer->pickSpawnWorld(px, py);
    };

    // Mouselook view state (third/first person). Mouselook views need a
    // mouselook-capable (3D) backend + a free-heading
    // session: local play is always free-heading and publishes its own
    // constraint (constraint_buffer); a host/client gets mouselook only when the
    // served session is unclamped (server_clamp = none). While active, the sim
    // runs UNCLAMPED and relative mouse mode steers the heading; leaving for
    // `side` re-clamps to the vertical plane through the ego's current position
    // along its current heading (the natural continuation of the free flight),
    // which becomes the new active_slice for every existing consumer (aim plane,
    // respawn flow, the backend's slice cameras).
    bool const local_play = net.mode == NetMode::k_local;
    // Presentation view state. `k_side` is the slice chase view (or the 2D
    // backend); `k_third` and `k_first` are the mouselook views (free heading,
    // relative mouse). A mouselook view is an int (app/view_cycle.hpp): 0 = first
    // person, 1..3 = third-person port. Z cycles first -> enabled ports -> first
    // and enters the last-used mouselook view from side; X flips side <-> that
    // last-used view. Every mouselook view shares the heading/pitch below, so
    // switching never snaps.
    auto const third_ports_enabled = [&] {
        return std::array<bool, unbound::app::k_third_person_port_count>{
            config.third_1_enabled, config.third_2_enabled, config.third_3_enabled};
    };
    auto const third_port_rig = [&](int port) {
        double const distance_m = port == 1   ? config.third_1_distance_m
                                  : port == 2 ? config.third_2_distance_m
                                              : config.third_3_distance_m;
        double const height_m = port == 1   ? config.third_1_height_m
                                : port == 2 ? config.third_2_height_m
                                            : config.third_3_height_m;
        double const side_m = port == 1   ? config.third_1_side_m
                              : port == 2 ? config.third_2_side_m
                                          : config.third_3_side_m;
        return unbound::ThirdPersonRig{distance_m * 1000.0, height_m * 1000.0, side_m * 1000.0};
    };
    auto const mouselook_view_mode = [](int mouselook_view_index) {
        return mouselook_view_index == 0 ? unbound::ViewMode::k_first : unbound::ViewMode::k_third;
    };
    unbound::ViewMode view_mode = unbound::ViewMode::k_side;
    int mouselook_view = 0;
    int last_mouselook_view =
        config.view_mode == "first" ? 0 : unbound::app::launchThirdPort(third_ports_enabled());
    int spectate_port = unbound::app::launchThirdPort(third_ports_enabled());
    double look_heading_yaw = 0.0;  // radians; seeded from the slice on entry
    double look_view_pitch = 0.0;   // radians, clamped per view_mode (mouselook_pitch.hpp)
    // FOV (render/fov.hpp): fov_state is the stepped base the player has dialled in, seeded from
    // and re-seeded whenever config.fov_deg itself changes (a menu edit or a config load moves
    // the rest value); fov_rest_seen is what "changed" is measured against. prev_action_levels
    // is fovCommandsFromLevels' edge-detection frame (app/fov_input.hpp) -- named distinctly from
    // KeyMapper's own internal edge state below, which this is independent of.
    unbound::render::FovControlState fov_state{static_cast<double>(config.fov_deg)};
    int fov_rest_seen = config.fov_deg;
    double look_fov_deg = static_cast<double>(config.fov_deg);
    auto const look_radians_per_pixel = [&config, &look_fov_deg] {
        double const base =
            unbound::app::mouseRadiansPerPixel(config.mouse_dpi, config.mouse_cm_per_360);
        if (!config.mouse_fov_scaling) return base;
        double const rest_deg = unbound::render::normalizeFovRange(
                                    config.fov_min_deg, config.fov_deg, config.fov_max_deg)
                                    .rest_deg;
        return base * unbound::app::fovSensitivityScale(look_fov_deg, rest_deg);
    };
    unbound::ActionLevels prev_action_levels{};
    // C (own path tube) and V (marker laser), each held or toggled; the
    // overlays come from app/preview_overlays.hpp's PreviewOverlayCache (its own rebuild rules).
    unbound::app::HoldOrToggle trajectory_preview_key;
    unbound::app::HoldOrToggle marker_laser_key;
    unbound::app::PreviewOverlayCache preview_cache;
    unbound::app::BallisticTiltCache ballistic_tilt_cache;
    std::uint64_t ballistic_tilt_epoch = 0;
    // Which camera is actually on screen: a following spectator's IS the
    // third/first-person one, whatever the (bodiless) ego's view_mode says.
    auto const active_view_mode = [&] {
        if (!spectate.following) return view_mode;
        return spectator_camera.followView() == unbound::ui::FollowView::k_first
                   ? unbound::ViewMode::k_first
                   : unbound::ViewMode::k_third;
    };

    // Whether the current session lets the client's view drive a free heading.
    // LOCAL play always may (the toggle publishes the constraint itself). A
    // listen-HOST knows its own served mode from config. A joining CLIENT learns
    // it from the server's announcement (SessionView::session, tracked below).
    bool const host_session_unclamped = !server_constraint.clamped();
    bool client_session_unclamped = false;  // updated each frame from the buffer
    auto const session_free_heading = [&] {
        if (local_play) return true;
        if (net.mode == NetMode::k_host) return host_session_unclamped;
        return client_session_unclamped;
    };

    // The respawn countdown this session actually uses: local play and a
    // listen-host own their config value directly (GameConfig::respawn_delay_s
    // is a k_server field, live-editable here the same way as before its
    // move); a joining CLIENT must use the server's announcement instead --
    // its own local config value is never authoritative for the match.
    double client_respawn_delay_s = config.respawn_delay_s;  // updated each frame from the buffer
    auto const session_respawn_delay_s = [&] {
        if (net.mode == NetMode::k_client) return client_respawn_delay_s;
        return config.respawn_delay_s;
    };
    // Same split as session_respawn_delay_s, for the spawn-reservation separation the picker
    // refuses against: a joining client must use the server's announced value, never its own
    // local config (a mismatched joiner would refuse/accept picks the host disagrees with).
    double client_reservation_distance_m = config.spawn_reservation_distance_m;
    auto const session_reservation_distance_mm = [&] {
        double const metres = net.mode == NetMode::k_client ? client_reservation_distance_m
                                                            : config.spawn_reservation_distance_m;
        return metres * 1000.0;
    };

    auto const publish_constraint = [&](unbound::MovementConstraint const& constraint) {
        // Local play and the listen-host own the clamp: the host re-clamps the
        // whole served session (announced to its joiner). A pure client never
        // publishes -- the server owns the session clamp there.
        if (!local_play && net.mode != NetMode::k_host) return;
        unbound::shell::issue(request_ids, frame_requests,
                              unbound::ConstraintRequest{0, constraint});
    };
    // Every transition into the map/spawn screen resets its zoom/pan to the whole-map fit --
    // opening the screen always starts fully zoomed out, never wherever a previous visit left it.
    auto const reset_map_view = [&] { renderer->resetMapView(); };
    // Enter a mouselook view (third/first) from side: seed the heading from the
    // slice so the free-heading sim starts moving exactly the way the clamped
    // one was, and hand the sim free heading. `target` (a mouselook view index)
    // becomes the remembered mouselook view.
    auto const enter_mouselook = [&](int target) {
        view_mode = mouselook_view_mode(target);
        mouselook_view = target;
        last_mouselook_view = target;
        look_heading_yaw = std::atan2(active_slice.direction.y, active_slice.direction.x);
        look_view_pitch = 0.0;
        publish_constraint(unbound::freeHeading());
    };
    // Third <-> first: same constraint, same shared look state, so this only
    // swaps which camera shows -- deliberately no re-seed and no snap. The two
    // views clamp pitch differently (first-person allows near-vertical, third
    // doesn't -- see mouselook_pitch.hpp), so a steep first-person pitch is
    // re-clamped here on the way into third; harmless no-op the other way.
    auto const switch_mouselook = [&](int target) {
        view_mode = mouselook_view_mode(target);
        mouselook_view = target;
        last_mouselook_view = target;
        look_view_pitch = unbound::app::clampMouselookPitch(look_view_pitch, view_mode);
    };
    // ISSUE 26-09-26-14 no_slice listen host swap failure and SessionInfo
    auto const leave_mouselook = [&] {
        view_mode = unbound::ViewMode::k_side;
        if (app_mode == unbound::AppMode::k_playing && !awaiting_respawn) {
            // Re-clamp to the vertical plane through the ego's current
            // position along its current heading. A dead/respawning ego keeps
            // the current slice instead (mid-respawn, active_slice already IS the
            // freshly picked one) -- last_ego_pos_mm would be the stale
            // pre-death position.
            active_slice = unbound::Slice{
                last_ego_pos_mm,
                unbound::Vec3d{std::cos(look_heading_yaw), std::sin(look_heading_yaw), 0.0}};
            renderer->onSliceChanged(active_slice);
        }
        publish_constraint(unbound::clampedTo(active_slice));
    };
    // Entering a mouselook view needs a free-heading session (a clamped one
    // locks the heading, so mouselook has nothing to steer) AND a mouselook-
    // capable backend or the ability to swap to one (Z from the 2D backend
    // swaps to 3D on the way in). Reports why a press was ignored and returns
    // true when the gate blocks it.
    auto const mouselook_blocked = [&] {
        if (!session_free_heading()) {
            std::printf(
                "[view] this session is clamped -- movement heading is locked, mouselook toggle "
                "ignored\n");
            return true;
        }
        if (!renderer->supportsMouselook() && !k_can_hot_swap) {
            std::printf("[view] this build has no 3D backend -- mouselook toggle ignored\n");
            return true;
        }
        return false;
    };

    // Publishes a team pick to the session (which routes it to the
    // authoritative server -- see TeamRequest). The funnel refuses a team this
    // mode has not got, so nothing the server would reject is ever published;
    // a switch away from the current team drops the body on both sides.
    auto const request_team = [&](std::uint8_t team) {
        if (!unbound::ui::pickTeam(&join_funnel, team)) return;
        unbound::shell::issue(request_ids, frame_requests,
                              unbound::TeamRequest{0, team, /*spectate=*/false});
    };
    auto const request_spectate = [&] {
        unbound::ui::pickWatch(&join_funnel);
        unbound::shell::issue(request_ids, frame_requests,
                              unbound::TeamRequest{0, 0, /*spectate=*/true});
    };
    // F5 / the "Auto (F5)" button: asks the server to pick the team that needs
    // a player. The funnel parks at the team step (auto_pending) until the
    // answer arrives on LocalPlayerView::server_team -- see adoptServerTeam,
    // polled every frame below.
    auto const request_auto_team = [&] {
        unbound::ui::requestAutoTeam(&join_funnel);
        unbound::shell::issue(request_ids, frame_requests,
                              unbound::TeamRequest{0, 0, /*spectate=*/false, /*auto_pick=*/true});
    };
    // The loadout step's confirmation: choosing a loadout IS the confirmation, so
    // the funnel advances on the same press/click that picks one (ignored
    // before a team is picked -- the order only runs one way). `loadout` is
    // whatever the caller already resolved (the saved config for the funnel/
    // map-panel path, or the loadout screen's own possibly-unsaved working
    // copy for its Select button/keys).
    // `index` is the 1..9 saved-loadout row `loadout` came from, or nullopt for a loadout with no
    // row of its own (the in-game editor's possibly-unsaved working copy reaches here with its
    // own row index instead, via drawLoadoutScreen's Select callback below) -- carried into
    // `pending_loadout_index` so the funnel panel highlights exactly the chosen row (two
    // identical saved loadouts must not both light up).
    // Whether the published local body waits for SPAWN NOW -- it holds until
    // release and its hold has not run out to 0 (a hold of 0, respawn_delay_s = 0, is a live
    // body whatever the flag says, exactly as the sim treats it).
    // ISSUE 26-09-30-03 Spawn-hold latch in menus and kill-cam test gaps
    auto const held_for_release = [&] {
        return view->local.has_body && view->local.state.spawn.hold_until_release &&
               view->local.state.live.vitals.spawn_hold_remaining_ns > 0 * unbound::ns;
    };
    // Set by a loadout pick while the body waits for SPAWN NOW: the frame re-spawns it held with
    // the new loadout (a new loadout on the spawn screen restarts the hold).
    bool loadout_repick_pending = false;
    // A key or click in play (or one that skipped the kill-cam)
    // asked for the held body's release before it was ready; it is released the moment it is.
    // Cleared once the body is no longer held or the shell leaves play (the spawn screen keeps
    // the kill-cam's own rule).
    bool spawn_release_latched = false;
    // Returns false (and changes nothing) when the team's suit rules refuse the loadout.
    auto const choose_loadout = [&](std::optional<int> index,
                                    unbound::Loadout const& loadout) -> bool {
        if (!unbound::ui::suitAllowedForTeam(loadout.suit, join_funnel.team.value_or(0))) {
            return false;
        }
        pending_loadout = loadout;
        pending_loadout_index = index;
        unbound::ui::confirmLoadout(&join_funnel);
        if (held_for_release()) loadout_repick_pending = true;
        return true;
    };
    // The amber "Loadout <name> selected" notice of the
    // last accepted saved-row pick, drawn and faded below the time-scale row.
    struct LoadoutNotice {
        std::string text;
        std::chrono::steady_clock::time_point shown_at;
    };
    std::optional<LoadoutNotice> loadout_notice;
    // Keys 1-9 / Keypad 1-9 / the map-screen panel: the i-th (1-based) SAVED config loadout. The
    // notice shows only when the pick took effect for the next spawn: the suit is allowed, a team
    // is picked and the player is not watching (confirmLoadout is a no-op otherwise).
    auto const choose_loadout_by_index = [&](int i) {
        if (choose_loadout(i, unbound::app::loadoutFromConfig(config, i)) &&
            join_funnel.team.has_value() && !join_funnel.watching) {
            loadout_notice = LoadoutNotice{
                unbound::app::loadoutSelectedText(unbound::app::loadoutName(config, i)),
                std::chrono::steady_clock::now()};
        }
    };

    // Chat input capture. Opening arms an empty field for `scope`; closing
    // always restores the mouse the same way the settings menu's close does.
    // send_chat_line publishes what was typed (nothing at all when it is
    // blank) -- the server sanitizes it and decides who receives it.
    auto const open_chat_input = [&](unbound::ChatScope scope) {
        chat_input_open = true;
        chat_scope = scope;
        chat_draft.fill('\0');
    };
    auto const close_chat_input = [&] {
        chat_input_open = false;
        chat_draft.fill('\0');
    };
    auto const send_chat_line = [&] {
        std::string_view const text(chat_draft.data(), std::strlen(chat_draft.data()));
        if (!text.empty()) {
            unbound::shell::issue(request_ids, frame_requests,
                                  unbound::ChatRequest{0, chat_scope, std::string(text)});
        }
        close_chat_input();
    };

    // Whose zones the picker paints and validates against: the team the funnel
    // has picked, else the one the server already has us on. ONE answer for the
    // colour on screen and the rule a click is judged by.
    auto const picking_team = [&] { return join_funnel.team.value_or(server_team); };

    // The client's own half of the spawn-refusal rule: a point outside every zone this team may
    // use, or within session_reservation_distance_mm() of a same-side reservation (the local
    // player's own excluded), is REFUSED here (no pick placed, no request sent) and latches the
    // prompt that says why. The server still relocates a stale or malformed request (selectSpawn)
    // -- that safety net is untouched; this is only the picker declining to send a pick it knows
    // is wrong.
    auto const accept_spawn_pick = [&](unbound::Vec3d const& point) {
        std::vector<unbound::SpawnPoint> reservations;
        reservations.reserve(view->spawn_markers->size());
        for (unbound::SpawnMarkerTag const& m : *view->spawn_markers) {
            if (m.agent_id == local_agent_id) continue;
            reservations.push_back(unbound::SpawnPoint{m.origin.x, m.origin.y, m.team_id});
        }
        std::vector<std::uint8_t> const zone_owners = view->match.zone_owners;
        spawn_pick_refused =
            unbound::spawnPickRefusal(map, picking_team(), zone_owners, point.x, point.y,
                                      reservations, session_reservation_distance_mm());
        return spawn_pick_refused == unbound::SpawnPickRefusal::k_none;
    };

    // Publishes a spawn at `point` facing `direction`: shared by every confirm (the click/drag
    // bird's-eye pick, the no-click "reuse the remembered spawn" confirm) and the held re-spawn a
    // death or K publishes. Remembers the spawn and issues the RespawnRequest
    // this frame -- there is no countdown to arm, the spawn hold is sim-side
    // (AgentLive::vitals.spawn_hold_remaining_ns); after a real spawn it holds until SPAWN NOW
    // (hold_until_release). In map-edit mode (bind_map, alive) the request is reserve_only: the
    // reservation/marker updates, the body is untouched, and the app returns to play. Returns
    // whether a (non-reserve) respawn was published; the caller decides the screen.
    auto const publish_respawn = [&](unbound::Vec3d const& point,
                                     unbound::Vec3d const& direction) -> bool {
        // The join funnel gates the body: a team and a loadout come first, and
        // a watcher asked for none at all. The server refuses such a spawn
        // anyway -- this is what keeps the screen honest about why.
        if (!unbound::ui::canRequestSpawn(join_funnel)) return false;
        // Also covers the no-click confirms (Enter, "Spawn Here" reusing the
        // remembered spawn), whose point can have gone stale since -- a team
        // switch, or a teammate reserving nearby, is enough.
        if (!accept_spawn_pick(point)) return false;
        remembered_spawn = unbound::Slice{point, direction};

        unbound::RespawnRequest respawn;
        respawn.direction = direction;
        respawn.initial_state =
            unbound::makeSpawnState(map, point.x, point.y, pending_loadout,
                                    unbound::spawnHoldFromDelay(session_respawn_delay_s()));
        respawn.loadout = pending_loadout;

        if (map_edit_mode) {
            // Non-destructive: update NEXT spawn/loadout only, ego untouched.
            respawn.reserve_only = true;
            unbound::shell::issue(request_ids, frame_requests, respawn);
            map_edit_mode = false;
            app_mode = unbound::AppMode::k_playing;
            return false;
        }
        respawn.hold_until_release =
            had_real_spawn && !tutorial_active &&
            respawn.initial_state.live.vitals.spawn_hold_remaining_ns > 0 * unbound::ns;

        // Local play: the slice is player-chosen. Networked: keep the shared
        // fixed slice (the host owns the world slice; the client inherits it
        // from snapshots).
        if (net.mode == NetMode::k_local) {
            active_slice = unbound::Slice{point, direction};
        }
        renderer->onSliceChanged(active_slice);
        respawn.slice = active_slice;
        unbound::shell::issue(request_ids, frame_requests, respawn);
        // Suppress the death re-trigger until this respawn's fresh (alive)
        // snapshot actually arrives -- see awaiting_respawn's declaration.
        awaiting_respawn = true;
        automatic_respawn_in_flight = false;

        renderer->clearTrails();
        if (view_mode != unbound::ViewMode::k_side) {
            // Fresh life in a mouselook view: re-seed the mouselook heading
            // from the direction just confirmed so the first frames face the
            // way the player picked/remembered.
            look_heading_yaw = std::atan2(direction.y, direction.x);
            look_view_pitch = 0.0;
        }
        return true;
    };
    // Confirms a spawn at `point` facing `direction` (publish_respawn) and returns to play.
    auto const confirm_respawn = [&](unbound::Vec3d const& point, unbound::Vec3d const& direction) {
        if (publish_respawn(point, direction)) app_mode = unbound::AppMode::k_playing;
    };

    // Opens the spawn screen (no body kept by an edit, no live pick) -- after a
    // death without a held re-spawn (land_after_death), for a bodiless funnel step, or by M while
    // dead. The death zoom-out (and a crater's waiting one)
    // ends, and a running nag is over.
    auto const open_spawn_screen = [&] {
        killcam_grace_until_ns.reset();
        death_zoom.reset();
        pending_crater_zoom.reset();
        spawn_exit_refused_at_ns.reset();
        have_live_pick = false;
        map_pan_active = false;
        map_edit_mode = false;
        app_mode = unbound::AppMode::k_birds_eye_select_spawn;
        reset_map_view();
    };
    // bind_map (M) from play: the only way to the spawn screen once a spot is locked in
    //. A live body that is not held stays as it is
    // (map_edit_mode, ui/join_flow.hpp's mapKeyReopen: a confirm there only re-picks the next spawn
    // and loadout); every other state -- dead, held in the capsule, a re-spawn in flight,
    // watching -- opens the screen as open_spawn_screen does.
    auto const open_map_screen = [&] {
        bool const alive = join_funnel.has_body && !held_for_release();
        open_spawn_screen();
        map_edit_mode = unbound::ui::mapKeyReopen(alive).preserve_body;
        spawn_screen_by_map_key = true;
    };
    // Where a death lands once its kill-cam is gone (or when none runs): the spawn screen only
    // when no body was published this frame or last frame and the death edge published no held
    // re-spawn (app::afterDeathView); otherwise play -- on the held re-spawn (no release
    // requested), or on the dead body whose death edge then lands on its own.
    auto const land_after_death = [&] {
        if (!(view->local.has_body || ego_had_body_last_frame) &&
            unbound::app::afterDeathView(death_respawn_published) ==
                unbound::app::AfterDeathView::k_spawn_screen) {
            open_spawn_screen();
            return;
        }
        killcam_grace_until_ns.reset();
        have_live_pick = false;
        map_pan_active = false;
        map_edit_mode = false;
        app_mode = unbound::AppMode::k_playing;
    };
    // Leaves the kill-cam `death_ns`: tells the session thread to go live and stops treating its
    // (possibly still published) view as active. A crater's zoom-out waiting for it is dropped
    // (only a replay that ends on its own hands over to the zoom).
    auto const dismiss_killcam = [&](std::int64_t death_ns) {
        unbound::shell::issue(request_ids, frame_requests,
                              unbound::KillCamRequest{0, unbound::KillCamRequestKind::k_skip});
        dismissed_killcam_death_ns = death_ns;
        pending_crater_zoom.reset();
    };
    // Leaves the kill-cam `death_ns` (dismiss_killcam) for where the death lands
    // (land_after_death).
    auto const skip_killcam = [&](std::int64_t death_ns) {
        dismiss_killcam(death_ns);
        land_after_death();
    };
    // SPAWN NOW: releases the held body through the session thread and returns to play at once,
    // leaving a kill-cam (`killcam_death_ns`), the death zoom-out or the spawn screen.
    auto const release_spawn = [&](std::optional<std::int64_t> killcam_death_ns) {
        unbound::shell::issue(request_ids, frame_requests, unbound::SpawnReleaseRequest{});
        if (killcam_death_ns.has_value()) dismissed_killcam_death_ns = killcam_death_ns;
        death_zoom.reset();
        pending_crater_zoom.reset();
        killcam_grace_until_ns.reset();
        have_live_pick = false;
        map_pan_active = false;
        map_edit_mode = false;
        app_mode = unbound::AppMode::k_playing;
    };
    // Leaves the kill-cam `death_ns` for play on the held body
    // (not the spawn screen) -- a key that skipped it also asked for the release, which waits for
    // the body to be ready (spawn_release_latched).
    auto const leave_killcam_for_held_play = [&](std::int64_t death_ns) {
        dismiss_killcam(death_ns);
        killcam_grace_until_ns.reset();
        have_live_pick = false;
        map_pan_active = false;
        map_edit_mode = false;
        app_mode = unbound::AppMode::k_playing;
    };
    // Tells the session thread the running kill-cam was interacted with (a camera key, the look
    // button or a HUD click it cannot see as a playback command).
    auto const interact_killcam = [&] {
        unbound::shell::issue(request_ids, frame_requests,
                              unbound::KillCamRequest{0, unbound::KillCamRequestKind::k_interact});
    };
    // Starts the death zoom-out from `start` at wall time
    // `now_ns`; the spectator camera flies free under it (no follow target, no follow HUD).
    auto const start_death_zoom = [&](unbound::CameraPose const& start, std::int64_t now_ns) {
        death_zoom = DeathZoom{start, now_ns, false};
        spectator_camera.freeFly();
        spectate = unbound::ui::SpectateState{};
    };
    // M or Escape on the spawn screen (`key`), at wall time `now_ns`: ui::spawnScreenExit decides
    // -- back to play (dead: the capsule, its hold untouched; alive: the body; watching: watch),
    // confirm the remembered spot, or refuse and nag.
    auto const exit_spawn_screen = [&](unbound::ui::SpawnScreenExitKey key, std::int64_t now_ns) {
        unbound::ui::SpawnScreenExitInputs const inputs{
            join_funnel.watching, unbound::ui::canRequestSpawn(join_funnel),
            remembered_spawn.has_value(), join_funnel.has_body && !held_for_release(),
            held_for_release() || automatic_respawn_in_flight};
        switch (unbound::ui::spawnScreenExit(inputs, key)) {
            case unbound::ui::SpawnScreenExit::k_return:
                spawn_exit_refused_at_ns.reset();
                have_live_pick = false;
                map_pan_active = false;
                map_edit_mode = false;
                app_mode = unbound::AppMode::k_playing;
                break;
            case unbound::ui::SpawnScreenExit::k_confirm:
                confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
                break;
            case unbound::ui::SpawnScreenExit::k_refuse:
                spawn_exit_refused_at_ns = now_ns;
                break;
        }
    };
    // Opens the settings menu, seeded from disk (bind_open_menu's opening half; also the funnel
    // panel's Settings button).
    auto const open_settings_menu = [&] {
        config_menu.open = true;
        unbound::app::openConfigMenu(&config_menu, config_dir);
    };

    // Set by the X/Z handlers, consumed at the TOP of the frame loop (never
    // mid-frame): a request to swap the render backend on the live window. The
    // swap reads the current render3d to know the direction.
    bool pending_backend_swap = false;
    // Set when a 2D -> 3D swap failed, so a no-slice session's per-frame mouselook enforcement
    // does not retry the swap every frame; cleared whenever the
    // session stops forcing mouselook (a different session or a policy change), so the next
    // no-slice session tries the swap afresh.
    bool mouselook_swap_failed = false;
    // Set by an SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED event whose size differs from
    // window_width/window_height (e.g. the compositor settled on a different size than
    // requested), consumed at the TOP of the next frame alongside pending_backend_swap. F11/
    // Alt+Enter and a config-menu edit need no flag of their own: they write straight into
    // config.window_mode, and the same top-of-frame block re-applies whenever that token no
    // longer matches local_window_mode_token below.
    bool pending_window_mode_apply = false;
    // view_mode = third/first at launch, validated at the same gates as the
    // live toggles. A joining client may not know the session's clamp yet (the
    // announcement arrives shortly after connecting); it stays in side view and
    // the player presses the toggle once connected.
    if (config.view_mode == "third" || config.view_mode == "first") {
        int const target = last_mouselook_view;
        if (!renderer->supportsMouselook()) {
            std::printf("[view] view_mode = %s needs render_mode = 3d -- staying in side view\n",
                        config.view_mode.c_str());
        } else if (!session_free_heading()) {
            std::printf(
                "[view] view_mode = %s needs a free-heading session -- staying in side view\n",
                config.view_mode.c_str());
        } else {
            enter_mouselook(target);
        }
    }

    unbound::shell::ShellSession shell_session;
    shell_session.local_play = local_play;
    shell_session.replay_mode = replay_mode;
    shell_session.tutorial_active = tutorial_active;
    shell_session.killcam_possible = killcam_possible;
    shell_session.host_session_unclamped = host_session_unclamped;
    shell_session.replay_start_ns = replay_start_ns;
    shell_session.replay_end_ns = replay_end_ns;
    shell_session.free_camera_start_pose = k_free_camera_start_pose;

    bool running = true;
    while (running) {
        auto const frame_start = std::chrono::steady_clock::now();
        std::int64_t const now_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start - start_time).count();

        // The one published game-state value everything below reads from --
        // read once, at the very top, so every read this frame (world, roster, stats, match,
        // chat, session info, ping, timing, hit, tutorial) agrees.
        view = session_view_buffer.readShared();
        // Whether a kill-cam is on screen this frame -- the thread's published one,
        // unless the shell already left it (skip or SPAWN NOW; cleared again the moment either
        // happens below, so later events this frame see it gone).
        bool killcam_on =
            view->killcam.active && dismissed_killcam_death_ns != view->killcam.death_time_ns;
        // M wins. A kill-cam that starts while the spawn screen
        // M opened is on screen (one queued during the death's grace) is dropped, never shown.
        if (app_mode != unbound::AppMode::k_birds_eye_select_spawn) spawn_screen_by_map_key = false;
        if (killcam_on && spawn_screen_by_map_key && !shown_killcam_death_ns.has_value()) {
            dismiss_killcam(view->killcam.death_time_ns);
            killcam_on = false;
        }
        // Whether the local body waits for SPAWN NOW (its hold counting down, or run out): the
        // button (or its countdown) shows.
        bool const spawn_button_shown = held_for_release();
        // Whether a re-spawn waits for the player -- held for
        // release, or the automatic held re-spawn a death published still on its way. A key that
        // asks for the release then latches it until the body is ready.
        bool const body_waiting = spawn_button_shown || automatic_respawn_in_flight;
        // Whether the after-death view (kill-cam or zoom-out) has been on screen long enough to
        // be left by anything but K and M.
        std::int64_t const killcam_skip_delay_ns = unbound::toNanos(
            unbound::app::killCamSkipDelay(unbound::spawnHoldFromDelay(session_respawn_delay_s())));
        bool const killcam_skip_allowed =
            killcam_skip_delay_ns <= 0 || (killcam_shown_at_ns.has_value() &&
                                           now_ns - *killcam_shown_at_ns >= killcam_skip_delay_ns);

        // Tutorial mode owns the whole shell: no map screen, no join funnel, no spawn
        // dialogs -- the ego is always "playing".
        if (tutorial_active) app_mode = unbound::AppMode::k_playing;

        // Render-backend hot swap (requested last frame by X/Z). Runs HERE, at
        // the top of the frame before beginFrame -- destroying the old backend
        // cycles its ImGui platform/renderer backends while the shared ImGui
        // context survives, so it must never happen mid-frame. Presentation
        // only: the sim threads and every render buffer are untouched, so bots
        // keep moving through a swap. Compiled dead in a single-backend build
        // (pending_backend_swap is never set then -- see the X/Z handlers).
        if (pending_backend_swap) {
            pending_backend_swap = false;
            bool const want_3d = !render3d;
            // Drop the old backend first: its dtor waits for GPU idle (3D) or
            // destroys the SDL_Renderer (2D) and shuts down its ImGui backend.
            renderer.reset();
            try {
                renderer = make_renderer(want_3d);
            } catch (std::exception const& e) {
                std::printf("[render] %s init failed on swap: %s -- reverting\n",
                            want_3d ? "3D" : "2D", e.what());
                renderer = nullptr;
            }
            if (renderer != nullptr) {
                render3d = want_3d;
                if (!render3d) {
                    // 2D has no mouselook/fly/follow camera: force the side view
                    // (which re-clamps the local sim onto the slice) and drop
                    // fly + spectator follow.
                    fly_active = false;
                    spectate = unbound::ui::SpectateState{};
                    spectator_camera.freeFly();
                    leave_mouselook();
                }
                std::printf("[render] swapped to %s backend\n", render3d ? "3D" : "2D");
            } else {
                // Re-stand the previous backend and undo any pending mouselook
                // entry rather than crashing on a device-loss swap.
                renderer = make_renderer(render3d);
                if (want_3d && !mouselook_swap_failed && !view->session.slice_view_allowed) {
                    std::printf(
                        "[view] no 3D backend -- this session's no-slice policy can't be "
                        "honoured\n");
                }
                if (want_3d) mouselook_swap_failed = true;
                fly_active = false;
                leave_mouselook();
            }
            applied_relative_mouse.reset();
        }

        // Window-mode change: F11/Alt+Enter (below) and a config-menu edit both write straight
        // into config.window_mode, so a diff against local_window_mode_token catches either one
        // here, alongside pending_window_mode_apply (an out-of-band SDL_EVENT_WINDOW_PIXEL_SIZE_
        // CHANGED resync). Runs HERE for the same reason the backend swap above does: destroying
        // and rebuilding the renderer must never happen mid-frame.
        if (pending_window_mode_apply || config.window_mode != local_window_mode_token) {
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
                // Contract: "any SDL failure: log, fall back to windowed, never
                // abort" -- applies here too (a renderer init failure after the window itself
                // already changed shape is exactly the case that contract exists for). Put the
                // WINDOW back to a known-good windowed state first (updating the ints/config from
                // what it actually applied, same as every other applyWindowMode call site), then
                // retry inside its OWN guard so a second failure still can't escape the frame loop
                // as an uncaught exception.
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
                    // Every later use of `renderer` this frame and every frame after
                    // (supportsMouselook, aimWorldPosition, beginFrame, drawFrame, ...) is
                    // unguarded, so a null renderer here can't be left standing: quit cleanly
                    // instead. `continue` skips straight to the loop condition -- nothing between
                    // here and there touches `renderer` -- so `running = false` takes effect with
                    // no null dereference, and the post-loop cleanup below already tolerates a
                    // null renderer (renderer.reset() on an already-null unique_ptr is a no-op).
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
            if (unbound::isProtectedConfigName(graphics_name)) {
                std::printf("[window] mode not saved: the default config is read-only\n");
            } else {
                // ISSUE 26-09-20-17 Config save writes more than intended
                unbound::app::saveConfigDomain(config_dir, unbound::ConfigSection::k_graphics,
                                               graphics_name, config);
            }
            std::printf("[window] mode = %s (%dx%d)\n", config.window_mode.c_str(), window_width,
                        window_height);
        }

        // Latest server-announced session info (networked client): the view
        // gate reads the clamp below (a clamped session keeps the toggles
        // blocked), and confirm_respawn reads the shared countdown.
        {
            unbound::SessionInfo const& announced = view->session;
            client_session_unclamped = announced.unclamped;
            client_respawn_delay_s = announced.respawn_delay_s;
            client_reservation_distance_m = announced.spawn_reservation_distance_m;
            // Local play and a listen-host publish this too (a /map), not just
            // a joining client -- the reload/picker-drop below is generic across all three roles.
            bool map_changed = false;
            if (!replay_mode && !announced.map_name.empty() &&
                announced.map_name != current_map_name) {
                try {
                    std::string const new_path =
                        unbound::platform::resolveRuntimePath(announced.map_name);
                    map = unbound::loadMap(new_path);
                    overview_terrain = unbound::buildOverviewTerrain(
                        map, unbound::k_overview_terrain_cells, unbound::k_overview_terrain_cells);
                    overview_structures = unbound::buildOverviewStructures(map);
                    flag_stands = flagStandObjectives(map);
                    map_max_terrain_mm = unbound::app::maxTerrainHeightMm(map);
                    current_map_name = announced.map_name;
                    renderer.reset();
                    renderer = make_renderer(render3d);
                    applied_relative_mouse.reset();
                    map_changed = true;
                    // Like a fresh join: the next spawn is a first spawn again.
                    had_real_spawn = false;
                    killcam_grace_until_ns.reset();
                    std::printf("[session] switched to server map '%s'\n",
                                announced.map_name.c_str());
                } catch (std::exception const& e) {
                    std::printf("[session] failed to load server map '%s': %s\n",
                                announced.map_name.c_str(), e.what());
                }
            }
            if (app_mode == unbound::AppMode::k_connecting && !announced.map_name.empty()) {
                app_mode = unbound::AppMode::k_birds_eye_select_spawn;
                map_pan_active = false;
                reset_map_view();
            } else if (map_changed && app_mode == unbound::AppMode::k_playing) {
                // A server-administered map change: every body is gone (GameServer::resetWorld /
                // GameHost::changeMap), so the player lands back on the spawn picker exactly like
                // a fresh join, on the new map.
                app_mode = unbound::AppMode::k_birds_eye_select_spawn;
                map_pan_active = false;
                reset_map_view();
            }
        }

        // A networked, unclamped session whose server forbids the slice
        // view keeps the player in a mouselook view (the X handler below is gated on the same
        // predicate). A spectator never sits in k_side, so it is left alone.
        unbound::app::ViewPolicyInputs const view_policy{!local_play, !session_free_heading(),
                                                         view->session.slice_view_allowed};
        if (!unbound::app::forcesMouselook(view_policy)) mouselook_swap_failed = false;
        if (unbound::app::forcesMouselook(view_policy) && view_mode == unbound::ViewMode::k_side &&
            !spectating && !pending_backend_swap) {
            if (renderer->supportsMouselook()) {
                enter_mouselook(last_mouselook_view);
            } else if (k_can_hot_swap && !mouselook_swap_failed) {
                pending_backend_swap = true;
                enter_mouselook(last_mouselook_view);
            }
        }

        // The picker shapes itself to the SERVER's team count (k_match_state,
        // SessionView::team_count), never to local config: a pick the
        // mode turns out not to have sends the player back to the team step.
        if (view->local.mode_changes != seen_mode_changes) {
            seen_mode_changes = view->local.mode_changes;
            unbound::ui::resetFunnelForMode(&join_funnel, view->team_count);
            had_real_spawn = false;
        }
        unbound::ui::syncTeamCount(&join_funnel, view->team_count);

        // Spectator camera key presses and clicks, consumed once this frame's agent snapshot has
        // been read (the target list is what they act on).
        std::vector<SpectatorCommand> spectator_commands;
        std::optional<std::pair<float, float>> spectator_click;
        std::optional<std::pair<float, float>> spectator_hud_press;

        // Accumulated from this frame's SDL_EVENT_MOUSE_WHEEL events, consumed once by
        // sampleActions below and reset next frame -- see input/bindings.hpp's WheelNotches.
        unbound::WheelNotches wheel_notches;
        // Set by the wheel handler below when a notch in first person steps the FOV instead of
        // reaching the renderer (render/fov.hpp); ORed into this frame's FovCommands after
        // `levels` is sampled.
        bool wheel_fov_step_in = false;
        bool wheel_fov_step_out = false;

        // This frame's tutorial checklist/prompt/gates, read once so the
        // event loop's X/Z gates and this frame's panel draw agree. Default-constructed
        // (inactive) outside a tutorial session.
        unbound::ui::TutorialView const tutorial_view =
            view->tutorial.value_or(unbound::ui::TutorialView{});

        // The tutorial's shell-side one-shot latches: the name dialog's confirm and the popup's
        // dismiss from the previous frame's draw (consumed once here), the key walkthrough's
        // open/finish latch, and the completion write.
        {
            std::int64_t const now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                            std::chrono::steady_clock::now() - start_time)
                                            .count();
            unbound::app::ShellEvents const shell_events{
                tutorial_name_confirmed,
                tutorial_popup_dismissed,
                key_picker.stage == unbound::app::KeyPickerStage::k_done,
                !render3d                                ? unbound::app::TutorialViewKind::k_side_2d
                : view_mode == unbound::ViewMode::k_side ? unbound::app::TutorialViewKind::k_side_3d
                : view_mode == unbound::ViewMode::k_third ? unbound::app::TutorialViewKind::k_third
                                                          : unbound::app::TutorialViewKind::k_first,
                tutorial_key_names,
                now_ns};
            tutorial_name_confirmed.reset();
            tutorial_popup_dismissed = false;
            unbound::app::TutorialShellActions const actions =
                tutorial_shell.update(*view, shell_events);
            if (actions.install_player_config.has_value()) {
                unbound::app::NameDialogResult const& chosen = *actions.install_player_config;
                unbound::GameConfig fresh = unbound::loadGameConfigNamedSet(config_dir, "default");
                fresh.player_name = chosen.name;
                fresh.player_color_r = chosen.suit_rgb[0];
                fresh.player_color_g = chosen.suit_rgb[1];
                fresh.player_color_b = chosen.suit_rgb[2];
                fresh.effect_color_r = chosen.effect_rgb[0];
                fresh.effect_color_g = chosen.effect_rgb[1];
                fresh.effect_color_b = chosen.effect_rgb[2];
                fresh.player_uid = unbound::generatePlayerUid();
                std::string const slug = unbound::uniqueConfigName(
                    config_dir, unbound::configNameFromPlayerName(chosen.name));
                if (unbound::installPlayerConfig(config_dir, slug, fresh)) {
                    tutorial_config_name = slug;
                    std::printf("[tutorial] config '%s' is now active\n", slug.c_str());
                } else {
                    std::printf("[tutorial] could not write config '%s' -- this session only\n",
                                slug.c_str());
                }
                config = fresh;
                apply_bindings();
            }
            if (actions.open_key_picker) {
                unbound::app::keyPickerBegin(&key_picker);
            }
            if (actions.save_keys) {
                apply_bindings();
                if (tutorial_config_name.has_value()) {
                    unbound::app::saveConfigDomain(config_dir, unbound::ConfigSection::k_input,
                                                   *tutorial_config_name, config);
                    std::printf("[tutorial] keys saved into config '%s'\n",
                                tutorial_config_name->c_str());
                } else {
                    std::printf(
                        "[tutorial] no config of your own -- keys apply for this session "
                        "only\n");
                }
            }
            if (actions.write_completion) {
                config.tutorial_completed = 1;
                if (tutorial_config_name.has_value()) {
                    unbound::app::saveConfigDomain(config_dir, unbound::ConfigSection::k_player,
                                                   *tutorial_config_name, config);
                }
                std::printf("[tutorial] complete -- free play unlocked\n");
            }
        }

        // The named key sets classifyKillCamInput knows this frame (the free-fly
        // keys count as camera keys only while the spectator camera flies free), and where the
        // SPAWN NOW button sits on this frame's display.
        unbound::app::KillCamBindings killcam_bindings;
        // The same sets for requestsSpawnRelease in play: the
        // spectator (bind_spec_*) and free-fly keys are kill-cam/spectator controls only while a
        // kill-cam runs or the player spectates, so in play they request the release like any key;
        // only the view keys stay out.
        unbound::app::KillCamBindings play_release_bindings;
        {
            auto const add_keys = [](std::vector<int>* out,
                                     unbound::shell::ResolvedKey const& binding) {
                for (unbound::shell::KeyCode const key : binding.keys) {
                    if (key != unbound::shell::k_key_unknown) out->push_back(static_cast<int>(key));
                }
            };
            for (auto const* keys : {&shell_bindings.time_faster, &shell_bindings.time_slower,
                                     &shell_bindings.time_reset, &shell_bindings.time_pause,
                                     &shell_bindings.replay_back, &shell_bindings.replay_forward,
                                     &shell_bindings.replay_start, &shell_bindings.replay_end}) {
                add_keys(&killcam_bindings.playback, *keys);
            }
            for (auto const* keys :
                 {&shell_bindings.spec_next_team_1, &shell_bindings.spec_next_team_2,
                  &shell_bindings.spec_prev_team_1, &shell_bindings.spec_prev_team_2,
                  &shell_bindings.spec_top_view, &shell_bindings.spec_first_person,
                  &shell_bindings.spec_third_person, &shell_bindings.spec_freelook,
                  &shell_bindings.spec_toggle_free, &shell_bindings.spec_next,
                  &shell_bindings.toggle_view, &shell_bindings.view_first,
                  &shell_bindings.view_third_1, &shell_bindings.view_third_2,
                  &shell_bindings.view_third_3}) {
                add_keys(&killcam_bindings.camera, *keys);
            }
            if (spectator_camera.mode() == unbound::ui::SpectatorMode::k_free_fly) {
                for (SDL_Scancode const key : k_fly_keys) {
                    killcam_bindings.camera.push_back(static_cast<int>(key));
                }
            }
            add_keys(&killcam_bindings.screenshot, shell_bindings.screenshot);
            add_keys(&play_release_bindings.playback, shell_bindings.time_faster);
            for (auto const* keys : {&shell_bindings.time_slower, &shell_bindings.time_reset,
                                     &shell_bindings.time_pause, &shell_bindings.replay_back,
                                     &shell_bindings.replay_forward, &shell_bindings.replay_start,
                                     &shell_bindings.replay_end}) {
                add_keys(&play_release_bindings.playback, *keys);
            }
            for (auto const* keys : {&shell_bindings.toggle_view, &shell_bindings.view_first,
                                     &shell_bindings.view_third_1, &shell_bindings.view_third_2,
                                     &shell_bindings.view_third_3}) {
                add_keys(&play_release_bindings.camera, *keys);
            }
            add_keys(&play_release_bindings.screenshot, shell_bindings.screenshot);
            // ISSUE 26-10-01-17 Respawn flow: tautological smoke half, untested main.cpp wiring,
            killcam_bindings.screens.push_back(static_cast<int>(unbound::shell::k_key_escape));
            for (auto const* keys : {&shell_bindings.open_menu, &shell_bindings.loadout_screen,
                                     &shell_bindings.chat, &shell_bindings.chat_team}) {
                add_keys(&killcam_bindings.screens, *keys);
            }
            add_keys(&killcam_bindings.respawn, shell_bindings.respawn);
            add_keys(&killcam_bindings.map, shell_bindings.map);
            // ISSUE 26-08-03-03 Make every key configurable via the descriptor table
            killcam_bindings.window_mode.push_back(static_cast<int>(unbound::shell::k_key_f11));
            killcam_bindings.window_mode_with_alt.push_back(
                static_cast<int>(unbound::shell::k_key_return));
            play_release_bindings.window_mode = killcam_bindings.window_mode;
            play_release_bindings.window_mode_with_alt = killcam_bindings.window_mode_with_alt;
            play_release_bindings.screens = killcam_bindings.screens;
            play_release_bindings.respawn = killcam_bindings.respawn;
            play_release_bindings.map = killcam_bindings.map;
        }
        unbound::app::ScreenRect const spawn_button_rect =
            unbound::app::spawnButtonRect(static_cast<int>(ImGui::GetIO().DisplaySize.x),
                                          static_cast<int>(ImGui::GetIO().DisplaySize.y));
        // One key or mouse event as the kill-cam rules see it (nullopt for any other event).
        auto const killcam_input_event = [](unbound::shell::ShellEvent const& e)
            -> std::optional<unbound::app::KillCamInputEvent> {
            if (auto const* key = std::get_if<unbound::shell::KeyEvent>(&e)) {
                return unbound::app::KillCamInputEvent{
                    key->down ? unbound::app::KillCamInputKind::k_key_down
                              : unbound::app::KillCamInputKind::k_key_up,
                    static_cast<int>(key->key), key->repeat,
                    (key->mods & unbound::shell::k_mod_alt) != 0,
                    unbound::app::KillCamMouseButton::k_none};
            }
            if (auto const* button = std::get_if<unbound::shell::MouseButtonEvent>(&e)) {
                unbound::app::KillCamMouseButton const kind =
                    button->button == unbound::shell::k_button_left
                        ? unbound::app::KillCamMouseButton::k_left
                    : button->button == unbound::shell::k_button_right
                        ? unbound::app::KillCamMouseButton::k_right
                    : button->button == unbound::shell::k_button_middle
                        ? unbound::app::KillCamMouseButton::k_middle
                        : unbound::app::KillCamMouseButton::k_other;
                return unbound::app::KillCamInputEvent{
                    button->down ? unbound::app::KillCamInputKind::k_mouse_down
                                 : unbound::app::KillCamInputKind::k_mouse_up,
                    0, false, false, kind};
            }
            if (std::holds_alternative<unbound::shell::MouseMotionEvent>(e)) {
                return unbound::app::KillCamInputEvent{unbound::app::KillCamInputKind::k_motion, 0,
                                                       false, false,
                                                       unbound::app::KillCamMouseButton::k_none};
            }
            if (std::holds_alternative<unbound::shell::MouseWheelEvent>(e)) {
                return unbound::app::KillCamInputEvent{unbound::app::KillCamInputKind::k_wheel, 0,
                                                       false, false,
                                                       unbound::app::KillCamMouseButton::k_none};
            }
            return std::nullopt;
        };
        // Leaves the after-death view on screen -- the kill-cam (skip_killcam) or the death
        // zoom-out -- for where the death lands (land_after_death).
        auto const skip_after_death_view = [&] {
            if (killcam_on) {
                skip_killcam(view->killcam.death_time_ns);
                killcam_on = false;
                return;
            }
            death_zoom.reset();
            land_after_death();
        };

        unbound::shell::PanelFlags pump_panels;
        pump_panels.settings_open = config_menu.open;
        pump_panels.settings_capturing = config_menu.capturing.has_value();
        pump_panels.loadout_screen_open = loadout_screen.open;
        pump_panels.key_walkthrough_capturing = unbound::app::keyPickerCapturing(key_picker);
        pump_panels.key_walkthrough_open = unbound::app::keyPickerOpen(key_picker);
        pump_panels.tutorial_dialog_open = tutorial_shell.dialogOpen();
        unbound::app::FramePump frame_pump = unbound::app::pumpFrame(
            now_ns, pump_panels, render3d, renderer->supportsMouselook(), pick_world);
        unbound::shell::FrameInputs& frame = frame_pump.inputs;
        frame.view = view;
        frame.config = &config;
        frame.bindings = &shell_bindings;
        frame.input_bindings = &bindings;
        frame.session = &shell_session;
        bool chat_opened_this_frame = false;
        for (std::size_t event_index = 0; event_index < frame.events.size(); ++event_index) {
            SDL_Event& raw_event = frame_pump.raw[event_index];
            unbound::shell::ShellEvent const& event = frame.events[event_index];
            auto const* const key_event = std::get_if<unbound::shell::KeyEvent>(&event);
            auto const* const button_event = std::get_if<unbound::shell::MouseButtonEvent>(&event);
            auto const* const motion_event = std::get_if<unbound::shell::MouseMotionEvent>(&event);
            auto const* const wheel_event = std::get_if<unbound::shell::MouseWheelEvent>(&event);
            auto const* const pixel_event = std::get_if<unbound::shell::PixelSizeEvent>(&event);
            bool const key_down = key_event != nullptr && key_event->down;
            bool const key_up = key_event != nullptr && !key_event->down;
            bool const button_down = button_event != nullptr && button_event->down;
            bool const button_up = button_event != nullptr && !button_event->down;
            bool const text_input = std::holds_alternative<unbound::shell::TextInputEvent>(event);
            // The keypress that OPENS the chat field also produces a text event
            // for that same key: drop it before ImGui sees it, or the field
            // starts out holding the bind's own letter.
            if (chat_opened_this_frame && text_input) continue;
            ImGui_ImplSDL3_ProcessEvent(&raw_event);
            if (std::holds_alternative<unbound::shell::QuitEvent>(event)) {
                running = false;
            }
            // The key walkthrough owns the keyboard while capturing: a consumed event never
            // reaches the game's own handlers below, and neither does any other key/mouse-down
            // event while it is waiting (so a stray press cannot leak through as, say, a
            // config-menu toggle).
            if (unbound::app::keyPickerCapturing(key_picker) &&
                unbound::app::feedKeyPickerEvent(&key_picker, &config, raw_event)) {
                continue;
            }
            if (unbound::app::keyPickerCapturing(key_picker)) continue;
            // The chat field owns the keyboard while open: ImGui above has
            // already had the event, and nothing further in this loop may see
            // it -- so no keystroke leaks into gameplay input, and Escape
            // cancels the line instead of toggling the settings menu.
            if (chat_input_open && (key_down || key_up || text_input || button_down)) {
                if (key_down && key_event->key == unbound::shell::k_key_escape) {
                    close_chat_input();  // cancelled: nothing is sent
                }
                continue;
            }
            // A tutorial dialog (the name dialog or a teaching popup) owns the keyboard and mouse
            // the same way: ImGui above has had the event, nothing further may see it.
            // Escape is not swallowed: it reaches the menu as without the dialog.
            if (tutorial_shell.dialogOpen() &&
                !(key_down && key_event->key == unbound::shell::k_key_escape) &&
                (key_down || key_up || text_input || button_down)) {
                continue;
            }
            // bind_chat / bind_chat_team open that field (all-chat and
            // team-chat share one input, differing only in scope).
            bool const chat_key_down =
                key_down && (unbound::shell::matches(shell_bindings.chat, key_event->key) ||
                             unbound::shell::matches(shell_bindings.chat_team, key_event->key));
            if (!replay_mode && !unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && chat_key_down) {
                // During a kill-cam or the death zoom-out, chat is a screen key: only a press the
                // classifier lets skip leaves the view (land_after_death) and then opens chat; a
                // gated press or a repeat is swallowed.
                if (killcam_on || death_zoom.has_value()) {
                    std::optional<unbound::app::KillCamInputEvent> const chat_event =
                        killcam_input_event(event);
                    if (!chat_event.has_value() ||
                        unbound::app::classifyKillCamInput(
                            *chat_event, killcam_bindings, view->local.spawn_release_ready,
                            /*over_hud_action=*/false, /*over_spawn_button=*/false, body_waiting,
                            killcam_skip_allowed) != unbound::app::KillCamInput::k_skip) {
                        continue;
                    }
                    skip_after_death_view();
                }
                open_chat_input(unbound::shell::matches(shell_bindings.chat_team, key_event->key)
                                    ? unbound::ChatScope::k_team
                                    : unbound::ChatScope::k_all);
                chat_opened_this_frame = true;
                continue;
            }
            // An in-progress keybind capture (config menu) eats the very next
            // key/mouse-button press instead of it reaching gameplay/menu
            // toggling -- Escape cancels the capture rather than closing the
            // menu (see feedConfigMenuEvent).
            if (config_menu.capturing.has_value() &&
                (key_down || button_down || wheel_event != nullptr)) {
                if (unbound::app::feedConfigMenuEvent(&config_menu, &config, raw_event))
                    apply_bindings();
                continue;
            }
            // While a kill-cam or the death zoom-out runs (and no menu owns input),
            // every key and mouse event is classified first. A skip leaves for where the death
            // lands (land_after_death) and SPAWN NOW releases the held body -- both consume the
            // event, except a screen key or K, which then does its own job below; M leaves the
            // view for the spawn screen; an interaction tells
            // the thread and then acts as it would for a spectator in a kill-cam, and does
            // nothing in the zoom-out; a press the skip gate held back and a repeat of a screen
            // key, K or M are swallowed; anything else passes through untouched.
            if ((killcam_on || death_zoom.has_value()) && !config_menu.open &&
                !loadout_screen.open && !chat_key_down) {
                std::optional<unbound::app::KillCamInputEvent> const input_event =
                    killcam_input_event(event);
                bool over_hud_action = false;
                bool over_spawn_button = false;
                if (button_down && button_event->button == unbound::shell::k_button_left) {
                    over_spawn_button = spawn_button_shown &&
                                        unbound::app::rectContains(
                                            spawn_button_rect, button_event->x, button_event->y);
                    unbound::HudState hit_state;
                    hit_state.spectator_rows = &spectator_rows;
                    hit_state.playback =
                        view->replay_playback.active ? &view->replay_playback : nullptr;
                    ImVec2 const display_size = ImGui::GetIO().DisplaySize;
                    over_hud_action = unbound::render::spectatorHudHit(
                                          spectator_hud_layout, hit_state,
                                          std::max(1, static_cast<int>(display_size.x)),
                                          std::max(1, static_cast<int>(display_size.y)),
                                          button_event->x, button_event->y)
                                          .has_value();
                }
                if (input_event.has_value()) {
                    std::int64_t const killcam_death_ns = view->killcam.death_time_ns;
                    std::optional<std::int64_t> const shown_killcam =
                        killcam_on ? std::optional<std::int64_t>(killcam_death_ns) : std::nullopt;
                    bool const key_down =
                        input_event->kind == unbound::app::KillCamInputKind::k_key_down;
                    auto const bound_to = [&](std::vector<int> const& keys) {
                        return key_down &&
                               std::ranges::find(keys, input_event->scancode) != keys.end();
                    };
                    switch (unbound::app::classifyKillCamInput(
                        *input_event, killcam_bindings, view->local.spawn_release_ready,
                        over_hud_action, over_spawn_button, body_waiting, killcam_skip_allowed)) {
                        case unbound::app::KillCamInput::k_skip:
                            if (bound_to(killcam_bindings.map)) {
                                if (killcam_on) dismiss_killcam(killcam_death_ns);
                                killcam_on = false;
                                open_spawn_screen();
                                spawn_screen_by_map_key = true;
                                continue;
                            }
                            skip_after_death_view();
                            // A screen key or K that left the view then does its own job below,
                            // as in play.
                            if (bound_to(killcam_bindings.screens) ||
                                bound_to(killcam_bindings.respawn)) {
                                break;
                            }
                            continue;
                        case unbound::app::KillCamInput::k_skip_and_release:
                            if (view->local.spawn_release_ready) {
                                release_spawn(shown_killcam);
                            } else {
                                if (killcam_on) {
                                    leave_killcam_for_held_play(killcam_death_ns);
                                } else {
                                    death_zoom.reset();
                                    app_mode = unbound::AppMode::k_playing;
                                }
                                spawn_release_latched = true;
                            }
                            killcam_on = false;
                            continue;
                        case unbound::app::KillCamInput::k_spawn_now:
                            release_spawn(shown_killcam);
                            killcam_on = false;
                            continue;
                        case unbound::app::KillCamInput::k_interact:
                            if (!killcam_on) continue;
                            interact_killcam();
                            break;
                        case unbound::app::KillCamInput::k_ignore:
                            break;
                        case unbound::app::KillCamInput::k_gated:
                            continue;
                    }
                    // Any repeat of a screen key, K or M is swallowed here so no in-play handler
                    // below (Escape menu, K, M, N) acts under the running view.
                    if (input_event->repeat &&
                        (bound_to(killcam_bindings.screens) || bound_to(killcam_bindings.respawn) ||
                         bound_to(killcam_bindings.map))) {
                        continue;
                    }
                }
            }
            // SPAWN NOW outside a kill-cam: on the spawn screen and in play while
            // the body waits for it. On the spawn screen Enter (no Alt) releases once ready and is
            // swallowed before (so it never re-confirms the remembered spot under a held body); a
            // click on the ready button releases. In play every key
            // or click that is not a kill-cam control, a screen key or M
            // (app::requestsSpawnRelease; K included) asks for the release, and one before the
            // body is ready is latched; those keys still act as they would.
            if (!killcam_on && !death_zoom.has_value() && spawn_button_shown &&
                !unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open) {
                bool const in_play = app_mode == unbound::AppMode::k_playing;
                if (!in_play && key_down && (key_event->mods & unbound::shell::k_mod_alt) == 0 &&
                    key_event->key == unbound::shell::k_key_return) {
                    if (!key_event->repeat && view->local.spawn_release_ready) {
                        release_spawn(std::nullopt);
                    }
                    continue;
                }
                if (button_down && button_event->button == unbound::shell::k_button_left &&
                    view->local.spawn_release_ready && !SDL_GetWindowRelativeMouseMode(window) &&
                    unbound::app::rectContains(spawn_button_rect, button_event->x,
                                               button_event->y)) {
                    release_spawn(std::nullopt);
                    continue;
                }
                std::optional<unbound::app::KillCamInputEvent> const play_input =
                    killcam_input_event(event);
                if (in_play && play_input.has_value() &&
                    unbound::app::requestsSpawnRelease(*play_input, play_release_bindings,
                                                       /*over_hud_action=*/false)) {
                    if (view->local.spawn_release_ready) {
                        release_spawn(std::nullopt);
                    } else {
                        spawn_release_latched = true;
                    }
                }
            }
            // Escape closes the open loadout screen exactly as N does (working copy kept) and never
            // reaches the settings toggle below. When an ImGui popup (a weapon combo's list) or a
            // text field (the loadout name) was open last frame, the press is left to ImGui: the
            // loadout screen closes its own combo on Escape, InputText leaves the field, and the
            // screen stays open. Key repeats of a held Escape are swallowed here.
            if (!unbound::app::keyPickerOpen(key_picker) && loadout_screen.open && key_down &&
                key_event->key == unbound::shell::k_key_escape) {
                bool const imgui_owns_escape = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) ||
                                               ImGui::GetIO().WantTextInput;
                if (!key_event->repeat && !imgui_owns_escape) loadout_screen.open = false;
                continue;
            }
            // Escape on the map/spawn screen never opens the
            // settings menu (the Loadout panel's Settings button does): with a team, a loadout and
            // a spot it closes the screen, otherwise it nags (ui::spawnScreenExit,
            // exit_spawn_screen above). Repeats are swallowed. With the settings menu open, Escape
            // closes the menu.
            if (!unbound::app::keyPickerOpen(key_picker) && !loadout_screen.open &&
                !config_menu.open && key_down && key_event->key == unbound::shell::k_key_escape &&
                app_mode == unbound::AppMode::k_birds_eye_select_spawn) {
                if (!key_event->repeat) {
                    exit_spawn_screen(unbound::ui::SpawnScreenExitKey::k_escape, now_ns);
                }
                continue;
            }
            // bind_open_menu (default Escape): toggles the modal settings
            // menu. Opening seeds it from disk; closing (here or via the
            // window's X) restores mouselook capture below. Blocked while the
            // loadout screen owns the modal, same as every other non-sim key
            // below is blocked while the settings menu does. Key repeats are
            // ignored, so a held Escape that closed another screen never opens it.
            if (!unbound::app::keyPickerOpen(key_picker) && !loadout_screen.open && key_down &&
                !key_event->repeat &&
                unbound::shell::matches(shell_bindings.open_menu, key_event->key)) {
                if (config_menu.open) {
                    config_menu.open = false;
                } else {
                    open_settings_menu();
                }
            }
            // bind_loadout_screen (default N): toggles the modal loadout screen. Opening seeds
            // its working copy from `config`; closing (here or via the window's X) restores
            // mouselook capture below. Blocked while the settings menu owns the modal.
            if (!replay_mode && !unbound::app::keyPickerOpen(key_picker) && !tutorial_active &&
                !config_menu.open && key_down &&
                unbound::shell::matches(shell_bindings.loadout_screen, key_event->key)) {
                loadout_screen.open = !loadout_screen.open;
                if (loadout_screen.open) {
                    unbound::app::openLoadoutScreen(&loadout_screen, config);
                }
            }
            // Keys 1-9 while the loadout screen is open select that row -- the exact same
            // choose_loadout the screen's own Select button drives, from the row's CURRENT
            // (possibly unsaved) working copy -- and make it the
            // screen's own selected_row, so the left column's editor and right column's stats
            // follow the same key.
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                loadout_screen.open && key_down) {
                for (int i = 1; i <= 9; ++i) {
                    if (key_event->key ==
                        unbound::shell::k_key_1 + static_cast<unbound::shell::KeyCode>(i - 1)) {
                        loadout_screen.selected_row = i;
                        choose_loadout(i, loadout_screen.rows[i - 1].loadout);
                    }
                }
            }
            if (key_down && unbound::shell::matches(shell_bindings.screenshot, key_event->key)) {
                renderer->requestScreenshot();
            }
            // bind_replay_record / bind_replay_save_ring: one request per
            // press for the session thread; never while a text field has the keyboard (the open
            // chat field already swallowed the event above).
            if (!replay_mode && !unbound::app::keyPickerOpen(key_picker) &&
                !ImGui::GetIO().WantTextInput && key_down && !key_event->repeat) {
                if (unbound::shell::matches(shell_bindings.replay_record, key_event->key)) {
                    unbound::shell::issue(
                        request_ids, frame_requests,
                        unbound::ReplayRequest{0, unbound::ReplayRequestKind::k_toggle_recording});
                }
                if (unbound::shell::matches(shell_bindings.replay_save_ring, key_event->key)) {
                    unbound::shell::issue(
                        request_ids, frame_requests,
                        unbound::ReplayRequest{0, unbound::ReplayRequestKind::k_save_ring});
                }
            }
            if (net.mode == NetMode::k_local && !unbound::app::keyPickerOpen(key_picker) &&
                key_down && !key_event->repeat) {
                // ISSUE 26-09-29-18 Time-scale keys in text fields and time-scale nits
                unbound::app::TimeScale next = time_scale;
                if (unbound::shell::matches(shell_bindings.time_faster, key_event->key)) {
                    next = applyTimeScaleCommand(next, unbound::app::TimeScaleCommand::k_faster);
                }
                if (unbound::shell::matches(shell_bindings.time_slower, key_event->key)) {
                    next = applyTimeScaleCommand(next, unbound::app::TimeScaleCommand::k_slower);
                }
                if (unbound::shell::matches(shell_bindings.time_reset, key_event->key)) {
                    next = applyTimeScaleCommand(next, unbound::app::TimeScaleCommand::k_reset);
                }
                if (unbound::shell::matches(shell_bindings.time_pause, key_event->key)) {
                    next =
                        applyTimeScaleCommand(next, unbound::app::TimeScaleCommand::k_toggle_pause);
                }
                set_time_scale(next);
            }
            // While a replay plays, the four time-scale keys drive its speed
            // and the four replay keys jump (5 s, 30 s with either Shift held; start; end). One
            // command per press for the replay thread. The same keys drive a
            // watching live spectator's rewind buffer (the host or client thread publishes an
            // active live PlaybackView exactly then); there End means "go live".
            bool const live_playback =
                !replay_mode && view->replay_playback.active && view->replay_playback.live;
            if ((replay_mode || live_playback) && !unbound::app::keyPickerOpen(key_picker) &&
                !config_menu.open && !ImGui::GetIO().WantTextInput && key_down &&
                !key_event->repeat) {
                auto const send_playback = [&](unbound::PlaybackCommandKind kind,
                                               std::int64_t command_ns) {
                    unbound::shell::issue(request_ids, frame_requests,
                                          unbound::PlaybackCommand{0, kind, command_ns});
                };
                std::int64_t const jump_ns = (key_event->mods & unbound::shell::k_mod_shift) != 0
                                                 ? unbound::k_jump_long_ns
                                                 : unbound::k_jump_short_ns;
                unbound::shell::KeyCode const key = key_event->key;
                if (unbound::shell::matches(shell_bindings.time_faster, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_faster, 0);
                }
                if (unbound::shell::matches(shell_bindings.time_slower, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_slower, 0);
                }
                if (unbound::shell::matches(shell_bindings.time_reset, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_reset, 0);
                }
                if (unbound::shell::matches(shell_bindings.time_pause, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_toggle_pause, 0);
                }
                // ISSUE 26-09-30-30 Left/Right are both move keys and 5 s seek in live/replay
                if (unbound::shell::matches(shell_bindings.replay_back, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_jump_by, -jump_ns);
                }
                if (unbound::shell::matches(shell_bindings.replay_forward, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_jump_by, jump_ns);
                }
                if (unbound::shell::matches(shell_bindings.replay_start, key)) {
                    send_playback(unbound::PlaybackCommandKind::k_jump_to,
                                  live_playback ? view->replay_playback.start_ns : replay_start_ns);
                }
                if (unbound::shell::matches(shell_bindings.replay_end, key)) {
                    send_playback(
                        unbound::PlaybackCommandKind::k_jump_to,
                        live_playback ? std::numeric_limits<std::int64_t>::max() : replay_end_ns);
                }
            }
            // F11 and Alt+Enter cycle the window mode (borderless -> fullscreen -> windowed ->
            // borderless, config/window_mode.hpp's nextWindowMode) -- a shell-level key like F5/F8
            // above, not a rebindable Binding, and never gated on app_mode/menu state (works in
            // menus and in play, in 2D and 3D). Not repeated: !key_event->repeat, so a held Enter
            // (bind_up_jump's default secondary) never re-fires it. Writing straight into
            // config.window_mode leaves the actual apply to the top-of-frame block above -- Alt's
            // own held state (bind_fov_hold_out) is read elsewhere from raw keyboard state and is
            // untouched by this key-down branch.
            if (key_down && !key_event->repeat &&
                (key_event->key == unbound::shell::k_key_f11 ||
                 (key_event->key == unbound::shell::k_key_return &&
                  (key_event->mods & unbound::shell::k_mod_alt) != 0))) {
                unbound::WindowMode const current_mode =
                    unbound::windowModeFromToken(config.window_mode)
                        .value_or(unbound::WindowMode::k_borderless);
                config.window_mode =
                    std::string(unbound::windowModeToken(unbound::nextWindowMode(current_mode)));
            }
            if (pixel_event != nullptr &&
                (pixel_event->width != window_width || pixel_event->height != window_height)) {
                pending_window_mode_apply = true;
            }
            // bind_respawn (default K). The tutorial's K is
            // suicide-only: the director owns respawning at the active phase's section start.
            if (!unbound::app::keyPickerOpen(key_picker) && tutorial_active && !config_menu.open &&
                key_down && unbound::shell::matches(shell_bindings.respawn, key_event->key)) {
                unbound::shell::issue(request_ids, frame_requests, unbound::SuicideRequest{});
            }
            // Elsewhere K means respawn while a re-spawn waits (held in the capsule or on its way):
            // it asks for the release, at once when ready and latched until then, and leaves the
            // spawn screen for play (in play the release rule above already took it). While alive
            // in play it is suicide only -- the death edge then publishes the held re-spawn at the
            // remembered spot and the death runs like any other; the spawn screen stays shut. Dead
            // with nothing waiting, or alive on the spawn screen (a map_edit_mode re-pick), it
            // confirms the remembered spot.
            if (!replay_mode && !unbound::app::keyPickerOpen(key_picker) && !tutorial_active &&
                !config_menu.open && !loadout_screen.open &&
                app_mode != unbound::AppMode::k_connecting && key_down && !key_event->repeat &&
                unbound::shell::matches(shell_bindings.respawn, key_event->key)) {
                bool const on_spawn_screen = app_mode == unbound::AppMode::k_birds_eye_select_spawn;
                if (held_for_release() || automatic_respawn_in_flight) {
                    if (on_spawn_screen || !spawn_button_shown) {
                        have_live_pick = false;
                        map_pan_active = false;
                        map_edit_mode = false;
                        app_mode = unbound::AppMode::k_playing;
                        if (view->local.spawn_release_ready) {
                            release_spawn(std::nullopt);
                        } else {
                            spawn_release_latched = true;
                        }
                    }
                } else if (join_funnel.has_body && !on_spawn_screen) {
                    unbound::shell::issue(request_ids, frame_requests, unbound::SuicideRequest{});
                } else if (unbound::ui::canRequestSpawn(join_funnel) && remembered_spawn) {
                    confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
                }
            }
            // bind_map (default M): the only way to the map/spawn screen from play, from every
            // state (open_map_screen: alive keeps the body as a non-destructive re-pick, "M, M"
            // re-broadcasts the marker without respawning). On the screen it tries to leave, as
            // Escape does (exit_spawn_screen: close, confirm, or nag).
            if (!replay_mode && !unbound::app::keyPickerOpen(key_picker) && !tutorial_active &&
                !config_menu.open && !loadout_screen.open && key_down && !key_event->repeat &&
                unbound::shell::matches(shell_bindings.map, key_event->key)) {
                if (app_mode == unbound::AppMode::k_playing) {
                    open_map_screen();
                } else if (app_mode == unbound::AppMode::k_birds_eye_select_spawn) {
                    exit_spawn_screen(unbound::ui::SpawnScreenExitKey::k_map, now_ns);
                }
            }
            // F5 toggles the debug fly camera (3D backend only); relative mouse
            // mode grabs the cursor for look while active (owned by the
            // per-frame wantsRelativeMouse reconciliation, which also drains
            // accumulated deltas so entering doesn't snap the view). Fly overrides third-person
            // mouselook while active. The shell integrates it with ui::FreeFly and hands the pose
            // to the renderer as FrameScene::camera_override.
            // F5 is ALSO the map-screen auto-join key (below), but the
            // k_playing gate here means the two can never fire on the same
            // press: the map screen is pointer-driven and the fly camera would
            // take the mouse away from the picker. (F3 keeps the same gate for
            // the older reason too -- it is still team 3 there.)
            // A spectator's cameras are the spectator keys' (below), not F5's.
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && renderer->supportsMouselook() && !spectating &&
                app_mode == unbound::AppMode::k_playing && key_down &&
                key_event->key == unbound::shell::k_key_f5) {
                fly_active = !fly_active;
            }
            // The spectator camera keys, spectators and replays only,
            // same k_playing gate as F5/F3 -- the map screen owns the cursor and the function
            // keys while the funnel runs. Shift with a team or top-view key flies instead of
            // cutting.
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && !chat_input_open && spectating &&
                renderer->supportsMouselook() && app_mode == unbound::AppMode::k_playing &&
                key_down && !key_event->repeat) {
                unbound::shell::KeyCode const key = key_event->key;
                bool const shift = (key_event->mods & unbound::shell::k_mod_shift) != 0;
                auto const push = [&](SpectatorCommandKind kind) {
                    spectator_commands.push_back(SpectatorCommand{kind, shift});
                };
                if (unbound::shell::matches(shell_bindings.spec_next_team_1, key)) {
                    push(SpectatorCommandKind::k_next_team_1);
                }
                if (unbound::shell::matches(shell_bindings.spec_next_team_2, key)) {
                    push(SpectatorCommandKind::k_next_team_2);
                }
                if (unbound::shell::matches(shell_bindings.spec_prev_team_1, key)) {
                    push(SpectatorCommandKind::k_prev_team_1);
                }
                if (unbound::shell::matches(shell_bindings.spec_prev_team_2, key)) {
                    push(SpectatorCommandKind::k_prev_team_2);
                }
                if (unbound::shell::matches(shell_bindings.spec_top_view, key))
                    push(SpectatorCommandKind::k_top);
                if (unbound::shell::matches(shell_bindings.spec_first_person, key)) {
                    push(SpectatorCommandKind::k_first_person);
                }
                if (unbound::shell::matches(shell_bindings.spec_third_person, key)) {
                    push(SpectatorCommandKind::k_third_person);
                }
                if (unbound::shell::matches(shell_bindings.spec_freelook, key))
                    push(SpectatorCommandKind::k_freelook);
                if (unbound::shell::matches(shell_bindings.spec_toggle_free, key)) {
                    push(SpectatorCommandKind::k_toggle_free);
                }
                if (unbound::shell::matches(shell_bindings.spec_next, key))
                    push(SpectatorCommandKind::k_next);
            }
            // bind_toggle_view (default Z): cycles first person -> the enabled
            // third-person ports -> first person live, mid-life, no respawn
            // (app/view_cycle.hpp). From side it enters the last-used mouselook
            // view; pressing it on the 2D backend additionally swaps the backend
            // to 3D on the way in (2D has no mouselook camera). Entering
            // mouselook is gated on a free-heading session. The direct view keys
            // (bind_view_first, bind_view_third_1..3) select their view under the
            // same gates, even a port disabled in the cycle.
            bool const view_keys_open =
                !unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && key_down &&
                (!tutorial_active || tutorial_view.gates.view_toggle || tutorial_view.completed);
            std::optional<int> requested_view;
            bool const spectator_views = spectating && renderer->supportsMouselook();
            if (view_keys_open) {
                int const current_view =
                    spectate.following
                        ? (spectator_camera.followView() == unbound::ui::FollowView::k_first
                               ? 0
                               : spectate_port)
                        : mouselook_view;
                if (unbound::shell::matches(shell_bindings.toggle_view, key_event->key)) {
                    if (spectate.following || view_mode != unbound::ViewMode::k_side) {
                        int const next_view =
                            unbound::app::nextMouselookView(current_view, third_ports_enabled());
                        if (next_view != current_view) requested_view = next_view;
                    } else {
                        requested_view = last_mouselook_view;
                    }
                }
                if (unbound::shell::matches(shell_bindings.view_first, key_event->key))
                    requested_view = 0;
                if (unbound::shell::matches(shell_bindings.view_third_1, key_event->key))
                    requested_view = 1;
                if (unbound::shell::matches(shell_bindings.view_third_2, key_event->key))
                    requested_view = 2;
                if (unbound::shell::matches(shell_bindings.view_third_3, key_event->key))
                    requested_view = 3;
            }
            if (requested_view.has_value()) {
                if (spectator_views) {
                    // Same cycle, applied to the followed agent: 0 is first person, a port is the
                    // rig the third-person and freelook views use (freelook stays freelook). A
                    // spectator that is not following has no view to change.
                    if (spectate.following) {
                        if (*requested_view == 0) {
                            spectator_camera.setFollowView(unbound::ui::FollowView::k_first);
                        } else {
                            spectate_port = *requested_view;
                            if (spectator_camera.followView() == unbound::ui::FollowView::k_first) {
                                spectator_camera.setFollowView(unbound::ui::FollowView::k_third);
                            }
                        }
                    }
                } else if (view_mode == unbound::ViewMode::k_side) {
                    if (!mouselook_blocked()) {
                        if (!renderer->supportsMouselook())
                            pending_backend_swap = true;  // 2D -> 3D on entry
                        enter_mouselook(*requested_view);
                    }
                } else {
                    switch_mouselook(*requested_view);
                }
            }
            // bind_toggle_slice_view (default X): the side-view key. From a
            // mouselook view it drops to the side view (staying on the 3D
            // backend). Pressed again while already in side view it toggles the
            // render BACKEND 2D <-> 3D (side view in both), when this build links
            // both. So X cycles mouselook -> side-3D -> side-2D -> side-3D. The
            // backend toggle needs no free-heading gate (side works either way).
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && key_down &&
                unbound::shell::matches(shell_bindings.toggle_slice_view, key_event->key) &&
                (!tutorial_active || tutorial_view.gates.side_view || tutorial_view.completed) &&
                unbound::app::sliceToggleAllowed(unbound::app::ViewPolicyInputs{
                    !local_play, !session_free_heading(), view->session.slice_view_allowed})) {
                if (view_mode == unbound::ViewMode::k_side) {
                    if (k_can_hot_swap) pending_backend_swap = true;
                } else {
                    leave_mouselook();
                }
            }
            // F3 toggles the debug overlay in both backends (3D: force widget and at-ego
            // ground normal; 2D: force arrows) and gates the Player Debug window;
            // k_playing only, like F5 above.
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && app_mode == unbound::AppMode::k_playing && key_down &&
                key_event->key == unbound::shell::k_key_f3) {
                debug_overlay_visible = !debug_overlay_visible;
            }
            // Live whenever the funnel itself is (ui/join_flow.hpp's
            // funnelInputLive): the ordinary map screen, OR a watcher's own
            // screen -- its prompt promises these keys even though app_mode
            // still reads k_playing there for the spectator cameras' unrelated
            // sake. That collision would leave a watcher
            // with no working way back into the funnel. Excluded while the
            // loadout screen is open: there, 1-9 select a ROW (below) instead
            // -- the screen's own Select does the exact same choose_loadout
            // call once the player commits to it.
            if (!replay_mode && !unbound::app::keyPickerOpen(key_picker) && !tutorial_active &&
                !config_menu.open && !loadout_screen.open &&
                app_mode != unbound::AppMode::k_connecting && key_down &&
                unbound::ui::funnelInputLive(join_funnel,
                                             app_mode != unbound::AppMode::k_playing)) {
                for (int i = 1; i <= 9; ++i) {
                    if (key_event->key ==
                        unbound::shell::k_key_1 + static_cast<unbound::shell::KeyCode>(i - 1)) {
                        choose_loadout_by_index(i);
                    }
                }
                // Team keys, same map-screen-only gate as the loadout keys above,
                // shaped by the server's team count: with teams, F1..F4 pick
                // teams 1..k_max_teams and F5 auto-joins; with none, the
                // picker collapses to F1 = play (the no-team team). F8 always
                // asks to spectate. F5 is otherwise (k_playing) the in-game
                // fly camera, gated separately above -- the two never collide.
                if (join_funnel.team_count == 0) {
                    if (key_event->key == unbound::shell::k_key_f1) request_team(0);
                } else {
                    for (std::uint8_t team = 1; team <= unbound::k_max_teams; ++team) {
                        if (key_event->key == unbound::shell::k_key_f1 +
                                                  static_cast<unbound::shell::KeyCode>(team - 1)) {
                            request_team(team);
                        }
                    }
                    // F5 = auto-join, team modes only; a teamless mode has
                    // nothing to auto-pick among, so F1 (play) stands alone.
                    if (key_event->key == unbound::shell::k_key_f5) request_auto_team();
                }
                if (key_event->key == unbound::shell::k_key_f8) request_spectate();
            }
            // bind_loadout_1..9 (default Keypad 1..9): pick
            // saved loadout i for the next spawn, alive or on the map screen; no funnelInputLive
            // gate. Inert while spectating, in a replay (or watching one live) and in the
            // kill-cam: there the spectator camera keys and the playback keys own the keypad, so
            // no press fires both. Keypad scancodes never equal the top-row digits above.
            // ISSUE 26-09-30-29 Keypad loadout picks: inert rule test and refusal notice
            if (!replay_mode && !spectating && !killcam_on && !view->replay_playback.active &&
                !unbound::app::keyPickerOpen(key_picker) && !tutorial_active && !config_menu.open &&
                !loadout_screen.open && !chat_input_open &&
                app_mode != unbound::AppMode::k_connecting && key_down && !key_event->repeat) {
                for (int i = 1; i <= 9; ++i) {
                    if (unbound::shell::matches(shell_bindings.loadout[i - 1], key_event->key)) {
                        choose_loadout_by_index(i);
                    }
                }
            }
            // Confirm-without-clicking: reuse the remembered spawn instead of picking a new one.
            // Meaningless mid-drag (have_live_pick) -- the mouse-up is what commits that pick --
            // but Enter is not gated on it: a stray press mid-drag would need an extra check for
            // no behavioral difference, since releasing the (still-down) mouse button immediately
            // after fires the drag's own confirm anyway. Gated on no SDL_KMOD_ALT: Alt+Enter is
            // the window-mode key above, not a spawn confirm -- without this, the two would fire
            // together on the map/spawn screen.
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && key_down &&
                key_event->key == unbound::shell::k_key_return &&
                (key_event->mods & unbound::shell::k_mod_alt) == 0 &&
                app_mode == unbound::AppMode::k_birds_eye_select_spawn && remembered_spawn) {
                confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
            }
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && wheel_event != nullptr &&
                app_mode == unbound::AppMode::k_birds_eye_select_spawn) {
                // The map/spawn screen's own zoom: never reaches sampleActions or
                // Renderer::onMouseWheel -- the map view is a separate camera from the gameplay
                // one either backend would otherwise dolly/zoom.
                float const wheel_y = wheel_event->notches;
                renderer->onMapWheel(wheel_y);
            } else if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                       !loadout_screen.open && wheel_event != nullptr) {
                float const wheel_y = wheel_event->notches;
                // Recorded for this frame's sampleActions -- a notch whose direction is bound to
                // any action fires that action for exactly one frame (input/keymap.hpp's
                // KeyMapper turns the level into one rising edge).
                std::uint8_t wheel_bit = 0;
                if (wheel_y > 0.0f) {
                    wheel_notches.up = true;
                    wheel_bit = unbound::k_wheel_up_bit;
                } else if (wheel_y < 0.0f) {
                    wheel_notches.down = true;
                    wheel_bit = unbound::k_wheel_down_bit;
                }
                // 2D zoom or 3D gameplay-camera dolly, owned by the backend, UNLESS this direction
                // is bound to an action (e.g. weapon next/prev) -- a notch consumed by a binding
                // must not ALSO dolly/zoom the camera. First person is the one exception within
                // "unbound": there the 3D backend has no dolly (a fixed eye-height view), so an
                // unbound notch steps the FOV instead (render/fov.hpp) and never reaches the
                // renderer -- see onMouseWheel's own \detail. wheel_y == 0 (wheel_bit == 0) always
                // reaches the renderer unchanged.
                bool const camera_takes_wheel =
                    renderer->supportsMouselook() && (spectating || fly_active);
                if (camera_takes_wheel) {
                    (wheel_y > 0.0f ? wheel_notches.up : wheel_notches.down) = false;
                }
                if (spectating && renderer->supportsMouselook()) {
                    bool const following_third =
                        spectate.following &&
                        spectator_camera.followView() != unbound::ui::FollowView::k_first;
                    if (spectator_camera.mode() == unbound::ui::SpectatorMode::k_free_fly) {
                        spectator_wheel_notches += wheel_y;
                    } else if (following_third) {
                        renderer->onMouseWheel(wheel_y, unbound::ViewMode::k_third);
                    }
                } else if (fly_active && renderer->supportsMouselook()) {
                    fly_wheel_notches += wheel_y;
                } else if (wheel_bit == 0) {
                    renderer->onMouseWheel(wheel_y, active_view_mode());
                } else if (!unbound::wheelDirectionBound(bindings, wheel_bit)) {
                    if (active_view_mode() == unbound::ViewMode::k_first &&
                        renderer->supportsMouselook()) {
                        (wheel_y > 0.0f ? wheel_fov_step_in : wheel_fov_step_out) = true;
                    } else {
                        renderer->onMouseWheel(wheel_y, active_view_mode());
                    }
                }
            }
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && button_down) {
                if (button_event->button == unbound::shell::k_button_left && spectating &&
                    renderer->supportsMouselook() && app_mode == unbound::AppMode::k_playing &&
                    !ImGui::GetIO().WantCaptureMouse) {
                    spectator_click = std::pair<float, float>{button_event->x, button_event->y};
                }
                if (button_event->button == unbound::shell::k_button_left &&
                    (spectating || replay_mode) && app_mode == unbound::AppMode::k_playing &&
                    !ImGui::GetIO().WantCaptureMouse && !SDL_GetWindowRelativeMouseMode(window)) {
                    spectator_hud_press = std::pair<float, float>{button_event->x, button_event->y};
                }
                if (button_event->button == unbound::shell::k_button_right &&
                    app_mode == unbound::AppMode::k_birds_eye_select_spawn) {
                    // Right button pans the map view (Escape cancels the screen, see the handler
                    // above).
                    map_pan_active = true;
                } else if (button_event->button == unbound::shell::k_button_left &&
                           app_mode == unbound::AppMode::k_birds_eye_select_spawn &&
                           unbound::ui::canRequestSpawn(join_funnel)) {
                    // Mouse-down places the point (screen pixel -> world spawn point, routed
                    // through the backend -- 3D map-camera terrain raymarch or 2D birds-eye
                    // inverse -- already clamped; a 3D pick past the map edge clamps rather than
                    // rejecting, so the gesture always starts). canRequestSpawn gates this the
                    // same way it gates the eventual confirm: refused silently, the funnel's own
                    // on-screen prompt already says what step is owed.
                    std::optional<unbound::Vec3d> const picked = button_event->world_pick;
                    if (picked && accept_spawn_pick(*picked)) {
                        pending_spawn_point = *picked;
                        // A CLAMPED networked session shares ONE fixed y=0 slice, so snap the
                        // pick onto it. An unclamped session (and local play) keeps the picked
                        // point -- the drag becomes the initial heading.
                        if (net.mode != NetMode::k_local && !session_free_heading()) {
                            pending_spawn_point.y = 0.0;
                        }
                        drag_anchor_px_x = static_cast<float>(button_event->x);
                        drag_anchor_px_y = static_cast<float>(button_event->y);
                        have_live_pick = true;
                    }
                    // Firing itself (app_mode == k_playing) needs no
                    // handling here anymore -- step() (physics thread)
                    // reads PlayerControls::fire_held every tick and
                    // owns the entire cooldown-gated fire decision, so
                    // render-thread lag can never affect how firing
                    // feels. See the key_mapper.map() call below for
                    // fire_held/fire_pressed/aim_world_position.
                }
            }
            // Mouse-up confirms the drag: below the threshold (or a release the backend cannot
            // resolve to a world point) faces the map centre, past it faces anchor->release
            // (ui/spawn_marker.hpp's spawnDirectionFromDrag) -- one click-or-drag-to-face
            // gesture.
            if (!unbound::app::keyPickerOpen(key_picker) && !config_menu.open &&
                !loadout_screen.open && button_up &&
                button_event->button == unbound::shell::k_button_left && have_live_pick) {
                have_live_pick = false;
                float const moved_px =
                    std::sqrt((static_cast<float>(button_event->x) - drag_anchor_px_x) *
                                  (static_cast<float>(button_event->x) - drag_anchor_px_x) +
                              (static_cast<float>(button_event->y) - drag_anchor_px_y) *
                                  (static_cast<float>(button_event->y) - drag_anchor_px_y));
                std::optional<unbound::Vec3d> const released = button_event->world_pick;
                unbound::Vec3d const direction =
                    unbound::ui::spawnDirectionFromDrag(pending_spawn_point, released, moved_px);
                confirm_respawn(pending_spawn_point, direction);
            }
            if (button_up && button_event->button == unbound::shell::k_button_right) {
                map_pan_active = false;
            }
            if (button_up && button_event->button == unbound::shell::k_button_left) {
                scrub_timeline_index.reset();
                scrub_speed_index.reset();
            }
            // The map/spawn screen's own pan: a right-button drag, read from the same relative
            // deltas mouselook consumes elsewhere -- mutually exclusive since map_pan_active is
            // only ever true while app_mode == k_birds_eye_select_spawn (mouselook is not live
            // there either).
            if (map_pan_active && motion_event != nullptr) {
                renderer->onMapDrag(motion_event->dx, motion_event->dy);
            }
        }

        // Relative mouse mode is a function of the screen state:
        // evaluated once per frame, after every event and before the first delta read, and
        // applied only on change, so no transition (a server map change included) can forget
        // it. The drain keeps deltas accumulated while unowned from snapping the view on entry.
        bool const spectator_turns_view =
            spectator_camera.mode() == unbound::ui::SpectatorMode::k_free_fly ||
            (spectator_camera.mode() == unbound::ui::SpectatorMode::k_follow &&
             spectator_camera.followView() == unbound::ui::FollowView::k_freelook);
        bool const spectator_look_held =
            spectating && renderer->supportsMouselook() && spectator_turns_view &&
            (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0;
        {
            unbound::app::MouseOwners owners;
            owners.config_menu_open = config_menu.open;
            owners.loadout_screen_open = loadout_screen.open;
            owners.chat_open = chat_input_open;
            owners.key_picker_open = unbound::app::keyPickerOpen(key_picker);
            owners.tutorial_dialog_open = tutorial_shell.dialogOpen();
            owners.fly_active = fly_active;
            owners.spectating = spectating;
            owners.has_body = !spectating;
            owners.spectator_look_held = spectator_look_held;
            owners.app_mode = app_mode;
            owners.view_mode = view_mode;
            bool const want_relative = unbound::app::wantsRelativeMouse(owners);
            if (applied_relative_mouse != want_relative) {
                SDL_SetWindowRelativeMouseMode(window, want_relative);
                SDL_GetRelativeMouseState(nullptr, nullptr);
                applied_relative_mouse = want_relative;
            }
        }

        // Third-person mouselook: consume the relative mouse deltas into the
        // heading + camera pitch. Skipped while the fly camera is active (F5
        // overrides -- the free fly below consumes the deltas then), for a
        // spectator (the spectator camera below takes them while the look button
        // is held), outside play (map select releases the cursor), and while the
        // config menu or loadout screen is open -- wantsRelativeMouse already
        // released the OS capture then, but without this gate the camera kept
        // spinning under the menu as the cursor moved to click its widgets
        // (the accumulated delta is drained by the reconciliation on close
        // instead, so no snap on re-entry). Pitch is view/aim only -- the sim
        // never consumes it.
        if (renderer->supportsMouselook() && view_mode != unbound::ViewMode::k_side &&
            !spectating && !fly_active && !config_menu.open && !loadout_screen.open &&
            !chat_input_open && app_mode == unbound::AppMode::k_playing) {
            float rel_dx = 0.0f;
            float rel_dy = 0.0f;
            SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
            // Read from `config` every frame, so a config-menu edit (slider or
            // input-domain load) retunes the look with no restart.
            double const mouse_sensitivity = look_radians_per_pixel();
            look_heading_yaw -= rel_dx * mouse_sensitivity;  // drag right -> turn right
            look_view_pitch -= rel_dy * mouse_sensitivity;   // drag up -> look up
            look_view_pitch =
                unbound::app::clampMouselookPitch(look_view_pitch, active_view_mode());
        }

        // The free fly (F5, and a free-flying spectator): ui::FreeFly advances the pose from the
        // held keys, the captured mouse and the wheel, frame time clamped.
        // Keys and look only while no modal owns input.
        {
            double const fly_dt_s =
                last_fly_ns >= 0
                    ? std::min(k_max_camera_dt_s, static_cast<double>(now_ns - last_fly_ns) / 1e9)
                    : 0.0;
            last_fly_ns = now_ns;
            if (fly_active && renderer->supportsMouselook()) {
                bool const camera_input_live = !config_menu.open && !loadout_screen.open &&
                                               !chat_input_open &&
                                               !unbound::app::keyPickerOpen(key_picker);
                unbound::ui::FlyInput fly_input =
                    camera_input_live ? flyKeysHeld() : unbound::ui::FlyInput{};
                if (camera_input_live && applied_relative_mouse.value_or(false)) {
                    float rel_dx = 0.0f;
                    float rel_dy = 0.0f;
                    SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
                    double const mouse_sensitivity = look_radians_per_pixel();
                    fly_input.look_yaw_rad = -rel_dx * mouse_sensitivity;
                    fly_input.look_pitch_rad = -rel_dy * mouse_sensitivity;
                }
                fly_input.wheel_notches = fly_wheel_notches;
                fly_pose = free_fly.step(fly_pose, fly_input, cameraTuningFrom(config), fly_dt_s);
            } else {
                free_fly.stop();
            }
            fly_wheel_notches = 0.0;
        }

        // Aiming: a pure screen/camera projection resolved by the backend from
        // last frame's cameras (one-frame lag; the sim derives launch direction
        // from this world point minus the ego, so the camera never leaks into
        // the sim and a lagging render thread can't desync where a shot goes).
        float mouse_x = 0.0f;
        float mouse_y = 0.0f;
        SDL_GetMouseState(&mouse_x, &mouse_y);
        unbound::Vec3d const aim_world_position =
            renderer->aimWorldPosition(view_mode, fly_active, active_slice, mouse_x, mouse_y);

        // In a mouselook view (third/first), view_yaw/view_pitch come from the
        // shared mouselook heading and camera pitch. In side/2D, no override:
        // the slice-direction placeholder fill stays byte-identical.
        // ISSUE 26-09-07-19 Real view_yaw for bots and side-view players
        unbound::MouseLookAngles const view_angles =
            view_mode != unbound::ViewMode::k_side
                ? unbound::MouseLookAngles{look_heading_yaw, look_view_pitch}
                : unbound::MouseLookAngles{
                      std::atan2(active_slice.direction.y, active_slice.direction.x), 0.0};

        if (tutorial_active) tutorial_app_buffer.publish(tutorial_shell.appState());

        unbound::LocalPlayerView const& local_view = view->local;
        unbound::PlayerState const& snapshot = local_view.state;
        if (local_view.has_body != prev_ego_has_body) key_mapper.reset();
        prev_ego_has_body = local_view.has_body;
        if (local_view.has_body) local_agent_id = snapshot.spawn.agent_id;

        bool const input_live = unbound::app::simInputLive(
            app_mode, config_menu.open, chat_input_open, loadout_screen.open,
            unbound::app::keyPickerOpen(key_picker), tutorial_shell.dialogOpen());
        unbound::ActionLevels levels =
            input_live ? unbound::sampleActions(bindings, wheel_notches) : unbound::ActionLevels{};
        wheel_notches = unbound::WheelNotches{};

        // FOV (render/fov.hpp): edges/holds from this frame's levels, the first-person wheel
        // notch ORed in as an additional step, re-seeding the stepped base whenever config.fov_deg
        // itself moves (a menu edit or a config load) so that edit is what the view snaps toward,
        // while a min/max-only edit just re-clamps the existing base.
        unbound::render::FovCommands fov_commands =
            unbound::app::fovCommandsFromLevels(levels, prev_action_levels);
        prev_action_levels = levels;
        fov_commands.step_in |= wheel_fov_step_in;
        fov_commands.step_out |= wheel_fov_step_out;
        unbound::render::FovRange const fov_range = unbound::render::normalizeFovRange(
            config.fov_min_deg, config.fov_deg, config.fov_max_deg);
        if (config.fov_deg != fov_rest_seen) {
            fov_rest_seen = config.fov_deg;
            fov_state.base_deg = fov_range.rest_deg;
        }
        double const fov_target_deg = unbound::render::applyFovCommands(
            &fov_state, fov_range, config.fov_step_deg, fov_commands);
        look_fov_deg = fov_target_deg;

        // Weapon-select actions default to keys (1-4) that overlap the join-funnel's
        // loadout-step keys (1-9) -- see funnelInputLive/shell::matches above the
        // event loop: those two bindings must never both be live, so weapon-select
        // levels are dropped here whenever the funnel screen could be showing
        // (not k_playing, or watching).
        if (app_mode != unbound::AppMode::k_playing || join_funnel.watching) {
            constexpr unbound::InputAction k_weapon_actions[] = {
                unbound::InputAction::k_weapon_slot_1,     unbound::InputAction::k_weapon_slot_2,
                unbound::InputAction::k_weapon_slot_3,     unbound::InputAction::k_weapon_slot_4,
                unbound::InputAction::k_weapon_slot_melee, unbound::InputAction::k_weapon_slot_arm,
                unbound::InputAction::k_weapon_next,       unbound::InputAction::k_weapon_prev,
                unbound::InputAction::k_weapon_last};
            for (unbound::InputAction action : k_weapon_actions) {
                levels[static_cast<std::size_t>(action)] = false;
            }
        }
        std::optional<unbound::Vec3<double>> const ego_lock_face =
            local_view.has_body ? unbound::skiLockFaceNear(
                                      snapshot, map, unbound::worldSolids(map, *view->deployables))
                                : std::nullopt;
        std::optional<unbound::Vec3d> const facing_normal =
            ego_lock_face.has_value() ? std::optional<unbound::Vec3d>(unbound::Vec3d{
                                            ego_lock_face->x, ego_lock_face->y, ego_lock_face->z})
                                      : std::nullopt;
        if (tutorial_active) {
            levels = unbound::app::applyTutorialGates(levels, tutorial_view.gates,
                                                      tutorial_view.completed);
        }
        unbound::EgoContext const ego = unbound::app::egoContextFrom(*view, facing_normal);
        bool const trajectory_preview_on = unbound::app::updateHoldOrToggle(
            &trajectory_preview_key,
            levels[static_cast<std::size_t>(unbound::InputAction::k_trajectory_preview)],
            config.trajectory_preview_toggle);
        bool const large_carrier_current = unbound::largeCarrierCurrent(snapshot);
        bool const laser_key_held = unbound::app::updateLaserKey(
            &marker_laser_key,
            levels[static_cast<std::size_t>(unbound::InputAction::k_marker_laser)],
            config.marker_laser_toggle, large_carrier_current);
        unbound::PlayerInputState input =
            key_mapper.map(levels, ego, keymap_settings, unbound::tickFromNanos(now_ns),
                           aim_world_position, view_angles);
        input.controls.laser_held = input_live && laser_key_held;
        input_buffer.publish(input);
        // The vector-valued fields are zero-copy: the published SessionView hands out the
        // session thread's immutable snapshot; only the pointer crosses the lock.
        std::vector<unbound::PlayerState> const& bots = *view->others;
        // Refreshed every frame from the live snapshot -- see bot_suit_memory's
        // declaration for why this outlives a bot's death.
        for (unbound::PlayerState const& b : bots)
            bot_suit_memory[b.spawn.agent_id] = b.spawn.suit_type;
        std::vector<unbound::ProjectileState> const& projectiles = *view->projectiles;
        std::vector<unbound::Explosion> const& explosions = *view->explosions;
        std::vector<unbound::DeployableState> const& deployables = *view->deployables;
        std::vector<unbound::FlagState> const& flags = *view->flags;
        std::vector<unbound::AgentIdentity> const& roster = *view->roster;
        // The spectator layout replaces the player layout while watching or
        // in a replay; a left press on it is hit-tested against what was drawn last frame before
        // the spectator camera's own top-view pick sees it.
        bool const spectator_hud_active =
            unbound::ui::usesSpectatorCameras(view->local.has_body, view->local.bodiless_kind) ||
            replay_mode || killcam_on || death_zoom.has_value();
        unbound::render::HudLayout const& active_hud_layout =
            spectator_hud_active ? spectator_hud_layout : hud_layout;
        {
            unbound::HudState hit_state;
            hit_state.spectator_rows = spectator_hud_active ? &spectator_rows : nullptr;
            hit_state.playback = view->replay_playback.active ? &view->replay_playback : nullptr;
            ImVec2 const display_size = ImGui::GetIO().DisplaySize;
            int const hud_w = std::max(1, static_cast<int>(display_size.x));
            int const hud_h = std::max(1, static_cast<int>(display_size.y));
            auto const send_hud_playback = [&](unbound::PlaybackCommandKind kind,
                                               std::int64_t command_ns) {
                unbound::shell::issue(request_ids, frame_requests,
                                      unbound::PlaybackCommand{0, kind, command_ns});
            };
            auto const send_hud_speed = [&](int percent) {
                unbound::PlaybackCommand command{0, unbound::PlaybackCommandKind::k_set_speed, 0};
                command.percent = percent;
                unbound::shell::issue(request_ids, frame_requests, command);
            };
            if (spectator_hud_press.has_value() && spectator_hud_active) {
                std::optional<unbound::render::SpectatorHudAction> const action =
                    unbound::render::spectatorHudHit(active_hud_layout, hit_state, hud_w, hud_h,
                                                     spectator_hud_press->first,
                                                     spectator_hud_press->second);
                if (action.has_value()) {
                    spectator_click.reset();
                    switch (action->kind) {
                        case unbound::render::SpectatorHudActionKind::k_follow: {
                            bool const on_agent = spectate.following ||
                                                  spectator_camera.flyingToAgent() ||
                                                  spectator_camera.awaiting();
                            spectator_camera.flyToAgent(
                                action->agent_id, on_agent ? spectator_camera.followView()
                                                           : unbound::ui::FollowView::k_first);
                            break;
                        }
                        case unbound::render::SpectatorHudActionKind::k_seek:
                            send_hud_playback(unbound::PlaybackCommandKind::k_jump_to, action->ns);
                            scrub_timeline_index = action->element_index;
                            scrub_last_ns = action->ns;
                            break;
                        case unbound::render::SpectatorHudActionKind::k_jump_by:
                            send_hud_playback(unbound::PlaybackCommandKind::k_jump_by, action->ns);
                            break;
                        case unbound::render::SpectatorHudActionKind::k_toggle_pause:
                            send_hud_playback(unbound::PlaybackCommandKind::k_toggle_pause, 0);
                            break;
                        case unbound::render::SpectatorHudActionKind::k_faster:
                            send_hud_playback(unbound::PlaybackCommandKind::k_faster, 0);
                            break;
                        case unbound::render::SpectatorHudActionKind::k_slower:
                            send_hud_playback(unbound::PlaybackCommandKind::k_slower, 0);
                            break;
                        case unbound::render::SpectatorHudActionKind::k_reset_speed:
                            send_hud_playback(unbound::PlaybackCommandKind::k_reset, 0);
                            break;
                        case unbound::render::SpectatorHudActionKind::k_set_speed: {
                            int const percent =
                                unbound::playbackPercentAtFraction(action->fraction);
                            send_hud_speed(percent);
                            scrub_speed_index = action->element_index;
                            scrub_last_percent = percent;
                            break;
                        }
                    }
                }
            }
            if (scrub_timeline_index.has_value() && !spectator_hud_press.has_value()) {
                bool const scrub_valid = spectator_hud_active && hit_state.playback != nullptr &&
                                         *scrub_timeline_index < active_hud_layout.elements.size();
                if (scrub_valid) {
                    float mouse_x = 0.0f;
                    float mouse_y = 0.0f;
                    (void)SDL_GetMouseState(&mouse_x, &mouse_y);
                    std::int64_t const seek_ns = unbound::render::timelineSeekNs(
                        active_hud_layout.elements[*scrub_timeline_index], *hit_state.playback,
                        hud_w, hud_h, mouse_x);
                    if (seek_ns != scrub_last_ns) {
                        scrub_last_ns = seek_ns;
                        send_hud_playback(unbound::PlaybackCommandKind::k_jump_to, seek_ns);
                    }
                } else {
                    scrub_timeline_index.reset();
                }
            }
            if (scrub_speed_index.has_value() && !spectator_hud_press.has_value()) {
                bool const drag_valid = spectator_hud_active && hit_state.playback != nullptr &&
                                        *scrub_speed_index < active_hud_layout.elements.size();
                if (drag_valid) {
                    float mouse_x = 0.0f;
                    float mouse_y = 0.0f;
                    (void)SDL_GetMouseState(&mouse_x, &mouse_y);
                    int const percent =
                        unbound::playbackPercentAtFraction(unbound::render::speedBarFraction(
                            active_hud_layout.elements[*scrub_speed_index], hud_w, hud_h, mouse_x));
                    if (percent != scrub_last_percent) {
                        scrub_last_percent = percent;
                        send_hud_speed(percent);
                    }
                } else {
                    scrub_speed_index.reset();
                }
            }
        }
        // Unwrapped once for the render/interp bookkeeping below, which is
        // kept in raw int64 nanoseconds (render-side timing is out of the
        // physics-units migration's scope -- see common/units.hpp).
        std::int64_t const snapshot_ns = unbound::toNanos(local_view.world_tick);

        // Dead or bodiless -- "triggers the respawn screen": reuses the
        // same bird's-eye picker bind_respawn (default K) opens manually,
        // rather than a separate death screen, since the dead ego simply isn't
        // worth rendering until a fresh respawn picks a new spawn point/suit.
        // "No body" (unspawned client / any pruned dead agent, the host ego
        // included) is explicit via has_body.
        // A genuinely-alive snapshot clears the respawn latch; otherwise, if
        // we're playing and dead and not mid-respawn, the ego died -> send
        // it to the same bird's-eye picker. Level check + latch, not a
        // falling edge -- see awaiting_respawn's declaration for why.
        // The server has two bodiless spectators: the one who ASKED to watch
        // (F8) and the one who simply has not finished the join funnel yet.
        // Only the first gets the spectator cameras; the second belongs in the
        // map overview, where the funnel's remaining steps live.
        join_funnel.has_body = local_view.has_body;
        // The spectator sentinel never overwrites the last playable team: an
        // id-less joiner's server_team starts at the sentinel too, and a
        // watcher's is the sentinel by design -- neither should erase what
        // picking_team()/the spawn-zone rule fall back to.
        if (unbound::ui::teamPlayable(local_view.server_team, join_funnel.team_count)) {
            server_team = local_view.server_team;
        }
        // Adopts the server's answer to a pending auto-join (F5 / Auto
        // button): once it is a playable team, the funnel advances exactly
        // like a manual pick just landed.
        (void)unbound::ui::adoptServerTeam(&join_funnel, local_view.server_team);
        if (local_view.forced_team_moves != seen_forced_team_moves) {
            seen_forced_team_moves = local_view.forced_team_moves;
            (void)unbound::ui::adoptForcedTeam(&join_funnel, local_view.server_team);
        }
        // Keyed on the local pick plus "no body", not on the server's spectator
        // sentinel: a joiner that has never spawned has no agent id yet, so the
        // server has no team to move -- but it is just as bodiless, and F8 must
        // give it the same cameras.
        bool const watching = join_funnel.watching && !local_view.has_body;
        // The AUTHORITATIVE answer (session-published bodiless_kind), used for
        // the level-check state below -- distinct from `watching` above (this
        // client's own intent, used only to edge-detect a fresh F8/team pick).
        // A kill-cam is watched with the spectator cameras too (camera keys, look
        // button, HUD, the followed agent's panels), whatever the live body does meanwhile. The
        // camera as it was is kept here before the edge below resets it, and restored when the
        // kill-cam goes. The death zoom-out draws the world as
        // for a spectator too (its camera is the zoom's override).
        bool const killcam_entering = killcam_on && !shown_killcam_death_ns.has_value();
        bool const killcam_leaving = !killcam_on && shown_killcam_death_ns.has_value();
        if (killcam_entering) camera_before_killcam = spectator_camera;
        bool const server_watching =
            unbound::ui::usesSpectatorCameras(local_view.has_body, local_view.bodiless_kind) ||
            killcam_on || death_zoom.has_value();
        if (server_watching != spectating || watching != watching_cameras) {
            spectating = server_watching;
            watching_cameras = watching;
            // No body to frame: the spectator cameras start in free fly from wherever they
            // were (3D backend only -- ISSUE 26-08-04-02); the player's own F5 fly ends.
            spectate = unbound::ui::SpectateState{};
            spectator_camera.freeFly();
            fly_active = false;
            if (watching) {
                map_edit_mode = false;
                app_mode = unbound::AppMode::k_playing;
            }
        }
        // Entering a kill-cam: the killer's first person, in play (a spawn screen or a grace
        // waiting for it gives way). Leaving: the camera comes back as it was; a kill-cam that
        // ended on its own (the shell did not leave it) lands as land_after_death says.
        bool const killcam_ended_on_its_own = view->killcam.ends != seen_killcam_ends;
        seen_killcam_ends = view->killcam.ends;
        if (killcam_entering) {
            shown_killcam_death_ns = view->killcam.death_time_ns;
            if (!killcam_shown_at_ns.has_value()) killcam_shown_at_ns = now_ns;
            spectator_camera.followInstant(view->killcam.viewer_id,
                                           unbound::ui::FollowView::k_first);
            killcam_grace_until_ns.reset();
            have_live_pick = false;
            map_pan_active = false;
            map_edit_mode = false;
            app_mode = unbound::AppMode::k_playing;
        }
        if (killcam_leaving) {
            bool const left_by_shell = dismissed_killcam_death_ns == shown_killcam_death_ns;
            shown_killcam_death_ns.reset();
            if (camera_before_killcam.has_value()) spectator_camera = *camera_before_killcam;
            camera_before_killcam.reset();
            spectate = unbound::ui::SpectateState{};
            if (killcam_ended_on_its_own && !left_by_shell) land_after_death();
        }
        // A replay starts on its recorded viewer, in first person, the first frame that viewer is
        // a followable agent; the spectator keys take over from there as
        // for any watcher.
        if (replay_mode && !replay_follow_started && spectating && renderer->supportsMouselook() &&
            view->replay_playback.viewer.has_value()) {
            unbound::ui::SpectateState const on_viewer{true, view->replay_playback.viewer};
            if (unbound::ui::followedAgent(bots, on_viewer) != nullptr) {
                spectator_camera.followInstant(*view->replay_playback.viewer,
                                               unbound::ui::FollowView::k_first);
                replay_follow_started = true;
            }
        }
        // The spectator camera keys and the click pick, applied in the
        // order they were pressed; a dead or departed target is the camera's own business
        // (SpectatorCamera::step).
        if (spectating && renderer->supportsMouselook()) {
            bool const teamless = view->team_count == 0;
            bool const on_agent = spectate.following || spectator_camera.flyingToAgent() ||
                                  spectator_camera.awaiting();
            unbound::ui::FollowView const team_view =
                on_agent ? spectator_camera.followView() : unbound::ui::FollowView::k_first;
            auto const go_to = [&](std::optional<std::uint64_t> agent_id, bool fly) {
                if (!agent_id.has_value()) return;
                if (fly) {
                    spectator_camera.flyToAgent(*agent_id, team_view);
                } else {
                    spectator_camera.followInstant(*agent_id, team_view);
                }
            };
            auto const step_team = [&](std::uint8_t team, int direction, bool fly) {
                go_to(unbound::ui::nextInTeam(bots, team, teamless, spectator_camera.target(),
                                              direction),
                      fly);
            };
            for (SpectatorCommand const& command : spectator_commands) {
                switch (command.kind) {
                    case SpectatorCommandKind::k_next_team_1:
                        step_team(1, +1, command.shift);
                        break;
                    case SpectatorCommandKind::k_next_team_2:
                        step_team(2, +1, command.shift);
                        break;
                    case SpectatorCommandKind::k_prev_team_1:
                        step_team(1, -1, command.shift);
                        break;
                    case SpectatorCommandKind::k_prev_team_2:
                        step_team(2, -1, command.shift);
                        break;
                    case SpectatorCommandKind::k_top:
                        if (command.shift) {
                            spectator_camera.flyToTop();
                        } else {
                            spectator_camera.topView();
                        }
                        break;
                    case SpectatorCommandKind::k_first_person:
                        spectator_camera.setFollowView(unbound::ui::FollowView::k_first);
                        break;
                    case SpectatorCommandKind::k_third_person:
                        spectator_camera.setFollowView(unbound::ui::FollowView::k_third);
                        break;
                    case SpectatorCommandKind::k_freelook:
                        spectator_camera.setFollowView(unbound::ui::FollowView::k_freelook);
                        break;
                    case SpectatorCommandKind::k_toggle_free:
                        if (on_agent) {
                            spectator_camera.freeFly();
                        } else {
                            unbound::ui::SpectateState const last{true, last_followed_id};
                            std::optional<std::uint64_t> const back_to =
                                unbound::ui::followedAgent(bots, last) != nullptr
                                    ? last_followed_id
                                    : unbound::ui::nextSpectateTarget(bots, std::nullopt);
                            if (back_to.has_value()) {
                                spectator_camera.followInstant(*back_to,
                                                               spectator_camera.followView());
                            }
                        }
                        break;
                    case SpectatorCommandKind::k_next:
                        spectator_camera.cycleNext(bots);
                        break;
                }
            }
            bool const pick_mode =
                spectator_camera.mode() == unbound::ui::SpectatorMode::k_top ||
                spectator_camera.mode() == unbound::ui::SpectatorMode::k_free_fly;
            if (spectator_click.has_value() && pick_mode) {
                std::optional<unbound::Ray3d> const ray =
                    renderer->cursorRay(spectator_click->first, spectator_click->second);
                std::optional<std::uint64_t> const picked =
                    ray.has_value()
                        ? unbound::ui::pickAgentAlongRay(*ray, bots, unbound::ui::k_pick_radius_mm)
                        : std::nullopt;
                if (picked.has_value()) {
                    spectator_camera.flyToAgent(*picked, unbound::ui::FollowView::k_first);
                }
            }
        }
        // The death edge (a body last frame, none now) always publishes the held
        // re-spawn at the remembered spot and loadout after a real spawn -- whether or not a
        // kill-cam is already running (on a listen host it starts in the very tick the body
        // disappears), and for K's suicide too. Only the
        // screen depends on the kill-cam: kept in play under one, or for the grace where one can
        // still follow (a kill-cam lead of 0 runs none), else where land_after_death lands.
        bool const death_edge = ego_had_body_last_frame && !local_view.has_body &&
                                !tutorial_active && !join_funnel.watching;
        ego_had_body_last_frame = local_view.has_body;
        if (death_edge) {
            map_edit_mode = false;
            bool const held_respawn =
                had_real_spawn && remembered_spawn.has_value() &&
                publish_respawn(remembered_spawn->origin, remembered_spawn->direction);
            // ISSUE 26-09-30-35 Held re-spawn published without a death or stale
            automatic_respawn_in_flight = held_respawn;
            death_respawn_published = held_respawn;
            bool const killcam_can_follow =
                killcam_possible &&
                unbound::toNanos(unbound::app::killCamLead(
                    unbound::spawnHoldFromDelay(session_respawn_delay_s()))) > 0;
            if (app_mode == unbound::AppMode::k_playing && !killcam_on) {
                if (held_respawn && killcam_can_follow) {
                    killcam_grace_until_ns = now_ns + unbound::app::k_killcam_start_grace_ns;
                } else {
                    land_after_death();
                }
            }
        }
        // A rise of the session's local death count is a death
        // of the local player. With the 3D backend and `kill_cam` on, a suicide zooms out at once
        // from where the body last stood; a crater's zoom waits for its replay to end on its own
        // (or for the grace to pass without one); a kill by another never zooms.
        if (view->local_death.count != seen_local_deaths) {
            seen_local_deaths = view->local_death.count;
            unbound::app::DeathCause const cause = view->local_death.cause;
            if (!tutorial_active && !replay_mode && !join_funnel.watching &&
                renderer->supportsMouselook() &&
                unbound::app::deathZoomFollows(cause, config.kill_cam)) {
                unbound::CameraPose const start =
                    unbound::ui::deathZoomStartPose(last_ego_pos_mm, last_body_yaw);
                if (cause == unbound::app::DeathCause::k_suicide) {
                    start_death_zoom(start, now_ns);
                } else {
                    pending_crater_zoom = start;
                }
            }
        }
        // A release latched in play fires the moment the held body is ready; it lapses once no
        // re-spawn waits or the shell left play.
        if (spawn_release_latched) {
            if (!(held_for_release() || automatic_respawn_in_flight) ||
                app_mode != unbound::AppMode::k_playing || killcam_on) {
                spawn_release_latched = false;
            } else if (view->local.spawn_release_ready) {
                spawn_release_latched = false;
                release_spawn(std::nullopt);
            }
        }
        // A loadout picked on the spawn screen while the body waits for SPAWN NOW re-spawns it
        // held at the remembered spot with the new loadout, restarting the hold.
        if (loadout_repick_pending) {
            loadout_repick_pending = false;
            if (held_for_release() && remembered_spawn &&
                app_mode == unbound::AppMode::k_birds_eye_select_spawn && !map_edit_mode) {
                (void)publish_respawn(remembered_spawn->origin, remembered_spawn->direction);
            }
        }
        if (local_view.has_body) had_real_spawn = true;
        if (local_view.has_body && snapshot.live.vitals.armor > 0) {
            awaiting_respawn = false;
            automatic_respawn_in_flight = false;
            // A body can also arrive without a pick of our own -- a duel
            // promotion respawns us server-side -- so leave the picker the
            // moment one does. A map opened deliberately while alive
            // (map_edit_mode) is not a respawn picker and stays put. Nor does a body held
            // until SPAWN NOW: the spawn screen stays until the release or a new
            // pick.
            if (app_mode != unbound::AppMode::k_playing && !map_edit_mode && !held_for_release()) {
                app_mode = unbound::AppMode::k_playing;
            }
        } else if (!tutorial_active && app_mode == unbound::AppMode::k_playing &&
                   !awaiting_respawn && !automatic_respawn_in_flight && !join_funnel.watching &&
                   !killcam_on && !killcam_grace_until_ns.has_value() && !death_zoom.has_value() &&
                   !pending_crater_zoom.has_value()) {
            // Bodiless and not watching by choice: a death, or a join funnel
            // still owing a step -- both belong in the map overview. A confirmed spawn is never
            // bodiless for long: awaiting_respawn is what covers the brief window between
            // publishing the RespawnRequest and the first snapshot showing the (held) body.
            // The invariant that keeps a player who owes a team,
            // a loadout or a spot on the spawn screen, once no after-death view is on screen.
            open_spawn_screen();
        }
        if (killcam_grace_until_ns.has_value() && !killcam_on &&
            now_ns >= *killcam_grace_until_ns) {
            killcam_grace_until_ns.reset();
            if (app_mode == unbound::AppMode::k_playing) land_after_death();
        }
        // A crater's zoom-out starts once no kill-cam is on
        // screen or still awaited, in play. The zoom-out ends when the shell leaves play or the
        // spectator cameras' backend, when the player watches, and at the respawn: a live body
        // after the dead one went (or was held).
        if (pending_crater_zoom.has_value() && !killcam_on && !killcam_grace_until_ns.has_value() &&
            app_mode == unbound::AppMode::k_playing) {
            start_death_zoom(*pending_crater_zoom, now_ns);
            pending_crater_zoom.reset();
        }
        if (death_zoom.has_value()) {
            if (app_mode != unbound::AppMode::k_playing || !renderer->supportsMouselook() ||
                join_funnel.watching) {
                death_zoom.reset();
            } else if (!local_view.has_body || held_for_release()) {
                death_zoom->body_gone = true;
            } else if (death_zoom->body_gone) {
                death_zoom.reset();
            }
        }
        // The gate's clock (killcam_shown_at_ns): set on the first frame an after-death view is on
        // screen, kept across a crater's hand-over from its replay to the zoom-out, cleared once
        // neither is on screen nor coming.
        if (killcam_on || death_zoom.has_value()) {
            if (!killcam_shown_at_ns.has_value()) killcam_shown_at_ns = now_ns;
        } else if (!pending_crater_zoom.has_value()) {
            killcam_shown_at_ns.reset();
        }
        // Track the ego's last live position -- the anchor for the re-clamp
        // plane when leaving a mouselook view for side (see leave_mouselook) -- and its view yaw
        // (the mouselook heading, or the slice direction in side view): where a death zoom-out
        // starts from.
        if (local_view.has_body) {
            last_ego_pos_mm = feetMm(snapshot);
            last_body_yaw = view_mode != unbound::ViewMode::k_side
                                ? look_heading_yaw
                                : std::atan2(active_slice.direction.y, active_slice.direction.x);
        }
        // ISSUE 26-09-30-38 Sound mute off-by-one, reversed-event race, spin voice, zoom listener
        // Publish the listener pose for the sound thread's 3D placement. Not
        // spectating: the ego's own world position + the heading it faces (the
        // mouselook yaw, or the slice direction in side view) -- unchanged.
        // Spectating: unbound::ui::listenerPose picks the followed agent's
        // position (at the follow camera's yaw) or the spectator camera's own
        // pose (free fly, top view, fly-to; last frame's) instead, so audio comes
        // from where the spectator is actually watching, not the ego's last live
        // spot. Panning/attenuation track this.
        {
            double const facing_yaw =
                view_mode != unbound::ViewMode::k_side
                    ? look_heading_yaw
                    : std::atan2(active_slice.direction.y, active_slice.direction.x);
            unbound::ListenerPose ego_pose{
                .position =
                    unbound::SoundVec3{last_ego_pos_mm.x, last_ego_pos_mm.y, last_ego_pos_mm.z},
                .facing_yaw = facing_yaw};
            if (local_view.has_body) {
                ego_pose.velocity = unbound::toSoundVelocity(snapshot.live.body.velocity);
                ego_pose.agent_id = snapshot.spawn.agent_id;
            }
            unbound::CameraPose const free_pose = spectating ? spectator_camera.pose() : fly_pose;
            unbound::ListenerPose const fly_listener{
                .position = unbound::SoundVec3{free_pose.position_mm.x, free_pose.position_mm.y,
                                               free_pose.position_mm.z},
                .facing_yaw = free_pose.yaw_rad};
            listener_buffer.publish(unbound::ui::listenerPose(
                bots, spectate, spectating, spectator_look_yaw, fly_listener, ego_pose));
        }

        // Stamp when this snapshot's tick first showed up (steady now_ns), so
        // the backend can glide the projectile head across the tick.
        if (snapshot_ns != last_snapshot_ns) {
            snapshot_arrival_ns = now_ns;
            last_snapshot_ns = snapshot_ns;
        }

        ++frame_count;
        auto const now = std::chrono::steady_clock::now();
        double const elapsed = std::chrono::duration<double>(now - fps_window_start).count();
        if (elapsed >= 1.0) {
            fps = frame_count / elapsed;
            frame_count = 0;
            fps_window_start = now;
        }

        bool const playing = app_mode == unbound::AppMode::k_playing;
        bool const connecting = app_mode == unbound::AppMode::k_connecting;
        // The refusal belongs to one visit to the picker: back in play, it is
        // spent -- reopening the map must not greet the player with it.
        if (playing) spawn_pick_refused = unbound::SpawnPickRefusal::k_none;

        // ImGui frame: the backend starts it, the shell submits its own
        // windows (settings menu / loadout / respawn), then drawFrame draws the
        // HUD + world and runs ImGui::Render internally.
        renderer->beginFrame();

        if (connecting) {
            unbound::app::drawConnectingBox(net.host_address, net.port, window_width, window_height,
                                            view->connect);
        }

        // The modal settings menu, drawn before the HUD so it always sits on
        // top. A domain LOAD that touches `input` re-applies bindings
        // immediately, same as a capture-widget rebind above. Closing it (X
        // or key) restores mouselook capture through next frame's
        // wantsRelativeMouse reconciliation.
        if (config_menu.open) unbound::app::drawModalDim();
        bool open_hud_browser = false;
        bool open_loadout_screen_from_menu = false;
        unbound::app::TimeScale menu_time_scale = time_scale;
        if (unbound::app::drawConfigMenu(&config_menu, &config, hud_layout.errors,
                                         &open_hud_browser, &open_loadout_screen_from_menu,
                                         &menu_time_scale, net.mode == NetMode::k_local)) {
            apply_bindings();
        }
        set_time_scale(menu_time_scale);
        // The loadouts section's "Open loadout screen" button: close
        // this menu and open the loadout screen the same way bind_loadout_screen (N) does. Inert
        // while a replay plays, like N.
        if (replay_mode) open_loadout_screen_from_menu = false;
        if (open_loadout_screen_from_menu) config_menu.open = false;
        if (open_loadout_screen_from_menu) {
            loadout_screen.open = true;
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
        // The hud domain's live re-read: about once a second, re-resolve the active hud file from
        // active.cfg (a save-as may have switched it), poll it and fold an external (browser-panel)
        // edit into `config`. Every frame (cheap: 64 short-string compares), recompute the lines
        // off `config` and reparse the layout if they changed -- this also covers the in-game HUD
        // tab's own edits (StringField typing, the colour picker) applying live, no separate
        // signal needed.
        if (frame_start - last_hud_poll_time >= std::chrono::seconds(1)) {
            last_hud_poll_time = frame_start;
            std::error_code ec;
            std::string const current_hud_file_path = active_hud_file_path();
            if (current_hud_file_path != hud_file_path) {
                hud_file_path = current_hud_file_path;
                hud_file_last_write = {};
            }
            std::filesystem::file_time_type const write_time =
                std::filesystem::last_write_time(hud_file_path, ec);
            if (!ec && write_time != hud_file_last_write) {
                hud_file_last_write = write_time;
                std::ifstream file(hud_file_path);
                std::ostringstream text;
                if (file) text << file.rdbuf();
                unbound::DomainParseResult const result = unbound::parseGameConfigDomain(
                    unbound::ConfigSection::k_hud, text.str(), unbound::GameConfig{});
                copyHudDomainFields(result.config, &config);
            }
            std::filesystem::file_time_type const crosshair_write_time =
                std::filesystem::last_write_time(crosshair_path, ec);
            if (!ec && crosshair_write_time != crosshair_file_last_write) {
                crosshair_file_last_write = crosshair_write_time;
                crosshair_set = loadCrosshairSet(crosshair_path);
            }
        }
        {
            std::array<std::string, 64> const current_spectator_hud_lines =
                unbound::app::spectatorHudLinesFromConfig(config);
            if (current_spectator_hud_lines != last_spectator_hud_lines) {
                last_spectator_hud_lines = current_spectator_hud_lines;
                unbound::render::HudLayout parsed =
                    unbound::render::parseHudLayout(last_spectator_hud_lines);
                logHudLayoutErrors(parsed.errors);
                spectator_hud_layout = std::move(parsed);
                scrub_timeline_index.reset();
                scrub_speed_index.reset();
            }
            std::array<std::string, 64> const current_hud_lines = hudLinesFromConfig(config);
            if (current_hud_lines != last_hud_lines) {
                last_hud_lines = current_hud_lines;
                hud_layout = unbound::render::parseHudLayout(last_hud_lines);
                logHudLayoutErrors(hud_layout.errors);
                std::string const current_crosshair_name =
                    unbound::app::crosshairNameFromLayout(hud_layout);
                if (current_crosshair_name != crosshair_name) {
                    crosshair_name = current_crosshair_name;
                    crosshair_path = config_dir + "/" + unbound::crosshairFileName(crosshair_name);
                    crosshair_set = loadCrosshairSet(crosshair_path);
                    std::error_code crosshair_ec;
                    crosshair_file_last_write =
                        std::filesystem::last_write_time(crosshair_path, crosshair_ec);
                }
            }
        }

        // The modal loadout screen, same dim-backdrop-then-window pattern as the settings menu
        // above. Select applies the row's own (possibly unsaved) Loadout through the same
        // choose_loadout the funnel keys/panel use; closing it restores mouselook capture through
        // next frame's wantsRelativeMouse reconciliation.
        if (loadout_screen.open) unbound::app::drawModalDim();
        unbound::app::drawLoadoutScreen(
            &loadout_screen, &config, config_dir,
            [&](int index, unbound::Loadout const& loadout) { choose_loadout(index, loadout); });

        // Chat overlay (top-left, stacked under the fps/ping readout so it
        // never competes with the bottom-left status bars): the recent lines
        // the server delivered, fading out with age, plus the input field
        // while it is open. Every string here is player-authored, so it only
        // ever reaches ImGui as TEXT, never as a format string.
        {
            // The viewer's own team for chatLineColor's scope check -- a
            // spectator's "team" is k_spectator_team itself, matching how the
            // server scopes a k_team line's recipients (GameServer::
            // chatVisibleTo): a spectating viewer unlocks every team's chat.
            std::uint8_t const own_team = spectating && !killcam_on && !death_zoom.has_value()
                                              ? unbound::k_spectator_team
                                              : snapshot.spawn.team_id;
            // Ages on the session's own steady_clock epoch (session.cpp's
            // nowNs(), the convention `received_at_ns` is stamped in), never
            // `now_ns` -- that one is relative to this loop's own start_time,
            // a different clock that made age_s come out large-negative and
            // left a line to fall off the ring instead of fading. Same
            // convention the hit marker and match banner compare against.
            // While the input field is open, chatOverlayLinesFrom's own chat_input_open holds
            // every line at alpha 1 without reading chat_now_ns at all.
            std::int64_t const chat_now_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start.time_since_epoch())
                    .count();
            std::vector<unbound::ui::ChatOverlayLine> const chat_lines =
                unbound::ui::chatOverlayLinesFrom(*view->chat, roster, *view->stats, own_team,
                                                  chat_now_ns, &chatScopeColor, chat_input_open);
            // The chat window's rect comes from the layout's first ENABLED `chat` element -- none
            // (missing or every one disabled) hides chat entirely, same as any other element type.
            unbound::render::HudElement const* chat_element = nullptr;
            for (unbound::render::HudElement const& element : active_hud_layout.elements) {
                if (element.enabled && element.type == unbound::render::HudElementType::k_chat) {
                    chat_element = &element;
                    break;
                }
            }
            bool const any_visible =
                chat_element != nullptr && (chat_input_open || !chat_lines.empty());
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
                                 (chat_input_open ? 0 : ImGuiWindowFlags_NoInputs));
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
                        // A spectator's all-chat line is called out the same
                        // way a team line is -- "(spec)" in the same yellow.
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
                if (chat_input_open) {
                    ImGui::TextUnformatted(chat_scope == unbound::ChatScope::k_team ? "team:"
                                                                                    : "all:");
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(-1.0f);
                    if (!ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
                    // ISSUE 26-09-20-06 Fix Alt+Enter chat, Escape repeat and mouse capture timing
                    if (ImGui::InputText("##chat_input", chat_draft.data(), chat_draft.size(),
                                         ImGuiInputTextFlags_EnterReturnsTrue)) {
                        send_chat_line();
                    }
                }
                ImGui::End();
            }
        }

        // Map-select loadout picker: a clickable alternative to the 1-9
        // keys (both stay live -- the key handler above sets the same
        // pending_loadout this does, reading the same saved config via
        // loadoutFromConfig). Names/suits come from the loadouts config
        // domain (app/loadout_config.hpp), not a duplicated string literal.
        // Anchored by its top-right corner to the viewport's
        // top-right (pivot (1,0)) at the funnel dialog column's FIXED width
        // (k_funnel_dialog_width_px -- the join prompt below shares both the
        // edge and the width, see joinPromptAnchorY); play mode's own top-right
        // HUD widget never shows at the same time as this (map_select only),
        // so there's no collision. `loadout_panel_shown`/`loadout_panel_height_px`
        // feed the join prompt's own stacking decision below.
        // A refused M/Escape on the spawn screen nags for
        // ui::k_spawn_exit_nag_ns -- the join prompt names what is owed, the own zones blink.
        bool const spawn_exit_nagging =
            spawn_exit_refused_at_ns.has_value() &&
            now_ns - *spawn_exit_refused_at_ns < unbound::ui::k_spawn_exit_nag_ns;
        bool const loadout_panel_shown =
            !config_menu.open && !loadout_screen.open && !playing && !connecting;
        float loadout_panel_height_px = 0.0f;
        if (loadout_panel_shown) {
            unbound::app::FunnelPanelActions const funnel_panel_actions{
                request_team, request_auto_team, request_spectate,
                [&](int index, unbound::Loadout const&) { choose_loadout_by_index(index); },
                open_settings_menu};
            loadout_panel_height_px = unbound::app::drawFunnelPanel(
                join_funnel, config, pending_loadout_index, window_width, funnel_panel_actions);
        }

        // The join funnel's prompt: a fixed top-right window stacked directly
        // under the Loadout panel above (funnel_dialog_layout.hpp's
        // joinPromptAnchorY), naming the step the funnel is waiting on right
        // next to the dialog that owes it. Submitted here with the shell's
        // other ImGui windows, so BOTH backends draw it. A complete funnel
        // resolves to a show-false prompt and draws nothing; playing (even
        // held) has its own countdown text instead, so the spawn step's
        // prompt stands down once the spawn is confirmed.
        if (!config_menu.open && !connecting && !playing) {
            // ISSUE 26-09-13-03 Place join and team prompts clear of map zones and the map
            float const join_prompt_anchor_y = unbound::ui::joinPromptAnchorY(
                loadout_panel_shown, loadout_panel_height_px, k_loadout_panel_margin_px,
                k_loadout_panel_margin_px);
            // Mouse-only confirm: the current selection is whatever a click/Enter/bind_respawn
            // would confirm right now -- always the remembered spawn (a live drag confirms on its
            // own mouse-up, so there is nothing else the button could mean mid-drag). Disabled
            // with nothing to confirm (fresh install, never spawned yet, and nothing picked).
            unbound::render::SpawnConfirmSpec const confirm_spec{
                true, remembered_spawn.has_value() && unbound::ui::canRequestSpawn(join_funnel),
                map_edit_mode ? "Set Spawn" : "Spawn Here", [&] {
                    if (remembered_spawn) {
                        confirm_respawn(remembered_spawn->origin, remembered_spawn->direction);
                    }
                }};
            unbound::render::drawJoinPrompt(
                spawn_exit_nagging
                    ? unbound::ui::spawnExitRefusedPrompt(unbound::ui::joinStage(join_funnel),
                                                          join_funnel.team_count > 0)
                    : unbound::ui::spawnPickPromptFor(unbound::ui::joinStage(join_funnel),
                                                      join_funnel.team_count > 0,
                                                      spawn_pick_refused),
                window_width, window_height, join_prompt_anchor_y, confirm_spec);
        }

        // The tutorial checklist panel: submitted here with the shell's
        // other ImGui windows, so both backends draw it. The pressed-keys overlay is the `keymap`
        // HUD element.
        if (tutorial_active) {
            unbound::render::drawTutorialPanel(tutorial_view, tutorial_key_names, window_width,
                                               window_height);
        }

        // The tutorial's key-setup walkthrough: submitted here with
        // the shell's other ImGui windows, so both backends draw it; drawKeyPickerPanel itself
        // draws nothing while `key_picker` is idle or done.
        {
            unbound::app::KeyPickerActions const key_picker_actions{
                [&](bool choose_own) {
                    unbound::app::keyPickerAnswerOffer(&key_picker, &config, choose_own);
                },
                [&](bool set_rest) {
                    unbound::app::keyPickerAnswerOfferRest(&key_picker, set_rest);
                }};
            unbound::app::drawKeyPickerPanel(key_picker, config, window_width, window_height,
                                             key_picker_actions);
        }

        // The tutorial's WELCOME dialog and teaching popups, over the
        // modal dim; their results reach TutorialShell::update on the next frame.
        if (tutorial_shell.nameDialogOpen()) {
            if (!tutorial_name_dialog_seeded) {
                tutorial_name_dialog_seeded = true;
                tutorial_name_dialog.suit_rgb = {
                    static_cast<float>(config.player_color_r) / 255.0f,
                    static_cast<float>(config.player_color_g) / 255.0f,
                    static_cast<float>(config.player_color_b) / 255.0f};
                tutorial_name_dialog.effect_rgb = {
                    static_cast<float>(config.effect_color_r) / 255.0f,
                    static_cast<float>(config.effect_color_g) / 255.0f,
                    static_cast<float>(config.effect_color_b) / 255.0f};
            }
            if (!config_menu.open && !loadout_screen.open) unbound::app::drawModalDim();
            if (std::optional<unbound::app::NameDialogResult> result =
                    unbound::app::drawTutorialNameDialog(&tutorial_name_dialog, window_width,
                                                         window_height)) {
                tutorial_name_confirmed = std::move(result);
            }
        } else if (std::optional<unbound::ui::TutorialPopup> const popup =
                       tutorial_shell.currentPopup()) {
            if (!config_menu.open && !loadout_screen.open) unbound::app::drawModalDim();
            if (unbound::app::drawTutorialPopup(*popup, tutorial_shell.popupDismissible(),
                                                window_width, window_height)) {
                tutorial_popup_dismissed = true;
            }
        }

        // Spawn-hold countdown: the authoritative hold read straight off the snapshot (no local
        // timer) while the (possibly held) body exists, or "Spawning..." for the brief
        // window between publishing a confirmed RespawnRequest and the first snapshot showing it
        // (never for the automatic held re-spawn a death or K published, which the server may
        // refuse -- automatic_respawn_in_flight). Centered near the bottom, where the confirm
        // button sat.
        if (!config_menu.open) {
            std::int64_t const hold_ns =
                unbound::toNanos(snapshot.live.vitals.spawn_hold_remaining_ns);
            bool const holding = local_view.has_body && hold_ns > 0 && !spawn_button_shown;
            bool const in_flight =
                awaiting_respawn && !automatic_respawn_in_flight && !local_view.has_body;
            if (holding || in_flight) {
                ImGui::SetNextWindowPos(
                    ImVec2(static_cast<float>(window_width) * 0.5f,
                           static_cast<float>(window_height) - k_loadout_panel_margin_px),
                    ImGuiCond_Always, ImVec2(0.5f, 1.0f));
                ImGui::Begin("SpawnCountdown", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                 ImGuiWindowFlags_NoInputs);
                if (holding) {
                    ImGui::Text("Spawning in %.1f s", static_cast<double>(hold_ns) / 1e9);
                } else {
                    ImGui::TextUnformatted("Spawning...");
                }
                ImGui::End();
            }
        }

        // Live identity: a menu edit to name/color/effect_color (or a `player`
        // domain load) diffs against the last-published local_identity, so it
        // takes effect immediately -- the ego's own capsule/trail tint here,
        // and (via identity_buffer) the running session's roster, so remote
        // peers and the scoreboard see it too. No restart needed.
        if (config.player_name != local_identity.name ||
            config.player_color_r != local_identity.color_r ||
            config.player_color_g != local_identity.color_g ||
            config.player_color_b != local_identity.color_b ||
            config.effect_color_r != local_identity.effect_r ||
            config.effect_color_g != local_identity.effect_g ||
            config.effect_color_b != local_identity.effect_b) {
            // The uid is not menu-editable, but it must survive a name/color
            // edit -- rebuilding without it would silently drop the identity.
            local_identity = unbound::PlayerIdentity{
                config.player_name,    config.player_color_r,
                config.player_color_g, config.player_color_b,
                config.effect_color_r, config.effect_color_g,
                config.effect_color_b, unbound::parsePlayerUid(config.player_uid)};
            player_color =
                rgbColor(config.player_color_r, config.player_color_g, config.player_color_b);
            player_effect_color =
                rgbColor(config.effect_color_r, config.effect_color_g, config.effect_color_b);
            unbound::shell::issue(request_ids, frame_requests,
                                  unbound::IdentityRequest{0, local_identity});
        }

        // Live master volume: a menu edit (or a `graphics` domain load)
        // republishes to the sound thread the moment it differs from what was
        // last published -- no restart needed, unlike the rest of `graphics`.
        if (config.master_volume_percent != local_master_volume_percent) {
            local_master_volume_percent = config.master_volume_percent;
            master_volume_buffer.publish(volume_gain(local_master_volume_percent));
        }
        // Same for the per-cue volumes (hit, hit confirm, getting hit).
        if (config.hit_sound_percent != local_kind_percents[0] ||
            config.hit_confirm_sound_percent != local_kind_percents[1] ||
            config.getting_hit_sound_percent != local_kind_percents[2]) {
            local_kind_percents = {config.hit_sound_percent, config.hit_confirm_sound_percent,
                                   config.getting_hit_sound_percent};
            kind_volumes_buffer.publish(kind_volumes_of(config));
        }

        // Sub-tick render smoothing: agents glide between authoritative ticks
        // by the wall-clock fraction into the current tick, exactly as the
        // projectile head does below. Presentation only -- the HUD reads the raw
        // snapshot; the scene's drawn body/plate/effects and the spectator
        // camera's follow pose use this.
        std::int64_t const tick_wall_ns =
            unbound::app::tickWallPeriodNs(time_scale, unbound::k_physics_tick_ns);
        double sub_tick_frac = unbound::subTickFraction(now_ns, snapshot_arrival_ns, tick_wall_ns);
        if (snapshot_ns == sub_tick_frac_snapshot_ns) {
            sub_tick_frac = std::max(sub_tick_frac, last_sub_tick_frac);
        }
        sub_tick_frac_snapshot_ns = snapshot_ns;
        last_sub_tick_frac = sub_tick_frac;

        // The spectator cameras: the destination pose of the agent the
        // camera follows, flies to or awaits is the follow camera's exact pose this frame
        // (app/follow_camera_pose.hpp), so a glide hands over without a cut. Keys and the held
        // look button move free fly and the freelook orbit while no modal owns input. The top view
        // of this map on this frame's display is also the death zoom-out's destination
        //.
        double const top_view_aspect = window_height > 0 ? static_cast<double>(window_width) /
                                                               static_cast<double>(window_height)
                                                         : 16.0 / 9.0;
        unbound::CameraPose const top_view_pose = unbound::ui::topViewPose(
            map.width_m * 1000.0, map.depth_m * 1000.0, map_max_terrain_mm,
            unbound::render::verticalFovRad(fov_target_deg, top_view_aspect), top_view_aspect);
        std::optional<unbound::ui::SpectatorFrame> spectator_frame;
        {
            double const camera_dt_s =
                last_spectator_ns >= 0
                    ? std::min(k_max_camera_dt_s,
                               static_cast<double>(now_ns - last_spectator_ns) / 1e9)
                    : 0.0;
            last_spectator_ns = now_ns;
            if (spectating && renderer->supportsMouselook()) {
                bool const camera_input_live = !config_menu.open && !loadout_screen.open &&
                                               !chat_input_open &&
                                               !unbound::app::keyPickerOpen(key_picker);
                unbound::ui::FlyInput camera_input =
                    camera_input_live ? flyKeysHeld() : unbound::ui::FlyInput{};
                if (camera_input_live && spectator_look_held &&
                    applied_relative_mouse.value_or(false)) {
                    float rel_dx = 0.0f;
                    float rel_dy = 0.0f;
                    SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
                    double const mouse_sensitivity = look_radians_per_pixel();
                    camera_input.look_yaw_rad = -rel_dx * mouse_sensitivity;
                    camera_input.look_pitch_rad = -rel_dy * mouse_sensitivity;
                }
                camera_input.wheel_notches = spectator_wheel_notches;
                unbound::ui::SpectateState const destination_target{true,
                                                                    spectator_camera.target()};
                std::optional<unbound::CameraPose> destination;
                if (unbound::PlayerState const* const agent =
                        unbound::ui::followedAgent(bots, destination_target);
                    agent != nullptr) {
                    destination = unbound::app::followCameraPose(
                        *agent, spectator_camera.followView(), spectator_camera.followLook(*agent),
                        third_port_rig(spectate_port), renderer->thirdPersonDistanceScale(), map,
                        sub_tick_frac);
                }
                spectator_frame =
                    spectator_camera.step(bots, destination, top_view_pose, camera_input,
                                          cameraTuningFrom(config), camera_dt_s);
                spectate = unbound::ui::SpectateState{spectator_frame->follow_id.has_value(),
                                                      spectator_frame->follow_id};
                if (spectate.following) last_followed_id = spectate.target_id;
                spectator_look_yaw = spectator_frame->look_yaw_rad;
            } else {
                spectate = unbound::ui::SpectateState{};
            }
            spectator_wheel_notches = 0.0;
        }

        // Every change of the spectator camera's follow target to an agent
        // (F7, a click pick, the number keys, a kill-cam's or a replay's start) restarts the name
        // announcement; leaving the follow ends it.
        {
            std::optional<std::uint64_t> const follow_target =
                spectating && spectate.following ? spectate.target_id : std::nullopt;
            follow_announcement = unbound::ui::nextFollowAnnouncement(
                follow_announcement, last_follow_target, follow_target, now_ns);
            last_follow_target = follow_target;
        }

        // The agent a spectator follows, if any: the follow camera's anchor and
        // the source of every per-player HUD panel this frame.
        unbound::PlayerState const* const followed =
            spectating ? unbound::ui::followedAgent(bots, spectate) : nullptr;

        // Display name for any agent id (roster name, or a locally-derived bot name) -- shared by
        // the scoreboard, the score element's flag carrier name and the flag announcement feed
        //.
        auto const name_for = [&](std::uint64_t id) -> std::string {
            if (unbound::AgentIdentity const* tag = findTag(roster, id); tag != nullptr) {
                return tag->name;
            }
            for (unbound::PlayerState const& b : bots) {
                if (b.spawn.agent_id == id)
                    return std::string(unbound::botDisplayName(b.spawn.suit_type));
            }
            // Not currently alive: a pruned dead bot has no row in `bots` this frame, so fall
            // back to its remembered suit rather than the anonymous "agent <id>" -- see
            // bot_suit_memory.
            if (auto const it = bot_suit_memory.find(id); it != bot_suit_memory.end()) {
                return std::string(unbound::botDisplayName(it->second));
            }
            return "agent " + std::to_string(id);
        };

        // Always-on match HUD + this frame's round banner + the `score`/`announce` HUD elements'
        // own data: every number here is the server's own (session.cpp's
        // MatchViewState), the shell only resolves team colours, roster names and the fade/
        // ageing. Built here (ahead of HudStateInput) so `HudState::match`
        // can point at it; `scene.match` below is filled from the very same value, never
        // recomputed.
        unbound::MatchHudView match_view;
        std::vector<unbound::HudAnnouncement> announcements;
        std::vector<unbound::HudAnnouncement> event_log;
        {
            unbound::MatchViewState const& match = view->match;
            unbound::MatchHudView& hud_match_view = match_view;
            hud_match_view.mode = match.mode;
            hud_match_view.show = match.round_based || match.team_count > 0;
            switch (match.phase) {
                case unbound::MatchPhase::k_warmup:
                    hud_match_view.phase_name = "warmup";
                    break;
                case unbound::MatchPhase::k_live:
                    hud_match_view.phase_name = "live";
                    break;
                case unbound::MatchPhase::k_intermission:
                    hud_match_view.phase_name = "intermission";
                    break;
            }
            hud_match_view.phase_remaining_s = static_cast<double>(match.phase_remaining_ns) / 1e9;
            hud_match_view.round_index = match.round_index;
            hud_match_view.round_based = match.round_based;
            hud_match_view.overtime = match.overtime != unbound::OvertimeKind::k_none &&
                                      match.phase == unbound::MatchPhase::k_live;
            hud_match_view.front_label.clear();
            if (match.mode == unbound::ModeKind::k_slice_wars && !match.zone_owners.empty()) {
                if (auto const front = unbound::sliceWarsFrontOf(match.zone_owners)) {
                    hud_match_view.front_label = "front: slice " + std::to_string(*front + 1) +
                                                 "/" + std::to_string(match.zone_owners.size());
                }
            }
            for (std::uint8_t team = 1; team <= match.team_count; ++team) {
                hud_match_view.team_scores.push_back(match.team_scores[team]);
                SDL_FColor const c =
                    unbound::teamColor(team).value_or(SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
                hud_match_view.team_colors.push_back(unbound::RenderColor{c.r, c.g, c.b, 1.0f});
            }
            hud_match_view.spectating = spectating && !killcam_on && !death_zoom.has_value();
            for (std::size_t i = 0; i < match.queue.size(); ++i) {
                if (match.queue[i] != match.local_agent_id) continue;
                hud_match_view.queue_position = static_cast<int>(i) + 1;
                break;
            }
            if (match.queue.size() > match.team_count) {
                // name_for is the one hoisted above, shared with
                // the scoreboard, the flag carrier name and the flag announcement feed -- so an
                // unknown id reads "agent <id>" here too, not a second "player <id>" spelling.
                hud_match_view.up_next_name = name_for(match.queue[match.team_count]);
            }
            // Banners age on the session's own steady_clock epoch (nowNs), the
            // same convention the hit marker compares against.
            std::int64_t const banner_now_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start.time_since_epoch())
                    .count();
            unbound::MatchBannerViewer const viewer{match.local_agent_id, match.local_team};
            // The centre banner lives here: the round-
            // taxonomy kinds (0-4) and k_overtime it draws from are exactly the ones
            // ui::announcementsFrom/ui::eventLogFrom skip.
            for (unbound::MatchEventTag const& tag : match.events) {
                double const age_s = static_cast<double>(banner_now_ns - tag.received_at_ns) / 1e9;
                unbound::MatchBanner const banner = unbound::matchBannerFor(tag.event, viewer);
                if (banner.kind == unbound::MatchBannerKind::k_none) continue;
                double const fade = age_s <= unbound::k_match_banner_hold_s
                                        ? 1.0
                                        : 1.0 - (age_s - unbound::k_match_banner_hold_s) /
                                                    unbound::k_match_banner_fade_s;
                if (fade <= 0.0) continue;
                // Newest wins: later entries simply overwrite earlier ones.
                hud_match_view.banner_text = banner.text;
                if (banner.shows_round) {
                    hud_match_view.banner_text += " " + std::to_string(tag.event.round_index + 1);
                }
                hud_match_view.banner_color =
                    unbound::RenderColor{banner.color.r, banner.color.g, banner.color.b, 1.0f};
                hud_match_view.banner_alpha = static_cast<float>(std::clamp(fade, 0.0, 1.0));
            }
            // The `announce` (flag events only) and
            // `eventlog` (everything but the round taxonomy) feeds, newest first, already aged
            // (composed in ui/session_derivations.hpp).
            unbound::render::SpeedUnit const event_speed_unit =
                unbound::render::speedUnitFromToken(config.speed_unit)
                    .value_or(unbound::render::SpeedUnit::k_kmh);
            announcements = unbound::ui::announcementsFrom(
                match.events, roster, bots, bot_suit_memory, match.local_team, banner_now_ns);
            event_log = unbound::ui::eventLogFrom(
                match.events, roster, bots, bot_suit_memory, *view->stats, match.local_agent_id,
                match.local_team, event_speed_unit, banner_now_ns);

            // One FlagStatusView per `flags`, same order, for the `score` element's
            // side columns. carrier_team is the holder's own team_id among this frame's live
            // agents (ego + bots); 0 when the holder is not currently in view.
            for (unbound::FlagState const& flag : flags) {
                unbound::FlagStatusView status;
                status.team_id = flag.spawn.team_id;
                status.phase = flag.live.phase;
                if (flag.live.phase == unbound::FlagPhase::k_carried) {
                    status.carrier_name = name_for(flag.live.holder);
                    status.carrier_team = 0;
                    if (local_view.has_body && snapshot.spawn.agent_id == flag.live.holder) {
                        status.carrier_team = snapshot.spawn.team_id;
                    } else {
                        for (unbound::PlayerState const& b : bots) {
                            if (b.spawn.agent_id == flag.live.holder) {
                                status.carrier_team = b.spawn.team_id;
                                break;
                            }
                        }
                    }
                } else if (flag.live.phase == unbound::FlagPhase::k_flying ||
                           flag.live.phase == unbound::FlagPhase::k_dropped) {
                    status.return_remaining_s =
                        static_cast<double>(unbound::toNanos(flag.live.return_remaining_ns)) / 1e9;
                }
                hud_match_view.flags.push_back(status);
            }
        }

        // --- HUD snapshot for the backend's overlays ---
        unbound::app::ShellHudInputs shell_hud_inputs;
        shell_hud_inputs.spectating = spectating;
        shell_hud_inputs.show_debug_panel = debug_overlay_visible;
        shell_hud_inputs.followed = followed;
        shell_hud_inputs.app_mode = app_mode;
        shell_hud_inputs.pending_suit_type = pending_loadout.suit;
        shell_hud_inputs.fps = fps;
        shell_hud_inputs.max_fps = config.max_render_fps;
        shell_hud_inputs.layout = &active_hud_layout;
        shell_hud_inputs.spectator_layout = spectator_hud_active;
        // The live (held) body is not part of a kill-cam's replayed world -- the
        // past self is among `bots` there.
        bool const ego_in_world = local_view.has_body && !killcam_on;
        if (spectator_hud_active) {
            std::vector<unbound::PlayerState> row_agents;
            if (ego_in_world) row_agents.push_back(snapshot);
            row_agents.insert(row_agents.end(), bots.begin(), bots.end());
            spectator_rows = unbound::ui::buildSpectatorRows(
                row_agents, roster, *view->stats, flags,
                followed != nullptr ? std::optional<std::uint64_t>(followed->spawn.agent_id)
                                    : std::nullopt,
                spectator_rows);
            shell_hud_inputs.spectator_rows = &spectator_rows;
        } else {
            spectator_rows.clear();
        }
        shell_hud_inputs.crosshair = &crosshair_set;
        shell_hud_inputs.keys = hudKeyLevelsFromActionLevels(levels);
        shell_hud_inputs.weapon_keys = weapon_key_labels;
        shell_hud_inputs.key_labels = key_labels;
        // Any modal window drawn above this frame (settings, loadout, the connecting box) hides
        // the gameplay HUD/world overlays underneath it -- see HudState::modal_open's own doc.
        shell_hud_inputs.modal_open = config_menu.open || loadout_screen.open || connecting;
        // Read live every frame (no restart needed): an unrecognised token (should not happen --
        // the config menu only ever writes one of the EnumField's own choices) keeps km/h.
        shell_hud_inputs.speed_unit = unbound::render::speedUnitFromToken(config.speed_unit)
                                          .value_or(unbound::render::SpeedUnit::k_kmh);
        // Bar visibility follows the tutorial's own reveal (health/shield from k_fire, energy
        // from k_building; speed and arm are never hidden) while a tutorial is active; every bar
        // shows in free play. Array order matches HudBarStat: health, shield, energy, speed, arm.
        shell_hud_inputs.bar_stat_visible =
            tutorial_active ? std::array<bool, 5>{tutorial_view.show_health_bars,
                                                  tutorial_view.show_health_bars,
                                                  tutorial_view.show_energy_bar, true, true}
                            : std::array<bool, 5>{true, true, true, true, true};

        // The minimap's world read: ego (when it has a body) plus every bot, in that order --
        // the same split vectors the rest of the render loop already holds. `viewer` is the
        // followed agent when spectating one, else the ego itself when it has a body, else
        // nobody (matches a free-flying spectator's own bodiless HUD).
        overview_agents.clear();
        if (ego_in_world) overview_agents.push_back(snapshot);
        overview_agents.insert(overview_agents.end(), bots.begin(), bots.end());
        std::optional<std::uint64_t> const overview_viewer_agent_id =
            followed != nullptr
                ? std::optional<std::uint64_t>(followed->spawn.agent_id)
                : (ego_in_world ? std::optional<std::uint64_t>(snapshot.spawn.agent_id)
                                : std::nullopt);
        unbound::OverviewFrame const overview_frame = unbound::buildOverviewFrame(
            unbound::OverviewSource{overview_agents, projectiles, explosions, flags,
                                    unbound::tickFromNanos(snapshot_ns), overview_viewer_agent_id},
            map);
        shell_hud_inputs.overview = &overview_frame;
        shell_hud_inputs.overview_terrain = &overview_terrain;
        shell_hud_inputs.overview_structures = &overview_structures;
        shell_hud_inputs.match = &match_view;
        shell_hud_inputs.fov_deg = static_cast<double>(config.fov_deg);
        shell_hud_inputs.announcements = announcements;
        shell_hud_inputs.event_log = event_log;
        if (follow_announcement.has_value()) {
            float const alpha =
                unbound::ui::followAnnouncementAlpha(now_ns - follow_announcement->started_ns);
            if (alpha > 0.0f) {
                shell_hud_inputs.follow_announcement =
                    unbound::FollowAnnouncementView{name_for(follow_announcement->agent_id), alpha};
            }
        }
        unbound::HudState hud_state =
            unbound::app::buildHudState(unbound::app::hudStateInputFrom(*view, shell_hud_inputs));
        // The K/M death prompt replaces the SPAWN NOW button
        // outside the spawn screen. It shows in play, with no menu, loadout screen or chat open,
        // while the player is dead and waiting: a kill-cam or the zoom-out on screen, or a
        // re-spawn held in the capsule or on its way. It blinks while an interacted kill-cam runs.
        if (playing && !config_menu.open && !loadout_screen.open && !chat_input_open &&
            (killcam_on || death_zoom.has_value() || held_for_release() ||
             automatic_respawn_in_flight)) {
            hud_state.death_prompt = unbound::DeathPromptView{
                unbound::app::bindingKeyLabel(config.bind_respawn),
                unbound::app::bindingKeyLabel(config.bind_map),
                unbound::app::deathPromptTimerText(local_view.spawn_hold_left,
                                                   local_view.spawn_release_ready),
                unbound::app::deathPromptVisible(view->killcam.interacted && killcam_on, now_ns),
                spawn_button_rect.x,
                spawn_button_rect.y,
                spawn_button_rect.width,
                spawn_button_rect.height};
        }

        // Build the SDL-free per-frame scene the backend turns into pixels: the world-facing
        // part (camera, ego/follow/bots sub-tick blend, projectiles/explosions) via
        // buildFrameScene (app/frame_scene.hpp, shared with tools/scene_viewer); the HUD-only
        // overlays (spawn markers, hit marker, scoreboard, match HUD) are filled in below, next
        // to the roster/match/chat buffers they are joined from.
        unbound::app::FrameSceneInput scene_input;
        scene_input.now_ns = now_ns;
        scene_input.snapshot_ns = snapshot_ns;
        scene_input.snapshot_arrival_ns = snapshot_arrival_ns;
        scene_input.slice = active_slice;
        scene_input.app_mode = app_mode;
        scene_input.view_mode = view_mode;
        scene_input.fly_active = fly_active;
        if (fly_active) scene_input.camera_override = fly_pose;
        scene_input.debug_overlay = debug_overlay_visible;
        scene_input.look_heading_yaw = look_heading_yaw;
        scene_input.look_view_pitch = look_view_pitch;
        scene_input.fov_target_deg = fov_target_deg;
        scene_input.fov_transition_ms = static_cast<double>(config.fov_transition_ms);
        // Sub-tick render smoothing: agents glide between authoritative ticks
        // by the wall-clock fraction into the current tick, exactly as the
        // projectile head does below. Presentation only -- camera/HUD read the
        // raw snapshot; only the scene's drawn body/plate/effects use this.
        scene_input.tick_wall_ns = tick_wall_ns;
        scene_input.agent_frac = sub_tick_frac;
        scene_input.pose_frac = scene_input.agent_frac;
        scene_input.follow_active = followed != nullptr;
        scene_input.follow_first_person =
            spectator_camera.followView() == unbound::ui::FollowView::k_first;
        if (followed != nullptr) {
            if (!scene_input.follow_first_person) {
                scene_input.third_person_rig = third_port_rig(spectate_port);
            }
        } else if (view_mode == unbound::ViewMode::k_third) {
            scene_input.third_person_rig = third_port_rig(mouselook_view);
        }
        if (spectator_frame.has_value()) {
            scene_input.look_heading_yaw = spectator_frame->look_yaw_rad;
            scene_input.look_view_pitch = spectator_frame->look_pitch_rad;
            scene_input.camera_override = spectator_frame->camera_override;
            scene_input.fly_active = spectator_frame->camera_override.has_value();
        }
        // The death zoom-out's eased glide from the death place
        // to the top view, held there until the respawn.
        if (death_zoom.has_value()) {
            scene_input.camera_override = unbound::ui::deathZoomPose(
                death_zoom->start, top_view_pose, now_ns - death_zoom->started_ns);
            scene_input.fly_active = true;
        }
        scene_input.follow_state = followed != nullptr ? *followed : unbound::PlayerState{};
        scene_input.ego_has_body = ego_in_world;
        scene_input.ego = snapshot;
        scene_input.ego_body_color = player_color;
        scene_input.ego_effect_color = player_effect_color;
        scene_input.ego_name = config.player_name;
        scene_input.bots = bots;
        scene_input.roster = roster;
        scene_input.projectiles = projectiles;
        scene_input.explosions = explosions;
        scene_input.deployables = deployables;
        scene_input.flags = flags;
        scene_input.presentation = *view->presentation;
        scene_input.agent_debug = *view->agent_debug;
        scene_input.ended_rounds = *view->ended_rounds;
        scene_input.round_epoch = view->round_epoch;
        scene_input.flag_stands = flag_stands;
        scene_input.mouse_x = mouse_x;
        scene_input.mouse_y = mouse_y;
        unbound::FrameScene scene = unbound::app::buildFrameScene(scene_input);
        scene.ego_attach_face = ego_in_world ? ego_lock_face : std::nullopt;
        scene.suit_model = unbound::render::suitModelFromToken(config.suit_model)
                               .value_or(unbound::render::SuitModel::k_body);
        scene.body_motion = config.body_motion != "off";
        scene.death_debris = config.death_debris != "off";
        scene.glow_percent = config.glow_percent;
        scene.first_person_tilt_percent = config.first_person_tilt_percent;

        // Live in-progress drag: the anchor the backend previews the direction line from (and, on
        // the way to confirm, faces).
        scene.have_live_pick = have_live_pick;
        scene.live_pick_point = pending_spawn_point;

        // Spawn zones, on the picker screen only: the team the funnel has
        // picked is what decides which of them are the player's own (the
        // server's selectSpawn answers to that same team), falling back to the
        // authoritative snapshot's team for a mid-life re-pick.
        scene.show_spawn_zones = !playing && !connecting && !map.spawn_zones.empty();
        scene.spawn_zone_team = picking_team();
        scene.spawn_zone_own_dimmed =
            spawn_exit_refused_at_ns.has_value() &&
            !unbound::ui::spawnZoneBlinkOn(now_ns - *spawn_exit_refused_at_ns);
        if (scene.show_spawn_zones) {
            scene.spawn_zone_effective_teams.reserve(map.spawn_zones.size());
            for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
                scene.spawn_zone_effective_teams.push_back(
                    unbound::effectiveSpawnZoneTeam(map, view->match.zone_owners, i));
            }
        }

        // Spawn markers: every known player's reservation (own included -- the map screen draws
        // its own exclusion ring too now), each with a same-side reservation's exclusion ring
        // (server/spawn_select.hpp's sameSide) around it. Local play never populates
        // SessionView::spawn_markers (nobody else to reserve against), so its own remembered spawn
        // is appended by hand instead.
        {
            for (unbound::SpawnMarkerTag const& m : *view->spawn_markers) {
                unbound::SpawnMarker marker;
                marker.origin = m.origin;
                marker.direction = m.direction;
                if (unbound::AgentIdentity const* tag = findTag(roster, m.agent_id);
                    tag != nullptr) {
                    marker.fill = rgbColor(tag->body_color.r, tag->body_color.g, tag->body_color.b);
                    marker.ring =
                        rgbColor(tag->effect_color.r, tag->effect_color.g, tag->effect_color.b);
                    marker.name = tag->name;
                } else {
                    marker.fill = rgbColor(160, 160, 160);
                    marker.ring = rgbColor(230, 230, 230);
                    marker.name = "player";
                }
                if (unbound::sameSide(m.team_id, picking_team())) {
                    marker.exclusion_radius_mm = session_reservation_distance_mm();
                }
                scene.spawn_markers.push_back(std::move(marker));
            }
            if (net.mode == NetMode::k_local && !playing && remembered_spawn) {
                unbound::SpawnMarker marker;
                marker.origin = remembered_spawn->origin;
                marker.direction = remembered_spawn->direction;
                marker.fill =
                    rgbColor(config.player_color_r, config.player_color_g, config.player_color_b);
                marker.ring =
                    rgbColor(config.effect_color_r, config.effect_color_g, config.effect_color_b);
                marker.name = config.player_name;
                scene.spawn_markers.push_back(std::move(marker));
            }
        }

        // The tutorial's active checkpoint marker, main.cpp-owned
        // like spawn_markers: one target on screen at a time, the same colour in both backends.
        // {0.35, 0.85, 1.0} is an engineering choice -- unused by the team palette, the spawn
        // zones or deployableColor, so it never reads as either. tools/scene_viewer leaves this
        // empty (no tutorial session).
        if (tutorial_active && tutorial_view.marker.has_value()) {
            unbound::CourseMarker marker;
            marker.center_mm =
                unbound::Vec3d{tutorial_view.marker->center_x_mm, tutorial_view.marker->center_y_mm,
                               tutorial_view.marker->center_z_mm};
            marker.half_extents_mm =
                unbound::Vec3d{tutorial_view.marker->half_x_mm, tutorial_view.marker->half_y_mm,
                               tutorial_view.marker->half_z_mm};
            marker.color = unbound::RenderColor{0.35f, 0.85f, 1.0f, 1.0f};
            scene.course_markers.push_back(marker);
        }

        // The own path tube (C) and the marker laser (V) with the
        // lasered agent's path, from the published world through the cache;
        // the grapple aim help while the grapple charges, and every marker turret's beam (plus
        // the marked enemy's path for the turret's team), with or without a body.
        if (app_mode == unbound::AppMode::k_playing) {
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
            preview_frame.held = input.controls;
            preview_frame.show_path = trajectory_preview_on;
            preview_frame.effect_color = player_effect_color;
            preview_frame.viewer_id = local_agent_id;
            preview_frame.viewer_team = local_view.server_team;
            unbound::app::PreviewOverlays const& previews = preview_cache.update(preview_frame);
            scene.trajectory_tubes = previews.tubes;
            if (previews.beam.has_value()) scene.marker_beams.push_back(*previews.beam);
            scene.marker_beams.insert(scene.marker_beams.end(), previews.turret_beams.begin(),
                                      previews.turret_beams.end());
            scene.marker_beams.insert(scene.marker_beams.end(), previews.agent_beams.begin(),
                                      previews.agent_beams.end());
            scene.grapple_aim = previews.grapple_aim;
            if (view->round_epoch != ballistic_tilt_epoch) {
                ballistic_tilt_cache.reset();
                ballistic_tilt_epoch = view->round_epoch;
            }
            if (!ballistic_tilt_cache.current(view->world_tick)) {
                std::vector<unbound::PlayerState> tilt_agents;
                if (ego_in_world) tilt_agents.push_back(snapshot);
                tilt_agents.insert(tilt_agents.end(), bots.begin(), bots.end());
                static_cast<void>(ballistic_tilt_cache.update(view->world_tick, tilt_agents, map,
                                                              view->constraint));
            }
            scene.ballistic_tilts = ballistic_tilt_cache.tilts();
            scene.crosshair_launch_elevation_rad = unbound::app::crosshairLaunchElevation(
                scene.ballistic_tilts, unbound::app::crosshairOwner(scene));
        } else {
            preview_cache.reset();
            ballistic_tilt_cache.reset();
        }

        // Hit-confirmation marker: drawn (by the backend, at the aim point) for
        // k_hitmarker_duration_ns after a confirmed hit. hit_at_ns is a
        // steady_clock epoch timestamp (session.cpp's nowNs() convention) --
        // compared against frame_start's own epoch time, not the loop's
        // start_time-relative now_ns above.
        {
            unbound::HitConfirmation const& hit_confirmation = view->hit;
            std::int64_t const frame_start_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start.time_since_epoch())
                    .count();
            scene.show_hit_marker =
                playing && hit_confirmation.available &&
                frame_start_ns - hit_confirmation.hit_at_ns < k_hitmarker_duration_ns;
        }

        // Scoreboard while Tab is held -- authoritative server stats joined
        // with the roster (bots named locally) into plain rows, sorted by
        // score, then kills, then damage dealt.
        scene.show_scoreboard = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB];
        if (scene.show_scoreboard) {
            scene.scoreboard =
                unbound::ui::scoreRowsFrom(*view->stats, roster, bots, bot_suit_memory);
        }

        // Always-on match HUD + this frame's round banner: computed above (ahead of
        // HudStateInput) so HudState::match can point at the very same value;
        // FrameScene::match is simply that value copied through.
        scene.match = match_view;

        if (replay_mode || (view->replay_playback.active && view->replay_playback.live)) {
            // ISSUE 26-09-29-05 Fix time-scale label z-order and numpad notice position
            drawTimeScaleLabel(unbound::app::playbackLabel(view->replay_playback));
        } else if (std::string const time_label = unbound::app::timeScaleLabel(time_scale);
                   !time_label.empty()) {
            drawTimeScaleLabel(time_label);
        }
        {
            unbound::replay::Status const& replay_status = view->replay_status;
            if (replay_status.saves != seen_replay_saves) {
                seen_replay_saves = replay_status.saves;
                replay_saved_until = frame_start + std::chrono::milliseconds(k_saved_label_ms);
            }
            bool const show_saved = replay_status.saves > 0 && frame_start < replay_saved_until;
            if (std::string const replay_label =
                    unbound::app::replayLabel(replay_status, show_saved);
                !replay_label.empty()) {
                drawReplayLabel(replay_label,
                                show_saved ? k_time_scale_label_color : k_replay_rec_label_color);
            }
        }
        if (loadout_notice.has_value()) {
            double const age_s = std::max(
                0.0, std::chrono::duration<double>(frame_start - loadout_notice->shown_at).count());
            float const alpha = unbound::app::loadoutNoticeAlpha(age_s);
            if (alpha > 0.0f) {
                drawLoadoutNotice(loadout_notice->text, alpha);
            } else {
                loadout_notice.reset();
            }
        }
        // The KILLCAM label while one runs (the viewer's name: the killer, or the
        // player's own for a crater), and the SPAWN NOW button (or its countdown) while the body
        // waits for it -- on the spawn screen only (the K/M
        // death prompt replaces it everywhere else) -- in the local team's hue.
        if (!config_menu.open && !loadout_screen.open) {
            if (killcam_on) {
                drawKillCamLabel(unbound::app::killCamLabel(name_for(view->killcam.viewer_id)));
            }
            if (spawn_button_shown && !connecting &&
                app_mode == unbound::AppMode::k_birds_eye_select_spawn) {
                bool const ready = local_view.spawn_release_ready;
                ImU32 hue = k_time_scale_label_color;
                if (std::optional<SDL_FColor> const team_hue =
                        unbound::teamColor(local_view.server_team);
                    team_hue.has_value()) {
                    hue = ImGui::ColorConvertFloat4ToU32(
                        ImVec4{team_hue->r, team_hue->g, team_hue->b, 1.0f});
                }
                std::string const key_name{unbound::app::spawnButtonKeyHint(
                    app_mode == unbound::AppMode::k_birds_eye_select_spawn)};
                drawSpawnButton(spawn_button_rect,
                                unbound::app::spawnButtonText(local_view.spawn_hold_left, ready),
                                ready, hue, key_name);
            }
        }
        publish_frame_requests();
        renderer->drawFrame(scene, hud_state);

        if (auto shot = renderer->takeScreenshot()) {
            unbound::app::saveScreenshot(*shot, config.screenshot_dir);
        }

        auto const frame_elapsed = std::chrono::steady_clock::now() - frame_start;
        if (frame_elapsed < min_frame_duration) {
            std::this_thread::sleep_for(min_frame_duration - frame_elapsed);
        }
    }

    physics_thread.request_stop();
    physics_thread.join();
    sound_thread.request_stop();
    sound_thread.join();

    // The backend releases its SDL device + ImGui backend in its destructor;
    // the shared ImGui context is destroyed last, after it is gone.
    renderer.reset();
    ImGui::DestroyContext();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
