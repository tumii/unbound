/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/flag_mesh.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/plate_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"

namespace unbound::render3d {

namespace {

using V3 = std::array<float, 3>;

/// \brief The flag's pole height H (mm).
constexpr float k_height = static_cast<float>(toMillimetersF64(k_flag_pole_height_mm));
/// \brief The flag's pole radius r (mm).
constexpr float k_radius = static_cast<float>(toMillimetersF64(k_flag_pole_radius_mm));
/// \brief The flag's T-bar width W (mm).
constexpr float k_width = static_cast<float>(toMillimetersF64(k_flag_tbar_width_mm));

/// \brief `deg` degrees in radians.
[[nodiscard]] float radians(float deg) { return deg * std::numbers::pi_v<float> / 180.0f; }

/// \brief `a + b * s`, componentwise.
[[nodiscard]] V3 addScaled(V3 const& a, V3 const& b, float s) {
    return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s};
}

/// \brief `a - b`, componentwise.
[[nodiscard]] V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }

/// \brief The cross product `a x b`.
[[nodiscard]] V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

/// \brief `v` scaled to unit length. \pre `v` non-zero.
[[nodiscard]] V3 unit(V3 const& v) {
    float const len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return {v[0] / len, v[1] / len, v[2] / len};
}

/// \brief The circular ring of `radius` about `center` in the plane of the orthonormal pair
///   `(u, v)`, its first point at `phase_deg` from `u` toward `v`.
[[nodiscard]] LoftRing ring(V3 const& center, V3 const& u, V3 const& v, float radius,
                            float phase_deg) {
    float const c = std::cos(radians(phase_deg));
    float const s = std::sin(radians(phase_deg));
    V3 const a = addScaled(addScaled(V3{}, u, c * radius), v, s * radius);
    V3 const b = addScaled(addScaled(V3{}, u, -s * radius), v, c * radius);
    return {center, a, b};
}

/// \brief A straight closed hard-edged tube of `radius` from `from` to `to`, its cross-section in
///   the plane of the orthonormal pair `(u, v)` (both across the tube), `segments` points per ring
///   starting at `phase_deg` from `u` toward `v`.
[[nodiscard]] EntityMeshData facetedTube(V3 const& from, V3 const& to, V3 const& u, V3 const& v,
                                         float radius, int segments, float phase_deg,
                                         MeshTone tone) {
    std::array<LoftRing, 2> const rings{ring(from, u, v, radius, phase_deg),
                                        ring(to, u, v, radius, phase_deg)};
    return buildFacetedLoft(rings, segments, tone);
}

/// \brief A straight closed smooth tube of `radius` from `from` to `to`, its cross-section in the
///   plane of the orthonormal pair `(u, v)` (both across the tube), `loftSegments` points per ring
///   at `quality`, the first on `u`.
[[nodiscard]] EntityMeshData roundTube(V3 const& from, V3 const& to, V3 const& u, V3 const& v,
                                       float radius, MeshTone tone, render::MeshQuality quality) {
    std::array<LoftRing, 2> const rings{ring(from, u, v, radius, 0.0f),
                                        ring(to, u, v, radius, 0.0f)};
    return buildLoft(rings, loftSegments(rings, quality), tone);
}

/// \brief A hard-edged square strip of side `k_merc_flag_edge_mm` centred on the segment `from` to
///   `to`, its sides along `u` and `v` (orthonormal, across the segment), tone `k_emissive`.
[[nodiscard]] EntityMeshData edgeStrip(V3 const& from, V3 const& to, V3 const& u, V3 const& v) {
    return facetedTube(from, to, u, v, k_merc_flag_edge_mm / std::numbers::sqrt2_v<float>, 4, 45.0f,
                       MeshTone::k_emissive);
}

