/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_script.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::tools {

namespace {

std::optional<std::int64_t> parseI64(std::string const& text) {
    try {
        std::size_t consumed = 0;
        std::int64_t const value = std::stoll(text, &consumed);
        if (consumed != text.size()) return std::nullopt;
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<double> parseF64(std::string const& text) {
    try {
        std::size_t consumed = 0;
        double const value = std::stod(text, &consumed);
        if (consumed != text.size()) return std::nullopt;
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

// Parses one `--box-style` colour token: empty -> nullopt (success, "keep the map's own
// default"); `#RRGGBB`/`#RRGGBBAA` -> the straight RGBA in 0..1 (alpha 1.0 for the 6-digit
// form); anything else is an error string naming the token.
std::variant<std::optional<std::array<float, 4>>, std::string> parseBoxStyleColor(
    std::string_view token) {
    if (token.empty()) return std::optional<std::array<float, 4>>{};
    if ((token.size() != 7 && token.size() != 9) || token[0] != '#') {
        return "expected #RRGGBB or #RRGGBBAA, got '" + std::string(token) + "'";
    }
    auto const hex_byte = [&](std::size_t pos) -> std::optional<int> {
        try {
            std::size_t consumed = 0;
            int const value = std::stoi(std::string(token.substr(pos, 2)), &consumed, 16);
            if (consumed != 2) return std::nullopt;
            return value;
        } catch (...) {
            return std::nullopt;
        }
    };
    std::array<float, 4> rgba{0.0f, 0.0f, 0.0f, 1.0f};
    int const channel_count = token.size() == 9 ? 4 : 3;
    for (int i = 0; i < channel_count; ++i) {
        std::optional<int> const byte = hex_byte(1 + static_cast<std::size_t>(i) * 2);
        if (!byte) return "expected #RRGGBB or #RRGGBBAA, got '" + std::string(token) + "'";
        rgba[static_cast<std::size_t>(i)] = static_cast<float>(*byte) / 255.0f;
    }
    return rgba;
}

std::optional<int> hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return std::nullopt;
}

std::vector<std::string_view> splitOnChar(std::string_view text, char sep) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t const pos = text.find(sep, start);
        if (pos == std::string_view::npos) {
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::optional<Vec3d> parseTriple(std::string_view text) {
    std::vector<std::string_view> const parts = splitOnChar(text, ',');
    if (parts.size() != 3) return std::nullopt;
    std::array<double, 3> values{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::optional<double> const d = parseF64(std::string(parts[i]));
        if (!d || !std::isfinite(*d)) return std::nullopt;
        values[i] = *d;
    }
    return Vec3d{values[0], values[1], values[2]};
}

/// \brief The arm throwable of a `<chassis>:<payload>` pair, or nullopt unless each side names one
///   of `armThrowBehaviors()` / `armThrowPayloads()`.
std::optional<weapon::WeaponType> strictArmThrow(std::string_view chassis,
                                                 std::string_view payload) {
    std::optional<weapon::ImpactBehavior> const behavior = weapon::impactBehaviorFromName(chassis);
    std::optional<weapon::PayloadType> const kind = weapon::payloadFromName(payload);
    if (!behavior || !kind) return std::nullopt;
    auto const behaviors = armThrowBehaviors();
    auto const payloads = armThrowPayloads();
    if (std::ranges::find(behaviors, *behavior) == behaviors.end() ||
        std::ranges::find(payloads, *kind) == payloads.end()) {
        return std::nullopt;
    }
    return armThrowFromNames(chassis, payload);
}

/// \brief Parses a `--slot` / `slot=` value: an `InventorySlot` index, else nullopt.
std::optional<std::uint8_t> parseSlot(std::string const& text) {
    auto const n = parseI64(text);
    if (!n || *n < 0 || *n >= static_cast<std::int64_t>(k_inventory_slot_count)) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(*n);
}

/// \brief Applies a `--voice-timer` marks field (SceneScript::offense_timers' grammar) to `row`.
/// \return false for an empty field, an unknown or repeated token, `dead` together with a
///   `flag<t>`, or a team out of 0..k_max_teams.
bool parseVoiceTimerMarks(std::string_view text, HudVoiceTimer& row) {
    if (text.empty()) return false;
    std::vector<std::string_view> seen;
    for (std::string_view const token : splitOnChar(text, ',')) {
        if (std::ranges::find(seen, token) != seen.end()) return false;
        bool const is_flag = token.size() == 5 && token.starts_with("flag");
        if (token == "bright") {
            row.bright = true;
        } else if (token == "dim") {
            row.blink_off = true;
        } else if (token == "dead") {
            if (row.mark != render::SpectatorStatus::k_none) return false;
            row.mark = render::SpectatorStatus::k_dead;
        } else if (is_flag) {
            char const digit = token[4];
            if (digit < '0' || digit - '0' > k_max_teams) return false;
            if (row.mark != render::SpectatorStatus::k_none) return false;
            row.mark = render::SpectatorStatus::k_flag;
            row.flag_team = static_cast<std::uint8_t>(digit - '0');
        } else {
            return false;
        }
        seen.push_back(token);
    }
    return true;
}

/// \brief Parses one `--voice-timer` value onto `script` (SceneScript::offense_timers' grammar).
/// \return false when `text` is malformed or its list already holds two rows.
bool parseVoiceTimer(std::string_view text, SceneScript& script) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (std::size_t colon = text.find(':'); colon != std::string_view::npos;
         colon = text.find(':', start)) {
        fields.emplace_back(text.substr(start, colon - start));
        start = colon + 1;
    }
    fields.emplace_back(text.substr(start));
    if (fields.size() != 4 && fields.size() != 5) return false;
    std::string_view const side = fields[0];
    bool const offense = side.starts_with("offense");
    if (!offense && !side.starts_with("defense")) return false;
    std::string_view const word = offense ? "offense" : "defense";
    std::string_view const team = side.substr(word.size());
    std::vector<HudVoiceTimer>* rows = offense ? &script.offense_timers : &script.defense_timers;
    if (!team.empty()) {
        if (team.size() != 1 || team[0] < '1' || team[0] > '4') return false;
        rows = &(offense ? script.team_offense_timers
                         : script.team_defense_timers)[static_cast<std::size_t>(team[0] - '1')];
    }
    if (rows->size() >= 2) return false;
    std::string const& digits = fields[3];
    if (digits.empty() ||
        !std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; })) {
        return false;
    }
    auto const seconds = parseI64(digits);
    if (!seconds || *seconds > 45) return false;
    HudVoiceTimer row;
    row.speaker_name = fields[1];
    row.what = fields[2];
    row.remaining_ns = *seconds * 1'000'000'000;
    row.alpha = *seconds == 0 ? 0.5f : 1.0f;
    if (fields.size() == 5 && !parseVoiceTimerMarks(fields[4], row)) return false;
    rows->push_back(std::move(row));
    return true;
}

/// \brief Parses one `--structure` value, or nullopt when malformed; see SceneStructureSpec.
std::optional<SceneStructureSpec> parseStructure(std::string_view text) {
    std::size_t const colon = text.find(':');
    if (colon == std::string_view::npos) return std::nullopt;
    std::string_view const kind = text.substr(0, colon);
    if (kind != "box" && kind != "wedge") return std::nullopt;
    std::vector<std::string_view> const parts = splitOnChar(text.substr(colon + 1), ',');
    if (parts.size() != 6 && parts.size() != 7) return std::nullopt;
    std::array<double, 7> numbers{};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        std::optional<double> const d = parseF64(std::string(parts[i]));
        if (!d || !std::isfinite(*d)) return std::nullopt;
        numbers[i] = *d;
    }
    if (numbers[3] <= 0.0 || numbers[4] <= 0.0 || numbers[5] <= 0.0) return std::nullopt;
    return SceneStructureSpec{
        .kind = kind == "box" ? SceneStructureKind::k_box : SceneStructureKind::k_wedge,
        .center_mm = Vec3d{numbers[0], numbers[1], numbers[2]},
        .half_extents_mm = Vec3d{numbers[3], numbers[4], numbers[5]},
        .yaw_deg = numbers[6]};
}

// Parses one `--do` element's action spec (everything before its `@ms`),
// already paired with its parsed `at_ms`.
std::variant<SceneAction, std::string> parseOneAction(std::string_view spec, std::int64_t at_ms) {
    std::vector<std::string_view> const tokens = splitOnChar(spec, ':');
    std::string_view const name = tokens[0];
    SceneAction action;
    action.at_ms = at_ms;

    auto const duration_arg = [&](std::string_view label) -> std::optional<std::string> {
        if (tokens.size() != 2) return std::string(label) + " needs a duration";
        auto const dur = parseI64(std::string(tokens[1]));
        if (!dur) return std::string(label) + ": invalid duration '" + std::string(tokens[1]) + "'";
        action.duration_ms = *dur;
        return std::nullopt;
    };

    if (name == "fire") {
        if (tokens.size() != 1) return std::string("fire takes no arguments");
        action.kind = SceneAction::Kind::k_fire;
    } else if (name == "fire_hold") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_fire_hold;
    } else if (name == "melee") {
        if (tokens.size() != 1) return std::string("melee takes no arguments");
        action.kind = SceneAction::Kind::k_melee;
    } else if (name == "melee_hold") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_melee_hold;
    } else if (name == "switch") {
        if (tokens.size() != 2) return std::string("switch needs a slot");
        auto const slot = parseI64(std::string(tokens[1]));
        if (!slot || *slot < 0 || *slot >= static_cast<std::int64_t>(k_inventory_slot_count)) {
            return "switch: slot '" + std::string(tokens[1]) + "' is out of range (0.." +
                   std::to_string(k_inventory_slot_count - 1) + ")";
        }
        action.kind = SceneAction::Kind::k_switch;
        action.slot = static_cast<int>(*slot);
    } else if (name == "throw") {
        if (tokens.size() != 1) return std::string("throw takes no arguments");
        action.kind = SceneAction::Kind::k_throw;
    } else if (name == "throw_hold") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_throw_hold;
    } else if (name == "jet") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_jet;
    } else if (name == "laser") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_laser;
    } else if (name == "jump") {
        if (tokens.size() != 1) return std::string("jump takes no arguments");
        action.kind = SceneAction::Kind::k_jump;
    } else if (name == "ski") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_ski;
    } else if (name == "attach") {
        if (auto const error = duration_arg(name)) return *error;
        action.kind = SceneAction::Kind::k_attach;
    } else if (name == "move") {
        if (tokens.size() != 3 || tokens[1].size() != 1 ||
            tokens[1].find_first_of("fblr") == std::string_view::npos) {
            return std::string("move needs a direction (f|b|l|r) and a duration");
        }
        auto const dur = parseI64(std::string(tokens[2]));
        if (!dur) return "move: invalid duration '" + std::string(tokens[2]) + "'";
        action.kind = SceneAction::Kind::k_move;
        action.move_dir = tokens[1][0];
        action.duration_ms = *dur;
    } else if (name == "dash") {
        if (tokens.size() != 1) return std::string("dash takes no arguments");
        action.kind = SceneAction::Kind::k_dash;
    } else if (name == "reload") {
        if (tokens.size() != 1) return std::string("reload takes no arguments");
        action.kind = SceneAction::Kind::k_reload;
    } else if (name == "thrust_z") {
        if (tokens.size() != 3 || tokens[1].size() != 1 ||
            tokens[1].find_first_of("ud") == std::string_view::npos) {
            return std::string("thrust_z needs a direction (u|d) and a duration");
        }
        auto const dur = parseI64(std::string(tokens[2]));
        if (!dur) return "thrust_z: invalid duration '" + std::string(tokens[2]) + "'";
        action.kind = SceneAction::Kind::k_thrust_z;
        action.move_dir = tokens[1][0];
        action.duration_ms = *dur;
    } else if (name == "aim_at") {
        if (tokens.size() != 2) return std::string("aim_at needs a target agent index");
        auto const target = parseI64(std::string(tokens[1]));
        if (!target || *target < 0) {
            return "aim_at: invalid target '" + std::string(tokens[1]) + "'";
        }
        action.kind = SceneAction::Kind::k_aim_at;
        action.target_agent = static_cast<int>(*target);
    } else if (name == "aim_lead") {
        if (tokens.size() != 2 && tokens.size() != 3) {
            return std::string("aim_lead needs a target agent index");
        }
        auto const target = parseI64(std::string(tokens[1]));
        if (!target || *target < 0) {
            return "aim_lead: invalid target '" + std::string(tokens[1]) + "'";
        }
        std::int64_t lag_ms = 0;
        if (tokens.size() == 3) {
            auto const lag = parseI64(std::string(tokens[2]));
            if (!lag || *lag < 0 || *lag > k_scene_aim_lag_max_ms) {
                return "aim_lead: invalid lag '" + std::string(tokens[2]) + "'";
            }
            lag_ms = *lag;
        }
        action.kind = SceneAction::Kind::k_aim_lead;
        action.target_agent = static_cast<int>(*target);
        action.aim_lag_ms = lag_ms;
    } else if (name == "aim_point") {
        std::optional<Vec3d> const point =
            tokens.size() == 2 ? parseTriple(tokens[1]) : std::nullopt;
        if (!point) return std::string("aim_point needs x,y,z");
        action.kind = SceneAction::Kind::k_aim_point;
        action.aim_point = *point;
    } else if (name == "look") {
        std::vector<std::string_view> const angles =
            tokens.size() == 2 ? splitOnChar(tokens[1], ',') : std::vector<std::string_view>{};
        if (angles.size() != 2) return std::string("look needs yaw_deg,pitch_deg");
        auto const yaw = parseF64(std::string(angles[0]));
        auto const pitch = parseF64(std::string(angles[1]));
        if (!yaw || !pitch) return "look: invalid angles '" + std::string(tokens[1]) + "'";
        action.kind = SceneAction::Kind::k_look;
        action.yaw_deg = *yaw;
        action.pitch_deg = *pitch;
    } else {
        return "unknown action '" + std::string(name) + "'";
    }
    return action;
}

