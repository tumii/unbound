/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

// A smooth closed shell on a polar grid. Pure; no SDL, no file format.
namespace unbound::render3d {

/// \brief A smooth dome shell on a polar grid: `inner[0]` the centre point, then `rings` rings of
///   `segments` points each, ring-major (ring `k` point `j` at `1 + (k - 1) segments + j`, `k = 1
///   .. rings`), the inner face's points; `normal` the unit outward normal at each. `j` may turn
///   either way about the centre: `buildDomeShell` winds from the turn it reads.
struct DomeShellShape {
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    int rings = 0;
    int segments = 0;
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone rim_tone = MeshTone::k_emissive;
};

/// \brief The closed shell of `shape`: inner face, outer face (`inner + thickness * normal`) and
///   the rim band joining their outer rings.
/// \pre `rings >= 1`, `segments >= 3`, `inner.size() == normal.size() == 1 + rings * segments`,
///   normals unit, `thickness > 0`. Returns an empty mesh when a count or size condition or
///   `thickness > 0` fails; a non-unit normal gives an unspecified mesh.
/// \detail Each face is a triangle fan around the centre to ring 1 and quads (two triangles,
///   fixed diagonal) between consecutive rings, smooth (one vertex per grid point per face; outer
///   normals `normal`, inner normals `-normal`), wound counter-clockwise seen from outside (the
///   outer face from `+normal`, the inner from `-normal`), tone `tone`. The rim: per segment one
///   quad from the inner ring-`rings` edge to the outer one, its own four vertices with the flat
///   normal pointing away from the dome's centre point, tone `rim_tone`. Closed (every geometric
///   edge two faces); every outer vertex `thickness` from its inner point (1e-3 mm); exactly the
///   rim's vertices have `rim_tone` (when it differs from `tone`). Vertices `2 (1 + rings
///   segments) + 4 segments`, in the order inner face, outer face, rim. `skin_t_mm` of a face
///   vertex is its `ring / rings` (the centre 0), of a rim vertex 1: the shell's soft edge reads
///   it. Deterministic.
/// \todo ISSUE 26-11-02-08 CORE dome shells: what the art review left open
[[nodiscard]] EntityMeshData buildDomeShell(DomeShellShape const& shape);

}  // namespace unbound::render3d
