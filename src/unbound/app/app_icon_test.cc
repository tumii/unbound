/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/app_icon.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "src/unbound/app/app_icon_shape.hpp"

namespace unbound::app {
namespace {

struct Px {
    int r, g, b, a;
};

Px pixelAt(std::vector<std::uint8_t> const& img, int size, int x, int y) {
    std::size_t const o = (static_cast<std::size_t>(y) * size + x) * 4;
    return {img[o], img[o + 1], img[o + 2], img[o + 3]};
}

bool nearGlow(Px const& p, int tol) {
    return std::abs(p.r - k_icon_glow_rgb[0]) <= tol && std::abs(p.g - k_icon_glow_rgb[1]) <= tol &&
           std::abs(p.b - k_icon_glow_rgb[2]) <= tol;
}

template <typename Pred>
bool anyPixel(std::vector<std::uint8_t> const& img, int size, Pred pred) {
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (pred(pixelAt(img, size, x, y))) {
                return true;
            }
        }
    }
    return false;
}

TEST(AppIcon, ValidSizesReturnSizeSquaredTimesFourBytes) {
    for (int size : {16, 17, 64, 255, 1024}) {
        EXPECT_EQ(renderAppIcon(size).size(), static_cast<std::size_t>(size) * size * 4) << size;
    }
    EXPECT_EQ(renderAppIcon(k_app_icon_min_size).size(),
              static_cast<std::size_t>(k_app_icon_min_size) * k_app_icon_min_size * 4);
}

TEST(AppIcon, SizesOutsideTheRangeReturnEmpty) {
    for (int size : {15, 1025, 0, -1, k_app_icon_min_size - 1, k_app_icon_max_size + 1}) {
        EXPECT_TRUE(renderAppIcon(size).empty()) << size;
    }
}

TEST(AppIcon, FourCornersAreFullyTransparent) {
    for (int size : {16, 64, 256}) {
        auto const img = renderAppIcon(size);
        for (auto [x, y] : std::array<std::array<int, 2>, 4>{
                 {{0, 0}, {size - 1, 0}, {0, size - 1}, {size - 1, size - 1}}}) {
            EXPECT_EQ(pixelAt(img, size, x, y).a, 0) << size << " " << x << "," << y;
        }
    }
}

TEST(AppIcon, EveryVisiblePixelIsTheGlowColourScaledByOneFactor) {
    for (int size : {64, 256}) {
        auto const img = renderAppIcon(size);
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                Px const p = pixelAt(img, size, x, y);
                if (p.a == 0) {
                    continue;
                }
                ASSERT_LE(p.r, p.g) << size << " " << x << "," << y;
                ASSERT_LE(p.b, p.g) << size << " " << x << "," << y;
                std::array<int, 3> const c{p.r, p.g, p.b};
                for (int k = 0; k < 3; ++k) {
                    double const expected =
                        static_cast<double>(k_icon_glow_rgb[k]) * p.g / k_icon_glow_rgb[1];
                    ASSERT_NEAR(c[k], expected, 2.0) << size << " " << x << "," << y << " ch " << k;
                }
            }
        }
    }
}

TEST(AppIcon, HasAnOpaqueBlackShieldInterior) {
    for (int size : {64, 256}) {
        EXPECT_TRUE(anyPixel(renderAppIcon(size), size, [](Px const& p) {
            return p.a == 255 && p.r == 0 && p.g == 0 && p.b == 0;
        })) << size;
    }
}

TEST(AppIcon, HasAnOpaqueFullGlowBandCore) {
    for (int size : {64, 256}) {
        EXPECT_TRUE(anyPixel(renderAppIcon(size), size, [](Px const& p) {
            return p.a == 255 && nearGlow(p, 1);
        })) << size;
    }
}

TEST(AppIcon, HasATranslucentGlowHalo) {
    for (int size : {64, 128, 256}) {
        EXPECT_TRUE(anyPixel(renderAppIcon(size), size, [](Px const& p) {
            return p.a > 0 && p.a < 255 && nearGlow(p, 1);
        })) << size;
    }
}

TEST(AppIcon, SameSizeGivesIdenticalBytes) {
    for (int size : {16, 64, 255}) {
        EXPECT_EQ(renderAppIcon(size), renderAppIcon(size)) << size;
    }
}

void expectSurfaceRowsMatch(SDL_Surface* s) {
    ASSERT_NE(s, nullptr);
    ASSERT_EQ(s->w, s->h);
    auto const expected = renderAppIcon(s->w);
    ASSERT_EQ(expected.size(), static_cast<std::size_t>(s->w) * s->w * 4);
    auto const* base = static_cast<std::uint8_t const*>(s->pixels);
    ASSERT_NE(base, nullptr);
    std::size_t const row = static_cast<std::size_t>(s->w) * 4;
    for (int y = 0; y < s->h; ++y) {
        ASSERT_EQ(std::memcmp(base + static_cast<std::size_t>(y) * s->pitch,
                              expected.data() + y * row, row),
                  0)
            << "edge " << s->w << " row " << y;
    }
}

// Runs without SDL_Init: no test in this file initialises SDL.
TEST(AppIconSurface, BaseIsRgba32AtTheFirstSize) {
    AppIconSurface const surface = createAppIconSurface();
    ASSERT_NE(surface, nullptr);
    EXPECT_EQ(surface->w, k_app_icon_sizes[0]);
    EXPECT_EQ(surface->h, k_app_icon_sizes[0]);
    EXPECT_EQ(surface->format, SDL_PIXELFORMAT_RGBA32);
}

TEST(AppIconSurface, ImagesAreTheSizesInOrderWithRenderedRows) {
    AppIconSurface const surface = createAppIconSurface();
    ASSERT_NE(surface, nullptr);
    int count = 0;
    SDL_Surface** images = SDL_GetSurfaceImages(surface.get(), &count);
    ASSERT_NE(images, nullptr);
    ASSERT_EQ(count, static_cast<int>(k_app_icon_sizes.size()));
    for (int i = 0; i < count; ++i) {
        EXPECT_EQ(images[i]->w, k_app_icon_sizes[i]) << i;
        EXPECT_EQ(images[i]->h, k_app_icon_sizes[i]) << i;
        expectSurfaceRowsMatch(images[i]);
    }
    SDL_free(images);
}

TEST(AppIconWindow, NullWindowReturnsFalse) { EXPECT_FALSE(setAppWindowIcon(nullptr)); }

// Smoke: the path main.cpp takes, minus the window.
TEST(AppIconSmoke, BaseImageHasTransparentCornerAndOpaqueBlack) {
    AppIconSurface const surface = createAppIconSurface();
    ASSERT_NE(surface, nullptr);
    auto const* px = static_cast<std::uint8_t const*>(surface->pixels);
    ASSERT_NE(px, nullptr);
    EXPECT_EQ(px[3], 0);
    bool black = false;
    for (int y = 0; y < surface->h && !black; ++y) {
        std::uint8_t const* row = px + static_cast<std::size_t>(y) * surface->pitch;
        for (int x = 0; x < surface->w; ++x) {
            std::uint8_t const* p = row + static_cast<std::size_t>(x) * 4;
            if (p[3] == 255 && p[0] == 0 && p[1] == 0 && p[2] == 0) {
                black = true;
                break;
            }
        }
    }
    EXPECT_TRUE(black);
}

}  // namespace
}  // namespace unbound::app
