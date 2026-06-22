#include "src/fpsz/world/map_data.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace {

constexpr double kPi = 3.14159265358979323846;

// Bumps the overall hill height (and, since it's a uniform scale of the
// whole height function, the gradient too) up from the original PoC
// terrain without changing its shape.
constexpr double kAmplitudeScale = 1.5;

// All y-dependence here is via cos(y / L) terms, which have zero
// derivative at y=0 by construction. That keeps the y=0 slice (the only
// one this PoC's 2D rendering/controls ever visits) self-consistent:
// the ground normal's y-component is exactly 0 along it, so nothing ever
// pushes the player off that slice.
double HeightM(double x, double y) {
    return kAmplitudeScale * (6.0 * std::sin(2.0 * kPi * x / 220.0) * std::cos(2.0 * kPi * y / 300.0) +
                              3.0 * std::sin(2.0 * kPi * x / 90.0) * std::cos(2.0 * kPi * y / 150.0) +
                              2.0 * std::cos(2.0 * kPi * y / 400.0));
}

void HeightGradient(double x, double y, double* dhdx, double* dhdy) {
    *dhdx = kAmplitudeScale *
            (6.0 * (2.0 * kPi / 220.0) * std::cos(2.0 * kPi * x / 220.0) *
                 std::cos(2.0 * kPi * y / 300.0) +
             3.0 * (2.0 * kPi / 90.0) * std::cos(2.0 * kPi * x / 90.0) *
                 std::cos(2.0 * kPi * y / 150.0));
    *dhdy = kAmplitudeScale *
            (-6.0 * std::sin(2.0 * kPi * x / 220.0) * (2.0 * kPi / 300.0) *
                 std::sin(2.0 * kPi * y / 300.0) -
             3.0 * std::sin(2.0 * kPi * x / 90.0) * (2.0 * kPi / 150.0) *
                 std::sin(2.0 * kPi * y / 150.0) -
             2.0 * (2.0 * kPi / 400.0) * std::sin(2.0 * kPi * y / 400.0));
}

}  // namespace

int main() {
    constexpr double kWidthM = 800.0;
    constexpr double kDepthM = 800.0;
    constexpr double kCellSizeM = 4.0;

    fpsz::MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(kWidthM / kCellSizeM) + 1;
    layer.grid_height = static_cast<std::uint32_t>(kDepthM / kCellSizeM) + 1;
    layer.heights_m.resize(static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);

    for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
        const double y = -kDepthM / 2.0 + iy * kCellSizeM;
        for (std::uint32_t ix = 0; ix < layer.grid_width; ++ix) {
            const double x = -kWidthM / 2.0 + ix * kCellSizeM;
            const std::size_t idx = static_cast<std::size_t>(iy) * layer.grid_width + ix;

            layer.heights_m[idx] = static_cast<float>(HeightM(x, y));

            double dhdx = 0.0, dhdy = 0.0;
            HeightGradient(x, y, &dhdx, &dhdy);
            const double nx = -dhdx, ny = -dhdy, nz = 1.0;
            const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(nx / len);
            layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(ny / len);
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(nz / len);
        }
    }

    fpsz::GameMap map;
    map.width_m = kWidthM;
    map.depth_m = kDepthM;
    map.cell_size_m = kCellSizeM;
    map.layers.push_back(std::move(layer));

    const std::string out_path = "maps/rolling_hills_800x800.fpsmap";
    fpsz::SaveMap(map, out_path);
    std::printf("wrote %s (%u x %u grid)\n", out_path.c_str(), map.layers[0].grid_width,
                map.layers[0].grid_height);
    return 0;
}
