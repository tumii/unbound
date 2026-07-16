#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/fpsz/app/session.hpp"
#include "src/fpsz/audio/sound.hpp"
#include "src/fpsz/audio/sound_player.hpp"
#include "src/fpsz/config/game_config.hpp"
#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render/hud.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/render/visuals.hpp"
#include "src/fpsz/render3d/camera3d.hpp"
#include "src/fpsz/render3d/entity_renderer.hpp"
#include "src/fpsz/render3d/gpu_context.hpp"
#include "src/fpsz/render3d/heightfield_pick.hpp"
#include "src/fpsz/render3d/terrain_renderer.hpp"
#include "src/fpsz/serve/config_server.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"
#include "src/fpsz/world/map_data.hpp"

// The app shell: SDL/ImGui window, input sampling, and the render loop. The
// actual game session -- the per-net-role simulation threads and everything
// they exchange with this loop -- lives in app/session.{hpp,cpp}; the three
// roles all feed the same snapshot buffers, so this file is identical for
// every mode.

namespace {

// User configuration, next to the binary's working directory (run from the
// repo root, like the map path). Seeded with defaults on first run so the
// available knobs are discoverable.
constexpr char k_config_path[] = "fpsz.cfg";

// Modes, selected by argv:
//   main               -> local single-player (with session.cpp's simulated ping)
//   main --host        -> listen-server: play locally AND serve one joiner
//   main --connect IP  -> join a host at IP (default port from fpsz.cfg)
//   main --serve       -> dedicated headless server (no window, no local player)
//   main --configure   -> browser config panel first; its start action decides
// The map is loaded locally on both ends (not sent); only agent state crosses.
enum class NetMode { k_local, k_host, k_client, k_serve };

struct NetConfig {
    NetMode mode = NetMode::k_local;
    std::string host_address = "127.0.0.1";
    std::uint16_t port = 7777;
    bool configure_first = false;
};

// Render color for the uncontrolled bot capsules -- a neutral gray, so they
// read as "other agents on the field" distinct from the player's color.
constexpr SDL_FColor k_bot_color{0.6f, 0.6f, 0.68f, 1.0f};

// Debug fly-camera tuning (docs/PLAN-3d-render.md, item 1c). Hand-edited knobs
// for the free-fly debug camera in the 3D path -- not gameplay balance. World
// units are millimetres; the rolling-hills map is ~800 m across.
constexpr double k_fly_speed_mm_per_s = 120'000.0;  // 120 m/s base glide
constexpr double k_fly_boost = 4.0;                 // Left Shift multiplier
constexpr double k_fly_mouse_sensitivity = 0.0025;  // radians per pixel of look
constexpr double k_fly_pitch_limit = 1.5533;        // ~89 deg, avoids gimbal flip

// Gameplay chase-camera tuning (docs/PLAN-3d-render.md, item 3a). The camera
// sits OFF the slice plane, perpendicular to slice.direction, and looks back at
// the ego -- turning the 2D side view into a real 3D angle while keeping
// movement/aiming semantically identical. Hand-tuned knobs (world millimetres /
// radians), not gameplay balance. The rolling-hills players are ~1.8 m tall.
//   * The camera is placed on the (slice.direction.y, -slice.direction.x) side
//     so world +slice.direction runs LEFT-TO-RIGHT on screen, matching the 2D
//     view (screenToWorld/followCamera map increasing slice coordinate to the
//     right). Putting it on the other side would mirror the A/D mental map.
//   * Perpendicular distance is the mouse-wheel dolly (replacing 2D applyZoom),
//     clamped to [min, max].
constexpr double k_chase_distance_default_mm = 6'000.0;  // 6 m off the slice
constexpr double k_chase_distance_min_mm = 2'000.0;      // 2 m (closest dolly)
constexpr double k_chase_distance_max_mm = 20'000.0;     // 20 m (furthest dolly)
constexpr double k_chase_dolly_step = 1.15;              // per wheel notch (matches 2D zoom step)
constexpr double k_chase_height_mm = 1'800.0;     // camera height above the ego's feet anchor
constexpr double k_chase_look_height_mm = 900.0;  // look-at height above the ego's feet (mid-body)
constexpr double k_chase_vertical_fov = 1.0;      // radians (~57 deg), matches the fly cam default
constexpr double k_chase_near_mm = 100.0;         // 0.1 m
constexpr double k_chase_far_mm = 3'000'000.0;    // 3 km: see across the ~800 m map through fog

// Positions the gameplay chase camera for this frame from the ego's position
// and the active slice (pure presentation -- the sim never sees it). Called
// directly each frame (no smoothing), so it always tracks the ego exactly and
// needs no respawn snap. `dolly_distance_mm` is the wheel-controlled
// perpendicular offset.
void updateChaseCamera(fpsz::render3d::Camera3D* camera, fpsz::render3d::Vec3 const& ego_pos,
                       fpsz::Slice const& slice, double dolly_distance_mm) {
    // cam_side = slice.direction rotated -90 deg about +z; see the side-choice
    // note on k_chase_distance_default_mm.
    fpsz::render3d::Vec3 const cam_side =
        fpsz::render3d::normalized({slice.direction.y, -slice.direction.x, 0.0});
    fpsz::render3d::Vec3 const position =
        ego_pos + cam_side * dolly_distance_mm + fpsz::render3d::Vec3{0.0, 0.0, k_chase_height_mm};
    fpsz::render3d::Vec3 const target =
        ego_pos + fpsz::render3d::Vec3{0.0, 0.0, k_chase_look_height_mm};
    fpsz::render3d::Vec3 const forward = fpsz::render3d::normalized(target - position);

    camera->position = position;
    camera->yaw = std::atan2(forward.y, forward.x);
    camera->pitch = std::asin(std::clamp(forward.z, -1.0, 1.0));
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

// Third-person mouselook camera (docs/PLAN-first-person.md, Phase 2). While
// view_mode == third (bind_toggle_view flips it live; 3D + LOCAL play only)
// the mouse steers the ego's HEADING -- relative mouse mode, the cursor-as-
// pointer retires -- and the camera hangs BEHIND the ego along -heading.
// Placement is a pure horizontal orbit: pitch tilts the camera's look (and
// with it the crosshair ray, i.e. the aim), never the placement height nor --
// by sim design -- the movement (the sim ignores view_pitch). Hand-tuned
// knobs (world millimetres / radians), not gameplay balance. The mouse-wheel
// dolly shares the chase camera's step/clamps (k_chase_dolly_step,
// k_chase_distance_min/max) so the wheel feels identical in both views.
constexpr double k_third_mouse_sensitivity = k_fly_mouse_sensitivity;  // radians per pixel of look
constexpr double k_third_pitch_limit = 1.2;              // rad (~69 deg): camera tilt clamp
constexpr double k_third_distance_default_mm = 5'000.0;  // 5 m behind the ego
constexpr double k_third_height_mm = 1'400.0;  // camera height above the ego's feet anchor

// Third-person aim: the CENTER crosshair ray -> first terrain hit (same
// coarse raymarch step as the map picker -- terrain features are ~90 m wide,
// so 0.5 m cannot tunnel); a miss (sky) falls back to a far point along the
// ray at the max distance, which matches the 3 km far plane.
constexpr double k_third_aim_max_distance_mm = 3'000'000.0;
constexpr double k_third_aim_step_mm = 500.0;

// Positions the third-person mouselook camera for this frame (pure
// presentation, direct un-smoothed track like updateChaseCamera): behind the
// ego along the negative horizontal heading at the wheel-dollied distance,
// lifted k_third_height_mm, oriented (heading_yaw, view_pitch).
void updateThirdPersonCamera(fpsz::render3d::Camera3D* camera, fpsz::render3d::Vec3 const& ego_pos,
                             double heading_yaw, double view_pitch, double dolly_distance_mm) {
    fpsz::render3d::Vec3 const heading{std::cos(heading_yaw), std::sin(heading_yaw), 0.0};
    camera->position =
        ego_pos - heading * dolly_distance_mm + fpsz::render3d::Vec3{0.0, 0.0, k_third_height_mm};
    camera->yaw = heading_yaw;
    camera->pitch = view_pitch;
    camera->vertical_fov = k_chase_vertical_fov;
    camera->near_mm = k_chase_near_mm;
    camera->far_mm = k_chase_far_mm;
}

// Center-screen crosshair for the third-person view: four short arms around a
// central gap, ImGui foreground draw list (no GPU work) -- app-layer glue like
// the nameplates (hud.cpp has no crosshair helper and its public API stays
// unchanged; the first-person Phase 3 might promote this).
constexpr float k_crosshair_arm_px = 8.0f;        // arm length beyond the gap
constexpr float k_crosshair_gap_px = 3.0f;        // empty hole around the exact center
constexpr float k_crosshair_thickness_px = 1.5f;  // line width
constexpr ImU32 k_crosshair_color = IM_COL32(235, 235, 235, 220);

void drawCrosshair(int viewport_w, int viewport_h) {
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const cx = static_cast<float>(viewport_w) * 0.5f;
    float const cy = static_cast<float>(viewport_h) * 0.5f;
    float const inner = k_crosshair_gap_px;
    float const outer = k_crosshair_gap_px + k_crosshair_arm_px;
    draw_list->AddLine(ImVec2(cx - outer, cy), ImVec2(cx - inner, cy), k_crosshair_color,
                       k_crosshair_thickness_px);
    draw_list->AddLine(ImVec2(cx + inner, cy), ImVec2(cx + outer, cy), k_crosshair_color,
                       k_crosshair_thickness_px);
    draw_list->AddLine(ImVec2(cx, cy - outer), ImVec2(cx, cy - inner), k_crosshair_color,
                       k_crosshair_thickness_px);
    draw_list->AddLine(ImVec2(cx, cy + inner), ImVec2(cx, cy + outer), k_crosshair_color,
                       k_crosshair_thickness_px);
}

// Respawn "map select" camera + picking tuning (docs/PLAN-3d-render.md, item
// 3b). While the ego is dead the 3D path replaces the 2D birds-eye respawn
// view with a static, steeply-tilted top-down look at the whole terrain; the
// mouse raymarches against the heightfield to place a spawn point and slice
// direction. All numbers are plain millimetres/radians (render3d is untyped).
constexpr double k_map_cam_pitch = -1.2;  // rad: steep down-tilt, ~21 deg off nadir -- keeps
                                          // depth cues and a well-defined yaw (unlike -pi/2)
constexpr double k_map_cam_yaw = 1.5707963267948966;  // +pi/2: look toward +y, so world +x runs
                                                      // left->right on screen (matches the 2D view)
constexpr double k_map_cam_vertical_fov = 1.0;        // rad (~57 deg)
// Frame the map's full diagonal into the vertical FOV with slack -- the
// diagonal is the largest on-ground span, so fitting it guarantees the whole
// (tilted, foreshortened) map clears the viewport. Playtest-tunable.
constexpr double k_map_cam_fit_margin = 1.2;
constexpr double k_map_cam_near_mm = 100.0;       // 0.1 m
constexpr double k_map_cam_far_mm = 3'000'000.0;  // 3 km: covers the far corner from the high eye

// Spawn-pick raymarch. gen_rolling_hills features vary on a ~90 m horizontal /
// ~16 m vertical scale, so a 0.5 m coarse step cannot tunnel through a hill;
// the library then bisection-refines the hit. Max distance spans the full
// elevated-eye-to-far-corner diagonal (~1.2 km) with margin.
constexpr double k_map_pick_step_mm = 500.0;
constexpr double k_map_pick_max_distance_mm = 3'000'000.0;

// Preview marker sizes at map scale (the map is ~800 m across, so a few-metre
// marker reads without dominating the view).
constexpr double k_map_marker_radius_mm = 4'000.0;     // spawn point dot (~4 m)
constexpr double k_map_dir_dot_radius_mm = 1'500.0;    // slice-direction polyline dots (~1.5 m)
constexpr int k_map_dir_dot_count = 32;                // dots along the spawn->cursor preview line
constexpr double k_map_preview_z_offset_mm = 1'000.0;  // lift markers ~1 m so they aren't buried
// Yellow, matching the 2D birds-eye crosshair (255,220,60); the direction line
// is translucent like its 2D counterpart (alpha 160/255).
constexpr SDL_FColor k_map_spawn_marker_color{1.0f, 0.863f, 0.235f, 1.0f};
constexpr SDL_FColor k_map_dir_line_color{1.0f, 0.863f, 0.235f, 0.627f};

// Builds the static map-select camera framing the whole map from above. Aims
// at the map centre (ground ~z 0; terrain amplitude << map size) and pulls
// straight back along -forward far enough to fit the map diagonal in the FOV.
fpsz::render3d::Camera3D makeMapSelectCamera(fpsz::GameMap const& map) {
    fpsz::render3d::Camera3D cam;
    cam.yaw = k_map_cam_yaw;
    cam.pitch = k_map_cam_pitch;
    cam.vertical_fov = k_map_cam_vertical_fov;
    cam.near_mm = k_map_cam_near_mm;
    cam.far_mm = k_map_cam_far_mm;
    double const diagonal_mm =
        std::sqrt(map.width_m * map.width_m + map.depth_m * map.depth_m) * 1000.0;
    double const fit_distance_mm =
        diagonal_mm * 0.5 * k_map_cam_fit_margin / std::tan(k_map_cam_vertical_fov * 0.5);
    // cameraBasis reads the yaw/pitch set above; the window is wider than tall
    // for a square map, so the vertical FOV is the binding constraint.
    fpsz::render3d::Vec3 const forward = fpsz::render3d::cameraBasis(cam).forward;
    cam.position = fpsz::render3d::Vec3{0.0, 0.0, 0.0} - forward * fit_distance_mm;
    return cam;
}

// 3D entity-pass visual tuning (docs/PLAN-3d-render.md, item 2b) --
// reproduces the 2D renderer's curves exactly: explosions expand linearly to
// their physics radius and fade 1 -> 0 over a punchy 350 ms; trails fade from
// 50% alpha to 0 over the shared 1 s trail lifetime; the ego trail keeps the
// 2D path's green. All of these are one source of truth shared with
// renderer.cpp (render/visuals.hpp, Phase 4).

NetConfig parseNetConfig(int argc, char** argv, std::uint16_t default_port) {
    NetConfig config;
    config.port = default_port;
    for (int i = 1; i < argc; ++i) {
        std::string const arg = argv[i];
        if (arg == "--host") {
            config.mode = NetMode::k_host;
        } else if (arg == "--connect") {
            config.mode = NetMode::k_client;
            if (i + 1 < argc) config.host_address = argv[++i];
        } else if (arg == "--port") {
            if (i + 1 < argc) {
                config.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
            }
        } else if (arg == "--serve") {
            config.mode = NetMode::k_serve;
        } else if (arg == "--configure") {
            config.configure_first = true;
        } else {
            std::printf("[net] ignoring unknown argument '%s'\n", arg.c_str());
        }
    }
    return config;
}

// GameConfig stores scancode NAMES (SDL-free, browser-UI-friendly); the app
// edge owns SDL, so the resolution to real scancodes happens here. An unknown
// name warns and leaves the slot unbound rather than failing the launch.
SDL_Scancode resolveScancode(std::string const& name) {
    if (name.empty()) return SDL_SCANCODE_UNKNOWN;
    SDL_Scancode const code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) {
        std::printf("[config] unknown key name '%s' -- left unbound\n", name.c_str());
    }
    return code;
}

void resolveBinding(fpsz::GameConfig::Binding const& binding, SDL_Scancode (&out)[2]) {
    out[0] = resolveScancode(binding.primary);
    out[1] = resolveScancode(binding.secondary);
}

// "Mouse ..." names bind mouse buttons (movement actions only; weapon slots
// are key-down-edge driven and stay keyboard-only). Anything else is an SDL
// scancode name.
SDL_MouseButtonFlags mouseMaskForName(std::string const& name) {
    if (name == "Mouse Left") return SDL_BUTTON_LMASK;
    if (name == "Mouse Middle") return SDL_BUTTON_MMASK;
    if (name == "Mouse Right") return SDL_BUTTON_RMASK;
    if (name == "Mouse X1") return SDL_BUTTON_X1MASK;
    if (name == "Mouse X2") return SDL_BUTTON_X2MASK;
    return 0;
}

void resolveAction(fpsz::GameConfig::Binding const& binding, fpsz::InputBindings::Action* out) {
    out->keys[0] = SDL_SCANCODE_UNKNOWN;
    out->keys[1] = SDL_SCANCODE_UNKNOWN;
    out->mouse_mask = 0;
    int key_slot = 0;
    for (std::string const* name : {&binding.primary, &binding.secondary}) {
        if (name->empty()) continue;
        SDL_MouseButtonFlags const mask = mouseMaskForName(*name);
        if (mask != 0) {
            out->mouse_mask |= mask;
        } else {
            out->keys[key_slot++] = resolveScancode(*name);
        }
    }
}

// True when this key event matches either slot of a resolved binding (a real
// key event can carry SDL_SCANCODE_UNKNOWN for exotic keys -- never match an
// unbound slot on it).
bool matchesBinding(SDL_Scancode pressed, SDL_Scancode const (&slots)[2]) {
    if (pressed == SDL_SCANCODE_UNKNOWN) return false;
    return pressed == slots[0] || pressed == slots[1];
}

// The panel is a LAUNCHER: each start action spawns an independent game/server
// process (this same binary with the right flags), so one browser window can
// run a dedicated server and then join it any number of times. Returns a
// one-line status for the browser.
std::string launchGameProcess(std::string const& self_path, fpsz::StartAction const& action) {
    std::vector<std::string> args{self_path};
    switch (action.mode) {
        case fpsz::StartAction::Mode::k_local:
            break;  // no flags = local single-player
        case fpsz::StartAction::Mode::k_host:
            args.push_back("--host");
            break;
        case fpsz::StartAction::Mode::k_serve:
            args.push_back("--serve");
            break;
        case fpsz::StartAction::Mode::k_connect: {
            std::string const& address = action.address;
            std::size_t const colon = address.rfind(':');
            args.push_back("--connect");
            args.push_back(colon == std::string::npos ? address : address.substr(0, colon));
            if (colon != std::string::npos) {
                args.push_back("--port");
                args.push_back(address.substr(colon + 1));
            }
            break;
        }
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    // SIGCHLD is ignored in main() so finished children are auto-reaped (no
    // zombies) -- the launcher never waits on them.
    if (::posix_spawn(&pid, self_path.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
        return "launch failed";
    }
    std::string label = "launched";
    for (std::size_t i = 1; i < args.size(); ++i) label += " " + args[i];
    return label + " (pid " + std::to_string(pid) + ")";
}

// Nameplate for an agent with no roster entry -- an uncontrolled bot, named
// identically on every machine without any transmission.
char const* botName(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return "bot_light";
        case fpsz::SuitType::k_medium:
            return "bot_medium";
        case fpsz::SuitType::k_heavy:
            return "bot_heavy";
    }
    return "bot";
}

// --- 3D entity-pass boundary helpers (item 2b) -----------------------------
// Runtime dispatch at the call site (the codebase's preferred pattern over a
// shared bridge -- same small switch renderer.cpp keeps privately as
// capsuleForSuitType): a snapshot's runtime SuitType -> that suit's own
// static capsule shape, converted to the plain floats the untyped render3d
// layer speaks. One source of truth: the dimensions come from the suit table
// (suit.hpp) via collisionVolume(), never restated here.
fpsz::render3d::EntityRenderer::CapsuleDims capsuleDimsForSuit(fpsz::SuitType suit_type) {
    fpsz::Capsule const capsule = [suit_type] {
        switch (suit_type) {
            case fpsz::SuitType::k_light:
                return fpsz::volumeOf<fpsz::LightSuit>();
            case fpsz::SuitType::k_medium:
                return fpsz::volumeOf<fpsz::MediumSuit>();
            case fpsz::SuitType::k_heavy:
                return fpsz::volumeOf<fpsz::HeavySuit>();
        }
        return fpsz::volumeOf<fpsz::LightSuit>();
    }();
    return {static_cast<float>(capsule.radiusMm()), static_cast<float>(capsule.segment_length_mm)};
}

// Runtime SuitType -> that suit's max armor (health), for the item 2c health
// bar's filled fraction. Same call-site-dispatch pattern as
// capsuleDimsForSuit above (and renderer.cpp/hud.cpp's own, separate copies
// of this identical small switch -- suit.hpp deliberately doesn't export a
// runtime bridge, see suit.hpp's history).
std::int32_t armorMaxForSuitType(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return fpsz::LightSuit::armorMax();
        case fpsz::SuitType::k_medium:
            return fpsz::MediumSuit::armorMax();
        case fpsz::SuitType::k_heavy:
            return fpsz::HeavySuit::armorMax();
    }
    return fpsz::LightSuit::armorMax();
}

// Which of the EntityRenderer's canonical capsule meshes a suit uses -- must
// match the construction order of the CapsuleDims array in main() below
// (light, medium, heavy).
int suitMeshIndex(fpsz::SuitType suit_type) {
    switch (suit_type) {
        case fpsz::SuitType::k_light:
            return 0;
        case fpsz::SuitType::k_medium:
            return 1;
        case fpsz::SuitType::k_heavy:
            return 2;
    }
    return 0;
}

// Typed authoritative position -> render3d's plain-double mm Vec3 (via the
// same toRenderVec3i boundary the trails use), plus the raw-Vec3i overload
// for trail entries that already crossed it.
fpsz::render3d::Vec3 toRenderVec3(fpsz::Vec3i const& p) {
    return {static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)};
}
fpsz::render3d::Vec3 toRenderVec3(fpsz::Vec3Point<fpsz::ExactLength> const& p) {
    return toRenderVec3(fpsz::toRenderVec3i(p));
}
// ---------------------------------------------------------------------------

