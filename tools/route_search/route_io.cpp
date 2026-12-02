/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_search/route_io.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>

#include "json.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

using nlohmann::json;

/// \brief The file token of `end`.
std::string_view endName(RouteEnd end) {
    switch (end) {
        case RouteEnd::k_captured:
            return "captured";
        case RouteEnd::k_timeout:
            return "timeout";
        case RouteEnd::k_stalled:
            return "stalled";
        case RouteEnd::k_lost_body:
            return "lost_body";
    }
    return "timeout";
}

/// \brief The RouteEnd a file token names, or nullopt.
std::optional<RouteEnd> endFromName(std::string_view name) {
    if (name == "captured") return RouteEnd::k_captured;
    if (name == "timeout") return RouteEnd::k_timeout;
    if (name == "stalled") return RouteEnd::k_stalled;
    if (name == "lost_body") return RouteEnd::k_lost_body;
    return std::nullopt;
}

/// \brief Reads the integer `key` of object `obj` into `*out` when present and within [lo, hi];
///   otherwise sets `*error` (missing key or wrong type) and returns false.
template <typename T>
bool readInt(json const& obj, char const* key, T* out, std::string* error) {
    auto const it = obj.find(key);
    if (it == obj.end()) {
        *error = std::string{"missing key \""} + key + "\"";
        return false;
    }
    if (!it->is_number_integer()) {
        *error = std::string{"wrong type for \""} + key + "\"";
        return false;
    }
    if (it->is_number_unsigned()) {
        auto const v = it->get<std::uint64_t>();
        if (v > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
            *error = std::string{"wrong type for \""} + key + "\"";
            return false;
        }
        *out = static_cast<T>(v);
        return true;
    }
    auto const v = it->get<std::int64_t>();
    if (v < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
        v > static_cast<std::int64_t>(std::numeric_limits<T>::max())) {
        *error = std::string{"wrong type for \""} + key + "\"";
        return false;
    }
    *out = static_cast<T>(v);
    return true;
}

/// \brief The member `key` of `obj` when present and of the type `check` accepts; otherwise sets
///   `*error` and returns nullptr.
json const* member(json const& obj, char const* key, bool (json::*check)() const noexcept,
                   std::string* error) {
    auto const it = obj.find(key);
    if (it == obj.end()) {
        *error = std::string{"missing key \""} + key + "\"";
        return nullptr;
    }
    if (!((*it).*check)()) {
        *error = std::string{"wrong type for \""} + key + "\"";
        return nullptr;
    }
    return &*it;
}

/// \brief Whether `v` is an integer that fits an int64.
bool fitsInt64(json const& v) {
    return v.is_number_integer() &&
           !(v.is_number_unsigned() &&
             v.get<std::uint64_t>() >
                 static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));
}

/// \brief A [x, y] pair as JSON.
json pairJson(std::int64_t x, std::int64_t y) { return json::array({x, y}); }

/// \brief Parses a [x, y] integer pair into `*out`; sets `*error` and returns false otherwise.
bool readPair(json const& j, char const* what, RouteWaypoint* out, std::string* error) {
    if (!j.is_array()) {
        *error = std::string{"wrong type for \""} + what + "\"";
        return false;
    }
    if (j.size() != 2) {
        *error = std::string{"coordinate pair of \""} + what + "\" is not of length 2";
        return false;
    }
    if (!fitsInt64(j[0]) || !fitsInt64(j[1])) {
        *error = std::string{"wrong type for \""} + what + "\"";
        return false;
    }
    out->x_mm = j[0].get<std::int64_t>();
    out->y_mm = j[1].get<std::int64_t>();
    return true;
}

/// \brief Parses an array of [x, y] pairs; sets `*error` and returns false otherwise.
bool readPairs(json const& obj, char const* key, std::vector<RouteWaypoint>* out,
               std::string* error) {
    json const* arr = member(obj, key, &json::is_array, error);
    if (arr == nullptr) return false;
    for (json const& j : *arr) {
        RouteWaypoint w;
        if (!readPair(j, key, &w, error)) return false;
        out->push_back(w);
    }
    return true;
}

