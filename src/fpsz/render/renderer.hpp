#pragma once

#include <SDL3/SDL.h>

#include "src/fpsz/physics/state.hpp"

namespace fpsz {

// Static affine transform from world millimeters to screen pixels.
// No camera follow in this milestone, just a fixed scale + offset.
struct Camera {
    double pixels_per_mm = 0.1;
    double origin_screen_x = 0.0;
    double origin_screen_y = 0.0;
};

Camera MakeDefaultCamera(int window_width, int window_height);

void DrawGround(SDL_Renderer* renderer, const Camera& camera, int window_width,
                 int window_height);
void DrawPlayer(SDL_Renderer* renderer, const Camera& camera, const PlayerState& state);

}  // namespace fpsz
