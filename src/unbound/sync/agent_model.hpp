/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "src/unbound/sync/agent_fields.hpp"

// The probability table of the agent entry coding: which decisions it tells apart, the number of
// each one's node, and the shipped probabilities.
namespace unbound {

/// \brief The families of contexts, one per kind of decision walkAgent and the entry body code.
/// \detail A context is a set of nodes: 1 for a single bit, k_agent_value_nodes for a number or a
///   time. The comment on an enumerator says what its context number is made of, the first part
///   the most significant; none means one context. M is the target's motion as a number 0..7
///   (agentMotion), B(d) the agentLengthBucket of the bit length of the zigzag difference coded
///   for d, S 0 when the target's flag of the vector is off, 1 when it is on in base and target,
///   2 when it is newly on.
enum class AgentContext : std::uint8_t {
    /// The record equals its base record.
    k_same,
    /// The record is stored whole.
    k_raw,
    /// The base's value; the same for every flag down to k_has_laser_mark.
    k_form,
    k_has_last_damage,
    k_hold_until_release,
    k_has_switched_at,
    k_melee_deployed,
    k_has_deployed_at,
    k_has_aim,
    k_laser_on,
    k_guided,
    k_has_laser_mark,
    /// The base's motion.
    k_grounded,
    /// The target's grounded, the base's motion.
    k_jetting,
    /// The target's jetting, its grounded, the base's motion.
    k_skiing,
    /// The base's value, the target's skiing.
    k_ski_locked,
    /// Whether the motion changed.
    k_held_changed,
    /// The bit's index.
    k_held_bit,
    /// 0: a time has a rest; 1: the rest is not the expected one.
    k_time_rest,
    k_gate_identity,
    k_gate_slots,
    k_gate_arm,
    /// Whether the base's hook is out.
    k_gate_grapple,
    k_gate_melee,
    /// M.
    k_velocity_x,
    /// M, B(velocity x).
    k_velocity_y,
    /// M, B(the longer of velocity x and y).
    k_velocity_z,
    /// M, B(velocity x).
    k_position_x,
    /// M, B(position x).
    k_position_y,
    /// M, B(the longer of position x and y).
    k_position_z,
    /// S. Then y: S, B(x); z: S, whether x or y differed from its prediction. The same for the
    /// next two vectors.
    k_ski_normal_x,
    k_ski_normal_y,
    k_ski_normal_z,
    k_jet_dir_x,
    k_jet_dir_y,
    k_jet_dir_z,
    k_ski_heading_x,
    k_ski_heading_y,
    k_ski_heading_z,
    /// M.
    k_energy,
    /// Whether last_damage changed.
    k_armor,
    /// Whether last_damage changed.
    k_shield,
    k_view_yaw,
    /// B(view yaw).
    k_view_pitch,
    /// Whether it is the target's current slot; the same for the next two.
    k_cooldown,
    k_reload,
    k_magazine,
    /// Whether the axis is x.
    k_grapple_anchor,
    k_prev_position,
    k_drain,
    k_aim,
    k_loadout,
    k_hook_velocity,
    /// A pivot's kind, structure, feature and winding.
    k_pivot_meta,
    k_pivot_wrapped,
    k_pivot_point,
    k_agent_id,
    k_shots,
    k_suit,
    k_team,
    k_attach_work,
    k_jump_cooldown,
    k_last_damage,
    k_spawn_hold,
    k_overcharge,
    k_current_slot,
    k_switched_at,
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
    k_grapple_remaining,
    k_pivot_count,
    k_melee_swing,
    k_melee_cooldown,
    k_swing_yaw,
    k_swing_pitch,
    k_deployed_at,
    k_laser_warmup,
    k_laser_mark,
    k_count,
};
/// \brief Number of AgentContext families.
inline constexpr std::size_t k_agent_context_count =
    static_cast<std::size_t>(AgentContext::k_count);

/// \brief The nodes of a number or time: node 0 its first bit, nodes 1..15 the inner nodes of the
///   4-level tree of its bit length, root 1, children of i at 2i (bit 0) and 2i + 1 (bit 1).
inline constexpr std::size_t k_agent_value_nodes = 16;
/// \brief The buckets agentLengthBucket makes.
inline constexpr std::size_t k_agent_length_buckets = 8;
/// \brief The values of agentMotion.
inline constexpr std::size_t k_agent_motions = 8;

/// \brief The bucket of a bit length: 0, 1-3, 4-5, 6-7, 8-9, 10-11, 12-13, 14 and more. Pure.
[[nodiscard]] constexpr std::size_t agentLengthBucket(unsigned length) {
    if (length == 0) return 0;
    if (length < 4) return 1;
    return length >= 14 ? k_agent_length_buckets - 1 : length / 2;
}

/// \brief The motion flags of `fields` as a number: grounded + 2 * jetting + 4 * skiing. Pure.
/// \pre the three flags are 0 or 1.
[[nodiscard]] constexpr std::size_t agentMotion(AgentFields const& fields) {
    return static_cast<std::size_t>(fields[AgentField::k_grounded] +
                                    2 * fields[AgentField::k_jetting] +
                                    4 * fields[AgentField::k_skiing]);
}

/// \brief One family: its contexts' nodes stand one after another from `first` on.
struct AgentContextFamily {
    AgentContext context;
    std::string_view name;
    std::size_t first;
    std::size_t contexts;
    /// Nodes per context: 1 or k_agent_value_nodes.
    std::size_t nodes;
};

/// \brief Every family, entry i holding the enumerator of value i, numbered without gaps from 0.
inline constexpr std::array<AgentContextFamily, k_agent_context_count> k_agent_contexts = [] {
    constexpr std::size_t k_value = k_agent_value_nodes;
    constexpr std::size_t k_by_motion_and_length = k_agent_motions * k_agent_length_buckets;
    using enum AgentContext;
    std::array<AgentContextFamily, k_agent_context_count> families = {{
        {k_same, "same", 0, 1, 1},
        {k_raw, "raw", 0, 1, 1},
        {k_form, "form", 0, 2, 1},
        {k_has_last_damage, "has_last_damage", 0, 2, 1},
        {k_hold_until_release, "hold_until_release", 0, 2, 1},
        {k_has_switched_at, "has_switched_at", 0, 2, 1},
        {k_melee_deployed, "melee_deployed", 0, 2, 1},
        {k_has_deployed_at, "has_deployed_at", 0, 2, 1},
        {k_has_aim, "has_aim", 0, 2, 1},
        {k_laser_on, "laser_on", 0, 2, 1},
        {k_guided, "guided", 0, 2, 1},
        {k_has_laser_mark, "has_laser_mark", 0, 2, 1},
        {k_grounded, "grounded", 0, 8, 1},
        {k_jetting, "jetting", 0, 16, 1},
        {k_skiing, "skiing", 0, 32, 1},
        {k_ski_locked, "ski_locked", 0, 4, 1},
        {k_held_changed, "held_changed", 0, 2, 1},
        {k_held_bit, "held_bit", 0, k_agent_held_bits, 1},
        {k_time_rest, "time_rest", 0, 2, 1},
        {k_gate_identity, "gate_identity", 0, 1, 1},
        {k_gate_slots, "gate_slots", 0, 1, 1},
        {k_gate_arm, "gate_arm", 0, 1, 1},
        {k_gate_grapple, "gate_grapple", 0, 2, 1},
        {k_gate_melee, "gate_melee", 0, 1, 1},
        {k_velocity_x, "velocity_x", 0, k_agent_motions, k_value},
        {k_velocity_y, "velocity_y", 0, k_by_motion_and_length, k_value},
        {k_velocity_z, "velocity_z", 0, k_by_motion_and_length, k_value},
        {k_position_x, "position_x", 0, k_by_motion_and_length, k_value},
        {k_position_y, "position_y", 0, k_by_motion_and_length, k_value},
        {k_position_z, "position_z", 0, k_by_motion_and_length, k_value},
        {k_ski_normal_x, "ski_normal_x", 0, 3, k_value},
        {k_ski_normal_y, "ski_normal_y", 0, 3 * k_agent_length_buckets, k_value},
        {k_ski_normal_z, "ski_normal_z", 0, 6, k_value},
        {k_jet_dir_x, "jet_dir_x", 0, 3, k_value},
        {k_jet_dir_y, "jet_dir_y", 0, 3 * k_agent_length_buckets, k_value},
        {k_jet_dir_z, "jet_dir_z", 0, 6, k_value},
        {k_ski_heading_x, "ski_heading_x", 0, 3, k_value},
        {k_ski_heading_y, "ski_heading_y", 0, 3 * k_agent_length_buckets, k_value},
        {k_ski_heading_z, "ski_heading_z", 0, 6, k_value},
        {k_energy, "energy", 0, k_agent_motions, k_value},
        {k_armor, "armor", 0, 2, k_value},
        {k_shield, "shield", 0, 2, k_value},
        {k_view_yaw, "view_yaw", 0, 1, k_value},
        {k_view_pitch, "view_pitch", 0, k_agent_length_buckets, k_value},
        {k_cooldown, "cooldown", 0, 2, k_value},
        {k_reload, "reload", 0, 2, k_value},
        {k_magazine, "magazine", 0, 2, k_value},
        {k_grapple_anchor, "grapple_anchor", 0, 2, k_value},
        {k_prev_position, "prev_position", 0, 1, k_value},
        {k_drain, "drain", 0, 1, k_value},
        {k_aim, "aim", 0, 1, k_value},
        {k_loadout, "loadout", 0, 1, k_value},
        {k_hook_velocity, "hook_velocity", 0, 1, k_value},
        {k_pivot_meta, "pivot_meta", 0, 1, k_value},
        {k_pivot_wrapped, "pivot_wrapped", 0, 1, k_value},
        {k_pivot_point, "pivot_point", 0, 1, k_value},
        {k_agent_id, "agent_id", 0, 1, k_value},
        {k_shots, "shots", 0, 1, k_value},
        {k_suit, "suit", 0, 1, k_value},
        {k_team, "team", 0, 1, k_value},
        {k_attach_work, "attach_work", 0, 1, k_value},
        {k_jump_cooldown, "jump_cooldown", 0, 1, k_value},
        {k_last_damage, "last_damage", 0, 1, k_value},
        {k_spawn_hold, "spawn_hold", 0, 1, k_value},
        {k_overcharge, "overcharge", 0, 1, k_value},
        {k_current_slot, "current_slot", 0, 1, k_value},
        {k_switched_at, "switched_at", 0, 1, k_value},
        {k_spin, "spin", 0, 1, k_value},
        {k_arm_charge, "arm_charge", 0, 1, k_value},
        {k_arm_cooldown, "arm_cooldown", 0, 1, k_value},
        {k_arm_item, "arm_item", 0, 1, k_value},
        {k_arm_weapon, "arm_weapon", 0, 1, k_value},
        {k_items_ready, "items_ready", 0, 1, k_value},
        {k_arm_refill, "arm_refill", 0, 1, k_value},
        {k_grapple_phase, "grapple_phase", 0, 1, k_value},
        {k_grapple_target, "grapple_target", 0, 1, k_value},
        {k_grapple_target_id, "grapple_target_id", 0, 1, k_value},
        {k_grapple_length, "grapple_length", 0, 1, k_value},
        {k_grapple_remaining, "grapple_remaining", 0, 1, k_value},
        {k_pivot_count, "pivot_count", 0, 1, k_value},
        {k_melee_swing, "melee_swing", 0, 1, k_value},
        {k_melee_cooldown, "melee_cooldown", 0, 1, k_value},
        {k_swing_yaw, "swing_yaw", 0, 1, k_value},
        {k_swing_pitch, "swing_pitch", 0, 1, k_value},
        {k_deployed_at, "deployed_at", 0, 1, k_value},
        {k_laser_warmup, "laser_warmup", 0, 1, k_value},
        {k_laser_mark, "laser_mark", 0, 1, k_value},
    }};
    std::size_t next = 0;
    for (AgentContextFamily& family : families) {
        family.first = next;
        next += family.contexts * family.nodes;
    }
    return families;
}();

/// \brief The number of coded decisions the model tells apart.
inline constexpr std::size_t k_agent_model_nodes =
    k_agent_contexts.back().first +
    k_agent_contexts.back().contexts * k_agent_contexts.back().nodes;

/// \brief The first node of context `index` of `context`: an index into AgentModel::p0.
/// \pre `index` is below the family's `contexts`.
[[nodiscard]] constexpr std::size_t agentNode(AgentContext context, std::size_t index = 0) {
    AgentContextFamily const& family = k_agent_contexts[static_cast<std::size_t>(context)];
    return family.first + index * family.nodes;
}

/// \brief The most bytes the table may take, so that it fits the L1 data cache.
inline constexpr std::size_t k_agent_model_max_bytes = 16384;
/// \brief The bounds of a probability of the table, in 1/4096.
inline constexpr std::uint16_t k_agent_p0_min = 4;
inline constexpr std::uint16_t k_agent_p0_max = 4092;
/// \brief The bounds of the k_same node, narrow enough that `same` always fits one byte.
inline constexpr std::uint16_t k_agent_same_p0_min = 64;
inline constexpr std::uint16_t k_agent_same_p0_max = 4032;

/// \brief The probability of 0, in 1/4096, for every node.
/// \invariant In a model a coder uses every p0 lies in [k_agent_p0_min, k_agent_p0_max], and the
///   k_same node in [k_agent_same_p0_min, k_agent_same_p0_max].
struct AgentModel {
    std::array<std::uint16_t, k_agent_model_nodes> p0{};
    bool operator==(AgentModel const&) const = default;
};
static_assert(sizeof(AgentModel) <= k_agent_model_max_bytes);

/// \brief The table host and client use, built from the committed training files.
[[nodiscard]] AgentModel const& shippedAgentModel();

}  // namespace unbound
