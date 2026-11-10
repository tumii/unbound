#include "src/unbound/render/hud_layout.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <optional>
#include <sstream>
#include <variant>

#include "src/unbound/render/hud_row_geometry.hpp"

namespace unbound::render {

namespace {

struct HudToken {
    std::string key;
    std::string value;
};

std::string_view ltrim(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])) != 0) ++i;
    return s.substr(i);
}

// Splits `line` into `key=value` tokens; a value starting with `"` runs to the next `"`
// (space-preserving), otherwise to the next space. Returns std::nullopt and fills `error` on any
// malformed token (no `=` before the next space) or an unterminated quote.
std::optional<std::vector<HudToken>> tokenizeHudLine(std::string_view line, std::string* error) {
    std::vector<HudToken> tokens;
    std::string_view rest = line;
    while (true) {
        rest = ltrim(rest);
        if (rest.empty()) break;
        std::size_t const eq = rest.find('=');
        std::size_t const first_space = rest.find(' ');
        if (eq == std::string_view::npos ||
            (first_space != std::string_view::npos && first_space < eq)) {
            std::size_t const end =
                first_space == std::string_view::npos ? rest.size() : first_space;
            *error = "malformed token near '" + std::string(rest.substr(0, end)) + "'";
            return std::nullopt;
        }
        std::string key(rest.substr(0, eq));
        rest = rest.substr(eq + 1);
        std::string value;
        if (!rest.empty() && rest.front() == '"') {
            rest = rest.substr(1);
            std::size_t const close = rest.find('"');
            if (close == std::string_view::npos) {
                *error = "unterminated quote for key '" + key + "'";
                return std::nullopt;
            }
            value = std::string(rest.substr(0, close));
            rest = rest.substr(close + 1);
        } else {
            std::size_t const next_space = rest.find(' ');
            std::size_t const end = next_space == std::string_view::npos ? rest.size() : next_space;
            value = std::string(rest.substr(0, end));
            rest =
                next_space == std::string_view::npos ? std::string_view{} : rest.substr(next_space);
        }
        tokens.push_back(HudToken{std::move(key), std::move(value)});
    }
    return tokens;
}

bool parseFloatValue(std::string const& s, float* out) {
    if (s.empty()) return false;
    try {
        std::size_t consumed = 0;
        float const v = std::stof(s, &consumed);
        if (consumed != s.size()) return false;
        *out = v;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseTwoFloats(std::string const& s, float* a, float* b) {
    std::size_t const comma = s.find(',');
    if (comma == std::string::npos) return false;
    std::string const first = s.substr(0, comma);
    std::string const rest = s.substr(comma + 1);
    if (rest.find(',') != std::string::npos) return false;
    return parseFloatValue(first, a) && parseFloatValue(rest, b);
}

bool hexNibble(char c, int* out) {
    if (c >= '0' && c <= '9') {
        *out = c - '0';
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        *out = c - 'a' + 10;
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        *out = c - 'A' + 10;
        return true;
    }
    return false;
}

bool parseColorValue(std::string const& s, HudColor* out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return false;
    auto const byte = [&](std::size_t i, std::uint8_t* v) {
        int hi = 0;
        int lo = 0;
        if (!hexNibble(s[i], &hi) || !hexNibble(s[i + 1], &lo)) return false;
        *v = static_cast<std::uint8_t>(hi * 16 + lo);
        return true;
    };
    HudColor c{0, 0, 0, 255};
    if (!byte(1, &c.r) || !byte(3, &c.g) || !byte(5, &c.b)) return false;
    if (s.size() == 9 && !byte(7, &c.a)) return false;
    *out = c;
    return true;
}

std::string colorToString(HudColor const& c) {
    char buf[10];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
    return std::string(buf);
}

std::string formatFloat(float v) {
    if (std::floor(v) == v && std::abs(v) < 1.0e6f)
        return std::to_string(static_cast<long long>(v));
    std::ostringstream out;
    out << v;
    return out.str();
}

std::optional<HudAnchor> anchorFromString(std::string const& s) {
    if (s == "top-left") return HudAnchor::k_top_left;
    if (s == "top") return HudAnchor::k_top;
    if (s == "top-right") return HudAnchor::k_top_right;
    if (s == "left") return HudAnchor::k_left;
    if (s == "center") return HudAnchor::k_center;
    if (s == "right") return HudAnchor::k_right;
    if (s == "bottom-left") return HudAnchor::k_bottom_left;
    if (s == "bottom") return HudAnchor::k_bottom;
    if (s == "bottom-right") return HudAnchor::k_bottom_right;
    return std::nullopt;
}

std::string_view anchorToString(HudAnchor a) {
    switch (a) {
        case HudAnchor::k_top_left:
            return "top-left";
        case HudAnchor::k_top:
            return "top";
        case HudAnchor::k_top_right:
            return "top-right";
        case HudAnchor::k_left:
            return "left";
        case HudAnchor::k_center:
            return "center";
        case HudAnchor::k_right:
            return "right";
        case HudAnchor::k_bottom_left:
            return "bottom-left";
        case HudAnchor::k_bottom:
            return "bottom";
        case HudAnchor::k_bottom_right:
            return "bottom-right";
    }
    return "top-left";
}

std::optional<HudElementType> typeFromString(std::string const& s) {
    if (s == "panel") return HudElementType::k_panel;
    if (s == "bar") return HudElementType::k_bar;
    if (s == "weapons") return HudElementType::k_weapons;
    if (s == "chat") return HudElementType::k_chat;
    if (s == "fps") return HudElementType::k_fps;
    if (s == "ping") return HudElementType::k_ping;
    if (s == "debug_vectors") return HudElementType::k_debug_vectors;
    if (s == "text") return HudElementType::k_text;
    if (s == "line") return HudElementType::k_line;
    if (s == "circle") return HudElementType::k_circle;
    if (s == "keymap") return HudElementType::k_keymap;
    if (s == "minimap") return HudElementType::k_minimap;
    if (s == "crosshair") return HudElementType::k_crosshair;
    if (s == "score") return HudElementType::k_score;
    if (s == "compass") return HudElementType::k_compass;
    if (s == "announce") return HudElementType::k_announce;
    if (s == "eventlog") return HudElementType::k_eventlog;
    if (s == "player_list") return HudElementType::k_player_list;
    if (s == "timeline") return HudElementType::k_timeline;
    if (s == "transport") return HudElementType::k_transport;
    if (s == "speed_dial") return HudElementType::k_speed_dial;
    if (s == "voice_menu") return HudElementType::k_voice_menu;
    return std::nullopt;
}

std::string_view typeToString(HudElementType t) {
    switch (t) {
        case HudElementType::k_panel:
            return "panel";
        case HudElementType::k_bar:
            return "bar";
        case HudElementType::k_weapons:
            return "weapons";
        case HudElementType::k_chat:
            return "chat";
        case HudElementType::k_fps:
            return "fps";
        case HudElementType::k_ping:
            return "ping";
        case HudElementType::k_debug_vectors:
            return "debug_vectors";
        case HudElementType::k_text:
            return "text";
        case HudElementType::k_line:
            return "line";
        case HudElementType::k_circle:
            return "circle";
        case HudElementType::k_keymap:
            return "keymap";
        case HudElementType::k_minimap:
            return "minimap";
        case HudElementType::k_crosshair:
            return "crosshair";
        case HudElementType::k_score:
            return "score";
        case HudElementType::k_compass:
            return "compass";
        case HudElementType::k_announce:
            return "announce";
        case HudElementType::k_eventlog:
            return "eventlog";
        case HudElementType::k_player_list:
            return "player_list";
        case HudElementType::k_timeline:
            return "timeline";
        case HudElementType::k_transport:
            return "transport";
        case HudElementType::k_speed_dial:
            return "speed_dial";
        case HudElementType::k_voice_menu:
            return "voice_menu";
    }
    return "text";
}

bool typeRequiresSize(HudElementType t) {
    switch (t) {
        case HudElementType::k_panel:
        case HudElementType::k_bar:
        case HudElementType::k_weapons:
        case HudElementType::k_chat:
        case HudElementType::k_voice_menu:
        case HudElementType::k_debug_vectors:
        case HudElementType::k_keymap:
        case HudElementType::k_minimap:
        case HudElementType::k_score:
        case HudElementType::k_compass:
        case HudElementType::k_eventlog:
        case HudElementType::k_player_list:
        case HudElementType::k_timeline:
        case HudElementType::k_transport:
        case HudElementType::k_speed_dial:
            return true;
        default:
            return false;
    }
}

std::optional<HudBarStat> barStatFromString(std::string const& s) {
    if (s == "health") return HudBarStat::k_health;
    if (s == "shield") return HudBarStat::k_shield;
    if (s == "energy") return HudBarStat::k_energy;
    if (s == "speed") return HudBarStat::k_speed;
    if (s == "arm") return HudBarStat::k_arm;
    return std::nullopt;
}

std::string_view barStatToString(HudBarStat s) {
    switch (s) {
        case HudBarStat::k_health:
            return "health";
        case HudBarStat::k_shield:
            return "shield";
        case HudBarStat::k_energy:
            return "energy";
        case HudBarStat::k_speed:
            return "speed";
        case HudBarStat::k_arm:
            return "arm";
    }
    return "health";
}

std::optional<HudKeySet> keySetFromString(std::string const& s) {
    if (s == "free") return HudKeySet::k_free;
    if (s == "slice") return HudKeySet::k_slice;
    if (s == "auto") return HudKeySet::k_auto;
    return std::nullopt;
}

std::string_view keySetToString(HudKeySet s) {
    switch (s) {
        case HudKeySet::k_free:
            return "free";
        case HudKeySet::k_slice:
            return "slice";
        case HudKeySet::k_auto:
            return "auto";
    }
    return "free";
}

// letters, digits, `_` or `-`, non-empty -- the shared `name=`/`file=` identifier rule.
bool isValidHudIdentifier(std::string const& s) {
    if (s.empty()) return false;
    return std::all_of(s.begin(), s.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-';
    });
}

// letters, digits, `_`, `-` or `:`, non-empty -- `group=`'s own rule (the `:` lets it double as a
// crosshair file's selector, e.g. `family:disc_launcher`).
bool isValidHudGroupValue(std::string const& s) {
    if (s.empty()) return false;
    return std::all_of(s.begin(), s.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-' || c == ':';
    });
}

