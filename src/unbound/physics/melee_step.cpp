/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/melee_step.hpp"

#include <algorithm>
#include <cstddef>

#include "src/unbound/physics/action_gate.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

MeleeTick takeMelee(PlayerState const& prev, PlayerInputState const& input, bool held,
                    std::uint8_t current_slot, TickPoint now, AuthoredActions& authored,
                    std::int32_t* late_energy_spent, std::int32_t* energy) {
    suit::SuitDescription const& suit_row = suit::describe(prev.spawn.suit_type);
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    std::uint8_t const new_current_slot = current_slot;
    weapon::WeaponType const melee_weapon =
        prev.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& melee_spec = meleeOf(melee_weapon);
    bool const melee_holds_to_deploy = holdsToDeploy(melee_weapon);
    NanosecondI64 const melee_swing_length =
        melee_holds_to_deploy ? NanosecondI64{} : melee_spec.swing;
    NanosecondI64 const decayed_melee_cooldown =
        std::max<NanosecondI64>(0 * ns, prev.live.melee.cooldown_remaining - tick_dt);
    NanosecondI64 const decayed_melee_swing =
        std::max<NanosecondI64>(0 * ns, prev.live.melee.swing_remaining_ns - tick_dt);
    bool const melee_wants_to_swing =
        input.intents.melee_pressed ||
        (input.intents.fire_pressed &&
         new_current_slot == static_cast<std::uint8_t>(InventorySlot::k_melee));
    NanosecondI64 new_melee_swing = decayed_melee_swing;
    NanosecondI64 new_melee_cooldown = decayed_melee_cooldown;
    std::uint16_t new_melee_swing_yaw = prev.live.melee.swing_yaw;
    std::int16_t new_melee_swing_pitch = prev.live.melee.swing_pitch;
    std::optional<TickPoint> new_melee_deployed_at = prev.live.melee.deployed_at;
    int swings = 0;
    if (authored.applying()) {
        swings = authored.forKind(
            ActionKind::k_melee_swing,
            [&](AgentAction const&) {
                return !held &&
                       prev.live.vitals.energy - *late_energy_spent >= melee_spec.energy_cost &&
                       bucklerDeployGate(prev, prev.live.vitals.energy - *late_energy_spent, now);
            },
            [&](AgentAction const& late_swing) {
                *late_energy_spent += melee_spec.energy_cost;
                NanosecondI64 const lag = authored.lagOf(&late_swing);
                new_melee_swing =
                    std::max<NanosecondI64>(new_melee_swing, melee_swing_length - lag);
                new_melee_cooldown =
                    std::max<NanosecondI64>(new_melee_cooldown, meleeCooldown(melee_weapon) - lag);
                new_melee_swing_yaw = late_swing.basis.yaw;
                new_melee_swing_pitch = late_swing.basis.pitch;
                if (melee_holds_to_deploy) {
                    new_melee_deployed_at = now - lag;
                }
            },
            [&](AgentAction const&) {
                return !held &&
                       meleeGate(withEnergy(prev, prev.live.vitals.energy - *late_energy_spent),
                                 new_melee_cooldown, now);
            },
            [&](AgentAction const& in_time_swing) {
                new_melee_swing = melee_swing_length;
                new_melee_cooldown = meleeCooldown(melee_weapon);
                new_melee_swing_yaw = in_time_swing.basis.yaw;
                new_melee_swing_pitch = in_time_swing.basis.pitch;
                if (melee_holds_to_deploy) {
                    new_melee_deployed_at = now;
                }
            });
    } else if (melee_wants_to_swing && meleeGate(prev, decayed_melee_cooldown, now)) {
        new_melee_swing = melee_swing_length;
        new_melee_cooldown = meleeCooldown(melee_weapon);
        new_melee_swing_yaw = input.controls.view_yaw;
        new_melee_swing_pitch = input.controls.view_pitch;
        if (melee_holds_to_deploy) {
            new_melee_deployed_at = now;
        }
        swings = 1;
    }
    bool const melee_commits = swings > 0;
    bool const melee_deploy_level =
        input.controls.melee_held ||
        (input.controls.fire_held &&
         new_current_slot == static_cast<std::uint8_t>(InventorySlot::k_melee));
    bool const new_melee_deployed =
        melee_holds_to_deploy &&
        (melee_commits || (prev.live.melee.deployed && melee_deploy_level));
    bool const melee_locks_other_weapons =
        new_melee_swing > 0 * ns ||
        (new_melee_deployed && melee_weapon != weapon::WeaponType::k_buckler);
    for (int swing = 0; swing < swings && melee_spec.energy_cost > 0; ++swing) {
        *energy = std::clamp(*energy - melee_spec.energy_cost, 0, suit_row.energy);
    }
    MeleeTick melee;
    melee.swing = new_melee_swing;
    melee.cooldown = new_melee_cooldown;
    melee.swing_yaw = new_melee_swing_yaw;
    melee.swing_pitch = new_melee_swing_pitch;
    melee.swings = swings;
    melee.commits = melee_commits;
    melee.deployed = new_melee_deployed;
    melee.deployed_at = new_melee_deployed_at;
    melee.locks_weapons = melee_locks_other_weapons;
    return melee;
}

MeleeTick bucklerAfterShot(MeleeTick const& melee, weapon::WeaponType melee_weapon,
                           bool shot_or_throw) {
    if (melee_weapon != weapon::WeaponType::k_buckler || !melee.deployed || !shot_or_throw) {
        return melee;
    }
    MeleeTick out = melee;
    out.deployed = false;
    out.cooldown = std::max(melee.cooldown, meleeCooldown(weapon::WeaponType::k_buckler));
    return out;
}

}  // namespace unbound
