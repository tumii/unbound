#include "src/fpsz/world/map_data.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace fpsz {

namespace {

// .fpsmap binary layout (little-endian, native float/double widths):
//   char[8]   magic "FPSZMAP1" (v1) or "FPSZMAP2" (v2)
//   double    width_m
//   double    depth_m
//   double    cell_size_m
//   uint32    layer_count
//   per layer:
//     uint32  grid_width
//     uint32  grid_height
//     grid_width*grid_height cells, row-major (y outer, x inner), each:
//       float height_m, float normal_x, float normal_y, float normal_z
//   -- v2 only, trailing structure section --
//   uint32    structure_count
//   per structure:
//     uint8   kind
//     10x double  center_x/y/z, yaw, half_x/y/z, radius, sweep, length (all mm)
//     uint8   arc_concave
// A v1 file loads with zero structures. No endianness/architecture
// portability is attempted; this is a local dev asset, not a distributed
// format.
constexpr char k_magic_v1[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '1'};
constexpr char k_magic_v2[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '2'};

template <typename T>
void writeRaw(std::ofstream& out, T const& value) {
    out.write(reinterpret_cast<char const*>(&value), sizeof(T));
}

template <typename T>
void readRaw(std::ifstream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
}

// Clamping bilinear-weight lookup for one grid axis.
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

double lerp(double a, double b, double t) { return a + (b - a) * t; }

}  // namespace

void saveMap(GameMap const& map, std::string const& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("SaveMap: cannot open " + path);

    out.write(k_magic_v2, sizeof(k_magic_v2));
    writeRaw(out, map.width_m);
    writeRaw(out, map.depth_m);
    writeRaw(out, map.cell_size_m);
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
    }
    if (!out) throw std::runtime_error("SaveMap: write error for " + path);
}

GameMap loadMap(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("LoadMap: cannot open " + path);

    char magic[8];
    in.read(magic, sizeof(magic));
    bool const is_v2 = std::memcmp(magic, k_magic_v2, sizeof(k_magic_v2)) == 0;
    bool const is_v1 = std::memcmp(magic, k_magic_v1, sizeof(k_magic_v1)) == 0;
    if (!is_v1 && !is_v2) {
        throw std::runtime_error("LoadMap: bad magic in " + path);
    }

    GameMap map;
    readRaw(in, map.width_m);
    readRaw(in, map.depth_m);
    readRaw(in, map.cell_size_m);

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
    }

    // v1 files predate the structure section: they carry none.
    if (is_v2) {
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
        }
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

    double const height_m = lerp(lerp(layer.heights_m[i00], layer.heights_m[i10], fx),
                                 lerp(layer.heights_m[i01], layer.heights_m[i11], fx), fy);

    double normal[3];
    for (int c = 0; c < 3; ++c) {
        double const n00 = layer.normals_xyz_m[i00 * 3 + c];
        double const n10 = layer.normals_xyz_m[i10 * 3 + c];
        double const n01 = layer.normals_xyz_m[i01 * 3 + c];
        double const n11 = layer.normals_xyz_m[i11 * 3 + c];
        normal[c] = lerp(lerp(n00, n10, fx), lerp(n01, n11, fx), fy);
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

}  // namespace fpsz
