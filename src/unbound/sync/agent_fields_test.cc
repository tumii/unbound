/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/agent_fields.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using F = AgentField;
using S = SnapshotSections;

constexpr std::string_view k_missing_field =
    "a field was added to the agent record; give it a row in k_agent_fields, a place in walkAgent, "
    "and rebuild the table (bazel run //tools/entry_tables -- train)";

/// Every combination of the three section bits that bear on an agent record.
std::vector<S> recordSections() {
    std::vector<S> all;
    for (unsigned i = 0; i < 8; ++i) {
        S sections = S::k_agents_only;
        if ((i & 1) != 0) sections = sections | S::k_per_viewer;
        if ((i & 2) != 0) sections = sections | S::k_loadouts;
        if ((i & 4) != 0) sections = sections | S::k_expiry_ticks;
        all.push_back(sections);
    }
    return all;
}

/// Which optional parts of an agent are there.
struct Parts {
    bool last_damage = true;
    bool switched_at = true;
    bool deployed_at = true;
    bool aim = true;
    bool laser_mark = true;
    std::uint8_t pivots = k_rope_max_pivots;
};

/// Agents 1 and 2, both with `parts`.
WorldState worldWith(Parts const& parts) {
    WorldState w;
    w.tick = tickFromNanos(100 * k_test_tick_ns);
    w.agents.push_back(makeAgent(0.0, 3000.0, 1));
    w.agents.push_back(makeAgent(4000.0, 3500.0, 2));
    for (PlayerState& a : w.agents) {
        if (parts.last_damage) a.live.vitals.last_damage = tickFromNanos(3 * k_test_tick_ns);
        if (parts.switched_at) a.live.slots.switched_at = tickFromNanos(5 * k_test_tick_ns);
        if (parts.deployed_at) a.live.melee.deployed_at = tickFromNanos(7 * k_test_tick_ns);
        if (parts.aim) a.live.look.aim_target = Vec3Point<ExactLength>{12 * mm, -5 * mm, 43 * mm};
        if (parts.laser_mark) a.live.look.laser_mark = 2;
        a.live.grapple.pivot_count = parts.pivots;
    }
    return w;
}

/// Every optional part there or not, with every pivot count.
std::vector<Parts> allParts() {
    std::vector<Parts> all;
    for (unsigned i = 0; i < 32; ++i) {
        for (std::uint8_t n = 0; n <= k_rope_max_pivots; ++n) {
            all.push_back({.last_damage = (i & 1) != 0,
                           .switched_at = (i & 2) != 0,
                           .deployed_at = (i & 4) != 0,
                           .aim = (i & 8) != 0,
                           .laser_mark = (i & 16) != 0,
                           .pivots = n});
        }
    }
    return all;
}

/// The records of agents 1 (the owner) and 2 (public with k_per_viewer).
std::vector<SnapshotRecord> agentRecords(WorldState const& w, S sections) {
    return snapshotRecords(w, sections, nullptr, 1)
        .sections[static_cast<std::size_t>(RecordSection::k_agents)];
}

constexpr S k_every_field = S::k_per_viewer | S::k_expiry_ticks | S::k_loadouts;

/// An owner record with every optional part and every section bit.
Bytes fullRecord() { return agentRecords(worldWith({}), k_every_field).at(0).bytes; }

/// Where `f` stands in fullRecord().
std::size_t offsetInFullRecord(F f) {
    std::size_t offset = 0;
    for (AgentFieldRow const& row : k_agent_fields) {
        if (row.field == f) break;
        offset += row.width;
    }
    return offset;
}

// ---- the table ----

TEST(AgentFieldTableTest, RowsStandAtTheirEnumeratorWithUniqueNamesWithoutSpaces) {
    std::set<std::string_view> names;
    for (std::size_t i = 0; i < k_agent_fields.size(); ++i) {
        AgentFieldRow const& row = k_agent_fields.at(i);
        EXPECT_EQ(static_cast<std::size_t>(row.field), i) << row.name;
        EXPECT_FALSE(row.name.empty()) << i;
        EXPECT_EQ(row.name.find_first_of(" \n"), std::string_view::npos) << row.name;
        EXPECT_TRUE(names.insert(row.name).second) << row.name;
    }
}

