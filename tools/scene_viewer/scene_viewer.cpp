#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <memory>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/app/config_menu.hpp"
#include "src/unbound/app/frame_scene.hpp"
#include "src/unbound/app/hud_state.hpp"
#include "src/unbound/app/hud_weapon_keys.hpp"
#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/app/loadout_screen.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/app/session.hpp"
#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/funnel_dialog_layout.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "tools/scene_viewer/scene_script.hpp"

// tools/scene_viewer: boots the 3D renderer on a scripted scene (one suit on
// a plane or a real map, a chosen camera), steps stepWorld through the
// scripted commands at 100 Hz, and writes a screenshot at every scripted
// time -- see PLAN-weapon-models.md's Phase A. Never links net/serve; the
// only sim it drives is the one it steps itself.

namespace {

using unbound::tools::SceneAction;
using unbound::tools::SceneCamera;
using unbound::tools::SceneMenu;
using unbound::tools::SceneScript;
using unbound::tools::SceneSpawn;

constexpr std::int64_t k_tick_ms = unbound::k_physics_tick_ns / 1'000'000;
// How far past the ego the synthesized aim_target sits -- only its DIRECTION
// (from the ego's own capsule center) matters to the sim, so any point this
// far out on the scripted look ray is equivalent to any other.
constexpr double k_aim_distance_mm = 10'000.0;
// The HUD's fps/ping readout has no measured frame time or network round
// trip in a scripted run -- these are an engineering choice (readable,
// non-alarm numbers) rather than a real sample. PLAN-scene-viewer-hud-menus.
constexpr double k_scripted_fps = 120.0;
constexpr double k_scripted_ping_ms = 25.0;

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

// The map's own flag-stand objectives (PLAN-flag), mirroring app/main.cpp's own
// flagStandObjectives -- static map data, resolved once at load.
[[nodiscard]] std::vector<unbound::MapObjective> flagStandObjectives(unbound::GameMap const& map) {
    std::vector<unbound::MapObjective> stands;
    for (unbound::MapObjective const& objective : map.objectives) {
        if (objective.kind == unbound::ObjectiveKind::k_flag_stand) stands.push_back(objective);
    }
    return stands;
}

// The config directory both the numeric `--loadout` load and every menu's own file listing
// (config_menu's load/save-as combos, loadout_screen's saved file) read: `UNBOUND_CONFIG_DIR`
// when set and non-empty, else the game's own runtime `configs/` -- the same rule
// `resolveLoadout` used inline before this plan hoisted it so both uses share one directory.
[[nodiscard]] std::string resolveConfigDir() {
    if (char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        env_dir != nullptr && env_dir[0] != '\0') {
        return env_dir;
    }
    return unbound::platform::resolveRuntimePath("configs");
}

// The loadout to spawn with: `defaultLoadout(script.suit)` for `--loadout
// default` (0), or the matching SAVED loadout off `config` (its own suit field,
// `--suit` is then advisory only) for `--loadout 1..9`. `config` is the one
// GameConfig `main` resolves (see its own comment): `loadGameConfigFromDomains`
// off `resolveConfigDir()` exactly when `--loadout 1..9` is given, including
// its first-run player-uid mint -- pass `UNBOUND_CONFIG_DIR` to a scratch
// directory to avoid touching a real one. `--weapons`, when given, replaces the
// weapons array afterward (already validated against the suit by
// `parseSceneArgs`); `--arm-item` (PLAN-arm-alternatives) then replaces
// `arm_item` the same way, and `sanitizeLoadout` repairs the result -- so
// `--arm-item weapon` alone (no explicit railgun/pistol/... token in the sixth
// `--weapons` slot, or no `--weapons` at all) still spawns with the railgun in
// the arm slot, and `--arm-item grenade|protector|grapple` clears any weapon
// `--loadout`'s own saved config had left there.
[[nodiscard]] unbound::Loadout resolveLoadout(SceneScript const& script,
                                              unbound::GameConfig const& config) {
    unbound::Loadout loadout = script.loadout_index == 0
                                   ? unbound::defaultLoadout(script.suit)
                                   : unbound::app::loadoutFromConfig(config, script.loadout_index);
    if (script.weapons.has_value()) loadout.weapons = *script.weapons;
    loadout.arm_item = script.arm_item;
    return unbound::sanitizeLoadout(loadout);
}

// The parsed `--hud` layout, if any: `present` is false for an empty `--hud` (draws no HUD, as
// before this option existed).
struct HudLayoutResolution {
    unbound::render::HudLayout layout;
    bool present = false;
};

// Resolves `script.hud_source` into a `HudLayoutResolution`, or an error string naming an
// unreadable file's path (checked before SDL init, so a typo'd `--hud` path never opens a
// window). `"default"` parses `GameConfig{}`'s own hud lines; a path is read as a `hud` domain
// config file and parsed the same way the game's live hud file is (`unbound::ConfigSection::
// k_hud`); an individual line's parse errors are NOT fatal here (the caller prints them and
// keeps the rest of the layout, exactly as the game does).
[[nodiscard]] std::variant<HudLayoutResolution, std::string> resolveHudLayout(
    SceneScript const& script) {
    HudLayoutResolution resolution;
    if (script.hud_source.empty()) return resolution;
    unbound::GameConfig hud_config;
    if (script.hud_source == "default") {
        hud_config = unbound::GameConfig{};
    } else {
        std::ifstream file(script.hud_source);
        if (!file) return "cannot read hud file '" + script.hud_source + "'";
        std::ostringstream text;
        text << file.rdbuf();
        unbound::DomainParseResult const result = unbound::parseGameConfigDomain(
            unbound::ConfigSection::k_hud, text.str(), unbound::GameConfig{});
        hud_config = result.config;
    }
    resolution.present = true;
    resolution.layout =
        unbound::render::parseHudLayout(unbound::app::hudLinesFromConfig(hud_config));
    return resolution;
}

// The crosshair file `layout`'s own `crosshair` element names (see `crosshairNameFromLayout`),
// read relative to the working directory (like the game's config dir, but crosshair files are not
// a config domain). An empty name (no `crosshair` element) yields an empty set. An unreadable
// "default" falls back to `defaultCrosshairFileText()` (a fresh checkout with no `configs/`
// symlink at the working directory still shows the shipped default crosshair); any other
// unreadable name logs and yields an empty set. Parse errors are logged either way.
[[nodiscard]] unbound::render::CrosshairSet resolveCrosshairSet(
    unbound::render::HudLayout const& layout) {
    std::string const name = unbound::app::crosshairNameFromLayout(layout);
    if (name.empty()) return {};
    std::string const path = "configs/" + unbound::crosshairFileName(name);
    std::ifstream file(path);
    std::string text;
    if (file) {
        std::ostringstream buffer;
        buffer << file.rdbuf();
        text = buffer.str();
    } else if (name == "default") {
        text = std::string(unbound::defaultCrosshairFileText());
    } else {
        std::printf("[crosshair] cannot read %s\n", path.c_str());
        return {};
    }
    unbound::render::CrosshairSet set = unbound::render::parseCrosshairFile(text);
    for (unbound::render::HudParseError const& error : set.errors) {
        std::printf("[crosshair] line %zu: %s\n", error.line_index + 1, error.message.c_str());
    }
    return set;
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
// are chosen relative to `fixed_yaw`'s 0, and name the CAMERA's own look direction, not the
// side it stands on: `updateThirdPersonCamera` places the camera at `pivot - heading *
// distance` and points it along `heading` (built from `camera_yaw`) -- the camera always
// stands on the side OPPOSITE the way it looks. `camera_yaw` 0 looks along the agent's own
// facing direction, so the camera stands BEHIND the agent and looks through it, showing its
// BACK; `camera_yaw` pi looks the other way, so the camera stands in FRONT of the agent
// looking back at it, showing its FRONT. Hence `k_front` uses pi and `k_back` uses 0 (round-1
// art-critic finding: the two were swapped). side orbits a quarter turn (a true profile,
// symmetric either way). `top` instead sets `camera_position_pitch` close to -pi/2 --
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
            return CameraPlan{unbound::ViewMode::k_third, false,       0.0, 0.0,
                              std::numbers::pi,           std::nullopt};
        case SceneCamera::k_back:
            return CameraPlan{unbound::ViewMode::k_third, false, 0.0, 0.0, 0.0, std::nullopt};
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

// How `--menu` maps onto `AppMode`: `k_map_select` is the game's own bird's-eye join screen
// (drives the 3D backend's static map-select camera, render/view_cameras.hpp), `k_connecting`
// mirrors the game's own connecting screen, and every other menu (or none) leaves the ordinary
// playing camera and gameplay HUD gates untouched.
[[nodiscard]] unbound::AppMode appModeForMenu(SceneMenu menu) {
    switch (menu) {
        case SceneMenu::k_map_select:
            return unbound::AppMode::k_birds_eye_select_spawn;
        case SceneMenu::k_connecting:
            return unbound::AppMode::k_connecting;
        case SceneMenu::k_none:
        case SceneMenu::k_config:
        case SceneMenu::k_loadout:
            return unbound::AppMode::k_playing;
    }
    return unbound::AppMode::k_playing;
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

    std::string const config_dir = resolveConfigDir();
    unbound::app::installLoadoutChoices();
    unbound::GameConfig config = script.loadout_index != 0
                                     ? unbound::loadGameConfigFromDomains(config_dir)
                                     : unbound::GameConfig{};

    std::variant<HudLayoutResolution, std::string> hud_resolved = resolveHudLayout(script);
    if (std::holds_alternative<std::string>(hud_resolved)) {
        std::fprintf(stderr, "scene_viewer: %s\n", std::get<std::string>(hud_resolved).c_str());
        return 2;
    }
    HudLayoutResolution const hud = std::get<HudLayoutResolution>(hud_resolved);
    for (unbound::render::HudParseError const& error : hud.layout.errors) {
        std::printf("[hud] line %zu: %s\n", error.line_index + 1, error.message.c_str());
    }
    unbound::render::CrosshairSet const crosshair_set = resolveCrosshairSet(hud.layout);

    unbound::Loadout const loadout = resolveLoadout(script, config);
    unbound::PlayerState const initial_state = placeSpawnHeight(
        map, script,
        unbound::makeSpawnState(map, 0.0, 0.0, loadout, unbound::spawnHoldFromDelay(0.0)));

    unbound::WorldState world;
    world.tick = unbound::tickFromNanos(0);
    world.constraint = unbound::freeHeading();
    world.agents.push_back(initial_state);
    // --ego-team (PLAN-ctf-hud fix round 2): unconditional (not gated on --flags), so a plain
    // team-border shot needs no flags of its own.
    world.agents[0].team_id = static_cast<std::uint8_t>(script.ego_team);

    // --deployables: a fixed protector + mine near the agent's own spawn point, purely for
    // visual reference (never stepped through stepWorld, since scene_viewer's own agent never
    // places anything) -- see PLAN-deployables' Scene viewer section for the exact offsets/aim.
    // The centre's z is `ground + deployableHalfExtents(kind).z`, the same rule deployPlacement
    // itself uses (physics/deployable_step.cpp) -- `initial_state.position.z` IS ground here
    // (SceneSpawn::k_ground, this scene's default), so it stands in for the ground query
    // deployPlacement would otherwise run.
    std::vector<unbound::DeployableState> scene_deployables;
    if (script.deployables) {
        unbound::ExactLength const ground_z = initial_state.position.z;

        unbound::DeployableState protector;
        protector.id = 1;
        protector.owner = initial_state.agent_id;
        protector.kind = unbound::DeployableKind::k_protector_turret;
        protector.half_extents =
            unbound::deployableHalfExtents(unbound::DeployableKind::k_protector_turret);
        protector.center = unbound::Vec3Point<unbound::ExactLength>{
            initial_state.position.x + unbound::exactLengthFromMm(3000),
            initial_state.position.y + unbound::exactLengthFromMm(-1500),
            ground_z + protector.half_extents.z};
        protector.hitpoints = unbound::k_protector_hitpoints;
        protector.hitpoints_max = unbound::k_protector_hitpoints;
        protector.shield = unbound::k_protector_shield;
        protector.shield_max = unbound::k_protector_shield;
        protector.aim_yaw = unbound::yawToQuantum(30.0 * std::numbers::pi / 180.0);
        protector.aim_pitch = unbound::pitchToQuantum(20.0 * std::numbers::pi / 180.0);
        scene_deployables.push_back(protector);

        unbound::DeployableState mine;
        mine.id = 2;
        mine.owner = initial_state.agent_id;
        mine.kind = unbound::DeployableKind::k_mine;
        mine.half_extents = unbound::deployableHalfExtents(unbound::DeployableKind::k_mine);
        mine.center = unbound::Vec3Point<unbound::ExactLength>{
            initial_state.position.x + unbound::exactLengthFromMm(2000),
            initial_state.position.y + unbound::exactLengthFromMm(1500),
            ground_z + mine.half_extents.z};
        mine.hitpoints = unbound::k_mine_hitpoints;
        mine.hitpoints_max = unbound::k_mine_hitpoints;
        scene_deployables.push_back(mine);
    }

    // --flags (PLAN-flag): a team-2 home flag on the ground 4m ahead and 2.5m to the right of the
    // spawn (off the agent's own forward axis, so a chase camera doesn't draw the agent's own body
    // directly in front of it -- the same ground-z rule --deployables uses above, a flag's own
    // position IS its pole base, so no half-extent offset is added), on a matching synthetic
    // k_flag_stand objective (so the disc/socket draw even on the flat scene, which has no real
    // map objectives of its own), plus the agent (forced onto team 1) carrying a second team-2
    // flag -- two flags of one team is fine for a picture. The map's own flag stands (if any) draw
    // in addition. `initial_state`'s default view_yaw/pitch (0, 0) put its forward along world +x
    // and its right along world -y (aimDirFromViewAngles/aimBasis's own convention).
    std::vector<unbound::FlagState> scene_flags;
    std::vector<unbound::MapObjective> scene_flag_stands = flagStandObjectives(map);
    if (script.flags) {
        world.agents[0].arm_item = unbound::ArmItem::k_flag;
        world.agents[0].stowed_arm_item = unbound::ArmItem::k_grenade;
        world.agents[0].grenades_ready = 1;

        unbound::Vec3Point<unbound::ExactLength> const stand_point{
            initial_state.position.x + unbound::exactLengthFromMm(4000),
            initial_state.position.y - unbound::exactLengthFromMm(2500), initial_state.position.z};
        unbound::FlagState home_flag;
        home_flag.team_id = 2;
        home_flag.phase = unbound::FlagPhase::k_home;
        home_flag.stand = stand_point;
        home_flag.position = stand_point;
        scene_flags.push_back(home_flag);

        unbound::MapObjective home_stand;
        home_stand.kind = unbound::ObjectiveKind::k_flag_stand;
        home_stand.team_id = 2;
        home_stand.x_mm = static_cast<double>(unbound::toMillimeters(stand_point.x));
        home_stand.y_mm = static_cast<double>(unbound::toMillimeters(stand_point.y));
        home_stand.z_mm = static_cast<double>(unbound::toMillimeters(stand_point.z));
        scene_flag_stands.push_back(home_stand);

        unbound::FlagState carried_flag;
        carried_flag.team_id = 2;
        carried_flag.phase = unbound::FlagPhase::k_carried;
        carried_flag.holder = world.agents[0].agent_id;
        carried_flag.position = world.agents[0].position;
        // Shares the team's one home stand -- a carried flag has no stand of its own, and leaving
        // this at its default (world origin) would draw a spurious third stand there.
        carried_flag.stand = stand_point;
        scene_flags.push_back(carried_flag);

        // --flag-dropped (PLAN-ctf-hud fix round 2): a third, team-1 flag, settled 6m ahead and
        // 2.5m to the left of the spawn (mirroring the team-2 home flag's own ahead-right offset),
        // still counting down its own timed return -- exercises the score element's "dropped" /
        // "back in N s" side column and the 3D marker's RETURN word for a team-1 ego.
        if (script.flag_dropped) {
            unbound::Vec3Point<unbound::ExactLength> const dropped_point{
                initial_state.position.x + unbound::exactLengthFromMm(6000),
                initial_state.position.y + unbound::exactLengthFromMm(2500),
                initial_state.position.z};
            unbound::FlagState dropped_flag;
            dropped_flag.team_id = 1;
            dropped_flag.phase = unbound::FlagPhase::k_dropped;
            dropped_flag.stand = dropped_point;
            dropped_flag.position = dropped_point;
            dropped_flag.return_remaining_ns = unbound::fromNanos(42LL * 1'000'000'000LL);
            scene_flags.push_back(dropped_flag);
        }
    }
    // buildOverviewFrame's WorldState overload (below, for the minimap/map-select overview) reads
    // WorldState::flags directly, so the scripted flags above must land there too, not just in
    // scene_input.flags (the 3D world's own flag pose renderer).
    world.flags = scene_flags;

    // --match (PLAN-ctf-hud): a scripted MatchHudView for the `score` HUD element -- two team
    // scores, phase "live" with 4:20 remaining, and (with --flags) the carried team-2 flag shown
    // held by "guy". Built once, outside render_tick, since nothing about it changes per tick.
    unbound::MatchHudView scripted_match;
    if (script.match) {
        scripted_match.show = true;
        scripted_match.phase_name = "live";
        scripted_match.phase_remaining_s = 4.0 * 60.0 + 20.0;
        scripted_match.round_based = false;
        scripted_match.team_scores = {1, 0};
        for (std::uint8_t team = 1; team <= 2; ++team) {
            SDL_FColor const c =
                unbound::teamColor(team).value_or(SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
            scripted_match.team_colors.push_back(unbound::RenderColor{c.r, c.g, c.b, 1.0f});
        }
        for (unbound::FlagState const& f : scene_flags) {
            unbound::FlagStatusView status;
            status.team_id = f.team_id;
            status.phase = f.phase;
            if (f.phase == unbound::FlagPhase::k_carried) {
                status.carrier_name = "guy";
                status.carrier_team = world.agents.empty() ? 0 : world.agents.front().team_id;
            } else if (f.phase == unbound::FlagPhase::k_flying ||
                       f.phase == unbound::FlagPhase::k_dropped) {
                status.return_remaining_s =
                    static_cast<double>(unbound::toNanos(f.return_remaining_ns)) / 1e9;
            }
            scripted_match.flags.push_back(status);
        }
    }

    // Team 1/2's own hues (already computed into scripted_match.team_colors when --match is on,
    // but this lambda stands alone so the two scripted feeds below don't depend on that block's
    // own loop order) -- what a name segment's colour comes from in both scripted feeds, the same
    // roster-colour role app/main.cpp fills from PlayerTag/bot team.
    auto const scripted_name_color = [](std::uint8_t team) -> unbound::SegmentColor {
        SDL_FColor const c = unbound::teamColor(team).value_or(SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
        return unbound::SegmentColor{static_cast<std::uint8_t>(c.r * 255.0f),
                                     static_cast<std::uint8_t>(c.g * 255.0f),
                                     static_cast<std::uint8_t>(c.b * 255.0f)};
    };

    // --match's own scripted `announce` feed (PLAN-ctf-hud fix round 2, PLAN-scoreboard-event-log
    // fix round 1): three lines at decreasing alpha, one per AnnouncementTone -- "guy"'s name is
    // its own segment, in team 1's colour, exactly how app/main.cpp resolves a real roster name.
    std::vector<unbound::HudAnnouncement> scripted_announcements;
    if (script.match) {
        unbound::HudTextSegment const guy{"guy", scripted_name_color(1)};
        scripted_announcements.push_back(unbound::HudAnnouncement{
            {{"enemy flag was taken by "}, guy}, unbound::AnnouncementTone::k_good, 1.0f});
        scripted_announcements.push_back(unbound::HudAnnouncement{
            {{"your flag was returned"}}, unbound::AnnouncementTone::k_good, 0.6f});
        scripted_announcements.push_back(unbound::HudAnnouncement{
            {{"your flag was captured by "}, guy}, unbound::AnnouncementTone::k_bad, 0.2f});
    }

    // --match's own scripted `eventlog` feed (PLAN-scoreboard-event-log fix round 1): four lines
    // at decreasing alpha, one per ui/event_log.hpp text shape -- a kill naming the weapon (killer
    // "guy" team 1, victim "bot_medium" team 2, each its own coloured segment), a self/environment
    // death ("k.o.'d out"), a flag grab with speed, and a team join, so a `--hud default --match`
    // shot shows player-coloured names in both the announce and eventlog feeds at once.
    std::vector<unbound::HudAnnouncement> scripted_event_log;
    if (script.match) {
        unbound::HudTextSegment const killer{"guy", scripted_name_color(1)};
        unbound::HudTextSegment const victim{"bot_medium", scripted_name_color(2)};
        unbound::HudTextSegment const grabber{"guy", scripted_name_color(1)};
        unbound::HudTextSegment const joiner{"bot_light", scripted_name_color(2)};
        scripted_event_log.push_back(
            unbound::HudAnnouncement{{killer, {" killed "}, victim, {" with disc"}},
                                     unbound::AnnouncementTone::k_neutral,
                                     1.0f});
        scripted_event_log.push_back(unbound::HudAnnouncement{
            {victim, {" k.o.'d out"}}, unbound::AnnouncementTone::k_bad, 0.75f});
        scripted_event_log.push_back(
            unbound::HudAnnouncement{{grabber, {" grabbed the enemy flag with 143 km/h"}},
                                     unbound::AnnouncementTone::k_good,
                                     0.5f});
        scripted_event_log.push_back(unbound::HudAnnouncement{
            {joiner, {" joined blue"}}, unbound::AnnouncementTone::k_neutral, 0.25f});
    }

    // --box <mm> (PLAN-arm-alternatives): one 2m-cube map structure directly ahead of the spawn
    // (world +x from it -- the agent's own default view_yaw 0 facing, unless a scripted `look`
    // action turns it), resting on the ground the same way `placeSpawnHeight` grounded the agent
    // itself. A genuine `map.structures` entry (not a deployable), so it is a real solid the sim's
    // own collision/grapple-cast kernel sees, e.g. for a grapple scene's aim target.
    if (script.box_ahead_mm.has_value()) {
        unbound::StructurePrimitive box;
        box.kind = unbound::StructureKind::k_box;
        box.center_x_mm = static_cast<double>(unbound::toMillimeters(initial_state.position.x)) +
                          *script.box_ahead_mm;
        box.center_y_mm = static_cast<double>(unbound::toMillimeters(initial_state.position.y));
        box.half_x_mm = 1000.0;
        box.half_y_mm = 1000.0;
        box.half_z_mm = 1000.0;
        box.center_z_mm =
            static_cast<double>(unbound::toMillimeters(initial_state.position.z)) + box.half_z_mm;
        // --box-yaw <deg> ("Structure grid lines look bad" fix round): yaws the box about its own
        // centre so a scene can check the structure-local grid follows a non-axis-aligned box.
        box.yaw_rad = script.box_yaw_deg * std::numbers::pi / 180.0;

        // --box-style (PLAN-structure-style): starts from the map's own default (so an empty
        // token really means "inherit"), then overlays each colour --box-style set.
        box.style = map.structure_style;
        auto const to_layer_rgba = [](std::array<float, 4> const& c) {
            return unbound::LayerRgba{c[0], c[1], c[2], c[3]};
        };
        if (script.box_style.fill_color)
            box.style.fill_color = to_layer_rgba(*script.box_style.fill_color);
        if (script.box_style.grid_color)
            box.style.grid_color = to_layer_rgba(*script.box_style.grid_color);
        if (script.box_style.outline_color) {
            box.style.outline_color = to_layer_rgba(*script.box_style.outline_color);
        }

        map.structures.push_back(box);
    }

    unbound::OverviewTerrain const overview_terrain = unbound::buildOverviewTerrain(
        map, unbound::k_overview_terrain_cells, unbound::k_overview_terrain_cells);
    unbound::OverviewStructures const overview_structures = unbound::buildOverviewStructures(map);
    unbound::HudWeaponKeyLabels const weapon_key_labels = unbound::app::hudWeaponKeyLabels(config);
    unbound::HudKeyLabels const key_labels = unbound::app::hudKeyLabels(config);

    unbound::app::ConfigMenuState config_menu;
    if (script.menu == SceneMenu::k_config) {
        unbound::app::openConfigMenu(&config_menu, config_dir);
    }
    unbound::app::LoadoutScreen loadout_screen;
    if (script.menu == SceneMenu::k_loadout) {
        unbound::app::openLoadoutScreen(&loadout_screen, config);
    }
    unbound::ui::JoinFunnel const join_funnel{};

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
        unbound::AppMode const app_mode = appModeForMenu(script.menu);

        unbound::app::FrameSceneInput scene_input;
        scene_input.now_ns = tick * unbound::k_physics_tick_ns;
        scene_input.snapshot_ns = scene_input.now_ns;
        scene_input.slice = world.slice;
        scene_input.app_mode = app_mode;
        scene_input.view_mode = camera_plan.view_mode;
        scene_input.debug_overlay = script.debug_overlay;
        scene_input.look_heading_yaw = look_yaw;
        scene_input.look_view_pitch = look_pitch;
        scene_input.third_person_camera_yaw =
            camera_plan.scripted_look ? std::nullopt
                                      : std::optional<double>(camera_plan.fixed_yaw +
                                                              camera_plan.camera_yaw.value_or(0.0));
        scene_input.third_person_camera_pitch = camera_plan.camera_position_pitch;
        scene_input.ego_has_body = !world.agents.empty();
        if (!world.agents.empty()) scene_input.ego = world.agents.front();
        // configs/default.player.cfg's own defaults (player_color #FFFFFF, effect_color
        // #00FFFF) -- round-1 art-critic finding: a flat white effect colour made the arm's
        // hand (and every other effect_color accent -- thruster outlets, skiing glow, melee
        // trail) read as washed-out near-white instead of a distinct accent.
        scene_input.ego_body_color = unbound::RenderColor{1.0f, 1.0f, 1.0f, 1.0f};
        scene_input.ego_effect_color = unbound::RenderColor{0.0f, 1.0f, 1.0f, 1.0f};
        scene_input.ego_name = "scene_viewer";
        scene_input.projectiles = world.projectiles;
        scene_input.explosions = world.explosions;
        scene_input.deployables = scene_deployables;
        scene_input.flags = scene_flags;
        scene_input.flag_stands = scene_flag_stands;
        scene_input.agent_frac = 1.0;

        unbound::FrameScene scene = unbound::app::buildFrameScene(scene_input);
        if (script.menu == SceneMenu::k_map_select) {
            scene.show_spawn_zones = !map.spawn_zones.empty();
            scene.spawn_zone_team = 0;
        }

        unbound::OverviewFrame overview_frame;
        // Builds the same SessionView the real game's session threads publish (PLAN-session-view),
        // so this tool exercises the one seam main.cpp's HUD input goes through too.
        unbound::SessionViewBuilder session_view_builder;
        std::uint64_t const scripted_local_agent_id =
            world.agents.empty() ? 0 : world.agents.front().agent_id;
        std::uint8_t const scripted_local_team =
            world.agents.empty() ? 0 : world.agents.front().team_id;
        session_view_builder.setWorld(world, scripted_local_agent_id, unbound::Vec3i{},
                                      unbound::ui::BodilessKind::k_owed, scripted_local_team);
        session_view_builder.setPing(unbound::NetworkPing{/*available=*/true, k_scripted_ping_ms});
        unbound::SessionView const& session_view = session_view_builder.current();

        unbound::app::ShellHudInputs shell_hud_inputs;
        shell_hud_inputs.spectating = false;
        shell_hud_inputs.followed = nullptr;
        shell_hud_inputs.app_mode = app_mode;
        shell_hud_inputs.pending_suit_type = script.suit;
        shell_hud_inputs.fps = k_scripted_fps;
        shell_hud_inputs.max_fps = config.max_render_fps;
        shell_hud_inputs.keys = unbound::app::hudKeyLevelsFromInput(in);
        shell_hud_inputs.weapon_keys = weapon_key_labels;
        shell_hud_inputs.key_labels = key_labels;
        shell_hud_inputs.show_debug_panel = script.debug_panel;
        // No CLI flag for this yet -- always the default field value.
        shell_hud_inputs.speed_unit = unbound::render::SpeedUnit::k_kmh;
        // Mirrors main.cpp: the config/loadout/connecting menus are modal, so the gameplay HUD and
        // world overlays hide underneath them (HudState::modal_open's own doc). `k_map_select`
        // stays non-modal -- it is the game's own bird's-eye join screen, not a window over play.
        shell_hud_inputs.modal_open = script.menu == SceneMenu::k_config ||
                                      script.menu == SceneMenu::k_loadout ||
                                      script.menu == SceneMenu::k_connecting;
        if (hud.present) {
            if (!world.agents.empty()) {
                overview_frame =
                    unbound::buildOverviewFrame(world, map, world.agents.front().agent_id);
            }
            shell_hud_inputs.layout = &hud.layout;
            shell_hud_inputs.crosshair = &crosshair_set;
            shell_hud_inputs.overview = &overview_frame;
        }
        shell_hud_inputs.overview_terrain = &overview_terrain;
        shell_hud_inputs.overview_structures = &overview_structures;
        shell_hud_inputs.match = script.match ? &scripted_match : nullptr;
        shell_hud_inputs.fov_deg = static_cast<double>(config.fov_deg);
        shell_hud_inputs.announcements = scripted_announcements;
        shell_hud_inputs.event_log = scripted_event_log;
        unbound::HudState const hud_state = unbound::app::buildHudState(
            unbound::app::hudStateInputFrom(session_view, shell_hud_inputs));

        if (want_screenshot) renderer->requestScreenshot();
        renderer->beginFrame();
        switch (script.menu) {
            case SceneMenu::k_connecting:
                unbound::app::drawConnectingBox("scene_viewer", 0, script.width, script.height);
                break;
            case SceneMenu::k_config: {
                unbound::app::drawModalDim();
                bool open_hud_browser = false;
                unbound::app::drawConfigMenu(&config_menu, &config, hud.layout.errors,
                                             &open_hud_browser);
                break;
            }
            case SceneMenu::k_loadout: {
                unbound::app::drawModalDim();
                unbound::app::drawLoadoutScreen(&loadout_screen, &config, config_dir,
                                                [](int, unbound::Loadout const&) {});
                break;
            }
            case SceneMenu::k_map_select: {
                unbound::app::FunnelPanelActions const no_op_actions;
                float const panel_h = unbound::app::drawFunnelPanel(
                    join_funnel, config, /*selected_loadout=*/std::nullopt, script.width,
                    no_op_actions);
                float const anchor_y = unbound::ui::joinPromptAnchorY(
                    /*loadout_panel_shown=*/true, panel_h,
                    unbound::render::k_loadout_panel_margin_px,
                    unbound::render::k_loadout_panel_margin_px);
                unbound::render::SpawnConfirmSpec const confirm_spec{
                    true, unbound::ui::canRequestSpawn(join_funnel), "Spawn Here", [] {}};
                unbound::render::drawJoinPrompt(
                    unbound::ui::spawnPickPromptFor(unbound::ui::joinStage(join_funnel), false,
                                                    unbound::SpawnPickRefusal::k_none),
                    script.width, script.height, anchor_y, confirm_spec);
                break;
            }
            case SceneMenu::k_none:
                break;
        }
        renderer->drawFrame(scene, hud_state);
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
    if (script.debug_panel || script.menu != SceneMenu::k_none) {
        render_tick(0, unbound::PlayerInputState{}, /*want_screenshot=*/false);
    }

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
