#include "src/unbound/physics/movement.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/suit.hpp"

namespace unbound {

namespace {

Vec3<Speed> tangentialVelocity(Vec3<Speed> const& velocity, Vec3<double> const& ground_normal) {
    return velocity - ground_normal * dot(velocity, ground_normal);
}

// Carve authority grows with speed above the reference so the turn rate
// omega = accel / speed does not collapse when fast; unchanged at or below it.
double carveSpeedScale(Speed speed) {
    double const ratio = (speed / k_ski_carve_speed_ref).numerical_value_in(mp_units::one);
    return ratio > 1.0 ? ratio * ratio : 1.0;
}

// Full leg-drive strength up to suit.skiMinSpeed(), fading
// linearly to zero by suit.runTopSpeed() -- the same two
// speeds that bound "skiing isn't worth it yet" already, reused here so
// drive phases out smoothly across that range instead of vanishing the
// instant skiing engages (a hard cliff there either stalls a slow
// uphill climb right at the threshold, or makes speed oscillate around
// it).
template <SuitEntityType Suit>
Acceleration driveAccelMagnitude(Suit const& suit, Speed speed) {
    if (speed <= suit.skiMinSpeed()) return suit.runAccel();
    if (speed >= suit.runTopSpeed()) return 0.0 * mm / (s * s);
    // Ratio of two speeds is dimensionless; keep the division typed (a
    // quantity<one>) and unwrap that once, rather than unwrapping both
    // operands to bare mm/s first.
    double const t = ((speed - suit.skiMinSpeed()) / (suit.runTopSpeed() - suit.skiMinSpeed()))
                         .numerical_value_in(mp_units::one);
    return suit.runAccel() * (1.0 - t);
}

}  // namespace

template <SuitEntityType Suit>
Vec3<Acceleration> walkDriveAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                  Vec3<double> const& ground_normal,
                                  Vec3<double> const& walk_direction) {
    if (dot(walk_direction, walk_direction) < 1e-9) return Vec3<Acceleration>{};
    Acceleration const drive = driveAccelMagnitude(suit, magnitude(velocity));
    if (drive <= 0.0 * mm / (s * s)) return Vec3<Acceleration>{};
    Vec3<double> const on_slope =
        normalized(walk_direction - ground_normal * dot(walk_direction, ground_normal));
    return on_slope * drive;
}

template <SuitEntityType Suit>
Vec3<Acceleration> groundModeAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                   Vec3<double> const& ground_normal,
                                   Vec3<double> const& walk_direction, bool suppress_stiction) {
    Vec3<Speed> const tangential = tangentialVelocity(velocity, ground_normal);
    Speed const tangential_speed = magnitude(tangential);
    bool const walking = dot(walk_direction, walk_direction) > 1e-9;

    // Standing/stiction: no direction held and already slow -- add extra
    // deceleration on top of normal friction (0 extra at the threshold,
    // increasing linearly down to v=0 -- see k_stiction_max_decel
    // in constants.hpp for why it must be additive, not a replacement).
    // Clamped so a single tick can't decelerate past zero into the
    // opposite direction, which would oscillate forever instead of
    // settling. Stiction is a contact-physics property, not a suit one
    // (see constants.hpp), so it's read globally here, not via `suit`.
    Acceleration friction_decel_magnitude = suit.groundFrictionCoeff() * tangential_speed;
    if (!walking && !suppress_stiction && tangential_speed < k_stiction_speed) {
        double const stiction_ramp =
            1.0 - (tangential_speed / k_stiction_speed).numerical_value_in(mp_units::one);
        friction_decel_magnitude += k_stiction_max_decel * stiction_ramp;
    }
    Acceleration const max_decel_this_tick = tangential_speed / k_physics_tick;
    friction_decel_magnitude = std::min(friction_decel_magnitude, max_decel_this_tick);
    return normalized(tangential) * -friction_decel_magnitude;
}

template <SuitEntityType Suit>
Vec3<Acceleration> skiOmnidirectionalAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                           Vec3<double> const& ground_normal) {
    Vec3<Speed> const tangential = tangentialVelocity(velocity, ground_normal);
    return tangential * -suit.skiFrictionCoeff();
}

template <SuitEntityType Suit>
Vec3<Acceleration> skiDirectionalAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                       Vec3<double> const& ground_normal,
                                       Vec3<double> const& ski_direction) {
    Vec3<Acceleration> const omni = skiOmnidirectionalAccel(suit, velocity, ground_normal);
    return ski_direction * dot(omni, ski_direction);
}

