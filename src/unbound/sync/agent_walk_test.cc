/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/agent_walk.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/agent_fields.hpp"
#include "src/unbound/sync/agent_model.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/rope.hpp"

namespace unbound {
namespace {

using C = AgentContext;
using F = AgentField;
using S = SnapshotSections;
using Names = std::set<std::string_view>;

constexpr S k_net = S::k_per_viewer | S::k_expiry_ticks;
/// Countdowns as remaining times, always the owner's form.
constexpr S k_stream = S::k_loadouts;
constexpr S k_all_fields = k_net | S::k_loadouts;
constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_ticks_per_second = 1'000'000'000 / k_tick;
/// The base's tick: late enough for the time since a stamp to be as long as any test's.
constexpr std::int64_t k_base_tick_ns = 1'000'000'000'000;

// ---- what a walk codes ----

AgentContextFamily const& familyOf(std::size_t node) {
    auto const next =
        std::ranges::upper_bound(k_agent_contexts, node, {}, &AgentContextFamily::first);
    return *std::prev(next);
}

std::string_view nameOf(C context) {
    return k_agent_contexts.at(static_cast<std::size_t>(context)).name;
}

Names names(std::initializer_list<C> contexts) {
    Names all;
    for (C const context : contexts) all.insert(nameOf(context));
    return all;
}

/// An encoding coder that keeps every decision it is given.
struct Recorder {
    static constexpr bool k_decodes = false;
    std::vector<std::pair<std::size_t, bool>> bits;
    std::vector<std::pair<unsigned, std::uint64_t>> raws;

    bool bit(std::size_t node, bool value) {
        bits.emplace_back(node, value);
        return value;
    }
    std::uint64_t raw(unsigned count, std::uint64_t value) {
        raws.emplace_back(count, value);
        return value;
    }

    /// The families a decision was coded of.
    [[nodiscard]] Names coded() const {
        Names all;
        for (auto const& [node, value] : bits) all.insert(familyOf(node).name);
        return all;
    }

    /// \brief The families whose first bit says "not as predicted", gates included.
    /// \detail Without the flags coded as their value and the bits inside a held word or a time.
    [[nodiscard]] Names missed() const {
        static Names const k_others = names({C::k_grounded, C::k_jetting, C::k_skiing,
                                             C::k_ski_locked, C::k_held_bit, C::k_time_rest});
        Names all;
        for (auto const& [node, value] : bits) {
            AgentContextFamily const& family = familyOf(node);
            bool const first = (node - family.first) % family.nodes == 0;
            if (value && first && !k_others.contains(family.name)) all.insert(family.name);
        }
        return all;
    }

