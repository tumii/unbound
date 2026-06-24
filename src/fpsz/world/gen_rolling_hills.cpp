#include <cmath>
#include <cstdio>
#include <string>

#include "src/fpsz/world/map_data.hpp"

namespace {

constexpr double k_pi = 3.14159265358979323846;

// Bumps the overall hill height (and, since it's a uniform scale of the
// whole height function, the gradient too) up from the original PoC
// terrain without changing its shape.
constexpr double k_amplitude_scale = 1.5;

// All y-dependence here is via cos(y / L) terms, which have zero
// derivative at y=0 by construction. That keeps the y=0 slice (the only
// one this PoC's 2D rendering/controls ever visits) self-consistent:
// the ground normal's y-component is exactly 0 along it, so nothing ever
// pushes the player off that slice.
double heightM(double x, double y) {
    return k_amplitude_scale *
           (6.0 * std::sin(2.0 * k_pi * x / 220.0) * std::cos(2.0 * k_pi * y / 300.0) +
            3.0 * std::sin(2.0 * k_pi * x / 90.0) * std::cos(2.0 * k_pi * y / 150.0) +
            2.0 * std::cos(2.0 * k_pi * y / 400.0));
}

void heightGradient(double x, double y, double* dhdx, double* dhdy) {
    *dhdx = k_amplitude_scale * (6.0 * (2.0 * k_pi / 220.0) * std::cos(2.0 * k_pi * x / 220.0) *
                                     std::cos(2.0 * k_pi * y / 300.0) +
                                 3.0 * (2.0 * k_pi / 90.0) * std::cos(2.0 * k_pi * x / 90.0) *
                                     std::cos(2.0 * k_pi * y / 150.0));
    *dhdy = k_amplitude_scale * (-6.0 * std::sin(2.0 * k_pi * x / 220.0) * (2.0 * k_pi / 300.0) *
                                     std::sin(2.0 * k_pi * y / 300.0) -
                                 3.0 * std::sin(2.0 * k_pi * x / 90.0) * (2.0 * k_pi / 150.0) *
                                     std::sin(2.0 * k_pi * y / 150.0) -
                                 2.0 * (2.0 * k_pi / 400.0) * std::sin(2.0 * k_pi * y / 400.0));
}

}  // namespace

int main() {
    constexpr double k_width_m = 800.0;
    constexpr double k_depth_m = 800.0;
    constexpr double k_cell_size_m = 4.0;

    fpsz::MapLayer layer;
    layer.m_grid_width = static_cast<std::uint32_t>(k_width_m / k_cell_size_m) + 1;
    layer.m_grid_height = static_cast<std::uint32_t>(k_depth_m / k_cell_size_m) + 1;
    layer.m_heights_m.resize(static_cast<std::size_t>(layer.m_grid_width) * layer.m_grid_height);
    layer.m_normals_xyz_m.resize(layer.m_heights_m.size() * 3);

    for (std::uint32_t iy = 0; iy < layer.m_grid_height; ++iy) {
        const double y = -k_depth_m / 2.0 + iy * k_cell_size_m;
        for (std::uint32_t ix = 0; ix < layer.m_grid_width; ++ix) {
            const double x = -k_width_m / 2.0 + ix * k_cell_size_m;
            const std::size_t idx = static_cast<std::size_t>(iy) * layer.m_grid_width + ix;

            layer.m_heights_m[idx] = static_cast<float>(heightM(x, y));

            double dhdx = 0.0, dhdy = 0.0;
            heightGradient(x, y, &dhdx, &dhdy);
            const double nx = -dhdx, ny = -dhdy, nz = 1.0;
            const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
            layer.m_normals_xyz_m[idx * 3 + 0] = static_cast<float>(nx / len);
            layer.m_normals_xyz_m[idx * 3 + 1] = static_cast<float>(ny / len);
            layer.m_normals_xyz_m[idx * 3 + 2] = static_cast<float>(nz / len);
        }
    }

    fpsz::GameMap map;
    map.m_width_m = k_width_m;
    map.m_depth_m = k_depth_m;
    map.m_cell_size_m = k_cell_size_m;
    map.m_layers.push_back(std::move(layer));

    const std::string out_path = "maps/rolling_hills_800x800.fpsmap";
    fpsz::saveMap(map, out_path);
    std::printf("wrote %s (%u x %u grid)\n", out_path.c_str(), map.m_layers[0].m_grid_width,
                map.m_layers[0].m_grid_height);
    return 0;
}
