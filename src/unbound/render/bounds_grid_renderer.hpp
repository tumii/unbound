/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"

// Play-area boundary grid draw pass for the 3D render path.
//
// Owns one translucent graphics pipeline (terrain.vert + bounds_grid.frag) plus one vertex/index
// buffer holding TWO geometries of insetBounds(effectivePlayBounds(map), k_bounds_wall_inset_mm)
// (a rectangle's four faces or a circle's round wall),
// both uploaded once at construction since the play area is static map data: the tall vertical
// faces (buildBoundsGridMesh) for every in-game camera, spanning z from heightRangeMm(map).min -
// k_bounds_wall_below_mm to .max + k_bounds_wall_above_mm; and a flat overview ring
// (buildBoundsRingMesh) for the map-select camera only, k_bounds_overview_ring_width_mm wide at
// heightRangeMm(map).max + k_bounds_overview_ring_height_mm -- the map-select camera looks
// straight down (render/view_tuning.hpp's k_map_cam_pitch), exactly edge-on to a vertical face
// (zero projected area, never rasterized there), so it needs its own flat geometry instead.
// render() picks which one to draw from its own `overview` flag; the in-game wall records nothing
// when no wall can show a pixel for the fade focus (boundsGridInReach), the overview ring is always
// drawn. Drawn after every opaque pass
// (structures, terrain, entities): depth test on (so terrain/structures occlude it correctly) but
// depth write off (so overlapping faces blend rather than z-fighting each other out),
// straight-alpha blend -- the same state entity_renderer.cpp's translucent pipeline uses.
//
// Render-layer code is untyped -- no mp-units cross into render3d.

namespace unbound::render3d {

/// \brief The boundary-grid fragment uniform block, std140-trivial (five vec4, 80 bytes): the fade
///   focus xyz plus the overview flag in w, the style colour, then
///   {grid_spacing_mm, fade_start_mm, fade_full_mm, 0}, then the render camera's own world
///   position xyz (w unused) -- the near-camera fade's centre (a third-person camera standing
///   at/past the boundary plane otherwise paints the grid over the player's own body) -- then shape
///   = {center_x_mm, center_y_mm, radius_mm (0 = rectangle), tangent_spacing_mm}.
struct BoundsGridFragUniforms {
    float focus_pos_mm[4];
    float color[4];
    float params[4];
    float camera_pos_mm[4];
    float shape[4];
};
static_assert(sizeof(BoundsGridFragUniforms) == 80);

/// \brief Packs the block: focus = {x, y, z, overview ? 1 : 0}, colour copied r, g, b, a,
///   params = {style.grid_spacing_mm, draw_distance_mm, boundsGridFadeFullMm(draw_distance_mm), 0},
///   camera_pos_mm = {camera_x_mm, camera_y_mm, camera_z_mm, 0}, and shape from `bounds` (the
///   inset bounds the wall was built from): a rectangle gives {0, 0, 0, style.grid_spacing_mm}; a
///   circle gives {cx, cy, r, 2*pi*r / max(1, round(2*pi*r / style.grid_spacing_mm))}, the
///   spacing that closes the ring in whole cells.
/// \detail Pure; the only place the host-side order is decided, so a gtest pins it against the
///   GLSL declaration without a GPU. Packs `draw_distance_mm` as given (render() never draws the
///   in-game faces when it is <= 0).
[[nodiscard]] BoundsGridFragUniforms makeBoundsGridFragUniforms(
    float focus_x_mm, float focus_y_mm, float focus_z_mm, bool overview, BoundsStyle const& style,
    float camera_x_mm, float camera_y_mm, float camera_z_mm, PlayBoundsMm const& bounds,
    double draw_distance_mm);

/// \brief Slack added to the draw distance before the in-game boundary wall is skipped, in world
///   millimetres: covers the circle wall's chords lying inside the circle and float rounding in
///   the shader (engineering choice).
inline constexpr double k_bounds_grid_reach_margin_mm = 1000.0;

/// \brief True when the in-game boundary wall of `bounds` may show any pixel for a fade focus at
///   plan-view (focus_x_mm, focus_y_mm) and draw distance `draw_distance_mm`: `draw_distance_mm >
///   0` and d < draw_distance_mm + k_bounds_grid_reach_margin_mm, where d is the plan-view distance
///   from the focus to the outline of `bounds`.
/// \detail d is unsigned and measured to the outline, not to the area: a rectangle focus inside
///   gives the distance to its nearest side, one outside the Euclidean distance to the rectangle;
///   a circle gives |distance to the centre - radius| (so the centre of a circle of radius r has
///   d = r). When false, every wall fragment lies at least draw_distance_mm from the focus, where
///   bounds_grid.frag's distance fade is exactly 0, so not drawing the wall is pixel-identical.
///   Ignores the focus height. Pure.
/// \pre A well-formed `bounds` (see PlayBoundsMm).
[[nodiscard]] bool boundsGridInReach(PlayBoundsMm const& bounds, double focus_x_mm,
                                     double focus_y_mm, double draw_distance_mm);

class BoundsGridRenderer {
   public:
    /// \brief Builds both geometries of insetBounds(effectivePlayBounds(map),
    ///   k_bounds_wall_inset_mm) -- the tall in-game faces (buildBoundsGridMesh,
    ///   heightRangeMm(map).min - k_bounds_wall_below_mm to .max + k_bounds_wall_above_mm) and the
    ///   flat overview ring (buildBoundsRingMesh at heightRangeMm(map).max +
    ///   k_bounds_overview_ring_height_mm, `min(overview_ring_width_mm, limit)` wide, where limit
    ///   is half the inset rectangle's smaller side or the inset circle's radius) -- uploads them,
    ///   and creates the translucent pipeline (terrain.vert + bounds_grid.frag, cull none, depth
    ///   test on, depth write off, straight-alpha blend) matching `color_format`/`depth_format`.
    /// \pre `device` must outlive this renderer; `overview_ring_width_mm > 0`.
    /// \throws std::runtime_error on any GPU-object creation failure.
    BoundsGridRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                       SDL_GPUTextureFormat depth_format, GameMap const& map,
                       double overview_ring_width_mm);
    ~BoundsGridRenderer();

