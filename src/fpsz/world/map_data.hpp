#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fpsz {

// Ground height + the unit vector perpendicular to the ground at a
// sample point. Baked into the map file ahead of time so actors (ego,
// vehicles, bouncing objects) never need to search for or compute their
// nearest surface at runtime.
struct GroundSample {
    double m_height_mm = 0.0;
    double m_normal_x = 0.0;
    double m_normal_y = 0.0;
    double m_normal_z = 1.0;
};

// One heightmap layer: a regular grid of baked height + normal samples
// covering the map's full horizontal extent, row-major (y outer, x
// inner). A single heightmap can't represent multiple floors/overhangs
// (only one height per (x, y)), so a map is a *list* of layers instead;
// this PoC only ever samples layer 0.
struct MapLayer {
    std::uint32_t m_grid_width = 0;
    std::uint32_t m_grid_height = 0;
    std::vector<float> m_heights_m;      // grid_width * grid_height
    std::vector<float> m_normals_xyz_m;  // 3 floats per cell, same ordering
};

// An entire map: physical extent + one or more height layers.
struct GameMap {
    double m_width_m = 0.0;
    double m_depth_m = 0.0;
    double m_cell_size_m = 0.0;
    std::vector<MapLayer> m_layers;
};

// Loads a .fpsmap file written by SaveMap(). Throws std::runtime_error on
// any read/format error.
GameMap loadMap(const std::string& path);

// Writes a GameMap to disk in the .fpsmap binary format. Used by map
// generation tools, not by the running game.
void saveMap(const GameMap& map, const std::string& path);

// Bilinear-samples layer 0's height and normal at world (x, y), given in
// millimeters. World (0, 0) is the map's horizontal center; out-of-range
// coordinates clamp to the map edge.
GroundSample sampleGround(const GameMap& map, double x_mm, double y_mm);

}  // namespace fpsz