/// \brief A `team=` value: a non-empty run of at most 3 decimal digits (leading zeros allowed,
///   e.g. "02") whose value is at most k_hud_max_team; nullopt otherwise (the length cap only
///   keeps std::stoi in range; any longer run is out of range anyway).
std::optional<std::uint8_t> parseHudTeam(std::string const& s) {
    if (s.empty() || s.size() > 3) return std::nullopt;
    if (!std::all_of(s.begin(), s.end(),
                     [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; })) {
        return std::nullopt;
    }
    int const value = std::stoi(s);
    if (value > k_hud_max_team) return std::nullopt;
    return static_cast<std::uint8_t>(value);
}

struct HudAnchorFraction {
    float x = 0.0f;
    float y = 0.0f;
};

HudAnchorFraction anchorFraction(HudAnchor a) {
    switch (a) {
        case HudAnchor::k_top_left:
            return {0.0f, 0.0f};
        case HudAnchor::k_top:
            return {0.5f, 0.0f};
        case HudAnchor::k_top_right:
            return {1.0f, 0.0f};
        case HudAnchor::k_left:
            return {0.0f, 0.5f};
        case HudAnchor::k_center:
            return {0.5f, 0.5f};
        case HudAnchor::k_right:
            return {1.0f, 0.5f};
        case HudAnchor::k_bottom_left:
            return {0.0f, 1.0f};
        case HudAnchor::k_bottom:
            return {0.5f, 1.0f};
        case HudAnchor::k_bottom_right:
            return {1.0f, 1.0f};
    }
    return {0.0f, 0.0f};
}

}  // namespace