    BoundsGridRenderer(BoundsGridRenderer const&) = delete;
    BoundsGridRenderer& operator=(BoundsGridRenderer const&) = delete;
    BoundsGridRenderer(BoundsGridRenderer&&) = delete;
    BoundsGridRenderer& operator=(BoundsGridRenderer&&) = delete;

    /// \brief Records the boundary wall draw into `pass`: the tall in-game geometry, or the flat
    ///   overview ring when `overview` is set.
    /// \pre `pass` is already begun with a depth target; call after every opaque pass.
    /// \detail `mvp` is 16 floats, column-major (projection * view). `focus_*_mm` is the point the
    ///   distance fade is measured from (the ego, else the followed agent, else the camera);
    ///   ignored when `overview` replaces the whole shading with a solid k_bounds_overview_alpha
    ///   fill (map-select camera). `camera_*_mm` is the render camera's own world position, used
    ///   for the in-game near-camera fade (ignored when `overview`). `draw_distance_mm` is the
    ///   in-game draw distance (render::boundsGridDrawDistanceMm); when `overview` is false and it
    ///   is <= 0, nothing is recorded (no uniform push, no draw); with `overview` set it is
    ///   ignored. When `overview` is false and `boundsGridInReach(inset bounds, focus_x_mm,
    ///   focus_y_mm, draw_distance_mm)` is false, nothing is recorded either (no uniform push, no
    ///   draw).
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                float focus_x_mm, float focus_y_mm, float focus_z_mm, bool overview,
                float camera_x_mm, float camera_y_mm, float camera_z_mm, float draw_distance_mm);

   private:
    // A contiguous index range within the shared buffers, drawn with a base vertex offset (chunk
    // indices are chunk-local) -- one for the tall in-game geometry, one for the flat overview
    // ring.
    struct DrawRange {
        std::uint32_t first_index = 0;
        std::uint32_t num_indices = 0;
        std::int32_t vertex_offset = 0;
    };

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    DrawRange m_tall;
    DrawRange m_overview;
    BoundsStyle m_style;
    PlayBoundsMm m_inset_bounds;
};

}  // namespace unbound::render3d
