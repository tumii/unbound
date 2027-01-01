/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// team_outline.hpp: which team colours a marked structure's outline, the style it draws in, and
// both on the baked maps/ubdev_side_base.map.ubd as its side base changes hands.
#include "src/unbound/render/team_outline.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound::render {
namespace {

StructureStyle markedFor(std::int32_t spawn_zone) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    style.grid_color = LayerRgba{0.5f, 0.6f, 0.7f, 0.8f};
    style.outline_color = LayerRgba{0.9f, 0.8f, 0.7f, 0.6f};
    style.outline_spawn_zone = spawn_zone;
    return style;
}

// `style` with team `team`'s effect colour of `palette` as an opaque outline.
StructureStyle outlinedFor(StructureStyle style, std::uint8_t team, ColorPalette const& palette) {
    ColorF32 const effect = toFloat(paletteTeam(palette, team).effect);
    style.outline_color = LayerRgba{effect.r, effect.g, effect.b, 1.0f};
    return style;
}

void expectSameStyle(StructureStyle const& got, StructureStyle const& want) {
    EXPECT_EQ(got.fill_color, want.fill_color);
    EXPECT_EQ(got.grid_color, want.grid_color);
    EXPECT_EQ(got.outline_spawn_zone, want.outline_spawn_zone);
    EXPECT_FLOAT_EQ(got.outline_color.r, want.outline_color.r);
    EXPECT_FLOAT_EQ(got.outline_color.g, want.outline_color.g);
    EXPECT_FLOAT_EQ(got.outline_color.b, want.outline_color.b);
    EXPECT_FLOAT_EQ(got.outline_color.a, want.outline_color.a);
}

// --- outlineTeam ---

TEST(OutlineTeamTest, AnIndexInsideTheListReadsItsOwnEntry) {
    std::array<std::uint8_t, 3> const teams{1, 2, 3};
    EXPECT_EQ(outlineTeam(markedFor(0), teams), 1);
    EXPECT_EQ(outlineTeam(markedFor(2), teams), 3);
}

TEST(OutlineTeamTest, AnIndexOutsideTheListIsNoTeam) {
    std::array<std::uint8_t, 3> const teams{1, 2, 3};
    for (std::int32_t const zone : {k_no_outline_spawn_zone, -2, 3, 4}) {
        EXPECT_EQ(outlineTeam(markedFor(zone), teams), 0) << zone;
    }
}

TEST(OutlineTeamTest, OnlyANumberedEntryIsATeam) {
    for (std::uint8_t const team : {std::uint8_t{1}, k_max_teams}) {
        std::array<std::uint8_t, 1> const teams{team};
        EXPECT_EQ(outlineTeam(markedFor(0), teams), team);
    }
    for (std::uint8_t const none :
         {std::uint8_t{0}, std::uint8_t{k_max_teams + 1}, k_zone_neutral, k_zone_closed}) {
        std::array<std::uint8_t, 1> const teams{none};
        EXPECT_EQ(outlineTeam(markedFor(0), teams), 0) << int{none};
    }
}

TEST(OutlineTeamTest, AnEmptyListIsNoTeam) {
    EXPECT_EQ(outlineTeam(markedFor(0), {}), 0);
    EXPECT_EQ(outlineTeam(markedFor(k_no_outline_spawn_zone), {}), 0);
}

// --- drawnStructureStyle ---

TEST(DrawnStructureStyleTest, AnOwnedZoneReplacesOnlyTheOutlineByItsTeamsOpaqueEffect) {
    ColorPalette const palette;
    std::array<std::uint8_t, 2> const teams{1, 2};
    for (std::int32_t const zone : {0, 1}) {
        SCOPED_TRACE(zone);
        StructureStyle const style = markedFor(zone);
        expectSameStyle(drawnStructureStyle(style, teams, palette),
                        outlinedFor(style, teams.at(static_cast<std::size_t>(zone)), palette));
    }
}

