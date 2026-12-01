/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>

namespace unbound {

// Game state is stored as integer millimeters / millimeters-per-second,
// per the project's determinism rule: state is always rounded to this
// resolution at tick boundaries.
using Millimeters = std::int64_t;
using MillimetersPerSecond = std::int64_t;

/// Authoritative fixed-point position: x,y span the horizontal plane, z is
/// vertical ("up"). Physics is fully 3D; the 2D PoC plays a single planar
/// slice through it at a time (see Slice below), so x and y both move,
/// constrained to that plane.
struct Vec3i {
    Millimeters x = 0;
    Millimeters y = 0;
    Millimeters z = 0;
};

/// Authoritative fixed-point velocity, same axis convention as Vec3i.
struct Vec3iVel {
    MillimetersPerSecond x = 0;
    MillimetersPerSecond y = 0;
    MillimetersPerSecond z = 0;
};

/// Double-precision 3-vector for intermediate physics math and debug or
/// visualization data (force/acceleration breakdowns, normals) that is not
/// part of the authoritative fixed-point state.
struct Vec3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline Vec3d operator+(Vec3d const& a, Vec3d const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3d operator-(Vec3d const& a, Vec3d const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3d operator*(Vec3d const& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(Vec3d const& a, Vec3d const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/// Unit vector along a, or the zero vector when a is too close to zero to
/// normalize meaningfully (avoids NaN from dividing by ~0).
inline Vec3d normalized(Vec3d const& a) {
    double const len = std::sqrt(dot(a, a));
    return len > 1e-9 ? a * (1.0 / len) : Vec3d{};
}

/// The playable 2D cut through the (genuinely 3D) map: a line through world
/// (x,y) defined by an origin and a unit direction. Strafing input moves
/// along direction; physics re-constrains the player to the line every tick,
/// since slope and normal effects from the asymmetric 3D terrain would
/// otherwise drift the player off the ideal line the 2D renderer draws along.
/// \todo ISSUE 26-09-30-08 Slice and circle clamp edge cases
struct Slice {
    Vec3d origin{0.0, 0.0, 0.0};
    Vec3d direction{1.0, 0.0, 0.0};
};

}  // namespace unbound