TEST(AgentFieldTableTest, EveryAgentRecordIsCutAsItsLayoutAndWrittenBack) {
    for (Parts const& parts : allParts()) {
        WorldState const w = worldWith(parts);
        for (S const sections : recordSections()) {
            std::vector<std::pair<S, Bytes>> cases;
            for (SnapshotRecord const& r : agentRecords(w, sections))
                cases.emplace_back(sections, r.bytes);
            std::optional<SnapshotRecord> const owner = ownerAgentRecord(w, sections, 2);
            ASSERT_TRUE(owner.has_value());
            cases.emplace_back(sections | S::k_per_viewer, owner->bytes);
            for (auto const& [cut_sections, record] : cases) {
                std::optional<AgentRecordLayout> const layout =
                    agentRecordLayout(cut_sections, record);
                ASSERT_TRUE(layout.has_value());
                std::optional<AgentFields> const fields = readAgentFields(cut_sections, record);
                ASSERT_TRUE(fields.has_value()) << k_missing_field;
                std::vector<int> want;
                for (WireField const& f : layout->fields) want.push_back(f.width);
                std::vector<int> widths;
                for (AgentFieldRow const& row : k_agent_fields) {
                    if (isAgentFieldPresent(row.presence, cut_sections, *fields))
                        widths.push_back(row.width);
                }
                ASSERT_EQ(widths, want) << k_missing_field;

                Bytes back;
                appendAgentRecord(back, cut_sections, *fields);
                ASSERT_EQ(back, record);
                EXPECT_EQ(agentRecordSize(cut_sections, *fields), record.size());
            }
        }
    }
}

TEST(AgentFieldTableTest, ARecordWithEveryFieldIsTheLongestOne) {
    EXPECT_EQ(fullRecord().size(), k_max_agent_record_bytes);
}

// ---- readAgentFields: values ----

/// A change to an agent and the fields it must show in.
struct Change {
    std::function<void(PlayerState&)> apply;
    std::set<F> fields;
};

