/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/rubber_patch_visual.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/shadow_fit.hpp"
#include "src/unbound/render/shadow_map.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/view_cull.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/terrain_paint.hpp"

// Terrain draw pass for the 3D render path.
//
// Owns four colour pipelines -- unbiased for layer 0, back-culled for region
// walls, depth-biased for the other layers above 0 and front-culled with the
// opposite bias for ceilings -- plus a depth-only shadow-map pipeline, and
// one vertex + one index GPU buffer
// holding every chunk from buildTerrainChunks(map), uploaded once at
// construction. render() records the per-chunk indexed draws into a caller-
// provided render pass (the GpuContext owns the pass/depth lifecycle).
//
// Render-layer code is untyped -- no mp-units cross into render3d
// (GUIDELINES.md); this speaks only SDL and plain numbers.
//
// Layer depth bias: terrain_mesh's coincidence culling only drops a quad whose FOUR
// corners all match the layer below (see terrain_mesh.hpp's
// k_coincident_height_m). A quad with 1-3 coincident corners is genuinely
// different geometry rising off the floor, so it is drawn -- but on a
// converging rim it sits close enough to the floor's own coincident quad
// that the two z-fight along the meeting line. The fix is a true depth bias,
// not a vertex offset: moving vertices would pull layer>0 geometry away from
// region walls that are built to reach it EXACTLY (region_wall_mesh.hpp --
// "each quad vertex uses ITS OWN loop vertex's resolved z", and a
// k_layer_gap solid's cap is omitted entirely because the layer surface
// closes it), opening a crack at every wall/cap junction to fix a seam
// nobody would be looking at when it happened. Instead, every chunk built
// from a layer above 0 draws through a depth-biased graphics pipeline
// (m_pipeline_biased for a ground layer, biased towards the camera;
// m_pipeline_ceiling for a ceiling layer, biased away from it) with
// SDL_GPURasterizerState::enable_depth_bias set; its geometry is bit-identical to the unbiased
// pipeline's, only the rasterized depth value differs, so walls/caps/collision/picking/spawn all
// keep reading the one true, unmoved surface -- only the depth buffer's tie-
// break changes.
//
// Ceiling cull and bias: a ceiling layer (odd index) draws through a third
// pipeline (m_pipeline_ceiling), biased away from the camera by the same
// magnitude as the ground layers are biased towards it, with its upper side
// culled. A ceiling is the underside of a slab, so its upper side lies inside
// that slab and is never a visible surface, so it is culled. Where it shares
// an edge with ground whose surface faces the camera, a bias towards the camera
// would lift it in front of that ground beside the edge, so the ceiling loses
// every depth tie instead.
//
// Region walls: the one region-wall chunk draws through a fourth pipeline
// (m_pipeline_walls), unbiased like layer 0, with the back side culled. A
// wall's or cap's back side (the side its stored normal points away from)
// lies in rock and is never a visible surface; drawn, it would sit a hair
// behind a ceiling that ends at the wall and take pixels beside the shared
// edge from that ceiling, which is biased away from the camera.
//
// Sun shadow map: a fifth pipeline (m_pipeline_shadow) draws every chunk and region wall depth
// only, unculled and unbiased, into the map's shadow map (render/shadow_map.hpp, renderDepth).

