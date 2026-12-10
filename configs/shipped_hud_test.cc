/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped configs/default.hud.cfg against the compiled-in default layout: the render tests
// check the layout's geometry on defaultHudLines() and GameConfig's spectator defaults, and this
// target checks the file carries exactly those lines.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/hud_layout.hpp"

namespace unbound {
namespace {

// The 64 values of the `<prefix>1..64` string fields of `config`, in field order.
std::array<std::string, 64> prefixedLinesOf(GameConfig const& config, std::string_view prefix) {
    std::array<std::string, 64> lines{};
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!field.key.starts_with(prefix)) continue;
        int const n = std::stoi(std::string(field.key.substr(prefix.size())));
        auto const* spec = std::get_if<StringField>(&field.spec);
        if (spec == nullptr || n < 1 || n > 64) continue;
        lines[static_cast<std::size_t>(n - 1)] = config.*(spec->member);
    }
    return lines;
}

DomainParseResult shippedHudFile() {
    std::ifstream file("configs/default.hud.cfg");
    std::ostringstream text;
    text << file.rdbuf();
    EXPECT_FALSE(text.str().empty()) << "configs/default.hud.cfg missing";
    return parseGameConfigDomain(ConfigSection::k_hud, text.str());
}

TEST(ShippedHudFileTest, ParsesAsTheHudDomainWithoutErrorsOrWarnings) {
    DomainParseResult const parsed = shippedHudFile();
    EXPECT_TRUE(parsed.errors.empty());
    EXPECT_TRUE(parsed.warnings.empty());
}

TEST(ShippedHudFileTest, HudLinesEqualDefaultHudLinesLineForLine) {
    std::array<std::string, 64> const file =
        prefixedLinesOf(shippedHudFile().config, "hud_element_");
    std::array<std::string, 64> const defaults = render::defaultHudLines();
    for (std::size_t i = 0; i < file.size(); ++i) {
        EXPECT_EQ(file[i], defaults[i]) << "hud_element_" << (i + 1);
    }
}

TEST(ShippedHudFileTest, SpectatorLinesEqualGameConfigDefaults) {
    std::array<std::string, 64> const file =
        prefixedLinesOf(shippedHudFile().config, "spectator_element_");
    std::array<std::string, 64> const defaults =
        prefixedLinesOf(GameConfig{}, "spectator_element_");
    for (std::size_t i = 0; i < file.size(); ++i) {
        EXPECT_EQ(file[i], defaults[i]) << "spectator_element_" << (i + 1);
    }
}

}  // namespace
}  // namespace unbound