TEST(ReadAgentFieldsTest, AChangeOfTheStateShowsInTheFieldsNamedAfterIt) {
    static Vec3Point<ExactLength> const k_point{101 * mm, 102 * mm, 103 * mm};
    std::vector<Change> const changes = {
        {[](PlayerState& a) { ++a.live.projectiles_spawned; }, {F::k_shots}},
        {[](PlayerState& a) { a.spawn.suit_type = suit::SuitType::k_heavy; }, {F::k_suit}},
        {[](PlayerState& a) { a.spawn.team_id = 2; }, {F::k_team}},
        {[](PlayerState& a) { a.spawn.loadout.weapons[3] = weapon::WeaponType::k_chaingun_s; },
         {F::k_loadout_3}},
        {[](PlayerState& a) { a.live.body.position = k_point; },
         {F::k_position_x, F::k_position_y, F::k_position_z}},
        {[](PlayerState& a) { a.live.body.prev_position = k_point; },
         {F::k_prev_position_x, F::k_prev_position_y, F::k_prev_position_z}},
        {[](PlayerState& a) { a.live.body.velocity.y = 77 * mm / s; }, {F::k_velocity_y}},
        {[](PlayerState& a) { a.live.body.grounded = true; }, {F::k_grounded}},
        {[](PlayerState& a) { a.live.body.ski_normal.x = 0.5; }, {F::k_ski_normal_x}},
        {[](PlayerState& a) { a.live.body.ski_lock_drain_millis = 9; }, {F::k_ski_lock_drain}},
        {[](PlayerState& a) { a.live.body.jet_drain_millis = 9; }, {F::k_jet_drain}},
        {[](PlayerState& a) { a.live.body.jetting = true; }, {F::k_jetting}},
        {[](PlayerState& a) { a.live.body.jet_thrust_dir.y = 0.5; }, {F::k_jet_dir_y}},
        {[](PlayerState& a) { a.live.body.skiing = true; }, {F::k_skiing}},
        {[](PlayerState& a) { a.live.body.ski_heading.z = 0.5; }, {F::k_ski_heading_z}},
        {[](PlayerState& a) { a.live.body.ski_locked = true; }, {F::k_ski_locked}},
        {[](PlayerState& a) { a.live.body.attach_work_mm_s = 9; }, {F::k_attach_work}},
        {[](PlayerState& a) { a.live.body.jump_cooldown_remaining = 9 * ns; },
         {F::k_jump_cooldown}},
        {[](PlayerState& a) { ++a.live.vitals.energy; }, {F::k_energy}},
        {[](PlayerState& a) { ++a.live.vitals.armor; }, {F::k_armor}},
        {[](PlayerState& a) { ++a.live.vitals.shield; }, {F::k_shield}},
        {[](PlayerState& a) { a.live.vitals.last_damage = tickFromNanos(9); }, {F::k_last_damage}},
        {[](PlayerState& a) { a.live.vitals.spawn_hold_remaining_ns = 9 * ns; }, {F::k_spawn_hold}},
        {[](PlayerState& a) { a.live.vitals.overcharge_remaining_ns = 9 * ns; }, {F::k_overcharge}},
        {[](PlayerState& a) { a.spawn.hold_until_release = true; }, {F::k_hold_until_release}},
        {[](PlayerState& a) { a.live.slots.switched_at = tickFromNanos(9); }, {F::k_switched_at}},
        {[](PlayerState& a) { a.live.slots.cooldown_remaining[2] = 9 * ns; }, {F::k_cooldown_2}},
        {[](PlayerState& a) { a.live.slots.magazine_rounds[4] = 9; }, {F::k_magazine_4}},
        {[](PlayerState& a) { a.live.slots.magazine_reload_remaining[5] = 9 * ns; },
         {F::k_reload_5}},
        {[](PlayerState& a) { a.live.slots.spin_ns = 9 * ns; }, {F::k_spin}},
        {[](PlayerState& a) { a.live.arm.charge_ns = 9 * ns; }, {F::k_arm_charge}},
        {[](PlayerState& a) { a.live.arm.cooldown_remaining = 9 * ns; }, {F::k_arm_cooldown}},
        {[](PlayerState& a) { ++a.live.arm.items_ready; }, {F::k_items_ready}},
        {[](PlayerState& a) { a.live.arm.refill_remaining_ns = 9 * ns; }, {F::k_arm_refill}},
        {[](PlayerState& a) { a.live.grapple.phase = GrapplePhase::k_flying; },
         {F::k_grapple_phase}},
        {[](PlayerState& a) { a.live.grapple.target = GrappleTargetKind::k_agent; },
         {F::k_grapple_target}},
        {[](PlayerState& a) { a.live.grapple.target_id = 9; }, {F::k_grapple_target_id}},
        {[](PlayerState& a) { a.live.grapple.attach_length_mm = 9; }, {F::k_grapple_length}},
        {[](PlayerState& a) { a.live.grapple.anchor = k_point; },
         {F::k_grapple_anchor_x, F::k_grapple_anchor_y, F::k_grapple_anchor_z}},
        {[](PlayerState& a) { a.live.grapple.hook_velocity.z = 9 * mm / s; },
         {F::k_hook_velocity_z}},
        {[](PlayerState& a) { a.live.grapple.remaining_ns = 9 * ns; }, {F::k_grapple_remaining}},
        {[](PlayerState& a) { a.live.grapple.pivots[0].structure = 9; }, {F::k_pivot0_structure}},
        {[](PlayerState& a) { a.live.grapple.pivots[1].wrapped_urad = 9; }, {F::k_pivot1_wrapped}},
        {[](PlayerState& a) { a.live.grapple.pivots[1].owner_point = k_point; },
         {F::k_pivot1_owner_x, F::k_pivot1_owner_y, F::k_pivot1_owner_z}},
        {[](PlayerState& a) { a.live.melee.swing_remaining_ns = 9 * ns; }, {F::k_melee_swing}},
        {[](PlayerState& a) { a.live.melee.cooldown_remaining = 9 * ns; }, {F::k_melee_cooldown}},
        {[](PlayerState& a) { a.live.melee.swing_yaw = 9; }, {F::k_swing_yaw}},
        {[](PlayerState& a) { a.live.melee.swing_pitch = -9; }, {F::k_swing_pitch}},
        {[](PlayerState& a) { a.live.melee.deployed = true; }, {F::k_melee_deployed}},
        {[](PlayerState& a) { a.live.melee.deployed_at = tickFromNanos(9); }, {F::k_deployed_at}},
        {[](PlayerState& a) { a.live.look.view_yaw = 9; }, {F::k_view_yaw}},
        {[](PlayerState& a) { a.live.look.view_pitch = -9; }, {F::k_view_pitch}},
        {[](PlayerState& a) { a.live.look.aim_target = k_point; },
         {F::k_aim_x, F::k_aim_y, F::k_aim_z}},
        {[](PlayerState& a) { a.live.look.laser_on = true; }, {F::k_laser_on}},
        {[](PlayerState& a) { a.live.look.held.fire_held = true; }, {F::k_held}},
        {[](PlayerState& a) { a.live.look.guided = true; }, {F::k_guided}},
        {[](PlayerState& a) { a.live.look.laser_warmup_ns = 9 * ns; }, {F::k_laser_warmup}},
        {[](PlayerState& a) { a.live.look.laser_mark = 9; }, {F::k_laser_mark}},
    };
    WorldState const before = worldWith({});
    std::optional<AgentFields> const base = readAgentFields(k_every_field, fullRecord());
    ASSERT_TRUE(base.has_value());
    for (Change const& change : changes) {
        std::string_view const name =
            k_agent_fields.at(static_cast<std::size_t>(*change.fields.begin())).name;
        WorldState after = before;
        change.apply(after.agents[0]);
        std::optional<AgentFields> const fields =
            readAgentFields(k_every_field, agentRecords(after, k_every_field).at(0).bytes);
        ASSERT_TRUE(fields.has_value()) << name;
        std::set<F> changed;
        for (AgentFieldRow const& row : k_agent_fields)
            if ((*base)[row.field] != (*fields)[row.field]) changed.insert(row.field);
        EXPECT_EQ(changed, change.fields) << name;
    }
}

