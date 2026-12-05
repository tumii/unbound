/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The melee weapon for one tick: the swing or the held deploy, its cooldown, latched angles and
// energy.

#include <cstdint>
#include <optional>

#include "src/unbound/physics/authored_actions.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief The melee weapon after this tick.
struct MeleeTick {
    /// `melee.swing_remaining_ns` after this tick.
    NanosecondI64 swing{};
    /// `melee.cooldown_remaining` after this tick.
    NanosecondI64 cooldown{};
    /// The latched swing yaw, a raw `PlayerControls::view_yaw` quantum (0 faces +x, 16384 +y).
    std::uint16_t swing_yaw = 0;
    /// The latched swing pitch, a raw `PlayerControls::view_pitch` quantum.
    std::int16_t swing_pitch = 0;
    /// Swings committed this tick (late and in time; 0 or 1 when deciding).
    int swings = 0;
    /// `swings > 0`.
    bool commits = false;
    /// The hold-to-deploy weapon is out after this tick.
    bool deployed = false;
    /// `melee.deployed_at` after this tick.
    std::optional<TickPoint> deployed_at;
    /// A swing is out or a weapon other than the buckler is deployed: the hand's fire and the
    /// arm's launch are locked.
    bool locks_weapons = false;
};

/// \brief This tick's melee for the melee slot's weapon `w =
///   prev.spawn.loadout.weapons[InventorySlot::k_melee]`, with `current_slot` the slot current
///   after this tick's switch.
/// \detail `meleeOf` and `meleeCooldown` read `w` through `meleeWeapon` (melee_table.hpp), so a
///   melee slot holding a weapon without melee numbers (e.g. `k_none`) swings with the blade's.
///   Every call first decays `prev`'s swing and cooldown by `k_physics_tick_ns`, floored
///   at 0; the angles carry `prev`'s. The swing length `L` is `meleeOf(w).swing`, or 0 when
///   `holdsToDeploy(w)`. A commit sets `swing = L`, `cooldown = meleeCooldown(w)` (melee_table.hpp)
///   and latches the angles.
///   Deciding step (`!authored.applying()`): melee commits on `input.intents.melee_pressed` OR
///   (`input.intents.fire_pressed` AND `current_slot == InventorySlot::k_melee`) when
///   `meleeGate(prev, decayed cooldown, now)` passes: the cooldown at or below 0 AND
///   `prev.live.vitals.energy >= meleeOf(w).energy_cost` (the START-of-tick pool; 0 for the blade,
///   the shock baton carries a real cost) AND `bucklerDeployGate(prev, prev.live.vitals.energy,
///   now)` (action_gate.hpp; true for every weapon but the buckler). A press on cooldown or without
///   enough energy is ignored, not queued. The angles latch from
///   `input.controls.view_yaw`/`view_pitch` as raw quanta. Independent of the slot cooldowns and
///   not delayed by a switch. `held` is not read on a deciding step: a held body's `heldInput`
///   carries no press, so it never commits. Applied step: the presses are not read; an empty list
///   commits nothing. Each late `k_melee_swing`, in tick order, is admitted when `!held` and
///   `prev.live.vitals.energy - *late_energy_spent >= energy_cost` and `bucklerDeployGate(prev,
///   prev.live.vitals.energy - *late_energy_spent, now)` (no cooldown check); it adds the cost to
///   `*late_energy_spent`, raises the swing to at least `L - lag` and the cooldown to at least
///   `meleeCooldown(w) - lag` (`lag = now - action.tick`) and latches the action's
///   `basis.yaw`/`basis.pitch`. The first in-time one is admitted when `!held` and `meleeGate`
///   passes on the START-of-tick energy less `*late_energy_spent` and on the cooldown after the
///   late swings; it commits as above with the action's basis angles and does not add to
///   `*late_energy_spent`.
///   Hold-to-deploy (`holdsToDeploy`: the speed lance and the buckler): a commit starts no swing
///   (`swing` stays 0). `deployed` is true on a commit tick, and on every later tick on which
///   `prev.live.melee.deployed` holds and so does the deploy level `input.controls.melee_held ||
///   (input.controls.fire_held && current_slot == k_melee)` (read on applied steps too); false
///   otherwise and always false for a swung weapon. `heldInput` clears the level, so a held body
///   is never deployed. A held key never re-deploys by itself: the next deploy needs a new press
///   after the cooldown. A landing hit retracts the lance (`resolveSpeedLanceHits`); step()
///   retracts the buckler at an empty pool or a left-hand reload, and `bucklerAfterShot` retracts
///   it on a tick its wielder fires or throws. `locks_weapons` is `swing > 0 || (deployed && w !=
///   k_buckler)`, the commit tick included: a raised buckler locks neither the hand's fire nor the
///   arm. Buckler: every commit path also needs `bucklerDeployGate` (through `meleeGate` on the
///   deciding and in-time paths; with the START-of-tick energy less
///   `*late_energy_spent` on the late path), so the deciding and applied steps refuse a deploy on
///   the same inputs. Deploy tick: `deployed_at` starts from `prev.live.melee.deployed_at`. When
///   `holdsToDeploy(w)`, every admitted commit overwrites it in admission order: a deciding commit
///   with `now`, a late `k_melee_swing` with `now - authored.lagOf(&action)` (the action's own
///   tick), an in-time one with `now`; the last admitted one wins. A refused press or action, a
///   swung weapon's commit, a held level and a retract leave it unchanged. Energy: after the commit
///   decisions each committed swing (late or in time) pays `energy_cost` out of `*energy`,
///   re-clamped to `[0, suit energy]` each time (nothing when the cost is 0), whether or not it
///   hits. Overcharge does not block a melee commit. Takes and admits on `authored`.
[[nodiscard]] MeleeTick takeMelee(PlayerState const& prev, PlayerInputState const& input, bool held,
                                  std::uint8_t current_slot, TickPoint now,
                                  AuthoredActions& authored, std::int32_t* late_energy_spent,
                                  std::int32_t* energy);

/// \brief The melee after this tick's shots and throws: a raised buckler falls when its wielder
///   fires or throws.
/// \detail Returns `melee` unchanged unless all three hold: `melee_weapon == k_buckler`,
///   `melee.deployed`, and `shot_or_throw`. Then the result has `deployed == false` and
///   `cooldown == max(melee.cooldown, meleeCooldown(k_buckler))` (melee_table.hpp); every other
///   field (`deployed_at`, `swing`, `swing_yaw`, `swing_pitch`, `swings`, `commits`,
///   `locks_weapons`) is `melee`'s. A buckler that is not deployed, the speed lance, every swung
///   weapon and `shot_or_throw == false` leave `melee` as it is, cooldown included.
///   step() passes `melee_weapon = prev.spawn.loadout.weapons[k_melee]` and `shot_or_throw` as
///   follows: `takeFire` fired a round this tick (`fired_weapon != k_none`: any slot, the
///   arm-weapon slot included, late or in time), OR `takeArm` released an arm item (`releases`: a
///   grenade, mine, turret or flag leaves the hand), OR cast the grapple (`launches_grapple`). The
///   cooldown counts from the tick step() applies the shot, also for a late one. Since a deploy
///   needs a fresh press once the decayed cooldown is at or below 0 (`takeMelee`), a buckler
///   dropped on tick `T` can be raised by a press on tick `T + meleeCooldown(k_buckler) /
///   k_physics_tick` at the earliest; a held key never raises it again. Pure.
[[nodiscard]] MeleeTick bucklerAfterShot(MeleeTick const& melee, weapon::WeaponType melee_weapon,
                                         bool shot_or_throw);

}  // namespace unbound
