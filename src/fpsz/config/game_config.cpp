#include "src/fpsz/config/game_config.hpp"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace fpsz {

namespace {

std::string trim(std::string const& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) --end;
    return s.substr(begin, end - begin);
}

void warn(std::vector<std::string>* warnings, std::string message) {
    if (warnings != nullptr) warnings->push_back(std::move(message));
}

bool parseInt(std::string const& value, int min, int max, int* out) {
    try {
        std::size_t consumed = 0;
        int const parsed = std::stoi(value, &consumed);
        if (consumed != value.size() || parsed < min || parsed > max) return false;
        *out = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseDouble(std::string const& value, double min, double max, double* out) {
    try {
        std::size_t consumed = 0;
        double const parsed = std::stod(value, &consumed);
        if (consumed != value.size() || parsed < min || parsed > max) return false;
        *out = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

// "#RRGGBB" -> three 0-255 channels.
bool parseColor(std::string const& value, int* r, int* g, int* b) {
    if (value.size() != 7 || value[0] != '#') return false;
    int channels[3];
    for (int c = 0; c < 3; ++c) {
        int v = 0;
        for (int i = 0; i < 2; ++i) {
            char const ch = value[1 + c * 2 + i];
            int digit = 0;
            if (ch >= '0' && ch <= '9') {
                digit = ch - '0';
            } else if (ch >= 'a' && ch <= 'f') {
                digit = 10 + (ch - 'a');
            } else if (ch >= 'A' && ch <= 'F') {
                digit = 10 + (ch - 'A');
            } else {
                return false;
            }
            v = v * 16 + digit;
        }
        channels[c] = v;
    }
    *r = channels[0];
    *g = channels[1];
    *b = channels[2];
    return true;
}

// "Name" or "Name, Name" (scancode names may contain spaces, hence commas).
GameConfig::Binding parseBinding(std::string const& value) {
    GameConfig::Binding binding;
    std::size_t const comma = value.find(',');
    if (comma == std::string::npos) {
        binding.primary = trim(value);
    } else {
        binding.primary = trim(value.substr(0, comma));
        binding.secondary = trim(value.substr(comma + 1));
    }
    return binding;
}

std::string bindingToText(GameConfig::Binding const& binding) {
    if (binding.secondary.empty()) return binding.primary;
    return binding.primary + ", " + binding.secondary;
}

}  // namespace

GameConfig parseGameConfig(std::string const& text, std::vector<std::string>* warnings) {
    GameConfig config;
    std::istringstream stream(text);
    std::string line;
    int line_number = 0;
    while (std::getline(stream, line)) {
        ++line_number;
        std::string const stripped = trim(line);
        if (stripped.empty() || stripped[0] == '#') continue;
        std::size_t const eq = stripped.find('=');
        if (eq == std::string::npos) {
            warn(warnings, "config line " + std::to_string(line_number) + ": no '=' -- ignored");
            continue;
        }
        std::string const key = trim(stripped.substr(0, eq));
        std::string const value = trim(stripped.substr(eq + 1));
        bool ok = true;
        if (key == "window_width") {
            ok = parseInt(value, 320, 16384, &config.window_width);
        } else if (key == "window_height") {
            ok = parseInt(value, 240, 16384, &config.window_height);
        } else if (key == "max_render_fps") {
            ok = parseDouble(value, 10.0, 1000.0, &config.max_render_fps);
        } else if (key == "render_mode") {
            if (value == "2d" || value == "3d") {
                config.render_mode = value;
            } else {
                ok = false;
            }
        } else if (key == "view_mode") {
            if (value == "side" || value == "third" || value == "first") {
                config.view_mode = value;
            } else {
                ok = false;
            }
        } else if (key == "player_name") {
            config.player_name = value;
        } else if (key == "player_color") {
            ok = parseColor(value, &config.player_color_r, &config.player_color_g,
                            &config.player_color_b);
        } else if (key == "effect_color") {
            ok = parseColor(value, &config.effect_color_r, &config.effect_color_g,
                            &config.effect_color_b);
        } else if (key == "map_path") {
            config.map_path = value;
        } else if (key == "net_port") {
            ok = parseInt(value, 1, 65535, &config.net_port);
        } else if (key == "server_name") {
            config.server_name = value;
        } else if (key == "max_players") {
            ok = parseInt(value, 1, 64, &config.max_players);
        } else if (key == "server_clamp") {
            if (value == "none" || value == "y0") {
                config.server_clamp = value;
            } else {
                ok = false;
            }
        } else if (key == "bind_move_left") {
            config.bind_move_left = parseBinding(value);
        } else if (key == "bind_move_right") {
            config.bind_move_right = parseBinding(value);
        } else if (key == "bind_move_forward") {
            config.bind_move_forward = parseBinding(value);
        } else if (key == "bind_move_back") {
            config.bind_move_back = parseBinding(value);
        } else if (key == "bind_jump") {
            config.bind_jump = parseBinding(value);
        } else if (key == "bind_ski") {
            config.bind_ski = parseBinding(value);
        } else if (key == "bind_jet") {
            config.bind_jet = parseBinding(value);
        } else if (key == "bind_toggle_view") {
            config.bind_toggle_view = parseBinding(value);
        } else if (key == "bind_toggle_slice_view") {
            config.bind_toggle_slice_view = parseBinding(value);
        } else if (key == "bind_weapon_1") {
            config.bind_weapon_1 = parseBinding(value);
        } else if (key == "bind_weapon_2") {
            config.bind_weapon_2 = parseBinding(value);
        } else if (key == "bind_weapon_3") {
            config.bind_weapon_3 = parseBinding(value);
        } else if (key == "bind_weapon_4") {
            config.bind_weapon_4 = parseBinding(value);
        } else if (key == "bind_weapon_5") {
            config.bind_weapon_5 = parseBinding(value);
        } else {
            warn(warnings, "config: unknown key '" + key + "' -- ignored");
            continue;
        }
        if (!ok) {
            warn(warnings,
                 "config: bad value for '" + key + "' ('" + value + "') -- keeping the default");
        }
    }
    return config;
}

std::string serializeGameConfig(GameConfig const& config) {
    std::ostringstream out;
    char color[8];
    std::snprintf(color, sizeof(color), "#%02X%02X%02X", config.player_color_r,
                  config.player_color_g, config.player_color_b);
    char effect_color[8];
    std::snprintf(effect_color, sizeof(effect_color), "#%02X%02X%02X", config.effect_color_r,
                  config.effect_color_g, config.effect_color_b);
    out << "# fpsz configuration -- edited by hand or (later) via the browser config UI.\n"
        << "# Key bindings are SDL scancode names; two per action, comma-separated.\n"
        << "\n"
        << "window_width = " << config.window_width << "\n"
        << "window_height = " << config.window_height << "\n"
        << "max_render_fps = " << config.max_render_fps << "\n"
        << "render_mode = " << config.render_mode << "\n"
        << "view_mode = " << config.view_mode << "\n"
        << "\n"
        << "player_name = " << config.player_name << "\n"
        << "player_color = " << color << "\n"
        << "effect_color = " << effect_color << "\n"
        << "\n"
        << "map_path = " << config.map_path << "\n"
        << "net_port = " << config.net_port << "\n"
        << "server_name = " << config.server_name << "\n"
        << "max_players = " << config.max_players << "\n"
        << "server_clamp = " << config.server_clamp << "\n"
        << "\n"
        << "bind_move_left = " << bindingToText(config.bind_move_left) << "\n"
        << "bind_move_right = " << bindingToText(config.bind_move_right) << "\n"
        << "bind_move_forward = " << bindingToText(config.bind_move_forward) << "\n"
        << "bind_move_back = " << bindingToText(config.bind_move_back) << "\n"
        << "bind_jump = " << bindingToText(config.bind_jump) << "\n"
        << "bind_ski = " << bindingToText(config.bind_ski) << "\n"
        << "bind_jet = " << bindingToText(config.bind_jet) << "\n"
        << "bind_toggle_view = " << bindingToText(config.bind_toggle_view) << "\n"
        << "bind_toggle_slice_view = " << bindingToText(config.bind_toggle_slice_view) << "\n"
        << "bind_weapon_1 = " << bindingToText(config.bind_weapon_1) << "\n"
        << "bind_weapon_2 = " << bindingToText(config.bind_weapon_2) << "\n"
        << "bind_weapon_3 = " << bindingToText(config.bind_weapon_3) << "\n"
        << "bind_weapon_4 = " << bindingToText(config.bind_weapon_4) << "\n"
        << "bind_weapon_5 = " << bindingToText(config.bind_weapon_5) << "\n";
    return out.str();
}

GameConfig loadGameConfig(std::string const& path, std::vector<std::string>* warnings) {
    std::ifstream file(path);
    if (!file) {
        warn(warnings, "config: '" + path + "' not found -- using defaults");
        return GameConfig{};
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    return parseGameConfig(contents.str(), warnings);
}

}  // namespace fpsz
