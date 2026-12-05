/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// A small, labelled synthetic equirectangular image for exercising the
// skybox bake/render path (world/map_compile_lib.hpp's bakeSkybox,
// render/skybox_renderer.hpp's SkyboxRenderer) end to end without any real
// sky asset. Test-only (see BUILD).
namespace unbound::testing {

/// \brief An 8-bit RGB equirectangular image: `width * height * 3` bytes,
/// row 0 at the image's top (bakeSkybox's SkyboxImage convention: top row =
/// zenith).
struct EquirectFixture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgb;
};

/// \brief Builds a `width` x `height` labelled equirect: the top sixth of
/// rows is white (the zenith cue, the direction bakeSkybox's +Z face
/// samples), the bottom sixth black (the nadir cue, -Z); the remaining
/// middle rows are four longitude bands, each 90 degrees wide and centred on
/// one side direction's own longitude (bakeSkybox's lon = atan2(d.y, d.x),
/// u = 0.5 - lon/2pi): red centred at lon 0 deg (+X), green at lon 90 deg
/// (+Y), blue at lon 180 deg (-X, straddling the image's left/right wrap
/// seam), yellow at lon -90 deg (-Y).
/// \pre `width > 0`, `height > 0`.
[[nodiscard]] inline EquirectFixture buildLabelledEquirectFixture(std::uint32_t width,
                                                                  std::uint32_t height) {
    EquirectFixture fixture;
    fixture.width = width;
    fixture.height = height;
    fixture.rgb.assign(static_cast<std::size_t>(width) * height * 3, 0);

    auto const set_pixel = [&](std::uint32_t x, std::uint32_t y, std::uint8_t r, std::uint8_t g,
                               std::uint8_t b) {
        std::size_t const i = (static_cast<std::size_t>(y) * width + x) * 3;
        fixture.rgb[i + 0] = r;
        fixture.rgb[i + 1] = g;
        fixture.rgb[i + 2] = b;
    };

    std::uint32_t const zenith_rows = height / 6 > 0 ? height / 6 : 1;
    std::uint32_t const nadir_rows = height / 6 > 0 ? height / 6 : 1;
    for (std::uint32_t y = 0; y < height; ++y) {
        bool const is_zenith = y < zenith_rows;
        bool const is_nadir = y + nadir_rows >= height;
        for (std::uint32_t x = 0; x < width; ++x) {
            if (is_zenith) {
                set_pixel(x, y, 255, 255, 255);
                continue;
            }
            if (is_nadir) {
                set_pixel(x, y, 0, 0, 0);
                continue;
            }
            // u = (x + 0.5) / width, the same texel-centre convention
            // bakeSkybox samples with; band edges at u = 0.125, 0.375,
            // 0.625, 0.875 so each 90-degree band is centred on its own
            // face's longitude (u = 0, 0.25, 0.5, 0.75 for -X, +Y, +X, -Y
            // respectively -- lon = (0.5 - u) * 2pi).
            double const u = (static_cast<double>(x) + 0.5) / static_cast<double>(width);
            if (u < 0.125 || u >= 0.875) {
                set_pixel(x, y, 0, 0, 255);  // -X: blue
            } else if (u < 0.375) {
                set_pixel(x, y, 0, 255, 0);  // +Y: green
            } else if (u < 0.625) {
                set_pixel(x, y, 255, 0, 0);  // +X: red
            } else {
                set_pixel(x, y, 255, 255, 0);  // -Y: yellow
            }
        }
    }
    return fixture;
}

}  // namespace unbound::testing
