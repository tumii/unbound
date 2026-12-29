/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>

#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/kinematics/tuning.hpp"

// The one walk over the fields of an agent record that the encoder, the decoder and the trainer of
// the agent entry coding share: the order, the predictions and the contexts.
namespace unbound {

/// \brief The most whole ticks between base and target over which a position is extrapolated.
inline constexpr std::int64_t k_max_travel_ticks = 1024;
/// \brief The unit a time is coded in: half a tick; what is left below it is coded apart.
inline constexpr std::int64_t k_time_unit_ns = 5'000'000;
/// \brief The rest below k_time_unit_ns expected of a time whose base has none: that of the
///   66'666'667 ns and 666'666'667 ns cooldowns.
inline constexpr std::int64_t k_usual_time_rest_ns = 1'666'667;

/// \brief The two heads an entry is coded between. Without a base record both are the target's.
struct AgentHeads {
    SnapshotHead base;
    SnapshotHead target;
};

/// \brief What walkAgent codes through.
/// \detail `node` is an index into AgentModel::p0. An encoding coder takes the value and returns
///   it; a decoding one (`k_decodes`) ignores it and returns what it read.
template <class T>
concept AgentCoder =
    requires(T coder, std::size_t node, bool value, unsigned count, std::uint64_t bits) {
        { T::k_decodes } -> std::convertible_to<bool>;
        { coder.bit(node, value) } -> std::same_as<bool>;
        { coder.raw(count, bits) } -> std::same_as<std::uint64_t>;
    };

namespace agent_walk_detail {

/// \brief How a field is predicted and written.
enum class Kind : std::uint8_t {
    /// One bit: differs from the base's value.
    k_flag,
    /// The difference to the base's value.
    k_number,
    /// A remaining time, predicted to run down by the elapsed time.
    k_countdown,
    /// A tick in the past, coded as the time since it.
    k_stamp,
    /// A running time, coded as itself.
    k_duration,
};

/// \brief An Item without an inventory slot.
inline constexpr std::int8_t k_no_slot = -1;

/// \brief A field walked by its Kind alone.
struct Item {
    AgentField field;
    Kind kind;
    AgentContext context;
    /// The context's number; for a slot's field it is whether the slot is the current one instead.
    std::uint8_t index = 0;
    std::int8_t slot = k_no_slot;
};

inline constexpr std::array k_identity_items = {
    Item{AgentField::k_agent_id, Kind::k_number, AgentContext::k_agent_id},
    Item{AgentField::k_suit, Kind::k_number, AgentContext::k_suit},
    Item{AgentField::k_team, Kind::k_number, AgentContext::k_team},
    Item{AgentField::k_loadout_0, Kind::k_number, AgentContext::k_loadout},
    Item{AgentField::k_loadout_1, Kind::k_number, AgentContext::k_loadout},
    Item{AgentField::k_loadout_2, Kind::k_number, AgentContext::k_loadout},
    Item{AgentField::k_loadout_3, Kind::k_number, AgentContext::k_loadout},
    Item{AgentField::k_loadout_4, Kind::k_number, AgentContext::k_loadout},
    Item{AgentField::k_loadout_5, Kind::k_number, AgentContext::k_loadout},
    Item{AgentField::k_hold_until_release, Kind::k_flag, AgentContext::k_hold_until_release},
};

inline constexpr std::array k_slot_items = {
    Item{AgentField::k_current_slot, Kind::k_number, AgentContext::k_current_slot},
    Item{AgentField::k_has_switched_at, Kind::k_flag, AgentContext::k_has_switched_at},
    Item{AgentField::k_switched_at, Kind::k_stamp, AgentContext::k_switched_at},
    Item{AgentField::k_magazine_0, Kind::k_number, AgentContext::k_magazine, 0, 0},
    Item{AgentField::k_magazine_1, Kind::k_number, AgentContext::k_magazine, 0, 1},
    Item{AgentField::k_magazine_2, Kind::k_number, AgentContext::k_magazine, 0, 2},
    Item{AgentField::k_magazine_3, Kind::k_number, AgentContext::k_magazine, 0, 3},
    Item{AgentField::k_magazine_4, Kind::k_number, AgentContext::k_magazine, 0, 4},
    Item{AgentField::k_magazine_5, Kind::k_number, AgentContext::k_magazine, 0, 5},
    Item{AgentField::k_reload_0, Kind::k_countdown, AgentContext::k_reload, 0, 0},
    Item{AgentField::k_reload_1, Kind::k_countdown, AgentContext::k_reload, 0, 1},
    Item{AgentField::k_reload_2, Kind::k_countdown, AgentContext::k_reload, 0, 2},
    Item{AgentField::k_reload_3, Kind::k_countdown, AgentContext::k_reload, 0, 3},
    Item{AgentField::k_reload_4, Kind::k_countdown, AgentContext::k_reload, 0, 4},
    Item{AgentField::k_reload_5, Kind::k_countdown, AgentContext::k_reload, 0, 5},
    Item{AgentField::k_spin, Kind::k_duration, AgentContext::k_spin},
};

inline constexpr std::array k_arm_items = {
    Item{AgentField::k_arm_charge, Kind::k_duration, AgentContext::k_arm_charge},
    Item{AgentField::k_arm_cooldown, Kind::k_countdown, AgentContext::k_arm_cooldown},
    Item{AgentField::k_arm_item, Kind::k_number, AgentContext::k_arm_item},
    Item{AgentField::k_arm_weapon, Kind::k_number, AgentContext::k_arm_weapon},
    Item{AgentField::k_items_ready, Kind::k_number, AgentContext::k_items_ready},
    Item{AgentField::k_arm_refill, Kind::k_countdown, AgentContext::k_arm_refill},
};

inline constexpr std::array k_grapple_items = {
    Item{AgentField::k_grapple_phase, Kind::k_number, AgentContext::k_grapple_phase},
    Item{AgentField::k_grapple_target, Kind::k_number, AgentContext::k_grapple_target},
    Item{AgentField::k_grapple_target_id, Kind::k_number, AgentContext::k_grapple_target_id},
    Item{AgentField::k_grapple_length, Kind::k_number, AgentContext::k_grapple_length},
    Item{AgentField::k_grapple_anchor_x, Kind::k_number, AgentContext::k_grapple_anchor, 1},
    Item{AgentField::k_grapple_anchor_y, Kind::k_number, AgentContext::k_grapple_anchor, 0},
    Item{AgentField::k_grapple_anchor_z, Kind::k_number, AgentContext::k_grapple_anchor, 0},
    Item{AgentField::k_hook_velocity_x, Kind::k_number, AgentContext::k_hook_velocity},
    Item{AgentField::k_hook_velocity_y, Kind::k_number, AgentContext::k_hook_velocity},
    Item{AgentField::k_hook_velocity_z, Kind::k_number, AgentContext::k_hook_velocity},
    Item{AgentField::k_grapple_remaining, Kind::k_countdown, AgentContext::k_grapple_remaining},
    Item{AgentField::k_pivot_count, Kind::k_number, AgentContext::k_pivot_count},
    Item{AgentField::k_pivot0_kind, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot0_structure, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot0_feature, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot0_winding, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot0_wrapped, Kind::k_number, AgentContext::k_pivot_wrapped},
    Item{AgentField::k_pivot0_far_x, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot0_far_y, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot0_far_z, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot0_owner_x, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot0_owner_y, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot0_owner_z, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot1_kind, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot1_structure, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot1_feature, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot1_winding, Kind::k_number, AgentContext::k_pivot_meta},
    Item{AgentField::k_pivot1_wrapped, Kind::k_number, AgentContext::k_pivot_wrapped},
    Item{AgentField::k_pivot1_far_x, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot1_far_y, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot1_far_z, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot1_owner_x, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot1_owner_y, Kind::k_number, AgentContext::k_pivot_point},
    Item{AgentField::k_pivot1_owner_z, Kind::k_number, AgentContext::k_pivot_point},
};

inline constexpr std::array k_melee_items = {
    Item{AgentField::k_melee_swing, Kind::k_countdown, AgentContext::k_melee_swing},
    Item{AgentField::k_melee_cooldown, Kind::k_countdown, AgentContext::k_melee_cooldown},
    Item{AgentField::k_swing_yaw, Kind::k_number, AgentContext::k_swing_yaw},
    Item{AgentField::k_swing_pitch, Kind::k_number, AgentContext::k_swing_pitch},
    Item{AgentField::k_melee_deployed, Kind::k_flag, AgentContext::k_melee_deployed},
    Item{AgentField::k_has_deployed_at, Kind::k_flag, AgentContext::k_has_deployed_at},
    Item{AgentField::k_deployed_at, Kind::k_stamp, AgentContext::k_deployed_at},
};

inline constexpr std::array k_cooldown_items = {
    Item{AgentField::k_cooldown_0, Kind::k_countdown, AgentContext::k_cooldown, 0, 0},
    Item{AgentField::k_cooldown_1, Kind::k_countdown, AgentContext::k_cooldown, 0, 1},
    Item{AgentField::k_cooldown_2, Kind::k_countdown, AgentContext::k_cooldown, 0, 2},
    Item{AgentField::k_cooldown_3, Kind::k_countdown, AgentContext::k_cooldown, 0, 3},
    Item{AgentField::k_cooldown_4, Kind::k_countdown, AgentContext::k_cooldown, 0, 4},
    Item{AgentField::k_cooldown_5, Kind::k_countdown, AgentContext::k_cooldown, 0, 5},
};

/// \brief a + b, wrapping.
[[nodiscard]] constexpr std::int64_t wrapAdd(std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b));
}
/// \brief a - b, wrapping.
[[nodiscard]] constexpr std::int64_t wrapSubtract(std::int64_t a, std::int64_t b) {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b));
}

