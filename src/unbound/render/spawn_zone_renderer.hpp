/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"

// Spawn-zone draw pass for the 3D map-select camera. PICKER-ONLY: the pipeline
// defeats the depth buffer (see below), so drawing it in a gameplay view would
// paint zones through the world. The caller draws it on the map/spawn screen
// and nowhere else.
//
// Owns three graphics pipelines -- the ENTITY shaders (per-draw MVP + one flat
// RGBA, read from this pass's own record buffer) but NOT the entity depth state: depth test and
// depth write are both off, so the overlay wins against terrain and structures whatever their
// height. That is what makes it an overlay: on a multi-layer map the zone lies
// on the cave floor, under slabs the overview camera looks straight through,
// and its own world height cannot save it. The map-select camera is
// orthographic and top-down, so nothing else about the overlay's depth or
// height matters. Plus one vertex + one index buffer holding every
// buildSpawnZoneFills(map) fill, the veil quad and every fill's outline,
// uploaded once at construction -- zones are static map data, so only the
// per-draw records (render/entity_instances.hpp EntityInstance: the MVP and the
// colours) are rewritten per frame, by prepare().
//
// The fill is a TINT: it multiplies the colour already in the target by
// render/visuals.hpp's spawnZoneTint, unlit, so the ground's relief and the
// structure tops drawn before it stay visible inside the zone, in the zone's
// hue. The outline, a 1 px line strip in spawnZoneOutlineColor, is the crisp
// edge.
//
// Render-layer code is untyped -- no mp-units cross into render3d.

namespace unbound::render3d {

class SpawnZoneRenderer {
   public:
    /// \brief Builds + uploads the zone fills, their outlines and the veil quad and creates the
    ///   multiply, the outline and the alpha-blended pipeline matching
    ///   `color_format`/`depth_format`. A map with no spawn zones yields an empty renderer whose
    ///   render() is a no-op.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object failure.
    SpawnZoneRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                      SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~SpawnZoneRenderer();

    SpawnZoneRenderer(SpawnZoneRenderer const&) = delete;
    SpawnZoneRenderer& operator=(SpawnZoneRenderer const&) = delete;
    SpawnZoneRenderer(SpawnZoneRenderer&&) = delete;
    SpawnZoneRenderer& operator=(SpawnZoneRenderer&&) = delete;

    /// \brief Writes this frame's draw records for `render` and uploads them on `cmd`: one record
    ///   for the veil, one per zone fill and one per zone outline, as specified below. A map
    ///   without spawn zones records nothing.
    /// \pre `veil_alpha` in [0, 1]; called on the frame's command buffer outside any render pass,
    ///   before `render`.
    /// \throws std::runtime_error when the record upload buffer cannot be mapped.
    /// \detail `mvp` is 16 floats, column-major (projection * view; fills are world space).
    ///   Fill: multiplies the colour already in the target by `spawnZoneTint(effect, serves)`
    ///   (unlit, no emissive; the target's alpha is kept), so ground and structures drawn before it
    ///   stay visible in the zone's hue. Outline: the fill's `boundary_xy_mm` as a 1 px line strip
    ///   in `spawnZoneOutlineColor(effect, serves)`, opaque, unlit, at the veil's height. `effect`
    ///   is `opaqueSdlColor(paletteTeam(palette, t).effect)` (each of r, g, b the palette byte /
    ///   255, alpha 1 whatever the palette's alpha) of `t = teamOfFill(zone team, effective_teams,
    ///   zone index)`; `serves` is `!own_dimmed && zoneTeamServes(t, viewer_team)`.
    ///   `effective_teams` (FrameScene::spawn_zone_effective_teams, empty = none) overrides each
    ///   zone's authored team, one entry per `map.spawn_zones`. `own_dimmed`
    ///   (FrameScene::spawn_zone_own_dimmed) draws the zones `viewer_team` may use like the rest.
    ///   A zone for which `spawnZoneShown(t, viewer_team)` is false (render/spawn_zone_mesh.hpp)
    ///   draws neither fill nor outline in the following `render`; the veil is unaffected.
    ///   The veil (FrameScene::spawn_zone_veil) is one quad over the map extent grown by 100 km on
    ///   every side, so it covers the whole map-select view at any aspect, at 1 m above the
    ///   highest terrain sample or structure top, in k_spawn_veil_rgb at `veil_alpha`,
    ///   alpha-blended; `veil_alpha` 0 draws none. Nothing carries an emissive
    ///   term. Depth test and depth write are off for all three, which is why this pass is
    ///   picker-only.
    void prepare(SDL_GPUCommandBuffer* cmd, float const mvp[16], ColorPalette const& palette,
                 std::uint8_t viewer_team, std::span<std::uint8_t const> effective_teams = {},
                 bool own_dimmed = false, float veil_alpha = 0.0F);

    /// \brief Records the veil (when the last `prepare`'s `veil_alpha > 0`), then every zone's
    ///   fill, then every zone's outline into `pass`, as an overlay over whatever is already
    ///   there, with the records the last `prepare` uploaded (see there for what each draw shows).
    /// \pre `pass` is begun by the caller with the matching colour and depth targets.
    /// \detail Each draw pushes its record index (render/entity_instances.hpp EntityDrawParams)
    ///   on vertex slot 0, with the record buffer bound as vertex and fragment storage buffer 0
    ///   after every pipeline bind, and `packSceneLight(k_neutral_scene_light)`
    ///   (render/scene_light.hpp) pushed on fragment uniform slot 0 after every pipeline bind (the
    ///   shader's `SceneLight` block; the draws are unlit). Draws nothing when no `prepare` ran
    ///   since the last `render`, or for a map without spawn zones.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass);

   private:
    // One zone's index range within the shared buffers, drawn with a base
    // vertex offset (fill indices are fill-local, as in TerrainRenderer).
    struct ZoneDraw {
        std::uint32_t first_index = 0;
        std::uint32_t num_indices = 0;
        std::int32_t vertex_offset = 0;
        std::uint8_t team_id = 0;
        // SpawnZoneFill::zone_index -- what `effective_teams` in render() is indexed by, since a
        // degenerate footprint's fill is skipped and would otherwise desync this list's own
        // position from map.spawn_zones.
        std::size_t spawn_zone_index = 0;
        // The zone's closed outline within the shared vertex buffer, drawn unindexed as a line
        // strip. Unused by the veil.
        std::uint32_t outline_first_vertex = 0;
        std::uint32_t outline_vertex_count = 0;
    };

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_multiply_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_outline_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_blend_pipeline = nullptr;
    ZoneDraw m_veil;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::vector<ZoneDraw> m_zones;
    /// \brief The draw records the entity shaders read: record 0 the veil, `1 + k` zone `k`'s
    ///   fill, `1 + m_zones.size() + k` its outline.
    SDL_GPUBuffer* m_instance_buffer = nullptr;
    /// \brief The upload buffer `prepare` writes the records into, as large as the record buffer.
    SDL_GPUTransferBuffer* m_instance_upload = nullptr;
    /// \brief Whether `prepare` ran since the last `render`.
    bool m_prepared = false;
    /// \brief Whether the last `prepare` asked for the veil.
    bool m_draw_veil = false;
    /// \brief Per zone of `m_zones`, whether the last `prepare` found it shown (spawnZoneShown).
    std::vector<bool> m_zone_shown;
};

}  // namespace unbound::render3d
