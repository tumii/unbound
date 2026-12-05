/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_element_style.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <utility>
#include <variant>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/color.hpp"

namespace unbound::render {
namespace {

// Team 0 (MERC) and a numbered team.
constexpr std::initializer_list<std::uint8_t> k_teams{0, 1, 2};

HudColor rgbAt(Color const& c, std::uint8_t alpha) { return HudColor{c.r, c.g, c.b, alpha}; }

HudElement voiceMenu() {
    HudElement e;
    e.type = HudElementType::k_voice_menu;
    return e;
}

// -- hudElementBorderColor / hudElementBgColor ---------------------------------------------------

TEST(HudElementBorderColorTest, WithoutTeamBorderItIsTheElementsColour) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.color = HudColor{10, 20, 30, 40};
    for (std::uint8_t const team : k_teams) {
        EXPECT_EQ(hudElementBorderColor(e, palette, team), e.color) << int{team};
    }
}

TEST(HudElementBorderColorTest, WithTeamBorderItIsTheTeamsEffectRgbAtTheColoursAlpha) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.team_border = true;
    e.color = HudColor{10, 20, 30, 77};
    for (std::uint8_t const team : k_teams) {
        EXPECT_EQ(hudElementBorderColor(e, palette, team),
                  rgbAt(paletteTeam(palette, team).effect, 77))
            << int{team};
    }
}

TEST(HudElementBgColorTest, WithoutTeamBgItIsTheElementsBg) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.bg = HudColor{1, 2, 3, 112};
    for (std::uint8_t const team : k_teams) {
        EXPECT_EQ(hudElementBgColor(e, palette, team), e.bg) << int{team};
    }
}

TEST(HudElementBgColorTest, WithTeamBgItIsTheTeamsTeamRgbAtTheBgsAlpha) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.team_bg = true;
    e.bg = HudColor{1, 2, 3, 112};
    for (std::uint8_t const team : k_teams) {
        EXPECT_EQ(hudElementBgColor(e, palette, team), rgbAt(paletteTeam(palette, team).team, 112))
            << int{team};
    }
}

// -- voiceBoxStyle -------------------------------------------------------------------------------

TEST(VoiceBoxStyleTest, AbsentTokensGiveThePlateTheDefaultBorderAndTheDocumentedColours) {
    VoiceBoxStyle const s = voiceBoxStyle(voiceMenu(), ColorPalette{}, 1);
    EXPECT_FALSE(s.fill.has_value());
    EXPECT_EQ(s.border_px, 0.0f);
    EXPECT_EQ(s.key, (HudColor{255, 191, 64, 255}));
    EXPECT_EQ(s.cell, (HudColor{0, 0, 0, 120}));
    EXPECT_EQ(s.empty_cell, (HudColor{0, 0, 0, 40}));
}

TEST(VoiceBoxStyleTest, ABgWithoutTeamIsTheFill) {
    HudElement e = voiceMenu();
    e.bg = HudColor{12, 34, 56, 112};
    VoiceBoxStyle const s = voiceBoxStyle(e, ColorPalette{}, 1);
    ASSERT_TRUE(s.fill.has_value());
    EXPECT_EQ(*s.fill, e.bg);
}

TEST(VoiceBoxStyleTest, TeamBgFillsFromThePalette) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.bg = HudColor{0, 0, 0, 112};
    e.team_bg = true;
    for (std::uint8_t const team : k_teams) {
        VoiceBoxStyle const s = voiceBoxStyle(e, palette, team);
        ASSERT_TRUE(s.fill.has_value()) << int{team};
        EXPECT_EQ(*s.fill, hudElementBgColor(e, palette, team)) << int{team};
        EXPECT_EQ(*s.fill, rgbAt(paletteTeam(palette, team).team, 112)) << int{team};
    }
}

