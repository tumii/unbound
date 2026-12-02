/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/app_icon.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>

#include "src/unbound/app/app_icon_shape.hpp"

namespace unbound::app {

namespace {

/// \brief The pixel raster of one icon render: its edge in pixels and the logo units per pixel.
struct IconRaster {
    int size;
    float pixel;
};

/// \brief The logo x of pixel column `i`'s centre.
float columnCentre(IconRaster const& raster, int i) {
    return k_icon_view_x0 + (static_cast<float>(i) + 0.5F) * raster.pixel;
}

/// \brief The logo y of pixel row `j`'s centre.
float rowCentre(IconRaster const& raster, int j) {
    return k_icon_view_y0 + (static_cast<float>(j) + 0.5F) * raster.pixel;
}

/// \brief The first and last pixel index whose centre can lie within `reach` of the logo
///   interval [low, high] along one axis starting at `origin`, clamped to the raster.
/// \detail The range is empty (first > last) when the interval misses the raster.
std::array<int, 2> pixelRange(IconRaster const& raster, float origin, float low, float high,
                              float reach) {
    int const first = static_cast<int>(std::floor((low - reach - origin) / raster.pixel - 0.5F));
    int const last = static_cast<int>(std::ceil((high + reach - origin) / raster.pixel - 0.5F));
    return {std::max(first, 0), std::min(last, raster.size - 1)};
}

/// \brief The distance from (x, y) to the segment a-b; a zero-length segment is its point.
float segmentDistance(IconPoint a, IconPoint b, float x, float y) {
    float const dx = b.x - a.x;
    float const dy = b.y - a.y;
    float const length2 = dx * dx + dy * dy;
    float const t =
        length2 > 0.0F ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / length2, 0.0F, 1.0F) : 0.0F;
    return std::hypot(x - (a.x + t * dx), y - (a.y + t * dy));
}

/// \brief Per pixel, the distance from its centre to the closed walk `outline`, capped at
///   `reach` (logo units).
/// \detail Each segment writes only the pixels of its bounding box grown by `reach`, so the
///   cost follows the outline's length, not the raster's area.
std::vector<float> outlineDistances(std::span<IconPoint const> outline, IconRaster const& raster,
                                    float reach) {
    auto const size = static_cast<std::size_t>(raster.size);
    std::vector<float> distances(size * size, reach);
    for (std::size_t k = 0; k < outline.size(); ++k) {
        IconPoint const a = outline[k];
        IconPoint const b = outline[(k + 1) % outline.size()];
        auto const [i0, i1] =
            pixelRange(raster, k_icon_view_x0, std::min(a.x, b.x), std::max(a.x, b.x), reach);
        auto const [j0, j1] =
            pixelRange(raster, k_icon_view_y0, std::min(a.y, b.y), std::max(a.y, b.y), reach);
        for (int j = j0; j <= j1; ++j) {
            float const y = rowCentre(raster, j);
            for (int i = i0; i <= i1; ++i) {
                float& distance =
                    distances[static_cast<std::size_t>(j) * size + static_cast<std::size_t>(i)];
                distance = std::min(distance, segmentDistance(a, b, columnCentre(raster, i), y));
            }
        }
    }
    return distances;
}

/// \brief Per pixel, the signed distance from its centre to the closed walk `outline`: negative
///   inside (even-odd), capped at +-`reach` (logo units).
/// \detail Inside is decided per pixel row: a segment crosses the row when exactly one of its
///   ends lies above the row's centre line (an end on the line counts as below), and a pixel is
///   inside when an odd number of crossings lie left of its centre.
std::vector<float> signedDistances(std::span<IconPoint const> outline, IconRaster const& raster,
                                   float reach) {
    auto const size = static_cast<std::size_t>(raster.size);
    std::vector<float> distances = outlineDistances(outline, raster, reach);
    std::vector<std::vector<float>> crossings(size);
    for (std::size_t k = 0; k < outline.size(); ++k) {
        IconPoint const a = outline[k];
        IconPoint const b = outline[(k + 1) % outline.size()];
        auto const [j0, j1] =
            pixelRange(raster, k_icon_view_y0, std::min(a.y, b.y), std::max(a.y, b.y), 0.0F);
        for (int j = j0; j <= j1; ++j) {
            float const y = rowCentre(raster, j);
            if ((a.y < y) != (b.y < y)) {
                float const along = (y - a.y) / (b.y - a.y);
                crossings[static_cast<std::size_t>(j)].push_back(a.x + along * (b.x - a.x));
            }
        }
    }
    for (std::size_t j = 0; j < size; ++j) {
        std::vector<float>& row = crossings[j];
        std::ranges::sort(row);
        std::size_t passed = 0;
        for (std::size_t i = 0; i < size; ++i) {
            float const x = columnCentre(raster, static_cast<int>(i));
            while (passed < row.size() && row[passed] < x) {
                ++passed;
            }
            if (passed % 2 == 1) {
                distances[j * size + i] = -distances[j * size + i];
            }
        }
    }
    return distances;
}

/// \brief The share of a pixel covered by a shape whose edge lies `signed_distance` from the
///   pixel's centre: clamp(0.5 - signed_distance / pixel, 0, 1).
float coverage(float signed_distance, float pixel) {
    return std::clamp(0.5F - signed_distance / pixel, 0.0F, 1.0F);
}

/// \brief The coverage of the band k_icon_outline wide inside a shape's edge.
float bandCoverage(float signed_distance, float pixel) {
    return coverage(signed_distance, pixel) - coverage(signed_distance + k_icon_outline, pixel);
}

/// \brief The weights of a normalised Gaussian of `sigma` pixels, truncated at ceil(3 sigma)
///   pixels: 2 * ceil(3 sigma) + 1 entries summing to 1, the centre in the middle.
std::vector<float> gaussianKernel(float sigma) {
    int const radius = static_cast<int>(std::ceil(3.0F * sigma));
    std::vector<float> kernel(static_cast<std::size_t>(2 * radius + 1));
    float sum = 0.0F;
    for (int k = -radius; k <= radius; ++k) {
        float const offset = static_cast<float>(k) / sigma;
        float const weight = std::exp(-0.5F * offset * offset);
        kernel[static_cast<std::size_t>(k + radius)] = weight;
        sum += weight;
    }
    for (float& weight : kernel) {
        weight /= sum;
    }
    return kernel;
}

/// \brief `field` (size * size values, row by row) convolved with `kernel` along one axis:
///   along rows when `stride` is 1, along columns when `stride` is `size`; values outside the
///   square count as zero.
std::vector<float> blurAlongAxis(std::vector<float> const& field, std::vector<float> const& kernel,
                                 int size, int stride) {
    int const radius = static_cast<int>(kernel.size() / 2);
    int const line_stride = stride == 1 ? size : 1;
    std::vector<float> blurred(field.size(), 0.0F);
    for (int line = 0; line < size; ++line) {
        for (int at = 0; at < size; ++at) {
            float sum = 0.0F;
            int const first = std::max(at - radius, 0);
            int const last = std::min(at + radius, size - 1);
            for (int from = first; from <= last; ++from) {
                sum += field[static_cast<std::size_t>(line * line_stride + from * stride)] *
                       kernel[static_cast<std::size_t>(from - at + radius)];
            }
            blurred[static_cast<std::size_t>(line * line_stride + at * stride)] = sum;
        }
    }
    return blurred;
}

/// \brief A value as a byte: clamped to [0, 1], scaled to 0..255 and rounded to nearest.
std::uint8_t toByte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

/// \brief An SDL_PIXELFORMAT_RGBA32 surface of `size` pixels holding renderAppIcon(size), or
///   null when SDL cannot allocate it.
AppIconSurface createAppIconImage(int size) {
    AppIconSurface surface{SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32)};
    if (surface == nullptr) {
        return nullptr;
    }
    std::vector<std::uint8_t> const pixels = renderAppIcon(size);
    auto const row_bytes = static_cast<std::size_t>(size) * 4;
    for (std::size_t row = 0; row < static_cast<std::size_t>(size); ++row) {
        std::memcpy(static_cast<std::uint8_t*>(surface->pixels) +
                        row * static_cast<std::size_t>(surface->pitch),
                    pixels.data() + row * row_bytes, row_bytes);
    }
    return surface;
}

}  // namespace

