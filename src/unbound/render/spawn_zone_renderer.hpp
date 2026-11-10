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
// Owns one graphics pipeline of its own -- the ENTITY shaders (per-draw MVP +
// one flat RGBA, lit by the shared key light) but NOT the entity depth state:
// depth test and depth write are both off, so the fill wins against terrain and
// structures whatever their height. That is what makes it an overlay: on a
// multi-layer map the zone lies on the cave floor, under slabs the overview
// camera looks straight through, and its own world height cannot save it.
// The map-select camera is orthographic, so nothing else about the fill's depth
// matters. Plus one vertex + one index buffer holding every
// buildSpawnZoneFills(map) fill, uploaded once at construction -- zones are
// static map data, so nothing here is rebuilt per frame. render() records one
// indexed draw per zone, each with its team's own colour from
// render/visuals.hpp's palette.
//
// The fill is OPAQUE by intent (a zone must be unmistakable on a whole-map
// overview); it drapes on the surface a spawn stands on (spawnSurfaceHeight),
// carrying sampleGround's normal where that surface is within 1 mm of layer 0
// and (0, 0, 1) elsewhere, so the key light still shows the ground's relief
// underneath it as shading.
//
// Render-layer code is untyped -- no mp-units cross into render3d.

namespace unbound::render3d {

class SpawnZoneRenderer {
   public:
    /// \brief Builds + uploads the zone fills and the veil quad and creates the opaque and the
    ///   alpha-blended pipeline matching `color_format`/`depth_format`. A map with no spawn zones
    ///   yields an empty renderer whose render() is a no-op.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error (or similar) on any GPU-object failure.
    SpawnZoneRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                      SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~SpawnZoneRenderer();

    SpawnZoneRenderer(SpawnZoneRenderer const&) = delete;
    SpawnZoneRenderer& operator=(SpawnZoneRenderer const&) = delete;
    SpawnZoneRenderer(SpawnZoneRenderer&&) = delete;
    SpawnZoneRenderer& operator=(SpawnZoneRenderer&&) = delete;

    /// \brief Records the veil (when `veil_alpha > 0`) and then every zone's fill into `pass`, as
    ///   an overlay over whatever is already there.
    /// \detail `mvp` is 16 floats, column-major (projection * view -- the fills are already in
    ///   world space, so the entity shader's model matrix is the identity). `viewer_team` is the
    ///   team doing the picking: the zones it may spawn in draw at full strength, the rest dimmed
    ///   (render/visuals.hpp's spawnZoneColor of the zone team's `paletteTeam(palette, t).effect`).
    ///   `effective_teams` (FrameScene::spawn_zone_effective_teams, empty = none) overrides each
    ///   zone's authored team via `render3d::teamOfFill`, one entry per `map.spawn_zones` -- a
    ///   mode's live per-zone ownership. `own_dimmed` (FrameScene::spawn_zone_own_dimmed) draws the
    ///   zones `viewer_team` may use dimmed like the rest. With `glow` true
    ///   (FrameScene::glow_percent > 0), a fill `viewer_team` may use (zoneTeamServes of
    ///   teamOfFill, and `own_dimmed` false) carries a faint, hue-keeping emissive: its brightest
    ///   lit channel reaches at most the k_faint peak (glowForAlpha(GlowLevel::k_faint, 1)),
    ///   lowered so no channel below the brightest clips past 1 (the fill keeps its hue and
    ///   saturation, only the brightest channel(s) bloom); the others carry none; with `glow` false
    ///   no fill carries any emissive. The veil (FrameScene::spawn_zone_veil) is one quad over the
    ///   map extent grown by 1 km on every side, at 1 m above the highest terrain sample or
    ///   structure top, in k_spawn_veil_rgb at `veil_alpha`, alpha-blended, no depth test, no
    ///   emissive, drawn first; `veil_alpha` 0 draws none. A map without spawn zones draws nothing
    ///   at all.
    /// \pre `veil_alpha` in [0, 1].
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                ColorPalette const& palette, std::uint8_t viewer_team,
                std::span<std::uint8_t const> effective_teams = {}, bool own_dimmed = false,
                float veil_alpha = 0.0F, bool glow = false);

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
    };

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_blend_pipeline = nullptr;
    ZoneDraw m_veil;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::vector<ZoneDraw> m_zones;
};

}  // namespace unbound::render3d
