/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/map_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/terrain_square.hpp"

namespace unbound {

namespace {

// .map.ubd binary layout (little-endian, native float/double widths):
//   char[8]   magic "UNBNDMAP"
//   uint32    format version (k_map_format_version)
//   uint8     flag_modes (flagModesByte: bit 0 one_flag, bit 1 two_flag)
//   uint8     has_spawn_layer (0 or 1), then uint32 spawn_layer when 1
//   uint8     has_overview_layer (0 or 1), then uint32 overview_layer when 1
//   double    width_m
//   double    depth_m
//   double    cell_size_m
//   uint8     has_play_bounds
//   4x double play_bounds min_x/max_x/min_y/max_y_mm (written always, ignored
//             on read when has_play_bounds is 0)
//   uint8     play_bounds shape (0 rectangle, 1 circle; written always)
//   3x double play_bounds center_x/center_y/radius_mm (written always)
//   4x float  bounds_style colour r/g/b/a
//   double    bounds_style.grid_spacing_mm
//   12x float structure_style: fill r/g/b/a, grid r/g/b/a, outline r/g/b/a
//   uint32    layer_count
//   per layer:
//     uint32  grid_width
//     uint32  grid_height
//     grid_width*grid_height cells, row-major (y outer, x inner), each:
//       float height_m, float normal_x, float normal_y, float normal_z
//     12x float  style: fill r/g/b/a, grid r/g/b/a, height-line r/g/b/a
//     4x float   style fade_color r/g/b/a
//     2x float   style fade_start_mm, fade_full_mm
//     uint8      pair_bounded
//   uint32    structure_count
//   per structure:
//     uint8   kind
//     uint8   surface
//     12x double  center_x/y/z, yaw, pitch, roll, half_x/y/z, radius, sweep, length (mm, rad)
//     uint8   arc_concave
//     double  thickness_mm
//     uint8   arc_edge
//     double  sweep_start_rad
//     double  top_radius_mm
//     4x double top_inset_neg_x/pos_x/neg_y/pos_y (mm)
//     3x double grid_offset_x/y/z (mm)
//     double  slope
//     double  bend_radius_mm
//     double  bend_rad
//     uint8   start_joined
//     uint8   end_joined
//     12x float style: fill r/g/b/a, grid r/g/b/a, outline r/g/b/a
//     int32   outline_spawn_zone (k_no_outline_spawn_zone == -1 when no base colours the outline)
//   uint32    region_count
//   per region:
//     uint8   shape, uint8 sign, uint8 extent
//     uint32  base_layer
//     11x double  z_min_mm, z_max_mm, center_x/y_mm, radius_mm,
//                 ax/ay/bx/by_mm, half_width_mm
//     uint32  first_point, point_count
//     uint8   has_style; when 1: 12x float style: fill r/g/b/a, grid r/g/b/a, outline r/g/b/a
//   uint32    region_point_count
//   per point: double x_mm, double y_mm
//   uint32    region_index_offset_count
//   per offset: uint32
//   uint32    region_index_id_count
//   per id: uint32
//   uint32    spawn_zone_count
//   per zone:
//     uint8   shape, uint8 team_id
//     int32   zone_index (k_spawn_zone_unlinked == -1 when not linked to a zone)
//     8x double  center_x/y_mm, radius_mm, ax/ay/bx/by_mm, half_width_mm
//     uint32  first_point, point_count   (into the region point pool)
//     uint8   has_z_span; when 1: 2x double z_span min_mm, max_mm
//   uint32    zone_count
//   per zone:
//     uint8   shape, uint8 kind, uint8 owner_team
//     uint32  name_len; name_len bytes of name (not NUL-terminated)
//     8x double  center_x/y_mm, radius_mm, ax/ay/bx/by_mm, half_width_mm
//     uint32  first_point, point_count   (into the region point pool)
//     uint8   has_z_span; when 1: 2x double z_span min_mm, max_mm
//   uint32    objective_count
//   per objective:
//     uint8   kind, uint8 team_id
//     int32   zone_index (k_objective_unlinked == -1 when not linked to a zone)
//     3x double  x/y/z_mm
//   uint32    sign_count
//   per sign:
//     uint8   content source, uint32 text_len; text_len bytes of text (not NUL-terminated)
//     uint8   weapon, uint8 suit
//     4x double  x/y/z_mm, height_mm
//     uint8   has_yaw; double yaw_rad (written always, 0 when has_yaw is 0)
//     4x float  colour r/g/b/a
//     double  max_distance_mm
//   uint32    terrain_paint_count
//   per paint:
//     uint32  layer_mask
//     uint32  vertex_count; per vertex: 3x double x_mm, y_mm, sweep_deg
//     8x float  fill r/g/b/a, grid r/g/b/a
//   uint32    callout_count
//   per callout:
//     uint32  name_len; name_len bytes of name (not NUL-terminated)
//     uint32  vertex_count; per vertex: 2x double x_mm, y_mm
//   uint32    feature_count
//   per feature: uint8 look, uint32 first_structure, uint32 structure_count, uint32 seed
//   uint32    skybox_face_size (0 = no skybox, and no bytes follow)
//   6 * skybox_face_size * skybox_face_size * 4 bytes: RGBA8 cube faces,
//     SDL_GPU cube layer order +X,-X,+Y,-Y,+Z,-Z
//   float     skybox_stars (the star field's level in [0, 1]; always written)
//   uint8     skybox_has_sun (1 = a sun follows; always written; the last field without a sun)
//   if skybox_has_sun: 3x double azimuth_rad, elevation_rad, diameter_rad,
//     3x float color r, g, b, float intensity, float ambient (the last fields)
// The format version is bumped by hand with every layout change; a file of another version
// fails to load with the rebake hint, and no backward-compat path is kept. No
// endianness/architecture portability is attempted; this is a local dev asset,
// not a distributed format.
constexpr char k_magic[8] = {'U', 'N', 'B', 'N', 'D', 'M', 'A', 'P'};

template <typename T>
void writeRaw(std::ofstream& out, T const& value) {
    out.write(reinterpret_cast<char const*>(&value), sizeof(T));
}

template <typename T>
void readRaw(std::ifstream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
}

/// \brief Reads `layer`'s interleaved (height, nx, ny, nz) float samples in blocks, one
///   istream read per block, into the already sized heights_m and normals_xyz_m.
/// \detail Throws on a non-finite height that was read in full, naming layer `layer_index` and
///   the sample index. A short read stops at the first missing byte and leaves the stream failed
///   for the caller's later checks; the samples after it keep their values.
void readLayerSamples(std::ifstream& in, MapLayer& layer, std::size_t layer_index,
                      std::string const& path) {
    constexpr std::size_t k_floats_per_sample = 4;
    constexpr std::size_t k_block_samples = std::size_t{1} << 16;
    std::size_t const sample_count = layer.heights_m.size();
    std::vector<float> block(std::min(sample_count, k_block_samples) * k_floats_per_sample);
    for (std::size_t first = 0; first < sample_count && in; first += k_block_samples) {
        std::size_t const wanted = std::min(k_block_samples, sample_count - first);
        in.read(reinterpret_cast<char*>(block.data()),
                static_cast<std::streamsize>(wanted * k_floats_per_sample * sizeof(float)));
        std::size_t const floats_read = static_cast<std::size_t>(in.gcount()) / sizeof(float);
        for (std::size_t j = 0; j * k_floats_per_sample < floats_read; ++j) {
            std::size_t const i = first + j;
            float const* const sample = &block[j * k_floats_per_sample];
            if (!std::isfinite(sample[0])) {
                throw std::runtime_error("LoadMap: non-finite height at layer " +
                                         std::to_string(layer_index) + " sample " +
                                         std::to_string(i) + " in " + path);
            }
            layer.heights_m[i] = sample[0];
            std::size_t const normals_read =
                std::min(floats_read - j * k_floats_per_sample - 1, std::size_t{3});
            for (std::size_t c = 0; c < normals_read; ++c) {
                layer.normals_xyz_m[i * 3 + c] = sample[1 + c];
            }
        }
    }
}

/// \brief Writes an optional vertical span as a uint8 presence flag and, when present, min/max.
void writeZSpan(std::ofstream& out, std::optional<ZSpanMm> const& span) {
    writeRaw(out, static_cast<std::uint8_t>(span.has_value() ? 1 : 0));
    if (!span.has_value()) return;
    writeRaw(out, span->min_mm);
    writeRaw(out, span->max_mm);
}

/// \brief Reads what writeZSpan wrote.
std::optional<ZSpanMm> readZSpan(std::ifstream& in) {
    std::uint8_t present = 0;
    readRaw(in, present);
    if (present == 0) return std::nullopt;
    ZSpanMm span;
    readRaw(in, span.min_mm);
    readRaw(in, span.max_mm);
    return span;
}

// Clamping fractional-cell lookup for one grid axis: which two lattice
// indices (x_mm, y_mm) falls between and the fraction (xp or yp) between
// them, for the two-triangle interpolation below.
void gridAxis(double world_mm, double cell_size_m, std::uint32_t grid_count, int* i0, int* i1,
              double* frac) {
    double const cell_size_mm = cell_size_m * 1000.0;
    double cell_pos = grid_count > 0 ? world_mm / cell_size_mm : 0.0;
    if (cell_pos < 0.0) cell_pos = 0.0;
    double const max_pos = static_cast<double>(grid_count > 0 ? grid_count - 1 : 0);
    if (cell_pos > max_pos) cell_pos = max_pos;

    *i0 = static_cast<int>(cell_pos);
    *i1 = (*i0 + 1 <= static_cast<int>(max_pos)) ? *i0 + 1 : *i0;
    *frac = cell_pos - static_cast<double>(*i0);
}

/// \brief Writes an optional layer index as a uint8 presence flag and, when present, a uint32.
void writeLayerKey(std::ofstream& out, std::optional<std::uint32_t> const& layer) {
    writeRaw(out, static_cast<std::uint8_t>(layer.has_value() ? 1 : 0));
    if (layer) writeRaw(out, *layer);
}

/// \brief Reads an optional layer index written by writeLayerKey.
/// \throws std::runtime_error "bad layer key" when the presence byte is neither 0 nor 1.
std::optional<std::uint32_t> readLayerKey(std::ifstream& in, std::string const& path) {
    std::uint8_t present = 0;
    readRaw(in, present);
    if (!in) return std::nullopt;
    if (present > 1) throw std::runtime_error("LoadMap: bad layer key in " + path);
    if (present == 0) return std::nullopt;
    std::uint32_t layer = 0;
    readRaw(in, layer);
    return layer;
}

/// \brief Throws "bad <name> layer" when a present layer index is odd or >= layer_count.
void checkLayerKey(std::optional<std::uint32_t> const& layer, std::size_t layer_count,
                   char const* name, std::string const& path) {
    if (layer && (*layer % 2 != 0 || *layer >= layer_count)) {
        throw std::runtime_error(std::string("LoadMap: bad ") + name + " layer " +
                                 std::to_string(*layer) + " in " + path);
    }
}

}  // namespace

void saveMap(GameMap const& map, std::string const& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("SaveMap: cannot open " + path);

    out.write(k_magic, sizeof(k_magic));
    writeRaw(out, k_map_format_version);
    writeRaw(out, flagModesByte(map.flag_modes));
    writeLayerKey(out, map.spawn_layer);
    writeLayerKey(out, map.overview_layer);
    writeRaw(out, map.width_m);
    writeRaw(out, map.depth_m);
    writeRaw(out, map.cell_size_m);

    PlayBoundsMm const bounds_to_write = map.play_bounds.value_or(PlayBoundsMm{});
    writeRaw(out, static_cast<std::uint8_t>(map.play_bounds.has_value() ? 1 : 0));
    writeRaw(out, bounds_to_write.min_x_mm);
    writeRaw(out, bounds_to_write.max_x_mm);
    writeRaw(out, bounds_to_write.min_y_mm);
    writeRaw(out, bounds_to_write.max_y_mm);
    writeRaw(out, static_cast<std::uint8_t>(bounds_to_write.shape));
    writeRaw(out, bounds_to_write.center_x_mm);
    writeRaw(out, bounds_to_write.center_y_mm);
    writeRaw(out, bounds_to_write.radius_mm);
    writeRaw(out, map.bounds_style.color.r);
    writeRaw(out, map.bounds_style.color.g);
    writeRaw(out, map.bounds_style.color.b);
    writeRaw(out, map.bounds_style.color.a);
    writeRaw(out, map.bounds_style.grid_spacing_mm);

    writeRaw(out, map.structure_style.fill_color.r);
    writeRaw(out, map.structure_style.fill_color.g);
    writeRaw(out, map.structure_style.fill_color.b);
    writeRaw(out, map.structure_style.fill_color.a);
    writeRaw(out, map.structure_style.grid_color.r);
    writeRaw(out, map.structure_style.grid_color.g);
    writeRaw(out, map.structure_style.grid_color.b);
    writeRaw(out, map.structure_style.grid_color.a);
    writeRaw(out, map.structure_style.outline_color.r);
    writeRaw(out, map.structure_style.outline_color.g);
    writeRaw(out, map.structure_style.outline_color.b);
    writeRaw(out, map.structure_style.outline_color.a);

    writeRaw(out, static_cast<std::uint32_t>(map.layers.size()));

    for (MapLayer const& layer : map.layers) {
        writeRaw(out, layer.grid_width);
        writeRaw(out, layer.grid_height);
        std::size_t const cell_count =
            static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
        for (std::size_t i = 0; i < cell_count; ++i) {
            writeRaw(out, layer.heights_m[i]);
            writeRaw(out, layer.normals_xyz_m[i * 3 + 0]);
            writeRaw(out, layer.normals_xyz_m[i * 3 + 1]);
            writeRaw(out, layer.normals_xyz_m[i * 3 + 2]);
        }
        writeRaw(out, layer.style.fill_color.r);
        writeRaw(out, layer.style.fill_color.g);
        writeRaw(out, layer.style.fill_color.b);
        writeRaw(out, layer.style.fill_color.a);
        writeRaw(out, layer.style.grid_color.r);
        writeRaw(out, layer.style.grid_color.g);
        writeRaw(out, layer.style.grid_color.b);
        writeRaw(out, layer.style.grid_color.a);
        writeRaw(out, layer.style.height_line_color.r);
        writeRaw(out, layer.style.height_line_color.g);
        writeRaw(out, layer.style.height_line_color.b);
        writeRaw(out, layer.style.height_line_color.a);
        writeRaw(out, layer.style.fade_color.r);
        writeRaw(out, layer.style.fade_color.g);
        writeRaw(out, layer.style.fade_color.b);
        writeRaw(out, layer.style.fade_color.a);
        writeRaw(out, layer.style.fade_start_mm);
        writeRaw(out, layer.style.fade_full_mm);
        writeRaw(out, static_cast<std::uint8_t>(layer.pair_bounded ? 1 : 0));
    }

    writeRaw(out, static_cast<std::uint32_t>(map.structures.size()));
    for (StructurePrimitive const& s : map.structures) {
        writeRaw(out, static_cast<std::uint8_t>(s.kind));
        writeRaw(out, static_cast<std::uint8_t>(s.surface));
        writeRaw(out, s.center_x_mm);
        writeRaw(out, s.center_y_mm);
        writeRaw(out, s.center_z_mm);
        writeRaw(out, s.yaw_rad);
        writeRaw(out, s.pitch_rad);
        writeRaw(out, s.roll_rad);
        writeRaw(out, s.half_x_mm);
        writeRaw(out, s.half_y_mm);
        writeRaw(out, s.half_z_mm);
        writeRaw(out, s.radius_mm);
        writeRaw(out, s.sweep_rad);
        writeRaw(out, s.length_mm);
        writeRaw(out, static_cast<std::uint8_t>(s.arc_concave ? 1 : 0));
        writeRaw(out, s.thickness_mm);
        writeRaw(out, static_cast<std::uint8_t>(s.arc_edge));
        writeRaw(out, s.sweep_start_rad);
        writeRaw(out, s.top_radius_mm);
        writeRaw(out, s.top_inset_neg_x_mm);
        writeRaw(out, s.top_inset_pos_x_mm);
        writeRaw(out, s.top_inset_neg_y_mm);
        writeRaw(out, s.top_inset_pos_y_mm);
        writeRaw(out, s.grid_offset_x_mm);
        writeRaw(out, s.grid_offset_y_mm);
        writeRaw(out, s.grid_offset_z_mm);
        writeRaw(out, s.slope);
        writeRaw(out, s.bend_radius_mm);
        writeRaw(out, s.bend_rad);
        writeRaw(out, static_cast<std::uint8_t>(s.start_joined ? 1 : 0));
        writeRaw(out, static_cast<std::uint8_t>(s.end_joined ? 1 : 0));
        writeRaw(out, s.style.fill_color.r);
        writeRaw(out, s.style.fill_color.g);
        writeRaw(out, s.style.fill_color.b);
        writeRaw(out, s.style.fill_color.a);
        writeRaw(out, s.style.grid_color.r);
        writeRaw(out, s.style.grid_color.g);
        writeRaw(out, s.style.grid_color.b);
        writeRaw(out, s.style.grid_color.a);
        writeRaw(out, s.style.outline_color.r);
        writeRaw(out, s.style.outline_color.g);
        writeRaw(out, s.style.outline_color.b);
        writeRaw(out, s.style.outline_color.a);
        writeRaw(out, s.style.outline_spawn_zone);
    }

    writeRaw(out, static_cast<std::uint32_t>(map.regions.size()));
    for (Region const& r : map.regions) {
        writeRaw(out, static_cast<std::uint8_t>(r.shape));
        writeRaw(out, static_cast<std::uint8_t>(r.sign));
        writeRaw(out, static_cast<std::uint8_t>(r.extent));
        writeRaw(out, r.base_layer);
        writeRaw(out, r.z_min_mm);
        writeRaw(out, r.z_max_mm);
        writeRaw(out, r.center_x_mm);
        writeRaw(out, r.center_y_mm);
        writeRaw(out, r.radius_mm);
        writeRaw(out, r.ax_mm);
        writeRaw(out, r.ay_mm);
        writeRaw(out, r.bx_mm);
        writeRaw(out, r.by_mm);
        writeRaw(out, r.half_width_mm);
        writeRaw(out, r.first_point);
        writeRaw(out, r.point_count);
        writeRaw(out, static_cast<std::uint8_t>(r.style.has_value() ? 1 : 0));
        if (r.style.has_value()) {
            for (LayerRgba const* c :
                 {&r.style->fill_color, &r.style->grid_color, &r.style->outline_color}) {
                writeRaw(out, c->r);
                writeRaw(out, c->g);
                writeRaw(out, c->b);
                writeRaw(out, c->a);
            }
        }
    }

    writeRaw(out, static_cast<std::uint32_t>(map.region_points.size()));
    for (RegionPoint const& p : map.region_points) {
        writeRaw(out, p.x_mm);
        writeRaw(out, p.y_mm);
    }

    writeRaw(out, static_cast<std::uint32_t>(map.region_index_offsets.size()));
    for (std::uint32_t v : map.region_index_offsets) writeRaw(out, v);
    writeRaw(out, static_cast<std::uint32_t>(map.region_index_ids.size()));
    for (std::uint32_t v : map.region_index_ids) writeRaw(out, v);

    writeRaw(out, static_cast<std::uint32_t>(map.spawn_zones.size()));
    for (SpawnZone const& z : map.spawn_zones) {
        PlanShape const& s = z.footprint;
        writeRaw(out, static_cast<std::uint8_t>(s.shape));
        writeRaw(out, z.team_id);
        writeRaw(out, z.zone_index);
        writeRaw(out, s.center_x_mm);
        writeRaw(out, s.center_y_mm);
        writeRaw(out, s.radius_mm);
        writeRaw(out, s.ax_mm);
        writeRaw(out, s.ay_mm);
        writeRaw(out, s.bx_mm);
        writeRaw(out, s.by_mm);
        writeRaw(out, s.half_width_mm);
        writeRaw(out, s.first_point);
        writeRaw(out, s.point_count);
        writeZSpan(out, z.z_span);
    }

    writeRaw(out, static_cast<std::uint32_t>(map.zones.size()));
    for (MapZone const& z : map.zones) {
        PlanShape const& s = z.footprint;
        writeRaw(out, static_cast<std::uint8_t>(s.shape));
        writeRaw(out, static_cast<std::uint8_t>(z.kind));
        writeRaw(out, z.owner_team);
        writeRaw(out, static_cast<std::uint32_t>(z.name.size()));
        out.write(z.name.data(), static_cast<std::streamsize>(z.name.size()));
        writeRaw(out, s.center_x_mm);
        writeRaw(out, s.center_y_mm);
        writeRaw(out, s.radius_mm);
        writeRaw(out, s.ax_mm);
        writeRaw(out, s.ay_mm);
        writeRaw(out, s.bx_mm);
        writeRaw(out, s.by_mm);
        writeRaw(out, s.half_width_mm);
        writeRaw(out, s.first_point);
        writeRaw(out, s.point_count);
        writeZSpan(out, z.z_span);
    }

    writeRaw(out, static_cast<std::uint32_t>(map.objectives.size()));
    for (MapObjective const& o : map.objectives) {
        writeRaw(out, static_cast<std::uint8_t>(o.kind));
        writeRaw(out, o.team_id);
        writeRaw(out, o.zone_index);
        writeRaw(out, o.x_mm);
        writeRaw(out, o.y_mm);
        writeRaw(out, o.z_mm);
    }

    writeRaw(out, static_cast<std::uint32_t>(map.signs.size()));
    for (MapSign const& sign : map.signs) {
        writeRaw(out, static_cast<std::uint8_t>(sign.content.source));
        writeRaw(out, static_cast<std::uint32_t>(sign.content.text.size()));
        out.write(sign.content.text.data(), static_cast<std::streamsize>(sign.content.text.size()));
        writeRaw(out, static_cast<std::uint8_t>(sign.content.weapon));
        writeRaw(out, static_cast<std::uint8_t>(sign.content.suit));
        writeRaw(out, sign.x_mm);
        writeRaw(out, sign.y_mm);
        writeRaw(out, sign.z_mm);
        writeRaw(out, sign.height_mm);
        writeRaw(out, static_cast<std::uint8_t>(sign.yaw_rad.has_value() ? 1 : 0));
        writeRaw(out, sign.yaw_rad.value_or(0.0));
        writeRaw(out, sign.color.r);
        writeRaw(out, sign.color.g);
        writeRaw(out, sign.color.b);
        writeRaw(out, sign.color.a);
        writeRaw(out, sign.max_distance_mm);
    }

    writeRaw(out, static_cast<std::uint32_t>(map.terrain_paints.size()));
    for (TerrainPaint const& paint : map.terrain_paints) {
        writeRaw(out, paint.layer_mask);
        writeRaw(out, static_cast<std::uint32_t>(paint.outline.size()));
        for (PaintVertex const& v : paint.outline) {
            writeRaw(out, v.x_mm);
            writeRaw(out, v.y_mm);
            writeRaw(out, v.sweep_deg);
        }
        for (LayerRgba const* c : {&paint.fill_color, &paint.grid_color}) {
            writeRaw(out, c->r);
            writeRaw(out, c->g);
            writeRaw(out, c->b);
            writeRaw(out, c->a);
        }
    }

    writeRaw(out, static_cast<std::uint32_t>(map.callouts.size()));
    for (MapCallout const& callout : map.callouts) {
        writeRaw(out, static_cast<std::uint32_t>(callout.name.size()));
        out.write(callout.name.data(), static_cast<std::streamsize>(callout.name.size()));
        writeRaw(out, static_cast<std::uint32_t>(callout.outline.size()));
        for (CalloutVertex const& v : callout.outline) {
            writeRaw(out, v.x_mm);
            writeRaw(out, v.y_mm);
        }
    }

    writeRaw(out, static_cast<std::uint32_t>(map.features.size()));
    for (MapFeature const& f : map.features) {
        writeRaw(out, static_cast<std::uint8_t>(f.look));
        writeRaw(out, f.first_structure);
        writeRaw(out, f.structure_count);
        writeRaw(out, f.seed);
    }

    writeRaw(out, map.skybox.face_size);
    if (map.skybox.face_size > 0) {
        out.write(reinterpret_cast<char const*>(map.skybox.rgba.data()),
                  static_cast<std::streamsize>(map.skybox.rgba.size()));
    }
    writeRaw(out, map.skybox.stars);
    writeRaw(out, static_cast<std::uint8_t>(map.skybox.sun ? 1 : 0));
    if (map.skybox.sun) {
        writeRaw(out, map.skybox.sun->azimuth_rad);
        writeRaw(out, map.skybox.sun->elevation_rad);
        writeRaw(out, map.skybox.sun->diameter_rad);
        for (float const channel : map.skybox.sun->color) writeRaw(out, channel);
        writeRaw(out, map.skybox.sun->intensity);
        writeRaw(out, map.skybox.sun->ambient);
    }

    if (!out) throw std::runtime_error("SaveMap: write error for " + path);
}

namespace {

/// \brief Reads the head of `in`, opened on `path`: the magic, the format version and the
///   flag-modes byte. Throws as loadMap documents for those three.
MapFlagModes readMapHead(std::ifstream& in, std::string const& path) {
    if (!in) throw std::runtime_error("LoadMap: cannot open " + path);
    char magic[8];
    in.read(magic, sizeof(magic));
    if (!in || std::memcmp(magic, k_magic, sizeof(k_magic)) != 0) {
        throw std::runtime_error("LoadMap: bad magic in " + path);
    }
    std::uint32_t format_version = 0;
    readRaw(in, format_version);
    if (format_version != k_map_format_version) {
        throw std::runtime_error("LoadMap: " + path + " has map format version " +
                                 std::to_string(format_version) + ", this build reads version " +
                                 std::to_string(k_map_format_version) + ". " +
                                 std::string(k_map_rebake_hint));
    }
    std::uint8_t flag_modes_byte = 0;
    readRaw(in, flag_modes_byte);
    std::optional<MapFlagModes> const flag_modes = flagModesFromByte(flag_modes_byte);
    if (!flag_modes) {
        throw std::runtime_error("LoadMap: unknown flag modes byte in " + path);
    }
    return *flag_modes;
}

}  // namespace

MapFlagModes loadMapFlagModes(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    return readMapHead(in, path);
}

void dropSkyboxPixels(GameMap& map) {
    map.skybox.face_size = 0;
    std::vector<std::uint8_t>().swap(map.skybox.rgba);
}

GameMap loadMap(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    GameMap map;
    map.flag_modes = readMapHead(in, path);
    map.spawn_layer = readLayerKey(in, path);
    map.overview_layer = readLayerKey(in, path);
    readRaw(in, map.width_m);
    readRaw(in, map.depth_m);
    readRaw(in, map.cell_size_m);

    std::uint8_t has_play_bounds = 0;
    readRaw(in, has_play_bounds);
    PlayBoundsMm bounds_read;
    readRaw(in, bounds_read.min_x_mm);
    readRaw(in, bounds_read.max_x_mm);
    readRaw(in, bounds_read.min_y_mm);
    readRaw(in, bounds_read.max_y_mm);
    std::uint8_t bounds_shape = 0;
    readRaw(in, bounds_shape);
    bounds_read.shape = static_cast<PlayBoundsShape>(bounds_shape);
    readRaw(in, bounds_read.center_x_mm);
    readRaw(in, bounds_read.center_y_mm);
    readRaw(in, bounds_read.radius_mm);
    if (has_play_bounds != 0) map.play_bounds = bounds_read;
    readRaw(in, map.bounds_style.color.r);
    readRaw(in, map.bounds_style.color.g);
    readRaw(in, map.bounds_style.color.b);
    readRaw(in, map.bounds_style.color.a);
    readRaw(in, map.bounds_style.grid_spacing_mm);

    readRaw(in, map.structure_style.fill_color.r);
    readRaw(in, map.structure_style.fill_color.g);
    readRaw(in, map.structure_style.fill_color.b);
    readRaw(in, map.structure_style.fill_color.a);
    readRaw(in, map.structure_style.grid_color.r);
    readRaw(in, map.structure_style.grid_color.g);
    readRaw(in, map.structure_style.grid_color.b);
    readRaw(in, map.structure_style.grid_color.a);
    readRaw(in, map.structure_style.outline_color.r);
    readRaw(in, map.structure_style.outline_color.g);
    readRaw(in, map.structure_style.outline_color.b);
    readRaw(in, map.structure_style.outline_color.a);

    std::uint32_t layer_count = 0;
    readRaw(in, layer_count);
    map.layers.resize(layer_count);

    for (std::size_t l = 0; l < map.layers.size(); ++l) {
        MapLayer& layer = map.layers[l];
        readRaw(in, layer.grid_width);
        readRaw(in, layer.grid_height);
        std::size_t const cell_count =
            static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
        layer.heights_m.resize(cell_count);
        layer.normals_xyz_m.resize(cell_count * 3);
        readLayerSamples(in, layer, l, path);
        readRaw(in, layer.style.fill_color.r);
        readRaw(in, layer.style.fill_color.g);
        readRaw(in, layer.style.fill_color.b);
        readRaw(in, layer.style.fill_color.a);
        readRaw(in, layer.style.grid_color.r);
        readRaw(in, layer.style.grid_color.g);
        readRaw(in, layer.style.grid_color.b);
        readRaw(in, layer.style.grid_color.a);
        readRaw(in, layer.style.height_line_color.r);
        readRaw(in, layer.style.height_line_color.g);
        readRaw(in, layer.style.height_line_color.b);
        readRaw(in, layer.style.height_line_color.a);
        readRaw(in, layer.style.fade_color.r);
        readRaw(in, layer.style.fade_color.g);
        readRaw(in, layer.style.fade_color.b);
        readRaw(in, layer.style.fade_color.a);
        readRaw(in, layer.style.fade_start_mm);
        readRaw(in, layer.style.fade_full_mm);
        std::uint8_t pair_bounded = 0;
        readRaw(in, pair_bounded);
        layer.pair_bounded = pair_bounded != 0;
    }
    if (in) {
        checkLayerKey(map.spawn_layer, map.layers.size(), "spawn", path);
        checkLayerKey(map.overview_layer, map.layers.size(), "overview", path);
    }

    std::uint32_t structure_count = 0;
    readRaw(in, structure_count);
    map.structures.resize(structure_count);
    for (StructurePrimitive& s : map.structures) {
        std::uint8_t kind = 0;
        readRaw(in, kind);
        if (kind > static_cast<std::uint8_t>(StructureKind::k_capsule)) {
            throw std::runtime_error("LoadMap: unknown structure kind " +
                                     std::to_string(static_cast<int>(kind)) + " in " + path);
        }
        s.kind = static_cast<StructureKind>(kind);
        std::uint8_t surface = 0;
        readRaw(in, surface);
        if (surface > static_cast<std::uint8_t>(StructureSurface::k_unstructured)) {
            throw std::runtime_error("LoadMap: unknown structure surface " +
                                     std::to_string(static_cast<int>(surface)) + " in " + path);
        }
        s.surface = static_cast<StructureSurface>(surface);
        readRaw(in, s.center_x_mm);
        readRaw(in, s.center_y_mm);
        readRaw(in, s.center_z_mm);
        readRaw(in, s.yaw_rad);
        readRaw(in, s.pitch_rad);
        readRaw(in, s.roll_rad);
        readRaw(in, s.half_x_mm);
        readRaw(in, s.half_y_mm);
        readRaw(in, s.half_z_mm);
        readRaw(in, s.radius_mm);
        readRaw(in, s.sweep_rad);
        readRaw(in, s.length_mm);
        std::uint8_t concave = 0;
        readRaw(in, concave);
        s.arc_concave = concave != 0;
        readRaw(in, s.thickness_mm);
        std::uint8_t edge = 0;
        readRaw(in, edge);
        s.arc_edge = static_cast<ArcEdge>(edge);
        readRaw(in, s.sweep_start_rad);
        readRaw(in, s.top_radius_mm);
        readRaw(in, s.top_inset_neg_x_mm);
        readRaw(in, s.top_inset_pos_x_mm);
        readRaw(in, s.top_inset_neg_y_mm);
        readRaw(in, s.top_inset_pos_y_mm);
        readRaw(in, s.grid_offset_x_mm);
        readRaw(in, s.grid_offset_y_mm);
        readRaw(in, s.grid_offset_z_mm);
        readRaw(in, s.slope);
        readRaw(in, s.bend_radius_mm);
        readRaw(in, s.bend_rad);
        std::uint8_t start_joined = 0;
        readRaw(in, start_joined);
        s.start_joined = start_joined != 0;
        std::uint8_t end_joined = 0;
        readRaw(in, end_joined);
        s.end_joined = end_joined != 0;
        readRaw(in, s.style.fill_color.r);
        readRaw(in, s.style.fill_color.g);
        readRaw(in, s.style.fill_color.b);
        readRaw(in, s.style.fill_color.a);
        readRaw(in, s.style.grid_color.r);
        readRaw(in, s.style.grid_color.g);
        readRaw(in, s.style.grid_color.b);
        readRaw(in, s.style.grid_color.a);
        readRaw(in, s.style.outline_color.r);
        readRaw(in, s.style.outline_color.g);
        readRaw(in, s.style.outline_color.b);
        readRaw(in, s.style.outline_color.a);
        readRaw(in, s.style.outline_spawn_zone);
    }

    std::uint32_t region_count = 0;
    readRaw(in, region_count);
    map.regions.resize(region_count);
    for (Region& r : map.regions) {
        std::uint8_t shape = 0, sign = 0, extent = 0;
        readRaw(in, shape);
        readRaw(in, sign);
        readRaw(in, extent);
        r.shape = static_cast<RegionShape>(shape);
        r.sign = static_cast<RegionSign>(sign);
        r.extent = static_cast<RegionExtent>(extent);
        readRaw(in, r.base_layer);
        readRaw(in, r.z_min_mm);
        readRaw(in, r.z_max_mm);
        readRaw(in, r.center_x_mm);
        readRaw(in, r.center_y_mm);
        readRaw(in, r.radius_mm);
        readRaw(in, r.ax_mm);
        readRaw(in, r.ay_mm);
        readRaw(in, r.bx_mm);
        readRaw(in, r.by_mm);
        readRaw(in, r.half_width_mm);
        readRaw(in, r.first_point);
        readRaw(in, r.point_count);
        std::uint8_t has_style = 0;
        readRaw(in, has_style);
        if (has_style != 0) {
            StructureStyle style;
            for (LayerRgba* c : {&style.fill_color, &style.grid_color, &style.outline_color}) {
                readRaw(in, c->r);
                readRaw(in, c->g);
                readRaw(in, c->b);
                readRaw(in, c->a);
            }
            r.style = style;
        }
    }

    std::uint32_t region_point_count = 0;
    readRaw(in, region_point_count);
    map.region_points.resize(region_point_count);
    for (RegionPoint& p : map.region_points) {
        readRaw(in, p.x_mm);
        readRaw(in, p.y_mm);
    }

    std::uint32_t offset_count = 0;
    readRaw(in, offset_count);
    map.region_index_offsets.resize(offset_count);
    for (std::uint32_t& v : map.region_index_offsets) readRaw(in, v);
    std::uint32_t id_count = 0;
    readRaw(in, id_count);
    map.region_index_ids.resize(id_count);
    for (std::uint32_t& v : map.region_index_ids) readRaw(in, v);

    std::uint32_t spawn_zone_count = 0;
    readRaw(in, spawn_zone_count);
    map.spawn_zones.resize(spawn_zone_count);
    for (SpawnZone& z : map.spawn_zones) {
        PlanShape& s = z.footprint;
        std::uint8_t shape = 0;
        readRaw(in, shape);
        s.shape = static_cast<RegionShape>(shape);
        readRaw(in, z.team_id);
        readRaw(in, z.zone_index);
        readRaw(in, s.center_x_mm);
        readRaw(in, s.center_y_mm);
        readRaw(in, s.radius_mm);
        readRaw(in, s.ax_mm);
        readRaw(in, s.ay_mm);
        readRaw(in, s.bx_mm);
        readRaw(in, s.by_mm);
        readRaw(in, s.half_width_mm);
        readRaw(in, s.first_point);
        readRaw(in, s.point_count);
        z.z_span = readZSpan(in);
    }
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        std::int32_t const zone = map.structures[i].style.outline_spawn_zone;
        if (zone < k_no_outline_spawn_zone || zone >= static_cast<std::int64_t>(spawn_zone_count)) {
            throw std::runtime_error("LoadMap: bad outline spawn zone " + std::to_string(zone) +
                                     " at structure " + std::to_string(i) + " in " + path);
        }
    }