/// \brief Parses the "score" object; sets `*error` and returns nullopt otherwise.
std::optional<RouteScore> readScore(json const& j, std::string* error) {
    if (!j.is_object()) {
        *error = "wrong type for \"score\"";
        return std::nullopt;
    }
    RouteScore s;
    if (!readInt(j, "tier", &s.tier, error) || !readInt(j, "grab_tick", &s.grab_tick, error) ||
        !readInt(j, "capture_tick", &s.capture_tick, error) ||
        !readInt(j, "min_gap_enemy_mm", &s.min_gap_enemy_mm, error) ||
        !readInt(j, "min_gap_home_mm", &s.min_gap_home_mm, error) ||
        !readInt(j, "start_armor", &s.start_armor, error) ||
        !readInt(j, "end_armor", &s.end_armor, error) ||
        !readInt(j, "max_hspeed_mm_s", &s.max_hspeed_mm_s, error) ||
        !readInt(j, "ticks", &s.ticks, error)) {
        return std::nullopt;
    }
    json const* end = member(j, "end", &json::is_string, error);
    if (end == nullptr) return std::nullopt;
    std::optional<RouteEnd> const e = endFromName(end->get<std::string>());
    if (!e) {
        *error = "wrong type for \"end\"";
        return std::nullopt;
    }
    s.end = *e;
    return s;
}

/// \brief Parses a decimal int32 that fills all of `text`.
std::optional<std::int32_t> parseInt(std::string_view text) {
    std::int32_t v = 0;
    auto const [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (ec != std::errc{} || ptr != text.data() + text.size() || text.empty()) return std::nullopt;
    return v;
}

/// \brief The "invalid value" error of flag `flag` and value `value`.
std::string invalidValue(std::string_view flag, std::string_view value) {
    return "invalid value for " + std::string{flag} + ": '" + std::string{value} + "'";
}

}  // namespace

std::string routeToJson(Route const& route, RouteStands const& stands,
                        std::optional<RouteScore> const& score) {
    json j = json::object();
    j["map"] = route.map_name;
    j["team"] = static_cast<std::int64_t>(route.team);
    j["suit"] = std::string{suit::name(route.suit)};
    json weapons = json::array();
    for (weapon::WeaponType w : route.weapons) weapons.push_back(std::string{weapon::name(w)});
    j["weapons"] = weapons;
    j["spawn_mm"] = pairJson(route.spawn_x_mm, route.spawn_y_mm);

    double const tx = route.approach.empty() ? static_cast<double>(stands.enemy.x_mm)
                                             : static_cast<double>(route.approach.front().x_mm);
    double const ty = route.approach.empty() ? static_cast<double>(stands.enemy.y_mm)
                                             : static_cast<double>(route.approach.front().y_mm);
    double const deg = std::atan2(ty - static_cast<double>(route.spawn_y_mm),
                                  tx - static_cast<double>(route.spawn_x_mm)) *
                       180.0 / std::numbers::pi;
    std::int64_t yaw_deg = std::llround(deg) % 360;
    if (yaw_deg < 0) yaw_deg += 360;
    j["spawn_yaw_deg"] = yaw_deg;

    json approach = json::array();
    for (RouteWaypoint const& w : route.approach) approach.push_back(pairJson(w.x_mm, w.y_mm));
    j["approach_mm"] = approach;
    json ret = json::array();
    for (RouteWaypoint const& w : route.ret) ret.push_back(pairJson(w.x_mm, w.y_mm));
    j["return_mm"] = ret;
    json policies = json::array();
    for (LegPolicy const& p : route.policies) {
        policies.push_back(
            json{{"jet_on_pct", p.jet_on_pct}, {"jet_off_pct", p.jet_off_pct}, {"disc", p.disc}});
    }
    j["policies"] = policies;
    j["enemy_arrive_dz_mm"] = route.enemy_arrive_dz_mm;
    j["home_arrive_dz_mm"] = route.home_arrive_dz_mm;
    j["limits"] = json{{"max_yaw_step", route.limits.max_yaw_step},
                       {"min_leg_ticks", route.limits.min_leg_ticks}};
    if (score) {
        RouteScore const& s = *score;
        j["score"] = json{{"tier", s.tier},
                          {"grab_tick", s.grab_tick},
                          {"capture_tick", s.capture_tick},
                          {"min_gap_enemy_mm", s.min_gap_enemy_mm},
                          {"min_gap_home_mm", s.min_gap_home_mm},
                          {"start_armor", s.start_armor},
                          {"end_armor", s.end_armor},
                          {"max_hspeed_mm_s", s.max_hspeed_mm_s},
                          {"ticks", s.ticks},
                          {"end", std::string{endName(s.end)}}};
    }
    return j.dump(2) + "\n";
}

