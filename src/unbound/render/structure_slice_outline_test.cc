/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// drawStyledStructureSlices through a software renderer: a structure draws in the style it has now,
// its base's team included. Pictures are compared with each other, never with a colour.
#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/renderer.hpp"
#include "src/unbound/render/team_outline.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/types.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound {
namespace {

constexpr int k_size_px = 64;

// 100 mm a pixel, the world origin in the middle of the surface.
constexpr Camera k_camera{.pixels_per_mm = 0.01, .origin_screen_x = 32.0, .origin_screen_y = 32.0};

SDL_FColor sdlColor(LayerRgba const& c) { return SDL_FColor{c.r, c.g, c.b, c.a}; }

// A box of 2 m edges about the origin, marked for spawn zone `spawn_zone`.
StructurePrimitive markedBox(std::int32_t spawn_zone) {
    StructurePrimitive box;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 1000.0;
    box.half_z_mm = 1000.0;
    box.style.outline_spawn_zone = spawn_zone;
    return box;
}

// The pixels `draw` leaves on a black surface; empty when SDL fails.
template <typename Draw>
std::vector<std::uint8_t> pictureOf(Draw const& draw) {
    std::vector<std::uint8_t> picture;
    SDL_Surface* const surface = SDL_CreateSurface(k_size_px, k_size_px, SDL_PIXELFORMAT_RGBA32);
    if (surface == nullptr) {
        ADD_FAILURE() << SDL_GetError();
        return picture;
    }
    SDL_Renderer* const renderer = SDL_CreateSoftwareRenderer(surface);
    if (renderer == nullptr) {
        ADD_FAILURE() << SDL_GetError();
        SDL_DestroySurface(surface);
        return picture;
    }
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    draw(renderer);
    EXPECT_TRUE(SDL_FlushRenderer(renderer)) << SDL_GetError();
    for (int y = 0; y < k_size_px; ++y) {
        for (int x = 0; x < k_size_px; ++x) {
            std::array<Uint8, 4> p{};
            EXPECT_TRUE(SDL_ReadSurfacePixel(surface, x, y, &p[0], &p[1], &p[2], &p[3]));
            picture.insert(picture.end(), p.begin(), p.end());
        }
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    return picture;
}

std::vector<std::uint8_t> styledPicture(StructurePrimitive const& box,
                                        std::span<std::uint8_t const> spawn_zone_teams,
                                        ColorPalette const& palette) {
    return pictureOf([&](SDL_Renderer* renderer) {
        drawStyledStructureSlices(renderer, k_camera, std::span(&box, 1), Slice{}, spawn_zone_teams,
                                  palette);
    });
}

// The same box through drawStructureSlices in the slice colours of `style`.
std::vector<std::uint8_t> plainPicture(StructurePrimitive const& box, StructureStyle const& style) {
    SliceStructureColors const colors = sliceStructureColors(style);
    return pictureOf([&](SDL_Renderer* renderer) {
        drawStructureSlices(renderer, k_camera, std::span(&box, 1), Slice{}, sdlColor(colors.fill),
                            sdlColor(colors.outline));
    });
}

TEST(StyledStructureSlicesTest, AMarkedBoxDrawsInTheStyleItsBasesTeamGivesIt) {
    ColorPalette const palette;
    StructurePrimitive const box = markedBox(1);
    std::vector<std::vector<std::uint8_t>> pictures;
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}, k_zone_neutral}) {
        SCOPED_TRACE(int{team});
        std::array<std::uint8_t, 2> const teams{k_zone_neutral, team};
        pictures.push_back(styledPicture(box, teams, palette));
        EXPECT_EQ(pictures.back(),
                  plainPicture(box, render::drawnStructureStyle(box.style, teams, palette)));
    }
    EXPECT_NE(pictures[0], pictures[1]) << "the two teams' pictures differ";
    EXPECT_NE(pictures[0], pictures[2]) << "an owned and a neutral base's pictures differ";
    EXPECT_NE(pictures[1], pictures[2]) << "an owned and a neutral base's pictures differ";
}

TEST(StyledStructureSlicesTest, AnUnmarkedBoxDrawsInItsOwnStyleWhoeverHoldsTheBases) {
    ColorPalette const palette;
    StructurePrimitive const box = markedBox(k_no_outline_spawn_zone);
    std::array<std::uint8_t, 2> const teams{1, 2};
    std::vector<std::uint8_t> const own = plainPicture(box, box.style);
    EXPECT_EQ(styledPicture(box, teams, palette), own);
    EXPECT_EQ(styledPicture(box, {}, palette), own);
}

}  // namespace
}  // namespace unbound
