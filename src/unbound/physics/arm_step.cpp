#include "src/unbound/physics/arm_step.hpp"

#include <algorithm>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"

namespace unbound {

PouchTick refillPouch(PlayerState const& prev, std::uint8_t live_owned_placed_count,
                      int railgun_rounds_spent) {
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    std::uint8_t new_items_ready = prev.live.arm.items_ready;
    NanosecondI64 new_refill_remaining = prev.live.arm.refill_remaining_ns;
    std::uint8_t const full_capacity = armCapacity(prev.spawn.suit_type, prev.live.arm.item);
    bool const pouch_tied_to_placed = armCarriesMines(prev.live.arm.item, prev.spawn.arm_weapon) ||
                                      prev.live.arm.item == ArmItem::k_marker_turret;
    std::uint8_t const refill_capacity =
        pouch_tied_to_placed
            ? static_cast<std::uint8_t>(full_capacity > live_owned_placed_count
                                            ? full_capacity - live_owned_placed_count
                                            : 0)
            : full_capacity;
    if (new_items_ready < refill_capacity) {
        if (new_refill_remaining <= 0 * ns) {
            new_refill_remaining = armReloadNs(prev.live.arm.item);
        } else {
            new_refill_remaining = std::max<NanosecondI64>(0 * ns, new_refill_remaining - tick_dt);
            if (new_refill_remaining <= 0 * ns) {
                new_refill_remaining = 0 * ns;
                ++new_items_ready;
            }
        }
    } else {
        new_refill_remaining = 0 * ns;
    }
    for (int round = 0; round < railgun_rounds_spent && new_items_ready > 0; ++round) {
        --new_items_ready;
    }
    return PouchTick{new_items_ready, new_refill_remaining, full_capacity};
}

ArmStep takeArm(PlayerState const& prev, PlayerInputState const& input, bool held, bool overcharged,
                bool melee_locks_weapons, PouchTick const& pouch, AuthoredActions& authored) {
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    std::uint8_t new_items_ready = pouch.items_ready;
    std::uint8_t const full_capacity = pouch.full_capacity;
    bool const grapple_out = grappleCutGate(prev);
    bool cut_requested = input.intents.throw_held;
    NanosecondI64 cut_lag = 0 * ns;
    if (authored.applying()) {
        cut_requested = false;
        for (AgentAction const* late_cut : authored.takeLate(ActionKind::k_grapple_cut)) {
            if (authored.admit(late_cut, !held && grapple_out && !cut_requested)) {
                cut_requested = true;
                cut_lag = authored.lagOf(late_cut);
            }
        }
        AgentAction const* const in_time_cut = authored.takeInTime(ActionKind::k_grapple_cut);
        if (authored.admit(in_time_cut,
                           in_time_cut != nullptr && !held && grapple_out && !cut_requested)) {
            cut_requested = true;
            cut_lag = 0 * ns;
        }
    }
    bool const grapple_cut = grapple_out && (cut_requested || overcharged);
    ActionKind const release_kind = prev.live.arm.item == ArmItem::k_grapple
                                        ? ActionKind::k_grapple_cast
                                        : ActionKind::k_arm_release;
    std::vector<AgentAction const*> const late_arm =
        authored.takeLate(ActionKind::k_arm_commit, release_kind);
    AgentAction const* const commit_action = authored.takeInTime(ActionKind::k_arm_commit);
    AgentAction const* const release_action = authored.takeInTime(release_kind);
    NanosecondI64 const arm_reload_ns = armFireCooldownNs(prev.live.arm.item);
    NanosecondI64 const arm_spinup_ns = armSpinupNs(prev.live.arm.item);
    NanosecondI64 arm_charge_input = overcharged ? fromNanos(0) : prev.live.arm.charge_ns;
    NanosecondI64 arm_cooldown_input = prev.live.arm.cooldown_remaining;
    std::uint8_t arm_items_input = prev.live.arm.items_ready;
    bool arm_launched = false;
    for (AgentAction const* late_arm_action : late_arm) {
        NanosecondI64 const lag = authored.lagOf(late_arm_action);
        if (late_arm_action->kind == ActionKind::k_arm_commit) {
            bool const pouch_ready = !held && !grapple_cut && !overcharged &&
                                     armUsesThrowKey(prev.live.arm.item) &&
                                     arm_charge_input == 0 * ns && new_items_ready > 0;
            if (authored.admit(late_arm_action, pouch_ready)) arm_charge_input = lag;
            continue;
        }
        bool const charged =
            !held && arm_charge_input > 0 * ns && arm_charge_input + tick_dt >= arm_spinup_ns;
        if (!authored.admit(late_arm_action, charged)) continue;
        arm_charge_input = 0 * ns;
        arm_cooldown_input =
            std::max<NanosecondI64>(arm_cooldown_input, arm_reload_ns - lag + tick_dt);
        if (new_items_ready > 0) --new_items_ready;
        if (arm_items_input > 0) --arm_items_input;
        arm_launched = true;
    }
    bool const throw_key_held =
        authored.applying() ? !held && (arm_charge_input == 0 * ns ? commit_action != nullptr
                                                                   : release_action == nullptr)
                            : input.intents.throw_held;
    bool const arm_held =
        !grapple_cut && !overcharged && throw_key_held && armUsesThrowKey(prev.live.arm.item);
    ArmTick const arm_tick =
        stepArm(arm_charge_input, arm_cooldown_input, arm_held, melee_locks_weapons,
                arm_items_input, arm_spinup_ns, arm_reload_ns, tick_dt);
    bool const arm_committed = arm_charge_input == 0 * ns && arm_tick.charge > 0 * ns;
    bool const in_time_launch = arm_tick.launch;
    NanosecondI64 const stepped_arm_cooldown = arm_tick.cooldown;
    if (in_time_launch && new_items_ready > 0) --new_items_ready;
    arm_launched = arm_launched || in_time_launch;
    authored.admit(commit_action, arm_committed);
    authored.admit(release_action, in_time_launch);
    bool const arm_launches_grapple = arm_launched && prev.live.arm.item == ArmItem::k_grapple;
    bool const throw_refunded = armThrowRefunded(prev, stepped_arm_cooldown);
    bool arm_releases_this_tick = !authored.applying() && armThrowGate(prev, stepped_arm_cooldown);
    // ISSUE 26-11-03-22 overcharge refund leftovers (late throw after a refund).
    for (AgentAction const* late_throw : authored.takeLate(ActionKind::k_arm_throw)) {
        if (authored.admit(late_throw, prev.live.arm.item != ArmItem::k_grapple && !overcharged)) {
            arm_releases_this_tick = true;
        }
    }
    AgentAction const* const in_time_throw = authored.takeInTime(ActionKind::k_arm_throw);
    if (authored.admit(in_time_throw,
                       in_time_throw != nullptr && armThrowGate(prev, stepped_arm_cooldown))) {
        arm_releases_this_tick = true;
    }

    ArmStep arm;
    arm.grapple_out = grapple_out;
    arm.grapple_cut = grapple_cut;
    arm.cut_lag = cut_lag;
    arm.tick = arm_tick;
    arm.committed = arm_committed;
    arm.launched = arm_launched;
    arm.launches_grapple = arm_launches_grapple;
    arm.throw_refunded = throw_refunded;
    arm.releases = arm_releases_this_tick;
    arm.charge = grapple_cut ? fromNanos(0) : arm_tick.charge;
    arm.cooldown = throw_refunded ? fromNanos(0)
                   : grapple_cut
                       ? std::max<NanosecondI64>(
                             arm_tick.cooldown,
                             weapon::describe(weapon::WeaponType::k_grapple).cooldown - cut_lag)
                       : arm_tick.cooldown;
    arm.items_ready = throw_refunded ? std::min<std::uint8_t>(new_items_ready + 1, full_capacity)
                                     : new_items_ready;
    return arm;
}

AgentGrapple carriedGrapple(PlayerState const& prev, bool grapple_cut) {
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    AgentGrapple grapple = prev.live.grapple;
    GrapplePhase const grapple_phase = prev.live.grapple.phase;
    if (grapple_phase == GrapplePhase::k_flying || grapple_phase == GrapplePhase::k_retracting) {
        grapple.remaining_ns =
            std::max<NanosecondI64>(0 * ns, prev.live.grapple.remaining_ns - tick_dt);
    }
    bool const retract_done =
        grapple_phase == GrapplePhase::k_retracting && grapple.remaining_ns == 0 * ns;
    if (grapple_cut || retract_done) {
        grapple = AgentGrapple{};
        grapple.anchor = prev.live.grapple.anchor;
    }
    return grapple;
}

}  // namespace unbound