// --- Shield visuals (item 2d) -----------------------------------------------
// Mirrors the 2D path's two shield effects (renderer.cpp's drawPlayer /
// drawCapsuleStatusBars, read-only for this plan): the bar overlay below and
// the capsule shell submitted in the entity pass. k_shield_max_hitpoints and
// k_shield_regen_delay are a genuine shared source of truth
// (physics/constants.hpp, pulled in transitively via physics/state.hpp) so
// used directly; the bar overlay color and blink period are shared via
// render/visuals.hpp (Phase 4).
constexpr ImU32 k_shield_bar_color =
    IM_COL32(fpsz::k_shield_bar_color.r, fpsz::k_shield_bar_color.g, fpsz::k_shield_bar_color.b,
             fpsz::k_shield_bar_color.a);
// rgb: fpsz::k_shield_border_color, the 2D border's exact blue. 2D draws this
// opaque as a solid ring behind the body; 3D instead submits a translucent
// capsule shell (see EntityRenderer::addTranslucentCapsule), so alpha here is
// a 3D-only translucency tuning constant, not restated from 2D (which draws
// it fully opaque).
constexpr SDL_FColor k_shield_shell_color{fpsz::k_shield_border_color.r,
                                          fpsz::k_shield_border_color.g,
                                          fpsz::k_shield_border_color.b, 0.3f};
constexpr double k_shield_shell_inflate_scale = 1.08;  // ~8% larger, scaled about capsule center

// Shield fraction for the bar overlay.
float shieldFraction(fpsz::PlayerState const& state) {
    return static_cast<float>(
        std::clamp(static_cast<double>(state.shield) / fpsz::k_shield_max_hitpoints, 0.0, 1.0));
}

