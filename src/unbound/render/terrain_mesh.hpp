/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/world/map_data.hpp"

// Pure terrain mesh builder for the 3D render path.
//
// This is a self-contained, dependency-free geometry kernel: no SDL, no
// ImGui, no mp-units, no I/O. It turns every layer of a GameMap heightfield
// into per-chunk vertex/index buffers ready for GPU upload.
//
// ---------------------------------------------------------------------------
// Vertex layout (TerrainRenderer uploads this verbatim -- do not change
// without updating it):
//
//   position float3 (world millimetres, x/y/z)
//   normal   float3 (unit vector, passed through from the map data)
//
// interleaved, 6 floats per vertex, no padding (TerrainVertex is a tightly
// packed pair of float[3] arrays -- see the static_assert in the .cpp).
//
// * World convention matches camera3d.hpp: right-handed, z-up, x/y
//   horizontal, millimetres. World (0, 0) is the map's horizontal center;
//   grid index (0, 0) of every layer sits at (-width_m/2, -depth_m/2) in
//   millimetres, matching world/map_data.hpp's sampleGround().
//
// * Heights and cell size are stored in metres in GameMap; this builder
//   converts to millimetres for the vertex data. Lattice vertices use their
//   normals exactly as stored (normalize-free passthrough) -- they are not
//   re-derived from the heightfield here. The extra vertices of a region-clipped
//   cell carry `layerSurfaceAt`'s normal or a renormalised blend of the stored
//   ones (buildTerrainChunks, "On a clipped layer").
//
// * Winding: counter-clockwise when viewed from +z (i.e. looking down the
//   -z axis at the x/y plane with x right, y "up" in the 2D sense). Each
//   grid cell (the quad between four adjacent samples) that no region clip
//   cuts becomes two triangles, split on Torque's least-deviation diagonal (world/
//   terrain_square.hpp `terrainSquareSplit45`) rather than a fixed corner -- vertices are true
//   heightfield sample points, never a flat cell. The geometric face normal
//   (cross product of the first two edges in index order) points the same
//   way as the stored vertex normals for ordinary up-facing terrain, for
//   either diagonal. A cell a region clip cuts is drawn as triangles of its
//   cut pieces instead (buildTerrainChunks, "On a clipped layer").
//
// * Chunking: each layer's grid is split into tiles of at most
//   cells_per_chunk x cells_per_chunk cells (edge chunks are smaller when the
//   grid doesn't divide evenly). Adjacent chunks duplicate their shared
//   boundary row/column of vertices -- each chunk indexes only its own vertex
//   buffer, no cross-chunk indices -- so chunks can be uploaded/culled
//   independently with no seams (the duplicated vertices have identical
//   positions).
//
// ---------------------------------------------------------------------------
// Region surface clipping (world/region.hpp, world/volume_sample.hpp) is stated on
// buildTerrainChunks.
// ---------------------------------------------------------------------------

namespace unbound::render3d {

/// \brief One terrain mesh vertex. Standard-layout, tightly packed: this struct IS the 6-float
///   interleaved layout described above.
struct TerrainVertex {
    std::array<float, 3> position{};  // world millimetres (x, y, z)
    std::array<float, 3> normal{};    // unit vector (see the header comment)
};

/// \brief One terrain chunk: an independent, self-contained mesh (own vertex/index buffers)
///   covering a sub-rectangle of one map layer, plus its horizontal extent for later
///   frustum/distance culling.
struct TerrainChunk {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
    std::size_t layer = 0;               // index into GameMap::layers