std::variant<HudElement, HudParseError> parseHudElement(std::string_view line,
                                                        std::size_t line_index) {
    std::string tokenize_error;
    std::optional<std::vector<HudToken>> const tokens_opt = tokenizeHudLine(line, &tokenize_error);
    if (!tokens_opt.has_value()) return HudParseError{line_index, tokenize_error};
    std::vector<HudToken> const& tokens = *tokens_opt;
    if (tokens.empty() || tokens[0].key != "type") {
        return HudParseError{line_index, "missing required key: type"};
    }
    std::optional<HudElementType> const type_opt = typeFromString(tokens[0].value);
    if (!type_opt.has_value()) {
        return HudParseError{line_index, "unknown type: " + tokens[0].value};
    }

    HudElement e;
    e.type = *type_opt;
    bool seen_anchor = false;
    bool seen_offset = false;
    bool seen_size = false;
    bool seen_pivot = false;
    bool seen_stat = false;
    bool seen_text = false;
    bool seen_from = false;
    bool seen_to = false;
    bool seen_thickness = false;
    bool seen_radius = false;
    bool seen_border = false;
    bool seen_range = false;
    bool seen_terrain = false;
    bool seen_shots = false;
    bool seen_set = false;
    bool seen_file = false;
    bool seen_team_border = false;
    bool seen_team_bg = false;
    bool seen_team = false;

    for (std::size_t i = 1; i < tokens.size(); ++i) {
        std::string const& key = tokens[i].key;
        std::string const& value = tokens[i].value;
        if (key == "type") {
            std::optional<HudElementType> const t = typeFromString(value);
            if (!t.has_value()) return HudParseError{line_index, "unknown type: " + value};
            e.type = *t;
        } else if (key == "enabled") {
            if (value == "0") {
                e.enabled = false;
            } else if (value == "1") {
                e.enabled = true;
            } else {
                return HudParseError{line_index, "enabled must be 0 or 1"};
            }
        } else if (key == "anchor") {
            std::optional<HudAnchor> const a = anchorFromString(value);
            if (!a.has_value()) return HudParseError{line_index, "unknown anchor: " + value};
            e.anchor = *a;
            seen_anchor = true;
        } else if (key == "pivot") {
            std::optional<HudAnchor> const a = anchorFromString(value);
            if (!a.has_value()) return HudParseError{line_index, "unknown anchor: " + value};
            e.pivot = *a;
            seen_pivot = true;
        } else if (key == "offset") {
            if (!parseTwoFloats(value, &e.offset_x, &e.offset_y)) {
                return HudParseError{line_index, "offset must be two comma-separated numbers"};
            }
            seen_offset = true;
        } else if (key == "size") {
            if (!parseTwoFloats(value, &e.width, &e.height)) {
                return HudParseError{line_index, "size must be two comma-separated numbers"};
            }
            seen_size = true;
        } else if (key == "color") {
            if (!parseColorValue(value, &e.color)) {
                return HudParseError{line_index, "color must be #RRGGBB or #RRGGBBAA"};
            }
        } else if (key == "bg") {
            if (!parseColorValue(value, &e.bg)) {
                return HudParseError{line_index, "bg must be #RRGGBB or #RRGGBBAA"};
            }
        } else if (key == "fill") {
            if (!parseColorValue(value, &e.fill)) {
                return HudParseError{line_index, "fill must be #RRGGBB or #RRGGBBAA"};
            }
        } else if (key == "border") {
            if (!parseFloatValue(value, &e.border_px)) {
                return HudParseError{line_index, "border must be a number"};
            }
            seen_border = true;
        } else if (key == "font") {
            if (!parseFloatValue(value, &e.font_px)) {
                return HudParseError{line_index, "font must be a number"};
            }
        } else if (key == "orientation") {
            if (value == "h") {
                e.horizontal = true;
            } else if (value == "v") {
                e.horizontal = false;
            } else {
                return HudParseError{line_index, "orientation must be h or v"};
            }
        } else if (key == "label") {
            if (value == "0") {
                e.label = false;
            } else if (value == "1") {
                e.label = true;
            } else {
                return HudParseError{line_index, "label must be 0 or 1"};
            }
        } else if (key == "box") {
            if (value == "0") {
                e.box = false;
            } else if (value == "1") {
                e.box = true;
            } else {
                return HudParseError{line_index, "box must be 0 or 1"};
            }
        } else if (key == "keys") {
            if (value == "0") {
                e.keys = false;
            } else if (value == "1") {
                e.keys = true;
            } else {
                return HudParseError{line_index, "keys must be 0 or 1"};
            }
        } else if (key == "text") {
            e.text = value;
            seen_text = true;
        } else if (key == "stat") {
            std::optional<HudBarStat> const stat = barStatFromString(value);
            if (!stat.has_value()) {
                return HudParseError{line_index,
                                     "stat must be health, shield, energy, speed or arm"};
            }
            e.stat = *stat;
            seen_stat = true;
        } else if (key == "name") {
            if (!isValidHudIdentifier(value)) {
                return HudParseError{line_index, "name must be letters, digits, _ or -"};
            }
            e.name = value;
        } else if (key == "group") {
            if (!isValidHudGroupValue(value)) {
                return HudParseError{line_index, "group must be letters, digits, _, - or :"};
            }
            e.group = value;
        } else if (key == "file") {
            if (!isValidHudIdentifier(value)) {
                return HudParseError{line_index, "file must be letters, digits, _ or -"};
            }
            e.file = value;
            seen_file = true;
        } else if (key == "from") {
            if (!parseTwoFloats(value, &e.from_x, &e.from_y)) {
                return HudParseError{line_index, "from must be two comma-separated numbers"};
            }
            seen_from = true;
        } else if (key == "to") {
            if (!parseTwoFloats(value, &e.to_x, &e.to_y)) {
                return HudParseError{line_index, "to must be two comma-separated numbers"};
            }
            seen_to = true;
        } else if (key == "thickness") {
            if (!parseFloatValue(value, &e.thickness_px)) {
                return HudParseError{line_index, "thickness must be a number"};
            }
            seen_thickness = true;
        } else if (key == "radius") {
            if (!parseFloatValue(value, &e.radius_px)) {
                return HudParseError{line_index, "radius must be a number"};
            }
            seen_radius = true;
        } else if (key == "range") {
            if (!parseFloatValue(value, &e.range_m) || e.range_m < 0.0f) {
                return HudParseError{line_index, "range must be a number >= 0"};
            }
            seen_range = true;
        } else if (key == "terrain") {
            if (value == "0") {
                e.terrain = false;
            } else if (value == "1") {
                e.terrain = true;
            } else {
                return HudParseError{line_index, "terrain must be 0 or 1"};
            }
            seen_terrain = true;
        } else if (key == "shots") {
            if (value == "0") {
                e.shots = false;
            } else if (value == "1") {
                e.shots = true;
            } else {
                return HudParseError{line_index, "shots must be 0 or 1"};
            }
            seen_shots = true;
        } else if (key == "set") {
            std::optional<HudKeySet> const keyset = keySetFromString(value);
            if (!keyset.has_value()) {
                return HudParseError{line_index, "set must be free, slice or auto"};
            }
            e.keyset = *keyset;
            seen_set = true;
        } else if (key == "team_border") {
            if (value == "0") {
                e.team_border = false;
            } else if (value == "1") {
                e.team_border = true;
            } else {
                return HudParseError{line_index, "team_border must be 0 or 1"};
            }
            seen_team_border = true;
        } else if (key == "team_bg") {
            if (value == "0") {
                e.team_bg = false;
            } else if (value == "1") {
                e.team_bg = true;
            } else {
                return HudParseError{line_index, "team_bg must be 0 or 1"};
            }
            seen_team_bg = true;
        } else if (key == "team") {
            std::optional<std::uint8_t> const team = parseHudTeam(value);
            if (!team.has_value()) {
                return HudParseError{line_index,
                                     "team must be 0.." + std::to_string(k_hud_max_team)};
            }
            e.team = *team;
            seen_team = true;
        } else {
            return HudParseError{line_index, "unknown key: " + key};
        }
    }

    if (!seen_pivot) e.pivot = e.anchor;
    if (!seen_anchor) return HudParseError{line_index, "missing required key: anchor"};
    if (!seen_offset) return HudParseError{line_index, "missing required key: offset"};
    if (typeRequiresSize(e.type) && !seen_size) {
        return HudParseError{line_index, "missing required key: size"};
    }
    if (e.type == HudElementType::k_bar && !seen_stat) {
        return HudParseError{line_index, "missing required key: stat"};
    }
    if (e.type == HudElementType::k_text && !seen_text) {
        return HudParseError{line_index, "missing required key: text"};
    }
    if (e.type == HudElementType::k_line) {
        if (!seen_from) return HudParseError{line_index, "missing required key: from"};
        if (!seen_to) return HudParseError{line_index, "missing required key: to"};
        if (!seen_thickness) return HudParseError{line_index, "missing required key: thickness"};
    }
    if (e.type == HudElementType::k_circle) {
        if (!seen_radius) return HudParseError{line_index, "missing required key: radius"};
        if (!seen_border) return HudParseError{line_index, "missing required key: border"};
    }
    if (e.type != HudElementType::k_minimap) {
        if (seen_range) return HudParseError{line_index, "unknown key: range"};
        if (seen_terrain) return HudParseError{line_index, "unknown key: terrain"};
        if (seen_shots) return HudParseError{line_index, "unknown key: shots"};
    }
    if (e.type != HudElementType::k_keymap) {
        if (seen_set) return HudParseError{line_index, "unknown key: set"};
    }
    if (e.type == HudElementType::k_crosshair) {
        if (!seen_file) return HudParseError{line_index, "missing required key: file"};
        if (seen_size) return HudParseError{line_index, "unknown key: size"};
    } else if (seen_file) {
        return HudParseError{line_index, "unknown key: file"};
    }
    if (e.type == HudElementType::k_announce && seen_size) {
        return HudParseError{line_index, "unknown key: size"};
    }
    bool const team_border_allowed =
        e.type == HudElementType::k_panel || e.type == HudElementType::k_minimap ||
        e.type == HudElementType::k_score || e.type == HudElementType::k_compass ||
        e.type == HudElementType::k_player_list;
    if (!team_border_allowed && seen_team_border) {
        return HudParseError{line_index, "unknown key: team_border"};
    }
    if (!team_border_allowed && seen_team_bg) {
        return HudParseError{line_index, "unknown key: team_bg"};
    }
    if (e.type == HudElementType::k_player_list) {
        if (!seen_team) return HudParseError{line_index, "missing required key: team"};
    } else if (seen_team) {
        return HudParseError{line_index, "unknown key: team"};
    }
    return e;
}

