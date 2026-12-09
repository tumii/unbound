/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <string>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/ui/join_prompt.hpp"

// The loadout screen's default key is named in three places: the schema default, the shipped
// input file and the funnel's key hint. They must agree, whatever the letter is. The shipped input
// file is checked against the schema in config/default_input_keys_test.cc.
namespace unbound {
namespace {

TEST(LoadoutScreenDefaultKeyTest, KeyHintNamesSchemaDefault) {
    EXPECT_EQ(std::string{ui::k_loadout_screen_key_hint}, GameConfig{}.bind_loadout_screen.primary);
}

}  // namespace
}  // namespace unbound
