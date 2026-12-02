/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/app/app_icon.hpp"
#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/render/screenshot.hpp"

namespace {

/// \brief One preview image: the icon's edge in pixels, the file name's suffix after the size
///   and, when `on_backdrop` is set, the opaque grey the icon is composited over.
struct PreviewShot {
    int size;
    char const* suffix;
    bool on_backdrop;
    std::uint8_t backdrop_grey;
};

constexpr std::array<PreviewShot, 12> k_preview_shots{{
    {16, "", false, 0},
    {24, "", false, 0},
    {32, "", false, 0},
    {48, "", false, 0},
    {64, "", false, 0},
    {128, "", false, 0},
    {256, "", false, 0},
    {32, "_on_dark", true, 0x20},
    {64, "_on_dark", true, 0x20},
    {256, "_on_dark", true, 0x20},
    {64, "_on_light", true, 0xe8},
    {256, "_on_light", true, 0xe8},
}};

/// \brief Straight-alpha RGBA8 `pixels` composited over the opaque grey `grey`: every alpha
///   becomes 255 and every colour channel round((c * a + grey * (255 - a)) / 255).
std::vector<std::uint8_t> overBackdrop(std::vector<std::uint8_t> pixels, std::uint8_t grey) {
    for (std::size_t at = 0; at + 3 < pixels.size(); at += 4) {
        int const alpha = pixels[at + 3];
        for (std::size_t channel = 0; channel < 3; ++channel) {
            int const mixed = pixels[at + channel] * alpha + grey * (255 - alpha);
            pixels[at + channel] = static_cast<std::uint8_t>((mixed + 127) / 255);
        }
        pixels[at + 3] = 255;
    }
    return pixels;
}

}  // namespace

/// \brief Writes the application icon's preview PNGs into the directory named by the one
///   argument; saveScreenshotTo prints each written path as `[screenshot] <path>`.
/// \detail The images are app_icon_<size>.png for 16, 24, 32, 48, 64, 128 and 256 pixels with
///   their alpha kept, app_icon_<size>_on_dark.png for 32, 64 and 256 pixels over opaque
///   #202020, and app_icon_<size>_on_light.png for 64 and 256 pixels over opaque #e8e8e8. Returns 0
///   when every image was written, 1 when one could not be written, and 2 with a usage line when
///   the directory argument is missing.
int main(int argc, char** argv) {
    if (argc != 2) {
        std::printf("usage: app_icon_preview <output directory>\n");
        return 2;
    }
    std::string const dir = argv[1];
    for (PreviewShot const& shot : k_preview_shots) {
        std::vector<std::uint8_t> icon = unbound::app::renderAppIcon(shot.size);
        unbound::ScreenshotPixels const pixels{
            shot.on_backdrop ? overBackdrop(std::move(icon), shot.backdrop_grey) : std::move(icon),
            shot.size, shot.size};
        std::string const path =
            dir + "/app_icon_" + std::to_string(shot.size) + shot.suffix + ".png";
        if (!unbound::app::saveScreenshotTo(pixels, path)) {
            std::printf("could not write %s\n", path.c_str());
            return 1;
        }
    }
    return 0;
}