/// \brief The integer part of the square root of `n`. Pure.
[[nodiscard]] constexpr std::int64_t integerSqrt(std::uint32_t n) {
    std::uint32_t root = 0;
    for (std::uint32_t bit = std::uint32_t{1} << 30; bit != 0; bit >>= 2) {
        std::uint32_t const trial = root + bit;
        root >>= 1;
        if (n >= trial) {
            n -= trial;
            root += bit;
        }
    }
    return root;
}

/// \brief The state of one walkAgent call; the rules are on its members.
template <AgentCoder Coder>
class Walk {
   public:
    Walk(Coder& coder, AgentFields const& base, AgentFields& target, AgentHeads const& heads)
        : m_coder(coder), m_base(base), m_target(target), m_heads(heads) {
        if (heads.target.tick_ns > heads.base.tick_ns)
            m_elapsed = static_cast<std::uint64_t>(heads.target.tick_ns) -
                        static_cast<std::uint64_t>(heads.base.tick_ns);
    }

    /// \brief The whole walk, in the coded order.
    void run() {
        if (present(AgentField::k_form)) {
            flag(AgentField::k_form, AgentContext::k_form);
        } else {
            m_target[AgentField::k_form] = 1;
        }
        body();
        rest();
        gate(AgentContext::k_gate_identity, 0, k_identity_items);
        gate(AgentContext::k_gate_slots, 0, k_slot_items);
        gate(AgentContext::k_gate_arm, 0, k_arm_items);
        gate(AgentContext::k_gate_grapple, m_base[AgentField::k_grapple_phase] != 0 ? 1 : 0,
             k_grapple_items);
        gate(AgentContext::k_gate_melee, 0, k_melee_items);
        for (Item const& item : k_cooldown_items) code(item);
    }

