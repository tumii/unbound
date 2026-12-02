/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/build_stamp_layout.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/render/hud_layout.hpp"

// buildStampOrigin's contract: right of the first enabled score element's resolved rect, at its
// top; the centre-top fallback without one. Asserted as relations to resolveHudRect and the named
// constants, never as literal coordinates.

namespace unbound::render {
namespace {

using unbound::FieldDescriptor;
using unbound::GameConfig;
using unbound::StringField;

HudElement parseOrDie(std::string_view line) {
    std::variant<HudElement, HudParseError> result = parseHudElement(line, 0);
    EXPECT_TRUE(std::holds_alternative<HudElement>(result)) << line;
    return std::holds_alternative<HudElement>(result) ? std::get<HudElement>(result) : HudElement{};
}

HudElement const* firstEnabledScore(HudLayout const& layout) {
    for (HudElement const& e : layout.elements) {
        if (e.enabled && e.type == HudElementType::k_score) return &e;
    }
    return nullptr;
}

void expectRightOfScore(HudElement const& score, HudLayout const& layout, float w, float h) {
    HudRect const s = resolveHudRect(score, w, h, 0.0f, 0.0f);
    HudPoint const p = buildStampOrigin(&layout, w, h);
    EXPECT_FLOAT_EQ(p.x, s.x + s.w + k_build_stamp_gap_px);
    EXPECT_FLOAT_EQ(p.y, s.y);
}

// The default GameConfig's spectator_element_* lines (the shipped spectator layout).
std::array<std::string, 64> defaultSpectatorLines() {
    GameConfig const cfg{};
    std::array<std::string, 64> lines{};
    std::string_view const prefix = "spectator_element_";
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!field.key.starts_with(prefix)) continue;
        int const n = std::stoi(std::string(field.key.substr(prefix.size())));
        auto const* spec = std::get_if<StringField>(&field.spec);
        if (spec == nullptr || n < 1 || n > 64) continue;
        lines[static_cast<std::size_t>(n - 1)] = cfg.*(spec->member);
    }
    return lines;
}

TEST(BuildStampOriginTest, ShippedPlayerLayoutAt1280x720IsRightOfScoreAtItsTop) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    HudElement const* score = firstEnabledScore(layout);
    ASSERT_NE(score, nullptr);
    expectRightOfScore(*score, layout, 1280.0f, 720.0f);
}

TEST(BuildStampOriginTest, ShippedPlayerLayoutAt1536x864IsRightOfScoreAtItsTop) {
    HudLayout const layout = parseHudLayout(defaultHudLines());
    HudElement const* score = firstEnabledScore(layout);
    ASSERT_NE(score, nullptr);
    expectRightOfScore(*score, layout, 1536.0f, 864.0f);
}

TEST(BuildStampOriginTest, ShippedSpectatorLayoutIsRightOfScoreAtItsTop) {
    HudLayout const layout = parseHudLayout(defaultSpectatorLines());
    HudElement const* score = firstEnabledScore(layout);
    ASSERT_NE(score, nullptr);
    expectRightOfScore(*score, layout, 1280.0f, 720.0f);
}

TEST(BuildStampOriginTest, FollowsResolveHudRectForNonDefaultAnchorAndPivot) {
    HudLayout layout;
    layout.elements.push_back(
        parseOrDie("type=score anchor=bottom-right pivot=center offset=-50,-30 size=200,40"));
    expectRightOfScore(layout.elements[0], layout, 1280.0f, 720.0f);
}

TEST(BuildStampOriginTest, DisabledFirstScoreIsSkippedForTheEnabledSecond) {
    HudLayout layout;
    layout.elements.push_back(parseOrDie("type=score enabled=0 anchor=top offset=0,8 size=440,56"));
    layout.elements.push_back(parseOrDie("type=score anchor=top-left offset=20,30 size=100,20"));
    expectRightOfScore(layout.elements[1], layout, 1280.0f, 720.0f);
}

TEST(BuildStampOriginTest, NullLayoutFallsBackToCentreTop) {
    HudPoint const p = buildStampOrigin(nullptr, 1280.0f, 720.0f);
    EXPECT_FLOAT_EQ(p.x, 1280.0f / 2.0f);
    EXPECT_FLOAT_EQ(p.y, k_build_stamp_top_px);
}

TEST(BuildStampOriginTest, LayoutWithoutScoreFallsBackToCentreTop) {
    HudLayout layout;
    layout.elements.push_back(parseOrDie("type=panel anchor=top-left offset=8,8 size=10,10"));
    HudPoint const p = buildStampOrigin(&layout, 1536.0f, 864.0f);
    EXPECT_FLOAT_EQ(p.x, 1536.0f / 2.0f);
    EXPECT_FLOAT_EQ(p.y, k_build_stamp_top_px);
}

TEST(BuildStampOriginTest, OnlyDisabledScoreFallsBackToCentreTop) {
    HudLayout layout;
    layout.elements.push_back(parseOrDie("type=score enabled=0 anchor=top offset=0,8 size=440,56"));
    HudPoint const p = buildStampOrigin(&layout, 1280.0f, 720.0f);
    EXPECT_FLOAT_EQ(p.x, 1280.0f / 2.0f);
    EXPECT_FLOAT_EQ(p.y, k_build_stamp_top_px);
}

}  // namespace
}  // namespace unbound::render
