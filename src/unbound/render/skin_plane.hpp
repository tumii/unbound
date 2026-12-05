/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Flat skin mapping for mail triangles a ring about the part's axis cannot cover: up-facing
// faces, and the faces of a box-like block (the heavy's anvil). Pure; works on built meshes.
namespace unbound::render3d {

/// \brief The girth (mm) every plane-mapped vertex carries: a whole multiple of
///   `k_mail_scale_width_mm`, `k_hex_cell_mm` and `k_skin_cell_mm` (static_asserted), so the
///   shader's arc and row coordinates equal the plane's millimetres.
inline constexpr float k_skin_plane_girth_mm = 1200.0f;

/// \brief The least `up` component of a face normal that maps flat from above: cos 50°
///   (engineering, measured: the limit lies clear of the sloped walls beside the neck recess of the
///   heavy's anvil, which stand 43° to 46° from upright, so each maps whole from above; of the
///   limits from 44° to 59° it leaves the least mailed torso area within 1.5° of itself there).
// ISSUE 26-12-01-02 Ragged ring/top seam fragments at the neck root, the pelvis top and the
// shoulder caps
inline constexpr double k_skin_top_min_up = 0.64278760968653933;

/// \brief How a mail triangle maps its skin.
enum class SkinFace : std::uint8_t { k_ring, k_top, k_rear, k_side };

/// \brief An axis-aligned box in the body frame `(right, forward, up)`, mm, bounds inclusive.
struct SkinBox {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The class of a triangle with unit face normal `normal` (mesh axes `(x, y, z)` =
///   right, up, forward) and centroid `centroid` (body frame `(right, forward, up)`).
/// \pre `normal` unit within 1e-3.
/// \detail `k_top` when `normal[1] >= k_skin_top_min_up` (everywhere, box or not); else, when
///   `box` is set and holds `centroid` (bounds inclusive), `k_rear` when `|normal[2]| >=
///   |normal[0]|` and `k_side` otherwise; else `k_ring`. Pure.
[[nodiscard]] SkinFace skinFaceOf(std::array<double, 3> const& normal,
                                  std::array<double, 3> const& centroid,
                                  std::optional<SkinBox> const& box);

/// \brief `vertex` mapped flat for class `face`, its part's rest joint at `joint` (so its body
///   point is `b = (x + joint.right, z + joint.forward, y + joint.up)` of its mesh position).
/// \pre `face != SkinFace::k_ring`; `vertex.tone` has the mail bit (`mailAxisOf` set).
/// \detail With `G = k_skin_plane_girth_mm` and per class (axis, `a`, `t`): `k_top`
///   (`k_neg_z`, `b.right`, `-b.forward`); `k_rear` (`k_neg_y`, `b.right`, `-b.up`); `k_side`
///   (`k_neg_y`, `b.forward` when `b.right >= 0` else `-b.forward`, `-b.up`). The result has
///   the same position and normal, tone `mailTone(paletteToneOf(vertex.tone), axis)` with every
///   other tone bit of `vertex` kept, `skin_ring = (cos(2π a / G), sin(2π a / G))`,
///   `skin_girth_mm = G`, `skin_t_mm = t`. Consequences: `t` is `dot(b, axis)`; `a` grows along
///   `cross(axis, n)` for a normal `n` of the class's facing (`+y`, `-z`, `±x`); with
///   `skinRingCells(G, cell) * cell == G` for each of the three cells, the shader's arc is
///   `a` modulo `G` and its row coordinate is `t`. Pure.
[[nodiscard]] EntityVertex planeSkinVertex(EntityVertex const& vertex, SkinFace face,
                                           FrameOffsetMm joint);

/// \brief Maps every mail triangle of `mesh` (rest joint `joint`) that `skinFaceOf` does not
///   call `k_ring` flat, on copies of its vertices.
/// \detail For each triangle in index order whose three vertices have the mail bit and whose face
///   normal `cross(p1 - p0, p2 - p0)` (mm², twice the triangle's area) is longer than 1e-9: `face
///   = skinFaceOf(unit normal, body centroid, box)`, the body centroid the mean of the three
///   corners' body points (`planeSkinVertex`'s `b`). A `k_ring` triangle is kept. Otherwise each
///   of its corners `i` is replaced by the index of `planeSkinVertex(mesh.vertices[i], face,
///   joint)`, one copy per distinct `(i, face)`, appended after the original vertices in the order
///   of first use (triangle order, then corner order). Original vertices stay in place and
///   unchanged, also where no triangle uses them any more. Triangles with a non-mail vertex and
///   degenerate triangles (normal not longer than 1e-9) are kept. Consequences: index count and
///   every triangle's corner positions and normals unchanged; vertex count grows by the number of
///   distinct `(i, face)` pairs; no triangle mixes two classes or a ring and a flat vertex; every
///   vertex of a non-ring triangle has `skin_girth_mm == k_skin_plane_girth_mm`; on a
///   non-degenerate flat triangle the map from surface to `(arc, t)` has singular values at most 1
///   (+1e-3) and at least `|n · d|`, `d` the projection direction (`+y` for `k_top`, `+z` for
///   `k_rear`, `+x` for `k_side`); a mesh without mail is returned unchanged. Deterministic.
void planeMapSkin(EntityMeshData& mesh, FrameOffsetMm joint, std::optional<SkinBox> const& box);

}  // namespace unbound::render3d
