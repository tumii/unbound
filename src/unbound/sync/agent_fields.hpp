/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/rope.hpp"

// The fixed table of the integers in a serialized agent record, and the cut of a record into them.
namespace unbound {

/// \brief The integers of an agent record, in record order (the names are the wire fields putPlayer
///   writes; `has_` fields are presence bytes).
enum class AgentField : std::uint8_t {
    k_form,
    k_agent_id,
    k_shots,
    k_suit,
    k_team,
    k_loadout_0,
    k_loadout_1,
    k_loadout_2,
    k_loadout_3,
    k_loadout_4,
    k_loadout_5,
    k_position_x,
    k_position_y,
    k_position_z,
    k_prev_position_x,
    k_prev_position_y,
    k_prev_position_z,
    k_velocity_x,
    k_velocity_y,
    k_velocity_z,
    k_grounded,
    k_ski_normal_x,
    k_ski_normal_y,
    k_ski_normal_z,
    k_ski_lock_drain,
    k_jet_drain,
    k_jetting,
    k_jet_dir_x,
    k_jet_dir_y,
    k_jet_dir_z,
    k_skiing,
    k_ski_heading_x,
    k_ski_heading_y,
    k_ski_heading_z,
    k_ski_locked,
    k_attach_work,
    k_jump_cooldown,
    k_energy,
    k_armor,
    k_shield,
    k_has_last_damage,
    k_last_damage,
    k_spawn_hold,
    k_overcharge,
    k_hold_until_release,
    k_current_slot,
    k_has_switched_at,
    k_switched_at,
    k_cooldown_0,
    k_cooldown_1,
    k_cooldown_2,
    k_cooldown_3,
    k_cooldown_4,
    k_cooldown_5,
    k_magazine_0,
    k_magazine_1,
    k_magazine_2,
    k_magazine_3,
    k_magazine_4,
    k_magazine_5,
    k_reload_0,
    k_reload_1,
    k_reload_2,
    k_reload_3,
    k_reload_4,
    k_reload_5,
    k_spin,
    k_arm_charge,
    k_arm_cooldown,
    k_arm_item,
    k_arm_weapon,
    k_items_ready,
    k_arm_refill,
    k_grapple_phase,
    k_grapple_target,
    k_grapple_target_id,
    k_grapple_length,
    k_grapple_anchor_x,
    k_grapple_anchor_y,
    k_grapple_anchor_z,
    k_hook_velocity_x,
    k_hook_velocity_y,
    k_hook_velocity_z,
    k_grapple_remaining,
    k_pivot_count,
    k_pivot0_kind,
    k_pivot0_structure,
    k_pivot0_feature,
    k_pivot0_winding,
    k_pivot0_wrapped,
    k_pivot0_far_x,
    k_pivot0_far_y,
    k_pivot0_far_z,
    k_pivot0_owner_x,
    k_pivot0_owner_y,
    k_pivot0_owner_z,
    k_pivot1_kind,
    k_pivot1_structure,
    k_pivot1_feature,
    k_pivot1_winding,
    k_pivot1_wrapped,
    k_pivot1_far_x,
    k_pivot1_far_y,
    k_pivot1_far_z,
    k_pivot1_owner_x,
    k_pivot1_owner_y,
    k_pivot1_owner_z,
    k_melee_swing,
    k_melee_cooldown,
    k_swing_yaw,
    k_swing_pitch,
    k_melee_deployed,
    k_has_deployed_at,
    k_deployed_at,
    k_view_yaw,
    k_view_pitch,
    k_has_aim,
    k_aim_x,
    k_aim_y,
    k_aim_z,
    k_laser_on,
    k_held,
    k_guided,
    k_laser_warmup,
    k_has_laser_mark,
    k_laser_mark,
};
/// \brief Number of AgentField values.
inline constexpr std::size_t k_agent_field_count = 126;

/// \brief When a record holds a field.
enum class AgentFieldPresence : std::uint8_t {
    k_always,
    /// With SnapshotSections::k_per_viewer.
    k_form_byte,
    /// With SnapshotSections::k_loadouts.
    k_loadouts,
    /// When k_form is 1.
    k_owner,
    /// When k_has_last_damage is not 0.
    k_last_damage,
    /// When k_has_switched_at is not 0.
    k_switched_at,
    /// When k_has_deployed_at is not 0.
    k_deployed_at,
    /// When k_form is 1 and k_has_aim is not 0.
    k_aim,
    /// When k_has_laser_mark is not 0.
    k_laser_mark,
    /// When k_pivot_count is above 0.
    k_pivot_0,
    /// When k_pivot_count is above 1.
    k_pivot_1,
};

/// \brief One row of the field table.
struct AgentFieldRow {
    AgentField field;
    /// Its name in training files; unique, without spaces.
    std::string_view name;
    /// Bytes in the record: 1, 2, 4 or 8.
    std::uint8_t width;
    AgentFieldPresence presence;
    /// A form, presence or bool byte: 0 or 1.
    bool flag;
};

/// \brief Every field, row i holding the enumerator of value i.
inline constexpr std::array<AgentFieldRow, k_agent_field_count> k_agent_fields = {{
    {AgentField::k_form, "form", 1, AgentFieldPresence::k_form_byte, true},
    {AgentField::k_agent_id, "agent_id", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_shots, "shots", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_suit, "suit", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_team, "team", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_loadout_0, "loadout_0", 1, AgentFieldPresence::k_loadouts, false},
    {AgentField::k_loadout_1, "loadout_1", 1, AgentFieldPresence::k_loadouts, false},
    {AgentField::k_loadout_2, "loadout_2", 1, AgentFieldPresence::k_loadouts, false},
    {AgentField::k_loadout_3, "loadout_3", 1, AgentFieldPresence::k_loadouts, false},
    {AgentField::k_loadout_4, "loadout_4", 1, AgentFieldPresence::k_loadouts, false},
    {AgentField::k_loadout_5, "loadout_5", 1, AgentFieldPresence::k_loadouts, false},
    {AgentField::k_position_x, "position_x", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_position_y, "position_y", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_position_z, "position_z", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_prev_position_x, "prev_position_x", 8, AgentFieldPresence::k_owner, false},
    {AgentField::k_prev_position_y, "prev_position_y", 8, AgentFieldPresence::k_owner, false},
    {AgentField::k_prev_position_z, "prev_position_z", 8, AgentFieldPresence::k_owner, false},
    {AgentField::k_velocity_x, "velocity_x", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_velocity_y, "velocity_y", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_velocity_z, "velocity_z", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_grounded, "grounded", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_ski_normal_x, "ski_normal_x", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_ski_normal_y, "ski_normal_y", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_ski_normal_z, "ski_normal_z", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_ski_lock_drain, "ski_lock_drain", 4, AgentFieldPresence::k_owner, false},
    {AgentField::k_jet_drain, "jet_drain", 4, AgentFieldPresence::k_owner, false},
    {AgentField::k_jetting, "jetting", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_jet_dir_x, "jet_dir_x", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_jet_dir_y, "jet_dir_y", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_jet_dir_z, "jet_dir_z", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_skiing, "skiing", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_ski_heading_x, "ski_heading_x", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_ski_heading_y, "ski_heading_y", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_ski_heading_z, "ski_heading_z", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_ski_locked, "ski_locked", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_attach_work, "attach_work", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_jump_cooldown, "jump_cooldown", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_energy, "energy", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_armor, "armor", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_shield, "shield", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_has_last_damage, "has_last_damage", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_last_damage, "last_damage", 8, AgentFieldPresence::k_last_damage, false},
    {AgentField::k_spawn_hold, "spawn_hold", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_overcharge, "overcharge", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_hold_until_release, "hold_until_release", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_current_slot, "current_slot", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_has_switched_at, "has_switched_at", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_switched_at, "switched_at", 8, AgentFieldPresence::k_switched_at, false},
    {AgentField::k_cooldown_0, "cooldown_0", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_cooldown_1, "cooldown_1", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_cooldown_2, "cooldown_2", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_cooldown_3, "cooldown_3", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_cooldown_4, "cooldown_4", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_cooldown_5, "cooldown_5", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_magazine_0, "magazine_0", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_magazine_1, "magazine_1", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_magazine_2, "magazine_2", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_magazine_3, "magazine_3", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_magazine_4, "magazine_4", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_magazine_5, "magazine_5", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_reload_0, "reload_0", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_reload_1, "reload_1", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_reload_2, "reload_2", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_reload_3, "reload_3", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_reload_4, "reload_4", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_reload_5, "reload_5", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_spin, "spin", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_arm_charge, "arm_charge", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_arm_cooldown, "arm_cooldown", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_arm_item, "arm_item", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_arm_weapon, "arm_weapon", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_items_ready, "items_ready", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_arm_refill, "arm_refill", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_phase, "grapple_phase", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_target, "grapple_target", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_target_id, "grapple_target_id", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_length, "grapple_length", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_anchor_x, "grapple_anchor_x", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_anchor_y, "grapple_anchor_y", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_anchor_z, "grapple_anchor_z", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_hook_velocity_x, "hook_velocity_x", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_hook_velocity_y, "hook_velocity_y", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_hook_velocity_z, "hook_velocity_z", 4, AgentFieldPresence::k_always, false},
    {AgentField::k_grapple_remaining, "grapple_remaining", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_pivot_count, "pivot_count", 1, AgentFieldPresence::k_always, false},
    {AgentField::k_pivot0_kind, "pivot0_kind", 1, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_structure, "pivot0_structure", 2, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_feature, "pivot0_feature", 1, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_winding, "pivot0_winding", 1, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_wrapped, "pivot0_wrapped", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_far_x, "pivot0_far_x", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_far_y, "pivot0_far_y", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_far_z, "pivot0_far_z", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_owner_x, "pivot0_owner_x", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_owner_y, "pivot0_owner_y", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot0_owner_z, "pivot0_owner_z", 4, AgentFieldPresence::k_pivot_0, false},
    {AgentField::k_pivot1_kind, "pivot1_kind", 1, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_structure, "pivot1_structure", 2, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_feature, "pivot1_feature", 1, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_winding, "pivot1_winding", 1, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_wrapped, "pivot1_wrapped", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_far_x, "pivot1_far_x", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_far_y, "pivot1_far_y", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_far_z, "pivot1_far_z", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_owner_x, "pivot1_owner_x", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_owner_y, "pivot1_owner_y", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_pivot1_owner_z, "pivot1_owner_z", 4, AgentFieldPresence::k_pivot_1, false},
    {AgentField::k_melee_swing, "melee_swing", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_melee_cooldown, "melee_cooldown", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_swing_yaw, "swing_yaw", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_swing_pitch, "swing_pitch", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_melee_deployed, "melee_deployed", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_has_deployed_at, "has_deployed_at", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_deployed_at, "deployed_at", 8, AgentFieldPresence::k_deployed_at, false},
    {AgentField::k_view_yaw, "view_yaw", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_view_pitch, "view_pitch", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_has_aim, "has_aim", 1, AgentFieldPresence::k_owner, true},
    {AgentField::k_aim_x, "aim_x", 8, AgentFieldPresence::k_aim, false},
    {AgentField::k_aim_y, "aim_y", 8, AgentFieldPresence::k_aim, false},
    {AgentField::k_aim_z, "aim_z", 8, AgentFieldPresence::k_aim, false},
    {AgentField::k_laser_on, "laser_on", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_held, "held", 2, AgentFieldPresence::k_always, false},
    {AgentField::k_guided, "guided", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_laser_warmup, "laser_warmup", 8, AgentFieldPresence::k_always, false},
    {AgentField::k_has_laser_mark, "has_laser_mark", 1, AgentFieldPresence::k_always, true},
    {AgentField::k_laser_mark, "laser_mark", 8, AgentFieldPresence::k_laser_mark, false},
}};
static_assert(k_inventory_slot_count == 6 && k_rope_max_pivots == 2,
              "k_agent_fields spells out a row per inventory slot and per rope pivot");

/// \brief The low bits of k_held a record may set, one per held control or part of the thrust code;
///   the serializer rejects a record with a higher one.
inline constexpr unsigned k_agent_held_bits = 11;

/// \brief The field `offset` places after `first` in record order, for a run of like fields (an
///   axis, a slot).
/// \pre the result is one of the k_agent_field_count fields.
[[nodiscard]] constexpr AgentField agentFieldAfter(AgentField first, std::size_t offset) {
    return static_cast<AgentField>(static_cast<std::size_t>(first) + offset);
}

/// \brief An agent record as numbers: each field sign-extended from its width, 0 when absent.
struct AgentFields {
    std::array<std::int64_t, k_agent_field_count> values{};
    /// \brief The value of `f`.
    [[nodiscard]] constexpr std::int64_t operator[](AgentField f) const {
        return values[static_cast<std::size_t>(f)];
    }
    /// \brief The value of `f`, to write.
    [[nodiscard]] constexpr std::int64_t& operator[](AgentField f) {
        return values[static_cast<std::size_t>(f)];
    }
    bool operator==(AgentFields const&) const = default;
};

/// \brief The longest record the table describes: every field present.
inline constexpr std::size_t k_max_agent_record_bytes = [] {
    std::size_t bytes = 0;
    for (AgentFieldRow const& row : k_agent_fields) bytes += row.width;
    return bytes;
}();

/// \brief The low 8 * `width` bits of `value` read as a two's complement number. Pure.
/// \pre `width` is 1, 2, 4 or 8.
[[nodiscard]] constexpr std::int64_t signExtended(std::uint64_t value, std::uint8_t width) {
    unsigned const unused = 64U - 8U * width;
    return static_cast<std::int64_t>(value << unused) >> unused;
}

/// \brief Whether a record of `fields` with `sections` holds a field of that `presence`.
/// \detail Reads only the fields the enumerators of AgentFieldPresence name, all of which stand
///   before the fields that depend on them. Pure.
/// \pre k_form is 1 when `sections` lacks k_per_viewer.
[[nodiscard]] constexpr bool isAgentFieldPresent(AgentFieldPresence presence,
                                                 SnapshotSections sections,
                                                 AgentFields const& fields) {
    switch (presence) {
        case AgentFieldPresence::k_always:
            return true;
        case AgentFieldPresence::k_form_byte:
            return hasSection(sections, SnapshotSections::k_per_viewer);
        case AgentFieldPresence::k_loadouts:
            return hasSection(sections, SnapshotSections::k_loadouts);
        case AgentFieldPresence::k_owner:
            return fields[AgentField::k_form] == 1;
        case AgentFieldPresence::k_last_damage:
            return fields[AgentField::k_has_last_damage] != 0;
        case AgentFieldPresence::k_switched_at:
            return fields[AgentField::k_has_switched_at] != 0;
        case AgentFieldPresence::k_deployed_at:
            return fields[AgentField::k_has_deployed_at] != 0;
        case AgentFieldPresence::k_aim:
            return fields[AgentField::k_form] == 1 && fields[AgentField::k_has_aim] != 0;
        case AgentFieldPresence::k_laser_mark:
            return fields[AgentField::k_has_laser_mark] != 0;
        case AgentFieldPresence::k_pivot_0:
            return fields[AgentField::k_pivot_count] > 0;
        case AgentFieldPresence::k_pivot_1:
            return fields[AgentField::k_pivot_count] > 1;
    }
    return false;
}

/// \brief Whether readAgentFields can read `value` for a present field `f`: it is sign-extended
///   from the field's width, 0 or 1 for a flag, in 0..2^k_agent_held_bits - 1 for k_held, and
///   in 0..k_rope_max_pivots for k_pivot_count. Pure.
[[nodiscard]] constexpr bool isAgentFieldValue(AgentField f, std::int64_t value) {
    AgentFieldRow const& row = k_agent_fields[static_cast<std::size_t>(f)];
    if (row.flag) return value == 0 || value == 1;
    if (f == AgentField::k_held) return value >= 0 && value < (1 << k_agent_held_bits);
    if (f == AgentField::k_pivot_count) return value >= 0 && value <= k_rope_max_pivots;
    return signExtended(static_cast<std::uint64_t>(value), row.width) == value;
}

/// \brief `record` cut into fields; nullopt when it does not fit the table.
/// \detail Reads the bits of `sections` that agentLayoutSections keeps. Without k_per_viewer there
///   is no form byte and k_form reads 1. nullopt when: the record is shorter or longer than its
///   fields; a flag byte (form, a presence byte or a bool) is above 1; `held` has a bit set at
///   k_agent_held_bits or above; the pivot count, read as an unsigned byte, is above
///   k_rope_max_pivots. No other value is judged.
///   For every agent record snapshotRecords or ownerAgentRecord writes with `sections` it has a
///   value, and the present fields have, in order, the widths agentRecordLayout gives. No heap use.
[[nodiscard]] std::optional<AgentFields> readAgentFields(SnapshotSections sections,
                                                         std::span<std::byte const> record);

/// \brief The bytes appendAgentRecord writes for `fields` with `sections`. Pure.
[[nodiscard]] std::size_t agentRecordSize(SnapshotSections sections, AgentFields const& fields);

/// \brief Appends the record of `fields`: the inverse of readAgentFields with the same `sections`.
/// \pre flags are 0 or 1, the pivot count is at most k_rope_max_pivots, k_form is 1 without
///   k_per_viewer. Values wider than their field are cut to its width; absent fields are ignored.
void appendAgentRecord(std::vector<std::byte>& out, SnapshotSections sections,
                       AgentFields const& fields);

}  // namespace unbound
