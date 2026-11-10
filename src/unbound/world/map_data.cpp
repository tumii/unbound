#include "src/unbound/world/map_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <stdexcept>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/terrain_square.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

namespace {

// .fpsmap binary layout (little-endian, native float/double widths):
//   char[8]   magic "UNBNDMAP"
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
//     grid_width*grid_height bytes: uint8 cell_kind (0 surface, 1 hole)
//     12x float  style: fill r/g/b/a, grid r/g/b/a, height-line r/g/b/a
//     uint8      pair_bounded
//   uint32    structure_count
//   per structure:
//     uint8   kind
//     10x double  center_x/y/z, yaw, half_x/y/z, radius, sweep, length (all mm)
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
//     3x double  x/y/z_mm
//   uint32    skybox_face_size (0 = no skybox, and no bytes follow)
//   6 * skybox_face_size * skybox_face_size * 4 bytes: RGBA8 cube faces,
//     SDL_GPU cube layer order +X,-X,+Y,-Y,+Z,-Z
//   uint8     skybox_stars (1 = the 3D view draws the star field; always written)
//   uint8     skybox_has_sun (1 = a sun follows; always written; the last field without a sun)
//   if skybox_has_sun: 3x double azimuth_rad, elevation_rad, diameter_rad (the last fields)
// Single unversioned DEV format -- the repo (git) is the version of record, so
// no in-file version or backward-compat path is kept (a release pipeline, out
// of scope here, would stamp a versioned magic). A cell's kind is explicit; a
// hole additionally carries a NaN height_m. Layer 0 is always all-surface. No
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

}  // namespace