// Same solid/blink gate as renderer.cpp's drawPlayer: solid while a shield
// remains; while regenerating (no-damage gate open per k_shield_regen_delay,
// and shield below k_shield_max_hitpoints) it blinks at
// fpsz::k_shield_blink_half_period_ns keyed on the tick timestamp. Copied
// exactly rather than shared, matching this file's call-site-dispatch
// convention (see capsuleDimsForSuit's comment above).
bool shieldDrawBorder(fpsz::PlayerState const& state) {
    bool const gate_open = !state.last_damage.has_value() ||
                           (state.timestamp - *state.last_damage) >= fpsz::k_shield_regen_delay;
    bool const regenerating = gate_open && state.shield < fpsz::k_shield_max_hitpoints;
    bool const blink_on =
        (fpsz::toNanos(state.timestamp) / fpsz::k_shield_blink_half_period_ns) % 2 == 0;
    return regenerating ? blink_on : (state.shield > 0);
}
// ---------------------------------------------------------------------------

// --- 3D nameplate + health bar overlay (item 2c) ---------------------------
// Same ImGui-foreground-draw-list technique as renderer.cpp's
// drawDebugVectors: no new GPU work, just drawn between ImGui::NewFrame() and
// ImGui::Render() each frame. Reproduces drawCapsuleStatusBars' look (white-
// bordered green health bar, name centered above it) -- but the anchor comes
// from worldToScreen's perspective camera instead of the 2D camera's fixed
// pixels_per_mm, so the bar width scales with distance (see
// k_nameplate_bar_width_px below) instead of tracking the capsule's true
// screen-space radius. Bar height/border/gap and the frame/backing/fill
// colors are shared with drawCapsuleStatusBars via render/visuals.hpp.
// World-space float above the capsule's true top (not a screen-space gap
// like 2D's) so the plate visibly clears the head at any camera distance
// before screen-space stacking (gap/border/bar) takes over.
constexpr double k_nameplate_world_gap_mm = 120.0;
// Bar width scales gently with distance: inversely proportional to
// ScreenPoint.depth (view-space mm), referenced at
// k_nameplate_reference_depth_mm, then clamped to [min, max] pixels so
// far-away plates stay legible and near ones don't dominate the screen.
constexpr float k_nameplate_bar_width_px = 80.0f;
constexpr double k_nameplate_reference_depth_mm = 5'000.0;  // 5 m
constexpr float k_nameplate_bar_width_min_px = 24.0f;
constexpr float k_nameplate_bar_width_max_px = 140.0f;

void drawNameplate3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     fpsz::PlayerState const& state, char const* name) {
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const total_height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    fpsz::render3d::Vec3 anchor = toRenderVec3(state.position);
    anchor.z += total_height_mm + k_nameplate_world_gap_mm;

    fpsz::render3d::ScreenPoint const top = fpsz::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), anchor);
    if (top.behind) return;

    float const bar_w =
        std::clamp(static_cast<float>(k_nameplate_bar_width_px * k_nameplate_reference_depth_mm /
                                      std::max(top.depth, 1.0)),
                   k_nameplate_bar_width_min_px, k_nameplate_bar_width_max_px);

    double const armor_max = static_cast<double>(armorMaxForSuitType(state.suit_type));
    float const health_frac =
        armor_max > 0.0
            ? static_cast<float>(std::clamp(static_cast<double>(state.armor) / armor_max, 0.0, 1.0))
            : 0.0f;

    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const b = fpsz::k_status_bar_border_px;
    float const x = static_cast<float>(top.x);
    float const bar_bottom_y = static_cast<float>(top.y);
    float const bar_top_y = bar_bottom_y - fpsz::k_status_bar_height_px;
    float const inner_left = x - bar_w * 0.5f;
    float const inner_right = inner_left + bar_w;

    // White border frame, dark backing, green fill -- same three-rect stack
    // and same colors as drawCapsuleStatusBars (render/visuals.hpp), minus
    // the shield overlay (out of 2c's scope).
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };
    draw_list->AddRectFilled(ImVec2(inner_left - b, bar_top_y - b),
                             ImVec2(inner_right + b, bar_bottom_y + b),
                             im_color(fpsz::k_status_bar_border_color));
    draw_list->AddRectFilled(ImVec2(inner_left, bar_top_y), ImVec2(inner_right, bar_bottom_y),
                             im_color(fpsz::k_status_bar_backing_color));
    draw_list->AddRectFilled(ImVec2(inner_left, bar_top_y),
                             ImVec2(inner_left + bar_w * health_frac, bar_bottom_y),
                             im_color(fpsz::k_health_fill_color));

    // Shield overlay (item 2d): semi-transparent blue over the bar frame
    // (same rect as the white frame above), filled left-to-right by shield
    // fraction, drawn AFTER the health fill so it overlays it -- mirrors
    // renderer.cpp's drawCapsuleStatusBars layering.
    float const shield_frac = shieldFraction(state);
    draw_list->AddRectFilled(
        ImVec2(inner_left - b, bar_top_y - b),
        ImVec2(inner_left - b + (bar_w + 2.0f * b) * shield_frac, bar_bottom_y + b),
        k_shield_bar_color);

    if (name != nullptr && name[0] != '\0') {
        ImVec2 const text_size = ImGui::CalcTextSize(name);
        ImVec2 const text_pos(x - text_size.x * 0.5f,
                              bar_top_y - b - fpsz::k_status_bar_gap_px - text_size.y);
        draw_list->AddText(text_pos, IM_COL32(255, 255, 255, 255), name);
    }
}
// ---------------------------------------------------------------------------

// --- 3D debug overlay (item 3c, reworked per 2026-07-16 playtest) ----------
// 3c originally ported renderer.cpp's drawDebugVectors (READ-ONLY,
// renderer.cpp:492-562) as world-anchored arrows at the ego. Playtest verdict:
// they clutter the ego view and (being world-space) shrink with camera
// distance, fighting the "read force balance at a glance" purpose. Reworked
// per the user's design: force arrows move to a fixed corner widget --
// scale-invariant (no perspective shrink) and out of the way -- while the
// ground-normal line stays world-anchored at the ego exactly as 3c drew it
// (true world scale is the point there: it shows the actual slope underfoot).
// The normal is additionally echoed in the widget (item 1/2 of the rework).
// k_debug_vector_min_accel_mm_per_s2 (skip near-zero arrows) is shared with
// renderer.cpp's drawDebugVectors via render/visuals.hpp.

// --- Corner force widget -----------------------------------------------
// Fixed square in the top-right corner of the viewport, ImGui foreground
// draw list (same technique 3c used) -- not a world-space object, so it
// never moves or scales with the camera.
constexpr float k_widget_size_px = 160.0f;         // background box side length
constexpr float k_widget_margin_px = 16.0f;        // gap from the top/right screen edges
constexpr float k_widget_corner_radius_px = 8.0f;  // background rounding
constexpr ImU32 k_widget_bg_color =
    IM_COL32(15, 15, 20, 160);  // semi-transparent dark, unobtrusive

// Each acceleration vector is rotated into the CURRENT view (camera_right/up
// from cameraBasis) and drawn at a FIXED pixels-per-(m/s^2) scale -- no
// perspective shrink, that is the whole point of moving these off the ego.
// Sized so gravity (fpsz::k_gravity, the single shared source of truth,
// ~9.81 m/s^2) draws at about 1/3 of the widget box.
constexpr double k_widget_px_per_m_per_s2 =
    (k_widget_size_px / 3.0) /
    (fpsz::k_gravity.numerical_value_in(fpsz::mm / (fpsz::s * fpsz::s)) / 1000.0);

// The ground normal drawn in the widget is a unit direction, not a force, so
// it does not share the accel arrows' scale -- fixed pixel length instead,
// long enough to read as a "slope compass" among the accel arrows.
constexpr float k_widget_normal_length_px = k_widget_size_px * 0.4f;

// Screen-space line + arrowhead + optional label -- same arrowhead geometry
// as renderer.cpp's drawArrow and 3c's original drawDebugArrow3d (shared via
// render/visuals.hpp), factored out here since the widget draws several of
// these from a single shared origin (the widget center) instead of one from
// a world-projected point.
void drawScreenArrow(ImDrawList* draw_list, ImVec2 const& from_px, ImVec2 const& to_px, ImU32 color,
                     char const* label) {
    draw_list->AddLine(from_px, to_px, color, 2.0f);
    ImVec2 const delta{to_px.x - from_px.x, to_px.y - from_px.y};
    float const len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (len > 1.0f) {
        ImVec2 const unit{delta.x / len, delta.y / len};
        ImVec2 const perp{-unit.y, unit.x};
        ImVec2 const base{to_px.x - unit.x * fpsz::k_debug_arrow_head_length_px,
                          to_px.y - unit.y * fpsz::k_debug_arrow_head_length_px};
        ImVec2 const left{base.x + perp.x * fpsz::k_debug_arrow_head_width_px,
                          base.y + perp.y * fpsz::k_debug_arrow_head_width_px};
        ImVec2 const right{base.x - perp.x * fpsz::k_debug_arrow_head_width_px,
                           base.y - perp.y * fpsz::k_debug_arrow_head_width_px};
        draw_list->AddTriangleFilled(to_px, left, right, color);
    }
    if (label != nullptr) {
        draw_list->AddText(ImVec2(to_px.x + 4.0f, to_px.y + 4.0f), color, label);
    }
}

// Same vector set, colors, and labels as renderer.cpp's drawDebugVectors
// (render/visuals.hpp's DebugForceStyle constants): gravity, movement (when
// non-negligible), air drag (when non-negligible), thrust (while jetting),
// net -- plus the ground normal (gray, unlabeled, matching the at-ego line's
// look). Arrows radiate from the widget's center; direction is the world
// vector rotated into the current view (screen_dx = dot(camera_right, v),
// screen_dy = -dot(camera_up, v) -- screen y grows downward, so "up" in view
// space is negative screen y).
void drawDebugForceWidget3d(fpsz::render3d::Camera3D const& camera, int viewport_w,
                            fpsz::PlayerState const& state) {
    fpsz::render3d::CameraBasis const basis = fpsz::render3d::cameraBasis(camera);
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };

    ImVec2 const box_min(static_cast<float>(viewport_w) - k_widget_margin_px - k_widget_size_px,
                         k_widget_margin_px);
    ImVec2 const box_max(box_min.x + k_widget_size_px, box_min.y + k_widget_size_px);
    draw_list->AddRectFilled(box_min, box_max, k_widget_bg_color, k_widget_corner_radius_px);
    ImVec2 const center((box_min.x + box_max.x) * 0.5f, (box_min.y + box_max.y) * 0.5f);

    // accel is state.debug.*_accel in mm/s^2 (physics' native scale, see
    // physics/state.hpp); /1000 converts to m/s^2 to match
    // k_widget_px_per_m_per_s2 before rotating into the view and scaling.
    auto const arrow_for = [&](fpsz::Vec3d const& accel, fpsz::DebugForceStyle const& style) {
        fpsz::render3d::Vec3 const accel_mm{accel.x, accel.y, accel.z};
        double const screen_dx = fpsz::render3d::dot(basis.right, accel_mm) / 1000.0;
        double const screen_dy = -fpsz::render3d::dot(basis.up, accel_mm) / 1000.0;
        ImVec2 const to_px(center.x + static_cast<float>(screen_dx * k_widget_px_per_m_per_s2),
                           center.y + static_cast<float>(screen_dy * k_widget_px_per_m_per_s2));
        drawScreenArrow(draw_list, center, to_px, im_color(style.color), style.label);
    };

    arrow_for(state.debug.gravity_accel, fpsz::k_debug_gravity_style);
    if (fpsz::dot(state.debug.movement_accel, state.debug.movement_accel) >
        fpsz::k_debug_vector_min_accel_mm_per_s2 * fpsz::k_debug_vector_min_accel_mm_per_s2) {
        arrow_for(state.debug.movement_accel, fpsz::k_debug_movement_style);
    }
    if (fpsz::dot(state.debug.air_drag_accel, state.debug.air_drag_accel) >
        fpsz::k_debug_vector_min_accel_mm_per_s2 * fpsz::k_debug_vector_min_accel_mm_per_s2) {
        arrow_for(state.debug.air_drag_accel, fpsz::k_debug_air_drag_style);
    }
    if (state.jetting) {
        arrow_for(state.debug.thrust_accel, fpsz::k_debug_thrust_style);
    }
    arrow_for(state.debug.net_accel, fpsz::k_debug_net_style);

    // Ground normal echo (unit direction, fixed widget-space length -- see
    // k_widget_normal_length_px above; no accel scale applies).
    fpsz::render3d::Vec3 const normal{state.debug.ground_normal.x, state.debug.ground_normal.y,
                                      state.debug.ground_normal.z};
    double const normal_dx = fpsz::render3d::dot(basis.right, normal);
    double const normal_dy = -fpsz::render3d::dot(basis.up, normal);
    ImVec2 const normal_to_px(center.x + static_cast<float>(normal_dx * k_widget_normal_length_px),
                              center.y + static_cast<float>(normal_dy * k_widget_normal_length_px));
    drawScreenArrow(draw_list, center, normal_to_px, im_color(fpsz::k_debug_ground_normal_color),
                    nullptr);
}
// ---------------------------------------------------------------------------

