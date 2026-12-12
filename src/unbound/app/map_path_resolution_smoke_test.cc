/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through the entry points a session start uses: a config's map_path, read through
// mapFilePath and resolved as a runtime path, loads a baked map, both for the shipped "default"
// saved set and for the compiled GameConfig fallback.
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/file_kinds.hpp"

namespace unbound {
namespace {

TEST(MapPathResolutionSmokeTest, TheDefaultSavedSetsMapPathLoads) {
    std::vector<std::string> warnings;
    GameConfig const config = loadGameConfigNamedSet("configs", "default", &warnings);
    ASSERT_FALSE(config.map_path.empty());
    std::string const path = platform::resolveRuntimePath(mapFilePath(config.map_path));
    EXPECT_NO_THROW({ (void)loadMap(path); }) << config.map_path << " -> " << path;
}

TEST(MapPathResolutionSmokeTest, TheCompiledDefaultMapPathLoads) {
    std::string const value = GameConfig{}.map_path;
    std::string const path = platform::resolveRuntimePath(mapFilePath(value));
    EXPECT_NO_THROW({ (void)loadMap(path); }) << value << " -> " << path;
}

// An internal (unlisted) map is reachable through map_path like a listed one.
TEST(MapPathResolutionSmokeTest, AnInternalStemLoadsThroughTheSamePath) {
    std::string const value = "ubdev_rolling_hills";
    std::string const path = platform::resolveRuntimePath(mapFilePath(value));
    EXPECT_NO_THROW({ (void)loadMap(path); }) << value << " -> " << path;
}

}  // namespace
}  // namespace unbound
