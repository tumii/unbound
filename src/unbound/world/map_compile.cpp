/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <charconv>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/file_kinds.hpp"

// Bakes an authored map manifest (+ its PNG layers) into a binary .map.ubd.
//
//   map_compile [--refine N] <manifest.json> [out.map.ubd]
//
// `--refine N` bakes as if the manifest said `"refine": N` (N a decimal integer).
// With no output path, the result is written beside the manifest with its
// suffix replaced by ".map.ubd". Exit 0 on success, 1 on a bake failure
// (message on stderr), 2 on a malformed command line (usage on stderr).

/// \brief Prints the usage line to stderr and returns exit code 2.
static int usage(char const* argv0) {
    std::fprintf(stderr, "usage: %s [--refine N] <manifest.json> [out.map.ubd]\n", argv0);
    return 2;
}

/// \brief Parses a whole token as a decimal int; nullopt when it is not one.
static std::optional<int> parseInt(std::string_view token) {
    if (token.empty()) return std::nullopt;
    int value = 0;
    auto const [end, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (ec != std::errc{} || end != token.data() + token.size()) return std::nullopt;
    return value;
}

/// \brief Entry point: parses the command line, bakes the manifest and writes the .map.ubd.
int main(int argc, char** argv) {
    std::optional<int> refine_override;
    std::vector<std::string> positional;
    for (int i = 1; i < argc; ++i) {
        std::string_view const arg = argv[i];
        if (arg == "--refine") {
            if (i + 1 >= argc) return usage(argv[0]);
            refine_override = parseInt(argv[++i]);
            if (!refine_override.has_value()) return usage(argv[0]);
        } else if (arg.starts_with("--")) {
            return usage(argv[0]);
        } else {
            positional.emplace_back(arg);
        }
    }
    if (positional.empty() || positional.size() > 2) return usage(argv[0]);

    std::string const& manifest_path = positional[0];
    try {
        unbound::GameMap const map = unbound::compileMap(manifest_path, refine_override);

        std::string out_path;
        if (positional.size() == 2) {
            out_path = positional[1];
        } else {
            std::filesystem::path derived(manifest_path);
            derived.replace_extension(std::filesystem::path(unbound::k_map_file_suffix));
            out_path = derived.string();
        }

        unbound::saveMap(map, out_path);
        std::printf("wrote %s (%zu layers, %zu structures)\n", out_path.c_str(), map.layers.size(),
                    map.structures.size());
        return 0;
    } catch (std::exception const& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