void drawDebugVectors3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        fpsz::PlayerState const& state) {
    drawDebugForceWidget3d(camera, viewport_w, state);

    // Ground-normal line: true world-scale (not force-scaled), from the
    // sampled ground point through the capsule's height plus 1m -- mirrors
    // renderer.cpp's drawDebugVectors, minus the slice-horizontal projection
    // (unneeded: the 3D camera already sees the real world x/y). Kept exactly
    // as 3c drew it -- only the force arrows moved to the widget above.
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    double const height_above_ground_mm =
        static_cast<double>(fpsz::toMillimeters(state.position.z)) - state.debug.ground_height_mm;
    if (height_above_ground_mm < fpsz::k_ground_normal_show_distance_mm) {
        double const line_length_mm = height_mm + fpsz::k_ground_normal_extension_above_ego_mm;
        fpsz::render3d::Vec3 const world_xy = toRenderVec3(state.position);
        fpsz::render3d::Vec3 const ground_point{world_xy.x, world_xy.y,
                                                state.debug.ground_height_mm};
        fpsz::render3d::Vec3 const normal{state.debug.ground_normal.x, state.debug.ground_normal.y,
                                          state.debug.ground_normal.z};
        fpsz::render3d::Vec3 const line_end = ground_point + normal * line_length_mm;

        fpsz::render3d::ScreenPoint const from = fpsz::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), ground_point);
        fpsz::render3d::ScreenPoint const to = fpsz::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), line_end);
        if (!from.behind && !to.behind) {
            ImGui::GetForegroundDrawList()->AddLine(
                ImVec2(static_cast<float>(from.x), static_cast<float>(from.y)),
                ImVec2(static_cast<float>(to.x), static_cast<float>(to.y)),
                IM_COL32(fpsz::k_debug_ground_normal_color.r, fpsz::k_debug_ground_normal_color.g,
                         fpsz::k_debug_ground_normal_color.b, fpsz::k_debug_ground_normal_color.a),
                1.0f);
        }
    }
}
// ---------------------------------------------------------------------------

// Tab-held scoreboard overlay: the authoritative server stats joined with the
// roster for names (bots named locally). ImGui table, sorted by kills.
void drawScoreboard(std::vector<fpsz::PlayerScore> const& scores,
                    std::vector<fpsz::PlayerTag> const& roster,
                    std::vector<fpsz::PlayerState> const& bots, int window_width,
                    int window_height) {
    auto const name_for = [&](std::uint64_t id) -> std::string {
        for (fpsz::PlayerTag const& t : roster) {
            if (t.agent_id == id) return t.name;
        }
        for (fpsz::PlayerState const& b : bots) {
            if (b.agent_id == id) return botName(b.suit_type);
        }
        return "agent " + std::to_string(id);
    };
    std::vector<fpsz::PlayerScore> rows = scores;
    std::sort(rows.begin(), rows.end(), [](fpsz::PlayerScore const& a, fpsz::PlayerScore const& b) {
        return a.kills != b.kills ? a.kills > b.kills : a.damage_dealt > b.damage_dealt;
    });

    ImGui::SetNextWindowPos(ImVec2(window_width * 0.5f, window_height * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::Begin("Scoreboard", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::BeginTable("scores", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        for (char const* header : {"player", "K", "D", "dmg", "recv", "top m/s"}) {
            ImGui::TableSetupColumn(header);
        }
        ImGui::TableHeadersRow();
        for (fpsz::PlayerScore const& s : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name_for(s.agent_id).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.kills));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.deaths));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_dealt));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_taken));
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", static_cast<double>(s.top_speed_mm_s) / 1000.0);
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

}  // namespace

