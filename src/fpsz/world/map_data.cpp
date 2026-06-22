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
constexpr char kMagic[8] = {'F', 'P', 'S', 'Z', 'M', 'A', 'P', '1'};

template <typename T>
void WriteRaw(std::ofstream& out, const T& value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T>
void ReadRaw(std::ifstream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
}

// Clamping bilinear-weight lookup for one grid axis.
void GridAxis(double world_mm, double cell_size_m, std::uint32_t grid_count, int* i0, int* i1,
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

double Lerp(double a, double b, double t) { return a + (b - a) * t; }

}  // namespace

void SaveMap(const GameMap& map, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("SaveMap: cannot open " + path);

    out.write(kMagic, sizeof(kMagic));
    WriteRaw(out, map.width_m);
    WriteRaw(out, map.depth_m);
    WriteRaw(out, map.cell_size_m);
    WriteRaw(out, static_cast<std::uint32_t>(map.layers.size()));

    for (const MapLayer& layer : map.layers) {
        WriteRaw(out, layer.grid_width);
        WriteRaw(out, layer.grid_height);
        const std::size_t cell_count =
            static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
        for (std::size_t i = 0; i < cell_count; ++i) {
            WriteRaw(out, layer.heights_m[i]);
            WriteRaw(out, layer.normals_xyz_m[i * 3 + 0]);
            WriteRaw(out, layer.normals_xyz_m[i * 3 + 1]);
            WriteRaw(out, layer.normals_xyz_m[i * 3 + 2]);
        }
    }
    if (!out) throw std::runtime_error("SaveMap: write error for " + path);
}

GameMap LoadMap(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("LoadMap: cannot open " + path);

    char magic[8];
    in.read(magic, sizeof(magic));
    if (std::memcmp(magic, kMagic, sizeof(kMagic)) != 0) {
        throw std::runtime_error("LoadMap: bad magic in " + path);
    }

    GameMap map;
    ReadRaw(in, map.width_m);
    ReadRaw(in, map.depth_m);
    ReadRaw(in, map.cell_size_m);

    std::uint32_t layer_count = 0;
    ReadRaw(in, layer_count);
    map.layers.resize(layer_count);

    for (MapLayer& layer : map.layers) {
        ReadRaw(in, layer.grid_width);
        ReadRaw(in, layer.grid_height);
        const std::size_t cell_count =
            static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
        layer.heights_m.resize(cell_count);
        layer.normals_xyz_m.resize(cell_count * 3);
        for (std::size_t i = 0; i < cell_count; ++i) {
            ReadRaw(in, layer.heights_m[i]);
            ReadRaw(in, layer.normals_xyz_m[i * 3 + 0]);
            ReadRaw(in, layer.normals_xyz_m[i * 3 + 1]);
            ReadRaw(in, layer.normals_xyz_m[i * 3 + 2]);
        }
    }
    if (!in) throw std::runtime_error("LoadMap: read error in " + path);
    return map;
}

GroundSample SampleGround(const GameMap& map, double x_mm, double y_mm) {
    const MapLayer& layer = map.layers.at(0);

    // Map grids are centered on world (0, 0): grid index 0 sits at
    // -width/2 (or -depth/2), not at world 0.
    const double x_grid_mm = x_mm + map.width_m * 1000.0 / 2.0;
    const double y_grid_mm = y_mm + map.depth_m * 1000.0 / 2.0;

    int ix0 = 0, ix1 = 0, iy0 = 0, iy1 = 0;
    double fx = 0.0, fy = 0.0;
    GridAxis(x_grid_mm, map.cell_size_m, layer.grid_width, &ix0, &ix1, &fx);
    GridAxis(y_grid_mm, map.cell_size_m, layer.grid_height, &iy0, &iy1, &fy);

    const auto cell_index = [&](int ix, int iy) -> std::size_t {
        return static_cast<std::size_t>(iy) * layer.grid_width + static_cast<std::size_t>(ix);
    };
    const std::size_t i00 = cell_index(ix0, iy0);
    const std::size_t i10 = cell_index(ix1, iy0);
    const std::size_t i01 = cell_index(ix0, iy1);
    const std::size_t i11 = cell_index(ix1, iy1);

    const double height_m =
        Lerp(Lerp(layer.heights_m[i00], layer.heights_m[i10], fx),
             Lerp(layer.heights_m[i01], layer.heights_m[i11], fx), fy);

    double normal[3];
    for (int c = 0; c < 3; ++c) {
        const double n00 = layer.normals_xyz_m[i00 * 3 + c];
        const double n10 = layer.normals_xyz_m[i10 * 3 + c];
        const double n01 = layer.normals_xyz_m[i01 * 3 + c];
        const double n11 = layer.normals_xyz_m[i11 * 3 + c];
        normal[c] = Lerp(Lerp(n00, n10, fx), Lerp(n01, n11, fx), fy);
    }
    const double len = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] +
                                  normal[2] * normal[2]);

    GroundSample sample;
    sample.height_mm = height_m * 1000.0;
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
