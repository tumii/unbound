/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <fstream>
#include <sstream>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/ui/join_prompt.hpp"

// The loadout screen's default key is named in three places: the schema default, the shipped
// input file and the funnel's key hint. They must agree, whatever the letter is.
namespace unbound {
namespace {

std::string readFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

TEST(LoadoutScreenDefaultKeyTest, ShippedInputFileMatchesSchemaDefault) {
    std::string const text = readFile("configs/default.input.cfg");
    ASSERT_FALSE(text.empty());
    GameConfig scrambled;
    scrambled.bind_loadout_screen = {"F12", "F11"};
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_input, text, scrambled);
    ASSERT_TRUE(parsed.ok());
    GameConfig const d{};
    EXPECT_EQ(parsed.config.bind_loadout_screen.primary, d.bind_loadout_screen.primary);
    EXPECT_EQ(parsed.config.bind_loadout_screen.secondary, d.bind_loadout_screen.secondary);
}

TEST(LoadoutScreenDefaultKeyTest, KeyHintNamesSchemaDefault) {
    EXPECT_EQ(std::string{ui::k_loadout_screen_key_hint}, GameConfig{}.bind_loadout_screen.primary);
}

}  // namespace
}  // namespace unbound