    std::uint32_t zone_count = 0;
    readRaw(in, zone_count);
    map.zones.resize(zone_count);
    for (MapZone& z : map.zones) {
        PlanShape& s = z.footprint;
        std::uint8_t shape = 0;
        readRaw(in, shape);
        s.shape = static_cast<RegionShape>(shape);
        std::uint8_t kind = 0;
        readRaw(in, kind);
        if (kind >= static_cast<std::uint8_t>(k_map_zone_kind_count)) {
            throw std::runtime_error("LoadMap: unknown zone kind " +
                                     std::to_string(static_cast<int>(kind)) + " in " + path);
        }
        z.kind = static_cast<MapZoneKind>(kind);
        readRaw(in, z.owner_team);
        std::uint32_t name_len = 0;
        readRaw(in, name_len);
        z.name.resize(name_len);
        if (name_len > 0) in.read(z.name.data(), static_cast<std::streamsize>(name_len));
        readRaw(in, s.center_x_mm);
        readRaw(in, s.center_y_mm);
        readRaw(in, s.radius_mm);
        readRaw(in, s.ax_mm);
        readRaw(in, s.ay_mm);
        readRaw(in, s.bx_mm);
        readRaw(in, s.by_mm);
        readRaw(in, s.half_width_mm);
        readRaw(in, s.first_point);
        readRaw(in, s.point_count);
        z.z_span = readZSpan(in);
    }