template <SuitEntityType Suit>
Vec3<Acceleration> skiSteerAccel(Suit const& suit, Vec3<Speed> const& velocity,
                                 Vec3<double> const& ground_normal,
                                 Vec3<double> const& steer_axis) {
    Vec3<Speed> const tangential = tangentialVelocity(velocity, ground_normal);
    Speed const tangential_speed = magnitude(tangential);
    if (tangential_speed < k_zero_velocity_threshold) return Vec3<Acceleration>{};
    Vec3<double> const vel_dir = normalized(tangential);

    // Held axis dropped into the ground plane; degenerate (no carve) if it's
    // parallel to the surface normal.
    Vec3<double> const axis_on_slope = steer_axis - ground_normal * dot(steer_axis, ground_normal);
    if (dot(axis_on_slope, axis_on_slope) < 1e-9) return Vec3<Acceleration>{};
    Vec3<double> const axis_dir = normalized(axis_on_slope);

    // Component of the axis perpendicular to the current velocity: points from
    // the velocity toward the axis, with magnitude sin(angle). Zero both when
    // aligned and when exactly opposed -- see skiSteerAccel's doc comment.
    Vec3<double> const perpendicular = axis_dir - vel_dir * dot(axis_dir, vel_dir);
    return perpendicular * (suit.skiSteerAccel() * carveSpeedScale(tangential_speed));
}

template <SuitEntityType Suit>
Vec3<Speed> jumpImpulse(Suit const& suit, Vec3<Speed> const& velocity,
                        Vec3<double> const& ground_normal,
                        Vec3<double> const& horizontal_direction) {
    Vec3<Speed> impulse = ground_normal * suit.jumpImpulse();
    if (dot(horizontal_direction, horizontal_direction) > 1e-9) {
        Vec3<double> const direction = normalized(horizontal_direction);
        Speed const along_direction = dot(velocity, direction);
        Speed const cap = suit.runTopSpeed();
        Speed const boost = suit.jumpDirectionalBoost();
        Speed const top_up = std::clamp(cap - along_direction, 0.0 * m / s, boost);
        impulse = impulse + direction * top_up;
    }
    return impulse;
}

template Vec3<Acceleration> walkDriveAccel<LightSuit>(LightSuit const&, Vec3<Speed> const&,
                                                      Vec3<double> const&, Vec3<double> const&);
template Vec3<Acceleration> walkDriveAccel<MediumSuit>(MediumSuit const&, Vec3<Speed> const&,
                                                       Vec3<double> const&, Vec3<double> const&);
template Vec3<Acceleration> walkDriveAccel<HeavySuit>(HeavySuit const&, Vec3<Speed> const&,
                                                      Vec3<double> const&, Vec3<double> const&);

template Vec3<Acceleration> groundModeAccel<LightSuit>(LightSuit const&, Vec3<Speed> const&,
                                                       Vec3<double> const&, Vec3<double> const&,
                                                       bool);
template Vec3<Acceleration> groundModeAccel<MediumSuit>(MediumSuit const&, Vec3<Speed> const&,
                                                        Vec3<double> const&, Vec3<double> const&,
                                                        bool);
template Vec3<Acceleration> groundModeAccel<HeavySuit>(HeavySuit const&, Vec3<Speed> const&,
                                                       Vec3<double> const&, Vec3<double> const&,
                                                       bool);

template Vec3<Acceleration> skiOmnidirectionalAccel<LightSuit>(LightSuit const&, Vec3<Speed> const&,
                                                               Vec3<double> const&);
template Vec3<Acceleration> skiOmnidirectionalAccel<MediumSuit>(MediumSuit const&,
                                                                Vec3<Speed> const&,
                                                                Vec3<double> const&);
template Vec3<Acceleration> skiOmnidirectionalAccel<HeavySuit>(HeavySuit const&, Vec3<Speed> const&,
                                                               Vec3<double> const&);

template Vec3<Acceleration> skiDirectionalAccel<LightSuit>(LightSuit const&, Vec3<Speed> const&,
                                                           Vec3<double> const&,
                                                           Vec3<double> const&);
template Vec3<Acceleration> skiDirectionalAccel<MediumSuit>(MediumSuit const&, Vec3<Speed> const&,
                                                            Vec3<double> const&,
                                                            Vec3<double> const&);
template Vec3<Acceleration> skiDirectionalAccel<HeavySuit>(HeavySuit const&, Vec3<Speed> const&,
                                                           Vec3<double> const&,
                                                           Vec3<double> const&);

template Vec3<Acceleration> skiSteerAccel<LightSuit>(LightSuit const&, Vec3<Speed> const&,
                                                     Vec3<double> const&, Vec3<double> const&);
template Vec3<Acceleration> skiSteerAccel<MediumSuit>(MediumSuit const&, Vec3<Speed> const&,
                                                      Vec3<double> const&, Vec3<double> const&);
template Vec3<Acceleration> skiSteerAccel<HeavySuit>(HeavySuit const&, Vec3<Speed> const&,
                                                     Vec3<double> const&, Vec3<double> const&);

template Vec3<Speed> jumpImpulse<LightSuit>(LightSuit const&, Vec3<Speed> const&,
                                            Vec3<double> const&, Vec3<double> const&);
template Vec3<Speed> jumpImpulse<MediumSuit>(MediumSuit const&, Vec3<Speed> const&,
                                             Vec3<double> const&, Vec3<double> const&);
template Vec3<Speed> jumpImpulse<HeavySuit>(HeavySuit const&, Vec3<Speed> const&,
                                            Vec3<double> const&, Vec3<double> const&);

}  // namespace unbound