   private:
    /// \brief The table's row of `f`.
    static constexpr AgentFieldRow const& row(AgentField f) {
        return k_agent_fields[static_cast<std::size_t>(f)];
    }

    /// \brief Whether the target's record holds `f`, by the fields coded so far.
    bool present(AgentField f) const {
        return isAgentFieldPresent(row(f).presence, m_heads.target.sections, m_target);
    }

    /// \brief Codes a flag as "differs from the base's value", which is also its context.
    void flag(AgentField f, AgentContext context) {
        std::int64_t const b = m_base[f];
        std::size_t const node = agentNode(context, static_cast<std::size_t>(b));
        m_target[f] = b ^ (m_coder.bit(node, m_target[f] != b) ? 1 : 0);
    }

    /// \brief Codes a flag as its own value.
    void plainFlag(AgentField f, std::size_t node) {
        m_target[f] = m_coder.bit(node, m_target[f] != 0) ? 1 : 0;
    }

    /// \brief Codes a leaf 0..15 of the 4-level tree of the value nodes at `node`.
    unsigned leaf(std::size_t node, unsigned value) {
        std::size_t i = 1;
        for (unsigned level = 4; level-- > 0;)
            i = 2 * i + (m_coder.bit(node + i, ((value >> level) & 1) != 0) ? 1 : 0);
        return static_cast<unsigned>(i - k_agent_value_nodes);
    }

    /// \brief Codes a number with bit length `length` >= 1: the bits below its top one.
    std::uint64_t belowTop(unsigned length, std::uint64_t value) {
        std::uint64_t const top = std::uint64_t{1} << (length - 1);
        return top | m_coder.raw(length - 1, value & (top - 1));
    }