std::string serializeHudElement(HudElement const& e) {
    std::ostringstream out;
    out << "type=" << typeToString(e.type);
    if (!e.name.empty()) out << " name=" << e.name;
    if (!e.group.empty()) out << " group=" << e.group;
    if (!e.enabled) out << " enabled=0";
    out << " anchor=" << anchorToString(e.anchor);
    if (e.pivot != e.anchor) out << " pivot=" << anchorToString(e.pivot);
    out << " offset=" << formatFloat(e.offset_x) << "," << formatFloat(e.offset_y);
    if (typeRequiresSize(e.type) || e.width != 0.0f || e.height != 0.0f) {
        out << " size=" << formatFloat(e.width) << "," << formatFloat(e.height);
    }
    if (e.type == HudElementType::k_player_list) out << " team=" << static_cast<int>(e.team);
    if (e.color != HudColor{255, 255, 255, 255}) out << " color=" << colorToString(e.color);
    if (e.bg != HudColor{0, 0, 0, 0}) out << " bg=" << colorToString(e.bg);
    if (e.fill != HudColor{0, 0, 0, 0}) out << " fill=" << colorToString(e.fill);
    if (e.type == HudElementType::k_crosshair) out << " file=" << e.file;
    if (e.border_px != 0.0f || e.type == HudElementType::k_circle) {
        out << " border=" << formatFloat(e.border_px);
    }
    if (e.team_border) out << " team_border=1";
    if (e.team_bg) out << " team_bg=1";
    if (e.font_px != 16.0f) out << " font=" << formatFloat(e.font_px);
    if (e.type == HudElementType::k_line || e.from_x != 0.0f || e.from_y != 0.0f) {
        out << " from=" << formatFloat(e.from_x) << "," << formatFloat(e.from_y);
    }
    if (e.type == HudElementType::k_line || e.to_x != 0.0f || e.to_y != 0.0f) {
        out << " to=" << formatFloat(e.to_x) << "," << formatFloat(e.to_y);
    }
    if (!e.horizontal) out << " orientation=v";
    if (!e.label) out << " label=0";
    if (!e.box) out << " box=0";
    if (!e.keys) out << " keys=0";
    if (e.keyset != HudKeySet::k_free) out << " set=" << keySetToString(e.keyset);
    if (e.range_m != 0.0f) out << " range=" << formatFloat(e.range_m);
    if (!e.terrain) out << " terrain=0";
    if (!e.shots) out << " shots=0";
    if (e.type == HudElementType::k_text || !e.text.empty()) out << " text=\"" << e.text << "\"";
    if (e.type == HudElementType::k_bar) out << " stat=" << barStatToString(e.stat);
    if (e.type == HudElementType::k_line || e.thickness_px != 1.0f) {
        out << " thickness=" << formatFloat(e.thickness_px);
    }
    if (e.type == HudElementType::k_circle || e.radius_px != 0.0f) {
        out << " radius=" << formatFloat(e.radius_px);
    }
    return out.str();
}

HudLayout parseHudLayout(std::array<std::string, 64> const& lines) {
    HudLayout layout;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (ltrim(lines[i]).empty()) continue;
        std::variant<HudElement, HudParseError> result = parseHudElement(lines[i], i);
        if (std::holds_alternative<HudElement>(result)) {
            layout.elements.push_back(std::get<HudElement>(std::move(result)));
        } else {
            layout.errors.push_back(std::get<HudParseError>(std::move(result)));
        }
    }
    return layout;
}

HudPoint crosshairCentre(HudRect const& rect, std::optional<HudPoint> anchor_override) {
    return anchor_override.value_or(HudPoint{.x = rect.x, .y = rect.y});
}

bool hasEnabledCrosshair(HudLayout const& layout) {
    return std::ranges::any_of(layout.elements, [](HudElement const& e) {
        return e.enabled && e.type == HudElementType::k_crosshair;
    });
}

HudRect resolveHudRect(HudElement const& e, float viewport_w, float viewport_h, float content_w,
                       float content_h) {
    bool const has_explicit_size = e.width > 0.0f && e.height > 0.0f;
    float const w = has_explicit_size ? e.width : content_w;
    float const h = has_explicit_size ? e.height : content_h;
    HudAnchorFraction const anchor_frac = anchorFraction(e.anchor);
    float const anchor_x = anchor_frac.x * viewport_w + e.offset_x;
    float const anchor_y = anchor_frac.y * viewport_h + e.offset_y;
    HudAnchorFraction const pivot_frac = anchorFraction(e.pivot);
    return HudRect{anchor_x - pivot_frac.x * w, anchor_y - pivot_frac.y * h, w, h};
}

float followAnnouncementCentreY(HudLayout const& layout, float viewport_w, float viewport_h) {
    float score_bottom = 0.0f;
    for (HudElement const& e : layout.elements) {
        if (!e.enabled || e.type != HudElementType::k_score) continue;
        HudRect const rect = resolveHudRect(e, viewport_w, viewport_h, 0.0f, 0.0f);
        score_bottom = rect.y + rect.h;
        break;
    }
    return ((viewport_h * 0.5f) + score_bottom) * 0.5f;
}

HudRect eventLogPlateRect(HudRect const& rect, std::span<float const> line_widths, float font_px) {
    if (line_widths.empty()) return HudRect{rect.x + rect.w, rect.y, 0.0f, 0.0f};
    float const widest = *std::ranges::max_element(line_widths);
    float const w = std::min(rect.w, widest + (2.0f * k_event_log_plate_pad_x_px));
    float const h = std::min(
        rect.h, static_cast<float>(line_widths.size()) * (font_px + k_event_log_line_gap_px));
    return HudRect{rect.x + rect.w - w, rect.y, w, h};
}

namespace {

constexpr float k_hud_fit_gap_px = 16.0f;
constexpr float k_hud_fit_min_length_px = 32.0f;

struct FitCandidate {
    std::size_t line_index = 0;
    HudElement element;
};

/// \brief Index of the first candidate whose name is `name`; nullopt when none is.
std::optional<std::size_t> findNamed(std::vector<FitCandidate> const& candidates,
                                     std::string_view name) {
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (candidates[i].element.name == name) return i;
    }
    return std::nullopt;
}

struct HudAnchorPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// \brief `e`'s anchor screen reference plus its offset: the point its pivot is placed on.
HudAnchorPoint anchorPoint(HudElement const& e, float viewport_w, float viewport_h) {
    HudAnchorFraction const frac = anchorFraction(e.anchor);
    return {(frac.x * viewport_w) + e.offset_x, (frac.y * viewport_h) + e.offset_y};
}

/// \brief "<name>: no room at <w>x<h>" with the viewport rounded to integers.
std::string noRoomWarning(std::string const& name, float viewport_w, float viewport_h) {
    return name + ": no room at " + std::to_string(std::lround(viewport_w)) + "x" +
           std::to_string(std::lround(viewport_h));
}

}  // namespace

HudRect weaponsBackdropRect(HudRect const& rect, std::size_t row_count) {
    if (row_count == 0) return HudRect{rect.x, rect.y + rect.h, rect.w, 0.0f};
    float const h = (static_cast<float>(row_count) * k_hud_row_pitch_px) +
                    (2.0f * k_hud_row_backdrop_margin_px);
    return HudRect{rect.x, rect.y + rect.h - h, rect.w, h};
}

