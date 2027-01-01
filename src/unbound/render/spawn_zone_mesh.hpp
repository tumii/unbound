/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"

// Pure spawn-zone overlay builder for the map/spawn-picking screen.
//
// Self-contained geometry kernel (no SDL, no ImGui, no mp-units beyond
// world's own sampling seam, no I/O): every authored SpawnZone's plan-view
// footprint goes through THE one tessellator (world/volume_sample.hpp's
// regionBoundaryLoop -- literally the curve pointInPlanShape tests a spawn
// against), then is draped over the surface a spawn stands on as a filled disc of
// triangles.
//
// BOTH render paths consume this one build: the 3D map-select camera uploads
// the draped vertices to the GPU, and the 2D bird's-eye view projects the same
// triangles' x/y through its top-down camera. Neither tessellates a footprint
// of its own.
//
// Zones are static map data (never mutated by the sim), so this runs ONCE per
// map at renderer construction, never per frame.

namespace unbound::render3d {

/// \brief One authored zone as drawable geometry.
/// \detail `team_id` is `effectiveSpawnZoneTeam(map, {}, i)`; 0 means unbound (serves every team,
///   zoneTeamServes). `zone_index` is that same `i` into `map.spawn_zones` -- the fill list itself
///   may be shorter than `map.spawn_zones` (a degenerate footprint contributes no fill at all), so
///   this is what a caller holding a mode's live per-zone-index override
///   (FrameScene::spawn_zone_effective_teams) looks its entry up by, not the fill's own position in
///   this vector.
struct SpawnZoneFill {
    std::uint8_t team_id = 0;
    std::size_t zone_index = 0;

    // Surface-draped fill, TerrainVertex layout (world mm + the surface's normal
    // there; the 3D pass draws it unlit, as a tint over the ground already
    // drawn, so the normal does not shade it). Triangle list, wound CCW seen
    // from +z.
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;

    // The footprint's own closed plan-view outline (world mm x/y, last point ==
    // first) -- what a 2D path strokes to keep the edge crisp. It is
    // regionBoundaryLoop of the footprint on a k_z_span carrier: a polygon zone
    // keeps exactly its authored vertices, a circle or wall zone its arc
    // tessellation, whatever the terrain under it.
    std::vector<std::array<double, 2>> boundary_xy_mm;
};

/// \brief Builds one fill per zone in `map.spawn_zones`, in authored order.
/// \detail Each fill's `team_id` is `effectiveSpawnZoneTeam(map, {}, i)` -- a spawn zone linked to
///   a `GameMap::zone` (world/spawn_zone.hpp) colours by that zone's authored owner, not its own
///   `team_id`, when the latter is 0. `arc_length_mm` is the boundary tessellation spacing (see
///   regionBoundaryLoop);
///   Every fill vertex (the centroid and each ring vertex) lies at its plan point with height
///   `spawnSurfaceHeight(map, x, y) + lift_mm`: the surface a spawn at that point stands on,
///   structure tops and the covering zone's `z_span` included. Its normal is the spawn layer's
///   there (layer `map.spawn_layer`, or 0 when absent: `sampleGround` for layer 0,
///   `layerSurfaceAt` otherwise) when that spawn surface is within 1 mm of the spawn layer's
///   height, and (0, 0, 1) otherwise. Height and normal are taken at the exact double plan
///   point; the stored `TerrainVertex` position is that point rounded to float, so re-querying
///   at the stored float point can give a different height near a zone rim or a structure edge.
///   `radial_rings` subdivides centroid -> boundary so the fill follows the surface instead of
///   cutting one flat chord across the whole footprint; `lift_mm` floats it above the surface,
///   the same ~1 m clearance the map screen's own markers take. Clearance only: the 3D pass
///   draws the fill as an always-on-top overlay (spawn_zone_renderer.hpp), so no height here
///   could make it visible or hide it. A zone whose footprint is degenerate (a boundary loop
///   that will not resolve) contributes nothing. Star-shaped-from-the-centroid footprints only
///   -- circles and walls always are; a concave polygon's fan can wind wrong on a reflex corner.
/// \todo ISSUE 26-08-03-00 Fix region clipping and polygon fan edge cases
[[nodiscard]] std::vector<SpawnZoneFill> buildSpawnZoneFills(GameMap const& map,
                                                             double arc_length_mm = 400.0,
                                                             int radial_rings = 4,
                                                             double lift_mm = 1000.0);

/// \brief The team a spawn-zone fill dims by: `effective_teams[zone_index]` when
///   `effective_teams` is non-empty (a mode's live per-zone owners, resolved through
///   `effectiveSpawnZoneTeam` -- FrameScene::spawn_zone_effective_teams), else `authored_team_id`
///   (the fill's own `SpawnZoneFill::team_id`, buildSpawnZoneFills' authored-owner colour). Shared
///   by both backends' dimming sites so neither ever reads `SpawnZoneFill::team_id` alone once a
///   live override is present.
/// \pre `effective_teams.empty() || zone_index < effective_teams.size()`.
[[nodiscard]] constexpr std::uint8_t teamOfFill(std::uint8_t authored_team_id,
                                                std::span<std::uint8_t const> effective_teams,
                                                std::size_t zone_index) {
    return effective_teams.empty() ? authored_team_id : effective_teams[zone_index];
}

/// \brief Whether the spawn screen draws a zone currently serving `zone_team` (teamOfFill's
///   result) for a viewer whose zones light for `viewer_team` (FrameScene::spawn_zone_team):
///   true when `viewer_team == k_spectator_team` or `zone_team == k_zone_neutral`, else exactly
///   zoneTeamServes(zone_team, viewer_team). Shared by both backends' zone drawing; a rejected
///   zone draws neither fill nor outline. Pure, constexpr.
/// \detail So: a spectator sees every zone, closed ones included; viewer 0 (teamless mode, or no
///   team picked yet) sees every open zone; a viewer on team t >= 1 sees open zones of team t and
///   of team 0, and every unowned flag zone, which he may not use (zoneTeamServes) and which
///   therefore draws in the weak tint of spawnZoneEffect's grey.
[[nodiscard]] constexpr bool spawnZoneShown(std::uint8_t zone_team, std::uint8_t viewer_team) {
    return viewer_team == k_spectator_team || zone_team == k_zone_neutral ||
           zoneTeamServes(zone_team, viewer_team);
}

/// \brief The hueless grey an unowned flag zone takes on the spawn screen (engineering value).
/// \detail For a viewer who may not use the zone, spawnZoneTint (render/visuals.hpp) makes it a
///   fill factor of 0.80, so the ground inside is a fifth darker, and spawnZoneOutlineColor an
///   outline of about 143 of 255, which carries the shape: dark map ground (about 48 of 255) lies
///   far below it. A lighter grey gains little outline and loses the fill.
inline constexpr Color k_neutral_zone_effect{128, 128, 128, 255};

/// \brief The effect colour the spawn screen tints and outlines a zone with that currently serves
///   `zone_team` (teamOfFill's result): `k_neutral_zone_effect` for `k_zone_neutral`, whatever the
///   palette, else `paletteTeam(palette, zone_team).effect` (MERC's for team 0 and for a closed
///   zone). Shared by both backends' zone drawing; the strength rule (spawnZoneTint,
///   spawnZoneOutlineColor) applies to it unchanged. Pure.
[[nodiscard]] inline Color spawnZoneEffect(ColorPalette const& palette, std::uint8_t zone_team) {
    return zone_team == k_zone_neutral ? k_neutral_zone_effect
                                       : paletteTeam(palette, zone_team).effect;
}

}  // namespace unbound::render3d