    /// \brief Codes `f` as its difference to `predicted`, cut to the field's width, and returns
    ///   the bit length of the zigzagged difference (0: as predicted).
    /// \detail Bit "not 0"; then the bit length L as leaf L - 1 for L up to 15, else leaf 15 and
    ///   L - 16 in 6 bits; then the bits below the top one.
    /// \throws std::runtime_error on a bit length above 64.
    unsigned number(AgentField f, std::size_t node, std::int64_t predicted) {
        std::uint8_t const width = row(f).width;
        std::int64_t& t = m_target[f];
        std::uint64_t z =
            zigzag(signExtended(static_cast<std::uint64_t>(wrapSubtract(t, predicted)), width));
        if (!m_coder.bit(node, z != 0)) {
            t = signExtended(static_cast<std::uint64_t>(predicted), width);
            return 0;
        }
        auto length = static_cast<unsigned>(std::bit_width(z));
        unsigned const coded = leaf(node, std::min(length - 1, 15U));
        if (coded < 15) {
            length = coded + 1;
        } else {
            length = 16 + static_cast<unsigned>(m_coder.raw(6, length - 16));
            if (length > 64) throw std::runtime_error("agent walk: number too long");
        }
        z = belowTop(length, z);
        t = signExtended(static_cast<std::uint64_t>(wrapAdd(predicted, unzigzag(z))), width);
        return length;
    }

    /// \brief 1, or 2 for the countdown of a slot that is not `fields`' current one: how many
    ///   nanoseconds pass while it runs down by one.
    static std::int64_t rate(AgentFields const& fields, std::int8_t slot) {
        return slot == k_no_slot || fields[AgentField::k_current_slot] == slot ? 1 : 2;
    }

    /// \brief The remaining time the wire value `w` of a countdown stands for under `head`.
    static std::int64_t remainingTime(std::int64_t w, SnapshotHead const& head, std::int64_t k) {
        if (w == 0 || !hasSection(head.sections, SnapshotSections::k_expiry_ticks)) return w;
        return wrapSubtract(w, head.tick_ns) / k;
    }

    /// \brief The target's wire value of a countdown with `v` left.
    std::int64_t countdownWire(std::int64_t v, std::int64_t k) const {
        if (v == 0 || !hasSection(m_heads.target.sections, SnapshotSections::k_expiry_ticks))
            return v;
        std::uint64_t const span = static_cast<std::uint64_t>(v) * static_cast<std::uint64_t>(k);
        return wrapAdd(m_heads.target.tick_ns, static_cast<std::int64_t>(span));
    }

    /// \brief The base's remaining time of the countdown `item`.
    std::int64_t baseRemaining(Item const& item) const {
        return remainingTime(m_base[item.field], m_heads.base, rate(m_base, item.slot));
    }

    /// \brief The wire value expected of `item`: the base's value, or for a countdown the base's
    ///   remaining time less the elapsed time, not below 0.
    /// \pre for a slot's countdown the target holds its current slot.
    std::int64_t predict(Item const& item) const {
        if (item.kind != Kind::k_countdown) return m_base[item.field];
        std::int64_t const left = baseRemaining(item);
        std::int64_t const k = rate(m_target, item.slot);
        std::uint64_t const gone = m_elapsed / static_cast<std::uint64_t>(k);
        if (left <= 0 || static_cast<std::uint64_t>(left) <= gone) return 0;
        return countdownWire(static_cast<std::int64_t>(static_cast<std::uint64_t>(left) - gone), k);
    }

    /// \brief Codes a time: bit "not `predicted`"; then its length in units of k_time_unit_ns
    ///   plus one as leaf and raw bits, and the rest below a unit.
    /// \detail `v` is the target's time (read by an encoding coder only), `base_v` the base's,
    ///   whose rest is the expected one unless it is 0. `wire` turns a time into the field's
    ///   value. Leaf 15 is the wire value in 64 raw bits; the encoder takes it when the time is
    ///   negative, too long, or does not give the wire value back.
    template <class Wire>
    void time(AgentField f, std::size_t node, std::int64_t predicted, std::int64_t v,
              std::int64_t base_v, Wire const& wire) {
        std::int64_t& t = m_target[f];
        if (!m_coder.bit(node, t != predicted)) {
            t = predicted;
            return;
        }
        std::uint64_t units = 1;
        std::int64_t rest = 0;
        unsigned coded = 15;
        if constexpr (!Coder::k_decodes) {
            if (v >= 0 && wire(v) == t) {
                units = static_cast<std::uint64_t>(v / k_time_unit_ns) + 1;
                rest = v % k_time_unit_ns;
                coded = std::min(static_cast<unsigned>(std::bit_width(units)) - 1, 15U);
            }
        }
        coded = leaf(node, coded);
        if (coded == 15) {
            t = static_cast<std::int64_t>(m_coder.raw(64, static_cast<std::uint64_t>(t)));
            return;
        }
        units = belowTop(coded + 1, units);
        rest = timeRest(rest, base_v);
        t = wire(static_cast<std::int64_t>(units - 1) * k_time_unit_ns + rest);
    }

