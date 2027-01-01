/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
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
#include "src/unbound/app/build_stamp.hpp"
#include "src/unbound/app/build_stamp_text.hpp"
#include "src/unbound/app/config_menu.hpp"
#include "src/unbound/app/drawn_ropes.hpp"
#include "src/unbound/app/loadout_screen.hpp"
#include "src/unbound/app/match_hud_view.hpp"
#include "src/unbound/app/match_summary_screen.hpp"
#include "src/unbound/app/offscreen_renderer.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/app/shell_panels.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/gpu_debug.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_element_style.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/session/round_ledger.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/follow_camera_pose.hpp"
#include "src/unbound/shell/follow_layout.hpp"
#include "src/unbound/shell/frame_scene.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/live_scoreboard.hpp"
#include "src/unbound/ui/poll_panel.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/spectator_rows.hpp"
#include "src/unbound/ui/voice_grid.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "tools/scene_viewer/scene_fixtures.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/profile/capture_json.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"

// tools/scene_viewer: boots a renderer on a scripted scene (one suit on
// a plane or a real map, a chosen camera), steps stepWorld through the
// scripted commands at 100 Hz, and writes a screenshot at every scripted
// time. Never links net/serve; the only sim it drives is the one it steps itself. It needs the 3D
// backend: a backend=2d build links no offscreen backend, so there it refuses every scene (exit 3)
// with a line saying so. Exit codes: 0 success; 2 bad argument, unloadable map or unreadable hud
// file, `--verify-determinism`, a `--bench-from` past the last tick, or a free camera shot skipped;
// 3 no 3D backend in this build, GPU or window failure; 5 the trace or the `--bench-frames` or
// `--bench-from` capture write failed. When several
// failures happen, the first one's code wins (a skipped free camera shot before a failed trace
// write exits 2).