// Splits an optional leading "<agent-index>:" prefix off `spec` -- recognized iff every character
// before the first ':' is a decimal digit, since every action name (fire, switch, aim_at,...) is
// alphabetic and never starts with one. Returns {0, spec} verbatim when there is no such prefix
// (including no ':' at all, e.g. plain "jump").
std::pair<int, std::string_view> splitAgentPrefix(std::string_view spec) {
    std::size_t const colon = spec.find(':');
    if (colon == std::string_view::npos) return {0, spec};
    std::string_view const head = spec.substr(0, colon);
    if (head.empty()) return {0, spec};
    for (char c : head) {
        if (c < '0' || c > '9') return {0, spec};
    }
    return {std::stoi(std::string(head)), spec.substr(colon + 1)};
}

// Splits `text` (a `--do` value) on the top-level commas that separate
// `spec@ms` elements -- NOT the comma inside a `look:yaw,pitch` spec, since
// that comma sits before the element's own `@`, while the separator commas
// only ever follow one (see the scan below).
std::variant<std::vector<SceneAction>, std::string> parseDoValue(std::string_view text) {
    std::vector<SceneAction> actions;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t const at_pos = text.find('@', pos);
        if (at_pos == std::string_view::npos) {
            return "--do element '" + std::string(text.substr(pos)) + "' is missing '@ms'";
        }
        std::string_view const raw_spec = text.substr(pos, at_pos - pos);
        std::size_t const comma_pos = text.find(',', at_pos + 1);
        std::string_view const ms_text = comma_pos == std::string_view::npos
                                             ? text.substr(at_pos + 1)
                                             : text.substr(at_pos + 1, comma_pos - (at_pos + 1));
        auto const ms = parseI64(std::string(ms_text));
        if (!ms) return "--do time '" + std::string(ms_text) + "' is not an integer";
        auto const [agent_index, spec] = splitAgentPrefix(raw_spec);
        auto action_or_error = parseOneAction(spec, *ms);
        if (std::holds_alternative<std::string>(action_or_error)) {
            return std::get<std::string>(action_or_error);
        }
        SceneAction action = std::get<SceneAction>(action_or_error);
        action.agent = agent_index;
        actions.push_back(action);
        pos = comma_pos == std::string_view::npos ? text.size() : comma_pos + 1;
    }
    return actions;
}

