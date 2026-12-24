/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/launch_offset.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief Three components in x, y, z order: mm or mm/s.
using Axes = std::array<std::int64_t, 3>;

/// \brief LaunchOffset::back_off units in one second of flight.
constexpr std::int64_t k_units_per_second =
    k_launch_units_per_tick * (1'000'000'000 / k_physics_tick_ns);
static_assert(1'000'000'000 % k_physics_tick_ns == 0);

/// \brief The components of a position, in mm.
Axes axesOf(Vec3Point<ExactLength> const& p) {
    return {toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
}

/// \brief The components of an offset, in mm.
Axes axesOf(Vec3<ExactLength> const& v) {
    return {toMillimeters(v.x), toMillimeters(v.y), toMillimeters(v.z)};
}

/// \brief The components of a velocity, in mm/s.
Axes axesOf(Vec3<ExactSpeed> const& v) {
    return {v.x.numerical_value_in(mm / s), v.y.numerical_value_in(mm / s),
            v.z.numerical_value_in(mm / s)};
}

/// \brief Whether every component lies within +-`bound`.
bool within(Axes const& axes, std::int64_t bound) {
    return std::ranges::all_of(axes, [&](std::int64_t v) { return v >= -bound && v <= bound; });
}

/// \brief The whole flight from `fire` to the end of `end`'s tick in units, or nullopt when
///   endPosition refuses the pair whatever the offset is.
std::optional<std::int64_t> flightUnits(NetGameEvent const& end, NetGameEvent const& fire) {
    if (fire.kind != NetEventKind::k_fire || fire.projectile_id != end.projectile_id) {
        return std::nullopt;
    }
    if (!within(axesOf(fire.position), k_max_wire_coordinate_mm) ||
        !within(axesOf(fire.velocity), k_max_wire_speed_mm_s)) {
        return std::nullopt;
    }
    if (end.tick < fire.tick) return std::nullopt;
    std::uint64_t const elapsed_ns = std::bit_cast<std::uint64_t>(toNanos(end.tick)) -
                                     std::bit_cast<std::uint64_t>(toNanos(fire.tick));
    auto const tick_ns = static_cast<std::uint64_t>(k_physics_tick_ns);
    if (elapsed_ns % tick_ns != 0) return std::nullopt;
    auto const flight_ticks = static_cast<std::int64_t>(elapsed_ns / tick_ns) + 1;
    if (flight_ticks > k_max_launch_flight_ticks) return std::nullopt;
    return flight_ticks * k_launch_units_per_tick;
}

/// \brief The point of `fire`'s launch line after `units` of flight, in mm.
/// \pre flightUnits accepted `fire`, and 0 <= units <= its result.
Axes linePoint(NetGameEvent const& fire, std::int64_t units) {
    Axes point = axesOf(fire.position);
    Axes const velocity = axesOf(fire.velocity);
    for (std::size_t i = 0; i < point.size(); ++i) {
        point[i] += velocity[i] * units / k_units_per_second;
    }
    return point;
}

/// \brief How many bytes the three components take as zigzag varints.
std::size_t zigzagBytes(Axes const& axes) {
    std::vector<std::byte> bytes;
    for (std::int64_t const v : axes) appendZigzagVarint(bytes, v);
    return bytes.size();
}

}  // namespace

std::optional<Vec3Point<ExactLength>> endPosition(NetGameEvent const& end,
                                                  NetGameEvent const& fire) {
    if (!end.from_launch) return end.position;
    std::optional<std::int64_t> const units = flightUnits(end, fire);
    if (!units || end.from_launch->back_off > *units) return std::nullopt;
    Axes const residual = axesOf(end.from_launch->residual);
    if (!within(residual, k_max_wire_coordinate_mm)) return std::nullopt;
    Axes point = linePoint(fire, *units - end.from_launch->back_off);
    for (std::size_t i = 0; i < point.size(); ++i) point[i] += residual[i];
    if (!within(point, k_max_wire_coordinate_mm)) return std::nullopt;
    return Vec3Point<ExactLength>{exactLengthFromMm(point[0]), exactLengthFromMm(point[1]),
                                  exactLengthFromMm(point[2])};
}

std::optional<LaunchOffset> launchOffset(NetGameEvent const& end, NetGameEvent const& fire) {
    if (end.kind != NetEventKind::k_despawn || end.from_launch) return std::nullopt;
    Axes const position = axesOf(end.position);
    if (!within(position, k_max_wire_coordinate_mm)) return std::nullopt;
    std::optional<std::int64_t> const units = flightUnits(end, fire);
    if (!units) return std::nullopt;

    Axes const velocity = axesOf(fire.velocity);
    Axes const furthest = linePoint(fire, *units);
    double along = 0.0;
    double speed_squared = 0.0;
    for (std::size_t i = 0; i < position.size(); ++i) {
        auto const speed = static_cast<double>(velocity[i]);
        along += static_cast<double>(furthest[i] - position[i]) * speed;
        speed_squared += speed * speed;
    }
    std::int64_t back_off = 0;
    if (speed_squared > 0.0) {
        back_off =
            std::llround(std::clamp(along / speed_squared * static_cast<double>(k_units_per_second),
                                    0.0, static_cast<double>(*units)));
    }

    Axes const line = linePoint(fire, *units - back_off);
    Axes residual{};
    for (std::size_t i = 0; i < residual.size(); ++i) residual[i] = position[i] - line[i];
    if (!within(residual, k_max_wire_coordinate_mm)) return std::nullopt;
    std::vector<std::byte> back_off_bytes;
    appendVarint(back_off_bytes, static_cast<std::uint64_t>(back_off));
    if (back_off_bytes.size() + zigzagBytes(residual) >= zigzagBytes(position)) {
        return std::nullopt;
    }
    return LaunchOffset{
        .back_off = static_cast<std::uint32_t>(back_off),
        .residual =
            Vec3<ExactLength>{exactLengthFromMm(residual[0]), exactLengthFromMm(residual[1]),
                              exactLengthFromMm(residual[2])},
    };
}

}  // namespace unbound
