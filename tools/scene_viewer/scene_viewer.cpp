#include <SDL3/SDL.h>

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

#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/config_menu.hpp"
#include "src/unbound/app/loadout_screen.hpp"
#include "src/unbound/app/offscreen_renderer.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/app/round_ledger.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/app/session.hpp"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/shell/frame_scene.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/ui/funnel_dialog_layout.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/ui/spectator_rows.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "tools/scene_viewer/scene_fixtures.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"

// tools/scene_viewer: boots a renderer on a scripted scene (one suit on
// a plane or a real map, a chosen camera), steps stepWorld through the
// scripted commands at 100 Hz, and writes a screenshot at every scripted
// time. Never links net/serve; the only sim it drives is the one it steps itself.

namespace {

using unbound::tools::SceneCamera;
using unbound::tools::SceneMenu;
using unbound::tools::SceneScript;

// ISSUE 26-10-18-13 Heavy silhouette and scene-viewer shot gaps
// ISSUE 26-09-03-13 Scene viewer: depth line, config reads, ledger, trace
// The HUD's fps/ping readout has no measured frame time or network round
// trip in a scripted run -- these are an engineering choice (readable,
// non-alarm numbers) rather than a real sample.
constexpr double k_scripted_fps = 120.0;
constexpr double k_scripted_ping_ms = 25.0;

// The `--spectator-rows <n>` fixture -- `n` players on each of teams 1 and 2 with long roster
// names, cycling suits/weapons/vitals/speeds; team 1's last player is dead (a present stats row
// without a body) and team 2's first carries team 1's flag -- run through ui::buildSpectatorRows
// like the game's own rows. Agent ids start at 1000.
[[nodiscard]] std::vector<unbound::render::SpectatorRow> spectatorRowsFixture(int per_team) {
    using unbound::mm;
    using unbound::s;
    std::array<unbound::weapon::WeaponType, 7> const weapons = {
        unbound::weapon::WeaponType::k_disc_launcher_m,
        unbound::weapon::WeaponType::k_chaingun_l,
        unbound::weapon::WeaponType::k_pistol,
        unbound::weapon::WeaponType::k_shuriken_launcher_s,
        unbound::weapon::WeaponType::k_railgun,
        unbound::weapon::WeaponType::k_mortar,
        unbound::weapon::WeaponType::k_boom_blaster};
    std::array<unbound::suit::SuitType, 3> const suits = {unbound::suit::SuitType::k_light,
                                                          unbound::suit::SuitType::k_medium,
                                                          unbound::suit::SuitType::k_heavy};
    std::vector<unbound::PlayerState> agents;
    std::vector<unbound::AgentIdentity> roster;
    std::vector<unbound::PlayerScore> stats;
    std::vector<unbound::FlagState> flags;
    for (int team = 1; team <= 2; ++team) {
        for (int i = 0; i < per_team; ++i) {
            std::uint64_t const id = 1000 + static_cast<std::uint64_t>(team * 100 + i);
            unbound::AgentIdentity tag;
            tag.agent_id = id;
            tag.name =
                "Team" + std::to_string(team) + "Player_With_A_Long_Name_" + std::to_string(i + 1);
            roster.push_back(tag);
            unbound::PlayerScore score;
            score.agent_id = id;
            score.team_id = static_cast<std::uint8_t>(team);
            stats.push_back(score);
            if (team == 1 && i == per_team - 1) continue;
            unbound::PlayerState agent;
            agent.spawn.agent_id = id;
            agent.spawn.team_id = static_cast<std::uint8_t>(team);
            agent.spawn.suit_type = suits[static_cast<std::size_t>(i) % suits.size()];
            unbound::suit::SuitDescription const& suit_desc =
                unbound::suit::describe(agent.spawn.suit_type);
            agent.live.vitals.armor = suit_desc.armor * (per_team - i) / per_team;
            agent.live.vitals.shield =
                unbound::k_shield_max_hitpoints * ((i * 3) % per_team) / per_team;
            agent.live.vitals.energy =
                suit_desc.energy * ((i * 5 + 2) % (per_team + 1)) / (per_team + 1);
            agent.spawn.loadout.weapons[agent.live.slots.current] =
                weapons[static_cast<std::size_t>(i + team) % weapons.size()];
            std::int32_t const speed_mm_s = 3'000 * i * i + 1'500 * team;
            agent.live.body.velocity =
                unbound::Vec3<unbound::ExactSpeed>{speed_mm_s * mm / s, 0 * mm / s, 500 * mm / s};
            agents.push_back(agent);
            if (team == 2 && i == 0) {
                unbound::FlagState flag;
                flag.spawn.team_id = 1;
                flag.live.phase = unbound::FlagPhase::k_carried;
                flag.live.holder = id;
                flags.push_back(flag);
            }
        }
    }
    std::optional<std::uint64_t> const followed =
        agents.empty() ? std::nullopt : std::optional<std::uint64_t>(agents.front().spawn.agent_id);
    return unbound::ui::buildSpectatorRows(agents, roster, stats, flags, followed, {});
}

// The parsed `--hud` layout, if any: `present` is false for an empty `--hud` (draws no HUD).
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
    if (script.spectator_hud) {
        resolution.present = true;
        resolution.layout = unbound::render::parseHudLayout(
            unbound::app::spectatorHudLinesFromConfig(unbound::GameConfig{}));
        return resolution;
    }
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

// How `--camera` maps to the abstract Renderer's own camera state.
// front/side/back/top all render through ViewMode::k_third with the agent's
// own aim direction held at a SCRIPT-FIXED yaw/pitch (`fixed_yaw`/
// `fixed_pitch`, ignoring any scripted `look` actions) -- but the third-
// person camera itself orbits around that fixed pose at `camera_yaw`/
// `camera_position_pitch` instead of following it, since
// FrameScene::look_heading_yaw/look_view_pitch alone would otherwise drive
// the camera position AND the held-item aim direction together, so every
// fixed yaw produced the same camera-relative framing. `camera_yaw` values
// are chosen relative to `fixed_yaw`'s 0, and name the CAMERA's own look direction, not the
// side it stands on: `updateThirdPersonCamera` places the camera at `pivot - heading *
// distance` and points it along `heading` (built from `camera_yaw`) -- the camera always
// stands on the side OPPOSITE the way it looks. `camera_yaw` 0 looks along the agent's own
// facing direction, so the camera stands BEHIND the agent and looks through it, showing its
// BACK; `camera_yaw` pi looks the other way, so the camera stands in FRONT of the agent
// looking back at it, showing its FRONT. Hence `k_front` uses pi and `k_back` uses 0. side orbits a
// quarter turn (a true profile, symmetric either way). `top` instead sets `camera_position_pitch`
// close to -pi/2 -- the third-person arm is otherwise horizontal-only (view_cameras.hpp), so a
// merely steep LOOK pitch at the ordinary camera height still clips into any tall geometry between
// the ordinary camera position and straight up; lifting the arm itself gives a genuine overhead
// vantage instead. first/
// third instead read the yaw/pitch the script's own `look` actions resolved to, tick by tick --
// "the app's own cameras" -- and never set `camera_yaw`/ `camera_position_pitch` (nullopt keeps the
// camera following that same scripted look, exactly like the real game).
struct CameraPlan {
    unbound::ViewMode view_mode = unbound::ViewMode::k_third;
    bool scripted_look = false;
    double fixed_yaw = 0.0;
    double fixed_pitch = 0.0;
    std::optional<double> camera_yaw;
    std::optional<double> camera_position_pitch;
};

// `--camera third`'s framing: `GameConfig{}`'s default rig for view port `port` (1..3), metres
// converted to mm, the same values the game's own third-person ports start from.
// ISSUE 26-09-13-08 Port-to-rig conversion written three times
[[nodiscard]] unbound::ThirdPersonRig defaultThirdPortRig(int port) {
    unbound::GameConfig const defaults{};
    double const distance_m = port == 1   ? defaults.third_1_distance_m
                              : port == 2 ? defaults.third_2_distance_m
                                          : defaults.third_3_distance_m;
    double const height_m = port == 1   ? defaults.third_1_height_m
                            : port == 2 ? defaults.third_2_height_m
                                        : defaults.third_3_height_m;
    double const side_m = port == 1   ? defaults.third_1_side_m
                          : port == 2 ? defaults.third_2_side_m
                                      : defaults.third_3_side_m;
    return unbound::ThirdPersonRig{distance_m * 1000.0, height_m * 1000.0, side_m * 1000.0};
}

[[nodiscard]] CameraPlan cameraPlanFor(SceneCamera camera) {
    switch (camera) {
        case SceneCamera::k_first:
            return CameraPlan{
                unbound::ViewMode::k_first, true, 0.0, 0.0, std::nullopt, std::nullopt};
        case SceneCamera::k_front:
        case SceneCamera::k_back:
        case SceneCamera::k_side:
        case SceneCamera::k_top:
        case SceneCamera::k_third:
        case SceneCamera::k_free:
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

[[nodiscard]] unbound::DebugPanelTab debugPanelTab(unbound::tools::SceneDebugTab tab) {
    switch (tab) {
        case unbound::tools::SceneDebugTab::k_player:
            return unbound::DebugPanelTab::k_player;
        case unbound::tools::SceneDebugTab::k_timing:
            return unbound::DebugPanelTab::k_timing;
        case unbound::tools::SceneDebugTab::k_controls:
            return unbound::DebugPanelTab::k_controls;
    }
    return unbound::DebugPanelTab::k_player;
}

[[nodiscard]] unbound::Color colorOf(unbound::tools::SceneColor c) {
    return unbound::Color{static_cast<std::uint8_t>(c.r), static_cast<std::uint8_t>(c.g),
                          static_cast<std::uint8_t>(c.b), 255};
}

// A roster tag for every non-ego scripted agent with a `body=` or `effect=` key; the role it does
// not set takes the bot default the palette resolves for that agent without configured colours.
[[nodiscard]] std::vector<unbound::AgentIdentity> sceneRoster(
    SceneScript const& script, unbound::WorldState const& world,
    unbound::ColorPalette const& palette) {
    std::vector<unbound::AgentIdentity> roster;
    for (unbound::PlayerState const& agent : world.agents) {
        std::uint64_t const id = agent.spawn.agent_id;
        if (id == 0 || id >= script.agents.size()) continue;
        unbound::tools::SceneAgentSpec const& spec = script.agents[id];
        if (!spec.body_color && !spec.effect_color) continue;
        unbound::ResolvedColors const bot = unbound::paletteAgent(
            palette, unbound::ColorIdentity{id, agent.spawn.team_id, std::nullopt, std::nullopt});
        unbound::AgentIdentity tag;
        tag.agent_id = id;
        tag.name = std::string(unbound::botDisplayName(agent.spawn.suit_type));
        tag.body_color = spec.body_color ? colorOf(*spec.body_color) : bot.player;
        tag.effect_color = spec.effect_color ? colorOf(*spec.effect_color) : bot.effect;
        roster.push_back(tag);
    }
    return roster;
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
    if (script.verify_determinism) {
        std::fprintf(stderr, "scene_viewer: --verify-determinism needs scene_trace\n");
        return 2;
    }

    unbound::GameMap map;
    try {
        map = unbound::tools::resolveSceneMap(script.map_name);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "scene_viewer: failed to load map: %s\n", e.what());
        return 2;
    }

    std::string const config_dir = unbound::tools::sceneConfigDir();
    unbound::app::installLoadoutChoices();
    unbound::GameConfig config = unbound::tools::loadSceneConfig(script);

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

    // The runner builds N agents (script.agents), applies the legacy
    // --flags/--flag-dropped/--box*/--ego-team seeding and any per-agent `flag=` carries, and
    // returns the map (possibly --box-extended) alongside the tick-0 world -- scene_viewer keeps
    // only what's left: rendering, camera, screenshots, and the cosmetic-only --deployables/
    // --match/announce/eventlog fixtures below, none of which stepWorld ever sees.
    unbound::tools::SceneSetup setup = unbound::tools::buildSceneSetup(script, map, config);
    map = std::move(setup.map);
    unbound::WorldState world = std::move(setup.world);
    unbound::PlayerState const& initial_state = world.agents.front();

    // --deployables: a fixed protector + mine near the agent's own spawn point, purely for
    // visual reference (never stepped through stepWorld, since scene_viewer's own agent never
    // places anything). The centre's z is `ground + deployableHalfExtents(kind).z`, the same rule
    // deployPlacement itself uses (physics/deployable_step.cpp) -- `initial_state.position.z` IS
    // ground here (SceneSpawn::k_ground, this scene's default), so it stands in for the ground
    // query deployPlacement would otherwise run.
    std::vector<unbound::DeployableState> scene_deployables;
    if (script.deployables) {
        unbound::ExactLength const ground_z = initial_state.live.body.position.z;

        unbound::DeployableState protector;
        protector.spawn.id = 1;
        protector.spawn.owner = initial_state.spawn.agent_id;
        protector.spawn.team_id = initial_state.spawn.team_id;
        protector.spawn.kind = unbound::DeployableKind::k_protector_turret;
        protector.spawn.half_extents =
            unbound::deployableHalfExtents(unbound::DeployableKind::k_protector_turret);
        protector.spawn.center = unbound::Vec3Point<unbound::ExactLength>{
            initial_state.live.body.position.x + unbound::exactLengthFromMm(3000),
            initial_state.live.body.position.y + unbound::exactLengthFromMm(-1500),
            ground_z + protector.spawn.half_extents.z};
        protector.live.hitpoints =
            unbound::extension<unbound::weapon::Protector>(unbound::weapon::WeaponType::k_protector)
                ->hitpoints;
        protector.spawn.hitpoints_max =
            unbound::extension<unbound::weapon::Protector>(unbound::weapon::WeaponType::k_protector)
                ->hitpoints;
        protector.live.shield =
            unbound::extension<unbound::weapon::Protector>(unbound::weapon::WeaponType::k_protector)
                ->shield;
        protector.spawn.shield_max =
            unbound::extension<unbound::weapon::Protector>(unbound::weapon::WeaponType::k_protector)
                ->shield;
        protector.live.aim_yaw = unbound::yawToQuantum(30.0 * std::numbers::pi / 180.0);
        protector.live.aim_pitch = unbound::pitchToQuantum(20.0 * std::numbers::pi / 180.0);
        scene_deployables.push_back(protector);

        unbound::DeployableState mine;
        mine.spawn.id = 2;
        mine.spawn.owner = initial_state.spawn.agent_id;
        mine.spawn.team_id = initial_state.spawn.team_id;
        mine.spawn.kind = unbound::DeployableKind::k_mine;
        mine.spawn.half_extents = unbound::deployableHalfExtents(unbound::DeployableKind::k_mine);
        mine.spawn.center = unbound::Vec3Point<unbound::ExactLength>{
            initial_state.live.body.position.x + unbound::exactLengthFromMm(2000),
            initial_state.live.body.position.y + unbound::exactLengthFromMm(1500),
            ground_z + mine.spawn.half_extents.z};
        mine.live.hitpoints = unbound::k_mine_hitpoints;
        mine.spawn.hitpoints_max = unbound::k_mine_hitpoints;
        scene_deployables.push_back(mine);
    }

    // The map's own flag-stand objectives plus one synthetic stand per `k_home` flag
    // `buildSceneSetup` seeded (--flags): the disc/socket still draw on the flat scene, which has
    // no real map objectives of its own.
    std::vector<unbound::MapObjective> scene_flag_stands = flagStandObjectives(map);
    for (unbound::FlagState const& f : world.flags) {
        if (f.live.phase != unbound::FlagPhase::k_home) continue;
        unbound::MapObjective home_stand;
        home_stand.kind = unbound::ObjectiveKind::k_flag_stand;
        home_stand.team_id = f.spawn.team_id;
        home_stand.x_mm = static_cast<double>(unbound::toMillimeters(f.spawn.stand.x));
        home_stand.y_mm = static_cast<double>(unbound::toMillimeters(f.spawn.stand.y));
        home_stand.z_mm = static_cast<double>(unbound::toMillimeters(f.spawn.stand.z));
        scene_flag_stands.push_back(home_stand);
    }

    // --match: a scripted MatchHudView for the `score` HUD element -- two team scores, phase "live"
    // with 4:20 remaining, and (with --flags) the carried team-2 flag shown held by "guy". Built
    // once, outside render_tick, since nothing about it changes per tick.
    unbound::ColorPalette const palette = unbound::buildColorPalette(
        unbound::ColorSettings{}, unbound::ColorViewer{std::nullopt, unbound::k_spectator_team});

    unbound::MatchHudView scripted_match;
    if (script.match) {
        scripted_match.show = true;
        scripted_match.phase_name = "live";
        scripted_match.phase_remaining_s = 4.0 * 60.0 + 20.0;
        scripted_match.round_based = false;
        scripted_match.team_scores = {1, 0};
        for (unbound::FlagState const& f : world.flags) {
            unbound::FlagStatusView status;
            status.team_id = f.spawn.team_id;
            status.phase = f.live.phase;
            if (f.live.phase == unbound::FlagPhase::k_carried) {
                status.carrier_name = "guy";
                status.carrier_team = world.agents.empty() ? 0 : world.agents.front().spawn.team_id;
            } else if (f.live.phase == unbound::FlagPhase::k_flying ||
                       f.live.phase == unbound::FlagPhase::k_dropped) {
                status.return_remaining_s =
                    static_cast<double>(unbound::toNanos(f.live.return_remaining_ns)) / 1e9;
            }
            scripted_match.flags.push_back(status);
        }
    }

    // A team's resolved effect colour in the scene's palette (white for a team that is not
    // numbered): what a scripted "flag" word is tinted in.
    auto const scripted_flag_color = [&palette](std::uint8_t team) -> unbound::SegmentColor {
        if (!unbound::isNumberedTeam(team)) return unbound::SegmentColor{255, 255, 255};
        unbound::Color const c = unbound::paletteTeam(palette, team).effect;
        return unbound::SegmentColor{c.r, c.g, c.b};
    };
    // A scripted actor's name segment: the player colour the palette resolves for an agent on
    // `team` with no configured colours, outlined in its team colour when `outlined` (the event
    // log's rule; the announce feed draws names without an outline).
    auto const scripted_name = [&palette](std::string text, std::uint8_t team,
                                          bool outlined) -> unbound::HudTextSegment {
        unbound::ResolvedColors const c = unbound::paletteAgent(
            palette,
            unbound::ColorIdentity{std::uint64_t{team} + 100, team, std::nullopt, std::nullopt});
        unbound::HudTextSegment segment{std::move(text),
                                        unbound::SegmentColor{c.player.r, c.player.g, c.player.b}};
        if (outlined) segment.outline = unbound::SegmentColor{c.team.r, c.team.g, c.team.b};
        return segment;
    };

    // --match's own scripted `announce` feed: three lines at decreasing alpha, a team-1 viewer
    // watching team 2's flag taken, returned and captured by "guy" (team 1) -- "guy"'s name and the
    // tinted "flag" word are their own segments, exactly how app/main.cpp resolves a real line.
    std::vector<unbound::HudAnnouncement> scripted_announcements;
    if (script.match) {
        unbound::HudTextSegment const guy = scripted_name("guy", 1, false);
        unbound::HudTextSegment const team2_flag{"flag", scripted_flag_color(2)};
        scripted_announcements.push_back(
            unbound::HudAnnouncement{{{"the "}, team2_flag, {" was taken by "}, guy},
                                     unbound::AnnouncementTone::k_good,
                                     1.0f});
        scripted_announcements.push_back(unbound::HudAnnouncement{
            {{"the "}, team2_flag, {" was returned"}}, unbound::AnnouncementTone::k_bad, 0.6f});
        scripted_announcements.push_back(
            unbound::HudAnnouncement{{{"the "}, team2_flag, {" was captured by "}, guy},
                                     unbound::AnnouncementTone::k_good,
                                     0.2f});
    }

    // --match's own scripted `eventlog` feed: seven lines at decreasing alpha, one per
    // ui/event_log.hpp text shape -- a kill naming the weapon (killer "guy" team 1, victim
    // "bot_medium" team 2, each its own coloured segment; the weapon segment tinted by
    // projectileHue (unbound/common/weapon/projectile_palette.hpp), the same colour projectile
    // trails/explosions use), a self/environment death ("k-ed out"), a flag grab with speed (the
    // "flag" word its own segment tinted by team 2's palette effect colour, never "your"/"enemy"),
    // a throw (the k_flag_dropped kind), a team join, a capture naming team 1's own flag inside a
    // bad-tone line, and a return naming team 4's flag inside a good-tone line (a numbered team's
    // own colour, not just team 2's, sitting inside a line whose tone colour differs from it) -- so
    // a `--hud default --match` shot shows player-coloured names, a projectile-tinted weapon and
    // every one of the four team-tinted "flag" colours this scene can reach, each against both a
    // good and a bad tone.
    std::vector<unbound::HudAnnouncement> scripted_event_log;
    if (script.match) {
        unbound::Color const disc_hue =
            unbound::projectileHue(unbound::weapon::ProjectileType::k_disc);
        unbound::SegmentColor const disc_color{disc_hue.r, disc_hue.g, disc_hue.b};
        unbound::HudTextSegment const killer = scripted_name("guy", 1, true);
        unbound::HudTextSegment const victim = scripted_name("bot_medium", 2, true);
        unbound::HudTextSegment const grabber = scripted_name("guy", 1, true);
        unbound::HudTextSegment const thrower = scripted_name("bot_medium", 2, true);
        unbound::HudTextSegment const joiner = scripted_name("bot_light", 2, true);
        unbound::HudTextSegment const capturer = scripted_name("bot_medium", 2, true);
        unbound::HudTextSegment const returner = scripted_name("guy", 1, true);
        unbound::HudTextSegment const enemy_flag_word{"flag", scripted_flag_color(2)};
        unbound::HudTextSegment const team1_flag_word{"flag", scripted_flag_color(1)};
        unbound::HudTextSegment const team4_flag_word{"flag", scripted_flag_color(4)};
        scripted_event_log.push_back(unbound::HudAnnouncement{
            {killer, {" killed "}, victim, {" with "}, {"disc", disc_color}},
            unbound::AnnouncementTone::k_neutral,
            1.0f});
        scripted_event_log.push_back(unbound::HudAnnouncement{
            {victim, {" k-ed out"}}, unbound::AnnouncementTone::k_bad, 0.85f});
        scripted_event_log.push_back(unbound::HudAnnouncement{
            {grabber, {" grabbed the "}, enemy_flag_word, {" with 143 km/h"}},
            unbound::AnnouncementTone::k_good,
            0.7f});
        scripted_event_log.push_back(unbound::HudAnnouncement{
            {thrower, {" threw the "}, enemy_flag_word}, unbound::AnnouncementTone::k_bad, 0.55f});
        scripted_event_log.push_back(
            unbound::HudAnnouncement{{joiner, {" joined " + std::string(unbound::k_team_names[2])}},
                                     unbound::AnnouncementTone::k_neutral,
                                     0.4f});
        // Team 1's own flag captured (by the enemy) reads bad -- the flag word still tints in team
        // 1's own effect colour, never the line's own tone colour.
        scripted_event_log.push_back(
            unbound::HudAnnouncement{{capturer, {" captured the "}, team1_flag_word},
                                     unbound::AnnouncementTone::k_bad,
                                     0.25f});
        // Team 4's own flag returned reads good -- the fourth team colour this scene can reach.
        scripted_event_log.push_back(
            unbound::HudAnnouncement{{returner, {" returned the "}, team4_flag_word},
                                     unbound::AnnouncementTone::k_good,
                                     0.15f});
    }

    unbound::OverviewTerrain const overview_terrain = unbound::buildOverviewTerrain(
        map, unbound::k_overview_terrain_cells, unbound::k_overview_terrain_cells);
    unbound::OverviewStructures const overview_structures = unbound::buildOverviewStructures(map);
    unbound::HudWeaponKeyLabels const weapon_key_labels = unbound::app::hudWeaponKeyLabels(config);
    unbound::HudKeyLabels const key_labels = unbound::app::hudKeyLabels(config);

    unbound::app::ConfigMenuState config_menu;
    if (script.menu == SceneMenu::k_config) {
        unbound::app::openConfigMenu(&config_menu, config_dir);
        config_menu.show_advanced = script.menu_advanced;
    }
    unbound::app::LoadoutScreen loadout_screen;
    if (script.menu == SceneMenu::k_loadout) {
        unbound::app::openLoadoutScreen(&loadout_screen, config);
        if (script.loadout_index >= 1 && script.loadout_index <= 9) {
            loadout_screen.selected_row = script.loadout_index;
        }
        loadout_screen.focused_slot = script.menu_focus;
        if (script.weapons.has_value() || script.grenade.has_value() ||
            script.arm_item != unbound::ArmItem::k_grenade) {
            std::size_t const row = static_cast<std::size_t>(std::max(script.loadout_index, 1));
            loadout_screen.rows[row - 1].loadout = unbound::tools::resolveLoadout(script, config);
        }
    }
    unbound::ui::JoinFunnel const join_funnel{};

    std::int64_t const last_tick = unbound::tools::lastSceneTick(script);
    std::shared_ptr<unbound::profile::LiveProfile const> const scene_profile =
        script.profile_fixture ? unbound::tools::sceneLiveProfile("main") : nullptr;

    bool const backend_2d = script.backend == unbound::tools::SceneBackend::k_2d;
    std::unique_ptr<unbound::app::OffscreenRenderer> offscreen =
        unbound::app::OffscreenRenderer::create("scene_viewer", map, script.width, script.height,
                                                backend_2d ? unbound::app::OffscreenBackend::k_2d
                                                           : unbound::app::OffscreenBackend::k_3d);
    if (!offscreen) return 3;
    unbound::Renderer& renderer = offscreen->renderer();

    // Sets the third-person dolly to exactly `--distance`: onMouseWheel's own
    // formula is `dolly *= step^(-wheel_y)`, so this is its inverse, solved
    // once instead of stepped notch by notch.
    double const wheel_y =
        -std::log(script.distance_mm / unbound::render::k_third_distance_default_mm) /
        std::log(unbound::render::k_chase_dolly_step);
    if (script.camera != unbound::tools::SceneCamera::k_third) {
        renderer.onMouseWheel(static_cast<float>(wheel_y), unbound::ViewMode::k_third);
    }

    CameraPlan const camera_plan = cameraPlanFor(script.camera);

    // The most recent stepWorld's per-agent force breakdown (thruster flames, debug overlays).
    std::vector<unbound::AgentDebugSample> agent_debug;
    // The presentation folded from every stepWorld so far (the dash flash, shield flash, swap,
    // barrel spin, ski and grapple-miss looks), drawn with the world like the game's.
    unbound::WorldPresentation presentation;
    unbound::RoundLedger round_ledger;
    std::string trace;
    // The pose a shot keeps after the orbit camera's subject has left the world.
    std::optional<unbound::CameraPose> last_orbit_pose;
    unbound::visibility::KnowledgeTracker knowledge_tracker;
    unbound::TeamKnowledge const* knowledge = nullptr;
    bool free_camera_failed = false;
    auto const render_tick = [&](std::int64_t tick, unbound::PlayerInputState const& in,
                                 bool want_screenshot, std::int64_t shot_ms) {
        std::optional<unbound::CameraPose> const free_pose =
            unbound::tools::sceneFreeCameraPose(script, world);
        if (script.camera == unbound::tools::SceneCamera::k_free && !free_pose.has_value()) {
            if (want_screenshot) {
                std::fprintf(stderr,
                             "scene_viewer: --camera free has no direction at %lld ms (camera "
                             "agent absent or --camera-at equals --look-at); shot skipped\n",
                             static_cast<long long>(shot_ms));
                free_camera_failed = true;
            }
            return;
        }
        if (std::optional<unbound::CameraPose> const orbit_pose =
                unbound::tools::sceneOrbitCameraPose(script, world)) {
            last_orbit_pose = orbit_pose;
        }
        double const look_yaw = camera_plan.scripted_look
                                    ? unbound::yawFromQuantum(in.controls.view_yaw)
                                    : camera_plan.fixed_yaw;
        double const look_pitch = camera_plan.scripted_look
                                      ? unbound::pitchFromQuantum(in.controls.view_pitch)
                                      : camera_plan.fixed_pitch;
        unbound::AppMode const app_mode = appModeForMenu(script.menu);

        unbound::app::FrameSceneInput scene_input;
        scene_input.now_ns = shot_ms * 1'000'000;
        scene_input.snapshot_ns = tick * unbound::k_physics_tick_ns;
        scene_input.pose_frac = static_cast<double>(shot_ms * 1'000'000 - scene_input.snapshot_ns) /
                                static_cast<double>(unbound::k_physics_tick_ns);
        scene_input.slice = world.rules.slice;
        scene_input.app_mode = app_mode;
        scene_input.view_mode = backend_2d ? unbound::ViewMode::k_side : camera_plan.view_mode;
        scene_input.camera_override =
            backend_2d ? std::nullopt : (free_pose.has_value() ? free_pose : last_orbit_pose);
        scene_input.fly_active = false;
        scene_input.debug_overlay = script.debug_overlay;
        scene_input.look_heading_yaw = look_yaw;
        scene_input.look_view_pitch = look_pitch;
        scene_input.fov_target_deg = script.fov_deg;
        scene_input.fov_transition_ms = 0.0;
        scene_input.third_person_camera_yaw =
            camera_plan.scripted_look ? std::nullopt
                                      : std::optional<double>(camera_plan.fixed_yaw +
                                                              camera_plan.camera_yaw.value_or(0.0));
        scene_input.third_person_camera_pitch = camera_plan.camera_position_pitch;
        if (script.camera == unbound::tools::SceneCamera::k_third) {
            scene_input.third_person_rig = defaultThirdPortRig(script.third_port);
        }
        scene_input.ego_has_body = !world.agents.empty();
        if (!world.agents.empty()) {
            scene_input.ego = world.agents.front();
            if (std::optional<unbound::Vec3Point<unbound::ExactLength>> const aim =
                    scene_input.ego.live.look.aim_target) {
                scene_input.ego_aim_point =
                    unbound::Vec3d{static_cast<double>(unbound::toMillimeters(aim->x)),
                                   static_cast<double>(unbound::toMillimeters(aim->y)),
                                   static_cast<double>(unbound::toMillimeters(aim->z))};
            }
        }
        // Every scripted agent past the ego (`--agent`) draws as a bot body; one with a `body=` or
        // `effect=` key gets a roster tag with those colours, every other one falls back to the
        // bot default tint + bot name for its suit (FrameSceneInput::bots' own doc). Empty for a
        // single-agent scene.
        if (world.agents.size() > 1) {
            scene_input.bots.assign(world.agents.begin() + 1, world.agents.end());
        }
        scene_input.roster = sceneRoster(script, world, palette);
        scene_input.knowledge = knowledge;
        // `--body-color`/`--effect-color`, defaulting to configs/default.player.cfg's own
        // player_color #FFFFFF and effect_color #00FFFF.
        scene_input.ego_player = colorOf(script.body_color);
        scene_input.ego_effect = colorOf(script.effect_color);
        scene_input.ego_name = "scene_viewer";
        scene_input.projectiles = world.projectiles;
        scene_input.explosions = world.explosions;
        // The sim's own deployables (a thrown/placed mine, a placed protector turret, ...) drawn
        // alongside the cosmetic `--deployables` fixture above so a thrown or placed mine/protector
        // appears in a shot (the arm flash, the alert blink and the hovering mine included).
        scene_input.deployables = scene_deployables;
        scene_input.deployables.insert(scene_input.deployables.end(), world.deployables.begin(),
                                       world.deployables.end());
        scene_input.rubber_patches = world.rubber_patches;
        scene_input.ended_rounds = round_ledger.ended();
        scene_input.flags = world.flags;
        scene_input.presentation = presentation;
        scene_input.agent_debug = agent_debug;
        scene_input.flag_stands = scene_flag_stands;
        scene_input.agent_frac = 1.0;

        unbound::FrameScene scene = unbound::app::buildFrameScene(scene_input, palette);
        scene.ego_attach_face =
            scene_input.ego_has_body
                ? unbound::skiLockFaceNear(scene_input.ego, map,
                                           unbound::worldSolids(map, world.deployables))
                : std::nullopt;
        scene.suit_model = script.suit_model;
        scene.self_view = script.self_view;
        scene.mesh_armor = script.mesh_armor;
        scene.body_motion = script.body_motion;
        scene.death_debris = script.death_debris;
        scene.debris_synchronous = true;
        scene.glow_percent = script.glow_percent;
        scene.first_person_tilt_percent = script.tilt_percent;
        // --predict draws agents[i]'s path from its scripted controls at this tick ("if these keys
        // stay held from now"); --laser keeps the ego's laser on.
        bool const ego_charges_grapple =
            scene_input.ego_has_body &&
            scene_input.ego.live.arm.item == unbound::ArmItem::k_grapple &&
            scene_input.ego.live.arm.charge_ns > 0 * unbound::ns;
        bool const any_marker_turret =
            std::ranges::any_of(world.deployables, [](unbound::DeployableState const& d) {
                return d.spawn.kind == unbound::DeployableKind::k_marker_turret &&
                       d.live.hitpoints > 0;
            });
        bool const any_laser_shown = unbound::app::anyLaserShown(world);
        if (script.predict_agent.has_value() || script.laser || ego_charges_grapple ||
            any_marker_turret || any_laser_shown) {
            unbound::app::PreviewOverlayInputs preview_inputs;
            preview_inputs.world = &world;
            preview_inputs.map = &map;
            preview_inputs.constraint = unbound::effectiveConstraint(world);
            preview_inputs.ego_has_body = scene_input.ego_has_body;
            preview_inputs.ego = scene_input.ego;
            preview_inputs.presentation = &presentation;
            preview_inputs.knowledge = knowledge;
            if (!world.agents.empty()) {
                unbound::WorldInput const scene_inputs =
                    unbound::tools::sceneInputsForTick(script, world, tick);
                for (std::size_t k = 0; k < world.agents.size(); ++k) {
                    if (world.agents[k].spawn.agent_id == scene_input.ego.spawn.agent_id) {
                        preview_inputs.held = scene_inputs.agent_inputs[k].controls;
                    }
                }
            }
            if (script.predict_agent.has_value() && !world.agents.empty()) {
                unbound::WorldInput const predict_inputs =
                    unbound::tools::sceneInputsForTick(script, world, tick);
                for (std::size_t k = 0; k < world.agents.size(); ++k) {
                    if (world.agents[k].spawn.agent_id !=
                        static_cast<std::uint64_t>(*script.predict_agent)) {
                        continue;
                    }
                    preview_inputs.path_subject = world.agents[k];
                    preview_inputs.path_held = predict_inputs.agent_inputs[k].controls;
                    preview_inputs.show_path = true;
                }
            }
            unbound::app::PreviewOverlays const overlays =
                unbound::app::buildPreviewOverlays(preview_inputs, scene, palette);
            scene.trajectory_tubes = overlays.tubes;
            if (overlays.beam.has_value()) scene.marker_beams.push_back(*overlays.beam);
            scene.marker_beams.insert(scene.marker_beams.end(), overlays.turret_beams.begin(),
                                      overlays.turret_beams.end());
            scene.marker_beams.insert(scene.marker_beams.end(), overlays.agent_beams.begin(),
                                      overlays.agent_beams.end());
            scene.grapple_aim = overlays.grapple_aim;
        }
        scene.ballistic_tilts =
            unbound::app::ballisticTilts(world.agents, map, unbound::effectiveConstraint(world));
        scene.crosshair_launch_elevation_rad = unbound::app::crosshairLaunchElevation(
            scene.ballistic_tilts, unbound::app::crosshairOwner(scene));
        if (script.scoreboard) {
            scene.show_scoreboard = true;
            scene.scoreboard = unbound::tools::sceneScoreRows(world);
        }
        if (script.menu == SceneMenu::k_map_select) {
            scene.show_spawn_zones = !map.spawn_zones.empty();
            scene.spawn_zone_team = 0;
        }

        unbound::OverviewFrame overview_frame;
        // Builds the same SessionView the real game's session threads publish, so this tool
        // exercises the one seam main.cpp's HUD input goes through too.
        unbound::SessionViewBuilder session_view_builder;
        std::uint64_t const scripted_local_agent_id =
            world.agents.empty() ? 0 : world.agents.front().spawn.agent_id;
        std::uint8_t const scripted_local_team =
            world.agents.empty() ? 0 : world.agents.front().spawn.team_id;
        session_view_builder.setWorld(world, scripted_local_agent_id, unbound::Vec3i{},
                                      unbound::ui::BodilessKind::k_owed, scripted_local_team);
        session_view_builder.setPing(unbound::NetworkPing{/*available=*/true, k_scripted_ping_ms});
        session_view_builder.setAgentDebug(agent_debug);
        session_view_builder.setPresentation(presentation);
        if (script.playback_s.has_value()) {
            constexpr std::int64_t k_ns_per_s = 1'000'000'000;
            unbound::PlaybackView playback;
            playback.active = true;
            playback.file_name = "scene_viewer";
            playback.start_ns = 0;
            playback.end_ns = script.playback_s->second * k_ns_per_s;
            playback.position_ns = script.playback_s->first * k_ns_per_s;
            playback.percent = script.playback_percent;
            playback.paused = script.playback_paused;
            session_view_builder.setReplayPlayback(playback);
        }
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
                overview_frame = unbound::buildOverviewFrame(
                    unbound::OverviewSource{world.agents, world.projectiles, world.explosions,
                                            world.flags, world.tick,
                                            world.agents.front().spawn.agent_id, knowledge},
                    map);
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
        std::vector<unbound::render::SpectatorRow> spectator_rows;
        if (script.spectator_hud) {
            if (script.spectator_rows.has_value()) {
                spectator_rows = spectatorRowsFixture(*script.spectator_rows);
            } else {
                std::vector<unbound::PlayerScore> stats;
                for (unbound::PlayerState const& agent : world.agents) {
                    unbound::PlayerScore score;
                    score.agent_id = agent.spawn.agent_id;
                    score.team_id = agent.spawn.team_id;
                    stats.push_back(score);
                }
                std::optional<std::uint64_t> const followed =
                    world.agents.empty()
                        ? std::nullopt
                        : std::optional<std::uint64_t>(world.agents.front().spawn.agent_id);
                spectator_rows = unbound::ui::buildSpectatorRows(world.agents, {}, stats,
                                                                 world.flags, followed, {});
            }
            shell_hud_inputs.spectator_layout = true;
            shell_hud_inputs.spectator_rows = &spectator_rows;
        }
        unbound::HudState hud_state = unbound::app::buildHudState(
            unbound::app::hudStateInputFrom(session_view, shell_hud_inputs));
        hud_state.main_profile = scene_profile;
        hud_state.profile_expanded = script.profile_fixture;
        if (script.debug_tab.has_value()) hud_state.debug_tab = debugPanelTab(*script.debug_tab);
        if (script.death_prompt.has_value()) {
            hud_state.death_prompt = unbound::tools::sceneDeathPrompt(
                *script.death_prompt, script.death_prompt_blink, config, script.width,
                script.height, scene_input.now_ns);
        }

        if (want_screenshot) renderer.requestScreenshot();
        renderer.beginFrame();
        unbound::render::UiViewport const ui = unbound::render::uiViewport(
            script.width, script.height, unbound::render::k_ui_scale_percent_neutral);
        int const ui_w = static_cast<int>(ui.width);
        int const ui_h = static_cast<int>(ui.height);
        switch (script.menu) {
            case SceneMenu::k_connecting:
                unbound::app::drawConnectingBox(
                    "scene_viewer", 0, ui_w, ui_h,
                    unbound::ConnectProgress{.seconds_waiting =
                                                 script.connect_seconds.value_or(0.0)});
                break;
            case SceneMenu::k_config: {
                unbound::app::drawModalDim();
                bool open_hud_browser = false;
                bool open_loadout_screen_unused = false;
                unbound::app::TimeScale time_scale_unused;
                bool quit_game_unused = false;
                unbound::app::drawConfigMenu(&config_menu, &config, hud.layout.errors,
                                             &open_hud_browser, &open_loadout_screen_unused,
                                             &time_scale_unused, false, &quit_game_unused);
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
                    join_funnel, unbound::MatchViewState{}, config,
                    /*selected_loadout=*/std::nullopt, /*suit_open=*/{true, true, true}, ui_w,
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
                    ui_w, ui_h, anchor_y, confirm_spec);
                break;
            }
            case SceneMenu::k_none:
                break;
        }
        if (script.killcam_label.has_value()) {
            unbound::app::drawKillCamLabel(unbound::app::killCamLabel(*script.killcam_label));
        }
        if (script.voice_menu.has_value()) {
            unbound::render::HudElement const voice_element = unbound::render::voiceMenuElement(
                hud.present ? hud.layout : unbound::render::HudLayout{});
            if (voice_element.enabled) {
                unbound::app::drawVoiceMenu(unbound::ui::voiceMenuView(*script.voice_menu),
                                            unbound::render::resolveHudRect(voice_element, ui.width,
                                                                            ui.height, 0.0f, 0.0f));
            }
        }
        renderer.drawFrame(scene, hud_state, palette);
        if (!want_screenshot) return;
        if (unbound::ScreenshotPtr shot = renderer.takeScreenshot()) {
            std::string const path = script.out_dir + "/" + std::to_string(shot_ms) + ".png";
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
        render_tick(0, unbound::PlayerInputState{}, /*want_screenshot=*/false, 0);
    }

    // Tick 0 is a tick like any other: its own scripted edges (`fire@0`,
    // `jump@0`, ...) are stepped into the sim before the tick-0 screenshot,
    // exactly as tick 1..last_tick's are -- `0.png` is therefore one 10 ms
    // tick past the raw spawn, not the untouched spawn state.
    for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
        unbound::WorldInput const world_input =
            unbound::tools::sceneInputsForTick(script, world, tick);
        unbound::PlayerInputState const ego_input =
            world_input.agent_inputs.empty()
                ? unbound::PlayerInputState{}
                : unbound::PlayerInputState{
                      world_input.agent_inputs.front().controls,
                      std::get<unbound::PlayerIntents>(world_input.agent_inputs.front().decisions)};
        unbound::WorldStepEvents events;
        unbound::WorldState const before = world;
        world = unbound::stepWorld(world, world_input, map, nullptr, &events, &agent_debug);
        presentation = unbound::foldWorldPresentation(presentation, before, world, events);
        round_ledger.observe(world);
        if (!script.trace_path.empty()) unbound::tools::appendTrace(&trace, world, events);
        if (script.knowledge && !world.agents.empty()) {
            std::optional<unbound::KnowledgeSide> const side = unbound::knowledgeSideFor(
                true, world.agents.front().spawn.agent_id, world.agents.front().spawn.team_id);
            knowledge = side.has_value() ? &knowledge_tracker.update(world, map, *side) : nullptr;
        }
        SDL_PumpEvents();
        std::vector<std::int64_t> const shots = unbound::tools::sceneShotsInTick(script, tick);
        if (shots.empty()) {
            render_tick(tick, ego_input, /*want_screenshot=*/false,
                        tick * unbound::tools::k_scene_tick_ms);
        }
        for (std::int64_t const shot_ms : shots) {
            render_tick(tick, ego_input, /*want_screenshot=*/true, shot_ms);
        }
    }

    offscreen.reset();
    if (!script.trace_path.empty() &&
        !unbound::tools::writeSceneTrace("scene_viewer", script.trace_path, trace)) {
        return 5;
    }
    return free_camera_failed ? 2 : 0;
}