// Parses one `--agent <k=v>[,<k=v>...]` value into a SceneAgentSpec; see scene_script.hpp's own
// grammar doc on SceneScript::agents/parseSceneArgs.
std::variant<SceneAgentSpec, std::string> parseAgentSpec(std::string_view value) {
    SceneAgentSpec spec;
    for (std::string_view pair : splitOnChar(value, ',')) {
        std::size_t const eq = pair.find('=');
        if (eq == std::string_view::npos) {
            return "--agent: bad key=value '" + std::string(pair) + "'";
        }
        std::string_view const key = pair.substr(0, eq);
        std::string_view const val = pair.substr(eq + 1);
        if (key == "suit") {
            std::optional<suit::SuitType> const parsed = suit::suitFromName(val);
            if (!parsed) return "--agent: unknown suit '" + std::string(val) + "'";
            spec.suit = *parsed;
        } else if (key == "loadout") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 0 || *n > 9) {
                return "--agent: loadout '" + std::string(val) + "' is out of range (0..9)";
            }
            spec.loadout_index = static_cast<int>(*n);
        } else if (key == "weapons") {
            std::vector<std::string_view> const tokens = splitOnChar(val, ';');
            if (tokens.size() > k_inventory_slot_count) {
                return "--agent: at most " + std::to_string(k_inventory_slot_count) +
                       " weapon slots";
            }
            std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
            weapons.fill(weapon::WeaponType::k_none);
            for (std::size_t i = 0; i < tokens.size(); ++i) {
                std::string const token(tokens[i]);
                weapon::WeaponType const weapon =
                    weapon::weaponFromName(token).value_or(weapon::WeaponType::k_none);
                if (weapon == weapon::WeaponType::k_none && token != "none") {
                    return "--agent: unknown weapon '" + token + "'";
                }
                weapons[i] = weapon;
            }
            spec.weapons = weapons;
        } else if (key == "arm") {
            if (val == "grenade") {
                spec.arm_item = ArmItem::k_grenade;
            } else if (val == "protector") {
                spec.arm_item = ArmItem::k_protector_turret;
            } else if (val == "marker") {
                spec.arm_item = ArmItem::k_marker_turret;
            } else if (val == "weapon") {
                spec.arm_item = ArmItem::k_weapon;
            } else if (val == "grapple") {
                spec.arm_item = ArmItem::k_grapple;
            } else {
                return "--agent: unknown arm '" + std::string(val) + "'";
            }
        } else if (key == "grenade") {
            std::size_t const colon = val.find(':');
            if (colon == std::string_view::npos) {
                return std::string("--agent: grenade needs chassis:payload");
            }
            spec.grenade = strictArmThrow(val.substr(0, colon), val.substr(colon + 1));
            if (!spec.grenade) return "--agent: unknown grenade '" + std::string(val) + "'";
        } else if (key == "slot") {
            spec.slot = parseSlot(std::string(val));
            if (!spec.slot) return "--agent: invalid slot '" + std::string(val) + "'";
        } else if (key == "x") {
            auto const d = parseF64(std::string(val));
            if (!d) return "--agent: invalid x '" + std::string(val) + "'";
            spec.x_mm = *d;
        } else if (key == "y") {
            auto const d = parseF64(std::string(val));
            if (!d) return "--agent: invalid y '" + std::string(val) + "'";
            spec.y_mm = *d;
        } else if (key == "z") {
            auto const d = parseF64(std::string(val));
            if (!d) return "--agent: invalid z '" + std::string(val) + "'";
            spec.z_mm = *d;
        } else if (key == "name") {
            if (val.empty() || val.size() > k_scene_name_max_bytes) {
                return "--agent: invalid name '" + std::string(val) + "'";
            }
            spec.name = std::string(val);
        } else if (key == "team") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 0 || *n > 4) {
                return "--agent: team '" + std::string(val) + "' is out of range (0..4)";
            }
            spec.team = static_cast<int>(*n);
        } else if (key == "yaw") {
            auto const d = parseF64(std::string(val));
            if (!d) return "--agent: invalid yaw '" + std::string(val) + "'";
            spec.yaw_deg = *d;
        } else if (key == "pitch") {
            auto const d = parseF64(std::string(val));
            if (!d || !(*d >= -89.0 && *d <= 89.0)) {
                return "invalid --agent pitch '" + std::string(val) + "'";
            }
            spec.pitch_deg = *d;
        } else if (key == "body") {
            std::optional<SceneColor> const color = parseHexColor(val);
            if (!color) return "invalid --agent body '" + std::string(val) + "'";
            spec.body_color = *color;
        } else if (key == "effect") {
            std::optional<SceneColor> const color = parseHexColor(val);
            if (!color) return "invalid --agent effect '" + std::string(val) + "'";
            spec.effect_color = *color;
        } else if (key == "gender") {
            std::optional<Gender> const gender = genderFromName(val);
            if (!gender) return "--agent: unknown gender '" + std::string(val) + "'";
            spec.gender = *gender;
        } else if (key == "flag") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 0 || *n > 4) {
                return "--agent: flag '" + std::string(val) + "' is out of range (0..4)";
            }
            spec.flag_team = static_cast<int>(*n);
        } else if (key == "armor") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 1 || *n > 100) {
                return "--agent: invalid armor '" + std::string(val) + "'";
            }
            spec.armor_pct = static_cast<int>(*n);
        } else if (key == "energy") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 0 || *n > 100) {
                return "--agent: invalid energy '" + std::string(val) + "'";
            }
            spec.energy_pct = static_cast<int>(*n);
        } else if (key == "shield") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 0 || *n > 100) {
                return "--agent: invalid shield '" + std::string(val) + "'";
            }
            spec.shield_pct = static_cast<int>(*n);
        } else if (key == "hold") {
            auto const n = parseI64(std::string(val));
            if (!n || *n < 1 || *n > 10000) {
                return "--agent: invalid hold '" + std::string(val) + "'";
            }
            spec.hold_ms = static_cast<int>(*n);
        } else {
            return "--agent: unknown key '" + std::string(key) + "'";
        }
    }
    return spec;
}

/// \brief The phase `--match-phase` names: "warmup", "live" or "intermission"; else nullopt.
std::optional<MatchPhase> scenePhaseFromName(std::string_view name) {
    if (name == "warmup") return MatchPhase::k_warmup;
    if (name == "live") return MatchPhase::k_live;
    if (name == "intermission") return MatchPhase::k_intermission;
    return std::nullopt;
}

/// \brief The SceneMatchBanner whose enumerator name without `k_` equals `name`; else nullopt.
std::optional<SceneMatchBanner> sceneBannerFromName(std::string_view name) {
    static constexpr std::array<std::pair<std::string_view, SceneMatchBanner>, 11> k_tokens{{
        {"round_start", SceneMatchBanner::k_round_start},
        {"round_won", SceneMatchBanner::k_round_won},
        {"round_lost", SceneMatchBanner::k_round_lost},
        {"round_draw", SceneMatchBanner::k_round_draw},
        {"match_won", SceneMatchBanner::k_match_won},
        {"match_lost", SceneMatchBanner::k_match_lost},
        {"up_next", SceneMatchBanner::k_up_next},
        {"eliminated", SceneMatchBanner::k_eliminated},
        {"opponent_down", SceneMatchBanner::k_opponent_down},
        {"overtime", SceneMatchBanner::k_overtime},
        {"go", SceneMatchBanner::k_go},
    }};
    for (auto const& [token, banner] : k_tokens) {
        if (token == name) return banner;
    }
    return std::nullopt;
}

}  // namespace

std::optional<SceneColor> parseHexColor(std::string_view text) {
    if (!text.empty() && text.front() == '#') text.remove_prefix(1);
    if (text.size() != 6) return std::nullopt;
    std::array<int, 3> channels{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::optional<int> const hi = hexDigit(text[i * 2]);
        std::optional<int> const lo = hexDigit(text[(i * 2) + 1]);
        if (!hi || !lo) return std::nullopt;
        channels[i] = (*hi * 16) + *lo;
    }
    return SceneColor{channels[0], channels[1], channels[2]};
}

ui::VoiceMenuAvailability stagedVoiceAvailability(SceneScript const& script) {
    ui::VoiceMenuAvailability available = ui::voiceMenuAvailability(script.poll);
    available.role = script.voice_role;
    return available;
}