    std::uint32_t objective_count = 0;
    readRaw(in, objective_count);
    map.objectives.resize(objective_count);
    for (MapObjective& o : map.objectives) {
        std::uint8_t kind = 0;
        readRaw(in, kind);
        o.kind = static_cast<ObjectiveKind>(kind);
        readRaw(in, o.team_id);
        readRaw(in, o.zone_index);
        readRaw(in, o.x_mm);
        readRaw(in, o.y_mm);
        readRaw(in, o.z_mm);
    }

    std::uint32_t sign_count = 0;
    readRaw(in, sign_count);
    map.signs.resize(sign_count);
    for (MapSign& sign : map.signs) {
        std::uint8_t source = 0;
        readRaw(in, source);
        if (source > static_cast<std::uint8_t>(SignSource::k_suit_stats)) {
            throw std::runtime_error("LoadMap: unknown sign source " +
                                     std::to_string(static_cast<int>(source)) + " in " + path);
        }
        sign.content.source = static_cast<SignSource>(source);
        std::uint32_t text_len = 0;
        readRaw(in, text_len);
        sign.content.text.resize(text_len);
        if (text_len > 0) in.read(sign.content.text.data(), static_cast<std::streamsize>(text_len));
        std::uint8_t weapon_byte = 0;
        readRaw(in, weapon_byte);
        sign.content.weapon = static_cast<weapon::WeaponType>(weapon_byte);
        std::uint8_t suit_byte = 0;
        readRaw(in, suit_byte);
        sign.content.suit = static_cast<suit::SuitType>(suit_byte);
        readRaw(in, sign.x_mm);
        readRaw(in, sign.y_mm);
        readRaw(in, sign.z_mm);
        readRaw(in, sign.height_mm);
        std::uint8_t has_yaw = 0;
        readRaw(in, has_yaw);
        double yaw = 0.0;
        readRaw(in, yaw);
        if (has_yaw != 0) sign.yaw_rad = yaw;
        readRaw(in, sign.color.r);
        readRaw(in, sign.color.g);
        readRaw(in, sign.color.b);
        readRaw(in, sign.color.a);
        readRaw(in, sign.max_distance_mm);
    }

