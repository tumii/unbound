#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/rubber_patch_visual.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/shadow_fit.hpp"
#include "src/unbound/render/shadow_map.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_data.hpp"

// Structure draw pass for the 3D render path.
//
// Owns three structure graphics pipelines (structures drawn from both sides;
// styled region walls after them with the back side culled; a depth-only one for the sun shadow
// map) plus one vertex + one index GPU buffer
// holding the structure mesh (buildStructureMesh(map)), then the feature meshes
// (render/feature_mesh.hpp), then the styled region walls (buildStyledRegionWallMesh(map))
// (structures and styled regions are few -- no chunking), uploaded once at construction. render()
// records one indexed draw per run of equal style (mergeStructureBatches) into a caller-provided
// render pass. Uses its own vertex shader (structure.vert, a copy of terrain.vert plus a per-vertex
// structure-local grid coordinate and crease-edge distance passthrough) and structure.frag (terrain
// palette/light/fog, a structure-local grid and a crease-edge outline, both tunable per structure;
// a feature draw has neither and takes a stone tone and its emission instead).
//
// Render-layer code is untyped -- no mp-units cross into render3d.

namespace unbound::render3d {

/// \brief The structure fragment uniform block, std140-trivial (fourteen vec4, 224 bytes): camera
///   xyz plus the distance fog weight in w (render/distance_fog.hpp), height range min/max in xy,
///   fill, grid and outline colours as straight RGBA, then the scene light: `light_dir` (xyz
///   direction, w 0), `light_key` (rgb, a 0) and `light_ambient` (rgb, a 0); then `shadow`
///   (render/shadow_fit.hpp ShadowFragUniforms: the shadow matrix and its params); then `feature`:
///   x 1 on a feature draw, else 0; y the draw's emission peak (0 in overview); z its look; w 0.
struct StructureFragUniforms {
    float camera_pos_mm[4];
    float height_range_mm[4];
    float fill_color[4];
    float grid_color[4];
    float outline_color[4];
    float light_dir[4];
    float light_key[4];
    float light_ambient[4];
    render::ShadowFragUniforms shadow;
    float feature[4];
};
static_assert(sizeof(StructureFragUniforms) == 224);

/// \brief Packs one draw's uniforms: `camera_pos_mm = {x, y, z, w}` with `w = 0` when `overview`,
///   else `w = distanceFogWeight(camera_z_mm - range.max_mm)` (render/distance_fog.hpp), the fog
///   weight structure.frag scales its distance fog by;
///   `height_range_mm = {range.min_mm, range.max_mm, 0, 0}`, and the three colours of `style`
///   copied r, g, b, a in order -- except that `overview` writes `grid_color[3] = 0`, and when
///   `overview` is set AND `style.outline_color.a == 0` (every stock map's default), the outline
///   colour is REPLACED with `{style.fill_color.r/g/b} * unbound::k_overview_structure_rim_darken`
///   at alpha 1 -- the same rim-from-fill rule overview/overview_structures.hpp's
///   `buildOverviewStructures` uses for the flat HUD minimap/2D bird's-eye, so a structure with no
///   authored outline still shows a crease edge on the map-select camera instead of reading as a
///   flat, edgeless slab. A map-authored outline (`a > 0`) is kept unchanged in both modes. And
///   `light_dir = {light.direction, 0}`, `light_key = {light.key, 0}` and
///   `light_ambient = {light.ambient, 0}`, copied whatever `overview` is; and `shadow` copied
///   unchanged, whatever `overview` is. And `feature = {feature ? 1 : 0, overview ? 0 : emissive,
///   look, 0}`: whether the draw is a feature mesh (render/feature_mesh.hpp), its emission peak
///   (none in overview, which shows no light) and its FeatureLook as a number.
/// \detail Pure; the only place the host-side order of the block is decided, so a gtest can pin it
///   against structure.frag's declaration.
[[nodiscard]] StructureFragUniforms makeStructureFragUniforms(
    float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview,
    HeightRangeMm const& range, StructureStyle const& style, render::SceneLight const& light,
    render::ShadowFragUniforms const& shadow, bool feature = false, float emissive = 0.0f,
    std::uint8_t look = 0);

/// \brief The draw runs a mesh's batches collapse to: consecutive batches with equal style,
///   feature, look and emissive merge, empty batches drop. Pure; what StructureRenderer records in
///   order.
/// \detail Returns runs in mesh order; each run's `first_index`/`index_count` spans its merged
///   batches. An empty `batches` yields an empty vector.
[[nodiscard]] std::vector<StructureBatch> mergeStructureBatches(
    std::vector<StructureBatch> const& batches);

/// \todo ISSUE 26-09-13-02 Fix structure outline, thin-structure and grid style issues
class StructureRenderer {
   public:
    /// \brief Builds the structure mesh, the feature meshes and the styled region wall mesh from
    ///   `map` (the features' batches after the structures', the walls' after both), uploads them,
    ///   and creates three pipelines matching
    ///   `color_format`/`depth_format`: one drawing structures from both sides, one drawing the
    ///   styled region walls and caps with their back side (the side in rock) culled, and one
    ///   depth-only pipeline for the sun shadow map. A map with no structures and no styled region
    ///   yields an empty renderer whose render() is a no-op.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object failure.
    StructureRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                      SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~StructureRenderer();

