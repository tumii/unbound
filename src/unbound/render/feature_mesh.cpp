/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/feature_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/local_lights.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_frame.hpp"

namespace unbound::render3d {

namespace {

/// \brief One block with its centre, its local axes in world coordinates (structureAxes) and the
///   unit normals of its slanted faces, so a field sampled millions of times does not recompute
///   them.
/// \detail `side_out` and `side_up` are, for a box's side faces at local +x, -x, +y and -y, the
///   components of the outward unit normal along that outward axis and along local z (a plain
///   box: 1 and 0). `slope_along` and `slope_up` are the components of a wedge's slope normal
///   along local -x and local z. `cone_out` is the radial component of a frustum's side normal
///   and `cone_taper` how much its radius shrinks per mm of height. `seated` marks a block that
///   stands on the ground (featureFrames).
struct BlockFrame {
    StructurePrimitive const* block = nullptr;
    Vec3d center{};
    Vec3d x{};
    Vec3d y{};
    Vec3d z{};
    std::array<double, 4> side_out{};
    std::array<double, 4> side_up{};
    double slope_along = 0.0;
    double slope_up = 0.0;
    double cone_out = 0.0;
    double cone_taper = 0.0;
    bool seated = false;
};

/// \brief The frame of `block`.
BlockFrame blockFrame(StructurePrimitive const& block) {
    StructureAxes const axes = structureAxes(block);
    BlockFrame frame{&block, Vec3d{block.center_x_mm, block.center_y_mm, block.center_z_mm},
                     Vec3d{axes.x.x, axes.x.y, axes.x.z}, Vec3d{axes.y.x, axes.y.y, axes.y.z},
                     Vec3d{axes.z.x, axes.z.y, axes.z.z}};
    double const height = 2.0 * block.half_z_mm;
    if (block.kind == StructureKind::k_box) {
        std::array<double, 4> const insets{block.top_inset_pos_x_mm, block.top_inset_neg_x_mm,
                                           block.top_inset_pos_y_mm, block.top_inset_neg_y_mm};
        for (std::size_t side = 0; side < 4; ++side) {
            double const length = std::hypot(height, insets[side]);
            frame.side_out[side] = height / length;
            frame.side_up[side] = insets[side] / length;
        }
    } else if (block.kind == StructureKind::k_wedge) {
        double const length = std::hypot(block.half_x_mm, block.half_z_mm);
        frame.slope_along = block.half_z_mm / length;
        frame.slope_up = block.half_x_mm / length;
    } else if (block.kind == StructureKind::k_frustum) {
        double const taper = block.radius_mm - block.top_radius_mm;
        frame.cone_out = height / std::hypot(height, taper);
        frame.cone_taper = taper / height;
    }
    return frame;
}

/// \brief The frames of the blocks of `feature`'s run, in run order, each marked `seated` or not.
/// \detail A feature is assumed to rest on the ground with its lowest blocks. A block is seated
///   when it is a box, wedge or frustum, the cosine between its local z axis and world up is at
///   least k_seated_upright, and its bottom face lies at most `cell_mm` above the lowest
///   point of the feature's blocks (the least structureBounds z): it stands at the feature's
///   base, as an upright or an altar does and a lintel does not.
std::vector<BlockFrame> featureFrames(GameMap const& map, MapFeature const& feature,
                                      double cell_mm) {
    constexpr double k_seated_upright = 0.99;
    std::vector<BlockFrame> frames;
    frames.reserve(feature.structure_count);
    double base = std::numeric_limits<double>::infinity();
    for (std::uint32_t i = 0; i < feature.structure_count; ++i) {
        StructurePrimitive const& block = map.structures[feature.first_structure + i];
        frames.push_back(blockFrame(block));
        base = std::min(base, structureBounds(block).min_mm.z);
    }
    for (BlockFrame& frame : frames) {
        StructureKind const kind = frame.block->kind;
        bool const has_bottom = kind == StructureKind::k_box || kind == StructureKind::k_wedge ||
                                kind == StructureKind::k_frustum;
        frame.seated = has_bottom && frame.z.z >= k_seated_upright &&
                       frame.center.z - frame.block->half_z_mm <= base + cell_mm;
    }
    return frames;
}

/// \brief max(a, b), raised where the two are within `width` of each other so the corner between
///   two faces becomes a round: max(a, b) + h^2 width / 4 with h = max(width - |a - b|, 0) /
///   width. At most width / 4 above the maximum; `width <= 0` gives the plain maximum.
///   1-Lipschitz in (a, b) jointly when a and b are.
double roundMax(double a, double b, double width) {
    if (width <= 0.0) return std::max(a, b);
    double const h = std::max(width - std::abs(a - b), 0.0) / width;
    return std::max(a, b) + h * h * width * 0.25;
}

/// \brief The polynomial smooth minimum: min(a, b) - h^2 width / 4 with h = max(width - |a - b|,
///   0) / width. At most width / 4 below the minimum.
/// \pre `width > 0`.
double smoothMin(double a, double b, double width) {
    double const h = std::max(width - std::abs(a - b), 0.0) / width;
    return std::min(a, b) - h * h * width * 0.25;
}

/// \brief The two parts of a box's, wedge's or frustum's field: `body`, every face but the bottom
///   one (local -z) folded together, and `bottom`, the signed distance below the bottom face.
struct BlockFaces {
    double body = 0.0;
    double bottom = 0.0;
};

/// \brief The parts of `frame`'s block at offset `d` from its centre, the body's faces rounded
///   into each other over `round_mm` (roundMax; 0 gives their plain maximum).
/// \pre The block is a box, wedge or frustum.
/// \detail The two side faces across one local axis of a box, and across local y of a wedge, are
///   joined by a plain maximum; only faces that meet in an edge are rounded.
BlockFaces blockFaces(BlockFrame const& frame, Vec3d const& d, double round_mm) {
    StructurePrimitive const& s = *frame.block;
    if (s.kind == StructureKind::k_frustum) {
        double const radius_at = s.radius_mm - (d.z + s.half_z_mm) * frame.cone_taper;
        double const side = (std::sqrt(d.x * d.x + d.y * d.y) - radius_at) * frame.cone_out;
        return {roundMax(side, d.z - s.half_z_mm, round_mm), -d.z - s.half_z_mm};
    }
    double const x = dot(d, frame.x);
    double const y = dot(d, frame.y);
    double const z = dot(d, frame.z);
    if (s.kind == StructureKind::k_wedge) {
        double const slope = z * frame.slope_up - x * frame.slope_along;
        double const tall_face = x - s.half_x_mm;
        double const across_y = std::abs(y) - s.half_y_mm;
        return {roundMax(roundMax(slope, tall_face, round_mm), across_y, round_mm),
                -z - s.half_z_mm};
    }
    double const rise = z + s.half_z_mm;
    double const across_x =
        std::max((x - s.half_x_mm) * frame.side_out[0] + rise * frame.side_up[0],
                 (-x - s.half_x_mm) * frame.side_out[1] + rise * frame.side_up[1]);
    double const across_y =
        std::max((y - s.half_y_mm) * frame.side_out[2] + rise * frame.side_up[2],
                 (-y - s.half_y_mm) * frame.side_out[3] + rise * frame.side_up[3]);
    return {roundMax(roundMax(across_x, across_y, round_mm), z - s.half_z_mm, round_mm),
            -z - s.half_z_mm};
}

/// \brief featureBlockDistanceMm of `frame`'s block at `p`, with the faces of a box, wedge or
///   frustum rounded into each other over `round_mm` (blockFaces, the bottom face rounded into
///   the body last; 0 gives featureBlockDistanceMm exactly). Sphere and capsule do not read
///   `round_mm`.
double blockDistance(BlockFrame const& frame, Vec3d const& p, double round_mm) {
    StructurePrimitive const& s = *frame.block;
    Vec3d const d = p - frame.center;
    switch (s.kind) {
        case StructureKind::k_sphere:
            return std::sqrt(dot(d, d)) - s.radius_mm;
        case StructureKind::k_capsule: {
            double const along = std::clamp(dot(d, frame.z), -s.half_z_mm, s.half_z_mm);
            Vec3d const off = d - frame.z * along;
            return std::sqrt(dot(off, off)) - s.radius_mm;
        }
        case StructureKind::k_box:
        case StructureKind::k_wedge:
        case StructureKind::k_frustum: {
            BlockFaces const faces = blockFaces(frame, d, round_mm);
            return roundMax(faces.body, faces.bottom, round_mm);
        }
        case StructureKind::k_arc:
        case StructureKind::k_bend:
            break;
    }
    return std::numeric_limits<double>::max();
}

/// \brief One block's part of a feature's drawn field at `p`, `relief_mm` being the relief there.
/// \detail A block that is not seated: its distance with every face rounded over
///   k_feature_edge_round_mm, plus the relief. A seated block: the larger of its body (rounded,
///   plus the relief) and its bottom face moved featureSeatDepthMm(cell_mm) down, neither rounded
///   into the body nor moved by the relief, so its sides run straight into the ground it stands
///   on and the mesh's bottom edge lies under it.
double drawnBlockDistance(BlockFrame const& frame, Vec3d const& p, double relief_mm,
                          double cell_mm) {
    if (!frame.seated) return blockDistance(frame, p, k_feature_edge_round_mm) + relief_mm;
    BlockFaces const faces = blockFaces(frame, p - frame.center, k_feature_edge_round_mm);
    return std::max(faces.body + relief_mm, faces.bottom - featureSeatDepthMm(cell_mm));
}

/// \brief A hash of a lattice point and a seed, all 32 bits mixed.
std::uint32_t latticeHash(int x, int y, int z, std::uint32_t seed) {
    std::uint32_t h = (seed * 0x9E3779B1U) ^ (static_cast<std::uint32_t>(x) * 0x85EBCA77U) ^
                      (static_cast<std::uint32_t>(y) * 0xC2B2AE3DU) ^
                      (static_cast<std::uint32_t>(z) * 0x27D4EB2FU);
    h ^= h >> 15U;
    h *= 0x2C1B3C6DU;
    h ^= h >> 12U;
    h *= 0x297A2D39U;
    h ^= h >> 15U;
    return h;
}

/// \brief Seeded 3D value noise in [-1, 1]: lattice values (one per integer point, from
///   latticeHash) blended trilinearly with smoothstep weights. It changes by at most 3 per unit
///   along each axis.
double valueNoise(Vec3d const& p, std::uint32_t seed) {
    constexpr std::uint32_t k_value_mask = 0xFFFFFFU;
    Vec3d const base{std::floor(p.x), std::floor(p.y), std::floor(p.z)};
    int const ix = static_cast<int>(base.x);
    int const iy = static_cast<int>(base.y);
    int const iz = static_cast<int>(base.z);
    auto const smooth = [](double t) { return t * t * (3.0 - 2.0 * t); };
    double const tx = smooth(p.x - base.x);
    double const ty = smooth(p.y - base.y);
    double const tz = smooth(p.z - base.z);
    double sum = 0.0;
    for (int corner = 0; corner < 8; ++corner) {
        int const dx = corner & 1;
        int const dy = (corner >> 1) & 1;
        int const dz = (corner >> 2) & 1;
        double const weight =
            (dx != 0 ? tx : 1.0 - tx) * (dy != 0 ? ty : 1.0 - ty) * (dz != 0 ? tz : 1.0 - tz);
        double const value =
            static_cast<double>(latticeHash(ix + dx, iy + dy, iz + dz, seed) & k_value_mask) /
                static_cast<double>(k_value_mask) * 2.0 -
            1.0;
        sum += weight * value;
    }
    return sum;
}

/// \brief The relief of a feature's surface at `p`, in [-k_feature_relief_mm,
///   k_feature_relief_mm]: two octaves of valueNoise, weight 2/3 at
///   k_feature_relief_wavelength_mm (seed `seed`) and 1/3 at half of it (seed `seed + 1`). The
///   first octave's lattice is `bed_stretch` times finer along z, which lays its relief in
///   horizontal beds.
double relief(Vec3d const& p, std::uint32_t seed, double bed_stretch) {
    double const f = 1.0 / k_feature_relief_wavelength_mm;
    double const beds = valueNoise(Vec3d{p.x * f, p.y * f, p.z * f * bed_stretch}, seed);
    double const grain = valueNoise(p * (2.0 * f), seed + 1U);
    return k_feature_relief_mm * ((2.0 / 3.0) * beds + (1.0 / 3.0) * grain);
}

/// \brief Appends the surface-nets mesh of `blocks` (not empty) to `mesh`: the zero set of the
///   blocks' drawnBlockDistance (with the relief of `seed` and `bed_stretch`) folded by smoothMin
///   over k_feature_blend_mm, on a grid of cell `cell_mm` (>= k_feature_cell_mm).
void appendWeatheredSolid(std::vector<BlockFrame> const& blocks, std::uint32_t seed,
                          double bed_stretch, double cell_mm, StructureMesh* mesh) {
    constexpr double k_inf = std::numeric_limits<double>::infinity();
    std::array<double, 3> lo{k_inf, k_inf, k_inf};
    std::array<double, 3> hi{-k_inf, -k_inf, -k_inf};
    for (BlockFrame const& frame : blocks) {
        StructureBounds const bounds = structureBounds(*frame.block);
        std::array<double, 3> const block_lo{bounds.min_mm.x, bounds.min_mm.y, bounds.min_mm.z};
        std::array<double, 3> const block_hi{bounds.max_mm.x, bounds.max_mm.y, bounds.max_mm.z};
        for (std::size_t a = 0; a < 3; ++a) {
            lo[a] = std::min(lo[a], block_lo[a]);
            hi[a] = std::max(hi[a], block_hi[a]);
        }
    }
    double const margin = 2.0 * cell_mm + k_feature_relief_mm + k_feature_blend_mm;
    SurfaceNetsGrid grid;
    grid.cell_mm = cell_mm;
    for (std::size_t a = 0; a < 3; ++a) {
        grid.min_mm[a] = lo[a] - margin;
        grid.cells[a] = static_cast<int>(std::ceil((hi[a] - lo[a] + 2.0 * margin) / cell_mm));
    }
    auto const field = [&](std::array<double, 3> point) {
        Vec3d const p{point[0], point[1], point[2]};
        double const relief_mm = relief(p, seed, bed_stretch);
        double distance = drawnBlockDistance(blocks.front(), p, relief_mm, cell_mm);
        for (std::size_t i = 1; i < blocks.size(); ++i) {
            distance = smoothMin(distance, drawnBlockDistance(blocks[i], p, relief_mm, cell_mm),
                                 k_feature_blend_mm);
        }
        return distance;
    };
    EntityMeshData const nets =
        buildSurfaceNetsBand(field, grid, k_feature_field_lipschitz, MeshTone::k_primary);
    auto const first_vertex = static_cast<std::uint32_t>(mesh->vertices.size());
    mesh->vertices.reserve(mesh->vertices.size() + nets.vertices.size());
    for (EntityVertex const& v : nets.vertices) {
        mesh->vertices.push_back(StructureVertex{v.position, v.normal, v.position, v.normal});
    }
    mesh->indices.reserve(mesh->indices.size() + nets.indices.size());
    for (std::uint32_t index : nets.indices) mesh->indices.push_back(first_vertex + index);
}

/// \brief Appends one flat face to `mesh`: `corners` (3 or 4, counter-clockwise seen from the side
///   `normal` points to) as one triangle or two.
void appendFlatFace(std::array<Vec3d, 4> const& corners, std::size_t corner_count,
                    Vec3d const& normal, StructureMesh* mesh) {
    auto const first_vertex = static_cast<std::uint32_t>(mesh->vertices.size());
    std::array<float, 3> const n{static_cast<float>(normal.x), static_cast<float>(normal.y),
                                 static_cast<float>(normal.z)};
    for (std::size_t i = 0; i < corner_count; ++i) {
        std::array<float, 3> const position{static_cast<float>(corners[i].x),
                                            static_cast<float>(corners[i].y),
                                            static_cast<float>(corners[i].z)};
        mesh->vertices.push_back(StructureVertex{position, n, position, n});
    }
    for (std::uint32_t const offset : {0U, 1U, 2U}) mesh->indices.push_back(first_vertex + offset);
    if (corner_count == 4) {
        for (std::uint32_t const offset : {0U, 2U, 3U}) {
            mesh->indices.push_back(first_vertex + offset);
        }
    }
}

/// \brief Appends the hexagonal prism of one crystal capsule block to `mesh`: six side quads, then
///   per rim corner pair the top and the bottom tip triangle.
/// \detail The rim corners lie at radius_mm - k_crystal_prism_inset_mm and the apexes at
///   half_z_mm + radius_mm - k_crystal_prism_inset_mm along the axis, so every vertex is inside
///   the capsule. A tip face's normal is the unit vector of (the outward radial of its rim
///   edge's middle) + cos(30 deg) * (the axis toward its apex).
void appendCrystalPrism(BlockFrame const& frame, std::uint32_t seed, StructureMesh* mesh) {
    constexpr double k_sixth_turn = std::numbers::pi / 3.0;
    constexpr int k_sides = 6;
    StructurePrimitive const& s = *frame.block;
    double const radius = s.radius_mm - k_crystal_prism_inset_mm;
    double const phase = static_cast<double>(seed % 60U) * std::numbers::pi / 180.0;
    auto const radial = [&](double angle) {
        return frame.x * std::cos(angle) + frame.y * std::sin(angle);
    };
    Vec3d const top_center = frame.center + frame.z * s.half_z_mm;
    Vec3d const bottom_center = frame.center - frame.z * s.half_z_mm;
    Vec3d const top_apex = top_center + frame.z * radius;
    Vec3d const bottom_apex = bottom_center - frame.z * radius;
    double const tip_lean = std::cos(k_sixth_turn / 2.0);
    for (int i = 0; i < k_sides; ++i) {
        double const angle = phase + k_sixth_turn * i;
        Vec3d const here = radial(angle) * radius;
        Vec3d const next = radial(angle + k_sixth_turn) * radius;
        Vec3d const outward = radial(angle + k_sixth_turn / 2.0);
        appendFlatFace(
            {bottom_center + here, bottom_center + next, top_center + next, top_center + here}, 4,
            outward, mesh);
    }
    for (int i = 0; i < k_sides; ++i) {
        double const angle = phase + k_sixth_turn * i;
        Vec3d const here = radial(angle) * radius;
        Vec3d const next = radial(angle + k_sixth_turn) * radius;
        Vec3d const outward = radial(angle + k_sixth_turn / 2.0);
        appendFlatFace({top_center + here, top_center + next, top_apex, Vec3d{}}, 3,
                       normalized(outward + frame.z * tip_lean), mesh);
        appendFlatFace({bottom_center + next, bottom_center + here, bottom_apex, Vec3d{}}, 3,
                       normalized(outward - frame.z * tip_lean), mesh);
    }
}

/// \brief The rgb of `block`'s fill.
std::array<float, 3> fillRgb(StructurePrimitive const& block) {
    return {block.style.fill_color.r, block.style.fill_color.g, block.style.fill_color.b};
}

}  // namespace

double featureBlockDistanceMm(StructurePrimitive const& block, Vec3d const& p_mm) {
    return blockDistance(blockFrame(block), p_mm, 0.0);
}

double featureCollisionDistanceMm(GameMap const& map, MapFeature const& feature,
                                  Vec3d const& p_mm) {
    double distance = std::numeric_limits<double>::max();
    for (std::uint32_t i = 0; i < feature.structure_count; ++i) {
        distance = std::min(
            distance, featureBlockDistanceMm(map.structures[feature.first_structure + i], p_mm));
    }
    return distance;
}

// ISSUE 26-12-15-05 possible lip under a tilted block on a coarse-cell Katabatic TA rock heap
double featureCellMm(GameMap const& map, MapFeature const& feature) {
    double area_mm2 = 0.0;
    for (std::uint32_t i = 0; i < feature.structure_count; ++i) {
        StructureBounds const bounds = structureBounds(map.structures[feature.first_structure + i]);
        double const dx = bounds.max_mm.x - bounds.min_mm.x;
        double const dy = bounds.max_mm.y - bounds.min_mm.y;
        double const dz = bounds.max_mm.z - bounds.min_mm.z;
        area_mm2 += 2.0 * (dx * dy + dy * dz + dx * dz);
    }
    return std::max(k_feature_cell_mm, std::sqrt(area_mm2 / k_feature_cell_budget));
}

void appendFeatureMeshes(GameMap const& map, StructureMesh* mesh) {
    for (MapFeature const& feature : map.features) {
        double const cell_mm = featureCellMm(map, feature);
        auto const first_index = static_cast<std::uint32_t>(mesh->indices.size());
        std::vector<BlockFrame> const frames = featureFrames(map, feature, cell_mm);
        bool const crystal = feature.look == FeatureLook::k_crystal;
        std::vector<BlockFrame> weathered;
        for (BlockFrame const& frame : frames) {
            if (!crystal || frame.block->kind != StructureKind::k_capsule) {
                weathered.push_back(frame);
            }
        }
        if (!weathered.empty()) {
            appendWeatheredSolid(
                weathered, feature.seed,
                feature.look == FeatureLook::k_cliff ? k_feature_cliff_bed_stretch : 1.0, cell_mm,
                mesh);
        }
        if (crystal) {
            for (BlockFrame const& frame : frames) {
                if (frame.block->kind == StructureKind::k_capsule) {
                    appendCrystalPrism(frame, feature.seed, mesh);
                }
            }
        }
        StructureBatch batch;
        batch.first_index = first_index;
        batch.index_count = static_cast<std::uint32_t>(mesh->indices.size()) - first_index;
        if (!frames.empty()) batch.style = frames.front().block->style;
        batch.style.grid_color.a = 0.0f;
        batch.style.outline_color.a = 0.0f;
        batch.feature = true;
        batch.look = static_cast<std::uint8_t>(feature.look);
        batch.emissive = crystal ? render::glowPeak(render::GlowLevel::k_bright) : 0.0f;
        mesh->batches.push_back(batch);
    }
}

std::vector<render::LocalLight> featureLights(GameMap const& map) {
    std::vector<render::LocalLight> lights;
    for (MapFeature const& feature : map.features) {
        if (feature.look != FeatureLook::k_crystal || feature.structure_count == 0) continue;
        std::optional<std::array<float, 3>> const hue =
            render::lightHue(fillRgb(map.structures[feature.first_structure]));
        if (!hue) continue;
        Vec3d sum{};
        for (std::uint32_t i = 0; i < feature.structure_count; ++i) {
            StructurePrimitive const& block = map.structures[feature.first_structure + i];
            sum = sum + Vec3d{block.center_x_mm, block.center_y_mm, block.center_z_mm};
        }
        render::LocalLight light;
        light.position_mm = sum * (1.0 / static_cast<double>(feature.structure_count));
        light.radius_mm = k_crystal_light_radius_mm;
        for (std::size_t c = 0; c < 3; ++c) light.color[c] = (*hue)[c] * k_crystal_light_intensity;
        lights.push_back(light);
    }
    return lights;
}

}  // namespace unbound::render3d