    std::uint32_t paint_count = 0;
    readRaw(in, paint_count);
    map.terrain_paints.resize(paint_count);
    for (TerrainPaint& paint : map.terrain_paints) {
        readRaw(in, paint.layer_mask);
        std::uint32_t vertex_count = 0;
        readRaw(in, vertex_count);
        paint.outline.resize(vertex_count);
        for (PaintVertex& v : paint.outline) {
            readRaw(in, v.x_mm);
            readRaw(in, v.y_mm);
            readRaw(in, v.sweep_deg);
        }
        for (LayerRgba* c : {&paint.fill_color, &paint.grid_color}) {
            readRaw(in, c->r);
            readRaw(in, c->g);
            readRaw(in, c->b);
            readRaw(in, c->a);
        }
    }

    std::uint32_t callout_count = 0;
    readRaw(in, callout_count);
    for (std::uint32_t i = 0; i < callout_count; ++i) {
        MapCallout callout;
        std::uint32_t name_len = 0;
        readRaw(in, name_len);
        if (name_len > k_max_callout_name_bytes) {
            throw std::runtime_error("LoadMap: bad callout in " + path);
        }
        callout.name.resize(name_len);
        if (name_len > 0) in.read(callout.name.data(), static_cast<std::streamsize>(name_len));
        std::uint32_t vertex_count = 0;
        readRaw(in, vertex_count);
        if (vertex_count > k_max_callout_vertices) {
            throw std::runtime_error("LoadMap: bad callout in " + path);
        }
        callout.outline.resize(vertex_count);
        for (CalloutVertex& v : callout.outline) {
            readRaw(in, v.x_mm);
            readRaw(in, v.y_mm);
        }
        map.callouts.push_back(std::move(callout));
    }

