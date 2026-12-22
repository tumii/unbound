/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hot_reload.hpp"

#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/config_section.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/shell/hud_state.hpp"

namespace unbound::shell {

namespace {

/// \brief Logs one line per HUD layout parse error.
void logHudLayoutErrors(std::vector<render::HudParseError> const& errors) {
    for (render::HudParseError const& error : errors) {
        std::printf("[hud] line %zu: %s\n", error.line_index + 1, error.message.c_str());
    }
}

/// \brief Logs one line per crosshair file parse error.
void logCrosshairErrors(std::vector<render::HudParseError> const& errors) {
    for (render::HudParseError const& error : errors) {
        std::printf("[crosshair] line %zu: %s\n", error.line_index + 1, error.message.c_str());
    }
}

/// \brief Reads and parses the crosshair file at `path`, logging every rejected line; an
///   unreadable file logs once and gives an empty set.
render::CrosshairSet loadCrosshairSet(std::string const& path) {
    std::ifstream file(path);
    if (!file) {
        std::printf("[crosshair] cannot read %s\n", path.c_str());
        return {};
    }
    std::ostringstream text;
    text << file.rdbuf();
    render::CrosshairSet set = render::parseCrosshairFile(text.str());
    logCrosshairErrors(set.errors);
    return set;
}

/// \brief The modification stamp of `path`, or a default stamp when it cannot be stat'ed.
std::filesystem::file_time_type stampOrDefault(std::string const& path) {
    std::error_code ec;
    std::filesystem::file_time_type const stamp = std::filesystem::last_write_time(path, ec);
    return ec ? std::filesystem::file_time_type{} : stamp;
}

/// \brief Points the crosshair watch at the file `name` gives, loads it and records its stamp.
void retargetCrosshair(HotReloadState& state, std::string name, std::string const& config_dir) {
    state.crosshair_name = std::move(name);
    state.crosshair_path = config_dir + "/" + crosshairFileName(state.crosshair_name);
    state.crosshair_set = loadCrosshairSet(state.crosshair_path);
    state.crosshair_file_last_write = stampOrDefault(state.crosshair_path);
}

/// \brief The poll half of `updateHotReload`: the hud domain re-read on a changed stamp, and
///   the crosshair set reloaded on a changed stamp.
std::optional<GameConfig> pollFiles(HotReloadState& state, std::string const& config_dir) {
    std::optional<GameConfig> hud_domain;
    std::string const current_hud_file_path = activeHudFilePath(config_dir);
    if (current_hud_file_path != state.hud_file_path) {
        state.hud_file_path = current_hud_file_path;
        state.hud_file_last_write = {};
    }
    std::error_code ec;
    std::filesystem::file_time_type const write_time =
        std::filesystem::last_write_time(state.hud_file_path, ec);
    if (!ec && write_time != state.hud_file_last_write) {
        state.hud_file_last_write = write_time;
        std::ifstream file(state.hud_file_path);
        std::ostringstream text;
        if (file) text << file.rdbuf();
        hud_domain = parseGameConfigDomain(ConfigSection::k_hud, text.str(), GameConfig{}).config;
    }
    std::filesystem::file_time_type const crosshair_write_time =
        std::filesystem::last_write_time(state.crosshair_path, ec);
    if (!ec && crosshair_write_time != state.crosshair_file_last_write) {
        state.crosshair_file_last_write = crosshair_write_time;
        state.crosshair_set = loadCrosshairSet(state.crosshair_path);
    }
    return hud_domain;
}

/// \brief The per-call half of `updateHotReload`: re-parses whichever layout's lines changed and
///   raises `layouts_generation` by one when any did.
/// \return Whether the spectator layout was re-parsed.
bool reparseLayouts(HotReloadState& state, GameConfig const& config,
                    std::string const& config_dir) {
    bool spectator_changed = false;
    bool player_changed = false;
    std::array<std::string, 64> const current_spectator_lines =
        app::spectatorHudLinesFromConfig(config);
    if (current_spectator_lines != state.last_spectator_hud_lines) {
        state.last_spectator_hud_lines = current_spectator_lines;
        render::HudLayout parsed = render::parseHudLayout(state.last_spectator_hud_lines);
        logHudLayoutErrors(parsed.errors);
        state.spectator_hud_layout = std::move(parsed);
        state.teamless_spectator_hud_layout =
            render::teamlessSpectatorLayout(state.spectator_hud_layout);
        spectator_changed = true;
    }
    std::array<std::string, 64> const current_hud_lines = app::hudLinesFromConfig(config);
    if (current_hud_lines != state.last_hud_lines) {
        player_changed = true;
        state.last_hud_lines = current_hud_lines;
        state.hud_layout = render::parseHudLayout(state.last_hud_lines);
        logHudLayoutErrors(state.hud_layout.errors);
        std::string current_crosshair_name = app::crosshairNameFromLayout(state.hud_layout);
        if (current_crosshair_name != state.crosshair_name) {
            retargetCrosshair(state, std::move(current_crosshair_name), config_dir);
        }
    }
    if (spectator_changed || player_changed) ++state.layouts_generation;
    return spectator_changed;
}

}  // namespace

std::string activeHudFilePath(std::string const& config_dir) {
    std::map<ConfigSection, std::string> const active = readActiveSelection(config_dir);
    auto const it = active.find(ConfigSection::k_hud);
    std::string const name = it != active.end() ? it->second : std::string("default");
    return config_dir + "/" + domainFileName(name, ConfigSection::k_hud);
}

void copyHudDomainFields(GameConfig const& src, GameConfig* dst) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section != ConfigSection::k_hud) continue;
        if (auto const* string_field = std::get_if<StringField>(&field.spec)) {
            dst->*string_field->member = src.*string_field->member;
        }
    }
}

HotReloadState makeHotReloadState(GameConfig const& config, std::string const& config_dir,
                                  std::int64_t now_ns) {
    HotReloadState state;
    state.last_hud_lines = app::hudLinesFromConfig(config);
    state.hud_layout = render::parseHudLayout(state.last_hud_lines);
    logHudLayoutErrors(state.hud_layout.errors);
    state.last_spectator_hud_lines = app::spectatorHudLinesFromConfig(config);
    state.spectator_hud_layout = render::parseHudLayout(state.last_spectator_hud_lines);
    logHudLayoutErrors(state.spectator_hud_layout.errors);
    state.teamless_spectator_hud_layout =
        render::teamlessSpectatorLayout(state.spectator_hud_layout);
    retargetCrosshair(state, app::crosshairNameFromLayout(state.hud_layout), config_dir);
    state.hud_file_path = activeHudFilePath(config_dir);
    state.hud_file_last_write = stampOrDefault(state.hud_file_path);
    state.last_hud_poll_ns = now_ns;
    ++state.layouts_generation;
    return state;
}

HotReloadOutput updateHotReload(HotReloadState& state, std::int64_t now_ns,
                                GameConfig const& config, std::string const& config_dir) {
    HotReloadOutput out;
    if (now_ns - state.last_hud_poll_ns >= k_hud_poll_interval_ns) {
        state.last_hud_poll_ns = now_ns;
        out.hud_domain = pollFiles(state, config_dir);
    }
    if (out.hud_domain.has_value()) {
        GameConfig merged = config;
        copyHudDomainFields(*out.hud_domain, &merged);
        out.spectator_layout_changed = reparseLayouts(state, merged, config_dir);
    } else {
        out.spectator_layout_changed = reparseLayouts(state, config, config_dir);
    }
    return out;
}

}  // namespace unbound::shell
