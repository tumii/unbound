#include "src/fpsz/world/map_data.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace fpsz {

namespace {

// .fpsmap binary layout (little-endian, native float/double widths):
//   char[8]   magic "FPSZMAP1"
//   double    width_m
//   double    depth_m
//   double    cell_size_m
//   uint32    layer_count
//   per layer:
//     uint32  grid_width
//     uint32  grid_height
//     grid_width*grid_height cells, row-major (y outer, x inner), each:
//       float height_m, float normal_x, float normal_y, float normal_z
// No endianness/architecture portability is attempted; this is a local
// dev asset, not a distributed format.
constexpr char k_magic[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '1'};

template <typename T>
void writeRaw(std::ofstream& out, const T& value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T>
void readRaw(std::ifstream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
}

// Clamping bilinear-weight lookup for one grid axis.
void gridAxis(double world_mm, double cell_size_m, std::uint32_t grid_count, int* i0, int* i1,
              double* frac) {
    const double cell_size_mm = cell_size_m * 1000.0;
    double cell_pos = grid_count > 0 ? world_mm / cell_size_mm : 0.0;
    if (cell_pos < 0.0) cell_pos = 0.0;
    const double max_pos = static_cast<double>(grid_count > 0 ? grid_count - 1 : 0);
    if (cell_pos > max_pos) cell_pos = max_pos;

    *i0 = static_cast<int>(cell_pos);
    *i1 = (*i0 + 1 <= static_cast<int>(max_pos)) ? *i0 + 1 : *i0;
    *frac = cell_pos - static_cast<double>(*i0);
}

double lerp(double a, double b, double t) { return a + (b - a) * t; }

}  // namespace

void saveMap(const GameMap& map, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("SaveMap: cannot open " + path);

    out.write(k_magic, sizeof(k_magic));
    writeRaw(out, map.m_width_m);
    writeRaw(out, map.m_depth_m);
    writeRaw(out, map.m_cell_size_m);
    writeRaw(out, static_cast<std::uint32_t>(map.m_layers.size()));

    for (const MapLayer& layer : map.m_layers) {
        writeRaw(out, layer.m_grid_width);
        writeRaw(out, layer.m_grid_height);
        const std::size_t cell_count =
            static_cast<std::size_t>(layer.m_grid_width) * layer.m_grid_height;
        for (std::size_t i = 0; i < cell_count; ++i) {
            writeRaw(out, layer.m_heights_m[i]);
            writeRaw(out, layer.m_normals_xyz_m[i * 3 + 0]);
            writeRaw(out, layer.m_normals_xyz_m[i * 3 + 1]);
            writeRaw(out, layer.m_normals_xyz_m[i * 3 + 2]);
        }
    }
    if (!out) throw std::runtime_error("SaveMap: write error for " + path);
}

GameMap loadMap(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("LoadMap: cannot open " + path);

    char magic[8];
    in.read(magic, sizeof(magic));
    if (std::memcmp(magic, k_magic, sizeof(k_magic)) != 0) {
        throw std::runtime_error("LoadMap: bad magic in " + path);
    }

    GameMap map;
    readRaw(in, map.m_width_m);
    readRaw(in, map.m_depth_m);
    readRaw(in, map.m_cell_size_m);

    std::uint32_t layer_count = 0;
    readRaw(in, layer_count);
    map.m_layers.resize(layer_count);

    for (MapLayer& layer : map.m_layers) {
        readRaw(in, layer.m_grid_width);
        readRaw(in, layer.m_grid_height);
        const std::size_t cell_count =
            static_cast<std::size_t>(layer.m_grid_width) * layer.m_grid_height;
        layer.m_heights_m.resize(cell_count);
        layer.m_normals_xyz_m.resize(cell_count * 3);
        for (std::size_t i = 0; i < cell_count; ++i) {
            readRaw(in, layer.m_heights_m[i]);
            readRaw(in, layer.m_normals_xyz_m[i * 3 + 0]);
            readRaw(in, layer.m_normals_xyz_m[i * 3 + 1]);
            readRaw(in, layer.m_normals_xyz_m[i * 3 + 2]);
        }
    }
    if (!in) throw std::runtime_error("LoadMap: read error in " + path);
    return map;
}

GroundSample sampleGround(const GameMap& map, double x_mm, double y_mm) {
    const MapLayer& layer = map.m_layers.at(0);

    // Map grids are centered on world (0, 0): grid index 0 sits at
    // -width/2 (or -depth/2), not at world 0.
    const double x_grid_mm = x_mm + map.m_width_m * 1000.0 / 2.0;
    const double y_grid_mm = y_mm + map.m_depth_m * 1000.0 / 2.0;

    int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
    double fx = 0.0, fy = 0.0;
    gridAxis(x_grid_mm, map.m_cell_size_m, layer.m_grid_width, &ix0, &ix1, &fx);
    gridAxis(y_grid_mm, map.m_cell_size_m, layer.m_grid_height, &iy0, &iy1, &fy);

    const auto cell_index = [&](int ix, int iy) -> std::size_t {
        return static_cast<std::size_t>(iy) * layer.m_grid_width + static_cast<std::size_t>(ix);
    };
    const std::size_t i00 = cell_index(ix0, iy0);
    const std::size_t i10 = cell_index(ix1, iy0);
    const std::size_t i01 = cell_index(ix0, iy1);
    const std::size_t i11 = cell_index(ix1, iy1);

    const double height_m = lerp(lerp(layer.m_heights_m[i00], layer.m_heights_m[i10], fx),
                                 lerp(layer.m_heights_m[i01], layer.m_heights_m[i11], fx), fy);

    double normal[3];
    for (int c = 0; c < 3; ++c) {
        const double n00 = layer.m_normals_xyz_m[i00 * 3 + c];
        const double n10 = layer.m_normals_xyz_m[i10 * 3 + c];
        const double n01 = layer.m_normals_xyz_m[i01 * 3 + c];
        const double n11 = layer.m_normals_xyz_m[i11 * 3 + c];
        normal[c] = lerp(lerp(n00, n10, fx), lerp(n01, n11, fx), fy);
    }
    const double len =
        std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);

    GroundSample sample;
    sample.m_height_mm = height_m * 1000.0;
    if (len > 1e-9) {
        sample.m_normal_x = normal[0] / len;
        sample.m_normal_y = normal[1] / len;
        sample.m_normal_z = normal[2] / len;
    } else {
        sample.m_normal_z = 1.0;
    }
    return sample;
}

}  // namespace fpsz