    std::uint32_t feature_count = 0;
    readRaw(in, feature_count);
    if (feature_count > map.structures.size()) {
        throw std::runtime_error("LoadMap: bad feature count " + std::to_string(feature_count) +
                                 " in " + path);
    }
    map.features.resize(feature_count);
    for (MapFeature& f : map.features) {
        std::uint8_t look = 0;
        readRaw(in, look);
        if (look > static_cast<std::uint8_t>(FeatureLook::k_crystal)) {
            throw std::runtime_error("LoadMap: unknown feature look " +
                                     std::to_string(static_cast<int>(look)) + " in " + path);
        }
        f.look = static_cast<FeatureLook>(look);
        readRaw(in, f.first_structure);
        readRaw(in, f.structure_count);
        readRaw(in, f.seed);
    }
    if (std::optional<std::string> const error = mapFeaturesError(map)) {
        throw std::runtime_error("LoadMap: bad feature in " + path + ": " + *error);
    }

    readRaw(in, map.skybox.face_size);
    if (map.skybox.face_size > 0) {
        std::size_t const byte_count =
            6 * static_cast<std::size_t>(map.skybox.face_size) * map.skybox.face_size * 4;
        map.skybox.rgba.resize(byte_count);
        in.read(reinterpret_cast<char*>(map.skybox.rgba.data()),
                static_cast<std::streamsize>(byte_count));
    }
    readRaw(in, map.skybox.stars);
    std::uint8_t skybox_has_sun = 0;
    readRaw(in, skybox_has_sun);
    if (skybox_has_sun != 0) {
        SkySun sun;
        readRaw(in, sun.azimuth_rad);
        readRaw(in, sun.elevation_rad);
        readRaw(in, sun.diameter_rad);
        for (float& channel : sun.color) readRaw(in, channel);
        readRaw(in, sun.intensity);
        readRaw(in, sun.ambient);
        map.skybox.sun = sun;
    }

