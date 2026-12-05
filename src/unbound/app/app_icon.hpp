/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace unbound::app {

/// \brief Smallest icon edge renderAppIcon accepts, in pixels.
inline constexpr int k_app_icon_min_size = 16;
/// \brief Largest icon edge renderAppIcon accepts, in pixels.
inline constexpr int k_app_icon_max_size = 1024;
/// \todo ISSUE 26-11-25-21 The window icon's U merges with the rim at 32 px and below
/// \brief Edges of the images handed to SDL: the base first, then its alternates.
inline constexpr std::array<int, 3> k_app_icon_sizes{64, 128, 256};

/// \brief Renders the application icon: the black shield with its glowing rim and the glowing
///   outline of the capital U, on a transparent square.
/// \pre k_app_icon_min_size <= size <= k_app_icon_max_size; outside that range the result is
///   empty (no pixels), never undefined.
/// \detail Returns size * size * 4 bytes, RGBA8, rows top to bottom, straight (not
///   premultiplied) alpha. The square maps onto the view box of app_icon_shape.hpp: pixel
///   (i, j) samples the logo point (k_icon_view_x0 + (i + 0.5) p, k_icon_view_y0 + (j + 0.5) p),
///   p = k_icon_view_side / size. With sd the signed distance to an outline (negative inside,
///   even-odd) and cov(d) = clamp(0.5 - d / p, 0, 1):
///   shield coverage S = cov(sd_shield); band(sd) = cov(sd) - cov(sd + k_icon_outline);
///   glow source A = max(band(sd_shield), band(sd_u)); B = A blurred by a normalised separable
///   Gaussian of sigma k_icon_glow_sigma / p pixels, truncated at ceil(3 sigma) pixels (zero
///   outside the square); glow a_g = 1 - (1 - A)(1 - B)^2.
///   Output alpha = a_g + S (1 - a_g), rounded to 0..255; output RGB = k_icon_glow_rgb * a_g /
///   alpha, rounded, and 0, 0, 0 where the rounded alpha is 0.
///   So every pixel's colour is the glow colour scaled by one factor in [0, 1] (black inside
///   the shield away from the glow); the four corner pixels are fully transparent; outside the
///   shield only the translucent glow halo has alpha. The result depends on `size` alone:
///   two calls with the same size return identical bytes.
[[nodiscard]] std::vector<std::uint8_t> renderAppIcon(int size);

/// \brief Destroys an SDL surface (SDL_DestroySurface); a null pointer is ignored.
struct SdlSurfaceDeleter {
    void operator()(SDL_Surface* surface) const;
};

/// \brief An owned SDL surface.
using AppIconSurface = std::unique_ptr<SDL_Surface, SdlSurfaceDeleter>;

/// \brief Builds the window icon: an SDL_PIXELFORMAT_RGBA32 surface of k_app_icon_sizes[0]
///   pixels with one alternate image for each further entry of k_app_icon_sizes, in order.
/// \detail Each image's pixels are renderAppIcon(its size), row by row (the surface pitch may
///   exceed size * 4). Every alternate owns its pixels, so the base may outlive the caller's
///   other handles. Needs no SDL_Init. Returns null only when SDL cannot allocate a surface.
[[nodiscard]] AppIconSurface createAppIconSurface();

/// \brief Sets the application icon on `window` (taskbar, Alt+Tab, title bar).
/// \detail Builds createAppIconSurface() and passes it to SDL_SetWindowIcon; the surface is
///   released before returning (SDL keeps its own copy). Returns true when SDL accepted it.
///   On failure (null window, a desktop without icon support such as Wayland without
///   xdg_toplevel_icon_v1, or a surface allocation failure) prints one line
///   `[icon] window icon not set: <SDL error>` to stdout and returns false; it never aborts.
bool setAppWindowIcon(SDL_Window* window);

}  // namespace unbound::app
