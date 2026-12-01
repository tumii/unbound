/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/viewer_stage.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound {

namespace {

constexpr double k_two_pi = 2.0 * std::numbers::pi;
constexpr double k_broad_amplitude_mm = 600.0;
constexpr double k_broad_wavelength_x_mm = 80000.0;
constexpr double k_broad_wavelength_y_mm = 64000.0;
constexpr double k_diagonal_amplitude_mm = 200.0;
constexpr double k_diagonal_wavelength_mm = 37000.0;
constexpr LayerRgba k_no_line{0.0f, 0.0f, 0.0f, 0.0f};

/// \brief Writes the unit normal of the stage ground at (`x_mm`, `y_mm`), from the analytic
///   gradient of `stageGroundHeightMm`, to `out_xyz[0..2]`.
void stageGroundNormal(double x_mm, double y_mm, float* out_xyz) {
    double const kx = k_two_pi / k_broad_wavelength_x_mm;
    double const ky = k_two_pi / k_broad_wavelength_y_mm;
    double const kd = k_two_pi / k_diagonal_wavelength_mm;
    double const diagonal_slope = -k_diagonal_amplitude_mm * kd * std::sin(kd * (x_mm + y_mm));
    double const dh_dx =
        -k_broad_amplitude_mm * kx * std::sin(kx * x_mm) * std::cos(ky * y_mm) + diagonal_slope;
    double const dh_dy =
        -k_broad_amplitude_mm * ky * std::cos(kx * x_mm) * std::sin(ky * y_mm) + diagonal_slope;
    double const length = std::sqrt(dh_dx * dh_dx + dh_dy * dh_dy + 1.0);
    out_xyz[0] = static_cast<float>(-dh_dx / length);
    out_xyz[1] = static_cast<float>(-dh_dy / length);
    out_xyz[2] = static_cast<float>(1.0 / length);
}

}  // namespace

/// \brief The hill formula of the header.
double stageGroundHeightMm(double x_mm, double y_mm) {
    double const broad = std::cos(k_two_pi * x_mm / k_broad_wavelength_x_mm) *
                             std::cos(k_two_pi * y_mm / k_broad_wavelength_y_mm) -
                         1.0;
    double const diagonal = std::cos(k_two_pi * (x_mm + y_mm) / k_diagonal_wavelength_mm) - 1.0;
    return k_broad_amplitude_mm * broad + k_diagonal_amplitude_mm * diagonal;
}

/// \brief Builds the stage described in the header.
GameMap viewerStageMap() {
    GameMap map;
    map.cell_size_m = k_stage_cell_m;
    map.width_m = k_stage_extent_m;
    map.depth_m = k_stage_extent_m;
    auto const points =
        static_cast<std::uint32_t>(std::lround(k_stage_extent_m / k_stage_cell_m)) + 1;
    MapLayer layer;
    layer.grid_width = points;
    layer.grid_height = points;
    std::size_t const cells = static_cast<std::size_t>(points) * points;
    layer.heights_m.resize(cells);
    layer.normals_xyz_m.resize(cells * 3);
    double const half_extent_mm = k_stage_extent_m * 500.0;
    double const cell_mm = k_stage_cell_m * 1000.0;
    for (std::uint32_t iy = 0; iy < points; ++iy) {
        for (std::uint32_t ix = 0; ix < points; ++ix) {
            double const x_mm = -half_extent_mm + static_cast<double>(ix) * cell_mm;
            double const y_mm = -half_extent_mm + static_cast<double>(iy) * cell_mm;
            std::size_t const index = static_cast<std::size_t>(iy) * points + ix;
            layer.heights_m[index] = static_cast<float>(stageGroundHeightMm(x_mm, y_mm) / 1000.0);
            stageGroundNormal(x_mm, y_mm, &layer.normals_xyz_m[index * 3]);
        }
    }
    layer.style = LayerStyle{k_stage_ground_color, k_no_line, k_no_line};
    map.layers.push_back(std::move(layer));

    double const pillar_radius_mm =
        k_stage_pillar_radius_share *
        suit::describe(suit::SuitType::k_heavy).radius.numerical_value_in(mm);
    StructurePrimitive pillar;
    pillar.kind = StructureKind::k_frustum;
    pillar.half_z_mm = (k_stage_pillar_height_mm + k_stage_pillar_sink_mm) / 2.0;
    pillar.center_z_mm = k_stage_pillar_height_mm - pillar.half_z_mm;
    pillar.radius_mm = pillar_radius_mm;
    pillar.top_radius_mm = pillar_radius_mm;
    pillar.style = StructureStyle{k_stage_pillar_color, k_no_line, k_no_line};
    map.structures.push_back(pillar);

    map.sky_color = k_stage_sky_color;
    buildRegionIndex(&map);
    return map;
}

}  // namespace unbound