    /// \brief Codes the rest of a time below a unit: bit "not 0", bit "not the expected rest",
    ///   then 23 raw bits.
    std::int64_t timeRest(std::int64_t rest, std::int64_t base_v) {
        if (!m_coder.bit(agentNode(AgentContext::k_time_rest, 0), rest != 0)) return 0;
        std::int64_t expected = base_v % k_time_unit_ns;
        if (expected < 0) expected += k_time_unit_ns;
        if (expected == 0) expected = k_usual_time_rest_ns;
        if (!m_coder.bit(agentNode(AgentContext::k_time_rest, 1), rest != expected))
            return expected;
        return static_cast<std::int64_t>(m_coder.raw(23, static_cast<std::uint64_t>(rest)));
    }

    /// \brief Codes `item` by its kind; nothing when the target does not hold it.
    /// \throws std::runtime_error on a pivot count outside 0..k_rope_max_pivots.
    void code(Item const& item) {
        if (!present(item.field)) return;
        std::size_t const index = item.slot == k_no_slot                              ? item.index
                                  : m_target[AgentField::k_current_slot] == item.slot ? 1
                                                                                      : 0;
        std::int64_t const b = m_base[item.field];
        std::int64_t const t = m_target[item.field];
        std::size_t const node = agentNode(item.context, index);
        switch (item.kind) {
            case Kind::k_flag:
                flag(item.field, item.context);
                return;
            case Kind::k_number:
                number(item.field, node, b);
                if (item.field == AgentField::k_pivot_count &&
                    !isAgentFieldValue(item.field, m_target[item.field]))
                    throw std::runtime_error("agent walk: pivot count out of range");
                return;
            case Kind::k_countdown: {
                std::int64_t const k = rate(m_target, item.slot);
                time(item.field, node, predict(item), remainingTime(t, m_heads.target, k),
                     baseRemaining(item),
                     [this, k](std::int64_t v) { return countdownWire(v, k); });
                return;
            }
            case Kind::k_stamp: {
                std::int64_t const tick = m_heads.target.tick_ns;
                time(item.field, node, b, wrapSubtract(tick, t),
                     wrapSubtract(m_heads.base.tick_ns, b),
                     [tick](std::int64_t v) { return wrapSubtract(tick, v); });
                return;
            }
            case Kind::k_duration:
                time(item.field, node, b, t, b, [](std::int64_t v) { return v; });
                return;
        }
    }

    /// \brief Codes one bit "a field of `items` differs from its prediction", then the fields when
    ///   it is set; else every present one takes its prediction.
    void gate(AgentContext context, std::size_t index, std::span<Item const> items) {
        bool changed = false;
        if constexpr (!Coder::k_decodes) {
            changed = std::ranges::any_of(items, [this](Item const& item) {
                return present(item.field) && m_target[item.field] != predict(item);
            });
        }
        if (m_coder.bit(agentNode(context, index), changed)) {
            for (Item const& item : items) code(item);
        } else if constexpr (Coder::k_decodes) {
            for (Item const& item : items)
                if (present(item.field)) m_target[item.field] = predict(item);
        }
    }

    /// \brief The whole ticks a position is extrapolated over: none unless the target is after the
    ///   base by a whole number of ticks up to k_max_travel_ticks.
    std::optional<std::int64_t> travelTicks() const {
        constexpr auto k_tick = static_cast<std::uint64_t>(k_physics_tick_ns);
        if (m_elapsed == 0 || m_elapsed % k_tick != 0) return std::nullopt;
        std::uint64_t const ticks = m_elapsed / k_tick;
        if (ticks > static_cast<std::uint64_t>(k_max_travel_ticks)) return std::nullopt;
        return static_cast<std::int64_t>(ticks);
    }

    /// \brief The way of one axis over `ticks` while its velocity changes linearly from `from` to
    ///   `to`; 0 without ticks or with a velocity beyond k_max_wire_speed_mm_s.
    static std::int64_t travel(std::optional<std::int64_t> ticks, std::int64_t from,
                               std::int64_t to) {
        auto const slow = [](std::int64_t v) {
            return v >= -k_max_wire_speed_mm_s && v <= k_max_wire_speed_mm_s;
        };
        if (!ticks.has_value() || !slow(from) || !slow(to)) return 0;
        return ((*ticks - 1) * from + (*ticks + 1) * to) / (2 * k_ticks_per_second);
    }

