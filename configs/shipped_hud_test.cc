/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped configs/default.hud.cfg against the compiled-in default layout: the render tests
// check the layout's geometry on defaultHudLines() and GameConfig's spectator defaults, and this
// target checks the file carries exactly those lines. Every shipped HUD file also survives
// the parser and serializer, and the followed-player keys resolve over the shipped layout.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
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

DomainParseResult hudFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    EXPECT_FALSE(text.str().empty()) << path << " missing";
    return parseGameConfigDomain(ConfigSection::k_hud, text.str());
}

DomainParseResult shippedHudFile() { return hudFile("configs/default.hud.cfg"); }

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

// `line` without a `pivot=` token that only repeats the anchor, which the canonical form omits.
std::string withoutRedundantPivot(std::string line, render::HudElement const& e) {
    std::size_t const at = line.find(" pivot=");
    if (e.pivot != e.anchor || at == std::string::npos) return line;
    std::size_t const end = line.find(' ', at + 1);
    return line.erase(at, end == std::string::npos ? end : end - at);
}

TEST(ShippedHudFileTest, EveryLineSerializesToItselfApartFromARedundantPivot) {
    for (std::string const path : {"configs/default.hud.cfg", "configs/video.hud.cfg"}) {
        DomainParseResult const parsed = hudFile(path);
        EXPECT_TRUE(parsed.errors.empty()) << path;
        for (std::string_view const prefix : {"hud_element_", "spectator_element_"}) {
            for (std::string const& line : prefixedLinesOf(parsed.config, prefix)) {
                if (line.empty()) continue;
                auto const element = render::parseHudElement(line, 0);
                ASSERT_TRUE(std::holds_alternative<render::HudElement>(element))
                    << path << ": " << line;
                auto const& e = std::get<render::HudElement>(element);
                EXPECT_EQ(render::serializeHudElement(e), withoutRedundantPivot(line, e)) << path;
            }
        }
    }
}

// Smoke: the shipped layout with one line per followed-player key, from the file through the
// parser to what draws with no followed player and with one of either team.
TEST(ShippedHudFileTest, FollowKeysResolveOverTheShippedLayout) {
    std::array<std::string, 64> lines = prefixedLinesOf(shippedHudFile().config, "hud_element_");
    std::array<std::string, 3> const added = {
        "type=chat name=pov_chat when=follow anchor=left offset=8,0 size=300,200",
        "type=player_list name=pov_team anchor=left offset=44,0 size=300,180 team=follow",
        "type=panel name=pov_box mirror=follow anchor=left offset=44,0 size=300,60"};
    std::size_t placed = 0;
    for (std::string& line : lines) {
        if (line.empty() && placed < added.size()) line = added[placed++];
    }
    ASSERT_EQ(placed, added.size()) << "no free line in the shipped layout";
    render::HudLayout const layout = render::parseHudLayout(lines);
    ASSERT_TRUE(layout.errors.empty());

    float const w = 1280.0f;
    float const h = 720.0f;
    for (std::optional<std::uint8_t> const team :
         {std::optional<std::uint8_t>{}, std::optional<std::uint8_t>{1},
          std::optional<std::uint8_t>{2}}) {
        for (render::HudElement const& e : layout.elements) {
            std::string const line = render::serializeHudElement(e);
            SCOPED_TRACE(line + " followed team " + std::to_string(team ? int{*team} : -1));
            bool const follow_only = e.when == render::HudShowWhen::k_follow || e.team_follow;
            std::optional<render::HudElement> const r = render::resolveFollowElement(e, team);
            ASSERT_EQ(r.has_value(), team.has_value() || !follow_only);
            if (!r) continue;
            EXPECT_EQ(r->team, e.team_follow ? *team : e.team);
            render::HudRect const authored = render::resolveHudRect(e, w, h, 0.0f, 0.0f);
            render::HudRect const drawn = render::resolveHudRect(*r, w, h, 0.0f, 0.0f);
            bool const mirrored = e.mirror_follow && team == 2;
            EXPECT_NEAR(drawn.x, mirrored ? w - authored.x - authored.w : authored.x, 1e-3f);
            EXPECT_FLOAT_EQ(drawn.y, authored.y);
            if (!mirrored && !e.team_follow) EXPECT_EQ(render::serializeHudElement(*r), line);
        }
    }
}

}  // namespace
}  // namespace unbound