    /// The values written as 64 raw bits.
    [[nodiscard]] std::vector<std::int64_t> wholeWireValues() const {
        std::vector<std::int64_t> values;
        for (auto const& [count, value] : raws)
            if (count == 64) values.push_back(static_cast<std::int64_t>(value));
        return values;
    }
};

/// `fields` as their record holds them: absent ones 0, each cut to its width.
AgentFields cut(S sections, AgentFields const& fields) {
    std::vector<std::byte> record;
    appendAgentRecord(record, sections, fields);
    std::optional<AgentFields> const read = readAgentFields(sections, record);
    EXPECT_TRUE(read.has_value());
    return read.value_or(AgentFields{});
}

/// What the walk codes for `target`, `elapsed_ns` after `base`.
Recorder walk(S sections, AgentFields const& base, AgentFields const& target,
              std::int64_t elapsed_ns) {
    AgentHeads const heads{
        .base = {.sections = sections, .tick_ns = k_base_tick_ns},
        .target = {.sections = sections, .tick_ns = k_base_tick_ns + elapsed_ns}};
    AgentFields const from = cut(sections, base);
    AgentFields const to = cut(sections, target);
    AgentFields walked = to;
    Recorder recorder;
    walkAgent(recorder, from, walked, heads);
    EXPECT_EQ(walked, to) << "an encoding walk changed its target";
    return recorder;
}

/// An agent at rest in the owner's form, every other field 0.
AgentFields ownerAtRest() {
    AgentFields fields;
    fields[F::k_form] = 1;
    return fields;
}

// ---- position ----

using Axes = std::array<std::int64_t, 3>;
constexpr std::array k_position_contexts = {C::k_position_x, C::k_position_y, C::k_position_z};

void setAxes(AgentFields& fields, F x, Axes const& values) {
    for (std::size_t axis = 0; axis < values.size(); ++axis)
        fields[agentFieldAfter(x, axis)] = values.at(axis);
}

/// A public agent (no prev_position) at `position` with `velocity`.
AgentFields moving(Axes const& position, Axes const& velocity) {
    AgentFields fields;
    setAxes(fields, F::k_position_x, position);
    setAxes(fields, F::k_velocity_x, velocity);
    return fields;
}

/// Expects `position` to be what the walk predicts, and a millimetre more on an axis to be a miss
/// of that axis alone.
void expectPositionPredicted(AgentFields const& base, Axes const& position, Axes const& velocity,
                             std::int64_t elapsed_ns) {
    Names const velocities = names({C::k_velocity_x, C::k_velocity_y, C::k_velocity_z});
    EXPECT_EQ(walk(k_net, base, moving(position, velocity), elapsed_ns).missed(), velocities);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        Axes off = position;
        ++off.at(axis);
        Names want = velocities;
        want.insert(nameOf(k_position_contexts.at(axis)));
        EXPECT_EQ(walk(k_net, base, moving(off, velocity), elapsed_ns).missed(), want);
    }
}

constexpr Axes k_from = {1000, -2000, 3000};
constexpr Axes k_base_velocity = {12'345, -6789, 0};
constexpr Axes k_target_velocity = {12'399, -7001, -333};

std::int64_t travelled(std::int64_t ticks, std::int64_t base_velocity, std::int64_t velocity) {
    return ((ticks - 1) * base_velocity + (ticks + 1) * velocity) / (2 * k_ticks_per_second);
}

TEST(WalkAgentTest, APositionIsPredictedFromBothVelocitiesOverWholeTicks) {
    for (std::int64_t const ticks :
         {std::int64_t{1}, std::int64_t{2}, std::int64_t{15}, k_max_travel_ticks}) {
        SCOPED_TRACE(ticks);
        Axes want = k_from;
        for (std::size_t axis = 0; axis < 3; ++axis)
            want.at(axis) += travelled(ticks, k_base_velocity.at(axis), k_target_velocity.at(axis));
        expectPositionPredicted(moving(k_from, k_base_velocity), want, k_target_velocity,
                                ticks * k_tick);
    }
}

TEST(WalkAgentTest, APositionIsPredictedToStayWithoutAWholeNumberOfTicksInTheLimit) {
    for (std::int64_t const elapsed_ns :
         {std::int64_t{0}, -k_tick, k_tick + 1, (k_max_travel_ticks + 1) * k_tick}) {
        SCOPED_TRACE(elapsed_ns);
        expectPositionPredicted(moving(k_from, k_base_velocity), k_from, k_target_velocity,
                                elapsed_ns);
    }
}

TEST(WalkAgentTest, OnlyAnAxisFasterThanTheWireSpeedIsPredictedToStay) {
    constexpr std::int64_t k_ticks = 15;
    for (std::int64_t const sign : {1, -1}) {
        for (bool const in_base : {false, true}) {
            for (std::int64_t const beyond : {0, 1}) {
                SCOPED_TRACE(beyond);
                Axes base_velocity = k_base_velocity;
                Axes velocity = k_target_velocity;
                (in_base ? base_velocity : velocity).at(0) =
                    sign * (k_max_wire_speed_mm_s + beyond);
                Axes want = k_from;
                for (std::size_t axis = beyond == 0 ? 0 : 1; axis < 3; ++axis)
                    want.at(axis) += travelled(k_ticks, base_velocity.at(axis), velocity.at(axis));
                expectPositionPredicted(moving(k_from, base_velocity), want, velocity,
                                        k_ticks * k_tick);
            }
        }
    }
}

/// Sets prev_position to its prediction: one tick of the velocity behind the position.
void settlePrevPosition(AgentFields& fields) {
    for (std::size_t axis = 0; axis < 3; ++axis)
        fields[agentFieldAfter(F::k_prev_position_x, axis)] =
            fields[agentFieldAfter(F::k_position_x, axis)] -
            fields[agentFieldAfter(F::k_velocity_x, axis)] / k_ticks_per_second;
}

TEST(WalkAgentTest, ThePreviousPositionIsPredictedOneTickBehindTheTarget) {
    AgentFields target = ownerAtRest();
    setAxes(target, F::k_position_x, {500, 600, -700});
    setAxes(target, F::k_velocity_x, k_target_velocity);
    settlePrevPosition(target);
    std::string_view const context = nameOf(C::k_prev_position);
    EXPECT_FALSE(walk(k_net, ownerAtRest(), target, k_tick).missed().contains(context));
    for (std::size_t axis = 0; axis < 3; ++axis) {
        AgentFields off = target;
        ++off[agentFieldAfter(F::k_prev_position_x, axis)];
        EXPECT_TRUE(walk(k_net, ownerAtRest(), off, k_tick).missed().contains(context)) << axis;
    }
}

// ---- unit vectors ----

/// A unit vector, the flag without which it is predicted as 0, and its families.
struct UnitVector {
    F x;
    std::optional<F> flag;
    std::array<C, 3> contexts;
};
constexpr std::array<UnitVector, 3> k_unit_vectors = {{
    {F::k_ski_normal_x, F::k_skiing, {C::k_ski_normal_x, C::k_ski_normal_y, C::k_ski_normal_z}},
    {F::k_jet_dir_x, F::k_jetting, {C::k_jet_dir_x, C::k_jet_dir_y, C::k_jet_dir_z}},
    {F::k_ski_heading_x,
     std::nullopt,
     {C::k_ski_heading_x, C::k_ski_heading_y, C::k_ski_heading_z}},
}};

AgentFields withVector(UnitVector const& vector, bool flag, Axes const& value) {
    AgentFields fields;
    if (vector.flag.has_value()) fields[*vector.flag] = flag ? 1 : 0;
    setAxes(fields, vector.x, value);
    return fields;
}

TEST(WalkAgentTest, AUnitVectorIsPredictedAsTheBasesOrAsZeroWithoutItsFlag) {
    constexpr Axes k_value = {6000, 10, -7990};
    for (UnitVector const& vector : k_unit_vectors) {
        SCOPED_TRACE(nameOf(vector.contexts[0]));
        for (bool const base_on : {false, true}) {
            AgentFields const base = withVector(vector, base_on, k_value);
            EXPECT_EQ(walk(k_net, base, withVector(vector, true, k_value), k_tick).missed(),
                      Names{});
            if (!vector.flag.has_value()) continue;
            EXPECT_EQ(walk(k_net, base, withVector(vector, false, {}), k_tick).missed(), Names{});
        }
    }
}

TEST(WalkAgentTest, TheZOfAChangedUnitVectorIsPredictedFromItsLength) {
    /// x and y of the target, z of the base and the z predicted.
    struct Case {
        std::int64_t x;
        std::int64_t y;
        std::int64_t base_z;
        std::int64_t z;
    };
    // The sign of the base's z, 0 as positive; the last root that is long enough and the first that
    // is not; x and y beyond the unit length.
    constexpr std::array<Case, 6> k_cases = {{{6000, 0, 5, 8000},
                                              {6000, 0, -5, -8000},
                                              {6000, 0, 0, 8000},
                                              {9949, 125, -7, -1000},
                                              {9949, 132, -7, -7},
                                              {8000, 8000, 42, 42}}};
    for (UnitVector const& vector : k_unit_vectors) {
        SCOPED_TRACE(nameOf(vector.contexts[2]));
        Names const x_and_y = names({vector.contexts[0], vector.contexts[1]});
        Names all = x_and_y;
        all.insert(nameOf(vector.contexts[2]));
        for (Case const& c : k_cases) {
            SCOPED_TRACE(c.z);
            AgentFields const base = withVector(vector, true, {1, 1, c.base_z});
            auto const missed = [&](std::int64_t z) {
                return walk(k_net, base, withVector(vector, true, {c.x, c.y, z}), k_tick).missed();
            };
            EXPECT_EQ(missed(c.z), x_and_y);
            EXPECT_EQ(missed(c.z + 1), all);
        }
        if (!vector.flag.has_value()) continue;
        // Without the flag z is otherwise predicted as 0, so the base's sign does not count.
        AgentFields const base = withVector(vector, true, {1, 1, -5});
        EXPECT_EQ(walk(k_net, base, withVector(vector, false, {6000, 0, 8000}), k_tick).missed(),
                  names({vector.contexts[0]}));
    }
}

// ---- countdowns ----

struct Countdown {
    F field;
    C context;
    std::optional<C> gate = std::nullopt;
    std::optional<std::int64_t> slot = std::nullopt;
};
constexpr std::array<Countdown, 12> k_countdowns = {{
    {F::k_jump_cooldown, C::k_jump_cooldown},
    {F::k_spawn_hold, C::k_spawn_hold},
    {F::k_overcharge, C::k_overcharge},
    {F::k_cooldown_1, C::k_cooldown, std::nullopt, 1},
    {F::k_cooldown_5, C::k_cooldown, std::nullopt, 5},
    {F::k_reload_1, C::k_reload, C::k_gate_slots, 1},
    {F::k_reload_5, C::k_reload, C::k_gate_slots, 5},
    {F::k_arm_cooldown, C::k_arm_cooldown, C::k_gate_arm},
    {F::k_arm_refill, C::k_arm_refill, C::k_gate_arm},
    {F::k_grapple_remaining, C::k_grapple_remaining, C::k_gate_grapple},
    {F::k_melee_swing, C::k_melee_swing, C::k_gate_melee},
    {F::k_melee_cooldown, C::k_melee_cooldown, C::k_gate_melee},
}};

/// An agent holding `slot` with `left_ns` left on `countdown`, in a record at `tick_ns`.
AgentFields withCountdown(Countdown const& countdown, S sections, std::int64_t tick_ns,
                          std::int64_t slot, std::int64_t left_ns) {
    bool const half_rate = countdown.slot.has_value() && *countdown.slot != slot;
    AgentFields fields = ownerAtRest();
    fields[F::k_current_slot] = slot;
    fields[countdown.field] = left_ns;
    if (left_ns != 0 && hasSection(sections, S::k_expiry_ticks))
        fields[countdown.field] = tick_ns + (half_rate ? 2 : 1) * left_ns;
    return fields;
}

/// What is left of `left_ns` after `elapsed_ns` with `slot` in hand, as documented.
std::int64_t leftAfter(Countdown const& countdown, std::int64_t left_ns, std::int64_t elapsed_ns,
                       std::int64_t slot) {
    std::int64_t ran_ns = std::max<std::int64_t>(elapsed_ns, 0);
    if (countdown.slot.has_value() && *countdown.slot != slot) ran_ns /= 2;
    return std::max<std::int64_t>(left_ns - ran_ns, 0);
}

/// Expects `c` to be predicted to run down from every tested time, and a nanosecond more to miss.
void expectRunsDown(Countdown const& c, S sections, std::int64_t elapsed_ns, std::int64_t base_slot,
                    std::int64_t slot) {
    for (std::int64_t const left_ns : {0, 5, 66'666'667, 500'000'003}) {
        SCOPED_TRACE(left_ns);
        AgentFields const base = withCountdown(c, sections, k_base_tick_ns, base_slot, left_ns);
        auto const missed = [&](std::int64_t target_left_ns) {
            AgentFields const target =
                withCountdown(c, sections, k_base_tick_ns + elapsed_ns, slot, target_left_ns);
            return walk(sections, base, target, elapsed_ns).missed();
        };
        std::int64_t const want_ns = leftAfter(c, left_ns, elapsed_ns, slot);
        Names want;
        if (slot != base_slot) want = names({C::k_gate_slots, C::k_current_slot});
        EXPECT_EQ(missed(want_ns), want);
        want.insert(nameOf(c.context));
        if (c.gate.has_value()) want.insert(nameOf(*c.gate));
        EXPECT_EQ(missed(want_ns + 1), want);
    }
}

TEST(WalkAgentTest, ACountdownIsPredictedToRunDownAtHalfRateOffTheCurrentSlot) {
    for (Countdown const& c : k_countdowns) {
        for (S const sections : {k_net, k_stream}) {
            for (std::int64_t const elapsed_ns :
                 {-k_tick, std::int64_t{0}, k_tick, 15 * k_tick, std::int64_t{3'333'333}}) {
                for (std::int64_t const base_slot : {1, 2}) {
                    for (std::int64_t const slot : {1, 2}) {
                        SCOPED_TRACE(nameOf(c.context));
                        SCOPED_TRACE(elapsed_ns);
                        expectRunsDown(c, sections, elapsed_ns, base_slot, slot);
                    }
                }
            }
        }
    }
}

// ---- every other field ----

bool isBetween(F f, F first, F last) { return first <= f && f <= last; }

/// The gate of the group `f` is in.
std::optional<C> gateOf(F f) {
    if (f == F::k_agent_id || f == F::k_hold_until_release ||
        isBetween(f, F::k_suit, F::k_loadout_5))
        return C::k_gate_identity;
    if (f == F::k_spin || isBetween(f, F::k_current_slot, F::k_switched_at) ||
        isBetween(f, F::k_magazine_0, F::k_reload_5))
        return C::k_gate_slots;
    if (isBetween(f, F::k_arm_charge, F::k_arm_refill)) return C::k_gate_arm;
    if (isBetween(f, F::k_grapple_phase, F::k_pivot1_owner_z)) return C::k_gate_grapple;
    if (isBetween(f, F::k_melee_swing, F::k_deployed_at)) return C::k_gate_melee;
    return std::nullopt;
}

Names const& gates() {
    static Names const k_gates = names(
        {C::k_gate_identity, C::k_gate_slots, C::k_gate_arm, C::k_gate_grapple, C::k_gate_melee});
    return k_gates;
}

/// The form, the flags coded as their value and the unit vectors, which have tests of their own.
bool isTestedApart(F f) {
    return f == F::k_form || f == F::k_grounded || f == F::k_ski_locked ||
           isBetween(f, F::k_ski_normal_x, F::k_ski_normal_z) ||
           isBetween(f, F::k_jetting, F::k_ski_heading_z);
}

/// \brief An agent with every optional part, prev_position as predicted, no countdown and else a
///   value of its own in every field not tested apart.
AgentFields settledAgent(bool owner) {
    AgentFields fields;
    for (std::size_t i = 0; i < k_agent_field_count; ++i) {
        AgentFieldRow const& row = k_agent_fields.at(i);
        if (isTestedApart(row.field)) continue;
        fields[row.field] = row.flag ? 1 : signExtended(37 * i * i + 11, row.width);
    }
    for (F const f :
         {F::k_jump_cooldown, F::k_spawn_hold, F::k_overcharge, F::k_arm_cooldown, F::k_arm_refill,
          F::k_grapple_remaining, F::k_melee_swing, F::k_melee_cooldown})
        fields[f] = 0;
    for (F f = F::k_cooldown_0; f <= F::k_cooldown_5; f = agentFieldAfter(f, 1)) fields[f] = 0;
    for (F f = F::k_reload_0; f <= F::k_reload_5; f = agentFieldAfter(f, 1)) fields[f] = 0;
    fields[F::k_form] = owner ? 1 : 0;
    fields[F::k_held] = 0b101'0101'0101;
    fields[F::k_pivot_count] = k_rope_max_pivots;
    fields[F::k_current_slot] = 2;
    settlePrevPosition(fields);
    return fields;
}

TEST(WalkAgentTest, AFieldChangedAloneIsTheOnlyMissAndOpensTheGateOfItsGroup) {
    for (bool const owner : {false, true}) {
        AgentFields const base = settledAgent(owner);
        for (AgentFieldRow const& row : k_agent_fields) {
            if (isTestedApart(row.field)) continue;
            if (!isAgentFieldPresent(row.presence, k_all_fields, base)) continue;
            SCOPED_TRACE(row.name);
            AgentFields target = base;
            std::int64_t& value = target[row.field];
            if (row.flag || row.field == F::k_held) {
                value ^= 1;
            } else if (row.field == F::k_pivot_count) {
                --value;
            } else {
                ++value;
            }
            if (!isBetween(row.field, F::k_prev_position_x, F::k_prev_position_z))
                settlePrevPosition(target);
            Names fields = walk(k_all_fields, base, target, 0).missed();
            Names open;
            for (std::string_view const gate : gates())
                if (fields.erase(gate) != 0) open.insert(gate);
            EXPECT_EQ(fields.size(), 1U) << testing::PrintToString(fields);
            std::optional<C> const gate = gateOf(row.field);
            EXPECT_EQ(open, gate.has_value() ? names({*gate}) : Names{});
        }
    }
}

TEST(WalkAgentTest, AnUnchangedAgentMissesNothingAndCodesNoFieldBehindAGate) {
    Names const behind_gates =
        names({C::k_agent_id,        C::k_suit,           C::k_team,
               C::k_loadout,         C::k_current_slot,   C::k_hold_until_release,
               C::k_has_switched_at, C::k_switched_at,    C::k_magazine,
               C::k_reload,          C::k_spin,           C::k_arm_charge,
               C::k_arm_cooldown,    C::k_arm_item,       C::k_arm_weapon,
               C::k_items_ready,     C::k_arm_refill,     C::k_grapple_phase,
               C::k_grapple_target,  C::k_grapple_length, C::k_grapple_target_id,
               C::k_grapple_anchor,  C::k_hook_velocity,  C::k_grapple_remaining,
               C::k_pivot_count,     C::k_pivot_meta,     C::k_pivot_wrapped,
               C::k_pivot_point,     C::k_melee_swing,    C::k_melee_cooldown,
               C::k_swing_yaw,       C::k_swing_pitch,    C::k_melee_deployed,
               C::k_has_deployed_at, C::k_deployed_at});
    AgentFields const agent = settledAgent(true);
    Recorder const recorder = walk(k_all_fields, agent, agent, 0);
    EXPECT_EQ(recorder.missed(), Names{});
    EXPECT_TRUE(recorder.raws.empty());
    Names const coded = recorder.coded();
    for (std::string_view const gate : gates()) EXPECT_TRUE(coded.contains(gate)) << gate;
    for (std::string_view const name : behind_gates) EXPECT_FALSE(coded.contains(name)) << name;
}

// ---- how a field is written ----

TEST(WalkAgentTest, TheMotionFlagsAreCodedAsTheirValue) {
    constexpr std::array<std::pair<F, C>, 4> k_flags = {{{F::k_grounded, C::k_grounded},
                                                         {F::k_jetting, C::k_jetting},
                                                         {F::k_skiing, C::k_skiing},
                                                         {F::k_ski_locked, C::k_ski_locked}}};
    for (auto const& [field, context] : k_flags) {
        for (std::int64_t const before : {0, 1}) {
            for (std::int64_t const after : {0, 1}) {
                AgentFields base;
                base[field] = before;
                AgentFields target;
                target[field] = after;
                std::vector<bool> coded;
                for (auto const& [node, value] : walk(k_net, base, target, k_tick).bits)
                    if (familyOf(node).context == context) coded.push_back(value);
                EXPECT_EQ(coded, std::vector<bool>{after == 1}) << nameOf(context) << before;
            }
        }
    }
}

TEST(WalkAgentTest, AChangedHeldWordIsCodedAsItsFlippedBits) {
    AgentFields base;
    base[F::k_held] = 0b1001;
    for (unsigned flipped = 0; flipped < k_agent_held_bits; ++flipped) {
        AgentFields target = base;
        target[F::k_held] ^= std::int64_t{1} << flipped;
        std::set<std::size_t> nodes;
        for (auto const& [node, value] : walk(k_net, base, target, k_tick).bits)
            if (value && familyOf(node).context == C::k_held_bit) nodes.insert(node);
        EXPECT_EQ(nodes, std::set{agentNode(C::k_held_bit, flipped)});
    }
}

TEST(WalkAgentTest, ADifferenceIsTakenInTheWidthOfItsField) {
    for (F const f : {F::k_magazine_0, F::k_view_yaw, F::k_armor, F::k_shots}) {
        std::uint8_t const width = k_agent_fields.at(static_cast<std::size_t>(f)).width;
        std::uint64_t const top = std::uint64_t{1} << (8 * width - 1);
        auto const coded = [f](std::int64_t from, std::int64_t to) {
            AgentFields base;
            base[f] = from;
            AgentFields target;
            target[f] = to;
            Recorder const recorder = walk(k_net, base, target, k_tick);
            return std::pair(recorder.bits, recorder.raws);
        };
        // From the least to the greatest value is one down.
        EXPECT_EQ(coded(signExtended(top, width), signExtended(top - 1, width)), coded(1, 0));
        EXPECT_NE(coded(1, 0), coded(0, 1));
    }
}

/// The first time too long to be coded in units.
constexpr std::int64_t k_too_long_ns = 32'767 * k_time_unit_ns;

TEST(WalkAgentTest, ATimeGoesWholeWhenItIsNegativeOrTooLong) {
    struct Case {
        std::int64_t time_ns;
        bool whole;
    };
    constexpr std::array<Case, 6> k_cases = {{{1, false},
                                              {k_time_unit_ns, false},
                                              {k_too_long_ns - 1, false},
                                              {k_too_long_ns, true},
                                              {k_too_long_ns + 1, true},
                                              {-1, true}}};
    auto const expect_wire = [](F field, std::int64_t wire, bool whole) {
        AgentFields base;
        base[F::k_has_last_damage] = 1;
        base[F::k_has_switched_at] = 1;
        base[F::k_has_deployed_at] = 1;
        AgentFields target = base;
        target[field] = wire;
        std::vector<std::int64_t> want;
        if (whole) want.push_back(wire);
        EXPECT_EQ(walk(k_net, base, target, 0).wholeWireValues(), want)
            << k_agent_fields.at(static_cast<std::size_t>(field)).name;
    };
    for (Case const& c : k_cases) {
        SCOPED_TRACE(c.time_ns);
        for (F const duration : {F::k_spin, F::k_arm_charge, F::k_laser_warmup})
            expect_wire(duration, c.time_ns, c.whole);
        for (F const stamp : {F::k_last_damage, F::k_switched_at, F::k_deployed_at})
            expect_wire(stamp, k_base_tick_ns - c.time_ns, c.whole);
        for (F const countdown : {F::k_jump_cooldown, F::k_melee_swing})
            expect_wire(countdown, k_base_tick_ns + c.time_ns, c.whole);
    }
}

TEST(WalkAgentTest, ACountdownThatItsRemainingTimeDoesNotGiveBackGoesWhole) {
    auto const whole = [](F field, std::int64_t wire) {
        AgentFields target;
        target[field] = wire;
        return walk(k_net, AgentFields{}, target, 0).wholeWireValues();
    };
    // Nothing left is written as 0, not as the record's tick.
    EXPECT_EQ(whole(F::k_jump_cooldown, k_base_tick_ns), std::vector{k_base_tick_ns});
    // Off the current slot (0) an expiry is an even number of nanoseconds away.
    std::int64_t const even = k_base_tick_ns + 2 * k_time_unit_ns;
    EXPECT_TRUE(whole(F::k_cooldown_1, even).empty());
    EXPECT_EQ(whole(F::k_cooldown_1, even + 1), std::vector{even + 1});
    EXPECT_TRUE(whole(F::k_cooldown_0, even + 1).empty());
}

}  // namespace
}  // namespace unbound
