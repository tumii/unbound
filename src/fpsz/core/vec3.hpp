#pragma once

#include <mp-units/framework.h>
#include <mp-units/math.h>

#include <cmath>
#include <type_traits>

#include "src/fpsz/core/units.hpp"

namespace fpsz {

// A 3-vector whose three components share a single component type `Q` --
// either an mp-units quantity (e.g. Vec3<Length>, Vec3<Speed>,
// Vec3<ExactLength>) or a plain arithmetic type (Vec3<double> for
// dimensionless directions / surface normals). This is the Part-B
// replacement for the old hand-rolled Vec3d/Vec3i/Vec3iVel: it keeps the
// exact .x/.y/.z + free-function dot()/normalized() ergonomics those had,
// but parameterized so the *unit* is part of the type. Operators are
// heterogeneous in the component type so mixed-unit math composes the way
// mp-units scalars do (e.g. Vec3<Speed> * Duration -> Vec3<Length>), with
// the result component type deduced from the underlying scalar op.
//
// Affine positions are NOT a Vec3 -- they're a Vec3Point (below), so the
// type system forbids position+position while allowing position-position
// (a displacement Vec3) and position+displacement.
template <typename Q>
struct Vec3 {
    Q x{};
    Q y{};
    Q z{};

    constexpr Vec3() = default;
    constexpr Vec3(Q x_in, Q y_in, Q z_in) : x(x_in), y(y_in), z(z_in) {}
    // Cross-unit/representation conversion, component-wise, delegating to
    // the underlying scalar's own conversion -- so a Vec3<...mm> composes
    // into a Vec3<Length> (m) the same value-preserving way mp-units
    // scalars do, without hand-written unit math at the call site.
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

// Scalar multiply/divide -- `s` may be a plain number or a quantity, so
// the result component type comes from the underlying scalar product.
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

// dot product: component type is the scalar product summed, so
// dot(Vec3<Length>, Vec3<Length>) is an area, dot(Vec3<double>,
// Vec3<Length>) is a Length, dot(Vec3<double>, Vec3<double>) is a double.
template <typename A, typename B>
constexpr auto dot(Vec3<A> const& a, Vec3<B> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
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
// Extract a dimensionless quantity (or plain number) as a bare double.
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
}  // namespace detail

// Magnitude (length) of the vector: sqrt(dot(v, v)). Component type is Q's
// "square root" -- a Length for Vec3<Length>, a plain double for
// Vec3<double>.
template <typename Q>
constexpr auto magnitude(Vec3<Q> const& v) {
    return detail::scalarSqrt(dot(v, v));
}

// Unit vector along `v` as a dimensionless Vec3<double>, or the zero
// vector if `v` is too close to zero to normalize (avoids NaN). Returns
// double components so the result reads as a pure direction that can be
// scaled by any quantity (direction * Speed -> Vec3<Speed>, etc.).
template <typename Q>
Vec3<double> normalized(Vec3<Q> const& v) {
    auto const len = magnitude(v);
    if (detail::isZero(len)) return {};
    return Vec3<double>{detail::asDouble(v.x / len), detail::asDouble(v.y / len),
                        detail::asDouble(v.z / len)};
}

// An affine position: a point in space, deliberately distinct from a
// displacement Vec3. `point - point` yields a displacement Vec3, `point +
// displacement` yields a point, and `point + point` is intentionally not
// defined -- the Location != Distance guarantee Part B is for. The
// coordinates are exposed as .x/.y/.z (offsets from the world origin),
// same ergonomics as Vec3, so `state.position.x` keeps reading naturally;
// it's only the *operators* that enforce the affine point/vector split.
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

}  // namespace fpsz