    // Horizontal bounds in world millimetres (axis-aligned, matching the
    // vertex positions' x/y range exactly -- wall geometry included).
    float min_x_mm = 0.0f;
    float max_x_mm = 0.0f;
    float min_y_mm = 0.0f;
    float max_y_mm = 0.0f;
};

/// \brief Builds the terrain mesh for every layer of `map`, each layer split into chunks of at
///   most `cells_per_chunk` x `cells_per_chunk` grid cells.
/// \detail Ordered by layer, then row, then column; a chunk without triangles is not returned.
///   Empty when the map has no layers, `cells_per_chunk <= 0`, or no layer has a grid of at
///   least 2x2 samples.
///
///   Hidden faces. In a cell, two layers have met when at all four corners their heights differ
///   by at most 0.1 mm. A loop segment comes within 0.1 mm of a cell, throughout this comment,
///   when it enters the cell's square grown by 0.1 mm on each side (a margin per axis, so up to
///   about 0.141 mm off a corner). A layer is whole in a cell when no loop segment of its clip
///   polygons comes within 0.1 mm of the cell and the cell's centre lies in its drawn area, absent
///   when none comes that near and the centre lies outside (a layer of a bounded pair without
///   footprint polygon is absent everywhere), and partial otherwise. The group of a layer L that is
///   whole in a cell is built by walking down and up from L: the next layer that is not absent
///   joins when it is whole and has met the group's member next to it, and the walk ends at the
///   first that does not. L draws the cell only when it is the group's lowest layer and the group's
///   lowest and highest layer index are both even or both odd. So of layers that have met, one face
///   is drawn where they bound the solid from one side (ground under open space, or a ceiling), and
///   none where the solid continues through them or they enclose a slab of no thickness; an absent
///   pair is looked through, and a partial layer ends the group. This rule holds in a cell where L
///   is whole, every layer has layer 0's grid size, and the region index lists no k_void region
///   other than a k_layer_gap one at any of the cell's four corners (a map with regions but without
///   a usable region index counts as listed). In every other cell L draws nothing when its four
///   corners are within 0.1 mm of the layer directly below (a layer with the same grid size and a
///   surface at those corners), and is drawn otherwise.
///
///   Region clipping. A region gives a layer a cut polygon when `base_layer + 1` is a layer, the
///   layer is `base_layer` or `base_layer + 1`, `regionBoundaryLoop(map, region, 300.0)` is not
///   empty, and the region is either a shaft (k_void and k_layer_gap) or a footprint of a bounded
///   pair (`isBoundedPairFootprint`). The polygon is that of the loop's vertices (a circle's
///   chord polygon, not the circle). The drawn area of a layer is: for a layer outside every
///   bounded pair, everything outside every shaft polygon; for a layer of a bounded pair
///   (`boundedPairCeiling`), the union of its footprint polygons minus every shaft polygon, and
///   nothing at all when it has no footprint polygon. Shafts and footprints are both "clip
///   polygons" below; "outside the drawn area" replaces "inside a clip polygon". A solid
///   layer_gap refill after a shaft on the same base (buildLayerClips' refill clips) is a clip
///   polygon too; the drawn area is the one drawnAt states (a later refill gives back what an
///   earlier shaft took).
///
///   Span cut. Every k_void k_z_span region with a loop (`buildLayerClips`' span clips) cuts
///   every layer: inside the polygon of its loop vertices a layer draws only where its surface
///   height h (the height of the cell's terrain triangle there) satisfies h <= zlo or h >= zhi,
///   with zlo and zhi the smaller and larger of z_min_mm and z_max_mm. The drawn area of a layer
///   is the Region clipping area minus, per such region, the part of its polygon where
///   zlo < h < zhi. A span loop spares a layer's cell when the layer's four corner heights there
///   are all <= zlo or all >= zhi (the cut removes nothing of it); there it does not count as a
///   loop segment near the cell, so over terrain lying wholly at or below zlo, or wholly at or
///   above zhi, the span cut changes no cell (the region still selects the second hidden-face
///   rule where the region index lists it, see Hidden faces). A spared cell beside a cell the
///   loop does not spare may still carry extra vertices on their shared edge (see Watertight
///   span cuts); a span loop vertex among them, within 0.1 mm of that edge, is a loop vertex
///   (x and y of the loop vertex, `layerSurfaceAt` height and normal). Over terrain lying wholly
///   at or below zlo or wholly at or above zhi the loop spares every cell, so no cell changes.
///   All statements of "On a clipped layer" hold for this drawn area, with "loop segment"
///   covering the span loop segments that do not spare the cell, and with one more vertex kind: a
///   point on a terrain triangle where its height is zlo or zhi (third class, height within
///   0.01 mm of that value). One exception: a cell no such loop segment comes within 0.1 mm of
///   but whose centre lies inside span polygons is drawn whole (its two lattice triangles) only
///   when every one of them spares it; it draws nothing when for one of them all four corner
///   heights lie strictly between zlo and zhi, and otherwise is cut along the lines of height zlo
///   and zhi as a cell a loop segment touches.
///   So the cut edge follows the region's loop where the surface outside is inside the span, and
///   inside the loop it follows the lines of height zlo and zhi; the mesh does not depend on zhi
///   as long as zhi lies above every layer height inside the polygon and on its loop.
///   A cell that a span loop segment not sparing it comes within 0.1 mm of, or whose centre lies
///   inside a span polygon not sparing it, uses the second hidden-face rule (corners within
///   0.1 mm of the layer directly below), and for the first rule a layer is partial in a cell
///   where a span cut takes part of it and absent where one takes all of it.
///
///   Watertight span cuts. A cell is span-cut on a layer when a span loop segment that does not
///   spare it comes within 0.1 mm of it, or a span cut takes part of it; it is span-near when it
///   or a cell sharing an edge with it is span-cut. In a span-near cell every vertex of the cut
///   pieces of that cell and of the cells sharing an edge with it (drawn or not) that lies within
///   0.05 mm of an edge of a drawn piece, farther than 0.05 mm from both ends of that edge,
///   becomes a vertex of that piece; a span-near cell drawn whole gets such vertices on its
///   lattice edges the same way (its drawn area and triangle planes unchanged to within the
///   0.05 mm weld: such a vertex keeps its own position, up to 0.05 mm off the edge), and a
///   piece of more than three vertices is triangulated as a fan from its vertex average (a point
///   of the third kind), every fan triangle of positive plan area emitted however thin. So
///   among the drawn triangles of one layer, for any two in the same cell or in two cells
///   sharing an edge, at least one of the cells span-near: no corner of one lies within
///   1e-3 mm of an edge of the other farther than 1e-2 mm from that edge's ends, measured on the
///   emitted float positions, for positions within 131 m of the map's centre (where a float
///   coordinate's spacing stays below the 0.05 mm weld). The terrain beside a span cut has no
///   T-junction to crack along. Cells that are not span-near are triangulated as described
///   under "On a clipped layer" without this weld; a shaft's cut keeps its T-junctions there.
///
///   A layer of a bounded pair reads only its samples in use (`pairSampleInUse`): no vertex is
///   emitted for any other sample, whatever it holds.
///
///   On a clipped layer:
///   - No emitted triangle overlaps the area outside the layer's drawn area, and the emitted
///     triangles of the cells that draw cover those cells' part of the drawn area, except for
///     dropped slivers: a part or triangle with plan twice-area of at most 1 mm^2 is not drawn.
///   - Every emitted triangle is wound counter-clockwise seen from +z and, in a cell a loop
///     segment touches, has plan twice-area above 1 mm^2.
///   - A cell that no loop segment comes within 0.1 mm of is drawn exactly as on an unclipped
///     layer (its two triangles on the chunk's shared lattice vertices) when its centre lies
///     in the drawn area, and not at all otherwise. A cell a loop segment touches draws on
///     vertices of its own: its lattice vertices are copies at the same positions, not the
///     chunk's shared ones. So a clip
///     polygon lying wholly inside one cell still cuts it, and a cell beside a loop edge that
///     runs along a lattice line is drawn whole.
///   - In a cell a loop segment touches, every vertex is one of: a lattice vertex of the cell,
///     unchanged; a loop vertex, at the loop vertex's x and y with the layer's `layerSurfaceAt`
///     height and normal there (the height the region wall's rim has at that vertex): every loop
///     vertex where the cut turns (unless every part it would bound is a dropped sliver), and
///     every loop vertex lying on an edge of a drawn part (within
///     1e-4 mm of the exact double-precision edge, judged before positions are rounded to float,
///     so an emitted float position can lie further off than 1e-4 mm), so the terrain's cut edge
///     has a vertex where the wall's rim has one; or a point on one of the cell's two terrain
///     triangles (the diagonal `terrainSquareSplit45` picks from the stored heights), carrying that
///     triangle's linearly interpolated height and renormalised normal. A vertex on a lattice edge
///     therefore lies on the straight edge between the two lattice vertices.
///   Chunk bounds cover every emitted vertex. Pure.
/// \pre Every layer height of `map` is finite (MapLayer); every layer of a bounded pair has
///   layer 0's grid size, and `buildRegionIndex` has run.
[[nodiscard]] std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map,
                                                           int cells_per_chunk = 64);