HudFit fitHudLines(std::array<std::string, 64> const& lines, float viewport_w, float viewport_h) {
    HudFit fit{.lines = lines, .warnings = {}};
    std::vector<FitCandidate> candidates;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (ltrim(lines[i]).empty()) continue;
        std::variant<HudElement, HudParseError> parsed = parseHudElement(lines[i], i);
        if (!std::holds_alternative<HudElement>(parsed)) continue;
        HudElement element = std::get<HudElement>(std::move(parsed));
        if (!element.enabled) continue;
        candidates.push_back({.line_index = i, .element = std::move(element)});
    }
    std::vector<FitCandidate> const input = candidates;
    auto const rect_of = [&](HudElement const& e) {
        return resolveHudRect(e, viewport_w, viewport_h, 0.0f, 0.0f);
    };
    auto const is_weapons_backdrop = [&](HudElement const& e) {
        if (e.type != HudElementType::k_panel || e.group.empty()) return false;
        return std::ranges::any_of(input, [&](FitCandidate const& c) {
            return c.element.type == HudElementType::k_weapons && c.element.group == e.group;
        });
    };
    auto const edge_rect_of = [&](HudElement const& e) {
        HudRect r = rect_of(e);
        if (!is_weapons_backdrop(e)) return r;
        float const full_h = (static_cast<float>(k_hud_weapons_max_rows) * k_hud_row_pitch_px) +
                             (2.0f * k_hud_row_backdrop_margin_px);
        float const h = std::max(r.h, full_h);
        return HudRect{r.x, r.y + r.h - h, r.w, h};
    };

    float status_right = 0.0f;
    float weapons_left = viewport_w;
    float groups_top = viewport_h;
    bool any_status = false;
    bool any_weapons = false;
    for (FitCandidate const& c : input) {
        HudRect const r = edge_rect_of(c.element);
        if (c.element.group == "status") {
            status_right = any_status ? std::max(status_right, r.x + r.w) : r.x + r.w;
            any_status = true;
        }
        if (c.element.group == "weapons") {
            weapons_left = any_weapons ? std::min(weapons_left, r.x) : r.x;
            any_weapons = true;
        }
        if (c.element.group == "status" || c.element.group == "weapons") {
            groups_top = std::min(groups_top, r.y);
        }
    }

    if (std::optional<std::size_t> const compass = findNamed(input, "compass")) {
        float const cx = anchorPoint(input[*compass].element, viewport_w, viewport_h).x;
        float const width =
            (2.0f * std::min(cx - status_right, weapons_left - cx)) - (2.0f * k_hud_fit_gap_px);
        if (width < k_hud_fit_min_length_px) {
            fit.warnings.push_back(noRoomWarning("compass", viewport_w, viewport_h));
        } else {
            candidates[*compass].element.width = width;
        }
    }

    std::optional<std::size_t> const speed_l = findNamed(input, "speed_l");
    std::optional<std::size_t> const speed_r = findNamed(input, "speed_r");
    if (speed_l.has_value() || speed_r.has_value()) {
        std::optional<std::size_t> const minimap = findNamed(input, "minimap");
        float const top_limit = [&] {
            if (!minimap.has_value()) return 0.0f;
            HudRect const r = edge_rect_of(input[*minimap].element);
            return r.y + r.h;
        }();
        float const cy =
            anchorPoint(input[speed_l.value_or(*speed_r)].element, viewport_w, viewport_h).y;
        // ISSUE 26-11-10-20 Speed-bar captions sit outside the 16 px fit gap
        float const height =
            (2.0f * std::min(cy - top_limit, groups_top - cy)) - (2.0f * k_hud_fit_gap_px);
        for (std::optional<std::size_t> const bar : {speed_l, speed_r}) {
            if (!bar.has_value()) continue;
            if (height < k_hud_fit_min_length_px) {
                fit.warnings.push_back(
                    noRoomWarning(input[*bar].element.name, viewport_w, viewport_h));
            } else {
                candidates[*bar].element.height = height;
            }
        }
    }

    std::optional<std::size_t> const score = findNamed(input, "score");
    auto const shrink_to = [&](std::size_t index, float width) {
        HudElement& e = candidates[index].element;
        if (width >= e.width) return;
        if (width < k_hud_fit_min_length_px) {
            fit.warnings.push_back(noRoomWarning(e.name, viewport_w, viewport_h));
            return;
        }
        e.width = width;
    };
    if (std::optional<std::size_t> const chat = findNamed(input, "chat")) {
        if (speed_l.has_value()) {
            HudRect const bar = rect_of(candidates[*speed_l].element);
            HudRect const chat_rect = rect_of(candidates[*chat].element);
            candidates[*chat].element.offset_x += (bar.x + bar.w + k_hud_fit_gap_px) - chat_rect.x;
        }
        if (score.has_value()) {
            HudRect const s = rect_of(input[*score].element);
            HudRect const chat_rect = rect_of(candidates[*chat].element);
            shrink_to(*chat, s.x - k_hud_fit_gap_px - chat_rect.x);
        }
    }
    if (std::optional<std::size_t> const log = findNamed(input, "eventlog")) {
        HudAnchor const pivot = candidates[*log].element.pivot;
        bool const top_pivot = pivot == HudAnchor::k_top_left || pivot == HudAnchor::k_top ||
                               pivot == HudAnchor::k_top_right;
        if (speed_r.has_value() && top_pivot) {
            HudRect const bar = rect_of(candidates[*speed_r].element);
            HudRect const log_rect = rect_of(candidates[*log].element);
            if (log_rect.x + log_rect.w > bar.x - k_hud_fit_gap_px) {
                float const height = bar.y - k_hud_fit_gap_px - log_rect.y;
                if (height < k_hud_fit_min_length_px) {
                    fit.warnings.push_back(noRoomWarning("eventlog", viewport_w, viewport_h));
                } else {
                    candidates[*log].element.height = height;
                }
            }
        }
        if (score.has_value()) {
            HudRect const s = rect_of(input[*score].element);
            HudRect const log_rect = rect_of(candidates[*log].element);
            shrink_to(*log, log_rect.x + log_rect.w - (s.x + s.w + k_hud_fit_gap_px));
        }
    }

    for (std::size_t i = 0; i < candidates.size(); ++i) {
        HudElement const& before = input[i].element;
        HudElement const& after = candidates[i].element;
        bool const changed = before.width != after.width || before.height != after.height ||
                             before.offset_x != after.offset_x;
        if (changed) fit.lines[candidates[i].line_index] = serializeHudElement(after);
    }
    return fit;
}

bool isCrosshairSelector(std::string_view group) {
    if (group == "default") return true;
    if (group.starts_with("kind:")) {
        return weapon::projectileTypeFromName(group.substr(5)).has_value();
    }
    if (group.starts_with("family:")) {
        std::string_view const token = group.substr(7);
        if (token.empty()) return false;
        for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
            auto const t = static_cast<weapon::WeaponType>(i);
            if (t != weapon::WeaponType::k_none && weapon::describe(t).family == token) return true;
        }
        return false;
    }
    if (group.starts_with("weapon:")) {
        std::optional<weapon::WeaponType> const t = weapon::weaponFromName(group.substr(7));
        return t.has_value() && *t != weapon::WeaponType::k_none;
    }
    return false;
}

