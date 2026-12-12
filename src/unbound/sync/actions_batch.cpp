/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/actions_batch.hpp"

#include <array>
#include <limits>
#include <stdexcept>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::uint8_t k_field_pid = 0x01;
constexpr std::uint8_t k_field_basis = 0x02;
constexpr std::uint8_t k_field_thrust = 0x04;
constexpr std::uint8_t k_field_reserved = 0xF8;
constexpr std::uint8_t k_thrust_reserved = 0xC0;
constexpr std::size_t k_min_entry_bytes = 5;
constexpr std::uint64_t k_max_tick_count =
    static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns);

/// \brief Wrapping 64-bit difference a - b.
std::int64_t wrappingSub(std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b));
}

/// \brief Wrapping 64-bit sum a + b.
std::int64_t wrappingAdd(std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b));
}

/// \brief The tick count of `tick` (toNanos(tick) / k_physics_tick_ns), as unsigned.
std::uint64_t tickCount(TickPoint tick) {
    return static_cast<std::uint64_t>(toNanos(tick) / k_physics_tick_ns);
}

/// \brief The three mm components of a point.
std::array<std::int64_t, 3> pointMm(Vec3Point<ExactLength> const& p) {
    return {toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
}

/// \brief The three mm/s components of a velocity.
std::array<std::int64_t, 3> speedMmS(Vec3<ExactSpeed> const& v) {
    return {v.x.numerical_value_in(mm / s), v.y.numerical_value_in(mm / s),
            v.z.numerical_value_in(mm / s)};
}

/// \brief Whether `basis` equals LaunchBasis{} field by field.
bool isDefaultBasis(LaunchBasis const& basis) {
    std::array<std::int64_t, 3> constexpr k_zero{0, 0, 0};
    return pointMm(basis.origin) == k_zero && pointMm(basis.aim_target) == k_zero &&
           speedMmS(basis.shooter_velocity) == k_zero && basis.yaw == 0 && basis.pitch == 0;
}

/// \brief The 2-bit wire code of a thrust component: 0 for 0, 1 for +1, 2 for -1.
std::uint8_t thrustCode(std::int8_t component) {
    if (component > 0) return 1;
    if (component < 0) return 2;
    return 0;
}

/// \brief The thrust component of a 2-bit wire code; throws on code 3.
std::int8_t thrustOfCode(std::uint8_t code) {
    if (code == 3) throw std::runtime_error("actions batch: thrust code 3");
    if (code == 1) return 1;
    if (code == 2) return -1;
    return 0;
}

/// \brief Whether |v| <= bound.
bool withinBound(std::int64_t v, std::int64_t bound) { return v <= bound && v >= -bound; }

/// \brief The next byte; throws when `bytes` ends at `pos`.
std::uint8_t readByte(std::span<std::byte const> bytes, std::size_t& pos) {
    if (pos >= bytes.size()) throw std::runtime_error("actions batch: truncated");
    return std::to_integer<std::uint8_t>(bytes[pos++]);
}

/// \brief Appends one entry of `action` against predecessor tick count and seq.
void appendEntry(std::vector<std::byte>& out, AgentAction const& action,
                 std::uint64_t prev_tick_count, std::uint64_t prev_seq, std::uint64_t last_pid) {
    out.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(action.kind)));
    appendVarint(out, tickCount(action.tick) - prev_tick_count);
    appendVarint(out, action.seq - prev_seq);
    out.push_back(static_cast<std::byte>(action.slot));
    bool const has_pid = action.first_projectile_id != 0;
    bool const has_basis = !isDefaultBasis(action.basis);
    bool const has_thrust = action.thrust != std::array<std::int8_t, 3>{};
    std::uint8_t fields = 0;
    if (has_pid) fields |= k_field_pid;
    if (has_basis) fields |= k_field_basis;
    if (has_thrust) fields |= k_field_thrust;
    out.push_back(static_cast<std::byte>(fields));
    if (has_pid) {
        appendZigzagVarint(out, static_cast<std::int64_t>(action.first_projectile_id - last_pid));
    }
    if (has_basis) {
        std::array<std::int64_t, 3> const origin = pointMm(action.basis.origin);
        std::array<std::int64_t, 3> const aim = pointMm(action.basis.aim_target);
        for (std::int64_t const component : origin) appendZigzagVarint(out, component);
        for (std::size_t i = 0; i < 3; ++i) appendZigzagVarint(out, wrappingSub(aim[i], origin[i]));
        for (std::int64_t const component : speedMmS(action.basis.shooter_velocity)) {
            appendZigzagVarint(out, component);
        }
        appendVarint(out, action.basis.yaw);
        appendZigzagVarint(out, action.basis.pitch);
    }
    if (has_thrust) {
        auto const code = static_cast<std::uint8_t>(thrustCode(action.thrust[0]) |
                                                    (thrustCode(action.thrust[1]) << 2) |
                                                    (thrustCode(action.thrust[2]) << 4));
        out.push_back(static_cast<std::byte>(code));
    }
}

