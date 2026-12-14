/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>

#include "src/unbound/app/cli_args.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/config/server_clamp.hpp"
#include "src/unbound/physics/blast_push_rule.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/stop_signal.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/dedicated_server.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/rules.hpp"

// `unbound-server`: the dedicated authoritative server as its own executable --
// the same runDedicatedServer the client's --serve mode runs, with no SDL,
// ImGui or shader anywhere in its link. Config and map resolve exactly as the
// client resolves them, so a server tree is the client tree minus the window.
int main(int argc, char** argv) {
    // Fills the loadouts domain's enum choices before anything touches the schema: the dedicated
    // server parses the same domain set as the client and needs the choices to validate a file.
    unbound::installLoadoutChoices();
    // A bootstrap parse just for the flags needed before the config loads; the
    // real one below needs config.net_port as its default port.
    unbound::app::NetConfig const early_args = unbound::app::parseNetConfig(argc, argv, 0);

    std::string config_dir = early_args.config_dir;
    if (config_dir.empty()) {
        char const* const env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        config_dir = (env_dir != nullptr && env_dir[0] != '\0')
                         ? env_dir
                         : unbound::platform::resolveRuntimePath("configs");
    }
    std::string const config_dir_note = unbound::ensureConfigDir(config_dir);
    if (!config_dir_note.empty()) std::printf("[config] %s\n", config_dir_note.c_str());

    if (early_args.config_name.has_value()) {
        std::string const& name = *early_args.config_name;
        if (unbound::writeActiveSelectionForName(config_dir, name)) {
            std::printf("[config] --config %s -> active.cfg (all domains)\n", name.c_str());
        } else {
            std::printf("[config] --config '%s' is not a valid config name -- ignoring\n",
                        name.c_str());
        }
    }

    std::vector<std::string> config_warnings;
    unbound::GameConfig const config =
        unbound::loadGameConfigFromDomains(config_dir, &config_warnings);
    for (std::string const& warning : config_warnings) {
        std::printf("[config] %s\n", warning.c_str());
    }
    unbound::setBlastPushRule(config.dev_blast_push_t2 ? unbound::BlastPushRule::k_tribes2
                                                       : unbound::BlastPushRule::k_feet);

    std::string const map_path =
        unbound::platform::resolveRuntimePath(unbound::mapFilePath(config.map_path));
    unbound::GameMap map;
    try {
        map = unbound::loadMap(map_path);
        unbound::dropSkyboxPixels(map);
    } catch (std::exception const& e) {
        std::printf("Failed to load map '%s': %s\n", map_path.c_str(), e.what());
        std::printf("%s and check `map_path` in the config.\n", unbound::k_map_rebake_hint);
        return 1;
    }
    std::printf("[server] map '%s'\n", map_path.c_str());

    // Same refusal as main.cpp's --host/--serve paths: this binary always
    // hosts, so a slice_wars config on a map missing the mode's four-rule layout
    // (rules/slice_wars.hpp's sliceWarsLayoutError) must be caught here too, not just there; the
    // same holds for a mode whose flag set the map does not offer (flagModeRefusal).
    unbound::ModeRules const mode_rules = unbound::modeRulesFromConfig(config);
    if (mode_rules.kind == unbound::ModeKind::k_slice_wars) {
        if (auto const err = unbound::sliceWarsLayoutError(map)) {
            std::printf("slice_wars needs a slice-wars map: %s\n", err->c_str());
            return 1;
        }
    }
    if (auto const refusal = unbound::flagModeRefusal(
            mode_rules, config.game_mode, map.flag_modes,
            unbound::stemOfMapPath(unbound::mapFilePath(config.map_path)))) {
        std::printf("%s\n", refusal->c_str());
        return 1;
    }

    unbound::app::NetConfig const args =
        unbound::app::parseNetConfig(argc, argv, static_cast<std::uint16_t>(config.net_port));
    unbound::MovementConstraint const session_constraint =
        config.server_clamp == "y0" ? unbound::clampedTo(unbound::Slice{}) : unbound::freeHeading();

    unbound::replay::Settings const replay_settings{
        unbound::replay::parseFidelity(config.replay_fidelity)
            .value_or(unbound::replay::Fidelity::k_low),
        config.record_replays, false, unbound::platform::resolveRuntimePath("replays")};
    unbound::platform::installStopHandlers();
    return unbound::runDedicatedServer(
        &map,
        unbound::ServeSettings{config.server_name, unbound::mapFilePath(config.map_path),
                               config.max_players,
                               unbound::sliceViewAllowedByClamp(config.server_clamp),
                               replay_settings, config.admin_password},
        args.port, session_constraint, mode_rules, config.ctf_overtime_min, config.respawn_delay_s,
        config.spawn_reservation_distance_m, config.bots, config.bot_team, config.upnp,
        unbound::ServeProfile{args.profile_out, args.profile_seconds,
                              unbound::app::commandLineText("unbound-server", argc, argv)});
}
