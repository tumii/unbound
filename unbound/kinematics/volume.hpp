/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"

namespace unbound {

/// \brief A body's collision shape, factored out from the collision *algorithms* (collision.hpp)
///   so shape data has no dependency on them -- this is pure data plus the one formula every
///   shape shares.
/// \detail CRTP, not virtual dispatch (this project's static-polymorphism convention, entity.hpp):
///   each concrete shape (Capsule, Sphere) owns its own radius/segment fields, while heightMm()'s
///   formula is written once here instead of being re-derived in every consumer. Unlike
///   PhysicsEntity, these are regular (non-static) member functions, not static constexpr: a
///   Volume is a runtime *value* (each suit has its own numbers, see `suitCapsule`), not a
///   compile-time type-level fact.
template <typename Derived>
struct Volume {
    constexpr MilliMeterF64 radiusMm() const { return self().radius_mm; }
    constexpr MilliMeterF64 segmentLengthMm() const { return self().segment_length_mm; }
    constexpr MilliMeterF64 heightMm() const { return segmentLengthMm() + 2.0 * radiusMm(); }

   private:
    constexpr Derived const& self() const { return static_cast<Derived const&>(*this); }
};

/// \brief A line segment of segment_length_mm plus the radius -- every suit's shape.
struct Capsule : Volume<Capsule> {
    MilliMeterF64 radius_mm = 0.0 * mm;
    MilliMeterF64 segment_length_mm = 0.0 * mm;

    constexpr Capsule() = default;
    // Explicit constructor (rather than relying on aggregate init): with
    // an empty base class (Volume<Capsule>) in the picture, plain
    // aggregate-init's braced list would otherwise need to spell out a
    // placeholder `{}` for that base subobject before the two real
    // members, which every call site would need to remember.
    constexpr Capsule(MilliMeterF64 radius_mm, MilliMeterF64 segment_length_mm)
        : radius_mm(radius_mm), segment_length_mm(segment_length_mm) {}
};

/// \brief Every projectile's shape -- segment_length_mm is a type-level fact (always zero), not
///   per-instance data the way Capsule's is, since a sphere never has a segment to begin with.
struct Sphere : Volume<Sphere> {
    MilliMeterF64 radius_mm = 0.0 * mm;
    // Deliberately named to match Capsule's instance member so the
    // Volume<Derived> CRTP can read `self().segment_length_mm` uniformly
    // for both shapes -- NOT k_-prefixed despite being static constexpr,
    // since the structural CRTP contract dictates the name here.
    // NOLINTNEXTLINE(readability-identifier-naming)
    static constexpr MilliMeterF64 segment_length_mm = 0.0 * mm;

    constexpr Sphere() = default;
    // Same empty-CRTP-base aggregate-init fix as Capsule's constructor.
    constexpr Sphere(MilliMeterF64 radius_mm) : radius_mm(radius_mm) {}
};

}  // namespace unbound