std::variant<SceneScript, std::string> parseSceneArgs(std::vector<std::string_view> const& args) {
    SceneScript script;
    bool third_port_given = false;
    bool funnel_stage_given = false;
    bool match_mode_given = false;
    bool match_phase_given = false;
    bool have_out = false;
    // Agents[0] (the ego) is assembled from these plus the existing
    // suit/loadout/weapons/arm-item/ego-team fields only after the whole argv has been scanned
    // (--spawn-xy may appear before or after any other flag); agents[1..] are collected here in
    // argv order as each --agent is seen.
    double ego_x_mm = 0.0;
    double ego_y_mm = 0.0;
    std::optional<double> ego_z_mm;
    std::optional<std::uint8_t> ego_slot;
    std::optional<int> ego_armor_pct;
    std::optional<int> ego_energy_pct;
    std::optional<int> ego_shield_pct;
    int ego_flag_team = 0;
    Gender ego_gender = Gender::k_male;
    bool camera_given = false;
    std::vector<SceneAgentSpec> scripted_agents;
    std::optional<std::string> camera_agent_text;

    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const flag = args[i];
        if (flag == "--debug-panel") {
            script.debug_panel = true;
            continue;
        }
        if (flag == "--debug-overlay") {
            script.debug_overlay = true;
            continue;
        }
        if (flag == "--deployables") {
            script.deployables = true;
            continue;
        }
        if (flag == "--flags") {
            script.flags = true;
            continue;
        }
        if (flag == "--match") {
            script.match = true;
            continue;
        }
        if (flag == "--flag-dropped") {
            script.flag_dropped = true;
            continue;
        }
        if (flag == "--verify-determinism") {
            script.verify_determinism = true;
            continue;
        }
        if (flag == "--laser") {
            script.laser = true;
            continue;
        }
        if (flag == "--gpu-debug") {
            script.gpu_debug = true;
            continue;
        }
        if (flag == "--knowledge") {
            script.knowledge = true;
            continue;
        }
        if (flag == "--spectator-hud") {
            script.spectator_hud = true;
            continue;
        }
        if (flag == "--pov-hud") {
            script.pov_hud = true;
            continue;
        }
        if (flag == "--playback-paused") {
            script.playback_paused = true;
            continue;
        }
        if (flag == "--scoreboard") {
            script.scoreboard = true;
            continue;
        }
        if (flag == "--scoreboard-large") {
            script.scoreboard_large = true;
            continue;
        }
        if (flag == "--menu-advanced") {
            script.menu_advanced = true;
            continue;
        }
        if (flag == "--profile-fixture") {
            script.profile_fixture = true;
            continue;
        }
        if (flag == "--death-prompt-blink") {
            script.death_prompt_blink = true;
            continue;
        }
        if (i + 1 >= args.size()) return "'" + std::string(flag) + "' needs a value";
        std::string_view const value = args[++i];

        if (flag == "--out") {
            script.out_dir = std::string(value);
            have_out = true;
        } else if (flag == "--map") {
            script.map_name = std::string(value);
        } else if (flag == "--suit") {
            std::optional<suit::SuitType> const parsed = suit::suitFromName(value);
            if (!parsed) return "unknown --suit '" + std::string(value) + "'";
            script.suit = *parsed;
        } else if (flag == "--name") {
            if (value.empty() || value.size() > k_scene_name_max_bytes) {
                return "invalid --name '" + std::string(value) + "'";
            }
            script.name = std::string(value);
        } else if (flag == "--match-mode") {
            std::optional<ModeKind> const parsed = modeKindFromName(value);
            if (!parsed) return "unknown --match-mode '" + std::string(value) + "'";
            script.match_mode = *parsed;
            match_mode_given = true;
        } else if (flag == "--match-phase") {
            std::optional<MatchPhase> const parsed = scenePhaseFromName(value);
            if (!parsed) return "unknown --match-phase '" + std::string(value) + "'";
            script.match_phase = *parsed;
            match_phase_given = true;
        } else if (flag == "--match-banner") {
            std::optional<SceneMatchBanner> const parsed = sceneBannerFromName(value);
            if (!parsed) return "unknown --match-banner '" + std::string(value) + "'";
            script.match_banner = *parsed;
        } else if (flag == "--ego-team") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > 4) return std::string("--ego-team must be 0..4");
            script.ego_team = static_cast<int>(*n);
        } else if (flag == "--armor") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 1 || *n > 100) return "invalid --armor '" + std::string(value) + "'";
            ego_armor_pct = static_cast<int>(*n);
        } else if (flag == "--energy") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > 100) return "invalid --energy '" + std::string(value) + "'";
            ego_energy_pct = static_cast<int>(*n);
        } else if (flag == "--shield") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > 100) return "invalid --shield '" + std::string(value) + "'";
            ego_shield_pct = static_cast<int>(*n);
        } else if (flag == "--ego-flag") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > 4) return "invalid --ego-flag '" + std::string(value) + "'";
            ego_flag_team = static_cast<int>(*n);
        } else if (flag == "--gender") {
            std::optional<Gender> const gender = genderFromName(value);
            if (!gender) return "unknown --gender '" + std::string(value) + "'";
            ego_gender = *gender;
        } else if (flag == "--loadout") {
            if (value == "default") {
                script.loadout_index = 0;
            } else {
                auto const n = parseI64(std::string(value));
                if (!n || *n < 1 || *n > 9) return "unknown --loadout '" + std::string(value) + "'";
                script.loadout_index = static_cast<int>(*n);
            }
        } else if (flag == "--slot") {
            ego_slot = parseSlot(std::string(value));
            if (!ego_slot) return "invalid --slot '" + std::string(value) + "'";
        } else if (flag == "--structure") {
            std::optional<SceneStructureSpec> const structure = parseStructure(value);
            if (!structure) return "invalid --structure '" + std::string(value) + "'";
            script.structures.push_back(*structure);
        } else if (flag == "--backend") {
            if (value == "2d") {
                script.backend = SceneBackend::k_2d;
            } else if (value == "3d") {
                script.backend = SceneBackend::k_3d;
            } else {
                return "unknown --backend '" + std::string(value) + "'";
            }
        } else if (flag == "--hit-marker") {
            if (value == "confirmed") {
                script.hit_marker = SceneHitMarker::k_confirmed;
            } else if (value == "blocked") {
                script.hit_marker = SceneHitMarker::k_blocked;
            } else if (value == "predicted") {
                script.hit_marker = SceneHitMarker::k_predicted;
            } else if (value == "both") {
                script.hit_marker = SceneHitMarker::k_both;
            } else {
                return "unknown --hit-marker '" + std::string(value) + "'";
            }
        } else if (flag == "--debug-tab") {
            if (value == "player") {
                script.debug_tab = SceneDebugTab::k_player;
            } else if (value == "timing") {
                script.debug_tab = SceneDebugTab::k_timing;
            } else if (value == "controls") {
                script.debug_tab = SceneDebugTab::k_controls;
            } else {
                return "unknown --debug-tab '" + std::string(value) + "'";
            }
        } else if (flag == "--connect-seconds") {
            auto const d = parseF64(std::string(value));
            if (!d || !std::isfinite(*d) || *d < 0.0) {
                return "invalid --connect-seconds '" + std::string(value) + "'";
            }
            script.connect_seconds = *d;
        } else if (flag == "--death-prompt") {
            if (value == "ready") {
                script.death_prompt = SceneDeathPrompt{.ready = true};
            } else {
                constexpr std::int64_t k_half_tenth_second_ns = 50'000'000;
                constexpr std::int64_t k_max_hold_left_ms =
                    (std::numeric_limits<std::int64_t>::max() - k_half_tenth_second_ns) / 1'000'000;
                auto const n = parseI64(std::string(value));
                if (!n || *n < 0 || *n > k_max_hold_left_ms) {
                    return "invalid --death-prompt '" + std::string(value) + "'";
                }
                script.death_prompt = SceneDeathPrompt{.hold_left_ms = *n};
            }
        } else if (flag == "--death-cam") {
            std::vector<std::string_view> const parts = splitOnChar(value, ',');
            std::optional<std::int64_t> const elapsed =
                parts.size() == 2 ? parseI64(std::string(parts[0])) : std::nullopt;
            std::optional<std::int64_t> const hold =
                parts.size() == 2 ? parseI64(std::string(parts[1])) : std::nullopt;
            constexpr std::int64_t k_max_ms = std::numeric_limits<std::int64_t>::max() / 1'000'000;
            if (!elapsed || !hold || *elapsed < 0 || *hold < 0 || *elapsed > k_max_ms ||
                *hold > k_max_ms) {
                return "invalid --death-cam '" + std::string(value) + "'";
            }
            script.death_cam = SceneDeathCam{.elapsed_ms = *elapsed, .hold_ms = *hold};
        } else if (flag == "--death-point") {
            std::optional<Vec3d> const point = parseTriple(value);
            if (!point) return "invalid --death-point '" + std::string(value) + "'";
            script.death_point = *point;
        } else if (flag == "--death-yaw") {
            auto const d = parseF64(std::string(value));
            if (!d || !std::isfinite(*d)) return "invalid --death-yaw '" + std::string(value) + "'";
            script.death_yaw = *d;
        } else if (flag == "--killcam-label") {
            if (value.empty()) return std::string("invalid --killcam-label ''");
            script.killcam_label = std::string(value);
        } else if (flag == "--camera") {
            camera_given = true;
            if (value == "front") {
                script.camera = SceneCamera::k_front;
            } else if (value == "side") {
                script.camera = SceneCamera::k_side;
            } else if (value == "back") {
                script.camera = SceneCamera::k_back;
            } else if (value == "top") {
                script.camera = SceneCamera::k_top;
            } else if (value == "first") {
                script.camera = SceneCamera::k_first;
            } else if (value == "third") {
                script.camera = SceneCamera::k_third;
            } else if (value == "free") {
                script.camera = SceneCamera::k_free;
            } else {
                return "unknown --camera '" + std::string(value) + "'";
            }
        } else if (flag == "--camera-at") {
            std::optional<Vec3d> const point = parseTriple(value);
            if (!point) return "invalid --camera-at '" + std::string(value) + "'";
            script.camera_at = *point;
        } else if (flag == "--rubber-patch") {
            std::optional<Vec3d> const point = parseTriple(value);
            if (!point) return "invalid --rubber-patch '" + std::string(value) + "'";
            script.rubber_patches.push_back(*point);
        } else if (flag == "--look-at") {
            std::optional<Vec3d> const point = parseTriple(value);
            if (!point) return "invalid --look-at '" + std::string(value) + "'";
            script.look_at = *point;
        } else if (flag == "--camera-frame") {
            if (value == "body") {
                script.camera_frame = SceneCameraFrame::k_body;
            } else if (value == "world") {
                script.camera_frame = SceneCameraFrame::k_world;
            } else {
                return "unknown --camera-frame '" + std::string(value) + "'";
            }
        } else if (flag == "--camera-agent") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > std::numeric_limits<int>::max()) {
                return "invalid --camera-agent '" + std::string(value) + "'";
            }
            script.camera_agent = static_cast<int>(*n);
            camera_agent_text = std::string(value);
        } else if (flag == "--body-color") {
            std::optional<SceneColor> const color = parseHexColor(value);
            if (!color) return "invalid --body-color '" + std::string(value) + "'";
            script.body_color = *color;
        } else if (flag == "--effect-color") {
            std::optional<SceneColor> const color = parseHexColor(value);
            if (!color) return "invalid --effect-color '" + std::string(value) + "'";
            script.effect_color = *color;
        } else if (flag == "--spawn") {
            if (value == "ground") {
                script.spawn = SceneSpawn::k_ground;
            } else if (value == "air") {
                script.spawn = SceneSpawn::k_air;
            } else {
                return "unknown --spawn '" + std::string(value) + "'";
            }
        } else if (flag == "--distance") {
            auto const d = parseF64(std::string(value));
            if (!d || *d <= 0.0) return "invalid --distance '" + std::string(value) + "'";
            script.distance_mm = *d;
        } else if (flag == "--predict") {
            if (script.predict_agent.has_value()) return std::string("--predict given twice");
            auto const n = parseI64(std::string(value));
            if (!n || *n < std::numeric_limits<int>::min() ||
                *n > std::numeric_limits<int>::max()) {
                return "invalid --predict '" + std::string(value) + "'";
            }
            script.predict_agent = static_cast<int>(*n);
        } else if (flag == "--third-port") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 1 || *n > 3) return std::string("--third-port must be 1, 2 or 3");
            script.third_port = static_cast<int>(*n);
            third_port_given = true;
        } else if (flag == "--fov") {
            auto const d = parseF64(std::string(value));
            if (!d || *d <= 0.0 || *d >= 180.0) return "invalid --fov '" + std::string(value) + "'";
            script.fov_deg = *d;
        } else if (flag == "--agent-frac") {
            auto const d = parseF64(std::string(value));
            if (!d || !(*d >= 0.0 && *d <= 1.0)) {
                return "invalid --agent-frac '" + std::string(value) + "'";
            }
            script.agent_frac = *d;
        } else if (flag == "--suit-model") {
            std::optional<render::SuitModel> const model = render::suitModelFromToken(value);
            if (!model) return "unknown --suit-model '" + std::string(value) + "'";
            script.suit_model = *model;
        } else if (flag == "--mesh-quality") {
            std::optional<render::MeshQuality> const quality = render::meshQualityFromToken(value);
            if (!quality) return "unknown --mesh-quality '" + std::string(value) + "'";
            script.mesh_quality = *quality;
        } else if (flag == "--self-view") {
            std::optional<render::SelfView> const view = render::selfViewFromToken(value);
            if (!view) return "unknown --self-view '" + std::string(value) + "'";
            script.self_view = *view;
        } else if (flag == "--mesh-armor") {
            if (value != "on" && value != "off") {
                return "unknown --mesh-armor '" + std::string(value) + "'";
            }
            script.mesh_armor = value == "on";
        } else if (flag == "--mesh-view") {
            std::optional<render::MeshView> const view = render::meshViewFromToken(value);
            if (!view) return "unknown --mesh-view '" + std::string(value) + "'";
            script.mesh_view = *view;
        } else if (flag == "--body-motion") {
            if (value != "on" && value != "off") {
                return "unknown --body-motion '" + std::string(value) + "'";
            }
            script.body_motion = value == "on";
        } else if (flag == "--death-debris") {
            if (value != "on" && value != "off") {
                return "unknown --death-debris '" + std::string(value) + "'";
            }
            script.death_debris = value == "on";
        } else if (flag == "--glow-percent") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > render::k_glow_percent_max) {
                return "invalid --glow-percent '" + std::string(value) + "'";
            }
            script.glow_percent = static_cast<int>(*n);
        } else if (flag == "--tilt-percent") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0 || *n > 100) {
                return "invalid --tilt-percent '" + std::string(value) + "'";
            }
            script.tilt_percent = static_cast<int>(*n);
        } else if (flag == "--size") {
            std::size_t const x_pos = value.find('x');
            if (x_pos == std::string_view::npos)
                return "invalid --size '" + std::string(value) + "'";
            auto const w = parseI64(std::string(value.substr(0, x_pos)));
            auto const h = parseI64(std::string(value.substr(x_pos + 1)));
            if (!w || !h || *w <= 0 || *h <= 0)
                return "invalid --size '" + std::string(value) + "'";
            script.width = static_cast<int>(*w);
            script.height = static_cast<int>(*h);
        } else if (flag == "--at") {
            for (std::string_view const part : splitOnChar(value, ',')) {
                auto const ms = parseI64(std::string(part));
                if (!ms) return "invalid --at value '" + std::string(part) + "'";
                script.shots_ms.push_back(*ms);
            }
        } else if (flag == "--bench-frames") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 1 || *n > 100000)
                return "invalid --bench-frames '" + std::string(value) + "'";
            script.bench_frames = static_cast<int>(*n);
        } else if (flag == "--bench-from") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < k_scene_bench_warmup_frames * k_scene_tick_ms ||
                *n % k_scene_tick_ms != 0)
                return "invalid --bench-from '" + std::string(value) + "'";
            script.bench_from_ms = *n;
        } else if (flag == "--spectator-rows") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 1 || *n > 16)
                return "invalid --spectator-rows '" + std::string(value) + "'";
            script.spectator_rows = static_cast<int>(*n);
        } else if (flag == "--scoreboard-spectators") {
            std::vector<std::string_view> const parts = splitOnChar(value, ',');
            std::optional<std::int64_t> const count = parseI64(std::string(parts[0]));
            bool const open = parts.size() == 2 && parts[1] == "open";
            if (!count || *count < 1 || *count > k_scene_spectators_max ||
                (parts.size() != 1 && !open)) {
                return "invalid --scoreboard-spectators '" + std::string(value) + "'";
            }
            script.scoreboard_spectators =
                SceneSpectators{.count = static_cast<int>(*count), .open = open};
        } else if (flag == "--playback") {
            std::size_t const slash = value.find('/');
            if (slash == std::string_view::npos) {
                return "invalid --playback '" + std::string(value) + "'";
            }
            auto const pos = parseI64(std::string(value.substr(0, slash)));
            auto const end = parseI64(std::string(value.substr(slash + 1)));
            if (!pos || !end || *end <= 0 || *pos < 0 || *pos > *end) {
                return "invalid --playback '" + std::string(value) + "'";
            }
            script.playback_s = std::pair<std::int64_t, std::int64_t>{*pos, *end};
        } else if (flag == "--playback-speed") {
            auto const n = parseI64(std::string(value));
            if (!n || *n == 0 || *n < -10000 || *n > 10000) {
                return "invalid --playback-speed '" + std::string(value) + "'";
            }
            script.playback_percent = static_cast<int>(*n);
        } else if (flag == "--hud") {
            script.hud_source = std::string(value);
        } else if (flag == "--voice-menu") {
            script.voice_menu = std::string(value);
        } else if (flag == "--voice-role") {
            if (value == "flex") {
                script.voice_role = PlayerRole::k_flex;
            } else if (value == "capper") {
                script.voice_role = PlayerRole::k_capper;
            } else if (value == "offense") {
                script.voice_role = PlayerRole::k_offense;
            } else if (value == "defense") {
                script.voice_role = PlayerRole::k_defense;
            } else if (value == "on_flag") {
                script.voice_role = PlayerRole::k_on_flag;
            } else {
                return "unknown --voice-role '" + std::string(value) + "'";
            }
        } else if (flag == "--voice-timer") {
            if (!parseVoiceTimer(value, script)) {
                return "invalid --voice-timer '" + std::string(value) + "'";
            }
        } else if (flag == "--poll") {
            if (value == "vote") {
                script.poll.vote =
                    VotePoll{"map drop (ctf)", 2, 2, 9, 5, PollBallot::k_none, 21000};
            } else if (value == "ready") {
                script.poll.ready = ReadyPoll{{{1, 3, 1}, {2, 2, 2}}, false, true};
            } else {
                return "unknown --poll '" + std::string(value) + "'";
            }
        } else if (flag == "--menu") {
            if (value == "config") {
                script.menu = SceneMenu::k_config;
            } else if (value == "loadout") {
                script.menu = SceneMenu::k_loadout;
            } else if (value == "map-select") {
                script.menu = SceneMenu::k_map_select;
            } else if (value == "connecting") {
                script.menu = SceneMenu::k_connecting;
            } else {
                return "unknown --menu '" + std::string(value) + "'";
            }
        } else if (flag == "--funnel-stage") {
            if (value == "team") {
                script.funnel_stage = SceneFunnelStage::k_team;
            } else if (value == "loadout") {
                script.funnel_stage = SceneFunnelStage::k_loadout;
            } else if (value == "spawn") {
                script.funnel_stage = SceneFunnelStage::k_spawn;
            } else if (value == "reopen") {
                script.funnel_stage = SceneFunnelStage::k_reopen;
            } else {
                return "invalid --funnel-stage '" + std::string(value) + "'";
            }
            funnel_stage_given = true;
        } else if (flag == "--funnel-hover") {
            auto const team = parseI64(std::string(value));
            if (!team || *team < 1 || *team > 4) {
                return "invalid --funnel-hover '" + std::string(value) + "'";
            }
            script.funnel_hover = static_cast<std::uint8_t>(*team);
        } else if (flag == "--menu-tab") {
            script.menu_tab = std::string(value);
        } else if (flag == "--menu-focus") {
            if (value == "melee") {
                script.menu_focus = InventorySlot::k_melee;
            } else if (value == "weapon_1") {
                script.menu_focus = InventorySlot::k_weapon_1;
            } else if (value == "weapon_2") {
                script.menu_focus = InventorySlot::k_weapon_2;
            } else if (value == "weapon_3") {
                script.menu_focus = InventorySlot::k_weapon_3;
            } else if (value == "weapon_4") {
                script.menu_focus = InventorySlot::k_weapon_4;
            } else if (value == "arm") {
                script.menu_focus = InventorySlot::k_arm;
            } else {
                return "unknown --menu-focus '" + std::string(value) + "'";
            }
        } else if (flag == "--arm-item") {
            if (value == "grenade") {
                script.arm_item = ArmItem::k_grenade;
            } else if (value == "protector") {
                script.arm_item = ArmItem::k_protector_turret;
            } else if (value == "marker") {
                script.arm_item = ArmItem::k_marker_turret;
            } else if (value == "weapon") {
                script.arm_item = ArmItem::k_weapon;
            } else if (value == "grapple") {
                script.arm_item = ArmItem::k_grapple;
            } else {
                return "unknown --arm-item '" + std::string(value) + "'";
            }
        } else if (flag == "--grenade") {
            std::size_t const colon = value.find(':');
            if (colon == std::string_view::npos) {
                return std::string("--grenade needs chassis:payload");
            }
            script.grenade = strictArmThrow(value.substr(0, colon), value.substr(colon + 1));
            if (!script.grenade) return "unknown --grenade '" + std::string(value) + "'";
        } else if (flag == "--weapons") {
            std::vector<std::string_view> const tokens = splitOnChar(value, ',');
            if (tokens.size() > k_inventory_slot_count) {
                return "--weapons: at most " + std::to_string(k_inventory_slot_count) + " slots";
            }
            std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
            weapons.fill(weapon::WeaponType::k_none);
            for (std::size_t i = 0; i < tokens.size(); ++i) {
                std::string const token(tokens[i]);
                weapon::WeaponType const weapon =
                    weapon::weaponFromName(token).value_or(weapon::WeaponType::k_none);
                if (weapon == weapon::WeaponType::k_none && token != "none") {
                    return "unknown weapon '" + token + "'";
                }
                weapons[i] = weapon;
            }
            script.weapons = weapons;
        } else if (flag == "--flag-ahead") {
            auto const d = parseF64(std::string(value));
            if (!d || *d <= 0.0) return "invalid --flag-ahead '" + std::string(value) + "'";
            script.flag_ahead_mm = *d;
        } else if (flag == "--zone-owner") {
            auto const team = parseI64(std::string(value));
            if (!team || *team < 0 || *team > k_max_teams) {
                return "invalid --zone-owner '" + std::string(value) + "'";
            }
            script.zone_owner = static_cast<int>(*team);
        } else if (flag == "--box") {
            auto const d = parseF64(std::string(value));
            if (!d || *d <= 0.0) return "invalid --box '" + std::string(value) + "'";
            script.box_ahead_mm = *d;
        } else if (flag == "--pole") {
            std::vector<std::string_view> const tokens = splitOnChar(value, ',');
            std::string const invalid = "invalid --pole '" + std::string(value) + "'";
            if (tokens.size() != 1 && tokens.size() != 3) return invalid;
            std::vector<double> numbers;
            for (std::string_view const token : tokens) {
                auto const d = parseF64(std::string(token));
                if (!d || *d <= 0.0) return invalid;
                numbers.push_back(*d);
            }
            PoleSpec pole;
            pole.distance_mm = numbers[0];
            if (numbers.size() == 3) {
                pole.radius_mm = numbers[1];
                pole.height_mm = numbers[2];
            }
            script.pole = pole;
        } else if (flag == "--box-yaw") {
            auto const d = parseF64(std::string(value));
            if (!d) return "invalid --box-yaw '" + std::string(value) + "'";
            script.box_yaw_deg = *d;
        } else if (flag == "--box-style") {
            std::vector<std::string_view> const tokens = splitOnChar(value, ',');
            if (tokens.size() != 3) {
                return std::string(
                    "--box-style needs exactly 3 comma-separated colours (fill,grid,outline)");
            }
            std::array<std::optional<std::array<float, 4>>*, 3> const dests = {
                &script.box_style.fill_color, &script.box_style.grid_color,
                &script.box_style.outline_color};
            for (std::size_t i = 0; i < 3; ++i) {
                auto parsed = parseBoxStyleColor(tokens[i]);
                if (std::holds_alternative<std::string>(parsed)) {
                    return "--box-style: " + std::get<std::string>(parsed);
                }
                *dests[i] = std::get<std::optional<std::array<float, 4>>>(parsed);
            }
        } else if (flag == "--do") {
            auto parsed = parseDoValue(value);
            if (std::holds_alternative<std::string>(parsed)) return std::get<std::string>(parsed);
            for (SceneAction const& action : std::get<std::vector<SceneAction>>(parsed)) {
                script.actions.push_back(action);
            }
        } else if (flag == "--agent") {
            auto parsed = parseAgentSpec(value);
            if (std::holds_alternative<std::string>(parsed)) return std::get<std::string>(parsed);
            scripted_agents.push_back(std::get<SceneAgentSpec>(parsed));
        } else if (flag == "--spawn-xy") {
            std::vector<std::string_view> const parts = splitOnChar(value, ',');
            if (parts.size() != 2 && parts.size() != 3) {
                return "invalid --spawn-xy '" + std::string(value) + "'";
            }
            std::array<double, 3> numbers{};
            for (std::size_t part = 0; part < parts.size(); ++part) {
                auto const d = parseF64(std::string(parts[part]));
                if (!d || !std::isfinite(*d)) {
                    return "invalid --spawn-xy '" + std::string(value) + "'";
                }
                numbers[part] = *d;
            }
            ego_x_mm = numbers[0];
            ego_y_mm = numbers[1];
            ego_z_mm = parts.size() == 3 ? std::optional<double>(numbers[2]) : std::nullopt;
        } else if (flag == "--trace") {
            script.trace_path = std::string(value);
        } else if (flag == "--digest") {
            script.digest_path = std::string(value);
        } else if (flag == "--until") {
            auto const n = parseI64(std::string(value));
            if (!n || *n < 0) return "invalid --until '" + std::string(value) + "'";
            script.until_ms = *n;
        } else {
            return "unknown argument '" + std::string(flag) + "'";
        }
    }

    if (!have_out) return std::string("--out is required");
    if (script.weapons.has_value()) {
        Loadout loadout{script.suit, *script.weapons};
        setArmChoices(loadout, script.arm_item.value_or(ArmItem::k_grenade),
                      weapon::ImpactBehavior::k_bouncy, weapon::PayloadType::k_explosive,
                      loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)]);
        if (!validateLoadout(loadout)) {
            return "--weapons do not fit suit " + std::string(suit::displayName(script.suit));
        }
    }
    if (third_port_given && script.camera != SceneCamera::k_third) {
        return std::string("--third-port needs --camera third");
    }
    if (script.camera != SceneCamera::k_free) {
        if (script.camera_at.has_value()) return std::string("--camera-at needs --camera free");
        if (script.look_at.has_value()) return std::string("--look-at needs --camera free");
    } else if (!script.camera_at.has_value() || !script.look_at.has_value()) {
        return std::string("--camera free needs --camera-at and --look-at");
    }
    if (script.death_cam.has_value() && script.camera != SceneCamera::k_first &&
        script.camera != SceneCamera::k_third) {
        return std::string("--death-cam needs --camera first or third");
    }
    if (!script.death_cam.has_value() &&
        (script.death_point.has_value() || script.death_yaw.has_value())) {
        return std::string(script.death_point.has_value() ? "--death-point needs --death-cam"
                                                          : "--death-yaw needs --death-cam");
    }
    if (camera_given && script.backend == SceneBackend::k_2d) {
        return std::string("--backend 2d has no --camera");
    }
    if (script.connect_seconds.has_value() && script.menu != SceneMenu::k_connecting) {
        return std::string("--connect-seconds needs --menu connecting");
    }
    if (script.menu_advanced && script.menu != SceneMenu::k_config) {
        return std::string("--menu-advanced needs --menu config");
    }
    if (script.menu_tab.has_value() && script.menu != SceneMenu::k_config) {
        return std::string("--menu-tab needs --menu config");
    }
    if (funnel_stage_given && script.menu != SceneMenu::k_map_select) {
        return std::string("--funnel-stage needs --menu map-select");
    }
    if (script.funnel_hover.has_value() && (script.menu != SceneMenu::k_map_select ||
                                            (script.funnel_stage != SceneFunnelStage::k_team &&
                                             script.funnel_stage != SceneFunnelStage::k_reopen))) {
        return std::string("--funnel-hover needs --funnel-stage team or reopen");
    }
    if (script.debug_tab.has_value() && !script.debug_panel) {
        return std::string("--debug-tab needs --debug-panel");
    }
    if (script.profile_fixture && !script.debug_panel) {
        return std::string("--profile-fixture needs --debug-panel");
    }
    if (script.death_prompt_blink && !script.death_prompt.has_value()) {
        return std::string("--death-prompt-blink needs --death-prompt");
    }
    if (script.pov_hud && script.spectator_hud) {
        return std::string("--pov-hud and --spectator-hud exclude each other");
    }
    if (script.pov_hud && script.hud_source.empty()) {
        return std::string("--pov-hud needs --hud");
    }
    if (script.scoreboard_spectators.has_value() && !script.scoreboard) {
        return std::string("--scoreboard-spectators needs --scoreboard");
    }
    if (script.scoreboard_large && !script.scoreboard) {
        return std::string("--scoreboard-large needs --scoreboard");
    }
    if (match_mode_given && !script.match) return std::string("--match-mode needs --match");
    if (match_phase_given && !script.match) return std::string("--match-phase needs --match");
    if (script.match_banner.has_value() && !script.match) {
        return std::string("--match-banner needs --match");
    }
    if (script.verify_determinism && script.trace_path == "-") {
        return std::string(
            "--verify-determinism together with --trace - would interleave the two runs on "
            "stdout");
    }
    if (script.digest_path == "-" && script.trace_path == "-") {
        return std::string("--digest - and --trace - both write stdout");
    }

    SceneAgentSpec ego;
    ego.suit = script.suit;
    ego.loadout_index = script.loadout_index;
    ego.weapons = script.weapons;
    ego.arm_item = script.arm_item;
    ego.grenade = script.grenade;
    ego.slot = ego_slot;
    ego.x_mm = ego_x_mm;
    ego.y_mm = ego_y_mm;
    ego.z_mm = ego_z_mm;
    ego.team = script.ego_team;
    ego.body_color = script.body_color;
    ego.effect_color = script.effect_color;
    ego.name = script.name;
    ego.armor_pct = ego_armor_pct;
    ego.energy_pct = ego_energy_pct;
    ego.shield_pct = ego_shield_pct;
    ego.flag_team = ego_flag_team;
    ego.gender = ego_gender;
    script.agents.clear();
    script.agents.push_back(ego);
    for (SceneAgentSpec const& agent : scripted_agents) script.agents.push_back(agent);

    for (SceneAction const& action : script.actions) {
        if (action.agent < 0 || static_cast<std::size_t>(action.agent) >= script.agents.size()) {
            return "--do: agent " + std::to_string(action.agent) + " does not exist";
        }
        if (action.kind == SceneAction::Kind::k_aim_at &&
            (action.target_agent < 0 ||
             static_cast<std::size_t>(action.target_agent) >= script.agents.size())) {
            return "aim_at: agent " + std::to_string(action.target_agent) + " does not exist";
        }
        if (action.kind == SceneAction::Kind::k_aim_lead) {
            if (action.target_agent < 0 ||
                static_cast<std::size_t>(action.target_agent) >= script.agents.size()) {
                return "aim_lead: agent " + std::to_string(action.target_agent) + " does not exist";
            }
            if (action.target_agent == action.agent) {
                return "aim_lead: agent " + std::to_string(action.target_agent) + " aims at itself";
            }
        }
    }

    if (script.predict_agent.has_value() &&
        (*script.predict_agent < 0 ||
         static_cast<std::size_t>(*script.predict_agent) >= script.agents.size())) {
        return "--predict: agent " + std::to_string(*script.predict_agent) + " does not exist";
    }

    if (static_cast<std::size_t>(script.camera_agent) >= script.agents.size()) {
        return "invalid --camera-agent '" + camera_agent_text.value_or("") + "'";
    }

    if (script.voice_menu.has_value() &&
        !ui::voiceMenuOpen(*script.voice_menu, stagedVoiceAvailability(script))) {
        return "invalid --voice-menu '" + *script.voice_menu + "'";
    }

    std::sort(script.shots_ms.begin(), script.shots_ms.end());
    script.shots_ms.erase(std::unique(script.shots_ms.begin(), script.shots_ms.end()),
                          script.shots_ms.end());
    if (script.bench_from_ms.has_value()) {
        if (script.bench_frames.has_value()) return "--bench-from and --bench-frames both given";
        auto const inside =
            std::lower_bound(script.shots_ms.begin(), script.shots_ms.end(), *script.bench_from_ms);
        if (inside != script.shots_ms.end()) {
            return "--at " + std::to_string(*inside) + " is inside the --bench-from window";
        }
    }
    return script;
}

