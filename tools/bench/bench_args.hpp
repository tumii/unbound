#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// The bench command line:
//   bench --out DIR [--label TEXT] (--replay FILE [--viewer ID] [--from-s S] [--to-s S] |
//                                   --scene <scene grammar...>)
namespace unbound::bench {

/// \brief The bench command line.
struct BenchArgs {
    std::string out_dir;
    std::string label;
    std::optional<std::string> replay_path;
    std::optional<std::uint64_t> viewer;
    std::optional<double> from_s;
    std::optional<double> to_s;
    std::vector<std::string> scene_args;
    bool scene = false;
};

/// \brief Parses `args` (argv without the program name).
/// \detail Flags: `--out DIR`, `--label TEXT`, `--replay FILE`, `--viewer ID` (decimal u64),
///   `--from-s S`, `--to-s S` (finite decimals >= 0), `--scene` (every later entry goes verbatim
///   to scene_args). Defaults: label = the last non-empty path component of out_dir. Errors, as
///   returned strings: "--out is required"; "give exactly one of --replay or --scene";
///   "--viewer needs --replay", "--from-s needs --replay", "--to-s needs --replay";
///   "invalid --viewer '<v>'", "invalid --from-s '<v>'", "invalid --to-s '<v>'";
///   "--to-s must be greater than --from-s" (both given, to <= from);
///   "--out belongs before --scene" (an `--out` among scene_args); "<flag> needs a value" (a
///   value flag last); "unknown flag '<v>'". Later occurrences of a value flag win. Pure; no
///   undefined input.
///   The checks run in this order: the scan (unknown flags, a missing value, an invalid
///   `--viewer`/`--from-s`/`--to-s` value, each reported at the first offending entry), then
///   "--out belongs before --scene", "--out is required", "give exactly one of --replay or
///   --scene", the three "needs --replay", and last "--to-s must be greater than --from-s".
///   A `--viewer` is a non-empty string of decimal digits that fits a u64; `--from-s`/`--to-s`
///   are parsed whole by std::from_chars (general format), and must be finite and >= 0. An
///   `--out` whose path has no non-empty component (e.g. "/") gives an empty label; an empty
///   `--label` counts as none.
[[nodiscard]] std::variant<BenchArgs, std::string> parseBenchArgs(
    std::vector<std::string_view> const& args);

}  // namespace unbound::bench
