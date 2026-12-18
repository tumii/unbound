/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// drawSpawnZonesBirdsEye through a software renderer: the fill multiplies the
// overview under it by spawnZoneTint, the ground outside is untouched, and the
// caller's draw blend mode survives the call.

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer.hpp"
#include "src/unbound/render/spawn_zone_mesh.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

constexpr int k_size_px = 64;
constexpr std::uint8_t k_grey = 128;
constexpr std::uint8_t k_zone_team = 1;
constexpr std::uint8_t k_other_team = 2;

// flatFloor (16 m square around the origin) with one circular zone of
// `k_zone_team` at the origin.
GameMap oneZoneMap() {
    GameMap map = flatFloor();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.radius_mm = 4000.0;
    zone.team_id = k_zone_team;
    map.spawn_zones.push_back(zone);
    return map;
}

// The whole map fitted to the surface, centred on the origin.
render::OverviewView wholeSurfaceView(GameMap const& map) {
    render::OverviewView view;
    view.width = static_cast<float>(k_size_px);
    view.height = static_cast<float>(k_size_px);
    view.pixels_per_mm = k_size_px / (map.width_m * 1000.0);
    return view;
}

struct Pixel {
    int r = 0;
    int g = 0;
    int b = 0;
};

class SpawnZoneBirdsEyeTest : public ::testing::Test {
   protected:
    void SetUp() override {
        m_surface = SDL_CreateSurface(k_size_px, k_size_px, SDL_PIXELFORMAT_RGBA32);
        ASSERT_NE(m_surface, nullptr) << SDL_GetError();
        m_renderer = SDL_CreateSoftwareRenderer(m_surface);
        ASSERT_NE(m_renderer, nullptr) << SDL_GetError();
        SDL_SetRenderDrawColor(m_renderer, k_grey, k_grey, k_grey, 255);
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_NONE);
        SDL_RenderClear(m_renderer);
        SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
    }
    void TearDown() override {
        if (m_renderer != nullptr) SDL_DestroyRenderer(m_renderer);
        if (m_surface != nullptr) SDL_DestroySurface(m_surface);
    }

    void drawZones(std::uint8_t viewer_team, bool own_dimmed = false,
                   std::span<std::uint8_t const> effective_teams = {}) {
        GameMap const map = oneZoneMap();
        std::vector<render3d::SpawnZoneFill> const fills = render3d::buildSpawnZoneFills(map);
        ASSERT_EQ(fills.size(), 1u);
        drawSpawnZonesBirdsEye(m_renderer, wholeSurfaceView(map), fills, m_palette, viewer_team,
                               effective_teams, own_dimmed);
        ASSERT_TRUE(SDL_FlushRenderer(m_renderer)) << SDL_GetError();
    }

    Pixel pixelAt(int x, int y) const {
        Uint8 r = 0;
        Uint8 g = 0;
        Uint8 b = 0;
        Uint8 a = 0;
        EXPECT_TRUE(SDL_ReadSurfacePixel(m_surface, x, y, &r, &g, &b, &a)) << SDL_GetError();
        return Pixel{r, g, b};
    }

    void expectGreyTimes(Pixel p, SDL_FColor tint) const {
        constexpr int k_tolerance = 2;
        EXPECT_LE(std::abs(p.r - static_cast<int>(k_grey * tint.r + 0.5f)), k_tolerance) << p.r;
        EXPECT_LE(std::abs(p.g - static_cast<int>(k_grey * tint.g + 0.5f)), k_tolerance) << p.g;
        EXPECT_LE(std::abs(p.b - static_cast<int>(k_grey * tint.b + 0.5f)), k_tolerance) << p.b;
    }

    void expectUntouched(Pixel p) const {
        EXPECT_EQ(p.r, k_grey);
        EXPECT_EQ(p.g, k_grey);
        EXPECT_EQ(p.b, k_grey);
    }

    SDL_FColor effectOfZoneTeam(std::uint8_t team = k_zone_team) const {
        ColorF32 const c = toFloat(paletteTeam(m_palette, team).effect);
        return SDL_FColor{c.r, c.g, c.b, c.a};
    }

    SDL_Surface* m_surface = nullptr;
    SDL_Renderer* m_renderer = nullptr;
    ColorPalette const m_palette;
};