/// \brief The `k`-th corner of a hexagonal section of circumradius `k_radius` about `center` in
///   the plane `(u, v)`, at `30° + k·60°` from `u` toward `v`.
[[nodiscard]] V3 hexCorner(V3 const& center, V3 const& u, V3 const& v, int k) {
    float const angle = radians(30.0f + 60.0f * static_cast<float>(k));
    return addScaled(addScaled(center, u, k_radius * std::cos(angle)), v,
                     k_radius * std::sin(angle));
}

/// \brief A MERC hexagonal prism from `from` to `to` (axis `axis`, section plane `(u, v)`): the
///   hard-edged prism, an edge strip along each lengthwise edge, and edge strips around the end
///   sections listed in `outlined_ends` (0 the `from` end, 1 the `to` end).
void appendMercPrism(EntityMeshData& into, V3 const& from, V3 const& to, V3 const& axis,
                     V3 const& u, V3 const& v, std::vector<int> const& outlined_ends) {
    appendMesh(into, facetedTube(from, to, u, v, k_radius, 6, 30.0f, MeshTone::k_primary));
    for (int k = 0; k < 6; ++k) {
        float const angle = radians(30.0f + 60.0f * static_cast<float>(k));
        V3 const radial = addScaled(addScaled(V3{}, u, std::cos(angle)), v, std::sin(angle));
        appendMesh(into, edgeStrip(hexCorner(from, u, v, k), hexCorner(to, u, v, k), radial,
                                   cross(axis, radial)));
    }
    for (int const end : outlined_ends) {
        V3 const& center = end == 0 ? from : to;
        for (int k = 0; k < 6; ++k) {
            V3 const a = hexCorner(center, u, v, k);
            V3 const b = hexCorner(center, u, v, k + 1);
            V3 const along = unit(sub(b, a));
            appendMesh(into, edgeStrip(a, b, axis, cross(along, axis)));
        }
    }
}

/// \brief MERC's flag: faceted hexagonal pole and bar with glowing edges, a faceted ball on the T.
[[nodiscard]] EntityMeshData buildMercFlag() {
    EntityMeshData mesh;
    V3 const x{1, 0, 0};
    V3 const y{0, 1, 0};
    V3 const z{0, 0, 1};
    appendMercPrism(mesh, V3{0, 0, 0}, V3{0, k_height, 0}, y, x, z, {0});
    appendMercPrism(mesh, V3{-k_width / 2, k_height, 0}, V3{k_width / 2, k_height, 0}, x, y, z,
                    {0, 1});
    std::vector<LoftRing> rings;
    for (int k = 0; k < k_merc_flag_ball_rings; ++k) {
        float const lat = radians(-78.75f + 22.5f * static_cast<float>(k));
        rings.push_back(ring(V3{0, k_height + k_merc_flag_ball_radius_mm * std::sin(lat), 0}, x, z,
                             k_merc_flag_ball_radius_mm * std::cos(lat), 0.0f));
    }
    appendMesh(mesh, buildFacetedLoft(rings, 8, MeshTone::k_primary));
    return mesh;
}

/// \brief Gives every vertex of `mesh` the tone `mailTone(k_primary, k_pos_y)` and its skin ring
///   about `skin_axis`.
void makeCoreSkin(EntityMeshData& mesh, MeshAxis skin_axis) {
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.tone = mailTone(MeshTone::k_primary, MeshAxis::k_pos_y);
    }
    bakeSkinRing(mesh, skin_axis);
}