namespace unbound::render3d {

/// \brief Rasterizer depth-bias constant factor (`SDL_GPURasterizerState::
///   depth_bias_constant_factor`) of a ground layer above 0, and the magnitude of a ceiling
///   layer's.
/// \detail Positive: camera3d.hpp's depth convention is reversed Z, near -> 1, far -> 0 with a
///   GREATER compare (`k_depth_compare_op`, depth_convention.hpp), so a LARGER depth value is
///   nearer and wins a tied compare -- pulling the biased layer's rasterized depth up is what makes
///   it draw in front of the near-coincident quad below it at the seam, instead of the two swapping
///   unpredictably frame to frame. Magnitude follows common depth-bias guidance for a
///   floating-point depth buffer (this renderer's `k_depth_format` is D32_FLOAT,
///   depth_convention.hpp): the factor multiplies the format's own per-fragment resolvable step,
///   not world millimetres, so a small constant (single digits) is already enough to dominate float
///   noise at the seam without visibly detaching anything -- there is no vertex to detach.
inline constexpr float k_layer_depth_bias_constant_factor = 4.0f;

/// \brief True for every layer above 0 (layer 0 is the map's own floor -- nothing sits below it to
///   tie with, so it never needs the biased pipeline).
/// \detail Pure predicate for which chunks draw through a pipeline with a depth bias
///   (`m_pipeline_biased`, or `m_pipeline_ceiling` for a ceiling layer); gtest-able without a
///   GPU device -- see terrain_renderer_test.cc.
[[nodiscard]] constexpr bool needsDepthBiasPipeline(std::size_t layer) { return layer > 0; }

/// \brief True for a ceiling layer (odd index): its chunks are drawn with their upper side
///   culled, so a ceiling is rasterised only when seen from below.
/// \detail A ceiling is the underside of a slab; the space directly above it is that slab, so its
///   upper side is never a visible surface, and it is culled: the ceiling pipeline does not
///   rasterise it. Pure predicate for which chunks draw through the ceiling pipeline; gtest-able
///   without a GPU device.
[[nodiscard]] constexpr bool cullsUpperSide(std::size_t layer) { return layer % 2 == 1; }

/// \brief The depth-bias constant factor the terrain chunks of `layer` are drawn with.
/// \detail Three classes:
///   - layer 0: exactly 0 (drawn unbiased, like region walls);
///   - an even layer above 0 (ground): `k_layer_depth_bias_constant_factor`, positive, so it wins
///     a depth tie against layer 0 and region walls;
///   - an odd layer (a ceiling, `cullsUpperSide`): `-k_layer_depth_bias_constant_factor`,
///     negative, so it loses a depth tie against every other terrain surface. A ceiling is the
///     underside of a slab: where it shares an edge with ground that faces the camera, the ground
///     is the surface to show.
///   The result is non-zero exactly when `needsDepthBiasPipeline(layer)`. Pure; gtest-able
///   without a GPU device. Every `std::size_t` is valid input.
[[nodiscard]] constexpr float layerDepthBiasConstantFactor(std::size_t layer) {
    if (layer == 0) return 0.0f;
    return cullsUpperSide(layer) ? -k_layer_depth_bias_constant_factor
                                 : k_layer_depth_bias_constant_factor;
}

/// \brief The terrain fragment uniform block, std140-trivial (fifteen vec4, 240 bytes): camera
///   xyz plus the distance fog weight in w (render/distance_fog.hpp), height range min/max in xy,
///   the layer's fill, grid and height-line colours as straight RGBA, then the scene light:
///   `light_dir` (xyz direction, w 0), `light_key` (rgb, a 0) and `light_ambient` (rgb, a 0); then
///   `shadow` (render/shadow_fit.hpp ShadowFragUniforms: the shadow matrix and its params); then
///   `fade_color` (straight rgba) and `fade_range_mm` (x: start, y: full, z = w = 0), the layer
///   style's fade.
struct TerrainFragUniforms {
    float camera_pos_mm[4];
    float height_range_mm[4];
    float fill_color[4];
    float grid_color[4];
    float height_line_color[4];
    float light_dir[4];
    float light_key[4];
    float light_ambient[4];
    render::ShadowFragUniforms shadow;
    float fade_color[4];
    float fade_range_mm[4];
};
static_assert(sizeof(TerrainFragUniforms) == 240);

/// \brief Packs one layer's uniforms: `camera_pos_mm = {x, y, z, w}` with `w = 0` when `overview`,
///   else `w = distanceFogWeight(camera_z_mm - range.max_mm)` (render/distance_fog.hpp), the fog
///   weight terrain.frag scales its distance fog by;
///   `height_range_mm = {range.min_mm, range.max_mm, 0, 0}`, and the three colours of `style`
///   copied r, g, b, a in order -- except that `grid_color[3]` and `height_line_color[3]` are the
///   style's alphas times that same `w` (their rgb still copied): the map-select view (`w = 0`)
///   shows neither the x/y grid nor the height lines, and a gameplay camera fades both out with
///   its height above the range max exactly as the fog clears, so a high view matches map select.
///   And
///   `light_dir = {light.direction, 0}`, `light_key = {light.key, 0}` and
///   `light_ambient = {light.ambient, 0}`, copied whatever `overview` is; `shadow` copied
///   unchanged, whatever `overview` is; and `fade_color` = the style's fade_color r, g, b, a and
///   `fade_range_mm = {fade_start_mm, fade_full_mm, 0, 0}`, copied unchanged whatever `overview`
///   is.
/// \detail Pure; the only place the host-side order of the block is decided, so a gtest can pin it
///   against the GLSL declaration without a GPU.
[[nodiscard]] TerrainFragUniforms makeTerrainFragUniforms(float camera_x_mm, float camera_y_mm,
                                                          float camera_z_mm, bool overview,
                                                          HeightRangeMm range,
                                                          LayerStyle const& style,
                                                          render::SceneLight const& light,
                                                          render::ShadowFragUniforms const& shadow);

class TerrainRenderer {
   public:
    /// \brief Builds the terrain mesh from `map`, uploads it to GPU buffers, and creates the
    ///   graphics pipelines matching `color_format` (the swapchain format) and `depth_format` (the
    ///   GpuContext depth texture format). The shaders are the embedded terrain.vert/.frag SPIR-V.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object creation failure.
    TerrainRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                    SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~TerrainRenderer();