namespace {

// Whether this build links the 3D backend, the one every scene needs (see the file comment).
#if defined(UNBOUND_HAVE_3D)
constexpr bool k_has_3d_backend = true;
#else
constexpr bool k_has_3d_backend = false;
#endif

using unbound::tools::SceneCamera;
using unbound::tools::SceneFunnelStage;
using unbound::tools::SceneHitMarker;
using unbound::tools::SceneMenu;
using unbound::tools::SceneScript;

// ISSUE 26-10-18-13 Heavy silhouette and scene-viewer shot gaps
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

/// \brief The render view of `camera`: first-person for `k_first`, else third-person, under which
///   the orbit and free cameras' `camera_override` draws the ego's body.
[[nodiscard]] unbound::ViewMode viewModeFor(SceneCamera camera) {
    return camera == SceneCamera::k_first ? unbound::ViewMode::k_first : unbound::ViewMode::k_third;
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

/// \brief The HUD's Player Debug tab named by `--debug-tab`.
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

// A roster tag for every non-ego scripted agent with a `body=`, `effect=` or `name=` key, named
// by sceneAgentName; a colour role it does not set takes the bot default the palette resolves for
// that agent without configured colours.
[[nodiscard]] std::vector<unbound::AgentIdentity> sceneRoster(
    SceneScript const& script, unbound::WorldState const& world,
    unbound::ColorPalette const& palette) {
    std::vector<unbound::AgentIdentity> roster;
    for (unbound::PlayerState const& agent : world.agents) {
        std::uint64_t const id = agent.spawn.agent_id;
        if (id == 0 || id >= script.agents.size()) continue;
        unbound::tools::SceneAgentSpec const& spec = script.agents[id];
        if (!spec.body_color && !spec.effect_color && !spec.name) continue;
        unbound::ResolvedColors const bot = unbound::paletteAgent(
            palette, unbound::ColorIdentity{id, agent.spawn.team_id, std::nullopt, std::nullopt});
        unbound::AgentIdentity tag;
        tag.agent_id = id;
        tag.name = unbound::tools::sceneAgentName(script, agent);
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
    if (!k_has_3d_backend) {
        std::fprintf(stderr,
                     "scene_viewer: needs the 3D backend, which this build (backend=2d) lacks\n");
        return 3;
    }
    if (script.menu_tab.has_value() && *script.menu_tab != "development" &&
        !unbound::configSectionFromName(*script.menu_tab).has_value()) {
        std::fprintf(stderr, "scene_viewer: unknown --menu-tab '%s'\n", script.menu_tab->c_str());
        return 2;
    }
    if (script.verify_determinism) {
        std::fprintf(stderr, "scene_viewer: --verify-determinism needs scene_trace\n");
        return 2;
    }
    if (!script.digest_path.empty()) {
        std::fprintf(stderr, "scene_viewer: --digest needs scene_trace\n");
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
    unbound::installLoadoutChoices();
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
        protector.live.center = unbound::Vec3Point<unbound::ExactLength>{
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
        mine.live.center = unbound::Vec3Point<unbound::ExactLength>{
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
    // ISSUE 26-12-15-27 Scene viewer draws no flag stand on classic maps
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

    unbound::ColorPalette const palette = unbound::tools::scenePalette(config, world);

    // --match's own scripted `announce` feed in a scene with flags, staged through
    // ui::announcementsFrom exactly as the game derives it: the ego (under its scene name) seen by
    // its own team, taking the enemy team's flag (newest, full alpha) after that flag returned by
    // its timer and the ego captured it, the older two aged into their fade. A scene without flags
    // has no announcements.
    std::vector<unbound::HudAnnouncement> scripted_announcements;
    if (script.match && !world.flags.empty() && !world.agents.empty()) {
        unbound::PlayerState const& ego = world.agents.front();
        std::uint64_t const ego_id = ego.spawn.agent_id;
        std::uint8_t const ego_team = ego.spawn.team_id;
        std::uint8_t const enemy_team = ego_team == 1 ? 2 : 1;
        unbound::ResolvedColors const ego_colors = unbound::paletteAgent(
            palette, unbound::ColorIdentity{ego_id, ego_team, std::nullopt, std::nullopt});
        unbound::AgentIdentity ego_tag;
        ego_tag.agent_id = ego_id;
        ego_tag.name = unbound::tools::sceneAgentName(script, ego);
        ego_tag.body_color = ego_colors.player;
        ego_tag.effect_color = ego_colors.effect;
        std::vector<unbound::PlayerState> const announce_others{ego};
        auto const flag_event = [ego_id, enemy_team](unbound::MatchEventKind kind,
                                                     std::uint8_t detail) {
            unbound::MatchEventData data;
            data.kind = kind;
            data.subject_agent = ego_id;
            data.detail = detail;
            data.winner_team = enemy_team;
            return data;
        };
        std::vector<unbound::MatchEventTag> const announce_events{
            {flag_event(unbound::MatchEventKind::k_flag_captured, 0), -2'400'000'000},
            {flag_event(unbound::MatchEventKind::k_flag_returned, 1), -2'200'000'000},
            {flag_event(unbound::MatchEventKind::k_flag_taken, 0), 0},
        };
        scripted_announcements = unbound::ui::announcementsFrom(
            announce_events, {ego_tag}, announce_others, {}, ego_team, 0, palette);
    }

    // --match's own scripted `eventlog` feed, staged through ui::eventLogFrom exactly as the game
    // derives it: the ego (agent 0) and the first two `--agent`s under their scene names, each
    // team from its spawn, seen by the ego. Newest last: a return with a distance, a catch with a
    // distance, a grab with speed, a suicide-key death, a crater, a ram, a plain kill and a midair
    // kill with a distance; a line whose actors the scene lacks is left out, and so is every flag
    // line in a scene without flags.
    std::vector<unbound::HudAnnouncement> scripted_event_log;
    if (script.match) {
        std::vector<unbound::AgentIdentity> log_roster;
        std::vector<unbound::PlayerScore> log_stats;
        for (unbound::PlayerState const& agent : world.agents) {
            std::uint64_t const id = agent.spawn.agent_id;
            if (id > 2) continue;
            unbound::ResolvedColors const colors = unbound::paletteAgent(
                palette,
                unbound::ColorIdentity{id, agent.spawn.team_id, std::nullopt, std::nullopt});
            unbound::AgentIdentity tag;
            tag.agent_id = id;
            tag.name = unbound::tools::sceneAgentName(script, agent);
            tag.body_color = colors.player;
            tag.effect_color = colors.effect;
            log_roster.push_back(tag);
            unbound::PlayerScore score;
            score.agent_id = id;
            score.team_id = agent.spawn.team_id;
            log_stats.push_back(score);
        }
        auto const team_of = [&log_stats](std::uint64_t id) -> std::uint8_t {
            for (unbound::PlayerScore const& score : log_stats) {
                if (score.agent_id == id) return score.team_id;
            }
            return 0;
        };
        std::uint64_t const agent_count = log_stats.size();
        std::uint8_t const ego_team = team_of(0);
        std::uint8_t const enemy_team = ego_team == 1 ? 2 : 1;
        auto const event = [](unbound::MatchEventKind kind, std::uint64_t subject,
                              std::uint64_t other, std::uint8_t detail, std::int32_t value,
                              std::uint8_t winner_team, std::int32_t distance_mm) {
            unbound::MatchEventData data;
            data.kind = kind;
            data.subject_agent = subject;
            data.other_agent = other;
            data.detail = detail;
            data.value = value;
            data.winner_team = winner_team;
            data.distance_mm = distance_mm;
            return data;
        };
        constexpr auto k_kill = unbound::MatchEventKind::k_kill;
        constexpr std::uint8_t k_disc =
            static_cast<std::uint8_t>(unbound::weapon::WeaponType::k_disc_launcher_s);
        constexpr std::uint8_t k_sword =
            static_cast<std::uint8_t>(unbound::weapon::WeaponType::k_sword);
        struct ScriptedEvent {
            std::uint64_t needs_agents;
            unbound::MatchEventData data;
        };
        std::vector<ScriptedEvent> const scripted = {
            {1, event(unbound::MatchEventKind::k_flag_returned, 0, 0, 0, 0, ego_team, 37'000)},
            {1, event(unbound::MatchEventKind::k_flag_taken, 0, 0, 2, 31'000, enemy_team, 41'000)},
            {1, event(unbound::MatchEventKind::k_flag_taken, 0, 0, 0, 39'700, enemy_team, 0)},
            {1, event(k_kill, 0, 0, unbound::k_kill_detail_environment, 0, 0, 0)},
            {2, event(k_kill, 1, 1, unbound::k_kill_detail_crater, 0, 0, 0)},
            {3, event(k_kill, 2, 1, unbound::k_kill_detail_collision, 0, 0, 0)},
            {3, event(k_kill, 0, 2, k_sword, 0, 0, 0)},
            {2, event(k_kill, 1, 0, k_disc, unbound::k_kill_value_midair, 0, 83'600)},
        };
        std::vector<unbound::MatchEventTag> log_events;
        std::int64_t received_at_ns = -static_cast<std::int64_t>(scripted.size()) * 1'000'000'000;
        for (ScriptedEvent const& entry : scripted) {
            received_at_ns += 1'000'000'000;
            if (entry.needs_agents > agent_count) continue;
            bool const flag_line = entry.data.kind == unbound::MatchEventKind::k_flag_returned ||
                                   entry.data.kind == unbound::MatchEventKind::k_flag_taken;
            if (flag_line && world.flags.empty()) continue;
            log_events.push_back(unbound::MatchEventTag{entry.data, received_at_ns});
        }
        scripted_event_log =
            unbound::ui::eventLogFrom(log_events, log_roster, {}, {}, log_stats, 0, ego_team,
                                      unbound::render::SpeedUnit::k_kmh, 0, palette);
    }

    unbound::OverviewTerrain const overview_terrain = unbound::buildOverviewTerrain(
        map, unbound::k_overview_terrain_cells, unbound::k_overview_terrain_cells);
    std::vector<std::uint32_t> const overview_level_layers = unbound::overviewLevelLayers(map);
    unbound::OverviewStructureLevels const overview_structure_levels =
        unbound::buildOverviewStructureLevels(map, overview_level_layers);
    auto const overview_default_layer =
        std::ranges::find(overview_level_layers, unbound::defaultOverviewLayer(map));
    unbound::OverviewStructures const& overview_structures = overview_structure_levels.at(
        static_cast<std::uint32_t>(overview_default_layer - overview_level_layers.begin()));
    unbound::HudWeaponKeyLabels const weapon_key_labels = unbound::app::hudWeaponKeyLabels(config);
    unbound::HudKeyLabels const key_labels = unbound::app::hudKeyLabels(config);

    unbound::app::ConfigMenuState config_menu;
    if (script.menu == SceneMenu::k_config) {
        unbound::app::openConfigMenu(&config_menu, config_dir);
        config_menu.show_advanced = script.menu_advanced;
        config_menu.select_tab = script.menu_tab;
    }
    unbound::app::LoadoutScreen loadout_screen;
    if (script.menu == SceneMenu::k_loadout) {
        unbound::app::openLoadoutScreen(&loadout_screen, config);
        if (script.loadout_index >= 1 && script.loadout_index <= 9) {
            loadout_screen.selected_row = script.loadout_index;
        }
        loadout_screen.focused_slot = script.menu_focus;
        if (script.weapons.has_value() || script.grenade.has_value() ||
            script.arm_item.has_value()) {
            std::size_t const row = static_cast<std::size_t>(std::max(script.loadout_index, 1));
            loadout_screen.rows[row - 1].loadout = unbound::tools::resolveLoadout(script, config);
        }
    }
    unbound::ui::JoinFunnel join_funnel{};
    join_funnel.team_count = 2;
    if (script.funnel_stage != SceneFunnelStage::k_team) join_funnel.team = std::uint8_t{1};
    join_funnel.loadout_confirmed = script.funnel_stage == SceneFunnelStage::k_spawn ||
                                    script.funnel_stage == SceneFunnelStage::k_reopen;
    unbound::ui::FunnelPanels const funnel_panels = unbound::ui::funnelPanels(
        {join_funnel, script.funnel_stage == SceneFunnelStage::k_reopen, true});

    std::int64_t const last_tick = unbound::tools::lastSceneTick(script);
    std::int64_t const bench_from_tick =
        script.bench_from_ms.has_value() ? *script.bench_from_ms / unbound::tools::k_scene_tick_ms
                                         : last_tick + 1;
    if (script.bench_from_ms.has_value() && bench_from_tick > last_tick) {
        std::fprintf(stderr, "scene_viewer: --bench-from %lld is past the last tick (%lld ms)\n",
                     static_cast<long long>(*script.bench_from_ms),
                     static_cast<long long>(last_tick * unbound::tools::k_scene_tick_ms));
        return 2;
    }
    std::shared_ptr<unbound::profile::LiveProfile const> const scene_profile =
        script.profile_fixture ? unbound::tools::sceneLiveProfile("main") : nullptr;

    if (script.gpu_debug) {
        SDL_setenv_unsafe(unbound::render3d::k_gpu_debug_env, "1", 1);
    }
    if (script.bench_frames.has_value() || script.bench_from_ms.has_value()) {
        SDL_setenv_unsafe(unbound::render3d::k_gpu_sync_env, "1", 1);
    }
    bool const backend_2d = script.backend == unbound::tools::SceneBackend::k_2d;
    std::unique_ptr<unbound::app::OffscreenRenderer> offscreen =
        unbound::app::OffscreenRenderer::create("scene_viewer", map, script.width, script.height,
                                                backend_2d ? unbound::app::OffscreenBackend::k_2d
                                                           : unbound::app::OffscreenBackend::k_3d,
                                                script.mesh_quality);
    if (!offscreen) return 3;
    unbound::Renderer& renderer = offscreen->renderer();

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
    unbound::app::MaxRangeElevationCache max_range_cache;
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
        double const look_yaw = unbound::yawFromQuantum(in.controls.view_yaw);
        double const look_pitch = unbound::pitchFromQuantum(in.controls.view_pitch);
        unbound::AppMode const app_mode = appModeForMenu(script.menu);

        unbound::app::FrameSceneInput scene_input;
        std::int64_t const into_tick_ns = shot_ms * 1'000'000 - tick * unbound::k_physics_tick_ns;
        scene_input.snapshot_ns = unbound::toNanos(world.tick);
        scene_input.now_ns = scene_input.snapshot_ns + into_tick_ns;
        scene_input.pose_frac =
            static_cast<double>(into_tick_ns) / static_cast<double>(unbound::k_physics_tick_ns);
        scene_input.slice = world.rules.slice;
        scene_input.app_mode = app_mode;
        scene_input.view_mode = backend_2d ? unbound::ViewMode::k_side : viewModeFor(script.camera);
        scene_input.camera_override =
            backend_2d ? std::nullopt : (free_pose.has_value() ? free_pose : last_orbit_pose);
        scene_input.fly_active = false;
        scene_input.debug_overlay = script.debug_overlay;
        scene_input.look_heading_yaw = look_yaw;
        scene_input.look_view_pitch = look_pitch;
        scene_input.fov_target_deg = script.fov_deg;
        scene_input.fov_transition_ms = 0.0;
        if (script.camera == unbound::tools::SceneCamera::k_third) {
            scene_input.third_person_rig =
                unbound::shell::thirdPortRig(unbound::GameConfig{}, script.third_port);
        }
        // --death-cam: the shell's death cam pose (ui::deathCamPose) from the death point's start
        // pose toward the map's top view and down to the ego's own camera; none is the own view.
        if (script.death_cam.has_value() && !world.agents.empty()) {
            unbound::PlayerState const& ego = world.agents.front();
            auto const& feet = ego.live.body.position;
            unbound::Vec3d const ego_feet{static_cast<double>(unbound::toMillimeters(feet.x)),
                                          static_cast<double>(unbound::toMillimeters(feet.y)),
                                          static_cast<double>(unbound::toMillimeters(feet.z))};
            unbound::CameraPose const death_start = unbound::ui::deathZoomStartPose(
                script.death_point.value_or(ego_feet), script.death_yaw.value_or(look_yaw));
            double const aspect =
                static_cast<double>(script.width) / static_cast<double>(script.height);
            double const max_terrain_mm = unbound::app::maxTerrainHeightMm(map);
            unbound::CameraPose const top = unbound::ui::topViewPose(
                map.width_m * 1000.0, map.depth_m * 1000.0, max_terrain_mm,
                unbound::render::verticalFovRad(script.fov_deg, aspect), aspect);
            unbound::ui::DeathCamRise const rise =
                unbound::app::deathCamRise(map, death_start, top, max_terrain_mm);
            unbound::ui::FollowView const follow_view =
                script.camera == unbound::tools::SceneCamera::k_first
                    ? unbound::ui::FollowView::k_first
                    : unbound::ui::FollowView::k_third;
            unbound::CameraPose const own = unbound::app::followCameraPose(
                ego, follow_view, unbound::ui::FollowLook{look_yaw, look_pitch},
                unbound::shell::thirdPortRig(unbound::GameConfig{}, script.third_port), 1.0, map,
                std::clamp(scene_input.pose_frac, 0.0, 1.0));
            std::int64_t const elapsed_ns = script.death_cam->elapsed_ms * 1'000'000;
            std::int64_t const remaining_ns =
                std::max<std::int64_t>(0, (script.death_cam->hold_ms * 1'000'000) - elapsed_ns);
            std::optional<unbound::CameraPose> const pose =
                unbound::ui::deathCamPose(rise, top, own, elapsed_ns, remaining_ns);
            scene_input.camera_override = pose;
            scene_input.fly_active = pose.has_value();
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
        // Every scripted agent past the ego (`--agent`) draws as a bot body; one with a `body=`,
        // `effect=` or `name=` key gets a roster tag with those colours and its scene name, every
        // other one falls back to the bot default tint + bot name for its suit
        // (FrameSceneInput::bots' own doc). Empty for a single-agent scene.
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
        scene_input.agent_frac = script.agent_frac;

        // --match: the staged match state (scene_fixtures.hpp's sceneMatchView) through the game's
        // own derivation, once per rendered tick, for the `score` element, the match strip, the
        // banner, the Tab board's mode and the map-select column.
        unbound::MatchViewState const match_state =
            script.match ? unbound::tools::sceneMatchView(script, world)
                         : unbound::MatchViewState{};
        unbound::MatchHudView scripted_match;
        if (script.match) {
            auto const name_for = [&](std::uint64_t id) -> std::string {
                for (unbound::PlayerState const& agent : world.agents) {
                    if (agent.spawn.agent_id == id) {
                        return unbound::tools::sceneAgentName(script, agent);
                    }
                }
                return "agent " + std::to_string(id);
            };
            scripted_match = unbound::app::matchHudViewFrom(match_state,
                                                            {.allowed = true,
                                                             .spectating = false,
                                                             .now_ns = scene_input.now_ns,
                                                             .flags = world.flags,
                                                             .ego = nullptr,
                                                             .others = world.agents},
                                                            name_for);
        }

        unbound::FrameScene scene = unbound::app::buildFrameScene(scene_input, palette);
        if (script.match) scene.match = scripted_match;
        // Every scripted agent's gender is its own spec's, set here rather than through the roster
        // so the roster's botGender fallback never reaches a scripted agent.
        scene.ego_gender = script.agents[0].gender;
        for (unbound::RenderAgent& agent : scene.agents) {
            std::size_t const id = agent.state.spawn.agent_id;
            agent.gender =
                id < script.agents.size() ? script.agents[id].gender : unbound::Gender::k_male;
        }
        std::vector<unbound::StructurePrimitive> const deployable_solids =
            unbound::deployableSolids(world.deployables);
        unbound::SolidSet const solids{map, deployable_solids};
        scene.ego_attach_face = scene_input.ego_has_body
                                    ? unbound::skiLockFaceNear(scene_input.ego, map, solids)
                                    : std::nullopt;
        scene.suit_model = script.suit_model;
        scene.self_view = script.self_view;
        scene.mesh_armor = script.mesh_armor;
        scene.mesh_view = script.mesh_view;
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
        scene.crosshair_out_of_reach = unbound::app::crosshairOutOfReach(
            scene.ballistic_tilts, unbound::app::crosshairOwner(scene));
        scene.crosshair_max_range_elevation_rad =
            unbound::app::crosshairMaxRangeElevation(scene, max_range_cache);
        if (script.hit_marker.has_value()) {
            scene.show_hit_marker = *script.hit_marker != SceneHitMarker::k_predicted;
            scene.show_predicted_hit_marker = *script.hit_marker == SceneHitMarker::k_predicted ||
                                              *script.hit_marker == SceneHitMarker::k_both;
            scene.hit_marker_blocked = *script.hit_marker == SceneHitMarker::k_blocked;
            scene.mouse_x = static_cast<float>(script.width) * 0.5F;
            scene.mouse_y = static_cast<float>(script.height) * 0.5F;
        }
        if (script.scoreboard) {
            scene.show_scoreboard = !script.scoreboard_large;
            scene.scoreboard =
                unbound::tools::sceneScoreRows(script, world, match_state.shootout_lines);
            if (script.scoreboard_spectators.has_value()) {
                scene.spectators =
                    unbound::tools::sceneSpectatorList(*script.scoreboard_spectators);
                scene.spectators_start_open = script.scoreboard_spectators->open;
            }
        }
        if (script.menu == SceneMenu::k_map_select) {
            scene.show_spawn_zones = !map.spawn_zones.empty();
            scene.spawn_zone_team = script.funnel_hover.value_or(join_funnel.team.value_or(0));
            scene.spawn_zone_own_dimmed =
                !funnel_panels.map_active && !script.funnel_hover.has_value();
            if (!funnel_panels.map_active) {
                scene.spawn_zone_veil = unbound::ui::k_map_inactive_veil_alpha;
            }
        }
        std::vector<std::uint8_t> zone_owners;
        if (script.zone_owner.has_value() && !map.zones.empty()) {
            for (unbound::MapZone const& zone : map.zones) zone_owners.push_back(zone.owner_team);
            zone_owners.front() = static_cast<std::uint8_t>(*script.zone_owner);
        }
        for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
            scene.spawn_zone_effective_teams.push_back(
                unbound::effectiveSpawnZoneTeam(map, zone_owners, i));
        }

        unbound::OverviewFrame overview_frame;
        // Builds the same SessionView the real game's session threads publish, so this tool
        // exercises the one seam main.cpp's HUD input goes through too.
        unbound::SessionViewBuilder session_view_builder;
        std::uint64_t const scripted_local_agent_id =
            world.agents.empty() ? 0 : world.agents.front().spawn.agent_id;
        std::uint8_t const scripted_local_team =
            world.agents.empty() ? 0 : world.agents.front().spawn.team_id;
        session_view_builder.setWorld(world, scripted_local_agent_id, {},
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
        std::optional<std::uint8_t> const followed_team =
            (script.spectator_hud || script.pov_hud) && !world.agents.empty()
                ? std::optional<std::uint8_t>(world.agents.front().spawn.team_id)
                : std::nullopt;
        unbound::render::HudLayout const drawn_layout =
            unbound::shell::resolveFollowLayout(hud.layout, followed_team);
        if (hud.present) {
            if (!world.agents.empty()) {
                overview_frame = unbound::buildOverviewFrame(
                    unbound::OverviewSource{
                        world.agents, world.projectiles, world.explosions, world.flags, world.tick,
                        world.agents.front().spawn.agent_id, knowledge, round_ledger.ended()},
                    map);
            }
            shell_hud_inputs.layout = &drawn_layout;
            shell_hud_inputs.crosshair = &crosshair_set;
            shell_hud_inputs.overview = &overview_frame;
        }
        shell_hud_inputs.overview_terrain = &overview_terrain;
        shell_hud_inputs.play_field = unbound::effectivePlayBounds(map);
        shell_hud_inputs.overview_structures = &overview_structures;
        shell_hud_inputs.match = script.match ? &scripted_match : nullptr;
        shell_hud_inputs.fov_deg = static_cast<double>(config.fov_deg);
        shell_hud_inputs.announcements = scripted_announcements;
        shell_hud_inputs.event_log = scripted_event_log;
        std::vector<unbound::render::SpectatorRow> spectator_rows;
        if (script.spectator_hud || script.pov_hud) {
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
            shell_hud_inputs.spectator_layout = script.spectator_hud;
            shell_hud_inputs.spectator_rows = &spectator_rows;
        }
        unbound::HudState hud_state = unbound::app::buildHudState(
            unbound::app::hudStateInputFrom(session_view, shell_hud_inputs));
        hud_state.main_profile = scene_profile;
        hud_state.build_stamp =
            unbound::app::buildStampLine(unbound::formatGameVersion(unbound::k_game_version),
                                         unbound::app::buildCommit(), unbound::app::buildOsTag());
        hud_state.build_map = unbound::app::buildStampMapLine(
            script.map_name,
            script.match ? unbound::modeName(script.match_mode) : std::string_view{});
        hud_state.build_note = std::string(unbound::app::buildNote());
        hud_state.profile_expanded = script.profile_fixture;
        hud_state.offense_timers = script.offense_timers;
        hud_state.defense_timers = script.defense_timers;
        hud_state.team_offense_timers = script.team_offense_timers;
        hud_state.team_defense_timers = script.team_defense_timers;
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
                unbound::app::drawConfigMenu(&config_menu, &config, hud.layout.errors, {},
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
                unbound::app::FunnelColumnView column;
                column.panels = funnel_panels;
                column.layout = unbound::ui::funnelColumnLayout(
                    {ui.width - unbound::render::k_loadout_panel_margin_px,
                     unbound::render::k_loadout_panel_margin_px,
                     unbound::render::k_funnel_dialog_width_px,
                     unbound::render::k_loadout_panel_margin_px},
                    join_funnel.team_count, join_funnel.roles);
                column.funnel = join_funnel;
                unbound::MatchViewState const& match = match_state;
                column.match = &match;
                column.config = &config;
                column.palette = &palette;
                column.selected_loadout = 1;
                column.suit_open = {true, true, true};
                std::uint8_t const funnel_team = join_funnel.team.value_or(0);
                for (std::size_t s = 0; s < column.suit_counts.size(); ++s) {
                    auto const suit = static_cast<unbound::suit::SuitType>(s);
                    column.suit_counts[s] = unbound::ui::suitCountFor(
                        match, std::nullopt, std::nullopt, funnel_team, suit,
                        unbound::ui::bodiesInSuit(world.agents, funnel_team, suit));
                }
                column.spawn_text = unbound::ui::k_spawn_panel_hint;
                column.edit_key = unbound::app::bindingKeyLabel(config.bind_loadout_screen);
                unbound::app::drawFunnelColumn(column, unbound::app::FunnelColumnActions{});
                if (funnel_panels.scoreboard_over_lower) {
                    std::vector<unbound::ui::ScoreboardColumn> const board_columns =
                        unbound::ui::compactScoreboardColumns(match.mode);
                    unbound::render::drawScoreboardIn(
                        unbound::tools::sceneScoreRows(script, world, match_state.shootout_lines),
                        board_columns, palette, column.layout.scoreboard.x,
                        column.layout.scoreboard.y, column.layout.scoreboard.w,
                        column.layout.scoreboard.h);
                }
                break;
            }
            case SceneMenu::k_none:
                break;
        }
        if (script.killcam_label.has_value()) {
            unbound::app::drawKillCamLabel(unbound::app::killCamLabel(*script.killcam_label));
        }
        std::optional<unbound::ui::PollPanelView> const poll_panel =
            unbound::ui::pollPanelView(script.poll, 0, true, "V", "W");
        if (script.voice_menu.has_value() || poll_panel.has_value()) {
            unbound::render::HudElement const voice_element = unbound::render::voiceMenuElement(
                hud.present ? drawn_layout : unbound::render::HudLayout{});
            if (voice_element.enabled) {
                unbound::render::HudRect const voice_rect =
                    unbound::render::resolveHudRect(voice_element, ui.width, ui.height, 0.0f, 0.0f);
                unbound::render::VoiceBoxStyle const voice_style =
                    unbound::render::voiceBoxStyle(voice_element, palette, hud_state.local_team);
                if (script.voice_menu.has_value()) {
                    std::array<std::string, unbound::ui::k_voice_grid_size> grid_keys;
                    for (std::size_t i = 0; i < grid_keys.size(); ++i) {
                        grid_keys[i] = std::string(1, unbound::ui::k_voice_grid_letters[i]);
                    }
                    unbound::app::drawVoiceMenu(
                        unbound::ui::voiceMenuView(*script.voice_menu,
                                                   unbound::tools::stagedVoiceAvailability(script),
                                                   grid_keys),
                        voice_rect, voice_style);
                } else {
                    unbound::app::drawPollPanel(*poll_panel, voice_rect, voice_style);
                }
            }
        }
        if (script.scoreboard_large) {
            unbound::app::drawLiveScoreboard(
                unbound::ui::layoutLiveScoreboard(scene.scoreboard, match_state.mode,
                                                  match_state.team_scores),
                scene.spectators, scene.spectators_start_open, palette, ui_w, ui_h);
        }
        unbound::app::drawRopesFromLaunchers(&scene, map);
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
    // The scoreboard, the menus and `--match`'s auto-resizing "Match" strip window are such
    // windows too; a forced Player Debug tab needs a second frame for the auto-resize to fit the
    // tab's contents.
    if (script.debug_panel || script.scoreboard || script.match ||
        script.menu != SceneMenu::k_none) {
        render_tick(0, unbound::PlayerInputState{}, /*want_screenshot=*/false, 0);
    }
    if (script.debug_tab.has_value()) {
        render_tick(0, unbound::PlayerInputState{}, /*want_screenshot=*/false, 0);
    }

    // Tick 0 is a tick like any other: its own scripted edges (`fire@0`,
    // `jump@0`, ...) are stepped into the sim before the tick-0 screenshot,
    // exactly as tick 1..last_tick's are -- `0.png` is therefore one 10 ms
    // tick past the raw spawn, not the untouched spawn state.
    unbound::profile::ThreadProfile bench_from_profile(
        unbound::profile::ThreadProfileSettings{.thread_name = "main"});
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
        if (shots.empty() && tick >= bench_from_tick) {
            unbound::profile::ThreadProfile* const previous_profile =
                unbound::profile::install(&bench_from_profile);
            bench_from_profile.beginFrame(unbound::profile::nowNs());
            render_tick(tick, ego_input, /*want_screenshot=*/false,
                        tick * unbound::tools::k_scene_tick_ms);
            bench_from_profile.endFrame(unbound::profile::nowNs());
            unbound::profile::install(previous_profile);
        } else if (shots.empty()) {
            render_tick(tick, ego_input, /*want_screenshot=*/false,
                        tick * unbound::tools::k_scene_tick_ms);
        }
        for (std::int64_t const shot_ms : shots) {
            render_tick(tick, ego_input, /*want_screenshot=*/true, shot_ms);
        }
    }

    // ISSUE 26-12-13-02 Bench frames draw a zero view yaw and pitch
    // ISSUE 26-12-13-03 A free-camera bench without a pose records empty frames
    bool bench_failed = false;
    auto const write_bench_capture = [&script](unbound::profile::ThreadProfile& profile,
                                               int frames) {
        std::string const bench_dir = script.out_dir + "/bench";
        std::vector<unbound::profile::ThreadCapture> const captures{profile.capture()};
        if (unbound::profile::writeCapture(bench_dir, "scene_viewer", captures)) {
            std::fprintf(stderr, "[bench] wrote %s (%d frames)\n", bench_dir.c_str(), frames);
            return true;
        }
        std::fprintf(stderr, "scene_viewer: failed to write bench capture '%s'\n",
                     bench_dir.c_str());
        return false;
    };
    if (script.bench_frames.has_value()) {
        std::int64_t const bench_ms = last_tick * unbound::tools::k_scene_tick_ms;
        for (int frame = 0; frame < unbound::tools::k_scene_bench_warmup_frames; ++frame) {
            render_tick(last_tick, unbound::PlayerInputState{}, /*want_screenshot=*/false,
                        bench_ms);
        }
        unbound::profile::ThreadProfile bench_profile(
            unbound::profile::ThreadProfileSettings{.thread_name = "main"});
        unbound::profile::ThreadProfile* const previous_profile =
            unbound::profile::install(&bench_profile);
        for (int frame = 0; frame < *script.bench_frames; ++frame) {
            bench_profile.beginFrame(unbound::profile::nowNs());
            render_tick(last_tick, unbound::PlayerInputState{}, /*want_screenshot=*/false,
                        bench_ms);
            bench_profile.endFrame(unbound::profile::nowNs());
        }
        unbound::profile::install(previous_profile);
        bench_failed = !write_bench_capture(bench_profile, *script.bench_frames);
    }
    if (script.bench_from_ms.has_value()) {
        bench_failed = !write_bench_capture(bench_from_profile,
                                            static_cast<int>(last_tick - bench_from_tick + 1)) ||
                       bench_failed;
    }

    offscreen.reset();
    bool const trace_failed =
        !script.trace_path.empty() &&
        !unbound::tools::writeSceneTrace("scene_viewer", script.trace_path, trace);
    if (free_camera_failed) return 2;
    return trace_failed || bench_failed ? 5 : 0;
}