TEST_F(SpawnZoneBirdsEyeTest, AServingZoneMultipliesTheOverviewByItsTint) {
    drawZones(/*viewer_team=*/k_zone_team);
    expectGreyTimes(pixelAt(k_size_px / 2, k_size_px / 2),
                    spawnZoneTint(effectOfZoneTeam(), /*serves_viewer=*/true));
}

TEST_F(SpawnZoneBirdsEyeTest, AnOwnZoneDimmedLikeTheRestMultipliesTheOverviewByItsWeakerTint) {
    drawZones(/*viewer_team=*/k_zone_team, /*own_dimmed=*/true);
    expectGreyTimes(pixelAt(k_size_px / 2, k_size_px / 2),
                    spawnZoneTint(effectOfZoneTeam(), /*serves_viewer=*/false));
}

TEST_F(SpawnZoneBirdsEyeTest, AnotherTeamsZoneIsNotDrawnForATeamViewer) {
    drawZones(/*viewer_team=*/k_other_team);
    expectUntouched(pixelAt(k_size_px / 2, k_size_px / 2));
}

TEST_F(SpawnZoneBirdsEyeTest, AnotherTeamsZoneStaysHiddenWhenOwnZonesAreDimmed) {
    drawZones(/*viewer_team=*/k_other_team, /*own_dimmed=*/true);
    expectUntouched(pixelAt(k_size_px / 2, k_size_px / 2));
}

TEST_F(SpawnZoneBirdsEyeTest, ALiveOwnerOverrideDecidesWhoSeesTheZone) {
    std::uint8_t const live[] = {k_other_team};
    drawZones(/*viewer_team=*/k_zone_team, /*own_dimmed=*/false, live);
    expectUntouched(pixelAt(k_size_px / 2, k_size_px / 2));
}

TEST_F(SpawnZoneBirdsEyeTest, AClosedZoneIsNotDrawnForAnyPlayer) {
    std::uint8_t const live[] = {k_zone_closed};
    for (std::uint8_t const viewer : {std::uint8_t{0}, k_zone_team, k_other_team}) {
        drawZones(viewer, /*own_dimmed=*/false, live);
        expectUntouched(pixelAt(k_size_px / 2, k_size_px / 2));
    }
}

TEST_F(SpawnZoneBirdsEyeTest, ASpectatorSeesAnotherTeamsZoneAsNotServingThem) {
    drawZones(/*viewer_team=*/k_spectator_team);
    expectGreyTimes(pixelAt(k_size_px / 2, k_size_px / 2),
                    spawnZoneTint(effectOfZoneTeam(), /*serves_viewer=*/false));
}

TEST_F(SpawnZoneBirdsEyeTest, ASpectatorSeesAClosedZone) {
    std::uint8_t const live[] = {k_zone_closed};
    drawZones(/*viewer_team=*/k_spectator_team, /*own_dimmed=*/false, live);
    expectGreyTimes(pixelAt(k_size_px / 2, k_size_px / 2),
                    spawnZoneTint(effectOfZoneTeam(k_zone_closed), /*serves_viewer=*/false));
}

TEST_F(SpawnZoneBirdsEyeTest, GroundWellOutsideTheZoneIsUntouched) {
    drawZones(/*viewer_team=*/k_zone_team);
    for (Pixel const p : {pixelAt(2, 2), pixelAt(k_size_px - 3, k_size_px - 3)}) {
        EXPECT_EQ(p.r, k_grey);
        EXPECT_EQ(p.g, k_grey);
        EXPECT_EQ(p.b, k_grey);
    }
}

TEST_F(SpawnZoneBirdsEyeTest, TheCallersDrawBlendModeIsRestoredOnReturn) {
    for (std::uint8_t const viewer : {k_zone_team, k_other_team}) {
        drawZones(viewer);
        SDL_BlendMode mode = SDL_BLENDMODE_INVALID;
        ASSERT_TRUE(SDL_GetRenderDrawBlendMode(m_renderer, &mode));
        EXPECT_EQ(mode, SDL_BLENDMODE_BLEND);
    }
}

}  // namespace
}  // namespace unbound
