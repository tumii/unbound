#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

// Bakes an authored map manifest (+ its PNG layers) into a binary .fpsmap.
//
//   map_compile <manifest.json> [out.fpsmap]
//
// With no output path, the result is written beside the manifest with its
// extension replaced by ".fpsmap".
int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::fprintf(stderr, "usage: %s <manifest.json> [out.fpsmap]\n", argv[0]);
        return 2;
    }

    std::string const manifest_path = argv[1];
    try {
        unbound::GameMap const map = unbound::compileMap(manifest_path);

        std::string out_path;
        if (argc == 3) {
            out_path = argv[2];
        } else {
            std::filesystem::path derived(manifest_path);
            derived.replace_extension(".fpsmap");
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
