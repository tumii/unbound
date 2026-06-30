#include "src/fpsz/physics/movement.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {

namespace {

Vec3<Speed> tangentialVelocity(Vec3<Speed> const& velocity, Vec3<double> const& ground_normal) {
    return velocity - ground_normal * dot(velocity, ground_normal);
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
    if (speed <= suit.skiMinSpeed()) return suit.runAccelMmPerSecond2();
    if (speed >= suit.runTopSpeed()) return 0.0 * mm / (s * s);
    // Ratio of two speeds is dimensionless; mp-units won't implicitly
    // narrow that to a bare double, so take it in the shared mm/s unit.
    double const t = (speed - suit.skiMinSpeed()).numerical_value_in(mm / s) /
                     (suit.runTopSpeed() - suit.skiMinSpeed()).numerical_value_in(mm / s);
    return suit.runAccelMmPerSecond2() * (1.0 - t);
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
    // increasing linearly down to v=0 -- see k_stiction_max_decel_mm_per_second2
    // in constants.hpp for why it must be additive, not a replacement).
    // Clamped so a single tick can't decelerate past zero into the
    // opposite direction, which would oscillate forever instead of
    // settling. Stiction is a contact-physics property, not a suit one
    // (see constants.hpp), so it's read globally here, not via `suit`.
    Acceleration friction_decel_magnitude = suit.groundFrictionCoeff() * tangential_speed;
    if (!walking && !suppress_stiction && tangential_speed < k_stiction_speed_mm_per_second) {
        double const stiction_ramp =
            1.0 -
            (tangential_speed / k_stiction_speed_mm_per_second).numerical_value_in(mp_units::one);
        friction_decel_magnitude += k_stiction_max_decel_mm_per_second2 * stiction_ramp;
    }
    Acceleration const max_decel_this_tick = tangential_speed / k_physics_tick_seconds;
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
Vec3<Speed> jumpImpulse(Suit const& suit, Vec3<double> const& ground_normal,
                        Vec3<double> const& horizontal_direction) {
    Vec3<Speed> impulse = ground_normal * suit.jumpImpulseMmPerSecond();
    if (dot(horizontal_direction, horizontal_direction) > 1e-9) {
        impulse =
            impulse + normalized(horizontal_direction) * suit.jumpDirectionalBoostMmPerSecond();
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

template Vec3<Speed> jumpImpulse<LightSuit>(LightSuit const&, Vec3<double> const&,
                                            Vec3<double> const&);
template Vec3<Speed> jumpImpulse<MediumSuit>(MediumSuit const&, Vec3<double> const&,
                                             Vec3<double> const&);
template Vec3<Speed> jumpImpulse<HeavySuit>(HeavySuit const&, Vec3<double> const&,
                                            Vec3<double> const&);

}  // namespace fpsz