PlayerInputState inputForTick(SceneScript const& script, int agent_index, std::int64_t tick) {
    PlayerInputState input;
    input.controls.tick = tickFromNanos(tick * k_physics_tick_ns);
    if (agent_index >= 0 && static_cast<std::size_t>(agent_index) < script.agents.size()) {
        SceneAgentSpec const& spec = script.agents[static_cast<std::size_t>(agent_index)];
        input.controls.view_yaw = yawToQuantum(spec.yaw_deg * std::numbers::pi / 180.0);
        input.controls.view_pitch = pitchToQuantum(spec.pitch_deg * std::numbers::pi / 180.0);
    }

    std::int64_t const tick_ms = tick * k_scene_tick_ms;
    std::int64_t best_switch_ms = -1;
    std::int64_t best_look_ms = -1;

    for (SceneAction const& action : script.actions) {
        if (action.agent != agent_index) continue;
        std::int64_t const start_tick = action.at_ms / k_scene_tick_ms;
        std::int64_t const duration_ticks = action.duration_ms / k_scene_tick_ms;
        switch (action.kind) {
            case SceneAction::Kind::k_fire:
                if (tick == start_tick) {
                    input.intents.fire_pressed = true;
                    input.controls.fire_held = true;
                }
                break;
            case SceneAction::Kind::k_fire_hold:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.controls.fire_held = true;
                if (tick == start_tick) input.intents.fire_pressed = true;
                break;
            case SceneAction::Kind::k_melee:
                if (tick == start_tick) {
                    input.intents.melee_pressed = true;
                    input.controls.melee_held = true;
                }
                break;
            case SceneAction::Kind::k_melee_hold:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.controls.melee_held = true;
                if (tick == start_tick) input.intents.melee_pressed = true;
                break;
            case SceneAction::Kind::k_switch:
                if (action.at_ms <= tick_ms && action.at_ms >= best_switch_ms) {
                    best_switch_ms = action.at_ms;
                    input.intents.select_slot = static_cast<std::uint8_t>(action.slot);
                }
                break;
            case SceneAction::Kind::k_throw:
                if (tick == start_tick) input.intents.throw_held = true;
                break;
            case SceneAction::Kind::k_throw_hold:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.intents.throw_held = true;
                break;
            case SceneAction::Kind::k_jet:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.controls.jet_held = true;
                break;
            case SceneAction::Kind::k_laser:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.controls.laser_held = true;
                break;
            case SceneAction::Kind::k_jump:
                if (tick == start_tick) input.intents.jump_pressed = true;
                break;
            case SceneAction::Kind::k_ski:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.controls.ski_held = true;
                break;
            case SceneAction::Kind::k_attach:
                if (tick >= start_tick && tick < start_tick + duration_ticks)
                    input.controls.attach_held = true;
                break;
            case SceneAction::Kind::k_move:
                if (tick >= start_tick && tick < start_tick + duration_ticks) {
                    switch (action.move_dir) {
                        case 'f':
                            input.controls.move_forward = true;
                            break;
                        case 'b':
                            input.controls.move_back = true;
                            break;
                        case 'l':
                            input.controls.move_left = true;
                            break;
                        case 'r':
                            input.controls.move_right = true;
                            break;
                        default:
                            break;
                    }
                }
                break;
            case SceneAction::Kind::k_dash:
                if (tick == start_tick) input.intents.dash_pressed = true;
                break;
            case SceneAction::Kind::k_reload:
                if (tick == start_tick) input.intents.reload_pressed = true;
                break;
            case SceneAction::Kind::k_thrust_z:
                if (tick >= start_tick && tick < start_tick + duration_ticks) {
                    input.controls.thrust_z =
                        action.move_dir == 'u' ? std::int8_t{1} : std::int8_t{-1};
                }
                break;
            case SceneAction::Kind::k_look:
                if (action.at_ms <= tick_ms && action.at_ms >= best_look_ms) {
                    best_look_ms = action.at_ms;
                    input.controls.view_yaw =
                        yawToQuantum(action.yaw_deg * std::numbers::pi / 180.0);
                    input.controls.view_pitch =
                        pitchToQuantum(action.pitch_deg * std::numbers::pi / 180.0);
                }
                break;
            case SceneAction::Kind::k_aim_at:
            case SceneAction::Kind::k_aim_point:
            case SceneAction::Kind::k_aim_lead:
                break;
        }
    }
    return input;
}