    /// \brief Codes the motion flags, velocity, position, the owner-only fields and the three unit
    ///   vectors.
    void body() {
        std::size_t const base_motion = agentMotion(m_base);
        plainFlag(AgentField::k_grounded, agentNode(AgentContext::k_grounded, base_motion));
        auto const grounded = static_cast<std::size_t>(m_target[AgentField::k_grounded]);
        plainFlag(AgentField::k_jetting,
                  agentNode(AgentContext::k_jetting, base_motion + 8 * grounded));
        auto const jetting = static_cast<std::size_t>(m_target[AgentField::k_jetting]);
        plainFlag(AgentField::k_skiing,
                  agentNode(AgentContext::k_skiing, base_motion + 8 * grounded + 16 * jetting));
        plainFlag(AgentField::k_ski_locked,
                  agentNode(AgentContext::k_ski_locked,
                            static_cast<std::size_t>(2 * m_base[AgentField::k_ski_locked] +
                                                     m_target[AgentField::k_skiing])));

        std::size_t const motion = agentMotion(m_target) * k_agent_length_buckets;
        auto const velocity = [&](AgentField f, std::size_t node) {
            return number(f, node, m_base[f]);
        };
        unsigned const vx = velocity(AgentField::k_velocity_x,
                                     agentNode(AgentContext::k_velocity_x, agentMotion(m_target)));
        unsigned const vy =
            velocity(AgentField::k_velocity_y,
                     agentNode(AgentContext::k_velocity_y, motion + agentLengthBucket(vx)));
        velocity(AgentField::k_velocity_z, agentNode(AgentContext::k_velocity_z,
                                                     motion + agentLengthBucket(std::max(vx, vy))));

        std::optional<std::int64_t> const ticks = travelTicks();
        auto const position = [&](std::size_t axis, AgentContext context, unsigned before) {
            AgentField const f = agentFieldAfter(AgentField::k_position_x, axis);
            AgentField const v = agentFieldAfter(AgentField::k_velocity_x, axis);
            return number(f, agentNode(context, motion + agentLengthBucket(before)),
                          wrapAdd(m_base[f], travel(ticks, m_base[v], m_target[v])));
        };
        unsigned const px = position(0, AgentContext::k_position_x, vx);
        unsigned const py = position(1, AgentContext::k_position_y, px);
        position(2, AgentContext::k_position_z, std::max(px, py));

        if (m_target[AgentField::k_form] == 1) ownerBody();

        unitVector(AgentField::k_ski_normal_x, AgentField::k_skiing, true,
                   AgentContext::k_ski_normal_x);
        unitVector(AgentField::k_jet_dir_x, AgentField::k_jetting, true, AgentContext::k_jet_dir_x);
        unitVector(AgentField::k_ski_heading_x, AgentField::k_skiing, false,
                   AgentContext::k_ski_heading_x);
    }

    /// \brief Codes prev_position, predicted one tick of the target's velocity back, and the
    ///   drains.
    void ownerBody() {
        for (std::size_t axis = 0; axis < 3; ++axis)
            number(agentFieldAfter(AgentField::k_prev_position_x, axis),
                   agentNode(AgentContext::k_prev_position),
                   wrapSubtract(m_target[agentFieldAfter(AgentField::k_position_x, axis)],
                                m_target[agentFieldAfter(AgentField::k_velocity_x, axis)] /
                                    k_ticks_per_second));
        for (AgentField const f : {AgentField::k_ski_lock_drain, AgentField::k_jet_drain})
            number(f, agentNode(AgentContext::k_drain), m_base[f]);
    }

