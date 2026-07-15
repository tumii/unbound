#pragma once

#include <cstdint>
#include <vector>

#include "src/fpsz/render3d/terrain_mesh.hpp"

// Pure primitive mesh generators for the 3D render path (docs/PLAN-3d-render.md,
// item 2a).
//
// Self-contained, dependency-free geometry kernels: no SDL, no ImGui, no
// mp-units, no I/O. Item 2b uploads these meshes with the exact same vertex
// layout the terrain uses (TerrainVertex, see terrain_mesh.hpp) -- position
// float3 (world millimetres) + normal float3, interleaved, tightly packed.
//
// ---------------------------------------------------------------------------
// World convention matches camera3d.hpp: right-handed, z-up, x/y horizontal.
//
// Capsule (buildCapsule): aligned to the +z axis, centered at the origin.
//   * Cylinder section spans z in [-cylinder_height_mm/2, +cylinder_height_mm/2],
//     radius `radius_mm`; side normals are radial: normalize(x, y, 0).
//   * Hemispherical caps continue beyond the cylinder ends: the top cap is
//     centered at (0, 0, +cylinder_height_mm/2), the bottom cap at
//     (0, 0, -cylinder_height_mm/2), each of radius `radius_mm`. Cap normals
//     are spherical about their own cap center: normalize(position - center).
//     The cap equator ring (shared with the matching cylinder rim) therefore
//     has the same position and normal whether you think of it as "cylinder
//     rim" or "cap base" -- there is no seam or duplicate ring.
//   * Poles sit at z = +-(cylinder_height_mm/2 + radius_mm).
//   * `rings` is the number of latitude bands per hemisphere cap, from pole
//     to equator; `segments` is the number of subdivisions around the z
//     axis. Requires rings >= 1 and segments >= 3 and radius_mm > 0 (returns
//     an empty mesh otherwise).
//   * Closed form: vertices = 2*(rings*segments + 1),
//                  triangles = 4*rings*segments (indices = 12*rings*segments).
//
// UV sphere (buildUvSphere): origin-centered, radius `radius_mm`, poles at
//   z = +-radius_mm. `rings` is the number of latitude bands pole-to-pole
//   (requires rings >= 2), `segments` the number of longitude subdivisions
//   around the z axis (requires >= 3) and radius_mm > 0; returns an empty
//   mesh otherwise.
//   * Closed form: vertices = (rings-1)*segments + 2,
//                  triangles = 2*segments*(rings-1) (indices = 6*segments*(rings-1)).
//
// Billboard quad (buildBillboardQuad): a unit quad (edge length 1) in the
//   LOCAL XZ PLANE, centered at the origin (x, z in [-0.5, 0.5], y = 0),
//   with a constant normal (0, 1, 0) on all 4 vertices. This is a documented
//   choice, not a requirement of the layout -- item 2b supplies a model
//   matrix that scales it to world size and rotates it to face the camera;
//   this generator does no camera-facing math itself. 4 vertices, 6 indices
//   (2 triangles).
//
// Winding: counter-clockwise as seen from OUTSIDE the solid (matching
// terrain_mesh.hpp's CCW-from-above convention for its up-facing patches --
// "outside" here means from the side the vertex normal points toward). The
// render pipeline currently culls no faces; item 2b may enable back-face
// culling once this winding is load-bearing.
// ---------------------------------------------------------------------------

namespace fpsz::render3d {

// A standalone mesh: vertex/index buffers in the shared TerrainVertex layout,
// triangle-list indices (3 per triangle).
struct MeshData {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
};

[[nodiscard]] MeshData buildCapsule(float radius_mm, float cylinder_height_mm, int rings,
                                    int segments);

[[nodiscard]] MeshData buildUvSphere(float radius_mm, int rings, int segments);

[[nodiscard]] MeshData buildBillboardQuad();

}  // namespace fpsz::render3d