/// \brief Reads the basis fields of an entry (fields bit 1) into `basis`; throws on a yaw above
///   65535 or a pitch outside +-k_pitch_quarter_turn_units.
void readBasis(std::span<std::byte const> bytes, std::size_t& pos, LaunchBasis& basis) {
    std::array<std::int64_t, 3> origin{};
    for (std::int64_t& component : origin) component = readZigzagVarint(bytes, pos);
    std::array<std::int64_t, 3> aim{};
    for (std::size_t i = 0; i < 3; ++i)
        aim[i] = wrappingAdd(origin[i], readZigzagVarint(bytes, pos));
    std::array<std::int64_t, 3> velocity{};
    for (std::int64_t& component : velocity) component = readZigzagVarint(bytes, pos);
    std::uint64_t const yaw = readVarint(bytes, pos);
    if (yaw > std::numeric_limits<std::uint16_t>::max()) {
        throw std::runtime_error("actions batch: yaw out of range");
    }
    std::int64_t const pitch = readZigzagVarint(bytes, pos);
    if (!withinBound(pitch, k_pitch_quarter_turn_units)) {
        throw std::runtime_error("actions batch: pitch out of range");
    }
    basis.origin = Vec3Point<ExactLength>{
        exactLengthFromMm(origin[0]), exactLengthFromMm(origin[1]), exactLengthFromMm(origin[2])};
    basis.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(aim[0]), exactLengthFromMm(aim[1]),
                                              exactLengthFromMm(aim[2])};
    basis.shooter_velocity =
        Vec3<ExactSpeed>{velocity[0] * (mm / s), velocity[1] * (mm / s), velocity[2] * (mm / s)};
    basis.yaw = static_cast<std::uint16_t>(yaw);
    basis.pitch = static_cast<std::int16_t>(pitch);
}

}  // namespace

bool wireActionFieldsValid(AgentAction const& action) {
    if (static_cast<std::size_t>(action.kind) >= k_action_kind_count) return false;
    if (action.seq == 0) return false;
    if (action.slot >= k_inventory_slot_count) return false;
    for (std::int8_t const component : action.thrust) {
        if (component < -1 || component > 1) return false;
    }
    if (!withinBound(action.basis.pitch, k_pitch_quarter_turn_units)) return false;
    for (std::int64_t const component : pointMm(action.basis.origin)) {
        if (!withinBound(component, k_max_wire_coordinate_mm)) return false;
    }
    for (std::int64_t const component : pointMm(action.basis.aim_target)) {
        if (!withinBound(component, k_max_wire_coordinate_mm)) return false;
    }
    for (std::int64_t const component : speedMmS(action.basis.shooter_velocity)) {
        if (!withinBound(component, k_max_wire_speed_mm_s)) return false;
    }
    return true;
}

std::vector<std::byte> encodeActionsBatch(std::span<AgentAction const> actions,
                                          std::uint32_t map_generation) {
    std::vector<std::byte> out;
    appendVarint(out, map_generation);
    appendVarint(out, actions.size());
    std::uint64_t prev_tick_count = 0;
    std::uint64_t prev_seq = 0;
    std::uint64_t last_pid = 0;
    for (AgentAction const& action : actions) {
        appendEntry(out, action, prev_tick_count, prev_seq, last_pid);
        prev_tick_count = tickCount(action.tick);
        prev_seq = action.seq;
        if (action.first_projectile_id != 0) last_pid = action.first_projectile_id;
    }
    return out;
}

