#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Affine transform from world millimeters to screen pixels. Horizontal
// offset follows the player (see FollowCamera), clamped so the view
// never shows past the map edges; scale is mouse-wheel-adjustable.
struct Camera {
    double m_pixels_per_mm = 0.1;
    double m_origin_screen_x = 0.0;
    double m_origin_screen_y = 0.0;
};

// Closest-zoom bound (the original fixed-scale default).
inline constexpr double k_max_pixels_per_mm = 0.15;

Camera makeDefaultCamera(int window_width, int window_height);

// Slice (the playable 2D cut through the map) is defined in core/types.hpp
// and shared with physics, which uses it to *constrain* the player to
// the line, not just orient controls -- see step()'s doc comment for why.

// Signed distance along the slice from its origin to world (x, y) --
// the 2D renderer's horizontal world coordinate.
double sliceCoordinate(const Slice& slice, double world_x, double world_y);

// Inverse of the main camera's world-to-screen transform: a screen pixel
// -> the world point on the slice plane (slice.origin + slice.direction
// * s, at the corresponding world z) that maps there. Used for aiming
// with the mouse cursor (e.g. picking a projectile's launch direction).
Vec3d screenToWorld(const Camera& camera, const Slice& slice, float screen_x, float screen_y);

// The range of slice coordinates ([s_min, s_max], both signed distances
// from slice.origin) for which the line stays inside the map's
// horizontal bounding square. Unlike just using map.width_m, this is
// exact for any origin/angle: a diagonal slice generally exits through a
// different point (and at a different distance) than an axis-aligned
// one would. Used to bound camera panning/zoom-out so the view can't
// show past where the slice actually leaves the map.
void sliceVisibleRange(const Slice& slice, const GameMap& map, double* s_min, double* s_max);

// Furthest-zoom bound: the scale at which the slice's entire in-map
// segment fits in the window.
double minPixelsPerMm(const GameMap& map, const Slice& slice, int window_width);

// Adjusts camera.pixels_per_mm by one mouse-wheel step (wheel_y, as from
// SDL_MouseWheelEvent::y), clamped to [min_pixels_per_mm, kMaxPixelsPerMm].
void applyZoom(Camera* camera, double wheel_y, double min_pixels_per_mm);

// Centers the camera on the player's position (projected onto the
// slice) and height. Horizontally, this is clamped so the visible
// window never extends past where the slice leaves the map (locking to
// the midpoint of the slice's in-map segment once the whole thing fits
// on screen); vertically there's no boundary, so it just follows.
void followCamera(Camera* camera, double target_slice_coord, double target_world_z,
                  const GameMap& map, const Slice& slice, int window_width, int window_height);

void drawGround(SDL_Renderer* renderer, const Camera& camera, const GameMap& map,
                const Slice& slice, int window_width, int window_height);
void drawPlayer(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                const PlayerState& state);

// One historical ego position, used to render the fading trail.
struct TrailEntry {
    std::int64_t m_timestamp_ns = 0;
    Vec3i m_position;
};

// Draws each trail entry as a capsule fading from 50% opacity (fresh) to
// fully transparent over the 1 second following its timestamp.
void drawTrail(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
               const std::vector<TrailEntry>& trail, std::int64_t now_ns);

// Same fade curve as DrawTrail, but as small red circles (kProjectileRadiusMm)
// instead of capsules -- one projectile's trail; call once per active
// projectile.
void drawProjectileTrail(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                         const std::vector<TrailEntry>& trail, std::int64_t now_ns);

// Draws the gravity/ground-friction/air-drag/thrust/net force vectors and
// the ground-normal vector as labeled arrows over the player, via ImGui's
// foreground draw list. Call between ImGui::NewFrame() and ImGui::Render().
void drawDebugVectors(const Camera& camera, const Slice& slice, const PlayerState& state);

// Draws each projectile as a filled red circle of its true world radius
// (kProjectileRadiusMm).
void drawProjectiles(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                     const std::vector<ProjectileState>& projectiles);

// --- Birds-eye view (map-select mode, used by the respawn flow) ---

// A top-down (world x,y -> screen x,y) camera fitting the whole map into
// the window.
struct BirdsEyeCamera {
    double m_pixels_per_mm = 0.0;
    double m_origin_screen_x = 0.0;
    double m_origin_screen_y = 0.0;
};

BirdsEyeCamera makeBirdsEyeCamera(const GameMap& map, int window_width, int window_height);

// Inverse of the birds-eye camera transform: screen pixel -> world (x,y).
Vec3d birdsEyeScreenToWorld(const BirdsEyeCamera& camera, float screen_x, float screen_y);

// Draws a coarse height-shaded grid of the whole map from above (darker
// = lower, lighter = higher), plus the spawn point (if chosen) and a
// preview line out to the current mouse position for picking the slice
// direction.
void drawBirdsEyeView(SDL_Renderer* renderer, const BirdsEyeCamera& camera, const GameMap& map,
                      const Vec3d* spawn_point, float mouse_x, float mouse_y);

}  // namespace fpsz
