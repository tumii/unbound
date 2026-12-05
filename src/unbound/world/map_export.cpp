/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

// Exports an existing binary .ubdmap back to authorable source (16-bit PNG
// layers + a JSON manifest) so a compiled map can be edited or recompiled.
//
//   map_export <in.ubdmap> <out_dir> [name]
//
// Writes <out_dir>/<name>.json + <out_dir>/<name>_layerN.png. `name` defaults
// to the input file's stem.
int main(int argc, char** argv) {
    if (argc < 3 || argc > 4) {
        std::fprintf(stderr, "usage: %s <in.ubdmap> <out_dir> [name]\n", argv[0]);
        return 2;
    }
    try {
        unbound::GameMap const map = unbound::loadMap(argv[1]);
        std::string const name =
            argc == 4 ? argv[3] : std::filesystem::path(argv[1]).stem().string();
        unbound::exportMap(map, argv[2], name);
        std::printf("exported %s -> %s/%s.json (+%zu PNG layer(s))\n", argv[1], argv[2],
                    name.c_str(), map.layers.size());
        return 0;
    } catch (std::exception const& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
