/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

namespace unbound {
inline namespace common {

/// \brief One pellet's aim offset, as mixes of the fire direction's right/up basis (one row of a
///   pellet pattern such as `k_shotgun_pattern` or `weapon::k_shockwave_pattern`) -- baked as
///   `tan`-like fractions rather than an angle, so pellet spawning stays trig-free.
struct ShotgunPelletMix {
    double right_mix = 0.0;
    double up_mix = 0.0;
};

}  // namespace common
}  // namespace unbound