/// \brief CORE's flag: a grown pole that splits into two bent arms, with glowing stripes; its
///   lofts sized at `quality`.
[[nodiscard]] EntityMeshData buildCoreFlag(render::MeshQuality quality) {
    EntityMeshData mesh;
    V3 const x{1, 0, 0};
    V3 const y{0, 1, 0};
    V3 const z{0, 0, 1};
    float const bend = k_core_flag_bend_radius_mm;
    float const half_width = k_core_flag_arm_half_width_mm;
    float const half_depth = k_core_flag_arm_half_depth_mm;
    float const offset = half_width + k_core_flag_split_gap_mm / 2.0f;
    float const pole_top = k_height - bend;

    EntityMeshData pole =
        roundTube(V3{0, 0, 0}, V3{0, pole_top, 0}, x, z, k_radius, MeshTone::k_primary, quality);
    makeCoreSkin(pole, MeshAxis::k_pos_y);
    appendMesh(mesh, pole);

    for (int k = 0; k < k_core_flag_pole_stripes; ++k) {
        float const angle = radians(30.0f + 60.0f * static_cast<float>(k));
        V3 const line{k_radius * std::cos(angle), 0, k_radius * std::sin(angle)};
        appendMesh(mesh, roundTube(addScaled(line, y, 50.0f), addScaled(line, y, pole_top), x, z,
                                   k_core_flag_stripe_radius_mm, MeshTone::k_emissive, quality));
    }

    for (float const side : {-1.0f, 1.0f}) {
        std::vector<LoftRing> rings;
        auto add_ring = [&](V3 const& center, V3 const& tangent) {
            V3 const across = cross(tangent, z);
            rings.push_back(LoftRing{center, addScaled(V3{}, z, half_depth),
                                     addScaled(V3{}, across, half_width)});
        };
        add_ring(V3{side * offset, pole_top - 40.0f, 0}, y);
        V3 const bend_center{side * (offset + bend), pole_top, 0};
        for (int step = 0; step <= k_core_flag_bend_steps; ++step) {
            float const theta = radians(90.0f * static_cast<float>(step) /
                                        static_cast<float>(k_core_flag_bend_steps));
            add_ring(V3{bend_center[0] - side * bend * std::cos(theta),
                        bend_center[1] + bend * std::sin(theta), 0},
                     V3{side * std::sin(theta), std::cos(theta), 0});
        }
        add_ring(V3{side * k_width / 2.0f, k_height, 0}, V3{side, 0, 0});
        EntityMeshData arm_mesh =
            buildLoft(rings, loftSegments(rings, quality), MeshTone::k_primary);
        makeCoreSkin(arm_mesh, MeshAxis::k_pos_x);
        appendMesh(mesh, arm_mesh);

        for (int k = 0; k < k_core_flag_arm_stripes; ++k) {
            float const angle = radians(90.0f + 120.0f * static_cast<float>(k));
            float const c = std::cos(angle) / half_depth;
            float const s = std::sin(angle) / half_width;
            float const surface = 1.0f / std::sqrt(c * c + s * s);
            V3 const line{0, k_height + surface * std::sin(angle), surface * std::cos(angle)};
            appendMesh(mesh,
                       roundTube(addScaled(line, x, side * (offset + bend)),
                                 addScaled(line, x, side * (k_width / 2.0f - 20.0f)), y, z,
                                 k_core_flag_stripe_radius_mm, MeshTone::k_emissive, quality));
        }
    }
    return mesh;
}

/// \brief The six faces of a prism over the quad `quad` (x-y corners, counter-clockwise seen from
///   +z) between `z_low` and `z_high`: the `z_low` face in `low_tone`, the `z_high` face in
///   `high_tone`, the side faces `k_primary`.
[[nodiscard]] EntityMeshData quadPrism(std::array<std::array<float, 2>, 4> const& quad, float z_low,
                                       float z_high, MeshTone low_tone, MeshTone high_tone) {
    std::vector<FacetedFace> faces;
    FacetedFace high{{}, high_tone};
    FacetedFace low{{}, low_tone};
    for (std::size_t i = 0; i < 4; ++i) {
        high.corners.push_back({quad[i][0], quad[i][1], z_high});
        low.corners.push_back({quad[3 - i][0], quad[3 - i][1], z_low});
        std::array<float, 2> const& a = quad[i];
        std::array<float, 2> const& b = quad[(i + 1) % 4];
        faces.push_back(FacetedFace{
            {{a[0], a[1], z_low}, {b[0], b[1], z_low}, {b[0], b[1], z_high}, {a[0], a[1], z_high}},
            MeshTone::k_primary});
    }
    faces.push_back(high);
    faces.push_back(low);
    return buildFacetedSolid(faces);
}

