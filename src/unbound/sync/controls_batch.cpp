/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/controls_batch.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::uint8_t k_flag_tick = 0x01;
constexpr std::uint8_t k_flag_levels = 0x02;
constexpr std::uint8_t k_flag_view = 0x04;
constexpr std::uint8_t k_flag_aim = 0x08;
constexpr std::uint8_t k_flag_reserved = 0xF0;
constexpr std::uint64_t k_thrust_shift = 10;
constexpr std::uint64_t k_aim_bit = std::uint64_t{1} << 12;
constexpr std::uint64_t k_levels_mask = (std::uint64_t{1} << 13) - 1;
constexpr std::int64_t k_max_tick_count =
    std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns;

/// \brief The tick count of `tick`: toNanos(tick) / k_physics_tick_ns.
std::int64_t tickCount(TickPoint tick) { return toNanos(tick) / k_physics_tick_ns; }

/// \brief Wrapping 64-bit difference a - b.
std::int64_t wrappingSub(std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b));
}

/// \brief Wrapping 64-bit sum a + b.
std::int64_t wrappingAdd(std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b));
}

/// \brief The levels word L of a control: ten bools in bits 0..9, the thrust code in bits 10..11
///   (0, 1 for +1, 2 for -1), aim presence in bit 12.
std::uint64_t levelsOf(PlayerControls const& c) {
    std::array<bool, 10> const bits{c.move_left, c.move_right, c.move_forward, c.move_back,
                                    c.jet_held,  c.ski_held,   c.attach_held,  c.laser_held,
                                    c.fire_held, c.melee_held};
    std::uint64_t l = 0;
    for (std::size_t i = 0; i < bits.size(); ++i) {
        if (bits[i]) l |= std::uint64_t{1} << i;
    }
    std::uint64_t const thrust = c.thrust_z > 0 ? 1U : (c.thrust_z < 0 ? 2U : 0U);
    l |= thrust << k_thrust_shift;
    if (c.aim_target.has_value()) l |= k_aim_bit;
    return l;
}

/// \brief Writes the levels word L into `c`, setting or clearing its aim presence; throws on a bit
///   above 12 or thrust code 3. A newly present aim is (0,0,0) until the aim field sets it.
void applyLevels(PlayerControls& c, std::uint64_t l) {
    if ((l & ~k_levels_mask) != 0) throw std::runtime_error("controls batch: levels bit above 12");
    std::uint64_t const thrust = (l >> k_thrust_shift) & 3U;
    if (thrust == 3) throw std::runtime_error("controls batch: thrust code 3");
    c.move_left = (l & (1U << 0)) != 0;
    c.move_right = (l & (1U << 1)) != 0;
    c.move_forward = (l & (1U << 2)) != 0;
    c.move_back = (l & (1U << 3)) != 0;
    c.jet_held = (l & (1U << 4)) != 0;
    c.ski_held = (l & (1U << 5)) != 0;
    c.attach_held = (l & (1U << 6)) != 0;
    c.laser_held = (l & (1U << 7)) != 0;
    c.fire_held = (l & (1U << 8)) != 0;
    c.melee_held = (l & (1U << 9)) != 0;
    c.thrust_z = thrust == 1 ? std::int8_t{1} : (thrust == 2 ? std::int8_t{-1} : std::int8_t{0});
    bool const aim = (l & k_aim_bit) != 0;
    if (!aim) {
        c.aim_target.reset();
    } else if (!c.aim_target.has_value()) {
        c.aim_target = Vec3Point<ExactLength>{};
    }
}

/// \brief The aim components (mm) of `aim`, or (0,0,0) when absent.
std::array<std::int64_t, 3> aimMm(std::optional<Vec3Point<ExactLength>> const& aim) {
    if (!aim.has_value()) return {0, 0, 0};
    return {toMillimeters(aim->x), toMillimeters(aim->y), toMillimeters(aim->z)};
}

/// \brief Throws unless |v| <= k_max_wire_coordinate_mm.
std::int64_t checkedAimMm(std::int64_t v) {
    if (v > k_max_wire_coordinate_mm || v < -k_max_wire_coordinate_mm) {
        throw std::runtime_error("controls batch: aim component out of range");
    }
    return v;
}

}  // namespace