void saveMap(GameMap const& map, std::string const& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("SaveMap: cannot open " + path);

    out.write(k_magic, sizeof(k_magic));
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
        for (std::size_t i = 0; i < cell_count; ++i) {
            std::uint8_t const kind = i < layer.kinds.size()
                                          ? static_cast<std::uint8_t>(layer.kinds[i])
                                          : static_cast<std::uint8_t>(CellKind::k_surface);
            writeRaw(out, kind);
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
        writeRaw(out, static_cast<std::uint8_t>(layer.pair_bounded ? 1 : 0));
    }

    writeRaw(out, static_cast<std::uint32_t>(map.structures.size()));
    for (StructurePrimitive const& s : map.structures) {
        writeRaw(out, static_cast<std::uint8_t>(s.kind));
        writeRaw(out, s.center_x_mm);
        writeRaw(out, s.center_y_mm);
        writeRaw(out, s.center_z_mm);
        writeRaw(out, s.yaw_rad);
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

    writeRaw(out, map.skybox.face_size);
    if (map.skybox.face_size > 0) {
        out.write(reinterpret_cast<char const*>(map.skybox.rgba.data()),
                  static_cast<std::streamsize>(map.skybox.rgba.size()));
    }
    writeRaw(out, static_cast<std::uint8_t>(map.skybox.stars ? 1 : 0));
    writeRaw(out, static_cast<std::uint8_t>(map.skybox.sun ? 1 : 0));
    if (map.skybox.sun) {
        writeRaw(out, map.skybox.sun->azimuth_rad);
        writeRaw(out, map.skybox.sun->elevation_rad);
        writeRaw(out, map.skybox.sun->diameter_rad);
    }

    if (!out) throw std::runtime_error("SaveMap: write error for " + path);
}

GameMap loadMap(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("LoadMap: cannot open " + path);

    char magic[8];
    in.read(magic, sizeof(magic));
    if (std::memcmp(magic, k_magic, sizeof(k_magic)) != 0) {
        throw std::runtime_error("LoadMap: bad magic in " + path);
    }

    GameMap map;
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

    for (MapLayer& layer : map.layers) {
        readRaw(in, layer.grid_width);
        readRaw(in, layer.grid_height);
        std::size_t const cell_count =
            static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
        layer.heights_m.resize(cell_count);
        layer.normals_xyz_m.resize(cell_count * 3);
        for (std::size_t i = 0; i < cell_count; ++i) {
            readRaw(in, layer.heights_m[i]);
            readRaw(in, layer.normals_xyz_m[i * 3 + 0]);
            readRaw(in, layer.normals_xyz_m[i * 3 + 1]);
            readRaw(in, layer.normals_xyz_m[i * 3 + 2]);
        }
        layer.kinds.resize(cell_count);
        for (std::size_t i = 0; i < cell_count; ++i) {
            std::uint8_t kind = 0;
            readRaw(in, kind);
            layer.kinds[i] = static_cast<CellKind>(kind);
        }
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
        std::uint8_t pair_bounded = 0;
        readRaw(in, pair_bounded);
        layer.pair_bounded = pair_bounded != 0;
    }

    std::uint32_t structure_count = 0;
    readRaw(in, structure_count);
    map.structures.resize(structure_count);
    for (StructurePrimitive& s : map.structures) {
        std::uint8_t kind = 0;
        readRaw(in, kind);
        s.kind = static_cast<StructureKind>(kind);
        readRaw(in, s.center_x_mm);
        readRaw(in, s.center_y_mm);
        readRaw(in, s.center_z_mm);
        readRaw(in, s.yaw_rad);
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

    readRaw(in, map.skybox.face_size);
    if (map.skybox.face_size > 0) {
        std::size_t const byte_count =
            6 * static_cast<std::size_t>(map.skybox.face_size) * map.skybox.face_size * 4;
        map.skybox.rgba.resize(byte_count);
        in.read(reinterpret_cast<char*>(map.skybox.rgba.data()),
                static_cast<std::streamsize>(byte_count));
    }
    std::uint8_t skybox_stars = 0;
    readRaw(in, skybox_stars);
    map.skybox.stars = skybox_stars != 0;
    std::uint8_t skybox_has_sun = 0;
    readRaw(in, skybox_has_sun);
    if (skybox_has_sun != 0) {
        SkySun sun;
        readRaw(in, sun.azimuth_rad);
        readRaw(in, sun.elevation_rad);
        readRaw(in, sun.diameter_rad);
        map.skybox.sun = sun;
    }

    if (!in) throw std::runtime_error("LoadMap: read error in " + path);
    return map;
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

namespace {

// An admissible range of t (t = 0 bottom, 1 top); empty when hi < lo.
struct TaperRange {
    double lo = 0.0;
    double hi = 1.0;
};

// `range` narrowed by one side constraint `bottom_slack + t * inset_slack >= 0`, where
// bottom_slack is the point's distance inside the side at the bottom and inset_slack how fast
// that distance changes with t.
TaperRange narrowTaperRange(TaperRange range, double bottom_slack, double inset_slack) {
    if (inset_slack == 0.0) {
        if (bottom_slack < 0.0) range.hi = -1.0;
        return range;
    }
    double const t_edge = -bottom_slack / inset_slack;
    if (inset_slack > 0.0) {
        range.lo = std::max(range.lo, t_edge);
    } else {
        range.hi = std::min(range.hi, t_edge);
    }
    return range;
}

// Top z (mm) of a tapered box at local (lx, ly): the highest local height whose cross-section
// (boxSectionAt) still holds the point, or nullopt when no height in [-half_z, half_z] does.
std::optional<double> taperedBoxTopMm(StructurePrimitive const& s, double lx, double ly) {
    TaperRange range;
    range = narrowTaperRange(range, lx + s.half_x_mm, -s.top_inset_neg_x_mm);
    range = narrowTaperRange(range, s.half_x_mm - lx, -s.top_inset_pos_x_mm);
    range = narrowTaperRange(range, ly + s.half_y_mm, -s.top_inset_neg_y_mm);
    range = narrowTaperRange(range, s.half_y_mm - ly, -s.top_inset_pos_y_mm);
    if (range.hi < range.lo) return std::nullopt;
    if (range.hi >= 1.0) return s.center_z_mm + s.half_z_mm;
    return s.center_z_mm - s.half_z_mm + range.hi * 2.0 * s.half_z_mm;
}

// Top z (mm) of `s`'s surface at world (x, y), or nullopt when the point lies
// outside its horizontal footprint. Local frame per the primitive convention:
// lx along the yawed local x (an arc's radial direction), ly along local y
// (an arc's extrusion axis).
std::optional<double> structureTopMm(StructurePrimitive const& s, double x_mm, double y_mm) {
    double const cos_yaw = std::cos(s.yaw_rad);
    double const sin_yaw = std::sin(s.yaw_rad);
    double const dx = x_mm - s.center_x_mm;
    double const dy = y_mm - s.center_y_mm;
    double const lx = cos_yaw * dx + sin_yaw * dy;
    double const ly = -sin_yaw * dx + cos_yaw * dy;
    switch (s.kind) {
        case StructureKind::k_box:
            if (boxIsTapered(s)) return taperedBoxTopMm(s, lx, ly);
            if (std::abs(lx) > s.half_x_mm || std::abs(ly) > s.half_y_mm) return std::nullopt;
            return s.center_z_mm + s.half_z_mm;
        case StructureKind::k_wedge:
            // The top face slopes from -half_z at local -x to +half_z at +x.
            if (std::abs(lx) > s.half_x_mm || std::abs(ly) > s.half_y_mm || s.half_x_mm <= 0.0) {
                return std::nullopt;
            }
            return s.center_z_mm + s.half_z_mm * (lx / s.half_x_mm);
        case StructureKind::k_arc: {
            // Outer shell as a full ring: exact for a closed pipe, and for a
            // partial sweep a conservative ceiling (the spawn drops in).
            double const r_out =
                s.radius_mm + (s.arc_concave ? std::max(0.0, s.thickness_mm) : 0.0);
            if (std::abs(ly) > 0.5 * s.length_mm || std::abs(lx) > r_out) return std::nullopt;
            return s.center_z_mm + std::sqrt(r_out * r_out - lx * lx) + s.slope * ly;
        }
        case StructureKind::k_frustum: {
            double const rho = std::sqrt(dx * dx + dy * dy);
            double const top_z_mm = s.center_z_mm + s.half_z_mm;
            if (rho <= s.top_radius_mm) return top_z_mm;
            if (rho > s.radius_mm) return std::nullopt;
            double const bottom_z_mm = s.center_z_mm - s.half_z_mm;
            return bottom_z_mm +
                   (s.radius_mm - rho) / (s.radius_mm - s.top_radius_mm) * 2.0 * s.half_z_mm;
        }
        case StructureKind::k_sphere: {
            double const rho_sq = dx * dx + dy * dy;
            if (rho_sq > s.radius_mm * s.radius_mm) return std::nullopt;
            return s.center_z_mm + std::sqrt(s.radius_mm * s.radius_mm - rho_sq);
        }
        case StructureKind::k_bend: {
            double const r_out =
                s.radius_mm + (s.arc_concave ? std::max(0.0, s.thickness_mm) : 0.0);
            BendMeridian const m = bendMeridianAt(s, x_mm, y_mm);
            if (!m.in_range || std::abs(m.s_mm) > r_out) return std::nullopt;
            return s.center_z_mm + std::sqrt(r_out * r_out - m.s_mm * m.s_mm);
        }
    }
    return std::nullopt;
}

}  // namespace

MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm) {
    double const x = x_mm.numerical_value_in(mm);
    double const y = y_mm.numerical_value_in(mm);
    std::optional<ZSpanMm> band;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (zone.z_span.has_value() && pointInOrOnPlanShape(map, zone.footprint, x, y)) {
            band = zone.z_span;
            break;
        }
    }
    double ground_mm = sampleGround(map, x_mm, y_mm).height_mm.numerical_value_in(mm);
    constexpr double k_buried_tol_mm = 1.0;
    for (SolidInterval const& run : solidIntervals(map, x_mm, y_mm)) {
        if (!run.upper.has_value()) continue;
        double const top_mm = run.upper->height_mm.numerical_value_in(mm);
        bool const below_top = ground_mm < top_mm - k_buried_tol_mm;
        bool const above_bottom =
            !run.lower.has_value() || run.lower->height_mm.numerical_value_in(mm) <= ground_mm;
        if (below_top && above_bottom) {
            ground_mm = top_mm;
            break;
        }
    }
    double best_mm = ground_mm;
    std::optional<double> best_in_band;
    auto const consider = [&](double candidate_mm) {
        best_mm = std::max(best_mm, candidate_mm);
        if (band.has_value() && band->min_mm <= candidate_mm && candidate_mm <= band->max_mm) {
            best_in_band = std::max(best_in_band.value_or(candidate_mm), candidate_mm);
        }
    };
    consider(ground_mm);
    for (StructurePrimitive const& s : map.structures) {
        if (std::optional<double> const top = structureTopMm(s, x, y)) consider(*top);
    }
    return best_in_band.value_or(best_mm) * mm;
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