TEST(VoiceBoxStyleTest, TeamBgAloneSetsTheFillEvenWithATransparentBg) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.team_bg = true;
    VoiceBoxStyle const s = voiceBoxStyle(e, palette, 2);
    ASSERT_TRUE(s.fill.has_value());
    EXPECT_EQ(*s.fill, hudElementBgColor(e, palette, 2));
}

TEST(VoiceBoxStyleTest, ATeamBorderIsItsWidthInTheTeamsEffectAtTheColoursAlpha) {
    ColorPalette const palette;
    HudElement e = voiceMenu();
    e.border_px = 2.0f;
    e.team_border = true;
    e.color = HudColor{255, 255, 255, 200};
    for (std::uint8_t const team : k_teams) {
        VoiceBoxStyle const s = voiceBoxStyle(e, palette, team);
        EXPECT_EQ(s.border_px, 2.0f) << int{team};
        EXPECT_EQ(s.border, rgbAt(paletteTeam(palette, team).effect, 200)) << int{team};
    }
}

TEST(VoiceBoxStyleTest, ANonWhiteColourIsTheKeyAndOpaqueWhiteIsTheDefaultKey) {
    HudElement e = voiceMenu();
    e.color = HudColor{64, 192, 255, 255};
    EXPECT_EQ(voiceBoxStyle(e, ColorPalette{}, 1).key, e.color);
    // One step off opaque white is still a colour of its own.
    e.color = HudColor{255, 255, 255, 254};
    EXPECT_EQ(voiceBoxStyle(e, ColorPalette{}, 1).key, e.color);
    e.color = HudColor{255, 255, 255, 255};
    EXPECT_EQ(voiceBoxStyle(e, ColorPalette{}, 1).key, voiceBoxStyle(voiceMenu(), {}, 1).key);
}

TEST(VoiceBoxStyleTest, AFillAboveAlphaZeroIsTheCellAndAlphaZeroKeepsTheDefault) {
    HudColor const default_cell = voiceBoxStyle(voiceMenu(), ColorPalette{}, 1).cell;
    HudElement e = voiceMenu();
    e.fill = HudColor{48, 48, 48, 0};
    EXPECT_EQ(voiceBoxStyle(e, ColorPalette{}, 1).cell, default_cell);
    e.fill = HudColor{48, 48, 48, 1};
    EXPECT_EQ(voiceBoxStyle(e, ColorPalette{}, 1).cell, e.fill);
}

TEST(VoiceBoxStyleTest, TheEmptyCellIsTheCellsRgbAtAThirdOfItsAlpha) {
    for (auto const [alpha, third] : {std::pair<int, int>{120, 40}, {2, 0}, {255, 85}}) {
        HudElement e = voiceMenu();
        e.fill = HudColor{48, 96, 144, static_cast<std::uint8_t>(alpha)};
        VoiceBoxStyle const s = voiceBoxStyle(e, ColorPalette{}, 1);
        EXPECT_EQ(s.empty_cell, (HudColor{48, 96, 144, static_cast<std::uint8_t>(third)})) << alpha;
    }
}

TEST(VoiceBoxStyleTest, TheShippedLineDrawsInTheTeamsColours) {
    auto const parsed = parseHudElement(k_default_voice_menu_line, 0);
    ASSERT_TRUE(std::holds_alternative<HudElement>(parsed));
    HudElement const e = std::get<HudElement>(parsed);
    ColorPalette const palette;
    for (std::uint8_t const team : k_teams) {
        VoiceBoxStyle const s = voiceBoxStyle(e, palette, team);
        ASSERT_TRUE(s.fill.has_value()) << int{team};
        EXPECT_EQ(*s.fill, rgbAt(paletteTeam(palette, team).team, e.bg.a)) << int{team};
        EXPECT_GT(s.border_px, 0.0f) << int{team};
        EXPECT_EQ(s.border, rgbAt(paletteTeam(palette, team).effect, e.color.a)) << int{team};
    }
}

}  // namespace
}  // namespace unbound::render
