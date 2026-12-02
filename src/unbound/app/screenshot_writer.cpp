/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/screenshot_writer.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <system_error>

#include "stb_image_write.h"

namespace unbound::app {
namespace {

/// \brief Encodes `pixels` as a PNG at `path`, creating `path`'s parent directory if absent.
/// \detail Rejects `pixels.width <= 0 || pixels.height <= 0` and a `data` buffer shorter than
///   `width * height * 4` bytes without touching the filesystem. Otherwise creates any missing
///   parent directories and calls `stbi_write_png` with 4 channels and stride `width * 4`,
///   returning whether it reported success.
bool writePng(ScreenshotPixels const& pixels, std::string const& path) {
    if (pixels.width <= 0 || pixels.height <= 0) return false;
    std::size_t const required =
        static_cast<std::size_t>(pixels.width) * static_cast<std::size_t>(pixels.height) * 4;
    if (pixels.data.size() < required) return false;

    std::filesystem::path const target(path);
    if (target.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) return false;
    }

    return stbi_write_png(path.c_str(), pixels.width, pixels.height, 4, pixels.data.data(),
                          pixels.width * 4) != 0;
}

}  // namespace

std::string saveScreenshot(ScreenshotPixels const& pixels, std::string const& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return {};

    auto const now = std::chrono::system_clock::now();
    std::time_t const tt = std::chrono::system_clock::to_time_t(now);
    std::tm const tm = *std::localtime(&tt);
    char timestamp[32];
    std::snprintf(timestamp, sizeof(timestamp), "screenshot_%04d%02d%02d_%02d%02d%02d.png",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    std::string const path = dir + "/" + timestamp;

    if (!writePng(pixels, path)) return {};

    std::printf("[screenshot] %s\n", path.c_str());
    return path;
}

bool saveScreenshotTo(ScreenshotPixels const& pixels, std::string const& path) {
    if (!writePng(pixels, path)) return false;
    std::printf("[screenshot] %s\n", path.c_str());
    return true;
}

}  // namespace unbound::app