std::vector<std::byte> encodeControlsBatch(std::span<PlayerControls const> controls) {
    std::vector<std::byte> out;
    appendVarint(out, controls.size());
    PlayerControls prev{};
    for (PlayerControls const& c : controls) {
        std::int64_t const d_tick = wrappingSub(tickCount(c.tick), tickCount(prev.tick));
        std::uint64_t const levels = levelsOf(c);
        bool const levels_differ = levels != levelsOf(prev);
        bool const view_differ = c.view_yaw != prev.view_yaw || c.view_pitch != prev.view_pitch;
        std::array<std::int64_t, 3> const aim = aimMm(c.aim_target);
        std::array<std::int64_t, 3> const base = aimMm(prev.aim_target);
        bool const aim_differs = c.aim_target.has_value() && aim != base;
        std::uint8_t flags = 0;
        if (d_tick != 1) flags |= k_flag_tick;
        if (levels_differ) flags |= k_flag_levels;
        if (view_differ) flags |= k_flag_view;
        if (aim_differs) flags |= k_flag_aim;
        out.push_back(static_cast<std::byte>(flags));
        if ((flags & k_flag_tick) != 0) appendZigzagVarint(out, d_tick);
        if (levels_differ) appendVarint(out, levels);
        if (view_differ) {
            auto const d_yaw =
                static_cast<std::int16_t>(static_cast<std::uint16_t>(c.view_yaw - prev.view_yaw));
            appendZigzagVarint(out, d_yaw);
            appendZigzagVarint(out, std::int64_t{c.view_pitch} - std::int64_t{prev.view_pitch});
        }
        if (aim_differs) {
            for (std::size_t i = 0; i < 3; ++i)
                appendZigzagVarint(out, wrappingSub(aim[i], base[i]));
        }
        prev = c;
    }
    return out;
}

std::vector<PlayerControls> decodeControlsBatch(std::span<std::byte const> bytes) {
    if (bytes.empty()) throw std::runtime_error("controls batch: empty");
    std::size_t pos = 0;
    std::uint64_t const n = readVarint(bytes, pos);
    if (n > bytes.size() - pos) throw std::runtime_error("controls batch: count exceeds bytes");
    std::vector<PlayerControls> result;
    result.reserve(static_cast<std::size_t>(n));
    PlayerControls prev{};
    for (std::uint64_t i = 0; i < n; ++i) {
        if (pos >= bytes.size()) throw std::runtime_error("controls batch: truncated");
        auto const flags = std::to_integer<std::uint8_t>(bytes[pos++]);
        if ((flags & k_flag_reserved) != 0)
            throw std::runtime_error("controls batch: reserved flag bit");
        PlayerControls c = prev;
        std::int64_t const d_tick = (flags & k_flag_tick) != 0 ? readZigzagVarint(bytes, pos) : 1;
        std::int64_t const count = wrappingAdd(tickCount(prev.tick), d_tick);
        if (count < 0 || count > k_max_tick_count) {
            throw std::runtime_error("controls batch: tick out of range");
        }
        c.tick = tickFromNanos(count * k_physics_tick_ns);
        if ((flags & k_flag_levels) != 0) applyLevels(c, readVarint(bytes, pos));
        if ((flags & k_flag_view) != 0) {
            std::int64_t const d_yaw = readZigzagVarint(bytes, pos);
            if (d_yaw < -32768 || d_yaw > 32767)
                throw std::runtime_error("controls batch: yaw difference out of range");
            std::int64_t const d_pitch = readZigzagVarint(bytes, pos);
            if (d_pitch > 2 * std::int64_t{k_pitch_quarter_turn_units} ||
                d_pitch < -2 * std::int64_t{k_pitch_quarter_turn_units}) {
                throw std::runtime_error("controls batch: view_pitch out of range");
            }
            std::int64_t const pitch = std::int64_t{prev.view_pitch} + d_pitch;
            if (pitch > k_pitch_quarter_turn_units || pitch < -k_pitch_quarter_turn_units) {
                throw std::runtime_error("controls batch: view_pitch out of range");
            }
            c.view_yaw =
                static_cast<std::uint16_t>(prev.view_yaw + static_cast<std::uint16_t>(d_yaw));
            c.view_pitch = static_cast<std::int16_t>(pitch);
        }
        if ((flags & k_flag_aim) != 0) {
            if (!c.aim_target.has_value())
                throw std::runtime_error("controls batch: aim delta without aim");
            std::array<std::int64_t, 3> const base = aimMm(prev.aim_target);
            std::array<std::int64_t, 3> mm_xyz{};
            for (std::size_t k = 0; k < 3; ++k) {
                mm_xyz[k] = checkedAimMm(wrappingAdd(base[k], readZigzagVarint(bytes, pos)));
            }
            c.aim_target =
                Vec3Point<ExactLength>{exactLengthFromMm(mm_xyz[0]), exactLengthFromMm(mm_xyz[1]),
                                       exactLengthFromMm(mm_xyz[2])};
        } else if (c.aim_target.has_value()) {
            std::array<std::int64_t, 3> const base = aimMm(prev.aim_target);
            c.aim_target = Vec3Point<ExactLength>{
                exactLengthFromMm(base[0]), exactLengthFromMm(base[1]), exactLengthFromMm(base[2])};
        }
        result.push_back(c);
        prev = c;
    }
    if (pos != bytes.size()) throw std::runtime_error("controls batch: trailing bytes");
    return result;
}

}  // namespace unbound