    TerrainRenderer(TerrainRenderer const&) = delete;
    TerrainRenderer& operator=(TerrainRenderer const&) = delete;
    TerrainRenderer(TerrainRenderer&&) = delete;
    TerrainRenderer& operator=(TerrainRenderer&&) = delete;

    /// \brief Records the terrain draws into `pass`.
    /// \pre `pass` is already begun by the caller with a depth target.
    /// \detail `mvp` is 16 floats, column-major (projection * view, as laid out by camera3d.hpp --
    ///   upload-ready). `camera_x_mm`/`camera_y_mm`/`camera_z_mm` is the camera world position in
    ///   millimetres, used for distance fog. Pushes the vertex + fragment uniforms on `cmd`, binds
    ///   the buffers, and issues one indexed draw per chunk through four pipelines: layer 0
    ///   unbiased; region walls and caps unbiased with their back side (rock) culled; ceiling
    ///   layers biased away from the camera with the upper side culled; the other layers above 0
    ///   biased towards the camera. `overview` selects the fog-free look for the map-select
    ///   camera (otherwise the fog is weighted by the camera's height above the map, see
    ///   makeTerrainFragUniforms), lit by the same scene light as play. `rubber` is pushed as
    ///   fragment uniform slot 1 for every draw this frame (the shader's `RubberParams`). `lights`
    ///   is pushed as fragment uniform slot 3 for every draw this frame (the shader's
    ///   `LocalLights`). Pushes fragment slot 2 with makeTerrainPaintFragUniforms(map paints, chunk
    ///   layer, overview) whenever slot 0 is pushed for a layer; the region-wall draws get a slot-2
    ///   block with count 0, so walls are never painted. A terrain chunk whose bounding sphere
    ///   (`terrainChunkSphere`) is outside `frustum` (`sphereOutside`, render/view_cull.hpp) is not
    ///   drawn; the region-wall draw is always drawn. `frustum` is the view volume of the matrix in
    ///   `mvp`; a default-constructed one draws every chunk. `light` is the frame's scene light
    ///   (render/scene_light.hpp), written into every slot 0 block and used by the shader in every
    ///   mode. `shadow.texture` and `shadow.sampler` are bound at fragment sampler slot 0 after
    ///   every pipeline bind and `shadow.uniforms` is written into every slot 0 block; with
    ///   `uniforms.params[3]` 0 the terrain draws as without shadows. `cutaway` (cutawayActive
    ///   this frame): when set and the map has a cutaway layer g (cutawayLayer), records the
    ///   chunks of layers below g, the cut floor of g (buildCutawayChunks) and the region walls of
    ///   cutawayWallMap(map, g) instead of the chunks of layers g and above and the full wall
    ///   mesh; otherwise exactly the draws above.
    /// \pre `shadow.texture` and `shadow.sampler` are valid GPU objects (render/shadow_map.hpp).
    /// \todo ISSUE 26-07-19-01 Terrain renderer culling, vertex waste, far edge and AA
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                ViewFrustum const& frustum, float camera_x_mm, float camera_y_mm, float camera_z_mm,
                bool overview, render::RubberPatchFragUniforms const& rubber,
                render::LocalLightFragUniforms const& lights, render::SceneLight const& light,
                ShadowBinding const& shadow, bool cutaway);

