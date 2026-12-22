/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_layout.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <optional>
#include <sstream>
#include <variant>

#include "src/unbound/render/hud_row_geometry.hpp"
#include "unbound/common/weapon/weapons.hpp"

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
    if (s == "voice_timers") return HudElementType::k_voice_timers;
    if (s == "queue") return HudElementType::k_queue;
    if (s == "banner") return HudElementType::k_banner;
    if (s == "match_strip") return HudElementType::k_match_strip;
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
        case HudElementType::k_voice_timers:
            return "voice_timers";
        case HudElementType::k_queue:
            return "queue";
        case HudElementType::k_banner:
            return "banner";
        case HudElementType::k_match_strip:
            return "match_strip";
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
        case HudElementType::k_voice_timers:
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
        case HudElementType::k_queue:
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

/// \brief `a` reflected about the vertical centre line: left and right references swap, the
///   centre column stays.
HudAnchor mirrorAnchor(HudAnchor a) {
    switch (a) {
        case HudAnchor::k_top_left:
            return HudAnchor::k_top_right;
        case HudAnchor::k_top_right:
            return HudAnchor::k_top_left;
        case HudAnchor::k_left:
            return HudAnchor::k_right;
        case HudAnchor::k_right:
            return HudAnchor::k_left;
        case HudAnchor::k_bottom_left:
            return HudAnchor::k_bottom_right;
        case HudAnchor::k_bottom_right:
            return HudAnchor::k_bottom_left;
        case HudAnchor::k_top:
        case HudAnchor::k_center:
        case HudAnchor::k_bottom:
            return a;
    }
    return a;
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
    bool seen_heading_up = false;
    bool seen_set = false;
    bool seen_file = false;
    bool seen_team_border = false;
    bool seen_team_bg = false;
    bool seen_team = false;
    bool seen_timers = false;
    bool seen_extend = false;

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
        } else if (key == "when") {
            if (value == "always") {
                e.when = HudShowWhen::k_always;
            } else if (value == "follow") {
                e.when = HudShowWhen::k_follow;
            } else {
                return HudParseError{line_index, "when must be always or follow"};
            }
        } else if (key == "mirror") {
            if (value == "none") {
                e.mirror_follow = false;
            } else if (value == "follow") {
                e.mirror_follow = true;
            } else {
                return HudParseError{line_index, "mirror must be none or follow"};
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
        } else if (key == "extend") {
            if (value != "max_range") {
                return HudParseError{line_index, "extend must be max_range"};
            }
            e.extend_max_range = true;
            seen_extend = true;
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
            if (!parseFloatValue(value, &e.range_m) || !(e.range_m > 0.0f)) {
                return HudParseError{line_index, "range must be a number > 0"};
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
        } else if (key == "heading_up") {
            if (value == "0") {
                e.heading_up = false;
            } else if (value == "1") {
                e.heading_up = true;
            } else {
                return HudParseError{line_index, "heading_up must be 0 or 1"};
            }
            seen_heading_up = true;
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
            e.team_follow = value == "follow";
            std::optional<std::uint8_t> const team =
                e.team_follow ? std::uint8_t{0} : parseHudTeam(value);
            if (!team.has_value()) {
                return HudParseError{line_index,
                                     "team must be 0.." + std::to_string(k_hud_max_team)};
            }
            e.team = *team;
            seen_team = true;
        } else if (key == "timers") {
            if (value == "offense") {
                e.timers = HudTimerSide::k_offense;
            } else if (value == "defense") {
                e.timers = HudTimerSide::k_defense;
            } else {
                return HudParseError{line_index, "timers must be offense or defense"};
            }
            seen_timers = true;
        } else {
            return HudParseError{line_index, "unknown key: " + key};
        }
    }

    if (!seen_pivot) e.pivot = e.anchor;
    if (!seen_anchor) return HudParseError{line_index, "missing required key: anchor"};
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
    if (e.type != HudElementType::k_line && seen_extend) {
        return HudParseError{line_index, "extend only applies to line"};
    }
    if (e.type == HudElementType::k_circle) {
        if (!seen_radius) return HudParseError{line_index, "missing required key: radius"};
        if (!seen_border) return HudParseError{line_index, "missing required key: border"};
    }
    if (e.type != HudElementType::k_minimap) {
        if (seen_range) return HudParseError{line_index, "unknown key: range"};
        if (seen_terrain) return HudParseError{line_index, "unknown key: terrain"};
        if (seen_shots) return HudParseError{line_index, "unknown key: shots"};
        if (seen_heading_up) return HudParseError{line_index, "unknown key: heading_up"};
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
    if ((e.type == HudElementType::k_announce || e.type == HudElementType::k_banner ||
         e.type == HudElementType::k_match_strip) &&
        seen_size) {
        return HudParseError{line_index, "unknown key: size"};
    }
    bool const team_border_allowed =
        e.type == HudElementType::k_panel || e.type == HudElementType::k_minimap ||
        e.type == HudElementType::k_score || e.type == HudElementType::k_compass ||
        e.type == HudElementType::k_player_list || e.type == HudElementType::k_voice_menu ||
        e.type == HudElementType::k_voice_timers;
    if (!team_border_allowed && seen_team_border) {
        return HudParseError{line_index, "unknown key: team_border"};
    }
    if (!team_border_allowed && seen_team_bg) {
        return HudParseError{line_index, "unknown key: team_bg"};
    }
    if (e.type == HudElementType::k_player_list) {
        if (!seen_team) return HudParseError{line_index, "missing required key: team"};
    } else if (seen_team && e.type != HudElementType::k_voice_timers) {
        return HudParseError{line_index, "unknown key: team"};
    }
    if (e.type == HudElementType::k_voice_timers) {
        if (!seen_timers) return HudParseError{line_index, "missing required key: timers"};
    } else if (seen_timers) {
        return HudParseError{line_index, "unknown key: timers"};
    }
    return e;
}

std::string serializeHudElement(HudElement const& e) {
    std::ostringstream out;
    out << "type=" << typeToString(e.type);
    if (!e.name.empty()) out << " name=" << e.name;
    if (!e.group.empty()) out << " group=" << e.group;
    if (!e.enabled) out << " enabled=0";
    if (e.when == HudShowWhen::k_follow) out << " when=follow";
    if (e.mirror_follow) out << " mirror=follow";
    out << " anchor=" << anchorToString(e.anchor);
    if (e.pivot != e.anchor) out << " pivot=" << anchorToString(e.pivot);
    out << " offset=" << formatFloat(e.offset_x) << "," << formatFloat(e.offset_y);
    if (typeRequiresSize(e.type) || e.width != 0.0f || e.height != 0.0f) {
        out << " size=" << formatFloat(e.width) << "," << formatFloat(e.height);
    }
    if (e.type == HudElementType::k_voice_timers) {
        out << " timers=" << (e.timers == HudTimerSide::k_defense ? "defense" : "offense");
    }
    if (e.type == HudElementType::k_player_list ||
        (e.type == HudElementType::k_voice_timers && (e.team != 0 || e.team_follow))) {
        out << " team=" << (e.team_follow ? "follow" : std::to_string(e.team));
    }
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
    if (e.extend_max_range) out << " extend=max_range";
    if (!e.horizontal) out << " orientation=v";
    if (!e.label) out << " label=0";
    if (!e.box) out << " box=0";
    if (!e.keys) out << " keys=0";
    if (e.keyset != HudKeySet::k_free) out << " set=" << keySetToString(e.keyset);
    if (e.type == HudElementType::k_minimap) {
        out << " range=" << formatFloat(e.range_m) << " terrain=" << (e.terrain ? 1 : 0)
            << " shots=" << (e.shots ? 1 : 0) << " heading_up=" << (e.heading_up ? 1 : 0);
    }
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

bool hasEnabledElement(HudLayout const& layout) {
    return std::ranges::any_of(layout.elements, [](HudElement const& e) { return e.enabled; });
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

std::optional<HudElement> resolveFollowElement(HudElement const& e,
                                               std::optional<std::uint8_t> followed_team) {
    bool const following = followed_team.has_value() && *followed_team <= k_hud_max_team;
    if (!following) {
        if (e.when == HudShowWhen::k_follow || e.team_follow) return std::nullopt;
        return e;
    }
    HudElement resolved = e;
    if (e.team_follow) {
        resolved.team = *followed_team;
        resolved.team_follow = false;
    }
    if (e.mirror_follow && *followed_team == 2) {
        resolved.anchor = mirrorAnchor(e.anchor);
        resolved.pivot = mirrorAnchor(e.pivot);
        resolved.offset_x = -e.offset_x;
        resolved.from_x = -e.from_x;
        resolved.to_x = -e.to_x;
    }
    return resolved;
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

/// \brief Height, logical px, of a bar's caption band: the caption font plus its gap to the bar.
constexpr float k_bar_caption_band_px = k_hud_row_caption_font_px + k_hud_row_caption_gap_px;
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
        HudElement const& lead_bar = input[speed_l.value_or(*speed_r)].element;
        float const cy = anchorPoint(lead_bar, viewport_w, viewport_h).y;
        float const bottom_limit = [&] {
            auto const menu = std::ranges::find_if(input, [](FitCandidate const& c) {
                return c.element.type == HudElementType::k_voice_menu;
            });
            if (menu == input.end()) return groups_top;
            HudRect const m = rect_of(menu->element);
            HudRect const b = rect_of(lead_bar);
            if (m.x >= b.x + b.w || b.x >= m.x + m.w) return groups_top;
            return std::min(groups_top, m.y);
        }();
        float const band = lead_bar.label ? k_bar_caption_band_px : 0.0f;
        float const height = (2.0f * std::min(cy - top_limit, bottom_limit - cy)) -
                             (2.0f * k_hud_fit_gap_px) - (2.0f * band);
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
                float const band =
                    candidates[*speed_r].element.label ? k_bar_caption_band_px : 0.0f;
                float const height = bar.y - band - k_hud_fit_gap_px - log_rect.y;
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
    if (weapon::isMeleeWeapon(w)) return out;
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
    auto const line_element = [&crosshair_color](char const* name, char const* group, float from_x,
                                                 float from_y, float to_x, float to_y,
                                                 float thickness_px) {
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
        return element;
    };
    auto const line = [&line_element](char const* name, char const* group, float from_x,
                                      float from_y, float to_x, float to_y, float thickness_px) {
        return serializeHudElement(
            line_element(name, group, from_x, from_y, to_x, to_y, thickness_px));
    };
    auto const shaft = [&line_element](char const* name, char const* group, float from_x,
                                       float from_y, float to_x, float to_y, float thickness_px) {
        HudElement element = line_element(name, group, from_x, from_y, to_x, to_y, thickness_px);
        element.extend_max_range = true;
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
        shaft("grenade_shaft", "kind:grenade", 0.0f, -4.0f, 0.0f, 28.0f, 1.5f),
        line("grenade_tick_1", "kind:grenade", -4.0f, 4.0f, 4.0f, 4.0f, 1.5f),
        line("grenade_tick_2", "kind:grenade", -4.0f, 10.0f, 4.0f, 10.0f, 1.5f),
        line("grenade_tick_3", "kind:grenade", -3.0f, 16.0f, 3.0f, 16.0f, 1.5f),
        line("grenade_tick_4", "kind:grenade", -3.0f, 22.0f, 3.0f, 22.0f, 1.5f),
        line("grenade_tick_5", "kind:grenade", -2.0f, 28.0f, 2.0f, 28.0f, 1.5f),
        shaft("mortar_shaft", "kind:mortar", 0.0f, -6.0f, 0.0f, 46.0f, 2.0f),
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

    auto place = [](HudElement& element, HudElementType type, char const* name, HudAnchor anchor,
                    float offset_x, float offset_y, float width, float height) {
        element.type = type;
        element.name = name;
        element.anchor = anchor;
        element.pivot = anchor;
        element.offset_x = offset_x;
        element.offset_y = offset_y;
        element.width = width;
        element.height = height;
    };

    // Ping and fps sit in the top-left row right of the minimap, fps left of ping.
    HudElement ping;
    place(ping, HudElementType::k_ping, "ping", HudAnchor::k_top_left, 284.0f, 8.0f, 0.0f, 0.0f);
    lines[next++] = serializeHudElement(ping);

    HudElement fps;
    place(fps, HudElementType::k_fps, "fps", HudAnchor::k_top_left, 204.0f, 8.0f, 0.0f, 0.0f);
    lines[next++] = serializeHudElement(fps);

    // The status block bottom-left, 8 px from the screen edges: a panel and three bars pitched
    // 32 px apart (k_hud_row_pitch_px), each bar as wide as the weapons element
    // (k_hud_row_bar_w_px) with the stat's name drawn above it by drawBarElement. The panel covers
    // every name line down to the bottommost bar with an 8 px margin on every side.
    HudElement status_panel;
    place(status_panel, HudElementType::k_panel, "status_box", HudAnchor::k_bottom_left, 8.0f,
          -8.0f, 216.0f, 112.0f);
    status_panel.group = "status";
    status_panel.bg = HudColor{0, 0, 0, 0x70};
    status_panel.border_px = 1.0f;
    status_panel.team_border = true;
    status_panel.team_bg = true;
    lines[next++] = serializeHudElement(status_panel);

    HudElement shield_bar;
    place(shield_bar, HudElementType::k_bar, "shield", HudAnchor::k_bottom_left, 16.0f, -80.0f,
          k_hud_row_bar_w_px, k_hud_row_bar_h_px);
    shield_bar.stat = HudBarStat::k_shield;
    shield_bar.group = "status";
    lines[next++] = serializeHudElement(shield_bar);

    HudElement health_bar = shield_bar;
    health_bar.stat = HudBarStat::k_health;
    health_bar.name = "health";
    health_bar.offset_y = -48.0f;
    lines[next++] = serializeHudElement(health_bar);

    HudElement energy_bar = shield_bar;
    energy_bar.stat = HudBarStat::k_energy;
    energy_bar.name = "energy";
    energy_bar.offset_y = -16.0f;
    lines[next++] = serializeHudElement(energy_bar);

    // Two vertical speed bars, one at the vertical centre of each side edge; drawBarElement draws
    // the unit caption directly below a bar.
    HudElement speed_l;
    place(speed_l, HudElementType::k_bar, "speed_l", HudAnchor::k_left, 8.0f, 0.0f, 28.0f, 138.0f);
    speed_l.stat = HudBarStat::k_speed;
    speed_l.horizontal = false;
    lines[next++] = serializeHudElement(speed_l);

    HudElement speed_r = speed_l;
    speed_r.name = "speed_r";
    speed_r.anchor = HudAnchor::k_right;
    speed_r.pivot = HudAnchor::k_right;
    speed_r.offset_x = -8.0f;
    lines[next++] = serializeHudElement(speed_r);

    // The weapons block bottom-right: a translucent backdrop 8 px bigger than the weapons element
    // on every side, tagged with the same `weapons` group so the browser preview drags the pair
    // together.
    HudElement weapons_box;
    place(weapons_box, HudElementType::k_panel, "weapons_box", HudAnchor::k_bottom_right, -8.0f,
          -8.0f, 216.0f, 176.0f);
    weapons_box.group = "weapons";
    weapons_box.bg = HudColor{0, 0, 0, 0x70};
    weapons_box.border_px = 1.0f;
    weapons_box.team_border = true;
    weapons_box.team_bg = true;
    lines[next++] = serializeHudElement(weapons_box);

    HudElement weapons;
    place(weapons, HudElementType::k_weapons, "weapons", HudAnchor::k_bottom_right, -16.0f, -16.0f,
          200.0f, 160.0f);
    weapons.group = "weapons";
    lines[next++] = serializeHudElement(weapons);

    // Chat top-left, right of the left speed bar and below the minimap.
    HudElement chat;
    place(chat, HudElementType::k_chat, "chat", HudAnchor::k_top_left, 52.0f, 204.0f, 344.0f,
          240.0f);
    lines[next++] = serializeHudElement(chat);

    // One `crosshair` element pointing at `configs/default.crosshair.cfg`; the per-weapon shapes
    // live in that file (defaultCrosshairLines()).
    HudElement crosshair;
    place(crosshair, HudElementType::k_crosshair, "crosshair", HudAnchor::k_center, 0.0f, 0.0f,
          0.0f, 0.0f);
    crosshair.file = "default";
    lines[next++] = serializeHudElement(crosshair);

    // The F3 force widget, hidden until revealed: vertically centred left of the right speed bar,
    // clear of the event log above and the weapons box below.
    HudElement debug_vectors;
    place(debug_vectors, HudElementType::k_debug_vectors, "debug_vectors", HudAnchor::k_right,
          -52.0f, 0.0f, 160.0f, 160.0f);
    debug_vectors.enabled = false;
    lines[next++] = serializeHudElement(debug_vectors);

    HudElement minimap;
    place(minimap, HudElementType::k_minimap, "minimap", HudAnchor::k_top_left, 8.0f, 8.0f, 180.0f,
          180.0f);
    minimap.bg = HudColor{0, 0, 0, 0x80};
    minimap.border_px = 1.0f;
    minimap.team_border = true;
    minimap.team_bg = true;
    lines[next++] = serializeHudElement(minimap);

    // Bottom-centre above the compass: the pressed-keys overlay. `set=auto` draws the twelve-cap
    // grid in a mouselook 3D view and the ten-cap slice grid in the 2D backend or a 3D side view.
    HudElement keys;
    place(keys, HudElementType::k_keymap, "keys", HudAnchor::k_bottom, 0.0f, -60.0f, 414.0f, 92.0f);
    keys.keyset = HudKeySet::k_auto;
    lines[next++] = serializeHudElement(keys);

    // The match score bar top-centre: team scores, match clock and each flag's status.
    HudElement score;
    place(score, HudElementType::k_score, "score", HudAnchor::k_top, 0.0f, 8.0f, 440.0f, 56.0f);
    score.bg = HudColor{0, 0, 0, 0x70};
    score.border_px = 1.0f;
    score.team_border = true;
    score.team_bg = true;
    lines[next++] = serializeHudElement(score);

    // The bottom navigation bar: heading ticks plus own/enemy flag bearings.
    HudElement compass;
    place(compass, HudElementType::k_compass, "compass", HudAnchor::k_bottom, 0.0f, -8.0f, 800.0f,
          36.0f);
    compass.bg = HudColor{0, 0, 0, 0x70};
    compass.border_px = 1.0f;
    compass.team_border = true;
    compass.team_bg = true;
    lines[next++] = serializeHudElement(compass);

    // The flag feed, content-sized (never takes size=), 200 px down from the top, below the score
    // bar and above the nameplate and marker-label band.
    HudElement announce;
    place(announce, HudElementType::k_announce, "announce", HudAnchor::k_top, 0.0f, 200.0f, 0.0f,
          0.0f);
    announce.font_px = 20.0f;
    lines[next++] = serializeHudElement(announce);

    // The kill/join/flag event feed fills the top-right corner, at the HUD caption size.
    HudElement eventlog;
    place(eventlog, HudElementType::k_eventlog, "eventlog", HudAnchor::k_top_right, -8.0f, 8.0f,
          396.0f, 252.0f);
    eventlog.font_px = k_hud_row_caption_font_px;
    lines[next++] = serializeHudElement(eventlog);

    HudElement voice_menu;
    place(voice_menu, HudElementType::k_voice_menu, "voice_menu", HudAnchor::k_bottom_left, 8.0f,
          -136.0f, 408.0f, 124.0f);
    voice_menu.bg = HudColor{0, 0, 0, 0x70};
    voice_menu.border_px = 1.0f;
    voice_menu.team_border = true;
    voice_menu.team_bg = true;
    lines[next++] = serializeHudElement(voice_menu);

    // The O and D voice-timer boxes under the score bar, O left of centre, D right of centre.
    HudElement timers_o;
    place(timers_o, HudElementType::k_voice_timers, "timers_o", HudAnchor::k_top, -8.0f, 80.0f,
          220.0f, 40.0f);
    timers_o.pivot = HudAnchor::k_top_right;
    timers_o.font_px = 13.0f;
    timers_o.bg = HudColor{0, 0, 0, 0x70};
    timers_o.border_px = 1.0f;
    timers_o.team_border = true;
    timers_o.team_bg = true;
    timers_o.timers = HudTimerSide::k_offense;
    lines[next++] = serializeHudElement(timers_o);

    HudElement timers_d = timers_o;
    timers_d.name = "timers_d";
    timers_d.pivot = HudAnchor::k_top_left;
    timers_d.offset_x = 8.0f;
    timers_d.timers = HudTimerSide::k_defense;
    lines[next++] = serializeHudElement(timers_d);

    HudElement queue;
    place(queue, HudElementType::k_queue, "queue", HudAnchor::k_top, -228.0f, 36.0f, 208.0f, 28.0f);
    queue.pivot = HudAnchor::k_top_right;
    queue.font_px = 13.0f;
    queue.bg = HudColor{0, 0, 0, 0x70};
    lines[next++] = serializeHudElement(queue);

    // The transient round banner ("ROUND OVER"), content-sized and centred on its anchor point,
    // in the centre band below the flag feed, at twice the HUD font.
    HudElement banner;
    place(banner, HudElementType::k_banner, "banner", HudAnchor::k_top, 0.0f, 260.0f, 0.0f, 0.0f);
    banner.font_px = 26.0f;
    lines[next++] = serializeHudElement(banner);

    // The slice-wars front and shootout "next round" strip, its top centred under the score bar.
    HudElement match_strip;
    place(match_strip, HudElementType::k_match_strip, "match_strip", HudAnchor::k_top, 0.0f, 72.0f,
          0.0f, 0.0f);
    lines[next++] = serializeHudElement(match_strip);

    // The followed player's additions, drawn only while a player is followed, in the column between
    // the right speed bar and the weapons box: the list of that player's team, then the replay
    // timeline (its clocks draw outside the element) and, under it, the transport and speed dial.
    HudElement pov_team;
    place(pov_team, HudElementType::k_player_list, "pov_team", HudAnchor::k_right, -44.0f, -5.5f,
          300.0f, 173.0f);
    pov_team.when = HudShowWhen::k_follow;
    pov_team.team_follow = true;
    pov_team.font_px = 12.0f;
    pov_team.bg = HudColor{0, 0, 0, 0x70};
    pov_team.border_px = 1.0f;
    pov_team.team_border = true;
    pov_team.team_bg = true;
    lines[next++] = serializeHudElement(pov_team);

    HudElement pov_timeline;
    place(pov_timeline, HudElementType::k_timeline, "pov_timeline", HudAnchor::k_bottom_right,
          -86.0f, -256.0f, 276.0f, 18.0f);
    pov_timeline.when = HudShowWhen::k_follow;
    pov_timeline.font_px = 11.0f;
    lines[next++] = serializeHudElement(pov_timeline);

    HudElement pov_transport;
    place(pov_transport, HudElementType::k_transport, "pov_transport", HudAnchor::k_bottom_right,
          -264.0f, -224.0f, 140.0f, 28.0f);
    pov_transport.when = HudShowWhen::k_follow;
    pov_transport.font_px = 11.0f;
    lines[next++] = serializeHudElement(pov_transport);

    HudElement pov_speed;
    place(pov_speed, HudElementType::k_speed_dial, "pov_speed", HudAnchor::k_bottom_right, -44.0f,
          -224.0f, 212.0f, 28.0f);
    pov_speed.when = HudShowWhen::k_follow;
    lines[next++] = serializeHudElement(pov_speed);

    return lines;
}

HudElement voiceMenuElement(HudLayout const& layout) {
    auto const enabled = std::ranges::find_if(layout.elements, [](HudElement const& element) {
        return element.type == HudElementType::k_voice_menu && element.enabled;
    });
    if (enabled != layout.elements.end()) return *enabled;
    auto const found = std::ranges::find_if(layout.elements, [](HudElement const& element) {
        return element.type == HudElementType::k_voice_menu;
    });
    if (found != layout.elements.end()) return *found;
    return std::get<HudElement>(parseHudElement(k_default_voice_menu_line, 0));
}

}  // namespace unbound::render
