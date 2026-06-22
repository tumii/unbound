#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Affine transform from world millimeters to screen pixels. Horizontal
// offset follows the player (see FollowCamera), clamped so the view
// never shows past the map edges; scale is mouse-wheel-adjustable.
struct Camera {
    double pixels_per_mm = 0.1;
    double origin_screen_x = 0.0;
    double origin_screen_y = 0.0;
};

// Closest-zoom bound (the original fixed-scale default).
inline constexpr double kMaxPixelsPerMm = 0.15;

Camera MakeDefaultCamera(int window_width, int window_height);

// Furthest-zoom bound: the scale at which the map's full width fits in
// the window.
double MinPixelsPerMm(const GameMap& map, int window_width);

// Adjusts camera.pixels_per_mm by one mouse-wheel step (wheel_y, as from
// SDL_MouseWheelEvent::y), clamped to [min_pixels_per_mm, kMaxPixelsPerMm].
void ApplyZoom(Camera* camera, double wheel_y, double min_pixels_per_mm);

// Slice (the playable 2D cut through the map) is defined in core/types.hpp
// and shared with physics, which uses it to *constrain* the player to
// the line, not just orient controls -- see step()'s doc comment for why.

// Signed distance along the slice from its origin to world (x, y) --
// the 2D renderer's horizontal world coordinate.
double SliceCoordinate(const Slice& slice, double world_x, double world_y);

// Centers the camera on the player's position (projected onto the
// slice) and height. Horizontally, this is clamped so the visible
// window never extends past the map's edges (locking to the map center
// once the whole map fits on screen, using map.width_m as an
// approximation of the visible extent along the slice -- not exact for
// a diagonal slice, but close enough for this PoC); vertically there's
// no boundary, so it just follows.
void FollowCamera(Camera* camera, double target_slice_coord, double target_world_z,
                   const GameMap& map, int window_width, int window_height);

void DrawGround(SDL_Renderer* renderer, const Camera& camera, const GameMap& map,
                 const Slice& slice, int window_width, int window_height);
void DrawPlayer(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                const PlayerState& state);

// One historical ego position, used to render the fading trail.
struct TrailEntry {
    std::int64_t timestamp_ns = 0;
    Vec3i position;
};

// Draws each trail entry as a capsule fading from 50% opacity (fresh) to
// fully transparent over the 1 second following its timestamp.
void DrawTrail(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
               const std::vector<TrailEntry>& trail, std::int64_t now_ns);

// Draws the gravity/ground-friction/air-drag/thrust/net force vectors and
// the ground-normal vector as labeled arrows over the player, via ImGui's
// foreground draw list. Call between ImGui::NewFrame() and ImGui::Render().
void DrawDebugVectors(const Camera& camera, const Slice& slice, const PlayerState& state);

// --- Birds-eye view (map-select mode, used by the respawn flow) ---

// A top-down (world x,y -> screen x,y) camera fitting the whole map into
// the window.
struct BirdsEyeCamera {
    double pixels_per_mm = 0.0;
    double origin_screen_x = 0.0;
    double origin_screen_y = 0.0;
};

BirdsEyeCamera MakeBirdsEyeCamera(const GameMap& map, int window_width, int window_height);

// Inverse of the birds-eye camera transform: screen pixel -> world (x,y).
Vec3d BirdsEyeScreenToWorld(const BirdsEyeCamera& camera, float screen_x, float screen_y);

// Draws a coarse height-shaded grid of the whole map from above (darker
// = lower, lighter = higher), plus the spawn point (if chosen) and a
// preview line out to the current mouse position for picking the slice
// direction.
void DrawBirdsEyeView(SDL_Renderer* renderer, const BirdsEyeCamera& camera, const GameMap& map,
                       const Vec3d* spawn_point, float mouse_x, float mouse_y);

}  // namespace fpsz