// ISSUE 26-12-06-04 a carried flag seen close up draws as a large pure-white rectangle (locus
// unconfirmed)
/// \brief DEEP's flag: a round rod, telescoping ringed bar arms, chevron plates on the joint; its
///   round tubes sized at `quality`.
[[nodiscard]] EntityMeshData buildDeepFlag(render::MeshQuality quality) {
    EntityMeshData mesh;
    V3 const x{1, 0, 0};
    V3 const y{0, 1, 0};
    V3 const z{0, 0, 1};
    appendMesh(mesh, roundTube(V3{0, 0, 0}, V3{0, k_height, 0}, x, z, k_radius, MeshTone::k_primary,
                               quality));
    float const quarter = k_width / 4.0f;
    float const half = k_width / 2.0f;
    float const ring_half = k_deep_flag_ring_length_mm / 2.0f;
    for (float const side : {-1.0f, 1.0f}) {
        auto bar = [&](float from, float to, float radius, MeshTone tone) {
            appendMesh(mesh, roundTube(V3{side * from, k_height, 0}, V3{side * to, k_height, 0}, y,
                                       z, radius, tone, quality));
        };
        bar(0.0f, quarter, k_deep_flag_sleeve_radius_mm[0], MeshTone::k_primary);
        bar(quarter, half, k_deep_flag_sleeve_radius_mm[1], MeshTone::k_primary);
        bar(quarter - ring_half, quarter + ring_half,
            k_deep_flag_sleeve_radius_mm[0] + k_deep_flag_ring_proud_mm, MeshTone::k_emissive);
        bar(half - k_deep_flag_ring_length_mm, half,
            k_deep_flag_sleeve_radius_mm[1] + k_deep_flag_ring_proud_mm, MeshTone::k_emissive);
    }

    float const span = k_deep_flag_chevron_half_span_mm;
    float const band = k_deep_flag_chevron_band_mm;
    float const top_out = k_height + 60.0f;
    float const top_in = k_height - 70.0f;
    std::array<std::array<float, 2>, 4> const left{
        {{-span, top_out - band}, {0.0f, top_in - band}, {0.0f, top_in}, {-span, top_out}}};
    std::array<std::array<float, 2>, 4> const right{
        {{0.0f, top_in - band}, {span, top_out - band}, {span, top_out}, {0.0f, top_in}}};
    std::array<std::array<float, 2>, 4> const standoff{{{-15.0f, k_height - 100.0f},
                                                        {15.0f, k_height - 100.0f},
                                                        {15.0f, k_height},
                                                        {-15.0f, k_height}}};
    float const inner = k_radius + k_deep_flag_chevron_standoff_mm;
    float const outer = inner + k_deep_flag_chevron_thickness_mm;
    for (auto const& wing : {left, right}) {
        appendMesh(mesh, quadPrism(wing, inner, outer, MeshTone::k_emissive, MeshTone::k_primary));
        appendMesh(mesh,
                   quadPrism(wing, -outer, -inner, MeshTone::k_primary, MeshTone::k_emissive));
    }
    appendMesh(mesh, quadPrism(standoff, k_radius - 5.0f, inner, MeshTone::k_primary,
                               MeshTone::k_primary));
    appendMesh(mesh, quadPrism(standoff, -inner, -(k_radius - 5.0f), MeshTone::k_primary,
                               MeshTone::k_primary));
    return mesh;
}

}  // namespace

EntityMeshData buildFlagMesh(render::Faction faction, render::MeshQuality quality) {
    switch (faction) {
        case render::Faction::k_merc:
            return buildMercFlag();
        case render::Faction::k_core:
            return buildCoreFlag(quality);
        case render::Faction::k_deep:
            return buildDeepFlag(quality);
    }
    return {};
}

}  // namespace unbound::render3d