    /// \brief Codes the vector whose x is `first`, a unit vector times k_unit.
    /// \detail Predicted as the base's, or 0 when it is `cleared` while the target's flag `on` is
    ///   off. When x or y differs from that, z is predicted from the unit length, with the sign of
    ///   its first prediction, unless it is below k_unit / 10, where the rounding of x and y moves
    ///   it too far. The three contexts follow each other from `context_x` on.
    void unitVector(AgentField first, AgentField on, bool cleared, AgentContext context_x) {
        constexpr std::int64_t k_unit = 10'000;
        bool const is_on = m_target[on] != 0;
        std::size_t const state = !is_on ? 0 : m_base[on] != 0 ? 1 : 2;
        auto const context = [&](std::size_t axis) {
            return static_cast<AgentContext>(static_cast<std::size_t>(context_x) + axis);
        };
        std::array<std::int64_t, 3> predicted{};
        if (is_on || !cleared)
            for (std::size_t axis = 0; axis < 3; ++axis)
                predicted[axis] = m_base[agentFieldAfter(first, axis)];
        unsigned const dx = number(first, agentNode(context(0), state), predicted[0]);
        unsigned const dy =
            number(agentFieldAfter(first, 1),
                   agentNode(context(1), state * k_agent_length_buckets + agentLengthBucket(dx)),
                   predicted[1]);
        bool const moved = dx != 0 || dy != 0;
        if (moved) {
            std::int64_t const x = m_target[first];
            std::int64_t const y = m_target[agentFieldAfter(first, 1)];
            std::int64_t const left = std::max<std::int64_t>(k_unit * k_unit - x * x - y * y, 0);
            std::int64_t const z = integerSqrt(static_cast<std::uint32_t>(left));
            if (z >= k_unit / 10) predicted[2] = predicted[2] < 0 ? -z : z;
        }
        number(agentFieldAfter(first, 2), agentNode(context(2), 2 * state + (moved ? 1 : 0)),
               predicted[2]);
    }

    /// \brief Codes the fields outside the gates and the body, in table order but for last_damage,
    ///   which stands before armor and shield.
    void rest() {
        code({AgentField::k_shots, Kind::k_number, AgentContext::k_shots});
        code({AgentField::k_attach_work, Kind::k_number, AgentContext::k_attach_work});
        code({AgentField::k_jump_cooldown, Kind::k_countdown, AgentContext::k_jump_cooldown});
        code({AgentField::k_energy, Kind::k_number, AgentContext::k_energy,
              static_cast<std::uint8_t>(agentMotion(m_target))});
        code({AgentField::k_has_last_damage, Kind::k_flag, AgentContext::k_has_last_damage});
        code({AgentField::k_last_damage, Kind::k_stamp, AgentContext::k_last_damage});
        std::uint8_t const hurt =
            m_target[AgentField::k_last_damage] != m_base[AgentField::k_last_damage] ? 1 : 0;
        code({AgentField::k_armor, Kind::k_number, AgentContext::k_armor, hurt});
        code({AgentField::k_shield, Kind::k_number, AgentContext::k_shield, hurt});
        code({AgentField::k_spawn_hold, Kind::k_countdown, AgentContext::k_spawn_hold});
        code({AgentField::k_overcharge, Kind::k_countdown, AgentContext::k_overcharge});

        unsigned const yaw = number(AgentField::k_view_yaw, agentNode(AgentContext::k_view_yaw),
                                    m_base[AgentField::k_view_yaw]);
        number(AgentField::k_view_pitch,
               agentNode(AgentContext::k_view_pitch, agentLengthBucket(yaw)),
               m_base[AgentField::k_view_pitch]);
        if (present(AgentField::k_has_aim)) flag(AgentField::k_has_aim, AgentContext::k_has_aim);
        for (std::size_t axis = 0; axis < 3; ++axis)
            code({agentFieldAfter(AgentField::k_aim_x, axis), Kind::k_number, AgentContext::k_aim});
        code({AgentField::k_laser_on, Kind::k_flag, AgentContext::k_laser_on});
        held();
        code({AgentField::k_guided, Kind::k_flag, AgentContext::k_guided});
        code({AgentField::k_laser_warmup, Kind::k_duration, AgentContext::k_laser_warmup});
        code({AgentField::k_has_laser_mark, Kind::k_flag, AgentContext::k_has_laser_mark});
        code({AgentField::k_laser_mark, Kind::k_number, AgentContext::k_laser_mark});
    }

    /// \brief Codes the held controls: bit "changed", then a bit per control that flipped.
    void held() {
        std::int64_t const b = m_base[AgentField::k_held];
        std::int64_t& t = m_target[AgentField::k_held];
        std::size_t const moved = agentMotion(m_target) != agentMotion(m_base) ? 1 : 0;
        if (!m_coder.bit(agentNode(AgentContext::k_held_changed, moved), t != b)) {
            t = b;
            return;
        }
        std::int64_t const flips = t ^ b;
        std::int64_t coded = 0;
        for (unsigned i = 0; i < k_held_bits; ++i)
            if (m_coder.bit(agentNode(AgentContext::k_held_bit, i), ((flips >> i) & 1) != 0))
                coded |= std::int64_t{1} << i;
        t = b ^ coded;
    }

