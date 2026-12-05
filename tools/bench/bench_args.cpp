/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/bench/bench_args.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <limits>
#include <system_error>

namespace unbound::bench {

namespace {

/// \brief `text` as a decimal u64, nullopt unless it is a non-empty run of digits that fits.
std::optional<std::uint64_t> parseViewer(std::string_view text) {
    if (text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

/// \brief `text` as a decimal millisecond count, nullopt unless it is a non-empty run of digits
///   whose value in nanoseconds fits an i64.
std::optional<std::int64_t> parseMillis(std::string_view text) {
    std::optional<std::uint64_t> const value = parseViewer(text);
    constexpr auto k_max_ms =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() / 1'000'000);
    if (!value.has_value() || *value > k_max_ms) return std::nullopt;
    return static_cast<std::int64_t>(*value);
}

/// \brief `text` as a finite decimal >= 0, nullopt for anything else.
std::optional<double> parseSeconds(std::string_view text) {
    double value = 0.0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size() ||
        !std::isfinite(value) || value < 0.0) {
        return std::nullopt;
    }
    return value;
}

/// \brief The last non-empty `/`-separated component of `path`, empty when there is none.
std::string lastComponent(std::string_view path) {
    while (!path.empty() && path.back() == '/') path.remove_suffix(1);
    std::size_t const slash = path.rfind('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

}  // namespace

std::variant<BenchArgs, std::string> parseBenchArgs(std::vector<std::string_view> const& args) {
    BenchArgs result;
    bool has_out = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const flag = args[i];
        if (flag == "--scene") {
            result.scene = true;
            for (std::size_t rest = i + 1; rest < args.size(); ++rest) {
                result.scene_args.emplace_back(args[rest]);
            }
            break;
        }
        if (flag == "--debris") {
            result.debris = true;
            continue;
        }
        bool const value_flag = flag == "--out" || flag == "--label" || flag == "--replay" ||
                                flag == "--viewer" || flag == "--from-s" || flag == "--to-s" ||
                                flag == "--debris-vanish";
        if (!value_flag) return "unknown flag '" + std::string(flag) + "'";
        if (i + 1 >= args.size()) return std::string(flag) + " needs a value";
        std::string_view const value = args[++i];
        if (flag == "--out") {
            result.out_dir = std::string(value);
            has_out = true;
        } else if (flag == "--label") {
            result.label = std::string(value);
        } else if (flag == "--replay") {
            result.replay_path = std::string(value);
        } else if (flag == "--viewer") {
            std::optional<std::uint64_t> const viewer = parseViewer(value);
            if (!viewer.has_value()) return "invalid --viewer '" + std::string(value) + "'";
            result.viewer = viewer;
        } else if (flag == "--debris-vanish") {
            std::optional<std::int64_t> const ms = parseMillis(value);
            if (!ms.has_value()) return "invalid --debris-vanish '" + std::string(value) + "'";
            result.debris_vanish_ms = ms;
        } else {
            std::optional<double> const seconds = parseSeconds(value);
            if (!seconds.has_value()) {
                return "invalid " + std::string(flag) + " '" + std::string(value) + "'";
            }
            (flag == "--from-s" ? result.from_s : result.to_s) = seconds;
        }
    }
    for (std::string const& scene_arg : result.scene_args) {
        if (scene_arg == "--out") return "--out belongs before --scene";
    }
    if (!has_out) return "--out is required";
    if (result.replay_path.has_value() == result.scene) {
        return "give exactly one of --replay or --scene";
    }
    if (!result.replay_path.has_value()) {
        if (result.viewer.has_value()) return "--viewer needs --replay";
        if (result.from_s.has_value()) return "--from-s needs --replay";
        if (result.to_s.has_value()) return "--to-s needs --replay";
    }
    if (result.debris_vanish_ms.has_value() && !result.debris) {
        return "--debris-vanish needs --debris";
    }
    if (result.from_s.has_value() && result.to_s.has_value() && *result.to_s <= *result.from_s) {
        return "--to-s must be greater than --from-s";
    }
    if (result.label.empty()) result.label = lastComponent(result.out_dir);
    return result;
}

}  // namespace unbound::bench
