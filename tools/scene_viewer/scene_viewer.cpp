#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/app/frame_scene.hpp"
#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/app/session.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/scene_viewer/scene_script.hpp"

// tools/scene_viewer: boots the 3D renderer on a scripted scene (one suit on
// a plane or a real map, a chosen camera), steps stepWorld through the
// scripted commands at 100 Hz, and writes a screenshot at every scripted
// time -- see PLAN-weapon-models.md's Phase A. Never links net/serve; the
// only sim it drives is the one it steps itself.

namespace {

using unbound::tools::SceneAction;
using unbound::tools::SceneCamera;
using unbound::tools::SceneScript;
using unbound::tools::SceneSpawn;

constexpr std::int64_t k_tick_ms = unbound::k_physics_tick_ns / 1'000'000;
// How far past the ego the synthesized aim_target sits -- only its DIRECTION
// (from the ego's own capsule center) matters to the sim, so any point this
// far out on the scripted look ray is equivalent to any other.
constexpr double k_aim_distance_mm = 10'000.0;

// The map to render: the flat test-fixture plane (a single solid floor at
// z = 0, no slab or shaft, so ground shots and the default spawn point never
// land in a pit -- see ISSUES.md "scene_viewer usability batch" (n)), a real
// shipped map resolved the way the game resolves `config.map_path`, or --
// when `--map` names a ".fpsmap" file directly -- that exact path, loaded
// as-is (no maps/ prefix, no resolveRuntimePath): a scratch bake outside
// maps/ entirely, e.g. from testing:gen_skybox_probe + map_compile, never
// needs to sit under the checked-in maps/ tree just to be viewable.
[[nodiscard]] unbound::GameMap resolveMap(SceneScript const& script) {
    if (script.map_name.empty()) return unbound::flatFloor();
    constexpr std::string_view k_fpsmap_suffix = ".fpsmap";
    if (script.map_name.size() >= k_fpsmap_suffix.size() &&
        script.map_name.compare(script.map_name.size() - k_fpsmap_suffix.size(),
                                k_fpsmap_suffix.size(), k_fpsmap_suffix) == 0) {
        return unbound::loadMap(script.map_name);
    }
    std::string const path =
        unbound::platform::resolveRuntimePath("maps/" + script.map_name + ".fpsmap");
    return unbound::loadMap(path);
}

// The loadout to spawn with: `defaultLoadout(script.suit)` for `--loadout
// default` (0), or the matching SAVED config loadout (its own suit field,
// `--suit` is then advisory only) for `--loadout 1..9`. The numeric path
// reads `configs/` (or `UNBOUND_CONFIG_DIR`) exactly as the game does,
// including its first-run player-uid mint -- pass `UNBOUND_CONFIG_DIR` to a
// scratch directory to avoid touching a real one.
[[nodiscard]] unbound::Loadout resolveLoadout(SceneScript const& script) {
    if (script.loadout_index == 0) return unbound::defaultLoadout(script.suit);
    unbound::app::installLoadoutChoices();
    std::string config_dir;
    if (char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        env_dir != nullptr && env_dir[0] != '\0') {
        config_dir = env_dir;
    } else {
        config_dir = unbound::platform::resolveRuntimePath("configs");
    }
    unbound::GameConfig const config = unbound::loadGameConfigFromDomains(config_dir);
    return unbound::app::loadoutFromConfig(config, script.loadout_index);
}

// `--spawn`'s own height override, applied on top of `makeSpawnState`'s result (never touching
// `makeSpawnState` itself): `k_air` leaves its 10 m-above-ground spawn untouched (falling from
// there, today's default until this option existed); `k_ground` drops `state`'s z to the surface
// it would actually land and rest on, so the agent already stands on it at tick 0 instead of
// ~1.4 s into falling -- ground-gated effects and near-ground shots are then live from the first
// tick. `PlayerState::position` is the capsule's FEET (its lowest point; physics_world.cpp's own
// `stepAgent` comment and entity_renderer.cpp's `addCapsule` both anchor on that same point, half
// a body below the capsule's own center), so no suit-height offset is added on top -- resting
// means the feet sit exactly at the bearing face's height, same as `stepAgent`'s own ground clamp
// (`new_pos.z = contact.ground->height_mm`, physics_world.cpp). The surface itself is found by
// `classifyVolumeContact` -- the ACTUAL ground-contact code stepAgent resolves against, run once
// here with the suit's own capsule radius (`suitRadiusMm`, physics/suit.hpp) over the footprint at
// `state`'s spawn xy, queried from `state.position.z` (makeSpawnState's own 10 m-above-ground
// height, comfortably above any realistic map geometry to fall onto) -- unlike
// `world::spawnSurfaceHeight` (layer-0 terrain plus structure primitives only, spawn-time-only and
// never layer-aware beyond that), this is volume-aware over every terrain layer, structure and
// region exactly like a real fall from height would resolve, so a spawn under a multi-layer
// platform (unlike the flat single-layer test fixture) lands on its true top rather than sinking
// into it. `classifyVolumeContact` documents `ground` as absent only for an unbounded solid
// column (nothing to stand on at all); `spawnSurfaceHeight` is the fallback for that
// vanishingly-unlikely case, so this never fails to place the agent somewhere.
[[nodiscard]] unbound::PlayerState placeSpawnHeight(unbound::GameMap const& map,
                                                    SceneScript const& script,
                                                    unbound::PlayerState state) {
    if (script.spawn == SceneSpawn::k_air) return state;
    unbound::MilliMeterF64 const x_mm =
        unbound::milliMetersF64(static_cast<double>(unbound::toMillimeters(state.position.x)));
    unbound::MilliMeterF64 const y_mm =
        unbound::milliMetersF64(static_cast<double>(unbound::toMillimeters(state.position.y)));
    unbound::MilliMeterF64 const query_z_mm =
        unbound::milliMetersF64(static_cast<double>(unbound::toMillimeters(state.position.z)));
    unbound::FootprintDisc const disc{x_mm, y_mm, unbound::suitRadiusMm(state.suit_type)};
    unbound::VolumeContact const contact = unbound::classifyVolumeContact(map, disc, query_z_mm);
    unbound::MilliMeterF64 const surface = contact.ground.has_value()
                                               ? contact.ground->height_mm
                                               : unbound::spawnSurfaceHeight(map, x_mm, y_mm);
    state.position.z = unbound::exactLengthFromMm(std::llround(unbound::toMillimetersF64(surface)));
    return state;
}

// The PlayerInputState::aim_target the sim needs to derive a fire direction:
// any point `k_aim_distance_mm` out from the ego's own feet, along the
// scripted look ray (`view_yaw`/`view_pitch`, already resolved by
// inputForTick). Mirrors the game's own {ego, screen pick} aim pair, with the
// screen pick replaced by the script's look state.
[[nodiscard]] unbound::Vec3Point<unbound::ExactLength> aimTargetFor(unbound::PlayerState const& ego,
                                                                    std::uint16_t view_yaw,
                                                                    std::int16_t view_pitch) {
    double const yaw = unbound::yawFromQuantum(view_yaw);
    double const pitch = unbound::pitchFromQuantum(view_pitch);
    double const fx = static_cast<double>(unbound::toMillimeters(ego.position.x));
    double const fy = static_cast<double>(unbound::toMillimeters(ego.position.y));
    double const fz = static_cast<double>(unbound::toMillimeters(ego.position.z));
    double const dx = std::cos(pitch) * std::cos(yaw);
    double const dy = std::cos(pitch) * std::sin(yaw);
    double const dz = std::sin(pitch);
    return unbound::Vec3Point<unbound::ExactLength>{
        unbound::exactLengthFromMm(std::llround(fx + dx * k_aim_distance_mm)),
        unbound::exactLengthFromMm(std::llround(fy + dy * k_aim_distance_mm)),
        unbound::exactLengthFromMm(std::llround(fz + dz * k_aim_distance_mm))};
}

// How `--camera` maps to the abstract Renderer's own camera state.
// front/side/back/top all render through ViewMode::k_third with the agent's
// own aim direction held at a SCRIPT-FIXED yaw/pitch (`fixed_yaw`/
// `fixed_pitch`, ignoring any scripted `look` actions) -- but the third-
// person camera itself orbits around that fixed pose at `camera_yaw`/
// `camera_position_pitch` instead of following it, since
// FrameScene::look_heading_yaw/look_view_pitch alone would otherwise drive
// the camera position AND the held-item aim direction together, so every
// fixed yaw produced the same camera-relative framing (see ISSUES.md
// "scene_viewer: what the first pictures showed" (h)). `camera_yaw` values
// are chosen relative to `fixed_yaw`'s 0: front looks along it (0), side
// orbits a quarter turn (a true profile) and back a half turn (the far side
// from front). `top` instead sets `camera_position_pitch` close to -pi/2 --
// the third-person arm is otherwise horizontal-only (view_cameras.hpp), so a
// merely steep LOOK pitch at the ordinary camera height still clips into any
// tall geometry between the ordinary camera position and straight up;
// lifting the arm itself gives a genuine overhead vantage instead (see
// ISSUES.md (i)/(l)'s "known limit (b)" and its round-1 follow-up). first/
// third instead read the yaw/pitch the script's own `look` actions resolved
// to, tick by tick -- "the app's own cameras" -- and never set `camera_yaw`/
// `camera_position_pitch` (nullopt keeps the camera following that same
// scripted look, exactly like the real game).
struct CameraPlan {
    unbound::ViewMode view_mode = unbound::ViewMode::k_third;
    bool scripted_look = false;
    double fixed_yaw = 0.0;
    double fixed_pitch = 0.0;
    std::optional<double> camera_yaw;
    std::optional<double> camera_position_pitch;
};

[[nodiscard]] CameraPlan cameraPlanFor(SceneCamera camera) {
    switch (camera) {
        case SceneCamera::k_front:
            return CameraPlan{unbound::ViewMode::k_third, false, 0.0, 0.0, 0.0, std::nullopt};
        case SceneCamera::k_back:
            return CameraPlan{unbound::ViewMode::k_third, false,       0.0, 0.0,
                              std::numbers::pi,           std::nullopt};
        case SceneCamera::k_side:
            return CameraPlan{unbound::ViewMode::k_third, false,       0.0, 0.0,
                              std::numbers::pi / 2.0,     std::nullopt};
        case SceneCamera::k_top:
            return CameraPlan{
                unbound::ViewMode::k_third, false, 0.0, -unbound::render::k_third_pitch_limit, 0.0,
                -std::numbers::pi / 2.0};
        case SceneCamera::k_first:
            return CameraPlan{
                unbound::ViewMode::k_first, true, 0.0, 0.0, std::nullopt, std::nullopt};
        case SceneCamera::k_third:
            return CameraPlan{
                unbound::ViewMode::k_third, true, 0.0, 0.0, std::nullopt, std::nullopt};
    }
    return CameraPlan{};
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    std::variant<SceneScript, std::string> parsed = unbound::tools::parseSceneArgs(args);
    if (std::holds_alternative<std::string>(parsed)) {
        std::fprintf(stderr, "scene_viewer: %s\n", std::get<std::string>(parsed).c_str());
        return 2;
    }
    SceneScript const script = std::get<SceneScript>(parsed);

    unbound::GameMap map;
    try {
        map = resolveMap(script);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_viewer: failed to load map: %s\n", e.what());
        return 2;
    }

    unbound::Loadout const loadout = resolveLoadout(script);
    unbound::PlayerState const initial_state =
        placeSpawnHeight(map, script, unbound::makeSpawnState(map, 0.0, 0.0, loadout));

    unbound::WorldState world;
    world.tick = unbound::tickFromNanos(0);
    world.constraint = unbound::freeHeading();
    world.agents.push_back(initial_state);

    std::int64_t last_ms = script.shots_ms.empty() ? 0 : script.shots_ms.back();
    for (SceneAction const& action : script.actions) {
        last_ms = std::max(last_ms, action.at_ms + action.duration_ms);
    }
    std::int64_t const last_tick = last_ms / k_tick_ms;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "scene_viewer: SDL_Init failed: %s\n", SDL_GetError());
        return 3;
    }
    // SDL_WINDOW_HIDDEN: the viewer never shows a window (it renders to
    // `.png` through GpuContext's offscreen screenshot path), and asking SDL
    // to show one hangs forever under XWayland with the hermetic x11-only
    // SDL build -- X11_ShowWindow blocks in xcb_wait_for_event for a
    // MapNotify the compositor never sends for this window. See ISSUES.md
    // "scene_viewer hangs in SDL_CreateWindow on the developer's box".
    SDL_Window* window =
        SDL_CreateWindow("scene_viewer", script.width, script.height, SDL_WINDOW_HIDDEN);
    if (window == nullptr) {
        std::fprintf(stderr, "scene_viewer: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 3;
    }

    // Mirrors main.cpp exactly: the 3D backend's drawFrame drives ImGui
    // (ImGui_ImplSDL3_NewFrame/ImGui::NewFrame/ImGui::Render for the HUD
    // overlays) but never creates the context itself -- GpuContext's ctor/dtor
    // only cycles the SDLGPU3 backend, assuming a context already exists. A
    // scripted scene draws the same FrameScene/HudState path the game does, so
    // it needs the identical context lifetime around renderer construction.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    // Unlike main.cpp's game session (where a persisted imgui.ini is wanted, so a player's window
    // layout survives a restart), scene_viewer's own documented contract is "two runs of one
    // script are byte-identical" -- an imgui.ini left in the CWD by an unrelated interactive game
    // session (e.g. a collapsed/off-screen "Player Debug" window position) would otherwise leak
    // into every scripted screenshot silently. Never reads or writes one.
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();

    std::unique_ptr<unbound::Renderer> renderer;
    try {
        renderer = unbound::create3dRenderer(window, map, script.width, script.height);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_viewer: renderer init failed: %s\n", e.what());
        ImGui::DestroyContext();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 3;
    }

    // Sets the third-person dolly to exactly `--distance`: onMouseWheel's own
    // formula is `dolly *= step^(-wheel_y)`, so this is its inverse, solved
    // once instead of stepped notch by notch.
    double const wheel_y =
        -std::log(script.distance_mm / unbound::render::k_third_distance_default_mm) /
        std::log(unbound::render::k_chase_dolly_step);
    renderer->onMouseWheel(static_cast<float>(wheel_y), unbound::ViewMode::k_third);

    CameraPlan const camera_plan = cameraPlanFor(script.camera);

    auto const render_tick = [&](std::int64_t tick, unbound::PlayerInputState const& in,
                                 bool want_screenshot) {
        double const look_yaw = camera_plan.scripted_look ? unbound::yawFromQuantum(in.view_yaw)
                                                          : camera_plan.fixed_yaw;
        double const look_pitch = camera_plan.scripted_look
                                      ? unbound::pitchFromQuantum(in.view_pitch)
                                      : camera_plan.fixed_pitch;

        unbound::app::FrameSceneInput scene_input;
        scene_input.now_ns = tick * unbound::k_physics_tick_ns;
        scene_input.snapshot_ns = scene_input.now_ns;
        scene_input.slice = world.slice;
        scene_input.app_mode = unbound::AppMode::k_playing;
        scene_input.view_mode = camera_plan.view_mode;
        scene_input.look_heading_yaw = look_yaw;
        scene_input.look_view_pitch = look_pitch;
        scene_input.third_person_camera_yaw =
            camera_plan.scripted_look ? std::nullopt
                                      : std::optional<double>(camera_plan.fixed_yaw +
                                                              camera_plan.camera_yaw.value_or(0.0));
        scene_input.third_person_camera_pitch = camera_plan.camera_position_pitch;
        scene_input.ego_has_body = !world.agents.empty();
        if (!world.agents.empty()) scene_input.ego = world.agents.front();
        scene_input.ego_body_color = unbound::RenderColor{1.0f, 1.0f, 1.0f, 1.0f};
        scene_input.ego_effect_color = unbound::RenderColor{1.0f, 1.0f, 1.0f, 1.0f};
        scene_input.ego_name = "scene_viewer";
        scene_input.projectiles = world.projectiles;
        scene_input.explosions = world.explosions;
        scene_input.agent_frac = 1.0;

        unbound::FrameScene const scene = unbound::app::buildFrameScene(scene_input);

        unbound::HudState hud;
        hud.has_player_state = false;
        hud.app_mode = unbound::AppMode::k_playing;
        hud.show_debug_panel = script.debug_panel;

        if (want_screenshot) renderer->requestScreenshot();
        renderer->beginFrame();
        renderer->drawFrame(scene, hud);
        if (!want_screenshot) return;
        if (unbound::ScreenshotPtr shot = renderer->takeScreenshot()) {
            std::string const path =
                script.out_dir + "/" + std::to_string(tick * k_tick_ms) + ".png";
            if (!unbound::app::saveScreenshotTo(*shot, path)) {
                std::fprintf(stderr, "scene_viewer: failed to write '%s'\n", path.c_str());
            }
        }
    };

    // Dear ImGui hides a plain `ImGui::Begin` window (as opposed to the other HUD elements, which
    // draw straight to the foreground draw list) for its own first-ever frame, to let it settle an
    // auto-fit size before anything shows -- see imgui.cpp's Begin(), `window_just_created &&
    // HiddenFramesCannotSkipItems = 1`. `--debug-panel`'s "Player Debug" window is exactly that
    // kind of window, and a script whose first scripted screenshot is also the first tick ever
    // rendered (every single-shot script) would otherwise create it and hide it in the same frame.
    // One throwaway frame here (no screenshot requested, discarded output) lets the window exist
    // before the real tick loop's first render_tick call, so it always draws from that call on.
    if (script.debug_panel) render_tick(0, unbound::PlayerInputState{}, /*want_screenshot=*/false);

    // Tick 0 is a tick like any other: its own scripted edges (`fire@0`,
    // `jump@0`, ...) are stepped into the sim before the tick-0 screenshot,
    // exactly as tick 1..last_tick's are -- `0.png` is therefore one 10 ms
    // tick past the raw spawn, not the untouched spawn state.
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        unbound::PlayerInputState input = unbound::tools::inputForTick(script, tick);
        if (!world.agents.empty()) {
            input.aim_target = aimTargetFor(world.agents.front(), input.view_yaw, input.view_pitch);
        }
        unbound::WorldInput world_input;
        world_input.agent_inputs.push_back(input);
        world = unbound::stepWorld(world, world_input, map);
        SDL_PumpEvents();
        if (std::binary_search(script.shots_ms.begin(), script.shots_ms.end(), tick * k_tick_ms)) {
            render_tick(tick, input, /*want_screenshot=*/true);
        }
    }

    renderer.reset();
    ImGui::DestroyContext();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