    if (!in) throw std::runtime_error("LoadMap: read error in " + path);
    map.structure_grid = buildStructureGrid(map.structures);
    return map;
}

std::optional<std::string> mapFeaturesError(GameMap const& map) {
    std::uint64_t const n = map.structures.size();
    std::uint64_t previous_end = 0;
    for (std::size_t i = 0; i < map.features.size(); ++i) {
        MapFeature const& f = map.features[i];
        std::uint64_t const end = static_cast<std::uint64_t>(f.first_structure) + f.structure_count;
        if (f.structure_count == 0) {
            return "feature " + std::to_string(i) + " has no structures";
        }
        if (end > n) {
            return "feature " + std::to_string(i) + " runs past the structure list";
        }
        if (i > 0 && f.first_structure < previous_end) {
            return "feature " + std::to_string(i) + " starts before the previous feature ends";
        }
        previous_end = end;
    }
    std::vector<bool> in_run(map.structures.size(), false);
    for (MapFeature const& f : map.features) {
        for (std::uint32_t k = 0; k < f.structure_count; ++k) in_run[f.first_structure + k] = true;
    }
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        bool const unstructured = map.structures[i].surface == StructureSurface::k_unstructured;
        if (in_run[i] && !unstructured) {
            return "structure " + std::to_string(i) + " lies in a feature but is not unstructured";
        }
        if (!in_run[i] && unstructured) {
            return "structure " + std::to_string(i) + " is unstructured but lies in no feature";
        }
    }
    return std::nullopt;
}

