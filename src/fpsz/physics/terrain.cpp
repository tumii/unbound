#include "src/fpsz/physics/terrain.hpp"

#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {

GroundSample SampleGround(double x_mm) {
    // Parabolic half-pipe cross-section: height = curvature * x^2, so the
    // floor rises into walls on either side of the x=0 centerline.
    const double slope = 2.0 * kHalfPipeCurvature * x_mm;  // dheight/dx
    const double len = std::sqrt(1.0 + slope * slope);

    GroundSample sample;
    sample.height_mm = kHalfPipeCurvature * x_mm * x_mm;
    sample.tangent_x = 1.0 / len;
    sample.tangent_z = slope / len;
    sample.normal_x = -slope / len;
    sample.normal_z = 1.0 / len;
    return sample;
}

}  // namespace fpsz