    static constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_physics_tick_ns;
    static constexpr unsigned k_held_bits = static_cast<unsigned>(
        k_agent_contexts[static_cast<std::size_t>(AgentContext::k_held_bit)].contexts);

    Coder& m_coder;
    AgentFields const& m_base;
    AgentFields& m_target;
    AgentHeads const& m_heads;
    /// Target tick minus base tick; 0 when the target is not after the base.
    std::uint64_t m_elapsed = 0;
};

}  // namespace agent_walk_detail

/// \brief Codes every field a record of `target` holds against `base` through `coder`.
/// \detail Coder is an AgentCoder: `static constexpr bool k_decodes`, `bool bit(std::size_t node,
///   bool value)` and `std::uint64_t raw(unsigned count, std::uint64_t value)` with count <= 64;
///   `node` is an index into AgentModel::p0. An encoding coder takes the value and returns it; a
///   decoding one ignores it and returns what it read. With a decoding coder `target` starts as
///   AgentFields{} and holds the result afterwards: whatever the coder returns (a `raw` below
///   2^count), readAgentFields cuts the record appendAgentRecord writes of it (sections of
///   heads.target) back into the same fields. With an encoding coder `target` is unchanged. Each
///   field is visited at most once, and nothing is allocated.
///   The heads and the values of base and target may hold any bits: all arithmetic wraps.
///
///   What a field is predicted from (an absent base field is 0; the elapsed time is the target
///   tick minus the base tick, 0 when the target is not after the base; all divisions truncate):
///   - position: the base's plus ((n - 1) * base velocity + (n + 1) * target velocity) / (2 * ticks
///     per second) for n elapsed ticks; the base's alone when the elapsed time is 0, no whole
///     number of ticks or more than k_max_travel_ticks, or when either velocity of the axis is
///     beyond k_max_wire_speed_mm_s;
///   - prev_position: the target's position minus its velocity / ticks per second;
///   - ski_normal and jet_dir: 0 when the target is not skiing or not jetting, else the base's;
///   - z of ski_normal, jet_dir and ski_heading, when x or y is not as predicted: with
///     r = floor(sqrt(10^8 - x^2 - y^2)), 0 for a negative number, it is r with the sign of the
///     prediction it has otherwise (0 counts as positive) when r >= 1000, else that prediction;
///   - a countdown (jump_cooldown, spawn_hold, overcharge, cooldowns, reloads, arm_cooldown,
///     arm_refill, grapple_remaining, melee_swing, melee_cooldown): the base's remaining time less
///     the elapsed time, or less half of it for a slot that is not the target's current one, and
///     not below 0. With k_expiry_ticks in a record's head its wire value w stands for the
///     remaining time (w - tick) / k, k being 2 for a slot that is not the record's current one
///     and 1 otherwise, and 0 stands for 0; without it w is the remaining time;
///   - every other field: the base's value.
///
///   How a field is written:
///   - a flag: one `bit`, whether it differs from the base's; for grounded, jetting, skiing and
///     ski_locked its value instead;
///   - held: one `bit`, whether it changed, then one per bit of k_agent_held_bits that flipped;
///   - a countdown, a stamp (last_damage, switched_at, deployed_at: the time since it) or a
///     duration (spin, arm_charge, laser_warmup): one `bit`, whether the wire value is not as
///     predicted; then the time in whole units of k_time_unit_ns and the rest below a unit. A time
///     that is negative, is 32767 units (163.8 s) or longer, or does not give the wire value back
///     goes as the wire value in 64 raw bits;
///   - any other number: one `bit`, whether it is not as predicted; then the bit length and the
///     bits of the zigzagged difference in the field's width.
///
///   Five groups have a gate, one `bit` that says whether any field of the group is not as
///   predicted; when none is, nothing else of the group is coded: identity (agent_id, suit, team,
///   loadout, hold_until_release), slots (current_slot, switched_at with its flag, magazines,
///   reloads, spin), arm (arm_charge to arm_refill), grapple (grapple_phase to the last pivot) and
///   melee (melee_swing to deployed_at).
/// \pre `base` and, when encoding, `target` came from readAgentFields, or `base` is AgentFields{}.
/// \throws std::runtime_error (decoding only) on a pivot count outside 0..k_rope_max_pivots or a
///   bit length above 64; whatever the coder throws.
template <class Coder>
void walkAgent(Coder& coder, AgentFields const& base, AgentFields& target,
               AgentHeads const& heads) {
    agent_walk_detail::Walk<Coder>(coder, base, target, heads).run();
}

}  // namespace unbound
