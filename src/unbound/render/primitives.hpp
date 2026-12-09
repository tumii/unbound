/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/render/terrain_mesh.hpp"

// Pure primitive mesh generators for the 3D render path.
//
// Self-contained, dependency-free geometry kernels: no SDL, no ImGui, no
// mp-units, no I/O. EntityRenderer uploads these meshes with the exact same
// vertex layout the terrain uses (TerrainVertex, see terrain_mesh.hpp) --
// position float3 (world millimetres) + normal float3, interleaved, tightly
// packed.
//
// ---------------------------------------------------------------------------
// World convention matches camera3d.hpp: right-handed, z-up, x/y horizontal.
//
// Winding: counter-clockwise as seen from OUTSIDE the solid (matching
// terrain_mesh.hpp's CCW-from-above convention for its up-facing patches --
// "outside" here means from the side the vertex normal points toward). This
// winding is load-bearing: EntityRenderer's pipelines cull back faces.
// ---------------------------------------------------------------------------

namespace unbound::render3d {

/// \brief A standalone mesh: vertex/index buffers in the shared TerrainVertex layout,
///   triangle-list indices (3 per triangle).
struct MeshData {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
};

/// \brief A capsule mesh aligned to the +z axis, centered at the origin.
/// \detail The cylinder section spans z in `[-cylinder_height_mm/2, +cylinder_height_mm/2]`,
///   radius `radius_mm`; side normals are radial: `normalize(x, y, 0)`. Hemispherical caps
///   continue beyond the cylinder ends: the top cap is centered at
///   `(0, 0, +cylinder_height_mm/2)`, the bottom cap at `(0, 0, -cylinder_height_mm/2)`, each of
///   radius `radius_mm`. Cap normals are spherical about their own cap center:
///   `normalize(position - center)`. The cap equator ring (shared with the matching cylinder rim)
///   therefore has the same position and normal whether you think of it as "cylinder rim" or "cap
///   base" -- there is no seam or duplicate ring. Poles sit at
///   `z = +-(cylinder_height_mm/2 + radius_mm)`. `rings` is the number of latitude bands per
///   hemisphere cap, from pole to equator; `segments` is the number of subdivisions around the z
///   axis. Closed form: `vertices = 2*(rings*segments + 1)`,
///   `triangles = 4*rings*segments` (`indices = 12*rings*segments`).
/// \pre `rings >= 1`, `segments >= 3`, `radius_mm > 0` -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildCapsule(float radius_mm, float cylinder_height_mm, int rings,
                                    int segments);

/// \brief An origin-centered UV sphere mesh, radius `radius_mm`, poles at `z = +-radius_mm`.
/// \detail `rings` is the number of latitude bands pole-to-pole, `segments` the number of
///   longitude subdivisions around the z axis. Closed form: `vertices = (rings-1)*segments + 2`,
///   `triangles = 2*segments*(rings-1)` (`indices = 6*segments*(rings-1)`).
/// \pre `rings >= 2`, `segments >= 3`, `radius_mm > 0` -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildUvSphere(float radius_mm, int rings, int segments);

/// \brief An axis-aligned box mesh, centered at the origin, half extents `half_width_mm` along x,
///   `half_height_mm` along y, `half_length_mm` along z -- the same `(x, y, z) = (width, height,
///   length)` axis order as kinematics/weapon_pose.hpp's `WeaponBoxPose`, so a caller's (right, up,
///   forward) basis maps directly onto this mesh's local axes via the per-instance model matrix.
/// \detail Hard edges: 24 vertices (4 per face, one un-shared normal each), 12 triangles (36
///   indices). Any extent `<= 0` returns an empty mesh.
[[nodiscard]] MeshData buildBoxMesh(float half_width_mm, float half_height_mm,
                                    float half_length_mm);

/// \brief A right triangular prism filling the box `[-hx, hx] x [-hy, hy] x [-hz, hz]` (x right,
///   y up, z forward): its cross-section in every `z` plane is the triangle `(-hx, -hy)`, `(-hx,
///   +hy)`, `(+hx, +hy)` -- full width at the top face `y = +hy`, zero width at the bottom edge
///   `x = -hx, y = -hy`, the vertical face at `x = -hx`, the slanted face from the bottom edge to
///   the top face's `+x` edge. Hard edges (each face its own vertices and one outward unit
///   normal), outward CCW winding. Closed form: 5 faces, `vertices = 18` (two triangles of 3,
///   three quads of 4), `triangles = 8` (`indices = 24`).
/// \pre every half extent > 0 -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildWedgeMesh(float half_width_mm, float half_height_mm,
                                      float half_length_mm);

/// \brief A cone mesh with its apex at `(0, 0, height_mm)` and a circular base of `base_radius_mm`
///   centered at the origin (z = 0) -- a closed solid (lateral surface plus the base cap).
/// \detail Hard edges throughout (each triangle its own 3 vertices, one flat face normal computed
///   from its own two edge vectors -- same "un-shared normal" style as `buildBoxMesh`, not the
///   sphere/capsule's smooth per-vertex normals): `segments` lateral triangles (apex, base[j],
///   base[j+1]) plus `segments` base-cap triangles (center, base[j+1], base[j]) -- the reversed
///   vertex order on the cap is what flips its flat normal to point outward (-z) instead of into
///   the solid. Closed form: `vertices = 6*segments`, `triangles = 2*segments` (`indices =
///   6*segments`).
/// \pre `base_radius_mm > 0`, `height_mm > 0`, `segments >= 3` -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildCone(float base_radius_mm, float height_mm, int segments);

/// \brief A closed cylinder mesh on the z axis: radius `radius_mm`, spanning `z` in
///   `[-half_length_mm, +half_length_mm]`, `segments` sides, hard edges (side quads with radial
///   normals `normalize(x, y, 0)`, two cap fans with normals `(0, 0, +-1)`, no shared vertices
///   between side and caps -- weapon barrels, arm segments, discs).
/// \detail Closed form: `vertices = 4*segments + 2*(segments + 1)`, `triangles = 2*segments +
///   2*segments` (`indices = 12*segments`). Outward CCW winding, matching primitives.hpp's
///   convention. The side comes first: the first `6*segments` indices are the side quads' two
///   triangles each and reference only side vertices, the caps' `6*segments` follow, so drawing
///   the first `6*segments` indices draws the open tube without its caps.
/// \pre `radius_mm > 0`, `half_length_mm > 0`, `segments >= 3` -- returns an empty mesh otherwise.
[[nodiscard]] MeshData buildCylinder(float radius_mm, float half_length_mm, int segments);

/// \brief The unit spherical cap: the lowest cut of a sphere, lowest point at the origin, rim a
///   circle of radius 1 at z = `rim_height`, curved surface only (no lid), outward normals
///   (pointing away from the sphere's centre, so the pole's normal is (0, 0, -1)), `segments`
///   around and `rings` from the pole to the rim.
/// \pre 0 < rim_height <= 1; segments >= 3; rings >= 1 -- returns an empty mesh otherwise.
/// \detail Every vertex lies on the sphere through the rim with centre (0, 0, R),
///   R = (1 + rim_height²) / (2 · rim_height), with 0 <= z <= rim_height; the pole vertex is the
///   origin and the last ring is the rim (radius 1, z = rim_height). Closed form:
///   `vertices = rings*segments + 1`, `triangles = segments*(2*rings - 1)`. Outward CCW winding.
///   Pure.
[[nodiscard]] MeshData buildSphericalCapMesh(float rim_height, int segments, int rings);

}  // namespace unbound::render3d
