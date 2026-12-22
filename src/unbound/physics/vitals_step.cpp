/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/vitals_step.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

EnergyTick stepEnergy(PlayerState const& prev, std::size_t dash_count, bool jetting,
                      Speed lock_assist_applied, Speed lock_assist_wanted, double jet_drain_share) {
    suit::SuitDescription const& suit_row = suit::describe(prev.spawn.suit_type);
    double const dt_seconds = k_physics_tick.numerical_value_in(s);
    Acceleration const lock_thrust = thrustAccel(prev.spawn.suit_type);
    std::int32_t new_energy = prev.live.vitals.energy;
    std::int32_t new_ski_lock_millis = prev.live.body.ski_lock_drain_millis;
    std::int32_t new_jet_drain_millis = prev.live.body.jet_drain_millis;
    new_energy -= suit_row.dash_energy_cost * static_cast<std::int32_t>(dash_count);
    if (jetting) {
        new_jet_drain_millis += static_cast<std::int32_t>(
            std::llround(k_energy_drain_per_second * dt_seconds * 1000.0 * jet_drain_share));
        std::int32_t const flat_drained = new_jet_drain_millis / 1000;
        new_jet_drain_millis -= flat_drained * 1000;
        new_energy -= flat_drained;
    } else {
        auto const lock_millis_for = [&](Speed added) {
            double const share =
                lock_thrust > 0.0 * (mm / (s * s))
                    ? (added / (lock_thrust * k_physics_tick)).numerical_value_in(mp_units::one)
                    : 0.0;
            return static_cast<std::int32_t>(
                std::llround(k_energy_drain_per_second * dt_seconds * share * 1000.0));
        };
        std::int32_t const lock_tick_millis = lock_millis_for(lock_assist_applied);
        bool const lock_assist_engaged = lock_millis_for(lock_assist_wanted) > 0;
        if (!isOvercharged(prev) && !bucklerUp(prev) && !lock_assist_engaged) {
            auto const gain_millis = static_cast<std::int32_t>(
                std::llround(suit_row.energy_regen_per_second * dt_seconds * 1000.0));
            std::int32_t owed_millis = new_jet_drain_millis - gain_millis;
            if (owed_millis < 0) {
                std::int32_t const gained = (-owed_millis + 999) / 1000;
                new_energy += gained;
                owed_millis += gained * 1000;
            }
            if (new_energy <= suit_row.energy) new_jet_drain_millis = owed_millis;
        }
        new_ski_lock_millis += lock_tick_millis;
        std::int32_t const drained = new_ski_lock_millis / 1000;
        new_ski_lock_millis -= drained * 1000;
        new_energy -= drained;
    }
    new_energy = std::clamp(new_energy, 0, suit_row.energy);
    return EnergyTick{new_energy, new_jet_drain_millis, new_ski_lock_millis};
}

std::int32_t stepShield(PlayerState const& prev, TickPoint now) {
    double const dt_seconds = k_physics_tick.numerical_value_in(s);
    double new_shield_hp = static_cast<double>(prev.live.vitals.shield);
    {
        TickPoint const prev_tick = now - k_physics_tick_ns * ns;
        bool regen_open = true;
        double seconds_since_gate_opened = 0.0;
        if (prev.live.vitals.last_damage.has_value()) {
            NanosecondI64 const time_since_damage = prev_tick - *prev.live.vitals.last_damage;
            regen_open = time_since_damage >= k_shield_regen_delay;
            if (regen_open) {
                seconds_since_gate_opened =
                    mp_units::value_cast<double>(time_since_damage - k_shield_regen_delay)
                        .numerical_value_in(s);
            }
        } else {
            seconds_since_gate_opened =
                mp_units::value_cast<double>(prev_tick - tickFromNanos(0)).numerical_value_in(s);
        }
        if (regen_open) {
            new_shield_hp += shieldRegenRateHpPerSecond(seconds_since_gate_opened) * dt_seconds;
        }
    }
    new_shield_hp = std::clamp(new_shield_hp, 0.0, static_cast<double>(k_shield_max_hitpoints));
    return static_cast<std::int32_t>(new_shield_hp);
}

NanosecondI64 overchargeAfter(PlayerState const& prev, std::span<AgentAction const> dashes,
                              AuthoredActions const& authored) {
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    NanosecondI64 const decayed_overcharge =
        std::max<NanosecondI64>(0 * ns, prev.live.vitals.overcharge_remaining_ns - tick_dt);
    NanosecondI64 new_overcharge = decayed_overcharge;
    for (AgentAction const& dash : dashes) {
        new_overcharge = std::max(new_overcharge,
                                  dashOverchargeNs(prev.spawn.suit_type) - authored.lagOf(&dash));
    }
    return new_overcharge;
}

}  // namespace unbound
