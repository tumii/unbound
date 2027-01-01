/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/model_shot_spec.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>
#include <set>
#include <system_error>

#include "unbound/common/suit/suits.hpp"

namespace unbound {

namespace {

constexpr std::array<std::string_view, 23> k_keys{
    "suit",       "suit_model", "mesh_armor", "gender",   "melee",           "weapon_1",
    "weapon_2",   "weapon_3",   "weapon_4",   "arm_item", "grenade_chassis", "grenade_payload",
    "arm_weapon", "in_hand",    "team",       "flag",     "body_color",      "effect_color",
    "look_yaw",   "look_pitch", "camera_at",  "look_at",  "settle_ms"};

constexpr std::array<std::string_view, 7> k_in_hand_names{
    "default", "melee", "weapon_1", "weapon_2", "weapon_3", "weapon_4", "arm"};

constexpr std::array<std::string_view, 3> k_team_words{"merc", "core", "deep"};

constexpr std::array<std::string_view, 3> k_flag_words{"none", "core", "deep"};

constexpr double k_max_pitch_deg = 89.0;
constexpr int k_max_settle_ms = 5000;
constexpr int k_settle_step_ms = 10;
constexpr double k_min_point_distance_mm = 1.0;

enum class FieldResult { k_ok, k_unknown, k_invalid };

/// \brief `s` without leading and trailing spaces, tabs and carriage returns.
std::string_view trim(std::string_view s) {
    constexpr std::string_view k_blank = " \t\r";
    std::size_t const first = s.find_first_not_of(k_blank);
    if (first == std::string_view::npos) return {};
    std::size_t const last = s.find_last_not_of(k_blank);
    return s.substr(first, last - first + 1);
}

/// \brief The whole of `s` as a decimal integer, nullopt when anything is left over.
std::optional<int> parseInt(std::string_view s) {
    int value = 0;
    auto const [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (s.empty() || ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return value;
}

/// \brief The whole of `s` as a finite decimal, nullopt otherwise.
std::optional<double> parseDouble(std::string_view s) {
    double value = 0.0;
    auto const [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (s.empty() || ec != std::errc{} || end != s.data() + s.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

/// \brief Whether `s` is a loadout token: non-empty, only lowercase letters, digits and '_'.
bool isLoadoutToken(std::string_view s) {
    return !s.empty() && std::ranges::all_of(s, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

/// \brief The value of one hex digit, nullopt for any other character.
std::optional<int> hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return std::nullopt;
}

/// \brief "RRGGBB" or "#RRGGBB" as three channels, nullopt otherwise.
std::optional<std::array<int, 3>> parseColor(std::string_view s) {
    if (!s.empty() && s.front() == '#') s.remove_prefix(1);
    if (s.size() != 6) return std::nullopt;
    std::array<int, 3> rgb{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::optional<int> const hi = hexDigit(s[i * 2]);
        std::optional<int> const lo = hexDigit(s[i * 2 + 1]);
        if (!hi || !lo) return std::nullopt;
        rgb[i] = *hi * 16 + *lo;
    }
    return rgb;
}

/// \brief "a,b,c" as three finite decimals, nullopt otherwise.
std::optional<std::array<double, 3>> parsePoint(std::string_view s) {
    std::array<double, 3> point{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::size_t const comma = s.find(',');
        bool const last = i == 2;
        if (last != (comma == std::string_view::npos)) return std::nullopt;
        std::optional<double> const value = parseDouble(last ? s : s.substr(0, comma));
        if (!value) return std::nullopt;
        point[i] = *value;
        if (!last) s.remove_prefix(comma + 1);
    }
    return point;
}

/// \brief Writes `value` for `key` into `spec`.
/// \detail k_unknown for a key outside the table, k_invalid when the value breaks the key's rule
///   (spec unchanged then).
FieldResult applyField(ModelShotSpec* spec, std::string_view key, std::string_view value) {
    if (key == "suit") {
        std::optional<suit::SuitType> const suit_type = suit::suitFromName(value);
        if (!suit_type) return FieldResult::k_invalid;
        spec->suit = *suit_type;
    } else if (key == "suit_model") {
        if (value != "capsule" && value != "body" && value != "mesh") return FieldResult::k_invalid;
        spec->suit_model = std::string(value);
    } else if (key == "mesh_armor") {
        if (value != "true" && value != "false") return FieldResult::k_invalid;
        spec->mesh_armor = value == "true";
    } else if (key == "gender") {
        std::optional<Gender> const gender = genderFromName(value);
        if (!gender) return FieldResult::k_invalid;
        spec->gender = *gender;
    } else if (auto const token_key = std::ranges::find(k_model_loadout_keys, key);
               token_key != k_model_loadout_keys.end()) {
        if (!isLoadoutToken(value)) return FieldResult::k_invalid;
        spec->loadout_tokens[static_cast<std::size_t>(token_key - k_model_loadout_keys.begin())] =
            std::string(value);
    } else if (key == "in_hand") {
        auto const name = std::ranges::find(k_in_hand_names, value);
        if (name == k_in_hand_names.end()) return FieldResult::k_invalid;
        spec->in_hand = static_cast<ModelInHand>(name - k_in_hand_names.begin());
    } else if (key == "team" || key == "flag") {
        auto const& words = key == "team" ? k_team_words : k_flag_words;
        auto const word = std::ranges::find(words, value);
        if (word == words.end()) return FieldResult::k_invalid;
        auto const team = static_cast<int>(word - words.begin());
        if (key == "team") {
            spec->team = static_cast<U8>(team);
        } else {
            spec->flag_team = team;
        }
    } else if (key == "body_color" || key == "effect_color") {
        std::optional<std::array<int, 3>> const rgb = parseColor(value);
        if (!rgb) return FieldResult::k_invalid;
        (key == "body_color" ? spec->body_color : spec->effect_color) = *rgb;
    } else if (key == "look_yaw") {
        std::optional<double> const deg = parseDouble(value);
        if (!deg) return FieldResult::k_invalid;
        spec->look_yaw_deg = *deg;
    } else if (key == "look_pitch") {
        std::optional<double> const deg = parseDouble(value);
        if (!deg || std::abs(*deg) > k_max_pitch_deg) return FieldResult::k_invalid;
        spec->look_pitch_deg = *deg;
    } else if (key == "camera_at" || key == "look_at") {
        std::optional<std::array<double, 3>> const point = parsePoint(value);
        if (!point) return FieldResult::k_invalid;
        (key == "camera_at" ? spec->camera_at : spec->look_at) = *point;
    } else if (key == "settle_ms") {
        std::optional<int> const n = parseInt(value);
        if (!n || *n < 0 || *n > k_max_settle_ms || *n % k_settle_step_ms != 0) {
            return FieldResult::k_invalid;
        }
        spec->settle_ms = *n;
    } else {
        return FieldResult::k_unknown;
    }
    return FieldResult::k_ok;
}

/// \brief Whether the camera and target points are less than 1 mm apart.
bool pointsCoincide(ModelShotSpec const& spec) {
    double const dx = spec.camera_at[0] - spec.look_at[0];
    double const dy = spec.camera_at[1] - spec.look_at[1];
    double const dz = spec.camera_at[2] - spec.look_at[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz) < k_min_point_distance_mm;
}

constexpr std::string_view k_coincide = "camera_at and look_at coincide";

/// \brief `value` with `%.17g`.
std::string formatDouble(double value) {
    std::array<char, 40> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%.17g", value);
    return std::string(buffer.data());
}

/// \brief Three channels as uppercase RRGGBB.
std::string formatColor(std::array<int, 3> const& rgb) {
    std::array<char, 8> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%02X%02X%02X", rgb[0], rgb[1], rgb[2]);
    return std::string(buffer.data());
}

/// \brief Three `%.17g` values joined by ','.
std::string formatPoint(std::array<double, 3> const& point) {
    return formatDouble(point[0]) + "," + formatDouble(point[1]) + "," + formatDouble(point[2]);
}

}  // namespace

/// \brief Parses the panel's text form; see the header.
std::variant<ModelShotSpec, std::string> parseModelShotText(std::string_view text) {
    ModelShotSpec spec;
    std::set<std::string, std::less<>> seen;
    int line_number = 0;
    while (!text.empty() || line_number == 0) {
        ++line_number;
        std::size_t const newline = text.find('\n');
        std::string_view const raw = text.substr(0, newline);
        text = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);
        std::string_view const line = trim(raw);
        if (line.empty() || line.front() == '#') continue;
        std::string const prefix = "line " + std::to_string(line_number) + ": ";
        std::size_t const eq = line.find('=');
        if (eq == std::string_view::npos) return prefix + "expected key = value";
        std::string_view const key = trim(line.substr(0, eq));
        std::string_view const value = trim(line.substr(eq + 1));
        if (key.empty()) return prefix + "expected key = value";
        if (std::ranges::find(k_keys, key) == k_keys.end()) {
            return prefix + "unknown key '" + std::string(key) + "'";
        }
        if (!seen.emplace(key).second) return "duplicate key '" + std::string(key) + "'";
        if (applyField(&spec, key, value) != FieldResult::k_ok) {
            return prefix + "invalid " + std::string(key) + " '" + std::string(value) + "'";
        }
    }
    if (pointsCoincide(spec)) return std::string(k_coincide);
    return spec;
}

/// \brief The argv form of `spec`; see the header.
std::vector<std::string> modelShotArgs(ModelShotSpec const& spec) {
    std::array<std::string, k_keys.size()> const values{
        std::string(suit::name(spec.suit)),
        spec.suit_model,
        spec.mesh_armor ? "true" : "false",
        std::string(genderName(spec.gender)),
        spec.loadout_tokens[0],
        spec.loadout_tokens[1],
        spec.loadout_tokens[2],
        spec.loadout_tokens[3],
        spec.loadout_tokens[4],
        spec.loadout_tokens[5],
        spec.loadout_tokens[6],
        spec.loadout_tokens[7],
        spec.loadout_tokens[8],
        std::string(k_in_hand_names[static_cast<std::size_t>(spec.in_hand)]),
        std::string(k_team_words[spec.team]),
        std::string(k_flag_words[static_cast<std::size_t>(spec.flag_team)]),
        formatColor(spec.body_color),
        formatColor(spec.effect_color),
        formatDouble(spec.look_yaw_deg),
        formatDouble(spec.look_pitch_deg),
        formatPoint(spec.camera_at),
        formatPoint(spec.look_at),
        std::to_string(spec.settle_ms)};
    std::vector<std::string> args;
    args.reserve(k_keys.size() * 2);
    for (std::size_t i = 0; i < k_keys.size(); ++i) {
        args.push_back("--" + std::string(k_keys[i]));
        args.push_back(values[i]);
    }
    return args;
}

/// \brief Parses the argv form plus `--out`; see the header.
std::variant<std::pair<ModelShotSpec, std::string>, std::string> parseModelShotArgs(
    std::vector<std::string> const& args) {
    ModelShotSpec spec;
    std::optional<std::string> out;
    std::set<std::string, std::less<>> seen;
    for (std::size_t i = 0; i < args.size(); i += 2) {
        std::string const& flag = args[i];
        std::string_view const key =
            flag.starts_with("--") ? std::string_view(flag).substr(2) : std::string_view{};
        bool const known =
            key == "out" || (!key.empty() && std::ranges::find(k_keys, key) != k_keys.end());
        if (!known) return "unknown flag '" + flag + "'";
        if (i + 1 >= args.size()) return "missing value for '" + flag + "'";
        if (!seen.emplace(flag).second) return "duplicate flag '" + flag + "'";
        std::string const& value = args[i + 1];
        if (key == "out") {
            if (value.empty()) return std::string("invalid out ''");
            out = value;
        } else if (applyField(&spec, key, value) != FieldResult::k_ok) {
            return "invalid " + std::string(key) + " '" + value + "'";
        }
    }
    if (!out) return std::string("--out is required");
    if (pointsCoincide(spec)) return std::string(k_coincide);
    return std::pair{spec, *out};
}

}  // namespace unbound
