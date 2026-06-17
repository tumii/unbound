#pragma once

namespace fpsz {

// The ground height and surface directions at a single world x. This is
// the seam a real map would plug into: a baked-in per-map lookup of
// ground height + the vector perpendicular to the ground at any point.
// For this PoC the "map" is a single hardcoded half-pipe curve, mocking
// that future lookup so slope-aware friction and perpendicular jumping
// can be exercised without real map data.
struct GroundSample {
    double height_mm = 0.0;
    double normal_x = 0.0;   // unit vector perpendicular to the ground, pointing up/out
    double normal_z = 1.0;
    double tangent_x = 1.0;  // unit vector along the ground surface
    double tangent_z = 0.0;
};

GroundSample SampleGround(double x_mm);

}  // namespace fpsz