int main(int argc, char** argv) {
    // Config first: resolution, map, bindings, identity and the default net
    // port all flow from it. First run seeds the file with the defaults so
    // every knob is discoverable; a broken value never blocks the launch
    // (warn + default, see game_config.hpp).
    if (!std::filesystem::exists(k_config_path)) {
        std::ofstream(k_config_path) << fpsz::serializeGameConfig(fpsz::GameConfig{});
        std::printf("[config] wrote default %s -- edit it to taste\n", k_config_path);
    }
    // --configure: run the browser panel as a LAUNCHER and nothing else. It
    // edits the same fpsz.cfg text a hand edit would, and each start action
    // spawns an independent game/server child (this binary with flags), so one
    // window can run a server and join it repeatedly. Returns when the panel
    // is quit.
    if (parseNetConfig(argc, argv, 0).configure_first) {
        std::signal(SIGCHLD, SIG_IGN);  // auto-reap the launched children
        std::string self_path(4096, '\0');
        ssize_t const n = ::readlink("/proc/self/exe", self_path.data(), self_path.size() - 1);
        self_path.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
        if (self_path.empty()) self_path = argv[0];
        fpsz::ConfigServer config_server(0);
        std::string const url = "http://127.0.0.1:" + std::to_string(config_server.port()) + "/";
        std::printf("[config] launcher at %s\n", url.c_str());
        (void)std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str());
        config_server.servePanel(k_config_path, [&self_path](fpsz::StartAction const& action) {
            return launchGameProcess(self_path, action);
        });
        return 0;
    }
    std::vector<std::string> config_warnings;
    fpsz::GameConfig const config = fpsz::loadGameConfig(k_config_path, &config_warnings);
    for (std::string const& warning : config_warnings) {
        std::printf("[config] %s\n", warning.c_str());
    }
    std::printf("[config] playing as '%s'\n", config.player_name.c_str());
    int const window_width = config.window_width;
    int const window_height = config.window_height;
    std::chrono::duration<double> const min_frame_duration{1.0 / config.max_render_fps};
    // Resolve the config's scancode names into live bindings (movement is
    // sampled per frame; weapon selects are key-down edges in the event loop).
    fpsz::InputBindings bindings;
    resolveAction(config.bind_move_left, &bindings.move_left);
    resolveAction(config.bind_move_right, &bindings.move_right);
    resolveAction(config.bind_move_forward, &bindings.move_forward);
    resolveAction(config.bind_move_back, &bindings.move_back);
    resolveAction(config.bind_jump, &bindings.jump);
    resolveAction(config.bind_ski, &bindings.ski);
    resolveAction(config.bind_jet, &bindings.jet);
    // View toggle (Phase 2): key-down-edge driven like the weapon slots, so
    // keyboard-only via resolveBinding.
    SDL_Scancode toggle_view_keys[2];
    resolveBinding(config.bind_toggle_view, toggle_view_keys);
    SDL_Scancode weapon_keys[5][2];
    resolveBinding(config.bind_weapon_1, weapon_keys[0]);
    resolveBinding(config.bind_weapon_2, weapon_keys[1]);
    resolveBinding(config.bind_weapon_3, weapon_keys[2]);
    resolveBinding(config.bind_weapon_4, weapon_keys[3]);
    resolveBinding(config.bind_weapon_5, weapon_keys[4]);
    constexpr fpsz::WeaponType k_weapon_slots[5] = {
        fpsz::WeaponType::k_melee, fpsz::WeaponType::k_chaingun, fpsz::WeaponType::k_disc_launcher,
        fpsz::WeaponType::k_grenade_launcher, fpsz::WeaponType::k_mortar};
    SDL_FColor const player_color{static_cast<float>(config.player_color_r) / 255.0f,
                                  static_cast<float>(config.player_color_g) / 255.0f,
                                  static_cast<float>(config.player_color_b) / 255.0f, 1.0f};

    bool const render3d = config.render_mode == "3d";
    NetConfig const net = parseNetConfig(argc, argv, static_cast<std::uint16_t>(config.net_port));
    fpsz::GameMap map;
    try {
        map = fpsz::loadMap(config.map_path);
    } catch (std::exception const& e) {
        std::printf("Failed to load map '%s': %s\n", config.map_path.c_str(), e.what());
        std::printf("Run ./bazel-bin/src/fpsz/world/gen_rolling_hills from the repo root first.\n");
        return 1;
    }

    // Dedicated server: headless, no SDL, no window -- the pure authoritative
    // side. Runs until the process is terminated.
    if (net.mode == NetMode::k_serve) {
        fpsz::runDedicatedServer(
            &map, fpsz::ServeSettings{config.server_name, config.map_path, config.max_players},
            net.port);
        return 0;  // unreachable
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // The 3D path (render_mode = 3d) opens a plain window and drives it with
    // the SDL_GPU device; the 2D path keeps the SDL_Renderer slice view. Only
    // the window/backend setup and the present differ -- input, sim stepping,
    // sound and the HUD are shared below.
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (render3d) {
        window = SDL_CreateWindow("fpsz poc", window_width, window_height, 0);
        if (window == nullptr) {
            std::printf("SDL_CreateWindow failed: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
    } else {
        if (!SDL_CreateWindowAndRenderer("fpsz poc", window_width, window_height, 0, &window,
                                         &renderer)) {
            std::printf("SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);  // needed for the fading trail
    }

    fpsz::Camera camera = fpsz::makeDefaultCamera(window_width, window_height);
    fpsz::BirdsEyeCamera const birds_eye_camera =
        fpsz::makeBirdsEyeCamera(map, window_width, window_height);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    // The GPU context (3D path) owns its ImGui SDLGPU3 backend init/shutdown.
    // The 2D path keeps the SDL_Renderer ImGui backend, unchanged.
    std::optional<fpsz::render3d::GpuContext> gpu;
    // The terrain draw pass (item 1c): built once from the map after the GPU
    // device exists, matching the swapchain color format + the context's depth
    // format. 3D path only.
    std::optional<fpsz::render3d::TerrainRenderer> terrain_renderer;
    // The entity draw pass (item 2b): capsules/spheres for players,
    // projectiles, explosions and trails. Its canonical per-suit capsule
    // meshes are sized from the suit table here at the boundary (order must
    // match suitMeshIndex above). 3D path only.
    std::optional<fpsz::render3d::EntityRenderer> entity_renderer;
    if (render3d) {
        try {
            gpu.emplace(window);
            terrain_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                                     fpsz::render3d::k_depth_format, map);
            entity_renderer.emplace(gpu->device(), gpu->colorTargetFormat(),
                                    fpsz::render3d::k_depth_format,
                                    std::array<fpsz::render3d::EntityRenderer::CapsuleDims,
                                               fpsz::render3d::EntityRenderer::k_suit_mesh_count>{
                                        capsuleDimsForSuit(fpsz::SuitType::k_light),
                                        capsuleDimsForSuit(fpsz::SuitType::k_medium),
                                        capsuleDimsForSuit(fpsz::SuitType::k_heavy)});
        } catch (std::exception const& e) {
            std::printf("GPU init failed: %s\n", e.what());
            ImGui::DestroyContext();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 1;
        }
    } else {
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
    }

    fpsz::Slice active_slice;  // origin (0,0), direction +x: the original default
    // Recomputed on every respawn (below): the zoomed-out-fully scale
    // depends on the slice's actual in-map segment, which changes with
    // the slice's origin/angle.
    double min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, window_width);
    fpsz::PlayerState const initial_state =
        fpsz::makeSpawnState(map, 0.0, 0.0, fpsz::SuitType::k_light);

    fpsz::LatchedInputBuffer input_buffer;
    fpsz::SnapshotBuffer<fpsz::LocalPlayerView> state_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerState>> bots_buffer;
    fpsz::SnapshotBuffer<fpsz::RespawnRequest> respawn_buffer;
    // Movement-mode switch channel (docs/PLAN-first-person.md, Phase 2): the
    // view toggle's sim-side half, LOCAL play only (runPhysicsThread reads it
    // at its loop top; the host/client threads have no such channel until
    // Phase 4's server-announced clamp).
    fpsz::SnapshotBuffer<fpsz::ConstraintRequest> constraint_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::ProjectileState>> projectile_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::Explosion>> explosion_buffer;
    fpsz::SnapshotBuffer<fpsz::PhysicsTickTiming> timing_buffer;
    // Who agent ids ARE (name + color): published by the session threads,
    // rendered as nameplates/capsule tints. Agents without an entry are bots.
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerTag>> roster_buffer;
    fpsz::SnapshotBuffer<std::vector<fpsz::PlayerScore>> stats_buffer;
    // Sounds are "rendered" on their own thread (like visuals): the session
    // threads push SoundEvents, this thread plays them. Started here, stopped
    // with the physics thread below.
    fpsz::SoundQueue sound_queue;
    std::jthread sound_thread(fpsz::runSoundThread, &sound_queue);
    fpsz::PlayerIdentity const local_identity{config.player_name, config.player_color_r,
                                              config.player_color_g, config.player_color_b};
    // The physics thread depends on the net role: local single-player, listen-
    // server host, or a client joining a remote host. All three feed the same
    // render buffers, so the main loop below is identical for every mode.
    std::jthread physics_thread;
    switch (net.mode) {
        case NetMode::k_local:
            physics_thread =
                std::jthread(fpsz::runPhysicsThread, &input_buffer, &state_buffer, &bots_buffer,
                             &respawn_buffer, &constraint_buffer, &projectile_buffer,
                             &explosion_buffer, &timing_buffer, &roster_buffer, &stats_buffer,
                             &sound_queue, &map, initial_state, active_slice, local_identity);
            break;
        case NetMode::k_host:
            physics_thread = std::jthread(
                fpsz::runHostThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &projectile_buffer, &explosion_buffer, &timing_buffer, &roster_buffer,
                &stats_buffer, &sound_queue, &map, initial_state, active_slice, local_identity,
                fpsz::ServeSettings{config.server_name, config.map_path, config.max_players},
                net.port);
            break;
        case NetMode::k_client:
            physics_thread = std::jthread(
                fpsz::runClientThread, &input_buffer, &state_buffer, &bots_buffer, &respawn_buffer,
                &projectile_buffer, &explosion_buffer, &roster_buffer, &stats_buffer, &sound_queue,
                &map, net.host_address, net.port, local_identity);
            break;
        case NetMode::k_serve:
            break;  // handled above (headless path never reaches here)
    }

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    auto const start_time = std::chrono::steady_clock::now();

    // Deques, not vectors: entries expire strictly oldest-first, so pruning is
    // pop_front -- a vector's erase(begin()) shuffled the whole tail each tick.
    std::deque<fpsz::TrailEntry> trail;
    std::int64_t last_trail_tick_ns = -1;
    // fpsz::k_trail_lifetime_ns: render/visuals.hpp, shared with renderer.cpp.

    // One trail per live projectile, keyed by ProjectileState::id so
    // entries accumulate correctly across frames even as other
    // projectiles spawn/expire and shift the snapshot vector's indices.
    // A trail is only erased once it has no entries left of its own
    // (i.e. it's allowed to fade out for up to kTraillifetime even
    // after its ball has despawned), not the instant the ball is gone.
    std::map<std::uint64_t, std::deque<fpsz::TrailEntry>> projectile_trails;
    std::int64_t last_projectile_trail_tick_ns = -1;

    fpsz::AppMode app_mode = fpsz::AppMode::k_playing;
    fpsz::Vec3d pending_spawn_point{0.0, 0.0, 0.0};
    // Persists across respawns (only changed by pressing 1/2/3), not
    // reset every time the bird's-eye flow is entered.
    fpsz::SuitType pending_suit_type = fpsz::SuitType::k_light;
    // Unlike pending_suit_type, takes effect immediately -- there's no
    // "next respawn" commit point for a weapon swap, since switching
    // mid-air is fine. This is only a *request*: step() (physics thread)
    // is what actually owns PlayerState::current_weapon, validating the
    // switch against the equipped suit's slots every tick -- see
    // weapon.hpp's weaponAvailableForSuit.
    fpsz::WeaponType desired_weapon = fpsz::WeaponType::k_melee;
    std::uint64_t next_respawn_request_id = 1;
    // Death is a *level* check (no body, or armor <= 0, while playing), gated
    // by this latch rather than a falling edge. A falling-edge check
    // (was-alive-now-isn't) could *miss* the transition -- if the dead state
    // first reads in a frame where the previous state was already dead (e.g.
    // it died during the bird's-eye/stale-respawn window), no edge ever
    // fires and the ego is stuck dead-but-unkillable. Instead: fire
    // whenever playing and dead and not already awaiting an in-flight
    // respawn. `awaiting_respawn` is set the moment a respawn is published
    // (app_mode flips to k_playing synchronously, but state_buffer can
    // still return the stale pre-respawn dead snapshot for a frame or two)
    // and cleared by the first genuinely-alive snapshot, so the
    // stale window is skipped without ever masking a real death.
    bool awaiting_respawn = false;

    // Debug free-fly camera (item 1c), 3D path only. Controls (while active):
    //   F5           toggle fly mode (grabs the mouse via relative mode)
    //   F3           toggle the 3D debug overlay (force widget + ground normal)
    //   mouse        look (yaw/pitch)
    //   W/A/S/D      forward / left / back / right, relative to yaw
    //   Space / E    up;  C / Q  down
    //   Left Shift   speed boost
    // Item 3a replaces this with the gameplay chase camera. NOTE: the sim still
    // samples WASD every tick, so the ego keeps moving while you fly -- accepted
    // for this debug stage.
    fpsz::render3d::Camera3D fly_camera;
    fly_camera.position = {0.0, -200'000.0, 300'000.0};  // south of + above center
    fly_camera.yaw = 1.5707963267948966;                 // +pi/2: face +y (map center)
    fly_camera.pitch = -0.6;                             // tilt down so terrain fills view
    fly_camera.far_mm = 3'000'000.0;  // 3 km: see across the 800 m map through the fog
    bool fly_active = false;
    std::int64_t last_fly_ns = -1;
    // F3-toggled 3D debug overlay (item 3c rework, part 3): the corner force
    // widget + at-ego ground-normal line. Default ON to match 3c's prior
    // always-on behavior.
    bool debug3d_visible = true;

    // Gameplay chase camera (item 3a), 3D path only. Follows the ego along the
    // slice each frame; the mouse wheel dollies its perpendicular distance in/
    // out (replacing the 2D applyZoom in play mode). It is the active view while
    // playing; F5's fly camera overrides it while active (a debug mode). The
    // cursor stays a normal visible aim pointer in chase mode -- relative mouse
    // mode is fly-cam-only.
    fpsz::render3d::Camera3D chase_camera;
    double chase_distance_mm = k_chase_distance_default_mm;
    updateChaseCamera(&chase_camera, toRenderVec3(initial_state.position), active_slice,
                      chase_distance_mm);
    // Last valid 3D aim point, held when a picking ray misses the slice plane
    // (parallel/behind) so aiming never jumps -- seeded from the ego so the
    // first frames aim sanely.
    fpsz::Vec3d last_aim_world_position{
        static_cast<double>(fpsz::toMillimeters(initial_state.position.x)),
        static_cast<double>(fpsz::toMillimeters(initial_state.position.y)),
        static_cast<double>(fpsz::toMillimeters(initial_state.position.z))};

    // Static map-select camera (item 3b), 3D path only: the top-down respawn
    // view, replacing the 2D birds-eye camera. Never moves, so it is built once.
    fpsz::render3d::Camera3D const map_camera = makeMapSelectCamera(map);
    // Screen pixel -> world point on the terrain via the map camera, the 3D
    // counterpart of birdsEyeScreenToWorld. Returns nullopt when the ray misses
    // the terrain (e.g. a click on empty sky past the map edge), in which case
    // the caller ignores the click -- matching the 2D flow, which never
    // advances on a point it can't resolve.
    auto const pick_map_world = [&](float px, float py) -> std::optional<fpsz::Vec3d> {
        fpsz::render3d::Ray const ray =
            fpsz::render3d::screenRay(map_camera, px, py, static_cast<double>(window_width),
                                      static_cast<double>(window_height));
        fpsz::render3d::HeightfieldHit const hit = fpsz::render3d::intersectRayWithHeightfield(
            ray, map, k_map_pick_max_distance_mm, k_map_pick_step_mm);
        if (!hit.hit) return std::nullopt;
        return fpsz::Vec3d{hit.point.x, hit.point.y, hit.point.z};
    };

    // --- Third-person view state (docs/PLAN-first-person.md, Phase 2) ------
    // `third` is 3D + LOCAL play only: networked sessions stay clamped until
    // Phase 4's server-announced clamp, and the 2D backend has no mouselook
    // camera -- the toggle prints why it was ignored in either case. While
    // active, the sim runs UNCLAMPED (free heading, published through
    // constraint_buffer) and relative mouse mode steers the heading; toggling
    // back to `side` re-clamps to the vertical plane through the ego's current
    // position along its current heading (the natural continuation of the free
    // flight), which becomes the new active_slice for every existing consumer
    // (2D camera math, aim plane, respawn flow).
    bool const local_play = net.mode == NetMode::k_local;
    bool third_person = false;
    double third_heading_yaw = 0.0;  // radians; seeded from the slice on entry
    double third_view_pitch = 0.0;   // radians, clamped to +/-k_third_pitch_limit
    double third_distance_mm = k_third_distance_default_mm;  // mouse-wheel dolly
    std::uint64_t next_constraint_request_id = 1;
    fpsz::render3d::Camera3D third_camera;
    updateThirdPersonCamera(&third_camera, toRenderVec3(initial_state.position), third_heading_yaw,
                            third_view_pitch, third_distance_mm);
    // The ego's last known live position (render mm): what the re-clamp plane
    // anchors to. The toggle handler runs before this frame's snapshot read,
    // so it sees last frame's position -- one frame of drift is
    // presentation-level noise on a plane that passes through the ego anyway.
    fpsz::Vec3d last_ego_pos_mm{static_cast<double>(fpsz::toMillimeters(initial_state.position.x)),
                                static_cast<double>(fpsz::toMillimeters(initial_state.position.y)),
                                static_cast<double>(fpsz::toMillimeters(initial_state.position.z))};

    auto const publish_constraint = [&](fpsz::MovementConstraint const& constraint) {
        constraint_buffer.publish(
            fpsz::ConstraintRequest{next_constraint_request_id++, constraint});
    };
    // One owner for SDL relative mouse mode: mouselook (third person, while
    // actually playing -- map-select/respawn release the cursor back into a
    // pointer) or the debug fly camera. Called at every transition that
    // changes an input; the drain keeps deltas accumulated while unowned from
    // snapping the view on entry (same trick as the original F5 handler).
    auto const apply_mouse_mode = [&] {
        bool const want_relative =
            fly_active || (third_person && app_mode == fpsz::AppMode::k_playing);
        SDL_SetWindowRelativeMouseMode(window, want_relative);
        SDL_GetRelativeMouseState(nullptr, nullptr);
    };
    auto const enter_third_person = [&] {
        third_person = true;
        // Seed the heading from the current slice direction so the transition
        // doesn't snap: the free-heading sim starts moving exactly the way the
        // clamped one was.
        third_heading_yaw = std::atan2(active_slice.direction.y, active_slice.direction.x);
        third_view_pitch = 0.0;
        publish_constraint(fpsz::freeHeading());
        apply_mouse_mode();
    };
    auto const leave_third_person = [&] {
        third_person = false;
        if (app_mode == fpsz::AppMode::k_playing && !awaiting_respawn) {
            // Re-clamp to the vertical plane through the ego's current
            // position along its current heading. A dead/respawning ego keeps
            // the old slice instead (mid-respawn, active_slice already IS the
            // freshly picked one) -- last_ego_pos_mm would be the stale
            // pre-death position.
            active_slice = fpsz::Slice{
                last_ego_pos_mm,
                fpsz::Vec3d{std::cos(third_heading_yaw), std::sin(third_heading_yaw), 0.0}};
            min_pixels_per_mm = fpsz::minPixelsPerMm(map, active_slice, window_width);
        }
        publish_constraint(fpsz::clampedTo(active_slice));
        apply_mouse_mode();
    };
    // view_mode = third at launch, validated at the same gates as the toggle.
    if (config.view_mode == "third") {
        if (!render3d) {
            std::printf(
                "[view] view_mode = third needs render_mode = 3d -- staying in side view\n");
        } else if (!local_play) {
            std::printf(
                "[view] view_mode = third is local-play only until the networked clamp lands "
                "(docs/PLAN-first-person.md Phase 4) -- staying in side view\n");
        } else {
            enter_third_person();
        }
    }

    bool running = true;
    while (running) {
        auto const frame_start = std::chrono::steady_clock::now();
        std::int64_t const now_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(frame_start - start_time).count();

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_K) {
                app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
                apply_mouse_mode();  // map select is cursor-driven: release mouselook
            }
            // F5 toggles the debug fly camera (3D path only); relative mouse
            // mode grabs the cursor for look while active (owned by
            // apply_mouse_mode, which also drains accumulated deltas so
            // entering doesn't snap the view). Fly overrides third-person
            // mouselook while active.
            if (render3d && event.type == SDL_EVENT_KEY_DOWN &&
                event.key.scancode == SDL_SCANCODE_F5) {
                fly_active = !fly_active;
                apply_mouse_mode();
            }
            // bind_toggle_view (default Z): live side <-> third view switch,
            // mid-life, no respawn (docs/PLAN-first-person.md, Phase 2).
            // NOTE: per the plan, Z's FINAL semantics are first <-> third
            // (Phase 3); this interim side <-> third use gets re-scoped then
            // -- the user decides the final side-switch bind. Gated to 3D +
            // local play; see the third-person state block above the loop.
            if (event.type == SDL_EVENT_KEY_DOWN &&
                matchesBinding(event.key.scancode, toggle_view_keys)) {
                if (!render3d) {
                    std::printf("[view] third person needs render_mode = 3d -- toggle ignored\n");
                } else if (!local_play) {
                    std::printf(
                        "[view] third person is local-play only until the networked clamp "
                        "lands (docs/PLAN-first-person.md Phase 4) -- toggle ignored\n");
                } else if (third_person) {
                    leave_third_person();
                } else {
                    enter_third_person();
                }
            }
            // F3 toggles the 3D debug overlay (force widget + at-ego ground
            // normal), 3D path only -- item 3c rework, part 3.
            if (render3d && event.type == SDL_EVENT_KEY_DOWN &&
                event.key.scancode == SDL_SCANCODE_F3) {
                debug3d_visible = !debug3d_visible;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode != fpsz::AppMode::k_playing) {
                if (event.key.scancode == SDL_SCANCODE_1) {
                    pending_suit_type = fpsz::SuitType::k_light;
                } else if (event.key.scancode == SDL_SCANCODE_2) {
                    pending_suit_type = fpsz::SuitType::k_medium;
                } else if (event.key.scancode == SDL_SCANCODE_3) {
                    pending_suit_type = fpsz::SuitType::k_heavy;
                }
            }
            // Gated to k_playing -- the exact opposite condition from
            // the suit picker above, so the two bindings never collide
            // even though the defaults reuse 1/2/3 (the modes are mutually
            // exclusive by construction). Weapon slot keys come from
            // fpsz.cfg (bind_weapon_1..5, two keys per slot); a request
            // for a slot the equipped suit doesn't have is simply ignored
            // by step().
            if (event.type == SDL_EVENT_KEY_DOWN && app_mode == fpsz::AppMode::k_playing) {
                for (int slot = 0; slot < 5; ++slot) {
                    if (matchesBinding(event.key.scancode, weapon_keys[slot])) {
                        desired_weapon = k_weapon_slots[slot];
                    }
                }
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                float const wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                          ? -event.wheel.y
                                          : event.wheel.y;
                if (render3d) {
                    // Dolly the active gameplay camera in/out (wheel up = zoom
                    // in = smaller distance), replacing 2D applyZoom. Chase
                    // and third-person keep separate distances (each mode
                    // remembers its own zoom) but share the step/clamps.
                    double& dolly_mm = third_person ? third_distance_mm : chase_distance_mm;
                    dolly_mm *= std::pow(k_chase_dolly_step, -wheel_y);
                    dolly_mm =
                        std::clamp(dolly_mm, k_chase_distance_min_mm, k_chase_distance_max_mm);
                } else {
                    fpsz::applyZoom(&camera, wheel_y, min_pixels_per_mm);
                }
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT &&
                    app_mode != fpsz::AppMode::k_playing) {
                    app_mode = fpsz::AppMode::k_playing;  // cancel the bird's-eye selection
                    apply_mouse_mode();                   // back to playing: mouselook may re-grab
                } else if (event.button.button == SDL_BUTTON_LEFT) {
                    // Screen pixel -> world spawn point. The 3D path raymarches
                    // the map camera against the terrain (item 3b); the 2D path
                    // uses the birds-eye inverse transform. Both feed the EXACT
                    // same downstream spawn/slice variables below -- only the
                    // pixel->world step differs. A 3D pick can miss the terrain
                    // (click past the map edge): pickMapWorld returns nullopt and
                    // the click is ignored, so the mode never advances on an
                    // unresolved point. The 2D transform always resolves.
                    if (app_mode == fpsz::AppMode::k_birds_eye_select_spawn) {
                        std::optional<fpsz::Vec3d> const picked =
                            render3d ? pick_map_world(event.button.x, event.button.y)
                                     : std::optional<fpsz::Vec3d>(fpsz::birdsEyeScreenToWorld(
                                           birds_eye_camera, event.button.x, event.button.y));
                        if (picked) {
                            pending_spawn_point = *picked;
                            // Networked play shares ONE fixed slice so all agents
                            // interact on the same plane; snap the pick onto it
                            // (temporary testing simplification -- a single y=0 slice).
                            if (net.mode != NetMode::k_local) pending_spawn_point.y = 0.0;
                            app_mode = fpsz::AppMode::k_birds_eye_select_direction;
                        }
                    } else if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
                        std::optional<fpsz::Vec3d> const picked =
                            render3d ? pick_map_world(event.button.x, event.button.y)
                                     : std::optional<fpsz::Vec3d>(fpsz::birdsEyeScreenToWorld(
                                           birds_eye_camera, event.button.x, event.button.y));
                        if (picked) {
                            fpsz::Vec3d const second_point = *picked;
                            fpsz::Vec3d direction = second_point - pending_spawn_point;
                            direction.z = 0.0;
                            double const dir_len = std::sqrt(fpsz::dot(direction, direction));
                            direction = dir_len > 1e-6 ? direction * (1.0 / dir_len)
                                                       : fpsz::Vec3d{1.0, 0.0, 0.0};

                            // Local play: the slice is player-chosen. Networked: keep
                            // the shared fixed slice (the host owns the world slice;
                            // the client inherits it from snapshots).
                            if (net.mode == NetMode::k_local) {
                                active_slice = fpsz::Slice{pending_spawn_point, direction};
                            }
                            min_pixels_per_mm =
                                fpsz::minPixelsPerMm(map, active_slice, window_width);
                            camera.pixels_per_mm =
                                std::min(camera.pixels_per_mm, fpsz::k_max_pixels_per_mm);
                            camera.pixels_per_mm =
                                std::max(camera.pixels_per_mm, min_pixels_per_mm);

                            fpsz::RespawnRequest respawn;
                            respawn.request_id = next_respawn_request_id++;
                            respawn.initial_state =
                                fpsz::makeSpawnState(map, pending_spawn_point.x,
                                                     pending_spawn_point.y, pending_suit_type);
                            respawn.slice = active_slice;
                            respawn_buffer.publish(respawn);
                            // Suppress the death re-trigger until this respawn's
                            // fresh (alive) snapshot actually arrives -- see
                            // awaiting_respawn's declaration.
                            awaiting_respawn = true;

                            trail.clear();
                            last_trail_tick_ns = -1;
                            projectile_trails.clear();
                            last_projectile_trail_tick_ns = -1;
                            app_mode = fpsz::AppMode::k_playing;
                            if (third_person) {
                                // Fresh life in third person: the session
                                // preserved free heading across the respawn
                                // (no new constraint request needed); re-seed
                                // the mouselook heading from the direction
                                // just picked so the first frames fly the way
                                // the player pointed.
                                third_heading_yaw = std::atan2(direction.y, direction.x);
                                third_view_pitch = 0.0;
                            }
                            apply_mouse_mode();  // playing again: mouselook may re-grab
                        }
                    }
                    // Firing itself (app_mode == k_playing) needs no
                    // handling here anymore -- step() (physics thread)
                    // reads PlayerInputState::fire_held every tick and
                    // owns the entire cooldown-gated fire decision, so
                    // render-thread lag can never affect how firing
                    // feels. See sampleInput below for fire_held/
                    // aim_world_position.
                }
            }
        }

        // Third-person mouselook: consume the relative mouse deltas into the
        // heading + camera pitch. Skipped while the fly camera is active (F5
        // overrides -- the fly block below consumes the deltas instead) and
        // outside play (map select releases the cursor). Same sign convention
        // and per-pixel scale family as the fly camera. Pitch is view/aim
        // only -- the sim never consumes it (movement stays horizontal).
        if (render3d && third_person && !fly_active && app_mode == fpsz::AppMode::k_playing) {
            float rel_dx = 0.0f;
            float rel_dy = 0.0f;
            SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
            third_heading_yaw -= rel_dx * k_third_mouse_sensitivity;  // drag right -> turn right
            third_view_pitch -= rel_dy * k_third_mouse_sensitivity;   // drag up -> look up
            third_view_pitch =
                std::clamp(third_view_pitch, -k_third_pitch_limit, k_third_pitch_limit);
        }

        // Aiming: a pure screen/camera projection (see renderer.hpp's
        // screenToWorld) computed here, where the camera/active slice
        // live -- the *only* piece of "targeting determined on screen"
        // data handed to physics is this plain world-space point.
        // step()/spawnFiredProjectile derive the actual aim direction
        // themselves from this point minus the ego's own position, so
        // the physics thread never touches camera/screen state, and a
        // lagging render thread can't desync where a shot actually goes.
        float mouse_x = 0.0f;
        float mouse_y = 0.0f;
        SDL_GetMouseState(&mouse_x, &mouse_y);
        fpsz::Vec3d aim_world_position;
        if (render3d && third_person) {
            // Third person aims down the CENTER crosshair ray (the cursor is
            // captured; drawCrosshair marks the spot): screen-center ray ->
            // first terrain hit, else a far point along the ray -- aim stays a
            // plain world point, the sim's semantics don't change. Uses last
            // frame's camera like the chase path below (one-frame lag).
            fpsz::render3d::Ray const ray = fpsz::render3d::screenRay(
                third_camera, static_cast<double>(window_width) * 0.5,
                static_cast<double>(window_height) * 0.5, static_cast<double>(window_width),
                static_cast<double>(window_height));
            fpsz::render3d::HeightfieldHit const hit = fpsz::render3d::intersectRayWithHeightfield(
                ray, map, k_third_aim_max_distance_mm, k_third_aim_step_mm);
            fpsz::render3d::Vec3 const aim_point =
                hit.hit ? hit.point : ray.origin + ray.direction * k_third_aim_max_distance_mm;
            last_aim_world_position = fpsz::Vec3d{aim_point.x, aim_point.y, aim_point.z};
            aim_world_position = last_aim_world_position;
        } else if (render3d) {
            // 3D aiming parity: the mouse pixel -> a picking ray through the
            // active view camera -> the world point where that ray crosses the
            // vertical slice plane. This is EXACTLY the world point the 2D
            // screenToWorld returns for the equivalent screen pixel, so the sim
            // (which derives launch direction from aim - ego position) never
            // notices the camera changed. The active view camera is last frame's
            // (updated after followCamera below), matching the 2D path's one-
            // frame camera lag. In fly mode the cursor is grabbed, so the ray is
            // meaningless -- we still feed it (debug mode; the sim keeps aiming).
            fpsz::render3d::Camera3D const& aim_camera = fly_active ? fly_camera : chase_camera;
            fpsz::render3d::Ray const ray = fpsz::render3d::screenRay(
                aim_camera, mouse_x, mouse_y, static_cast<double>(window_width),
                static_cast<double>(window_height));
            fpsz::render3d::PlaneHit const hit = fpsz::render3d::intersectRayWithVerticalPlane(
                ray, {active_slice.origin.x, active_slice.origin.y, active_slice.origin.z},
                {active_slice.direction.x, active_slice.direction.y, active_slice.direction.z});
            if (hit.hit) {
                last_aim_world_position = fpsz::Vec3d{hit.point.x, hit.point.y, hit.point.z};
            }
            // Ray missed the plane (parallel/behind): keep the previous aim
            // point rather than snapping.
            aim_world_position = last_aim_world_position;
        } else {
            aim_world_position = fpsz::screenToWorld(camera, active_slice, mouse_x, mouse_y);
        }

        // In third person, view_yaw/view_pitch come from the mouselook heading
        // and camera pitch (quantized inside sampleInput) -- the unclamped sim
        // steers by the yaw. In side/2D, no override: the slice-direction
        // placeholder fill stays byte-identical to today.
        std::optional<fpsz::MouseLookAngles> const mouselook =
            third_person ? std::optional<fpsz::MouseLookAngles>(
                               fpsz::MouseLookAngles{third_heading_yaw, third_view_pitch})
                         : std::nullopt;
        fpsz::PlayerInputState const input =
            fpsz::sampleInput(fpsz::tickFromNanos(now_ns), aim_world_position, desired_weapon,
                              bindings, active_slice, mouselook);
        input_buffer.publish(input);

        fpsz::LocalPlayerView const local_view = state_buffer.read();
        fpsz::PlayerState const& snapshot = local_view.state;
        // Zero-copy reads for the vector-valued buffers: readShared hands out
        // the physics thread's immutable snapshot; only the pointer crosses
        // the lock (the physics thread publishes a fresh one each tick).
        auto const bots_shared = bots_buffer.readShared();
        auto const projectiles_shared = projectile_buffer.readShared();
        auto const explosions_shared = explosion_buffer.readShared();
        std::vector<fpsz::PlayerState> const& bots = *bots_shared;
        std::vector<fpsz::ProjectileState> const& projectiles = *projectiles_shared;
        std::vector<fpsz::Explosion> const& explosions = *explosions_shared;
        fpsz::PhysicsTickTiming const timing = timing_buffer.read();
        // Unwrapped once for the render/trail bookkeeping below, which is
        // kept in raw int64 nanoseconds (render-side timing is out of the
        // physics-units migration's scope -- see core/units.hpp).
        std::int64_t const snapshot_ns = fpsz::toNanos(snapshot.timestamp);

        // Dead or bodiless -- "triggers the respawn screen": reuses the
        // same bird's-eye picker the K key opens manually, rather than a
        // separate death screen, since the dead ego simply isn't worth
        // rendering until a fresh respawn picks a new spawn point/suit.
        // "No body" (unspawned client / any pruned dead agent, the host ego
        // included) is explicit via has_body.
        // A genuinely-alive snapshot clears the respawn latch; otherwise, if
        // we're playing and dead and not mid-respawn, the ego died -> send
        // it to the same bird's-eye picker. Level check + latch, not a
        // falling edge -- see awaiting_respawn's declaration for why.
        if (local_view.has_body && snapshot.armor > 0) {
            awaiting_respawn = false;
        } else if (app_mode == fpsz::AppMode::k_playing && !awaiting_respawn) {
            app_mode = fpsz::AppMode::k_birds_eye_select_spawn;
            apply_mouse_mode();  // died: the respawn picker needs the cursor back
        }
        // Track the ego's last live position -- the anchor for the re-clamp
        // plane when toggling third -> side (see leave_third_person).
        if (local_view.has_body) {
            last_ego_pos_mm =
                fpsz::Vec3d{static_cast<double>(fpsz::toMillimeters(snapshot.position.x)),
                            static_cast<double>(fpsz::toMillimeters(snapshot.position.y)),
                            static_cast<double>(fpsz::toMillimeters(snapshot.position.z))};
        }
        double const slice_coord = fpsz::sliceCoordinate(
            active_slice, static_cast<double>(fpsz::toMillimeters(snapshot.position.x)),
            static_cast<double>(fpsz::toMillimeters(snapshot.position.y)));
        fpsz::followCamera(&camera, slice_coord,
                           static_cast<double>(fpsz::toMillimeters(snapshot.position.z)), map,
                           active_slice, window_width, window_height);
        // Gameplay chase camera follows the ego every frame (3D path). Direct,
        // un-smoothed track: it always matches the ego exactly, so respawns need
        // no snap. Used next frame for aiming and this frame for the view.
        if (render3d) {
            updateChaseCamera(&chase_camera, toRenderVec3(snapshot.position), active_slice,
                              chase_distance_mm);
            // The third-person camera tracks every frame too (cheap, and it
            // keeps the toggle snap-free in both directions); it only *shows*
            // while third_person is active.
            updateThirdPersonCamera(&third_camera, toRenderVec3(snapshot.position),
                                    third_heading_yaw, third_view_pitch, third_distance_mm);
        }

        if (snapshot_ns != last_trail_tick_ns) {
            trail.push_back(fpsz::TrailEntry{snapshot_ns, fpsz::toRenderVec3i(snapshot.position)});
            last_trail_tick_ns = snapshot_ns;
        }
        while (!trail.empty() &&
               snapshot_ns - trail.front().timestamp_ns >= fpsz::k_trail_lifetime_ns) {
            trail.pop_front();
        }

        if (snapshot_ns != last_projectile_trail_tick_ns) {
            for (fpsz::ProjectileState const& projectile : projectiles) {
                projectile_trails[projectile.id].push_back(fpsz::TrailEntry{
                    snapshot_ns, fpsz::toRenderVec3i(projectile.position), projectile.kind});
            }
            last_projectile_trail_tick_ns = snapshot_ns;
        }
        for (auto it = projectile_trails.begin(); it != projectile_trails.end();) {
            std::deque<fpsz::TrailEntry>& entries = it->second;
            while (!entries.empty() &&
                   snapshot_ns - entries.front().timestamp_ns >= fpsz::k_trail_lifetime_ns) {
                entries.pop_front();
            }
            if (entries.empty()) {
                it = projectile_trails.erase(it);
            } else {
                ++it;
            }
        }

        ++frame_count;
        auto const now = std::chrono::steady_clock::now();
        double const elapsed = std::chrono::duration<double>(now - fps_window_start).count();
        if (elapsed >= 1.0) {
            fps = frame_count / elapsed;
            frame_count = 0;
            fps_window_start = now;
        }

        // Debug fly-camera integration (3D path). Pure presentation: it never
        // touches the sim -- see the control comment at fly_camera's declaration.
        if (render3d && fly_active) {
            double dt = 0.0;
            if (last_fly_ns >= 0)
                dt = std::min(0.1, static_cast<double>(now_ns - last_fly_ns) / 1e9);
            last_fly_ns = now_ns;

            float rel_dx = 0.0f;
            float rel_dy = 0.0f;
            SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
            fly_camera.yaw -= rel_dx * k_fly_mouse_sensitivity;    // drag right -> look right
            fly_camera.pitch -= rel_dy * k_fly_mouse_sensitivity;  // drag up -> look up
            fly_camera.pitch = std::clamp(fly_camera.pitch, -k_fly_pitch_limit, k_fly_pitch_limit);

            bool const* keys = SDL_GetKeyboardState(nullptr);
            bool const boost = keys[SDL_SCANCODE_LSHIFT];
            double const speed = k_fly_speed_mm_per_s * dt * (boost ? k_fly_boost : 1.0);
            double const cy = std::cos(fly_camera.yaw);
            double const sy = std::sin(fly_camera.yaw);
            fpsz::render3d::Vec3 const fwd{cy, sy, 0.0};     // horizontal forward
            fpsz::render3d::Vec3 const right{sy, -cy, 0.0};  // matches camera right basis
            if (keys[SDL_SCANCODE_W]) fly_camera.position = fly_camera.position + fwd * speed;
            if (keys[SDL_SCANCODE_S]) fly_camera.position = fly_camera.position - fwd * speed;
            if (keys[SDL_SCANCODE_D]) fly_camera.position = fly_camera.position + right * speed;
            if (keys[SDL_SCANCODE_A]) fly_camera.position = fly_camera.position - right * speed;
            if (keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_E]) fly_camera.position.z += speed;
            if (keys[SDL_SCANCODE_C] || keys[SDL_SCANCODE_Q]) fly_camera.position.z -= speed;
        } else {
            last_fly_ns = now_ns;
        }

        // The 3D view this frame: while dead/respawning (any non-playing mode)
        // the static top-down map-select camera (item 3b) frames the whole
        // terrain for spawn picking; otherwise the gameplay camera for the
        // current view mode -- third-person mouselook or the side chase view
        // -- with the debug fly camera overriding while F5 has it active. The
        // terrain, entity and nameplate passes all consume whichever is active.
        bool const map_select = app_mode != fpsz::AppMode::k_playing;
        fpsz::render3d::Camera3D const& active_view_camera =
            map_select ? map_camera
                       : (fly_active ? fly_camera : (third_person ? third_camera : chase_camera));

        if (render3d) {
            gpu->newFrame();
        } else {
            ImGui_ImplSDLRenderer3_NewFrame();
        }
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        fpsz::HudState hud_state;
        hud_state.snapshot = snapshot;
        hud_state.app_mode = app_mode;
        hud_state.pending_suit_type = pending_suit_type;
        hud_state.fps = fps;
        hud_state.timing = timing;
        hud_state.projectile_count = static_cast<int>(projectiles.size());
        fpsz::drawPlayerDebugPanel(hud_state);
        fpsz::drawStatusBars(hud_state, window_width, window_height);
        fpsz::drawSpeedGauge(hud_state, window_width, window_height);
        fpsz::drawWeaponHud(hud_state, window_width, window_height);

        // Center crosshair -- the third-person aim reticle (the cursor is
        // captured by relative mouse mode, so there is no pointer to aim
        // with). Hidden while the fly camera holds the view: the crosshair
        // ray comes from the third-person camera, not the fly camera.
        if (render3d && third_person && app_mode == fpsz::AppMode::k_playing && !fly_active) {
            drawCrosshair(window_width, window_height);
        }

        // Scoreboard while Tab is held -- authoritative server stats joined
        // with the roster for names.
        if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB]) {
            drawScoreboard(*stats_buffer.readShared(), *roster_buffer.readShared(), bots,
                           window_width, window_height);
        }

        // Debug force arrows: 2D uses the slice camera's affine projection;
        // 3D uses worldToScreen via active_view_camera (item 3c) -- same gate,
        // same ego-only scope as the 2D call.
        if (!render3d && app_mode == fpsz::AppMode::k_playing) {
            fpsz::drawDebugVectors(camera, active_slice, snapshot);
        }
        if (render3d && app_mode == fpsz::AppMode::k_playing && debug3d_visible) {
            drawDebugVectors3d(active_view_camera, window_width, window_height, snapshot);
        }

        // Nameplates + health bars (item 2c), 3D path only -- bots then the
        // ego, mirroring the 2D branch's drawPlayer call order below (2D
        // draws the ego's own plate too, via its call on `snapshot`, so this
        // mirrors that rather than skipping the ego).
        if (render3d && app_mode == fpsz::AppMode::k_playing) {
            auto const roster_shared = roster_buffer.readShared();
            for (fpsz::PlayerState const& other : bots) {
                fpsz::PlayerTag const* tag = nullptr;
                for (fpsz::PlayerTag const& candidate : *roster_shared) {
                    if (candidate.agent_id == other.agent_id) {
                        tag = &candidate;
                        break;
                    }
                }
                char const* name = tag != nullptr ? tag->name.c_str() : botName(other.suit_type);
                drawNameplate3d(active_view_camera, window_width, window_height, other, name);
            }
            drawNameplate3d(active_view_camera, window_width, window_height, snapshot,
                            config.player_name.c_str());
        }

        ImGui::Render();

        if (render3d) {
            // Terrain + entities under the HUD, over the fog/clear color
            // (20,20,30). MVP is projection * view (model = identity: terrain
            // verts are already in world millimetres); narrow the double math
            // to float32 at upload, column-major order preserved (camera3d.hpp).
            double const aspect =
                static_cast<double>(window_width) / static_cast<double>(window_height);
            fpsz::render3d::Mat4 const view = fpsz::render3d::viewMatrix(active_view_camera);
            fpsz::render3d::Mat4 const proj =
                fpsz::render3d::projectionMatrix(active_view_camera, aspect);
            fpsz::render3d::Mat4 const mvp = proj * view;
            float mvp_f[16];
            for (int i = 0; i < 16; ++i) mvp_f[i] = static_cast<float>(mvp.data[i]);
            float const cam_x = static_cast<float>(active_view_camera.position.x);
            float const cam_y = static_cast<float>(active_view_camera.position.y);
            float const cam_z = static_cast<float>(active_view_camera.position.z);

            // Entity draws (item 2b), submitted CPU-side here and recorded
            // into the pass after the terrain below. Consumes exactly the
            // same snapshot state, in the same order, gated to k_playing
            // exactly like the 2D entity block (dead ego / respawn flow flips
            // app_mode before this point, so dead players are skipped the
            // same way; the birds-eye respawn view's 3D port is item 3b).
            entity_renderer->begin(mvp, active_view_camera.position,
                                   fpsz::render3d::cameraBasis(active_view_camera).forward);
            if (app_mode == fpsz::AppMode::k_playing) {
                // Other agents first, then the ego -- roster color for real
                // players, k_bot_color for bots, mirroring the 2D branch
                // (order is cosmetic here: depth testing settles overlap).
                auto const roster_shared = roster_buffer.readShared();
                for (fpsz::PlayerState const& other : bots) {
                    fpsz::PlayerTag const* tag = nullptr;
                    for (fpsz::PlayerTag const& candidate : *roster_shared) {
                        if (candidate.agent_id == other.agent_id) {
                            tag = &candidate;
                            break;
                        }
                    }
                    SDL_FColor const color =
                        tag != nullptr ? SDL_FColor{static_cast<float>(tag->color_r) / 255.0f,
                                                    static_cast<float>(tag->color_g) / 255.0f,
                                                    static_cast<float>(tag->color_b) / 255.0f, 1.0f}
                                       : k_bot_color;
                    entity_renderer->addCapsule(suitMeshIndex(other.suit_type),
                                                toRenderVec3(other.position), color);
                    // Shield shell (item 2d): mirrors 2D's per-capsule blue
                    // border, drawn for every capsule via drawPlayer.
                    if (shieldDrawBorder(other)) {
                        entity_renderer->addTranslucentCapsule(
                            suitMeshIndex(other.suit_type), toRenderVec3(other.position),
                            k_shield_shell_inflate_scale, k_shield_shell_color);
                    }
                }
                entity_renderer->addCapsule(suitMeshIndex(snapshot.suit_type),
                                            toRenderVec3(snapshot.position), player_color);
                if (shieldDrawBorder(snapshot)) {
                    entity_renderer->addTranslucentCapsule(
                        suitMeshIndex(snapshot.suit_type), toRenderVec3(snapshot.position),
                        k_shield_shell_inflate_scale, k_shield_shell_color);
                }

                // Projectiles: opaque spheres, size/color per kind from the
                // same tables the 2D path reads.
                for (fpsz::ProjectileState const& p : projectiles) {
                    entity_renderer->addSphere(
                        toRenderVec3(p.position),
                        fpsz::physicsPropertiesForProjectile(p.kind).radius_mm,
                        fpsz::colorForProjectileKind(p.kind));
                }

                // Ego trail: translucent spheres of the suit's radius at the
                // historical capsule centers (positions anchor at the feet),
                // fading 50% -> 0 over 1 s like drawTrail.
                {
                    fpsz::render3d::EntityRenderer::CapsuleDims const dims =
                        capsuleDimsForSuit(snapshot.suit_type);
                    double const half_height_mm =
                        static_cast<double>(dims.cylinder_height_mm) / 2.0 +
                        static_cast<double>(dims.radius_mm);
                    for (fpsz::TrailEntry const& entry : trail) {
                        std::int64_t const age_ns = snapshot_ns - entry.timestamp_ns;
                        if (age_ns < 0 || age_ns >= fpsz::k_trail_lifetime_ns) continue;
                        SDL_FColor color = fpsz::k_ego_trail_color;
                        color.a = fpsz::k_trail_start_alpha *
                                  (1.0f - static_cast<float>(age_ns) /
                                              static_cast<float>(fpsz::k_trail_lifetime_ns));
                        fpsz::render3d::Vec3 center = toRenderVec3(entry.position);
                        center.z += half_height_mm;
                        entity_renderer->addTranslucentSphere(
                            center, static_cast<double>(dims.radius_mm), color);
                    }
                }

                // Projectile trails: one translucent sphere per historical
                // tick position, sized/colored per kind, same 1 s fade as
                // drawProjectileTrail.
                for (auto const& [id, entries] : projectile_trails) {
                    for (fpsz::TrailEntry const& entry : entries) {
                        std::int64_t const age_ns = snapshot_ns - entry.timestamp_ns;
                        if (age_ns < 0 || age_ns >= fpsz::k_trail_lifetime_ns) continue;
                        SDL_FColor color = fpsz::colorForProjectileKind(entry.kind);
                        color.a = fpsz::k_trail_start_alpha *
                                  (1.0f - static_cast<float>(age_ns) /
                                              static_cast<float>(fpsz::k_trail_lifetime_ns));
                        entity_renderer->addTranslucentSphere(
                            toRenderVec3(entry.position),
                            fpsz::physicsPropertiesForProjectile(entry.kind).radius_mm, color);
                    }
                }

                // Explosions: expanding, fading translucent spheres -- the
                // physics radius scaled by age fraction, alpha 1 -> 0 over
                // 350 ms, exactly drawExplosions' curve.
                for (fpsz::Explosion const& explosion : explosions) {
                    std::int64_t const age_ns =
                        snapshot_ns - fpsz::toNanos(explosion.spawn_timestamp);
                    if (age_ns < 0 || age_ns >= fpsz::k_explosion_visual_lifetime_ns) continue;
                    float const age_fraction =
                        static_cast<float>(age_ns) /
                        static_cast<float>(fpsz::k_explosion_visual_lifetime_ns);
                    SDL_FColor color =
                        fpsz::colorForProjectileKind(explosion.source_projectile_kind);
                    color.a = 1.0f - age_fraction;
                    entity_renderer->addTranslucentSphere(
                        toRenderVec3(explosion.position),
                        explosion.radius_mm * static_cast<double>(age_fraction), color);
                }
            } else {
                // Map-select respawn preview (item 3b), mirroring the 2D birds-
                // eye view's spawn dot + slice-direction line "in spirit": only
                // once a spawn point is chosen (k_birds_eye_select_direction, the
                // same gate as the 2D spawn_marker below) show the yellow spawn
                // marker plus a translucent-sphere polyline running from it to
                // the current mouse position on the terrain. Each polyline dot
                // rides the ground via sampleGround, so the line hugs the hills.
                if (app_mode == fpsz::AppMode::k_birds_eye_select_direction) {
                    auto lift_to_ground = [&](double x_mm, double y_mm) {
                        return fpsz::render3d::Vec3{x_mm, y_mm,
                                                    fpsz::sampleGround(map, x_mm, y_mm).height_mm +
                                                        k_map_preview_z_offset_mm};
                    };
                    entity_renderer->addSphere(
                        lift_to_ground(pending_spawn_point.x, pending_spawn_point.y),
                        k_map_marker_radius_mm, k_map_spawn_marker_color);

                    std::optional<fpsz::Vec3d> const cursor = pick_map_world(mouse_x, mouse_y);
                    if (cursor) {
                        for (int i = 1; i <= k_map_dir_dot_count; ++i) {
                            double const t = static_cast<double>(i) / k_map_dir_dot_count;
                            double const x =
                                pending_spawn_point.x + (cursor->x - pending_spawn_point.x) * t;
                            double const y =
                                pending_spawn_point.y + (cursor->y - pending_spawn_point.y) * t;
                            entity_renderer->addTranslucentSphere(
                                lift_to_ground(x, y), k_map_dir_dot_radius_mm, k_map_dir_line_color);
                        }
                    }
                }
            }

            gpu->renderFrame(SDL_FColor{20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f},
                             [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
                                 terrain_renderer->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z);
                                 entity_renderer->render(cmd, pass);
                             });
        } else {
            SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
            SDL_RenderClear(renderer);

            if (app_mode == fpsz::AppMode::k_playing) {
                fpsz::drawGround(renderer, camera, map, active_slice, window_width, window_height);
                fpsz::drawTrail(renderer, camera, active_slice, trail, snapshot_ns,
                                snapshot.suit_type);
                // Other agents on the slice, drawn before (under) the ego so the
                // player's own capsule stays on top where they overlap. Agents
                // with a roster entry are real players (their announced name +
                // color); the rest are bots (derived name, neutral gray).
                auto const roster_shared = roster_buffer.readShared();
                for (fpsz::PlayerState const& other : bots) {
                    fpsz::PlayerTag const* tag = nullptr;
                    for (fpsz::PlayerTag const& candidate : *roster_shared) {
                        if (candidate.agent_id == other.agent_id) {
                            tag = &candidate;
                            break;
                        }
                    }
                    SDL_FColor const color =
                        tag != nullptr ? SDL_FColor{static_cast<float>(tag->color_r) / 255.0f,
                                                    static_cast<float>(tag->color_g) / 255.0f,
                                                    static_cast<float>(tag->color_b) / 255.0f, 1.0f}
                                       : k_bot_color;
                    char const* name =
                        tag != nullptr ? tag->name.c_str() : botName(other.suit_type);
                    fpsz::drawPlayer(renderer, camera, active_slice, other, color, name);
                }
                fpsz::drawPlayer(renderer, camera, active_slice, snapshot, player_color,
                                 config.player_name.c_str());
                for (auto const& [id, entries] : projectile_trails) {
                    fpsz::drawProjectileTrail(renderer, camera, active_slice, entries, snapshot_ns);
                }
                fpsz::drawProjectiles(renderer, camera, active_slice, projectiles);
                fpsz::drawExplosions(renderer, camera, active_slice, explosions, snapshot_ns);
            } else {
                fpsz::Vec3d const* spawn_marker =
                    app_mode == fpsz::AppMode::k_birds_eye_select_direction ? &pending_spawn_point
                                                                            : nullptr;
                fpsz::drawBirdsEyeView(renderer, birds_eye_camera, map, spawn_marker, mouse_x,
                                       mouse_y);
            }

            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
            SDL_RenderPresent(renderer);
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

    // The GPU context (3D path) shuts down its own ImGui backends and releases
    // the device in its destructor; the 2D path shuts down the SDL_Renderer
    // backend explicitly. Either way the ImGui context is destroyed last.
    if (render3d) {
        gpu.reset();
    } else {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
    }
    ImGui::DestroyContext();

    if (renderer != nullptr) SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