RouteParse parseRouteJson(std::string_view text) {
    RouteParse out;
    json const j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        out.error = "invalid JSON";
        return out;
    }
    std::string& error = out.error;
    Route r;
    json const* map = member(j, "map", &json::is_string, &error);
    if (map == nullptr) return out;
    r.map_name = map->get<std::string>();
    if (!readInt(j, "team", &r.team, &error)) return out;
    json const* suit_name = member(j, "suit", &json::is_string, &error);
    if (suit_name == nullptr) return out;
    std::optional<suit::SuitType> const suit = suit::suitFromName(suit_name->get<std::string>());
    if (!suit) {
        error = "unknown suit \"" + suit_name->get<std::string>() + "\"";
        return out;
    }
    r.suit = *suit;
    json const* weapons = member(j, "weapons", &json::is_array, &error);
    if (weapons == nullptr) return out;
    if (weapons->size() != r.weapons.size()) {
        error = "weapons array is not of length 6";
        return out;
    }
    for (std::size_t i = 0; i < r.weapons.size(); ++i) {
        json const& w = (*weapons)[i];
        if (!w.is_string()) {
            error = "wrong type for \"weapons\"";
            return out;
        }
        std::optional<weapon::WeaponType> const type = weapon::weaponFromName(w.get<std::string>());
        if (!type) {
            error = "unknown weapon \"" + w.get<std::string>() + "\"";
            return out;
        }
        r.weapons[i] = *type;
    }
    json const* spawn = member(j, "spawn_mm", &json::is_array, &error);
    if (spawn == nullptr) return out;
    RouteWaypoint spawn_point;
    if (!readPair(*spawn, "spawn_mm", &spawn_point, &error)) return out;
    r.spawn_x_mm = spawn_point.x_mm;
    r.spawn_y_mm = spawn_point.y_mm;
    if (!readPairs(j, "approach_mm", &r.approach, &error) ||
        !readPairs(j, "return_mm", &r.ret, &error))
        return out;
    json const* policies = member(j, "policies", &json::is_array, &error);
    if (policies == nullptr) return out;
    for (json const& p : *policies) {
        if (!p.is_object()) {
            error = "wrong type for \"policies\"";
            return out;
        }
        LegPolicy policy;
        if (!readInt(p, "jet_on_pct", &policy.jet_on_pct, &error) ||
            !readInt(p, "jet_off_pct", &policy.jet_off_pct, &error)) {
            return out;
        }
        json const* disc = member(p, "disc", &json::is_boolean, &error);
        if (disc == nullptr) return out;
        policy.disc = disc->get<bool>();
        r.policies.push_back(policy);
    }
    if (!readInt(j, "enemy_arrive_dz_mm", &r.enemy_arrive_dz_mm, &error) ||
        !readInt(j, "home_arrive_dz_mm", &r.home_arrive_dz_mm, &error)) {
        return out;
    }
    json const* limits = member(j, "limits", &json::is_object, &error);
    if (limits == nullptr) return out;
    if (!readInt(*limits, "max_yaw_step", &r.limits.max_yaw_step, &error) ||
        !readInt(*limits, "min_leg_ticks", &r.limits.min_leg_ticks, &error)) {
        return out;
    }
    std::optional<RouteScore> score;
    if (auto const it = j.find("score"); it != j.end()) {
        score = readScore(*it, &error);
        if (!score) return out;
    }
    if (!routeShapeValid(r)) {
        error = "route is not valid";
        return out;
    }
    out.route = std::move(r);
    out.score = score;
    return out;
}