PlayerInputState inputForTick(SceneScript const& script, std::int64_t tick) {
    return inputForTick(script, 0, tick);
}

namespace {

/// \brief Which aim kind wins for one agent at one tick.
enum class AimWinner { k_none, k_aim_at, k_aim_lead, k_aim_point };

/// \brief The aim kind active for `agent_index` at `tick`.
/// \detail Among the agent's `k_aim_at`, `k_aim_lead` and `k_aim_point` actions with `at_ms <=
///   tick * 10` the greatest `at_ms` wins; on equal `at_ms` `k_aim_lead` beats `k_aim_at` beats
///   `k_aim_point`. `k_none` when the agent has no such action.
AimWinner aimWinnerForTick(SceneScript const& script, int agent_index, std::int64_t tick) {
    std::int64_t const tick_ms = tick * k_scene_tick_ms;
    std::int64_t at_ms = -1;
    std::int64_t lead_ms = -1;
    std::int64_t point_ms = -1;
    for (SceneAction const& action : script.actions) {
        if (action.agent != agent_index || action.at_ms > tick_ms) continue;
        if (action.kind == SceneAction::Kind::k_aim_at) at_ms = std::max(at_ms, action.at_ms);
        if (action.kind == SceneAction::Kind::k_aim_lead) lead_ms = std::max(lead_ms, action.at_ms);
        if (action.kind == SceneAction::Kind::k_aim_point) {
            point_ms = std::max(point_ms, action.at_ms);
        }
    }
    if (lead_ms >= 0 && lead_ms >= at_ms && lead_ms >= point_ms) return AimWinner::k_aim_lead;
    if (at_ms >= 0 && at_ms >= point_ms) return AimWinner::k_aim_at;
    if (point_ms >= 0) return AimWinner::k_aim_point;
    return AimWinner::k_none;
}

}  // namespace