std::vector<std::string> crosshairCandidates(std::optional<weapon::WeaponType> weapon) {
    if (!weapon.has_value() || *weapon == weapon::WeaponType::k_none) return {"default"};
    weapon::WeaponType const w = *weapon;
    std::vector<std::string> out;
    out.push_back("weapon:" + std::string(weapon::name(w)));
    out.push_back("family:" + std::string(weapon::describe(w).family));
    weapon::WeaponDescription const& spec = weapon::describe(w);
    if (spec.firing.pellets > 0) {
        weapon::ProjectileType const kind = weapon::projectile(spec.type);
        out.push_back("kind:" + std::string(weapon::name(kind)));
        if (kind == weapon::ProjectileType::k_launcher_grenade) {
            out.push_back("kind:" + std::string(weapon::name(weapon::ProjectileType::k_grenade)));
        }
    }
    out.push_back("default");
    return out;
}

namespace {

std::optional<std::string> crosshairRejectionReason(HudElement const& e) {
    if (e.type != HudElementType::k_line && e.type != HudElementType::k_circle &&
        e.type != HudElementType::k_text) {
        return std::string("crosshair lines must be type line, circle or text");
    }
    if (e.anchor != HudAnchor::k_center || e.pivot != HudAnchor::k_center) {
        return std::string("crosshair lines must use anchor=center");
    }
    if (e.group.empty()) return std::string("missing required key: group");
    if (!isCrosshairSelector(e.group)) {
        return std::string(
            "group must be default, kind:<projectile>, family:<weapon family> or "
            "weapon:<weapon>");
    }
    return std::nullopt;
}

}  // namespace

CrosshairSet parseCrosshairFile(std::string_view text) {
    CrosshairSet set;
    std::size_t line_index = 0;
    std::size_t pos = 0;
    while (true) {
        std::size_t const newline = text.find('\n', pos);
        std::string_view line =
            newline == std::string_view::npos ? text.substr(pos) : text.substr(pos, newline - pos);
        if (!line.empty() && line.back() == '\r') line = line.substr(0, line.size() - 1);
        std::string_view const trimmed = ltrim(line);
        bool const skip = trimmed.empty() || trimmed.front() == '#';
        if (!skip) {
            std::variant<HudElement, HudParseError> result = parseHudElement(line, line_index);
            if (std::holds_alternative<HudParseError>(result)) {
                set.errors.push_back(std::get<HudParseError>(std::move(result)));
            } else {
                HudElement e = std::get<HudElement>(std::move(result));
                std::optional<std::string> const reject = crosshairRejectionReason(e);
                if (reject.has_value()) {
                    set.errors.push_back(HudParseError{line_index, *reject});
                } else {
                    set.elements.push_back(std::move(e));
                }
            }
        }
        ++line_index;
        if (newline == std::string_view::npos) break;
        pos = newline + 1;
    }
    return set;
}

std::string resolveCrosshairGroup(CrosshairSet const& set,
                                  std::optional<weapon::WeaponType> weapon) {
    for (std::string const& candidate : crosshairCandidates(weapon)) {
        bool const has_enabled =
            std::any_of(set.elements.begin(), set.elements.end(),
                        [&](HudElement const& e) { return e.enabled && e.group == candidate; });
        if (has_enabled) return candidate;
    }
    return "";
}

std::vector<std::string> defaultCrosshairLines() {
    HudColor const crosshair_color{235, 235, 235, 220};
    auto const line = [&crosshair_color](char const* name, char const* group, float from_x,
                                         float from_y, float to_x, float to_y, float thickness_px) {
        HudElement element;
        element.type = HudElementType::k_line;
        element.name = name;
        element.group = group;
        element.anchor = HudAnchor::k_center;
        element.pivot = HudAnchor::k_center;
        element.from_x = from_x;
        element.from_y = from_y;
        element.to_x = to_x;
        element.to_y = to_y;
        element.thickness_px = thickness_px;
        element.color = crosshair_color;
        return serializeHudElement(element);
    };

    HudElement rail_ring;
    rail_ring.type = HudElementType::k_circle;
    rail_ring.name = "rail_ring";
    rail_ring.group = "weapon:railgun";
    rail_ring.anchor = HudAnchor::k_center;
    rail_ring.pivot = HudAnchor::k_center;
    rail_ring.color = crosshair_color;
    rail_ring.radius_px = 11.0f;
    rail_ring.border_px = 1.5f;

    HudElement rail_dot = rail_ring;
    rail_dot.name = "rail_dot";
    rail_dot.radius_px = 1.0f;
    rail_dot.border_px = 2.0f;

    return {
        line("left", "default", -11.0f, 0.0f, -3.0f, 0.0f, 1.5f),
        line("right", "default", 3.0f, 0.0f, 11.0f, 0.0f, 1.5f),
        line("top", "default", 0.0f, -11.0f, 0.0f, -3.0f, 1.5f),
        line("bottom", "default", 0.0f, 3.0f, 0.0f, 11.0f, 1.5f),
        line("disc_top_left_h", "kind:disc", -12.0f, -7.0f, -7.0f, -7.0f, 1.5f),
        line("disc_top_left_v", "kind:disc", -12.0f, -7.0f, -12.0f, -2.0f, 1.5f),
        line("disc_top_right_h", "kind:disc", 12.0f, -7.0f, 7.0f, -7.0f, 1.5f),
        line("disc_top_right_v", "kind:disc", 12.0f, -7.0f, 12.0f, -2.0f, 1.5f),
        line("disc_bottom_left_h", "kind:disc", -12.0f, 7.0f, -7.0f, 7.0f, 1.5f),
        line("disc_bottom_left_v", "kind:disc", -12.0f, 7.0f, -12.0f, 2.0f, 1.5f),
        line("disc_bottom_right_h", "kind:disc", 12.0f, 7.0f, 7.0f, 7.0f, 1.5f),
        line("disc_bottom_right_v", "kind:disc", 12.0f, 7.0f, 12.0f, 2.0f, 1.5f),
        line("shuriken_top_left_h", "family:shuriken_launcher", -12.0f, -7.0f, -7.0f, -7.0f, 1.5f),
        line("shuriken_top_left_v", "family:shuriken_launcher", -12.0f, -7.0f, -12.0f, -2.0f, 1.5f),
        line("shuriken_top_right_h", "family:shuriken_launcher", 12.0f, -7.0f, 7.0f, -7.0f, 1.5f),
        line("shuriken_top_right_v", "family:shuriken_launcher", 12.0f, -7.0f, 12.0f, -2.0f, 1.5f),
        line("shuriken_bottom_left_h", "family:shuriken_launcher", -12.0f, 7.0f, -7.0f, 7.0f, 1.5f),
        line("shuriken_bottom_left_v", "family:shuriken_launcher", -12.0f, 7.0f, -12.0f, 2.0f,
             1.5f),
        line("shuriken_bottom_right_h", "family:shuriken_launcher", 12.0f, 7.0f, 7.0f, 7.0f, 1.5f),
        line("shuriken_bottom_right_v", "family:shuriken_launcher", 12.0f, 7.0f, 12.0f, 2.0f, 1.5f),
        line("shuriken_dot", "family:shuriken_launcher", -1.5f, -0.5f, 0.5f, -0.5f, 2.0f),
        line("bolt_top_left_h", "kind:bolt", -7.0f, -12.0f, -2.0f, -12.0f, 1.5f),
        line("bolt_top_left_v", "kind:bolt", -7.0f, -12.0f, -7.0f, -7.0f, 1.5f),
        line("bolt_top_right_h", "kind:bolt", 7.0f, -12.0f, 2.0f, -12.0f, 1.5f),
        line("bolt_top_right_v", "kind:bolt", 7.0f, -12.0f, 7.0f, -7.0f, 1.5f),
        line("bolt_bottom_left_h", "kind:bolt", -7.0f, 12.0f, -2.0f, 12.0f, 1.5f),
        line("bolt_bottom_left_v", "kind:bolt", -7.0f, 12.0f, -7.0f, 7.0f, 1.5f),
        line("bolt_bottom_right_h", "kind:bolt", 7.0f, 12.0f, 2.0f, 12.0f, 1.5f),
        line("bolt_bottom_right_v", "kind:bolt", 7.0f, 12.0f, 7.0f, 7.0f, 1.5f),
        line("impaler_top_left_h", "family:impaler", -7.0f, -12.0f, -2.0f, -12.0f, 1.5f),
        line("impaler_top_left_v", "family:impaler", -7.0f, -12.0f, -7.0f, -7.0f, 1.5f),
        line("impaler_top_right_h", "family:impaler", 7.0f, -12.0f, 2.0f, -12.0f, 1.5f),
        line("impaler_top_right_v", "family:impaler", 7.0f, -12.0f, 7.0f, -7.0f, 1.5f),
        line("impaler_bottom_left_h", "family:impaler", -7.0f, 12.0f, -2.0f, 12.0f, 1.5f),
        line("impaler_bottom_left_v", "family:impaler", -7.0f, 12.0f, -7.0f, 7.0f, 1.5f),
        line("impaler_bottom_right_h", "family:impaler", 7.0f, 12.0f, 2.0f, 12.0f, 1.5f),
        line("impaler_bottom_right_v", "family:impaler", 7.0f, 12.0f, 7.0f, 7.0f, 1.5f),
        line("impaler_center", "family:impaler", 0.0f, -5.0f, 0.0f, 5.0f, 1.5f),
        line("grenade_shaft", "kind:grenade", 0.0f, -4.0f, 0.0f, 28.0f, 1.5f),
        line("grenade_tick_1", "kind:grenade", -4.0f, 4.0f, 4.0f, 4.0f, 1.5f),
        line("grenade_tick_2", "kind:grenade", -4.0f, 10.0f, 4.0f, 10.0f, 1.5f),
        line("grenade_tick_3", "kind:grenade", -3.0f, 16.0f, 3.0f, 16.0f, 1.5f),
        line("grenade_tick_4", "kind:grenade", -3.0f, 22.0f, 3.0f, 22.0f, 1.5f),
        line("grenade_tick_5", "kind:grenade", -2.0f, 28.0f, 2.0f, 28.0f, 1.5f),
        line("mortar_shaft", "kind:mortar", 0.0f, -6.0f, 0.0f, 46.0f, 2.0f),
        line("mortar_tick_1", "kind:mortar", -7.0f, 6.0f, 7.0f, 6.0f, 2.0f),
        line("mortar_tick_2", "kind:mortar", -6.0f, 14.0f, 6.0f, 14.0f, 2.0f),
        line("mortar_tick_3", "kind:mortar", -6.0f, 22.0f, 6.0f, 22.0f, 2.0f),
        line("mortar_tick_4", "kind:mortar", -5.0f, 30.0f, 5.0f, 30.0f, 2.0f),
        line("mortar_tick_5", "kind:mortar", -5.0f, 38.0f, 5.0f, 38.0f, 2.0f),
        line("mortar_tick_6", "kind:mortar", -4.0f, 46.0f, 4.0f, 46.0f, 2.0f),
        serializeHudElement(rail_ring),
        serializeHudElement(rail_dot),
    };
}

