/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <mp-units/framework.h>
#include <mp-units/math.h>

#include <cmath>
#include <type_traits>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// A 3-vector whose three components share a single type `Q` -- an
/// mp-units quantity (e.g. Vec3<Length>) or a plain arithmetic type
/// (Vec3<double> for dimensionless directions). Operators are heterogeneous
/// in `Q` so mixed-unit math composes like mp-units scalars do (e.g.
/// Vec3<Speed> * Duration -> Vec3<Length>).
///
/// Affine positions are Vec3Point (below), not Vec3: position+position is
/// intentionally not defined, only position-position and
/// position+displacement.
template <typename Q>
struct Vec3 {
    Q x{};
    Q y{};
    Q z{};

    constexpr Vec3() = default;
    constexpr Vec3(Q x_in, Q y_in, Q z_in) : x(x_in), y(y_in), z(z_in) {}
    /// Component-wise cross-unit/representation conversion, delegating to
    /// Q's own conversion from R (e.g. a Vec3<...mm> converts to Vec3<Length>).
    template <typename R>
        requires(!std::is_same_v<R, Q>) && std::constructible_from<Q, R>
    constexpr explicit(!std::convertible_to<R, Q>) Vec3(Vec3<R> const& o)
        : x(static_cast<Q>(o.x)), y(static_cast<Q>(o.y)), z(static_cast<Q>(o.z)) {}
};

template <typename A, typename B>
constexpr auto operator+(Vec3<A> const& a, Vec3<B> const& b) {
    return Vec3<decltype(a.x + b.x)>{a.x + b.x, a.y + b.y, a.z + b.z};
}
template <typename A, typename B>
constexpr auto operator-(Vec3<A> const& a, Vec3<B> const& b) {
    return Vec3<decltype(a.x - b.x)>{a.x - b.x, a.y - b.y, a.z - b.z};
}
template <typename Q>
constexpr Vec3<Q> operator-(Vec3<Q> const& a) {
    return {-a.x, -a.y, -a.z};
}

// `s` may be a plain number or a quantity; the result component type
// follows the underlying scalar product.
template <typename Q, typename S>
constexpr auto operator*(Vec3<Q> const& v, S const& s) {
    return Vec3<decltype(v.x * s)>{v.x * s, v.y * s, v.z * s};
}
template <typename S, typename Q>
constexpr auto operator*(S const& s, Vec3<Q> const& v) {
    return v * s;
}
template <typename Q, typename S>
constexpr auto operator/(Vec3<Q> const& v, S const& s) {
    return Vec3<decltype(v.x / s)>{v.x / s, v.y / s, v.z / s};
}

/// Dot product; component type is the summed scalar product, so
/// dot(Vec3<Length>, Vec3<Length>) is an area, dot(Vec3<double>, Vec3<Length>)
/// is a Length, dot(Vec3<double>, Vec3<double>) is a double.
template <typename A, typename B>
constexpr auto dot(Vec3<A> const& a, Vec3<B> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/// Cross product; component type is the multiplied-then-subtracted scalar product of `A`/`B`
/// (mirroring `dot`'s type composition -- `cross(Vec3<double>, Vec3<double>)` is a plain
/// `Vec3<double>` direction, `cross(Vec3<double>, Vec3<Length>)` is a `Vec3<Length>`).
template <typename A, typename B>
constexpr auto cross(Vec3<A> const& a, Vec3<B> const& b) {
    return Vec3<decltype(a.y * b.z - a.z * b.y)>{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                                                 a.x * b.y - a.y * b.x};
}

namespace detail {
// sqrt that works for both plain floating-point and mp-units quantities
// (the latter halving the dimension, e.g. sqrt(area) -> length).
template <typename T>
constexpr auto scalarSqrt(T const& v) {
    if constexpr (std::is_floating_point_v<T>) {
        return std::sqrt(v);
    } else {
        return mp_units::sqrt(v);
    }
}
// Extracts a dimensionless quantity (or plain number) as a bare double.
template <typename T>
constexpr double asDouble(T const& v) {
    if constexpr (std::is_floating_point_v<T>) {
        return v;
    } else {
        return v.numerical_value_in(mp_units::one);
    }
}
// Exact-zero test against a same-typed zero (`v - v`), for both plain
// floating-point and mp-units quantities.
template <typename T>
constexpr bool isZero(T const& v) {
    return v == v - v;
}
// Whether `T` is a floating-point type or an mp-units quantity with a floating-point rep.
template <typename T>
consteval bool hasFloatingRep() {
    if constexpr (std::is_arithmetic_v<T>) {
        return std::is_floating_point_v<T>;
    } else {
        return std::is_floating_point_v<typename T::rep>;
    }
}
}  // namespace detail

/// Magnitude of the vector (sqrt(dot(v, v))); component type is Q's "square
/// root" (a Length for Vec3<Length>, a plain double for Vec3<double>).
/// Q must be floating point or a quantity with a floating-point rep (a
/// compile error otherwise): an integer rep would truncate; convert first.
template <typename Q>
constexpr auto magnitude(Vec3<Q> const& v) {
    static_assert(detail::hasFloatingRep<Q>(),
                  "magnitude() needs a floating-point rep; convert integer quantities first");
    return detail::scalarSqrt(dot(v, v));
}

/// Unit vector along `v` as a dimensionless Vec3<double>, or the zero vector
/// if `v` is too close to zero to normalize (avoids NaN). Returns double
/// components (not Q) so the result composes as a pure direction that can be
/// scaled by any quantity (direction * Speed -> Vec3<Speed>). Q must be
/// floating point or a quantity with a floating-point rep (a compile error
/// otherwise): integer division would collapse the result to zero.
template <typename Q>
Vec3<double> normalized(Vec3<Q> const& v) {
    static_assert(detail::hasFloatingRep<Q>(),
                  "normalized() needs a floating-point rep; convert integer quantities first");
    auto const len = magnitude(v);
    if (detail::isZero(len)) return {};
    return Vec3<double>{detail::asDouble(v.x / len), detail::asDouble(v.y / len),
                        detail::asDouble(v.z / len)};
}

/// An affine position, deliberately distinct from a displacement Vec3:
/// point-point yields a Vec3 displacement, point+displacement yields a
/// point, and point+point is intentionally not defined.
template <typename Q>
struct Vec3Point {
    Q x{};
    Q y{};
    Q z{};

    constexpr Vec3Point() = default;
    constexpr Vec3Point(Q x_in, Q y_in, Q z_in) : x(x_in), y(y_in), z(z_in) {}
};

template <typename A, typename B>
constexpr auto operator-(Vec3Point<A> const& a, Vec3Point<B> const& b) {
    return Vec3<decltype(a.x - b.x)>{a.x - b.x, a.y - b.y, a.z - b.z};
}
template <typename A, typename B>
constexpr auto operator+(Vec3Point<A> const& p, Vec3<B> const& d) {
    return Vec3Point<decltype(p.x + d.x)>{p.x + d.x, p.y + d.y, p.z + d.z};
}
template <typename A, typename B>
constexpr auto operator+(Vec3<B> const& d, Vec3Point<A> const& p) {
    return p + d;
}

/// \brief The render/trail boundary crossing: a typed authoritative position (affine point, mm
///   int64) down to the render layer's raw-mm Vec3i, the spatial analogue of common/units.hpp's
///   toNanos for trail timestamps. Render-side coordinates are deliberately untyped; this is the
///   one place a typed position becomes one.
constexpr Vec3i toRenderVec3i(Vec3Point<ExactLength> const& p) {
    return Vec3i{toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
}

}  // namespace unbound