TEST(ReadAgentFieldsTest, AbsentFieldsAreZeroAndTheFormIsOneWithoutAFormByte) {
    WorldState const w = worldWith({.aim = false, .pivots = 1});
    for (S const sections : recordSections()) {
        for (SnapshotRecord const& r : agentRecords(w, sections)) {
            std::optional<AgentFields> const fields = readAgentFields(sections, r.bytes);
            ASSERT_TRUE(fields.has_value());
            bool const owner = !hasSection(sections, S::k_per_viewer) || r.key == 1;
            EXPECT_EQ((*fields)[F::k_form], owner ? 1 : 0);
            for (AgentFieldRow const& row : k_agent_fields) {
                if (row.field == F::k_form) continue;
                if (isAgentFieldPresent(row.presence, sections, *fields)) continue;
                EXPECT_EQ((*fields)[row.field], 0) << row.name;
            }
        }
    }
}

// ---- readAgentFields: rejects ----

TEST(ReadAgentFieldsTest, AnEmptyShortOrLongRecordDoesNotFit) {
    for (S const sections : recordSections()) {
        EXPECT_EQ(readAgentFields(sections, {}), std::nullopt);
        for (SnapshotRecord const& r : agentRecords(worldWith({}), sections)) {
            std::span<std::byte const> const record(r.bytes);
            EXPECT_EQ(readAgentFields(sections, record.first(record.size() - 1)), std::nullopt);
            Bytes longer = r.bytes;
            longer.push_back(std::byte{0});
            EXPECT_EQ(readAgentFields(sections, longer), std::nullopt);
        }
    }
}

TEST(ReadAgentFieldsTest, AnyFlagByteOfTwoDoesNotFit) {
    for (AgentFieldRow const& row : k_agent_fields) {
        if (!row.flag) continue;
        Bytes bad = fullRecord();
        bad.at(offsetInFullRecord(row.field)) = std::byte{2};
        EXPECT_EQ(readAgentFields(k_every_field, bad), std::nullopt) << row.name;
    }
}

TEST(ReadAgentFieldsTest, HeldFitsUpToBitTen) {
    std::size_t const high_byte = offsetInFullRecord(F::k_held) + 1;
    Bytes record = fullRecord();
    record.at(high_byte) = std::byte{0b0000'0111};
    EXPECT_TRUE(readAgentFields(k_every_field, record).has_value());
    for (unsigned bit = 3; bit < 8; ++bit) {
        record.at(high_byte) = std::byte{1} << bit;
        EXPECT_EQ(readAgentFields(k_every_field, record), std::nullopt) << bit + 8;
    }
    for (unsigned bit = 0; bit < 16; ++bit) {
        record.at(high_byte - 1) = static_cast<std::byte>((1U << bit) & 0xFF);
        record.at(high_byte) = static_cast<std::byte>((1U << bit) >> 8);
        if (!agentRecordLayout(k_every_field, record).has_value()) continue;
        EXPECT_TRUE(readAgentFields(k_every_field, record).has_value())
            << "held bit " << bit << ": " << k_missing_field;
    }
}

TEST(ReadAgentFieldsTest, APivotCountAboveTheMostPivotsDoesNotFit) {
    for (unsigned const count : {k_rope_max_pivots + 1U, 128U, 255U}) {
        Bytes bad = fullRecord();
        bad.at(offsetInFullRecord(F::k_pivot_count)) = static_cast<std::byte>(count);
        EXPECT_EQ(readAgentFields(k_every_field, bad), std::nullopt) << count;
    }
}

// ---- appendAgentRecord ----

TEST(AppendAgentRecordTest, WideValuesAreCutAndAbsentFieldsIgnored) {
    AgentFields fields;
    fields[F::k_suit] = 0x1FF;
    fields[F::k_armor] = (std::int64_t{5} << 32) + 7;
    fields[F::k_prev_position_x] = 4;
    fields[F::k_last_damage] = 4;
    fields[F::k_pivot0_far_x] = 4;
    fields[F::k_loadout_0] = 4;
    Bytes record;
    appendAgentRecord(record, S::k_per_viewer, fields);
    AgentFields want;
    want[F::k_suit] = -1;
    want[F::k_armor] = 7;
    EXPECT_EQ(readAgentFields(S::k_per_viewer, record), want);
}

}  // namespace
}  // namespace unbound