GroundSample sampleGround(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    MapLayer const& layer = map.layers.at(0);

    // The stored heightfield/normal arrays are the raw-float file format
    // (see MapLayer); unwrap the typed query point to plain mm here, at that
    // format boundary, and re-type the sampled height on the way out.
    double const x = x_mm.numerical_value_in(mm);
    double const y = y_mm.numerical_value_in(mm);

    // Map grids are centered on world (0, 0): grid index 0 sits at
    // -width/2 (or -depth/2), not at world 0.
    double const x_grid_mm = x + map.width_m * 1000.0 / 2.0;
    double const y_grid_mm = y + map.depth_m * 1000.0 / 2.0;

    int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
    double fx = 0.0, fy = 0.0;
    gridAxis(x_grid_mm, map.cell_size_m, layer.grid_width, &ix0, &ix1, &fx);
    gridAxis(y_grid_mm, map.cell_size_m, layer.grid_height, &iy0, &iy1, &fy);

    auto const cell_index = [&](int ix, int iy) -> std::size_t {
        return static_cast<std::size_t>(iy) * layer.grid_width + static_cast<std::size_t>(ix);
    };
    std::size_t const i00 = cell_index(ix0, iy0);
    std::size_t const i10 = cell_index(ix1, iy0);
    std::size_t const i01 = cell_index(ix0, iy1);
    std::size_t const i11 = cell_index(ix1, iy1);

    // Two triangles per square, the least-deviation diagonal (world/
    // terrain_square.hpp):
    // (i00, i10, i01, i11) name the (bl, br, tl, tr) corners fx/fy blend
    // within.
    bool const split45 = terrainSquareSplit45(layer.heights_m[i00], layer.heights_m[i10],
                                              layer.heights_m[i01], layer.heights_m[i11]);
    TerrainSquareWeights const weights = terrainSquareWeights(split45, fx, fy);
    double const height_m = terrainSquareBlend(weights, layer.heights_m[i00], layer.heights_m[i10],
                                               layer.heights_m[i01], layer.heights_m[i11]);

    double normal[3];
    for (int c = 0; c < 3; ++c) {
        double const n00 = layer.normals_xyz_m[i00 * 3 + c];
        double const n10 = layer.normals_xyz_m[i10 * 3 + c];
        double const n01 = layer.normals_xyz_m[i01 * 3 + c];
        double const n11 = layer.normals_xyz_m[i11 * 3 + c];
        normal[c] = terrainSquareBlend(weights, n00, n10, n01, n11);
    }
    double const len =
        std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);

    GroundSample sample;
    sample.height_mm = height_m * 1000.0 * mm;
    if (len > 1e-9) {
        sample.normal_x = normal[0] / len;
        sample.normal_y = normal[1] / len;
        sample.normal_z = normal[2] / len;
    } else {
        sample.normal_z = 1.0;
    }
    return sample;
}

std::uint32_t upmostGroundLayer(GameMap const& map) {
    auto const n = static_cast<std::uint32_t>(map.layers.size());
    return (n - 1) & ~std::uint32_t{1};
}

PlayBoundsMm effectivePlayBounds(GameMap const& map) {
    if (map.play_bounds.has_value()) return *map.play_bounds;
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    return PlayBoundsMm{-half_width_mm, half_width_mm, -half_depth_mm, half_depth_mm};
}