    StructureRenderer(StructureRenderer const&) = delete;
    StructureRenderer& operator=(StructureRenderer const&) = delete;
    StructureRenderer(StructureRenderer&&) = delete;
    StructureRenderer& operator=(StructureRenderer&&) = delete;

    /// \brief The box of every vertex this renderer draws (structures, features and styled region
    ///   walls),
    ///   world mm; empty (`min > max`) for an empty renderer.
    [[nodiscard]] render::ShadowBounds boundsMm() const { return m_bounds; }

    /// \brief Records every structure, feature and styled region wall into `pass` as depth only,
    ///   transformed by `matrix` (16 floats, column-major, world mm to clip).
    /// \pre `pass` has a depth target of `k_depth_format` and no colour target.
    /// \detail No culling and no depth bias. Pushes `matrix` as vertex uniform slot 0 on `cmd`. A
    ///   no-op for an empty renderer.
    void renderDepth(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const matrix[16]);

    /// \brief Records the structure draws into `pass`: one indexed draw per run of equal style,
    ///   structures and after them the feature meshes (one draw per feature, with its feature
    ///   uniforms) through the double-sided pipeline, then the styled region walls through the
    ///   back-culled one. A map with styled walls and no structure still draws its walls.
    /// \detail `mvp` is 16 floats, column-major (projection * view). `camera_x_mm`/`camera_y_mm`/
    ///   `camera_z_mm` is the camera world position for fog. `overview` selects the fog-free look
    ///   for the map-select camera (otherwise the fog is weighted by the camera's height above the
    ///   map, see makeStructureFragUniforms), lit by the same scene light as play (matches
    ///   TerrainRenderer); the structure-local grid is off in overview (`makeStructureFragUniforms`
    ///   zeroes its alpha) but the outline still draws -- substituted from the fill when the style
    ///   authored none, so overview structures always show a crease edge (see
    ///   `makeStructureFragUniforms`). `rubber` is pushed as fragment uniform slot 1 for every draw
    ///   this frame (the shader's `RubberParams`). `lights` is pushed as fragment uniform slot 2
    ///   for every draw this frame (the shader's `LocalLights`). `light` is the frame's scene light
    ///   (render/scene_light.hpp), written into every slot 0 block and used by the shader in every
    ///   mode. `shadow.texture` and `shadow.sampler` are bound at fragment sampler slot 0 after
    ///   every pipeline bind and `shadow.uniforms` is written into every slot 0 block; with
    ///   `uniforms.params[3]` 0 the structures draw as without shadows.
    /// \pre `shadow.texture` and `shadow.sampler` are valid GPU objects (render/shadow_map.hpp).
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview,
                render::RubberPatchFragUniforms const& rubber,
                render::LocalLightFragUniforms const& lights, render::SceneLight const& light,
                ShadowBinding const& shadow);

   private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;        // structures: both sides
    SDL_GPUGraphicsPipeline* m_pipeline_walls = nullptr;  // styled region walls: back culled
    SDL_GPUGraphicsPipeline* m_pipeline_shadow =
        nullptr;  // depth only, unculled, for the shadow map
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::vector<StructureBatch> m_draws;       // mergeStructureBatches(structure batches)
    std::vector<StructureBatch> m_wall_draws;  // mergeStructureBatches(styled wall batches)

    // Terrain height range in mm, for the shared height palette (from the map).
    float m_min_height_mm = 0.0f;
    float m_max_height_mm = 0.0f;

    render::ShadowBounds m_bounds{};  // box of every uploaded vertex position
};

}  // namespace unbound::render3d
