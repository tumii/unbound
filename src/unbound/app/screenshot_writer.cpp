#include "src/unbound/app/screenshot_writer.hpp"

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <system_error>

namespace unbound::app {

std::string saveScreenshot(ScreenshotPixels const& pixels, std::string const& dir) {
    std::filesystem::create_directories(dir);

    auto const now = std::chrono::system_clock::now();
    std::time_t const tt = std::chrono::system_clock::to_time_t(now);
    std::tm const tm = *std::localtime(&tt);
    char path[80];
    std::snprintf(path, sizeof(path), "%s/screenshot_%04d%02d%02d_%02d%02d%02d.bmp", dir.c_str(),
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);

    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        pixels.width, pixels.height, SDL_PIXELFORMAT_RGBA32,
        const_cast<void*>(static_cast<void const*>(pixels.data.data())), pixels.width * 4);
    if (surface == nullptr) return {};

    bool const ok = SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
    if (!ok) return {};

    std::printf("[screenshot] %s\n", path);
    return path;
}

bool saveScreenshotTo(ScreenshotPixels const& pixels, std::string const& path) {
    if (pixels.width <= 0 || pixels.height <= 0) return false;
    std::filesystem::path const target(path);
    if (target.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) return false;
    }

    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        pixels.width, pixels.height, SDL_PIXELFORMAT_RGBA32,
        const_cast<void*>(static_cast<void const*>(pixels.data.data())), pixels.width * 4);
    if (surface == nullptr) return false;

    bool const ok = SDL_SaveBMP(surface, path.c_str());
    SDL_DestroySurface(surface);
    if (ok) std::printf("[screenshot] %s\n", path.c_str());
    return ok;
}

}  // namespace unbound::app