RegionAabbMm planShapeAabbMm(PlanShape const& shape, std::vector<RegionPoint> const& points) {
    switch (shape.shape) {
        case RegionShape::k_circle:
            return {shape.center_x_mm - shape.radius_mm, shape.center_x_mm + shape.radius_mm,
                    shape.center_y_mm - shape.radius_mm, shape.center_y_mm + shape.radius_mm};
        case RegionShape::k_wall:
            return {std::min(shape.ax_mm, shape.bx_mm) - shape.half_width_mm,
                    std::max(shape.ax_mm, shape.bx_mm) + shape.half_width_mm,
                    std::min(shape.ay_mm, shape.by_mm) - shape.half_width_mm,
                    std::max(shape.ay_mm, shape.by_mm) + shape.half_width_mm};
        case RegionShape::k_polygon: {
            RegionAabbMm box{
                std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
                std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
            for (std::uint32_t i = 0; i < shape.point_count; ++i) {
                RegionPoint const& p = points.at(shape.first_point + i);
                box.min_x_mm = std::min(box.min_x_mm, p.x_mm);
                box.max_x_mm = std::max(box.max_x_mm, p.x_mm);
                box.min_y_mm = std::min(box.min_y_mm, p.y_mm);
                box.max_y_mm = std::max(box.max_y_mm, p.y_mm);
            }
            return box;
        }
    }
    return {};
}

RegionAabbMm regionAabbMm(Region const& region, std::vector<RegionPoint> const& points) {
    return planShapeAabbMm(planShapeOf(region), points);
}

RegionPoint planShapeAnchorMm(PlanShape const& shape, std::vector<RegionPoint> const& points) {
    switch (shape.shape) {
        case RegionShape::k_circle:
            return {shape.center_x_mm, shape.center_y_mm};
        case RegionShape::k_wall:
            return {0.5 * (shape.ax_mm + shape.bx_mm), 0.5 * (shape.ay_mm + shape.by_mm)};
        case RegionShape::k_polygon: {
            if (shape.point_count == 0) return {};
            RegionPoint sum;
            for (std::uint32_t i = 0; i < shape.point_count; ++i) {
                RegionPoint const& p = points.at(shape.first_point + i);
                sum.x_mm += p.x_mm;
                sum.y_mm += p.y_mm;
            }
            double const n = static_cast<double>(shape.point_count);
            return {sum.x_mm / n, sum.y_mm / n};
        }
    }
    return {};
}

namespace {

constexpr double k_region_index_slack_mm = 1.0;

/// \brief An axis-aligned closed square in world millimetres.
struct IndexSquare {
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
};

/// \brief Distance from (x, y) to the closed square `sq` (0 inside or on it).
double distanceToSquare(IndexSquare const& sq, double x, double y) {
    double const dx = std::max({sq.min_x - x, 0.0, x - sq.max_x});
    double const dy = std::max({sq.min_y - y, 0.0, y - sq.max_y});
    return std::hypot(dx, dy);
}

/// \brief Distance from (px, py) to the closed segment (ax, ay)-(bx, by).
double distanceToSegment(double ax, double ay, double bx, double by, double px, double py) {
    double const ex = bx - ax;
    double const ey = by - ay;
    double const len2 = ex * ex + ey * ey;
    double t = len2 > 0.0 ? ((px - ax) * ex + (py - ay) * ey) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return std::hypot(px - (ax + t * ex), py - (ay + t * ey));
}

/// \brief Sign of the cross product (b - a) x (c - a): -1, 0 or 1.
int orientation(double ax, double ay, double bx, double by, double cx, double cy) {
    double const v = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    return (v > 0.0) - (v < 0.0);
}

/// \brief True when c, known collinear with a-b, lies within a-b's bounding box.
bool onSegmentBox(double ax, double ay, double bx, double by, double cx, double cy) {
    return cx >= std::min(ax, bx) && cx <= std::max(ax, bx) && cy >= std::min(ay, by) &&
           cy <= std::max(ay, by);
}

/// \brief True when closed segments p1-p2 and q1-q2 share a point.
bool segmentsMeet(double p1x, double p1y, double p2x, double p2y, double q1x, double q1y,
                  double q2x, double q2y) {
    int const o1 = orientation(p1x, p1y, p2x, p2y, q1x, q1y);
    int const o2 = orientation(p1x, p1y, p2x, p2y, q2x, q2y);
    int const o3 = orientation(q1x, q1y, q2x, q2y, p1x, p1y);
    int const o4 = orientation(q1x, q1y, q2x, q2y, p2x, p2y);
    if (o1 != o2 && o3 != o4) return true;
    if (o1 == 0 && onSegmentBox(p1x, p1y, p2x, p2y, q1x, q1y)) return true;
    if (o2 == 0 && onSegmentBox(p1x, p1y, p2x, p2y, q2x, q2y)) return true;
    if (o3 == 0 && onSegmentBox(q1x, q1y, q2x, q2y, p1x, p1y)) return true;
    return o4 == 0 && onSegmentBox(q1x, q1y, q2x, q2y, p2x, p2y);
}

/// \brief Distance from closed segment a-b to the closed square `sq` (0 when they meet).
double segmentDistanceToSquare(IndexSquare const& sq, double ax, double ay, double bx, double by) {
    double const xs[4] = {sq.min_x, sq.max_x, sq.max_x, sq.min_x};
    double const ys[4] = {sq.min_y, sq.min_y, sq.max_y, sq.max_y};
    if (distanceToSquare(sq, ax, ay) == 0.0 || distanceToSquare(sq, bx, by) == 0.0) return 0.0;
    double best = std::min(distanceToSquare(sq, ax, ay), distanceToSquare(sq, bx, by));
    for (int k = 0; k < 4; ++k) {
        int const n = (k + 1) % 4;
        if (segmentsMeet(ax, ay, bx, by, xs[k], ys[k], xs[n], ys[n])) return 0.0;
        best = std::min(best, distanceToSegment(ax, ay, bx, by, xs[k], ys[k]));
    }
    return best;
}

/// \brief True when `region`'s plan shape reaches the closed square `sq`.
/// \detail Circle: centre within radius of the square. Wall: segment within half width of it.
///   Polygon: a polygon vertex inside the square, a square corner inside or on the polygon, or a
///   polygon edge meeting a square edge.
bool regionShapeReachesSquare(GameMap const& map, Region const& region, IndexSquare const& sq) {
    switch (region.shape) {
        case RegionShape::k_circle:
            return distanceToSquare(sq, region.center_x_mm, region.center_y_mm) <= region.radius_mm;
        case RegionShape::k_wall:
            return segmentDistanceToSquare(sq, region.ax_mm, region.ay_mm, region.bx_mm,
                                           region.by_mm) <= region.half_width_mm;
        case RegionShape::k_polygon: {
            std::vector<RegionPoint> const& pts = map.region_points;
            std::uint32_t const first = region.first_point;
            std::uint32_t const count = region.point_count;
            for (std::uint32_t k = 0; k < count; ++k) {
                if (distanceToSquare(sq, pts[first + k].x_mm, pts[first + k].y_mm) == 0.0) {
                    return true;
                }
            }
            PlanShape const shape = planShapeOf(region);
            double const xs[4] = {sq.min_x, sq.max_x, sq.max_x, sq.min_x};
            double const ys[4] = {sq.min_y, sq.min_y, sq.max_y, sq.max_y};
            for (int c = 0; c < 4; ++c) {
                if (pointInOrOnPlanShape(map, shape, xs[c], ys[c])) return true;
            }
            for (std::uint32_t k = 0; k < count; ++k) {
                RegionPoint const& a = pts[first + k];
                RegionPoint const& b = pts[first + (k + 1) % count];
                for (int c = 0; c < 4; ++c) {
                    int const n = (c + 1) % 4;
                    if (segmentsMeet(a.x_mm, a.y_mm, b.x_mm, b.y_mm, xs[c], ys[c], xs[n], ys[n])) {
                        return true;
                    }
                }
            }
            return false;
        }
    }
    return false;
}

}  // namespace

void buildRegionIndex(GameMap* map) {
    map->region_index_ids.clear();
    if (map->layers.empty()) {
        map->region_index_offsets.assign(1, 0);
        return;
    }

    MapLayer const& grid = map->layers.at(0);
    std::size_t const cells = static_cast<std::size_t>(grid.grid_width) * grid.grid_height;
    std::vector<std::vector<std::uint32_t>> per_cell(cells);

    double const half_cell_mm = map->cell_size_m * 1000.0 / 2.0;
    double const width_mm = map->width_m * 1000.0;
    double const depth_mm = map->depth_m * 1000.0;

    for (std::uint32_t r_idx = 0; r_idx < static_cast<std::uint32_t>(map->regions.size());
         ++r_idx) {
        RegionAabbMm const box = regionAabbMm(map->regions[r_idx], map->region_points);
        for (std::uint32_t iy = 0; iy < grid.grid_height; ++iy) {
            double const cy = static_cast<double>(iy) * map->cell_size_m * 1000.0 - depth_mm / 2.0;
            if (box.min_y_mm > cy + half_cell_mm || box.max_y_mm < cy - half_cell_mm) continue;
            for (std::uint32_t ix = 0; ix < grid.grid_width; ++ix) {
                double const cx =
                    static_cast<double>(ix) * map->cell_size_m * 1000.0 - width_mm / 2.0;
                if (box.min_x_mm > cx + half_cell_mm || box.max_x_mm < cx - half_cell_mm) continue;
                bool const interior =
                    ix > 0 && ix + 1 < grid.grid_width && iy > 0 && iy + 1 < grid.grid_height;
                double const grown = half_cell_mm + k_region_index_slack_mm;
                if (interior &&
                    !regionShapeReachesSquare(*map, map->regions[r_idx],
                                              {cx - grown, cy - grown, cx + grown, cy + grown})) {
                    continue;
                }
                per_cell[static_cast<std::size_t>(iy) * grid.grid_width + ix].push_back(r_idx);
            }
        }
    }

    map->region_index_offsets.assign(cells + 1, 0);
    std::uint32_t offset = 0;
    for (std::size_t c = 0; c < cells; ++c) {
        map->region_index_offsets[c] = offset;
        offset += static_cast<std::uint32_t>(per_cell[c].size());
    }
    map->region_index_offsets[cells] = offset;
    map->region_index_ids.reserve(offset);
    for (std::size_t c = 0; c < cells; ++c) {
        for (std::uint32_t id : per_cell[c]) map->region_index_ids.push_back(id);
    }
}

}  // namespace unbound