std::array<std::string, 64> defaultHudLines() {
    std::array<std::string, 64> lines{};
    std::size_t next = 0;

    // Top-right, above the minimap's own top-left corner and clear of it at any viewport size.
    HudElement ping;
    ping.type = HudElementType::k_ping;
    ping.name = "ping";
    ping.anchor = HudAnchor::k_top_right;
    ping.pivot = HudAnchor::k_top_right;
    ping.offset_x = -12.0f;
    ping.offset_y = 12.0f;
    lines[next++] = serializeHudElement(ping);

    HudElement fps;
    fps.type = HudElementType::k_fps;
    fps.name = "fps";
    fps.anchor = HudAnchor::k_top_right;
    fps.pivot = HudAnchor::k_top_right;
    fps.offset_x = -12.0f;
    fps.offset_y = 34.0f;
    lines[next++] = serializeHudElement(fps);

    // The three status bars are exactly a weapons row's own bar (render/hud_row_geometry.hpp's
    // k_hud_row_bar_h_px/k_hud_row_bar_w_px: 12px tall, 170px wide -- a weapons row's own bar
    // width, its 200px default minus its 30px key column), with the stat's name drawn above the
    // bar the same way drawWeaponsElement draws a row's name above its own bar (drawBarElement) --
    // pitched 32px apart (k_hud_row_pitch_px), the same pitch a default weapon row reserves per
    // row. The panel behind them covers every name line's ascender down to the bottommost bar's
    // bottom, with an 8px margin on every side (width = bar width + 2*8; see the module doc's
    // Derivations for the height).
    HudElement status_panel;
    status_panel.type = HudElementType::k_panel;
    status_panel.name = "status_box";
    status_panel.group = "status";
    status_panel.anchor = HudAnchor::k_bottom_left;
    status_panel.pivot = HudAnchor::k_bottom_left;
    status_panel.offset_x = 16.0f;
    status_panel.offset_y = -16.0f;
    status_panel.width = 186.0f;
    status_panel.height = 112.0f;
    status_panel.bg = HudColor{0, 0, 0, 0x70};
    status_panel.border_px = 1.0f;
    status_panel.team_border = true;
    status_panel.team_bg = true;
    lines[next++] = serializeHudElement(status_panel);

    HudElement shield_bar;
    shield_bar.type = HudElementType::k_bar;
    shield_bar.stat = HudBarStat::k_shield;
    shield_bar.name = "shield";
    shield_bar.group = "status";
    shield_bar.anchor = HudAnchor::k_bottom_left;
    shield_bar.pivot = HudAnchor::k_bottom_left;
    shield_bar.offset_x = 24.0f;
    shield_bar.offset_y = -88.0f;
    shield_bar.width = k_hud_row_bar_w_px;
    shield_bar.height = k_hud_row_bar_h_px;
    lines[next++] = serializeHudElement(shield_bar);

    HudElement health_bar = shield_bar;
    health_bar.stat = HudBarStat::k_health;
    health_bar.name = "health";
    health_bar.offset_y = -56.0f;
    lines[next++] = serializeHudElement(health_bar);

    HudElement energy_bar = shield_bar;
    energy_bar.stat = HudBarStat::k_energy;
    energy_bar.name = "energy";
    energy_bar.offset_y = -24.0f;
    lines[next++] = serializeHudElement(energy_bar);

    // Right-centre of the screen, above the weapons box: the tutorial checklist panel sits at
    // the right edge too (render/hud_common.hpp), so the speed bar moves off that edge to the
    // vertical centre, 16px in, clear of both the panel above and the weapons box below at any
    // viewport size. drawBarElement still draws the unit caption directly below the bar.
    HudElement speed_bar;
    speed_bar.type = HudElementType::k_bar;
    speed_bar.stat = HudBarStat::k_speed;
    speed_bar.name = "speed";
    speed_bar.anchor = HudAnchor::k_right;
    speed_bar.pivot = HudAnchor::k_right;
    speed_bar.offset_x = -16.0f;
    speed_bar.offset_y = 0.0f;
    speed_bar.width = 28.0f;
    speed_bar.height = 144.0f;
    speed_bar.horizontal = false;
    lines[next++] = serializeHudElement(speed_bar);

    // The weapons block's own translucent backdrop, matching the status block's (audit item 6):
    // 8px bigger than the weapons element on every side, same bg alpha, tagged with the same
    // `weapons` group so the browser preview drags the pair together.
    HudElement weapons_box;
    weapons_box.type = HudElementType::k_panel;
    weapons_box.name = "weapons_box";
    weapons_box.group = "weapons";
    weapons_box.anchor = HudAnchor::k_bottom_right;
    weapons_box.pivot = HudAnchor::k_bottom_right;
    weapons_box.offset_x = -16.0f;
    weapons_box.offset_y = -16.0f;
    weapons_box.width = 216.0f;
    weapons_box.height = 176.0f;
    weapons_box.bg = HudColor{0, 0, 0, 0x70};
    weapons_box.border_px = 1.0f;
    weapons_box.team_border = true;
    weapons_box.team_bg = true;
    lines[next++] = serializeHudElement(weapons_box);

    HudElement weapons;
    weapons.type = HudElementType::k_weapons;
    weapons.name = "weapons";
    weapons.group = "weapons";
    weapons.anchor = HudAnchor::k_bottom_right;
    weapons.pivot = HudAnchor::k_bottom_right;
    weapons.offset_x = -24.0f;
    weapons.offset_y = -24.0f;
    weapons.width = 200.0f;
    weapons.height = 160.0f;
    lines[next++] = serializeHudElement(weapons);

    // Below the minimap's own top-left corner (16 + its 180px height + a 16px gap), in the left
    // column: as fitted at 1280x720, from the left speed bar's edge + 16 to the score bar's left
    // edge - 16.
    HudElement chat;
    chat.type = HudElementType::k_chat;
    chat.name = "chat";
    chat.anchor = HudAnchor::k_top_left;
    chat.offset_x = 60.0f;
    chat.offset_y = 212.0f;
    chat.width = 344.0f;
    chat.height = 240.0f;
    lines[next++] = serializeHudElement(chat);

    // Crosshair: one `crosshair` element pointing at the shipped `configs/default.crosshair.cfg`
    // -- the per-weapon shapes themselves live in that file (defaultCrosshairLines()), not
    // here.
    HudElement crosshair;
    crosshair.type = HudElementType::k_crosshair;
    crosshair.name = "crosshair";
    crosshair.anchor = HudAnchor::k_center;
    crosshair.pivot = HudAnchor::k_center;
    crosshair.file = "default";
    lines[next++] = serializeHudElement(crosshair);

    // Below the ping/fps cluster (34 + a gap for the fps line's own height plus breathing room),
    // since ping/fps sit at top-right and this widget starts hidden by default
    // -- F3 reveals it in the same spot.
    HudElement debug_vectors;
    debug_vectors.type = HudElementType::k_debug_vectors;
    debug_vectors.name = "debug_vectors";
    debug_vectors.enabled = false;
    debug_vectors.anchor = HudAnchor::k_top_right;
    debug_vectors.pivot = HudAnchor::k_top_right;
    debug_vectors.offset_x = -16.0f;
    debug_vectors.offset_y = 60.0f;
    debug_vectors.width = 160.0f;
    debug_vectors.height = 160.0f;
    lines[next++] = serializeHudElement(debug_vectors);

    // Top-left: the corner ping/fps vacated when they moved to top-right.
    HudElement minimap;
    minimap.type = HudElementType::k_minimap;
    minimap.name = "minimap";
    minimap.anchor = HudAnchor::k_top_left;
    minimap.pivot = HudAnchor::k_top_left;
    minimap.offset_x = 16.0f;
    minimap.offset_y = 16.0f;
    minimap.width = 180.0f;
    minimap.height = 180.0f;
    minimap.bg = HudColor{0, 0, 0, 0x80};
    minimap.border_px = 1.0f;
    minimap.team_border = true;
    minimap.team_bg = true;
    lines[next++] = serializeHudElement(minimap);

    // Bottom-centre above the compass: the pressed-keys overlay that replaces the tutorial panel's
    // own key caps. `set=auto` draws the twelve-cap grid in a mouselook 3D view and the ten-cap
    // slice grid in the 2D backend or a 3D side view.
    HudElement keys;
    keys.type = HudElementType::k_keymap;
    keys.name = "keys";
    keys.anchor = HudAnchor::k_bottom;
    keys.pivot = HudAnchor::k_bottom;
    keys.offset_x = 0.0f;
    keys.offset_y = -60.0f;
    keys.width = 414.0f;
    keys.height = 92.0f;
    keys.keyset = HudKeySet::k_auto;
    lines[next++] = serializeHudElement(keys);

    // The central match score bar -- team scores, match clock, and each flag's carrier/return
    // status beside its own team's colour column.
    HudElement score;
    score.type = HudElementType::k_score;
    score.name = "score";
    score.anchor = HudAnchor::k_top;
    score.pivot = HudAnchor::k_top;
    score.offset_x = 0.0f;
    score.offset_y = 8.0f;
    score.width = 440.0f;
    score.height = 56.0f;
    score.bg = HudColor{0, 0, 0, 0x70};
    score.border_px = 1.0f;
    score.team_border = true;
    score.team_bg = true;
    lines[next++] = serializeHudElement(score);

    // The bottom navigation bar -- heading ticks plus own/enemy flag bearings, spanning the FOV and
    // turning with the ego.
    HudElement compass;
    compass.type = HudElementType::k_compass;
    compass.name = "compass";
    compass.anchor = HudAnchor::k_bottom;
    compass.pivot = HudAnchor::k_bottom;
    compass.offset_x = 0.0f;
    compass.offset_y = -16.0f;
    compass.width = 320.0f;
    compass.height = 36.0f;
    compass.bg = HudColor{0, 0, 0, 0x70};
    compass.border_px = 1.0f;
    compass.team_border = true;
    compass.team_bg = true;
    lines[next++] = serializeHudElement(compass);

    // The flag taken/returned/captured feed, content-sized (never takes size=). 200 px down from
    // the top (~26% at 768, ~19% at 1080) clears the score bar and sits above the
    // nameplate/marker-label band a lower offset (270) would land in.
    HudElement announce;
    announce.type = HudElementType::k_announce;
    announce.name = "announce";
    announce.anchor = HudAnchor::k_top;
    announce.pivot = HudAnchor::k_top;
    announce.offset_x = 0.0f;
    announce.offset_y = 200.0f;
    announce.font_px = 20.0f;
    lines[next++] = serializeHudElement(announce);

    // The kill/join/flag event feed, top-right, in the right column as fitted at 1280x720: its top
    // 24 px under the score bar's bottom edge (offset_y 8 + height 56 = 64), from the score bar's
    // right edge + 16 to the right speed bar's edge - 16.
    HudElement eventlog;
    eventlog.type = HudElementType::k_eventlog;
    eventlog.name = "eventlog";
    eventlog.anchor = HudAnchor::k_top_right;
    eventlog.pivot = HudAnchor::k_top_right;
    eventlog.offset_x = -60.0f;
    eventlog.offset_y = 88.0f;
    eventlog.width = 344.0f;
    eventlog.height = 360.0f;
    eventlog.font_px = 16.0f;
    lines[next++] = serializeHudElement(eventlog);

    return lines;
}

HudElement voiceMenuElement(HudLayout const& layout) {
    auto const found = std::ranges::find_if(layout.elements, [](HudElement const& element) {
        return element.type == HudElementType::k_voice_menu;
    });
    if (found != layout.elements.end()) return *found;
    return std::get<HudElement>(parseHudElement(k_default_voice_menu_line, 0));
}

}  // namespace unbound::render
