/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <numbers>
#include <vector>

#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "unbound/common/types.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Meshes for unstructured terrain features (GameMap::features): one weathered solid per rock or
// cliff from the union of its collision blocks, a faceted prism per crystal capsule block, and the
// crystal's static light. Pure; StructureRenderer and Renderer3d call it once per map.
namespace unbound::render3d {

/// \brief The most the noise relief moves a feature's surface off its blocks, in mm.
inline constexpr double k_feature_relief_mm = 50.0;
/// \brief The base wavelength of the relief noise, in mm.
inline constexpr double k_feature_relief_wavelength_mm = 1500.0;
/// \brief How much finer than along x and y the first relief octave of a cliff varies along z, so
///   its relief lies in horizontal beds. A rock's relief is the same in every direction.
inline constexpr double k_feature_cliff_bed_stretch = 3.0;
/// \brief The smooth-union width between a feature's blocks, in mm: each blend of two blocks lies
///   at most a quarter of it outside their plain union.
inline constexpr double k_feature_blend_mm = 150.0;
/// \brief The width over which a box's, wedge's or frustum's faces round into each other in a
///   feature mesh, in mm: an edge of two faces recedes at most a quarter of it into the block.
/// \todo ISSUE 26-11-25-01 Feature edge rounding removes the lip of acute wedges and cone tips
inline constexpr double k_feature_edge_round_mm = 150.0;
/// \brief How far below its collision bottom the drawn bottom face of a block standing on the
///   ground lies, in mm, so the mesh's bottom edge is under the ground and the block's sides reach
///   it.
/// \detail Under the flat bottom the drawn field is affine, so the vertices there lie on that
///   plane. A cell that holds the bottom edge places its one vertex somewhere in the cell
///   (render/surface_nets.hpp promises no more), which cuts the edge off. The depth is chosen
///   above half a cell so that this cut stays under the collision bottom on the meshes looked at;
///   it is a margin, not a guarantee.
inline constexpr double k_feature_seat_depth_mm = 80.0;
/// \brief The surface-nets cell of every feature mesh, in mm.
inline constexpr double k_feature_cell_mm = 150.0;
/// \brief A bound on the slope of a feature's visual field (smooth union plus relief): 1 for the
///   union plus the value noise's. The relief has two octaves of weight 2/3 and 1/3 at
///   k_feature_relief_wavelength_mm and half of it. Value noise changes by at most 3 per lattice
///   unit along each axis, so an octave of weight w whose lattice has the wavelengths (l, l, l /
///   s) changes by at most 3 w k_feature_relief_mm (2 + s) / l per mm, and one with the wavelength
///   l in every direction by at most 3 sqrt(3) w k_feature_relief_mm / l. The first octave of a
///   cliff has s = k_feature_cliff_bed_stretch (a rock's has s = 1, which is below it); the second
///   is the same in every direction at l / 2. buildSurfaceNetsBand's `lipschitz`.
inline constexpr double k_feature_field_lipschitz =
    1.0 + 3.0 * k_feature_relief_mm *
              ((2.0 / 3.0) * (2.0 + k_feature_cliff_bed_stretch) +
               (1.0 / 3.0) * 2.0 * std::numbers::sqrt3) /
              k_feature_relief_wavelength_mm;
static_assert(k_feature_cliff_bed_stretch >= 1.0);
/// \brief The cell budget of a feature mesh: a feature whose blocks' bounds area A_f (mm^2)
///   exceeds k_feature_cell_budget * k_feature_cell_mm^2 gets the cell sqrt(A_f /
///   k_feature_cell_budget), so its mesh has about k_feature_cell_budget triangles or fewer.
inline constexpr double k_feature_cell_budget = 20000.0;

/// \brief How far below its collision bottom a seated block's drawn bottom face lies, for a
///   feature mesh of cell `cell_mm`: k_feature_seat_depth_mm + (cell_mm - k_feature_cell_mm) / 2.
/// \pre cell_mm >= k_feature_cell_mm.
/// \detail Always more than cell_mm / 2 (it is cell_mm / 2 + 5 mm), so the drawn bottom lies
///   under the ground line by more than half a cell at every cell.
[[nodiscard]] constexpr double featureSeatDepthMm(double cell_mm) {
    return k_feature_seat_depth_mm + (cell_mm - k_feature_cell_mm) / 2.0;
}

/// \brief How far a rock or cliff mesh vertex may lie from its collision surface for a feature
///   mesh of cell `cell_mm`: k_feature_relief_mm + k_feature_blend_mm / 4 + cell_mm / 2 +
///   (cell_mm - k_feature_cell_mm) / 2 (= cell_mm + 12.5 mm).
/// \pre cell_mm >= k_feature_cell_mm.
/// \detail k_feature_mesh_bound_mm == featureMeshBoundMm(k_feature_cell_mm) (162.5 mm). A budget,
///   as k_feature_mesh_bound_mm's Doxygen explains. Always at least featureSeatDepthMm(cell_mm) +
///   cell_mm / 2: a vertex may lie half a cell beyond a seated bottom drawn at the seat depth.
[[nodiscard]] constexpr double featureMeshBoundMm(double cell_mm) {
    return k_feature_relief_mm + (k_feature_blend_mm / 4.0) + (cell_mm / 2.0) +
           ((cell_mm - k_feature_cell_mm) / 2.0);
}

/// \brief How far a rock or cliff mesh vertex may lie from its collision surface at the finest
///   cell: featureMeshBoundMm(k_feature_cell_mm).
/// \detail A budget, not a derivation: the three terms name the relief, one blend of two blocks
///   and the slack of a vertex in its cell. How far the drawn field's zero set lies from the
///   collision surface, with c = 1/4 + 9/64 the most a fold of three values adds: outside the
///   blocks, the relief plus c * k_feature_blend_mm where up to three blocks meet; inside, the
///   relief plus c * k_feature_edge_round_mm at a box corner of three faces (less on an edge of
///   two); under a seated block, k_feature_seat_depth_mm plus c * k_feature_blend_mm. The
///   assertions below say only that each of these zero-set offsets is smaller than the budget.
///   They do not prove the vertex bound: a vertex lies in its cell, not on the zero set, and the
///   room the offsets leave is less than half a cell. That every vertex of a mesh keeps the bound
///   is what appendFeatureMeshes promises and its tests check on the shapes they build. Outside
///   even the offsets above: more than three blocks meeting in one place, and a wedge's acute
///   edges, which the rounding pulls back further along the ramp.
inline constexpr double k_feature_mesh_bound_mm = featureMeshBoundMm(k_feature_cell_mm);
static_assert(k_feature_relief_mm + (25.0 / 64.0) * k_feature_blend_mm < k_feature_mesh_bound_mm);
static_assert(k_feature_relief_mm + (25.0 / 64.0) * k_feature_edge_round_mm <
              k_feature_mesh_bound_mm);
static_assert(featureSeatDepthMm(k_feature_cell_mm) + (25.0 / 64.0) * k_feature_blend_mm <
              k_feature_mesh_bound_mm);
static_assert(featureSeatDepthMm(k_feature_cell_mm) > k_feature_cell_mm / 2.0);
static_assert(featureMeshBoundMm(k_feature_cell_mm) >=
              featureSeatDepthMm(k_feature_cell_mm) + k_feature_cell_mm / 2.0);

/// \brief How far a crystal prism's rim corners and apexes lie inside its capsule's surface, in
///   mm: more than a float position's rounding at any map coordinate, so every stored vertex is
///   inside the capsule.
inline constexpr double k_crystal_prism_inset_mm = 0.25;

/// \brief A signed distance-like field of one feature block: negative inside, positive outside,
///   zero on its surface.
/// \pre `block.kind` is k_box, k_wedge, k_frustum, k_sphere or k_capsule, with the shape fields
///   the bake guarantees (box: boxShapeValid and half extents > 0; wedge: half extents > 0;
///   frustum: radius_mm > 0, top_radius_mm >= 0, half_z_mm > 0; sphere and capsule: radius_mm >
///   0, capsule half_z_mm >= 0).
/// \detail Its sign is structureContainsPoint's (negative where it holds, positive where it does
///   not) away from the surface (|value| > 1e-6 mm). Sphere and capsule: the exact Euclidean
///   signed distance. Box (plain, tilted, tapered) and wedge: in the local frame
///   (structureLocalPoint), the largest signed distance to the solid's face planes (exact inside,
///   at most the true distance outside); the wedge's planes are its bottom, its two sides, its
///   tall face at local +x and its slope. Frustum: max((rho - r(z)) cos(alpha), bottom z - z, z -
///   top z), r(z) linear between the radii, tan(alpha) = (radius_mm - top_radius_mm) / (2
///   half_z_mm). 1-Lipschitz in every case: |f(p) - f(q)| <= |p - q|. Pure.
[[nodiscard]] double featureBlockDistanceMm(StructurePrimitive const& block, Vec3d const& p_mm);

/// \brief The minimum of featureBlockDistanceMm over the structures of `feature`'s run: the
///   collision union's field.
/// \pre `feature`'s run lies in `map.structures` (mapFeaturesError(map) empty) and is not empty,
///   every block as featureBlockDistanceMm requires.
[[nodiscard]] double featureCollisionDistanceMm(GameMap const& map, MapFeature const& feature,
                                                Vec3d const& p_mm);

/// \brief The surface-nets cell of `feature`'s mesh, in mm: max(k_feature_cell_mm,
///   sqrt(A_f / k_feature_cell_budget)), A_f the sum over the feature's run (every block, any
///   kind) of 2 (dx dy + dy dz + dx dz) with (dx, dy, dz) the extents of structureBounds(block).
/// \pre As featureCollisionDistanceMm (the run lies in map.structures and is not empty).
/// \detail Monotone: adding a block never lowers it. Equal to k_feature_cell_mm exactly when
///   A_f <= k_feature_cell_budget * k_feature_cell_mm^2. Pure, deterministic.
[[nodiscard]] double featureCellMm(GameMap const& map, MapFeature const& feature);

/// \brief Appends one batch per `map.features` entry, in order, to `mesh`: its vertices, its
///   indices (offset to the appended vertices) and its StructureBatch.
/// \pre As featureCollisionDistanceMm for every feature.
/// \detail Rock and cliff, and every non-capsule block of a crystal: the surface-nets mesh
///   (buildSurfaceNetsBand, cell featureCellMm(map, feature), lipschitz k_feature_field_lipschitz)
///   of the smooth union of the blocks plus seeded relief (seed MapFeature::seed), closed, each
///   vertex with |featureCollisionDistanceMm(v)| <= featureMeshBoundMm(featureCellMm(map,
///   feature)). Inside that bound the faces of a box, wedge or frustum round into each other over
///   k_feature_edge_round_mm, touching blocks blend over k_feature_blend_mm, and the relief (at
///   most k_feature_relief_mm) is value noise, on a cliff bedded horizontally
///   (k_feature_cliff_bed_stretch). A seated block is the exception at its bottom. A feature is
///   assumed to rest on the ground with its lowest blocks: seating compares a block to the
///   feature's own lowest point, not to the terrain. A box, wedge or frustum is seated when the
///   cosine between its local z axis and world up is at least 0.99 and its bottom face lies at most
///   featureCellMm(map, feature) above the lowest point of the feature's blocks (the least
///   structureBounds z). Its bottom face is neither rounded into its sides nor moved by the relief;
///   it is drawn flat, featureSeatDepthMm(featureCellMm(map, feature)) below the collision bottom,
///   so the sides run straight down past the ground line. Blocks higher in the feature (a lintel)
///   keep a rounded bottom. The grid is the box of the blocks' structureBounds grown by 2
///   featureCellMm(map, feature) + k_feature_relief_mm + k_feature_blend_mm on every side. A
///   feature with a cell above k_feature_cell_mm has at most 2 k_feature_cell_budget triangles.
///   Each such vertex's normal is the unit gradient of that field. A crystal's capsule block: a
///   hexagonal prism of six flat side quads between rims at local z = -+half_z_mm (corners at
///   radius r = radius_mm - k_crystal_prism_inset_mm, at the angles 60 i + (seed mod 60) degrees
///   from local +x toward local +y) and six flat tip triangles at each end to apexes at local z =
///   -+(half_z_mm + r), in the capsule's frame (structureAxes), each face with its outward flat
///   normal on its own vertices and counter-clockwise seen from outside; every vertex has
///   featureCollisionDistanceMm <= 0, also after rounding to float. A capsule block adds 6 * 6 + 12
///   * 3 indices. Every appended vertex's `local_position` is its world position and its
///   `smooth_normal` its `normal`. The batch: style = the first block's style with grid_color.a and
///   outline_color.a 0, feature = true, look = the feature's look, emissive =
///   glowPeak(GlowLevel::k_bright) for a crystal and 0 otherwise. A feature with an empty run
///   appends an empty batch of a default style. Deterministic: the same map gives the same
///   vertices and indices. Batches already in `mesh` are unchanged. A map without features
///   appends nothing.
/// \todo ISSUE 26-11-02-16 Surface nets: ambiguous faces can open a mesh
void appendFeatureMeshes(GameMap const& map, StructureMesh* mesh);

/// \brief The radius of a crystal's light, in mm.
inline constexpr double k_crystal_light_radius_mm = 14000.0;
/// \brief A crystal light's colour as a multiple of its fill's hue. Above 1 so that the rock
///   within a few metres takes the light's colour over its own.
inline constexpr float k_crystal_light_intensity = 2.5f;

/// \brief The static lights of `map`'s crystals: one per k_crystal feature in map.features order
///   whose run is not empty and whose first block's fill has a hue (render::lightHue of its rgb),
///   at the mean of its blocks' centres, radius k_crystal_light_radius_mm, colour lightHue(fill
///   rgb) * k_crystal_light_intensity. Rocks and cliffs give none. Pure.
[[nodiscard]] std::vector<render::LocalLight> featureLights(GameMap const& map);

}  // namespace unbound::render3d