std::string routeTraceTsv(std::span<RouteTraceRow const> trace) {
    std::string out =
        "tick\tx_mm\ty_mm\tz_mm\tvx_mm_s\tvy_mm_s\tvz_mm_"
        "s\tenergy\tshield\tarmor\tgrounded\tleg\tcarrying\t"
        "view_yaw\tjet\tski\tfire\tjump\tleft\tright\n";
    auto field = [&out](auto v, bool last = false) {
        out += std::to_string(v);
        out += last ? '\n' : '\t';
    };
    for (RouteTraceRow const& r : trace) {
        field(r.tick);
        field(r.x_mm);
        field(r.y_mm);
        field(r.z_mm);
        field(r.vx_mm_s);
        field(r.vy_mm_s);
        field(r.vz_mm_s);
        field(r.energy);
        field(r.shield);
        field(r.armor);
        field(r.grounded ? 1 : 0);
        field(r.leg);
        field(r.carrying ? 1 : 0);
        field(static_cast<int>(r.view_yaw));
        field(r.jet_held ? 1 : 0);
        field(r.ski_held ? 1 : 0);
        field(r.fire_pressed ? 1 : 0);
        field(r.jump_pressed ? 1 : 0);
        field(r.move_left ? 1 : 0);
        field(r.move_right ? 1 : 0, true);
    }
    return out;
}

std::variant<RouteArgs, std::string> parseRouteArgs(std::span<std::string_view const> args) {
    RouteArgs out;
    bool have_map = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const flag = args[i];
        bool const known = flag == "--map" || flag == "--team" || flag == "--suit" ||
                           flag == "--jobs" || flag == "--starts" ||
                           flag == "--max-rollouts-per-start" || flag == "--armor-budget-pct" ||
                           flag == "--route" || flag == "--out" || flag == "--trace";
        if (!known) return "unknown flag '" + std::string{flag} + "'";
        if (i + 1 >= args.size()) return "missing value for " + std::string{flag};
        std::string_view const value = args[++i];
        if (flag == "--map") {
            out.map = std::string{value};
            have_map = true;
        } else if (flag == "--suit") {
            std::optional<suit::SuitType> const s = suit::suitFromName(value);
            if (!s) return invalidValue(flag, value);
            out.suit = *s;
        } else if (flag == "--route") {
            out.route_file = std::string{value};
        } else if (flag == "--out") {
            out.out_file = std::string{value};
        } else if (flag == "--trace") {
            out.trace_file = std::string{value};
        } else {
            std::optional<std::int32_t> const n = parseInt(value);
            if (!n) return invalidValue(flag, value);
            if (flag == "--team") {
                if (*n != 1 && *n != 2) return invalidValue(flag, value);
                out.team = static_cast<std::uint8_t>(*n);
            } else if (flag == "--jobs") {
                if (*n < 1) return invalidValue(flag, value);
                out.jobs = *n;
            } else if (flag == "--starts") {
                if (*n < 1) return invalidValue(flag, value);
                out.starts = *n;
            } else if (flag == "--max-rollouts-per-start") {
                if (*n < 0) return invalidValue(flag, value);
                out.max_rollouts_per_start = *n;
            } else {
                if (*n < 0 || *n > 100) return invalidValue(flag, value);
                out.armor_budget_pct = *n;
            }
        }
    }
    if (!have_map) return std::string{"missing --map"};
    if (out.route_file && out.out_file) return std::string{"--route excludes --out"};
    return out;
}

}  // namespace unbound::route_search