/// \brief The cut floor of layer `layer`: the chunks buildTerrainChunks(map, cells_per_chunk)
///   would build for that layer if every layer above it were absent in every cell for the
///   hidden-face group rule.
/// \detail Only chunks with chunk.layer == layer. Every other rule of buildTerrainChunks applies
///   unchanged (the second hidden-face rule, region clipping, span cut, watertight welds, bounded
///   pair samples, chunk order and bounds). So in a cell where `layer` is whole, it is drawn
///   unless it has met the layer below with opposite-parity grouping. Where it has met the
///   ceiling above, it is drawn at its own height, where buildTerrainChunks draws nothing.
///   Empty when layer >= map.layers.size() or for any input where buildTerrainChunks is empty.
///   For the upmost layer the result equals buildTerrainChunks' chunks of that layer. Pure.
/// \pre As buildTerrainChunks.
[[nodiscard]] std::vector<TerrainChunk> buildCutawayChunks(GameMap const& map, std::size_t layer,
                                                           int cells_per_chunk = 64);

/// \brief Min/max height over EVERY layer of a map, in millimetres, the result type of
///   `heightRangeMm`.
struct HeightRangeMm {
    float min_mm = 0.0f;
    float max_mm = 0.0f;
};
/// \brief Min/max height over EVERY layer of `map`, in millimetres, for the shading palette both
///   the terrain and structure passes normalize against.
/// \detail Every sample of a bounded pair's two layers that is not in use (`pairSampleInUse`) is
///   skipped, so an unauthored sample cannot move the range; a map with no counted sample yields
///   `{0, 0}`.
/// \pre As buildTerrainChunks.
[[nodiscard]] HeightRangeMm heightRangeMm(GameMap const& map);

}  // namespace unbound::render3d