std::optional<SceneAimLead> aimLeadForTick(SceneScript const& script, int agent_index,
                                           std::int64_t tick) {
    if (aimWinnerForTick(script, agent_index, tick) != AimWinner::k_aim_lead) return std::nullopt;
    std::int64_t const tick_ms = tick * k_scene_tick_ms;
    std::int64_t best_ms = -1;
    std::optional<SceneAimLead> best;
    for (SceneAction const& action : script.actions) {
        if (action.agent != agent_index || action.kind != SceneAction::Kind::k_aim_lead) continue;
        if (action.at_ms <= tick_ms && action.at_ms >= best_ms) {
            best_ms = action.at_ms;
            best = SceneAimLead{.target_agent = action.target_agent, .lag_ms = action.aim_lag_ms};
        }
    }
    return best;
}

std::optional<int> aimAtTargetForTick(SceneScript const& script, int agent_index,
                                      std::int64_t tick) {
    std::int64_t const tick_ms = tick * k_scene_tick_ms;
    std::int64_t best_ms = -1;
    std::optional<int> best_target;
    for (SceneAction const& action : script.actions) {
        if (action.agent != agent_index || action.kind != SceneAction::Kind::k_aim_at) continue;
        if (action.at_ms <= tick_ms && action.at_ms >= best_ms) {
            best_ms = action.at_ms;
            best_target = action.target_agent;
        }
    }
    if (aimWinnerForTick(script, agent_index, tick) == AimWinner::k_aim_lead) return std::nullopt;
    return best_target;
}

std::optional<Vec3d> aimPointForTick(SceneScript const& script, int agent_index,
                                     std::int64_t tick) {
    std::int64_t const tick_ms = tick * k_scene_tick_ms;
    std::int64_t best_ms = -1;
    std::optional<Vec3d> best_point;
    for (SceneAction const& action : script.actions) {
        if (action.agent != agent_index || action.at_ms > tick_ms) continue;
        if (action.kind == SceneAction::Kind::k_aim_point && action.at_ms >= best_ms) {
            best_ms = action.at_ms;
            best_point = action.aim_point;
        }
    }
    if (aimWinnerForTick(script, agent_index, tick) != AimWinner::k_aim_point) return std::nullopt;
    return best_point;
}

}  // namespace unbound::tools