    /// \brief The box of every vertex this renderer draws (chunks and region walls), world mm;
    ///   empty (`min > max`) for a map without terrain geometry.
    [[nodiscard]] render::ShadowBounds boundsMm() const { return m_bounds; }

    /// \brief Records every chunk and region wall into `pass` as depth only, transformed by
    ///   `matrix` (16 floats, column-major, world mm to clip; `render::ShadowFit::matrix`).
    /// \pre `pass` has a depth target of `k_depth_format` and no colour target.
    /// \detail No culling of any kind and no depth bias: both sides of every surface are drawn,
    ///   with depth test and write on and `k_depth_compare_op`. Pushes `matrix` as vertex uniform
    ///   slot 0 on `cmd`. Records nothing for a map without terrain geometry.
    void renderDepth(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const matrix[16]);

   private:
    // A contiguous index range within the shared buffers, drawn with a base
    // vertex offset (chunk indices are chunk-local; see terrain_mesh.hpp).
    // `biased`, `ceiling` and `wall` select which of the four pipelines
    // draws it (see header comment) -- `biased` and `ceiling` set once at
    // construction from the source TerrainChunk's layer via
    // needsDepthBiasPipeline and cullsUpperSide; region-wall geometry has
    // `biased` and `ceiling` false and `wall` true.
    // `layer` indexes GameMap::layers (region-wall geometry uses layer 0) --
    // render() pushes new fragment uniforms whenever it changes between
    // consecutive draws of the same pass.
    struct ChunkDraw {
        std::uint32_t first_index = 0;
        std::uint32_t num_indices = 0;
        std::int32_t vertex_offset = 0;
        bool biased = false;
        bool ceiling = false;
        bool wall = false;
        std::size_t layer = 0;
        BoundingSphere sphere;
    };

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;         // layer 0
    SDL_GPUGraphicsPipeline* m_pipeline_walls = nullptr;   // region walls: back side culled
    SDL_GPUGraphicsPipeline* m_pipeline_biased = nullptr;  // even layer > 0 terrain
    SDL_GPUGraphicsPipeline* m_pipeline_ceiling =
        nullptr;  // odd-layer terrain: biased away from the camera, upper side culled
    SDL_GPUGraphicsPipeline* m_pipeline_shadow =
        nullptr;  // depth only, no colour target, nothing culled, unbiased (renderDepth)
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::vector<ChunkDraw> m_chunks;

    // The map's cutaway layer (cutawayLayer), and the draws render() records in its place with
    // the cutaway on: the cut floor's chunks, then the walls of cutawayWallMap (`wall` true).
    // Empty without a cutaway layer.
    std::optional<std::size_t> m_cutaway_layer;
    std::vector<ChunkDraw> m_cutaway_chunks;

    // The box of every uploaded vertex position, world mm; empty (min > max) without geometry.
    render::ShadowBounds m_bounds{};

    // Min/max terrain height in millimetres, passed to the fragment shader for
    // the height palette (computed once from the map at construction).
    float m_min_height_mm = 0.0f;
    float m_max_height_mm = 0.0f;

    // One LayerStyle per GameMap::layers entry, copied at construction; index
    // == ChunkDraw::layer.
    std::vector<LayerStyle> m_layer_styles;

    // GameMap::terrain_paints, copied at construction; packed per layer at slot 2.
    std::vector<TerrainPaint> m_paints;
};

}  // namespace unbound::render3d
