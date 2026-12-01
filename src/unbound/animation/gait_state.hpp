/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The plain data of a per-agent gait: presentation memory a renderer keeps, never state, never on
// the wire. The functions that read and advance it are in animation/gait.hpp.
namespace unbound {

/// \brief A foot of the gait; indexes `GaitState::feet`.
enum class GaitFoot : U8 { k_left, k_right };

/// \brief One foot's gait memory, in the heading frame, before `scaledFootStep`.
///   `right` and `forward`: the foot's offset from its rest place, planted or swinging;
///   `lift_off_right` and `lift_off_forward`: that offset at lift-off.
///   `held`: a plant holds this foot down until it runs out of reach. `swing_elapsed_ns` and
///   `swing_total_ns`: the running swing's clock, real numbers so that a swing's share of its time
///   stays exact, and `swing_cadence` the cadence that clock last ran at. `swing_peak_share`: the
///   share of the swing lift this swing reaches, set at lift-off. `pitch`: the foot's current
///   pitch, radians, which `advanceGait` moves at a bounded rate.
struct FootGait {
    bool planted = true;
    bool held = false;
    Length right{};
    Length forward{};
    Length lift_off_right{};
    Length lift_off_forward{};
    double swing_elapsed_ns = 0.0;
    double swing_total_ns = 0.0;
    double swing_cadence = 0.0;
    double swing_peak_share = 1.0;
    double pitch = 0.0;
};

/// \brief One agent's gait memory. Presentation only; never state, never on the wire. At most one
///   foot is held.
///   `phase`: the right foot's cycle position in [0, 1) (0 its landing); the left is half a cycle
///   later. `velocity_mm_s`: the lagged horizontal velocity, world axes, z 0. `speed_mm_s`: the
///   lagged horizontal speed. `plant_armed`: a plant may fire. `plant_foot`, `plant_landing_*`:
///   the foot a running plant lands and where. `plant_active`: such a landing is under way; a plant
///   that holds a foot already down never sets it. `plant_flight`: a held foot has left and the
///   flight it started has not yet been cut short.
struct GaitState {
    double phase = 0.0;
    Vec3<double> velocity_mm_s{};
    double speed_mm_s = 0.0;
    bool plant_armed = true;
    bool plant_active = false;
    bool plant_flight = false;
    GaitFoot plant_foot = GaitFoot::k_left;
    Length plant_landing_right{};
    Length plant_landing_forward{};
    std::array<FootGait, 2> feet{};
};

/// \brief What the gait reads of an agent in one frame. `velocity_mm_s` world axes, z ignored;
///   `heading_right`, `heading_forward` unit horizontal; `on_foot`: grounded and not skiing;
///   `view_elevation` radians, positive up.
struct GaitSample {
    Vec3<double> velocity_mm_s{};
    Vec3<double> heading_right{};
    Vec3<double> heading_forward{};
    bool on_foot = false;
    double view_elevation = 0.0;
};

}  // namespace unbound