TEST(DrawnStructureStyleTest, WithoutATeamTheWholeStyleIsItsOwn) {
    ColorPalette const palette;
    std::array<std::uint8_t, 2> const teams{k_zone_neutral, 1};
    for (std::int32_t const zone : {k_no_outline_spawn_zone, 0, 2}) {
        EXPECT_EQ(drawnStructureStyle(markedFor(zone), teams, palette), markedFor(zone)) << zone;
    }
    EXPECT_EQ(drawnStructureStyle(markedFor(1), {}, palette), markedFor(1)) << "empty list";
}

TEST(DrawnStructureStyleTest, AStyleWithoutAnOutlineGetsOneOnlyWhileOwned) {
    ColorPalette const palette;
    StructureStyle style = markedFor(0);
    style.outline_color = LayerRgba{};
    std::array<std::uint8_t, 1> const owned{2};
    std::array<std::uint8_t, 1> const neutral{k_zone_neutral};
    expectSameStyle(drawnStructureStyle(style, owned, palette), outlinedFor(style, 2, palette));
    EXPECT_EQ(drawnStructureStyle(style, neutral, palette), style);
}

TEST(DrawnStructureStyleTest, TheColourIsThePalettesEffectAndAlwaysOpaque) {
    ColorPalette palette;
    palette.teams[2] =
        ResolvedColors{Color{1, 2, 3, 255}, Color{4, 5, 6, 255}, Color{0, 51, 255, 7}};
    std::array<std::uint8_t, 1> const teams{2};
    StructureStyle want = markedFor(0);
    want.outline_color = LayerRgba{0.0f, 51.0f / 255.0f, 1.0f, 1.0f};
    expectSameStyle(drawnStructureStyle(markedFor(0), teams, palette), want);
}

// --- smoke: the shipped side-base map ---

// The live team of every spawn zone of `map` under `owners`.
std::vector<std::uint8_t> liveTeams(GameMap const& map, std::span<std::uint8_t const> owners) {
    std::vector<std::uint8_t> teams;
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        teams.push_back(effectiveSpawnZoneTeam(map, owners, i));
    }
    return teams;
}

// The southmost box stands at team 1's base, the northmost at team 2's, the eastmost at the side
// base.
TEST(TeamOutlineSideBaseTest, TheHomeBoxesKeepTheirTeamsAndTheSideBasesBoxFollowsItsOwner) {
    GameMap const map = loadMap("maps/ubdev_side_base.map.ubd");
    ASSERT_EQ(map.structures.size(), 3u);
    ASSERT_EQ(map.zones.size(), 1u);
    auto const [south, north] =
        std::ranges::minmax_element(map.structures, {}, &StructurePrimitive::center_y_mm);
    auto const east =
        std::ranges::max_element(map.structures, {}, &StructurePrimitive::center_x_mm);
    ColorPalette const palette;

    using Owners = std::vector<std::uint8_t>;
    Owners const before_the_first_match_state;
    for (Owners const& owners : {before_the_first_match_state, Owners{0}, Owners{1}, Owners{2}}) {
        std::uint8_t const owner = owners.empty() ? std::uint8_t{0} : owners[0];
        SCOPED_TRACE(owners.empty() ? -1 : int{owner});
        std::vector<std::uint8_t> const teams = liveTeams(map, owners);
        expectSameStyle(drawnStructureStyle(south->style, teams, palette),
                        outlinedFor(south->style, 1, palette));
        expectSameStyle(drawnStructureStyle(north->style, teams, palette),
                        outlinedFor(north->style, 2, palette));
        expectSameStyle(drawnStructureStyle(east->style, teams, palette),
                        owner == 0 ? east->style : outlinedFor(east->style, owner, palette));
    }
    EXPECT_EQ(east->style.outline_color, map.structure_style.outline_color)
        << "a neutral side base shows the map's own outline";
}

}  // namespace
}  // namespace unbound::render