std::vector<std::uint8_t> renderAppIcon(int size) {
    if (size < k_app_icon_min_size || size > k_app_icon_max_size) {
        return {};
    }
    IconRaster const raster{size, k_icon_view_side / static_cast<float>(size)};
    float const reach = k_icon_outline + 2.0F * raster.pixel;
    std::vector<float> const shield = signedDistances(k_icon_shield_outline, raster, reach);
    std::vector<float> const letter = signedDistances(k_icon_u_outline, raster, reach);

    auto const pixel_count = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    std::vector<float> source(pixel_count);
    for (std::size_t at = 0; at < pixel_count; ++at) {
        source[at] = std::max(bandCoverage(shield[at], raster.pixel),
                              bandCoverage(letter[at], raster.pixel));
    }
    std::vector<float> const kernel = gaussianKernel(k_icon_glow_sigma / raster.pixel);
    std::vector<float> const blurred =
        blurAlongAxis(blurAlongAxis(source, kernel, size, 1), kernel, size, size);

    std::vector<std::uint8_t> pixels(pixel_count * 4, 0);
    for (std::size_t at = 0; at < pixel_count; ++at) {
        float const unblurred = 1.0F - std::clamp(blurred[at], 0.0F, 1.0F);
        float const glow = 1.0F - (1.0F - source[at]) * unblurred * unblurred;
        float const alpha = glow + coverage(shield[at], raster.pixel) * (1.0F - glow);
        std::uint8_t const alpha_byte = toByte(alpha);
        if (alpha_byte == 0) {
            continue;
        }
        for (std::size_t channel = 0; channel < 3; ++channel) {
            pixels[at * 4 + channel] =
                toByte(static_cast<float>(k_icon_glow_rgb[channel]) / 255.0F * glow / alpha);
        }
        pixels[at * 4 + 3] = alpha_byte;
    }
    return pixels;
}

void SdlSurfaceDeleter::operator()(SDL_Surface* surface) const { SDL_DestroySurface(surface); }

AppIconSurface createAppIconSurface() {
    AppIconSurface base = createAppIconImage(k_app_icon_sizes[0]);
    if (base == nullptr) {
        return nullptr;
    }
    for (std::size_t k = 1; k < k_app_icon_sizes.size(); ++k) {
        AppIconSurface const alternate = createAppIconImage(k_app_icon_sizes[k]);
        if (alternate == nullptr || !SDL_AddSurfaceAlternateImage(base.get(), alternate.get())) {
            return nullptr;
        }
    }
    return base;
}

bool setAppWindowIcon(SDL_Window* window) {
    AppIconSurface const icon = createAppIconSurface();
    if (icon == nullptr || !SDL_SetWindowIcon(window, icon.get())) {
        std::printf("[icon] window icon not set: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

}  // namespace unbound::app
