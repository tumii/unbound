#include "src/fpsz/render/renderer.hpp"

#include <cmath>
#include <vector>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/terrain.hpp"

namespace fpsz {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kArcSegments = 20;
constexpr double kPlayerRadiusMm = 400.0;

SDL_FPoint WorldToScreen(const Camera& camera, double world_x, double world_z) {
    SDL_FPoint p;
    p.x = static_cast<float>(camera.origin_screen_x + world_x * camera.pixels_per_mm);
    p.y = static_cast<float>(camera.origin_screen_y - world_z * camera.pixels_per_mm);
    return p;
}

}  // namespace

Camera MakeDefaultCamera(int window_width, int window_height) {
    Camera camera;
    camera.pixels_per_mm = 0.15;
    camera.origin_screen_x = window_width / 2.0;
    camera.origin_screen_y = window_height - 100.0;  // ground line 100px above the bottom edge
    return camera;
}

void DrawGround(SDL_Renderer* renderer, const Camera& camera, int window_width,
                 int window_height) {
    constexpr int kSamples = 80;
    const double half_width_mm = window_width / (2.0 * camera.pixels_per_mm);

    std::vector<SDL_FPoint> curve_points;
    curve_points.reserve(kSamples + 1);
    for (int i = 0; i <= kSamples; ++i) {
        const double x_mm = -half_width_mm + (2.0 * half_width_mm) * i / kSamples;
        const GroundSample ground = SampleGround(x_mm);
        curve_points.push_back(WorldToScreen(camera, x_mm, ground.height_mm));
    }

    // Solid-looking fill: a vertical curtain from the curve down to the
    // bottom of the window.
    SDL_SetRenderDrawColor(renderer, 70, 60, 55, 255);
    for (const SDL_FPoint& p : curve_points) {
        SDL_RenderLine(renderer, p.x, p.y, p.x, static_cast<float>(window_height));
    }

    SDL_SetRenderDrawColor(renderer, 150, 140, 130, 255);
    SDL_RenderLines(renderer, curve_points.data(), static_cast<int>(curve_points.size()));
}

void DrawPlayer(SDL_Renderer* renderer, const Camera& camera, const PlayerState& state) {
    const double center_x = static_cast<double>(state.position.x);
    const double center_z = static_cast<double>(state.position.z);
    const SDL_FColor color{0.3f, 0.8f, 0.5f, 1.0f};

    std::vector<SDL_Vertex> vertices;
    vertices.reserve(kArcSegments + 2);

    SDL_Vertex center_vertex;
    center_vertex.position = WorldToScreen(camera, center_x, center_z);
    center_vertex.color = color;
    center_vertex.tex_coord = SDL_FPoint{0.0f, 0.0f};
    vertices.push_back(center_vertex);

    // Arc from angle 0 to pi traces the upper half of the circle (z >= center),
    // i.e. a dome sitting flat-side-down on the ground.
    for (int i = 0; i <= kArcSegments; ++i) {
        const double angle = kPi * static_cast<double>(i) / static_cast<double>(kArcSegments);
        const double wx = center_x + kPlayerRadiusMm * std::cos(angle);
        const double wz = center_z + kPlayerRadiusMm * std::sin(angle);

        SDL_Vertex v;
        v.position = WorldToScreen(camera, wx, wz);
        v.color = color;
        v.tex_coord = SDL_FPoint{0.0f, 0.0f};
        vertices.push_back(v);
    }

    std::vector<int> indices;
    indices.reserve(kArcSegments * 3);
    for (int i = 1; i <= kArcSegments; ++i) {
        indices.push_back(0);
        indices.push_back(i);
        indices.push_back(i + 1);
    }

    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                        indices.data(), static_cast<int>(indices.size()));
}

}  // namespace fpsz