ActionsBatch decodeActionsBatch(std::span<std::byte const> bytes) {
    if (bytes.empty()) throw std::runtime_error("actions batch: empty");
    std::size_t pos = 0;
    std::uint64_t const generation = readVarint(bytes, pos);
    if (generation > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("actions batch: map generation out of range");
    }
    std::uint64_t const n = readVarint(bytes, pos);
    if (n > k_max_actions_per_inputs || n > (bytes.size() - pos) / k_min_entry_bytes) {
        throw std::runtime_error("actions batch: count exceeds bytes");
    }
    ActionsBatch batch;
    batch.map_generation = static_cast<std::uint32_t>(generation);
    batch.actions.reserve(static_cast<std::size_t>(n));
    std::uint64_t prev_tick_count = 0;
    std::uint64_t prev_seq = 0;
    std::uint64_t last_pid = 0;
    for (std::uint64_t i = 0; i < n; ++i) {
        AgentAction action;
        std::uint8_t const kind = readByte(bytes, pos);
        if (kind >= k_action_kind_count) throw std::runtime_error("actions batch: bad kind");
        action.kind = static_cast<ActionKind>(kind);
        std::uint64_t const dt = readVarint(bytes, pos);
        if (dt > k_max_tick_count - prev_tick_count) {
            throw std::runtime_error("actions batch: tick out of range");
        }
        std::uint64_t const tick_count = prev_tick_count + dt;
        action.tick = tickFromNanos(static_cast<std::int64_t>(tick_count) * k_physics_tick_ns);
        std::uint64_t const ds = readVarint(bytes, pos);
        if (ds == 0) throw std::runtime_error("actions batch: seq step 0");
        if (ds > std::numeric_limits<std::uint64_t>::max() - prev_seq) {
            throw std::runtime_error("actions batch: seq wraps");
        }
        action.seq = prev_seq + ds;
        action.slot = readByte(bytes, pos);
        if (action.slot >= k_inventory_slot_count)
            throw std::runtime_error("actions batch: bad slot");
        std::uint8_t const fields = readByte(bytes, pos);
        if ((fields & k_field_reserved) != 0) {
            throw std::runtime_error("actions batch: reserved field bit");
        }
        if ((fields & k_field_pid) != 0) {
            action.first_projectile_id =
                last_pid + static_cast<std::uint64_t>(readZigzagVarint(bytes, pos));
            if (action.first_projectile_id == 0) {
                throw std::runtime_error("actions batch: projectile id 0");
            }
        }
        if ((fields & k_field_basis) != 0) readBasis(bytes, pos, action.basis);
        if ((fields & k_field_thrust) != 0) {
            std::uint8_t const code = readByte(bytes, pos);
            if ((code & k_thrust_reserved) != 0) {
                throw std::runtime_error("actions batch: reserved thrust bit");
            }
            for (std::size_t k = 0; k < 3; ++k) {
                action.thrust[k] = thrustOfCode(static_cast<std::uint8_t>((code >> (2 * k)) & 3U));
            }
        }
        if (!wireActionFieldsValid(action)) throw std::runtime_error("actions batch: bad action");
        batch.actions.push_back(action);
        prev_tick_count = tick_count;
        prev_seq = action.seq;
        if (action.first_projectile_id != 0) last_pid = action.first_projectile_id;
    }
    if (pos != bytes.size()) throw std::runtime_error("actions batch: trailing bytes");
    return batch;
}

std::vector<std::span<AgentAction const>> tickRuns(std::span<AgentAction const> actions) {
    std::vector<std::span<AgentAction const>> runs;
    std::size_t begin = 0;
    for (std::size_t i = 1; i <= actions.size(); ++i) {
        if (i == actions.size() || actions[i].tick != actions[begin].tick) {
            runs.push_back(actions.subspan(begin, i - begin));
            begin = i;
        }
    }
    return runs;
}

}  // namespace unbound
