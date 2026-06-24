#pragma once

#include <cmath>
#include <cstdint>

namespace fpsz {

// Game state is stored as integer millimeters / millimeters-per-second,
// per the project's determinism rule: state is always rounded to this
// resolution at tick boundaries.
using Millimeters = std::int64_t;
using MillimetersPerSecond = std::int64_t;

// x, y = horizontal plane, z = vertical ("up") axis. Physics is fully 3D;
// the 2D PoC plays a single planar slice through it at a time (see
// Slice below), so x and y both move, constrained to that plane.
struct Vec3i {
    Millimeters m_x = 0;
    Millimeters m_y = 0;
    Millimeters m_z = 0;
};

struct Vec3iVel {
    MillimetersPerSecond m_x = 0;
    MillimetersPerSecond m_y = 0;
    MillimetersPerSecond m_z = 0;
};

// Double-precision 3-vector for intermediate physics math and debug/
// visualization data (force/acceleration breakdowns, normals) that isn't
// part of the authoritative fixed-point state.
struct Vec3d {
    double m_x = 0.0;
    double m_y = 0.0;
    double m_z = 0.0;
};

inline Vec3d operator+(const Vec3d& a, const Vec3d& b) {
    return {a.m_x + b.m_x, a.m_y + b.m_y, a.m_z + b.m_z};
}
inline Vec3d operator-(const Vec3d& a, const Vec3d& b) {
    return {a.m_x - b.m_x, a.m_y - b.m_y, a.m_z - b.m_z};
}
inline Vec3d operator*(const Vec3d& a, double s) { return {a.m_x * s, a.m_y * s, a.m_z * s}; }
inline double dot(const Vec3d& a, const Vec3d& b) {
    return a.m_x * b.m_x + a.m_y * b.m_y + a.m_z * b.m_z;
}

// Unit vector along a, or the zero vector if a is too close to zero to
// normalize meaningfully (avoids NaN from dividing by ~0).
inline Vec3d normalized(const Vec3d& a) {
    const double len = std::sqrt(dot(a, a));
    return len > 1e-9 ? a * (1.0 / len) : Vec3d{};
}

// The playable 2D cut through the (genuinely 3D) map: a line through
// world (x,y) defined by an origin and a unit direction (z must be 0 on
// both). "Left/right" input moves along `direction`; physics also uses
// this to *constrain* the player to the line every tick (see step()) --
// without that, slope/normal effects from the real 3D terrain (which
// generally isn't symmetric about an arbitrarily chosen line) would
// drift the player off it, and the 2D renderer -- which only ever draws
// the ground along the ideal line -- would silently go out of sync with
// where the player actually is.
struct Slice {
    Vec3d m_origin{0.0, 0.0, 0.0};
    Vec3d m_direction{1.0, 0.0, 0.0};
};

}  // namespace fpsz
