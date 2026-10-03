#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/world_state.hpp"

namespace unbound {

/// \brief The format-version byte every buffer this module writes carries, immediately after its
///   4-byte magic (byte offset 4: `u32 magic, u8 version, ...`) -- the same offset and value for
///   `serializeWorldState`/`serializeWorldInput`/`serializePlayerInput`/`serializePlayerControls`/
///   `serializeMovementConstraint` alike, each with its own distinct magic.
/// \detail Every `deserialize*` function reads this byte right after its own magic check and
///   throws `std::runtime_error` on anything other than this exact value -- there is no
///   backward-compat reader (dev formats are unversioned across commits, see GUIDELINES.md).
///   Exposed here (not a `serialization.cpp`-local anonymous-namespace constant) so a caller --
///   e.g. a test forging a stale/future buffer -- can name the current value without duplicating
///   it or reaching into the .cpp.
/// \detail Bumped to 21 (2026-09-07 developer playtest, PLAN-protector-arm-mines-findings finding
///   2) for `DeployableState::burst_remaining`, the protector's own rounds-owed-at-the-last-
///   hittable-point counter. Bumped to 22 (PLAN-arm-alternatives) for the sixth (arm) inventory
///   slot and `PlayerState::grapple.anchor`/`grapple.remaining_ns`, landing after burst_remaining
///   in the same merged field order (see `putPlayer`/`getPlayer`, serialization.cpp). Bumped to 23
///   (PLAN-protector-arm-mines-findings finding 4) for the removal of
///   `DeployableState::lifetime_remaining_ns` -- a mine no longer carries a lifetime at all (see
///   `stepMine`'s own doc), so the field had no consumer left to serialize. Bumped to 24
///   (PLAN-flag) for `WorldState::flags`/`flag_return_ns` (the latter landing right after
///   `next_deployable_id` in the header, the former as an unconditional post-deployables section
///   every snapshot carries regardless of `SnapshotSections`) and `PlayerState::stowed_arm_item`
///   (landing after `spawn_hold_remaining_ns`). Bumped to 25 (PLAN-grapple-physics) for
///   `PlayerState::grapple.target`/`grapple.target_id`/`grapple.rest_length_mm`, landing right
///   after `grapple.remaining_ns` (see `putPlayer`/`getPlayer`, serialization.cpp). Bumped to 26
///   (PLAN-grapple-rope) for `PlayerState::grapple.bend_count`/`grapple.bends`/`grapple.miss`/
///   `grapple.cast_origin`, landing right after `grapple.rest_length_mm`, in that order: `u8
///   grapple.bend_count`, both `grapple.bends` slots (each `i32 x, y, z`, always written, zeroed
///   past `grapple.bend_count`), `u8 grapple.miss`, `grapple.cast_origin` (`i32 x, y, z`). Bumped
///   to 27 (PLAN-shuriken-launcher) for no new field -- `weapon::ProjectileType::k_disc` and
///   `weapon::WeaponType::k_shuriken_launcher_{s,m,l}` grow the wire range checks
///   (`toUnderlying(weapon::ProjectileType::k_count)` 6 -> 7,
///   `toUnderlying(weapon::WeaponType::k_count)` 18 -> 21), so an old build's decoder would reject
///   a byte a new build legitimately writes. Bumped to 28 (PLAN-impaler) for
///   `PlayerState::slots.magazine_rounds`/`magazine_reload_remaining` (landing right after
///   `slot_cooldown_remaining` in `putPlayer`/`getPlayer`), `PlayerInputState::reload_pressed`
///   (landing right after `desired_slot` in `putInput`/`getInput`), and the further-grown wire
///   range checks (`toUnderlying(weapon::ProjectileType::k_count)` 7 -> 9,
///   `toUnderlying(weapon::WeaponType::k_count)` 21 -> 27). Bumped to 29
///   (PLAN-shock-payload-flag-drop) for `weapon::PayloadType::k_shock` (then `k_grenade_payloads` 2
///   -> 3, read by the existing `weapon::PayloadType` range checks -- no new wire field there),
///   `PlayerState::vitals.overcharge_remaining_ns` (landing right after `stowed_arm_item` in
///   `putPlayer`/`getPlayer`) and `Explosion::payload` (landing right after `impulse_percent` in
///   `putExplosion`/`getExplosion`). Bumped to 30 (PLAN-mine-behaviour) for
///   `DeployableState::mine_arm_remaining_ns`/`mine_armed_at`/`mine_alert` (landing right after
///   `mine_nearest_mm` in `putDeployable`/`getDeployable`; `mine_alert` range-checked like
///   `mine_armed`). Bumped to 31 (PLAN-loadout-free-slots): no wire field moved or grew, but the
///   MEANING of a `Loadout`/`PlayerState` weapon-slot byte changed (a suit's four numbered
///   positions carry no size of their own any more, only a per-suit capacity count) -- readers on
///   the old semantics must not silently accept the new bytes. Bumped to 32
///   (PLAN-event-feed-polish): `MatchEventKind` grew `k_flag_dropped` (12), read by
///   `net/messages.cpp`'s `decodeMatchEvent` range check -- no wire field moved or grew. Bumped to
///   33 (PLAN-hurt-ring) for `PlayerState::vitals.last_damage_yaw` (`u16`, landing right after
///   `last_damage` in `putPlayer`/`getPlayer`). Bumped to 34 (PLAN-night6-hover-mine-model) for
///   `DeployableState::mine_hovers` (landing right after `mine_alert` in
///   `putDeployable`/`getDeployable`; range-checked 0/1 like `mine_alert`) -- a render-only hint,
///   never read by `stepMine` or any other sim rule. Bumped to 35 (PLAN-night7-melee-pitch) for
///   `PlayerState::melee.swing_pitch` (`i16`, landing right after `melee.swing_yaw` in
///   `putPlayer`/`getPlayer`; range-checked like `view_pitch` via the same `checkedViewPitch`).
///   Bumped to 36 (PLAN-night8-shock-lance) for no new field -- `weapon::WeaponType::k_shock_lance`
///   grows the wire range check (`toUnderlying(weapon::WeaponType::k_count)` 27 -> 28), so an old
///   build's decoder would reject a byte a new build legitimately writes. Bumped to 37
///   (PLAN-night9-shield-flash) for `PlayerState::vitals.last_shield_block` (landing right after
///   `last_damage_yaw` in `putPlayer`/`getPlayer`) -- the tick a suit's shield last absorbed
///   damage, read by `render::shieldFlashAlpha` (render/shield_flash.hpp) to fade the world-space
///   shield shell in from a block instead of leaving it permanently drawn. Bumped to 38
///   (PLAN-night10-ski-jump- exploit fix round 2) for `PlayerState::body.jump_cooldown_remaining`
///   (landing right after the dash-flash countdown in `putPlayer`/`getPlayer`) -- the jump rate
///   limit's own countdown, range-checked non-negative like
///   `spawn_hold_remaining_ns`/`overcharge_remaining_ns`. Bumped to 39
///   (PLAN-weapon-common-cleanup) for no new field -- the heavy-bullet `weapon::ProjectileType` is
///   gone, so every later `ProjectileType` byte shifts down by one. Bumped to 40
///   (PLAN-projectile-weapon-identity step 2): an `Explosion` carries its `source_weapon` byte in
///   place of its radius, projectile kind, push percent and payload, which are the weapon's.
///   Bumped to 41 (PLAN-projectile-weapon-identity step 3): `PlayerState::arm.weapon` (one byte,
///   range-checked like every `weapon::WeaponType`) takes the place of the two grenade bytes right
///   after `arm_item`, and `stowed_arm_item` is gone. Bumped to 42 (PLAN-projectile-weapon-identity
///   step 4): a projectile no longer carries its kind, chassis and payload bytes -- its `weapon`
///   byte is its whole identity. Bumped to 43 (PLAN-weapon-behavior-everywhere): a projectile
///   carries `attached_agent` (`u64`) and `attach_offset` (3 x `i64` mm) right after
///   `armed_remaining_ns`, and `ProjectileMotion` grows `k_attached` (the motion byte's range check
///   moves from 3 to 4). Bumped to 44 (PLAN-flag-as-projectile): a flag carries `launches` (`u32`)
///   after `return_remaining_ns`, `weapon::WeaponType` grows `k_flag_throw` (the weapon byte's
///   range check moves up by one), and a `k_flag_throw` projectile whose id does not have bit 62
///   set and bit 63 clear (`flagProjectileId`) is rejected. Bumped to 45 (PLAN-client-actions
///   Phase 1): the per-tick step outputs (`fire_requested_this_tick`, `fired_weapon`,
///   `throw_requested_this_tick`) no longer ride an agent; the rest of Phase 1's agent layout
///   changes land under the same version. Bumped to 46 (PLAN-client-actions Phase 2): an input
///   is its controls then its intents, and the slot selection is an edge (`u8` presence, `u8`
///   slot) instead of a level; the rest of Phase 2's input/action layouts land under the same
///   version, among them the actions-received marker (`u64`) in the k_snapshot and
///   k_delta_snapshot headers (net/messages.hpp). Bumped to 47 (PLAN-client-actions Phase 3): the
///   game events ride k_game_events, whose header carries the host's map generation (`u32`)
///   before the event count, the Welcome carries the host's current map generation (`u32`) after
///   the agent id, and k_events/k_event_ack are retired. Bumped to 48 (PLAN-projectile-map-edge): a
///   projectile carries `left_map_at` (`u8` presence, then the tick when present) after
///   `attach_offset`. Bumped to 49 (PLAN-weapon-muzzle-alignment): `PlayerControls::aim_target`
///   (in the controls batch, the player input and the world input) and `AgentLook::aim_target`
///   (in each snapshot agent, after `view_pitch`) append the aim target: a presence byte (0 =
///   none, 1 = present; any other value is rejected with std::runtime_error by every decoder),
///   followed, when present, by the point in the `putPoint` layout; `PlayerIntents` no longer
///   carries an aim point. Bumped to 50 (PLAN-ego-view-polish): each snapshot agent's body carries
///   `ski_axis` (three `i16` axes scaled by k_attach_normal_scale, the `ski_normal` codec)
///   right after `skiing`. Bumped to 51 (PLAN-arm-aim-aids): `ArmItem` grows `k_marker_turret`
///   after `k_protector_turret`, `weapon::WeaponType` grows `k_marker` after `k_protector`,
///   `weapon::PayloadType` grows `k_deployable_marker` and `DeployableKind` grows
///   `k_marker_turret` (every range check moves up by one); every deployable carries
///   `marked_agent` (`u8` presence, 0 or 1, any other value rejected; then the `u64` agent id when
///   present) after `burst_remaining`; the decoded `aim_yaw_rate` bound is twice the turn-rate
///   limit of the deployable's own kind (`Marker` for a marker turret, `Protector` otherwise).
///   Bumped to 52 (PLAN-ctf-overtime): `MatchEventKind` grew `k_overtime` (13), read by
///   `net/messages.cpp`'s `decodeMatchEvent` range check, and `MatchStateData` appends the
///   overtime kind byte after `mode_changes`. Bumped to 53 (PLAN-utility-arm-rig): a flag carries
///   `grabbed_at` (`u8` presence, 0 or 1, any other value rejected; then the tick as `i64` ns when
///   present) and `grabbed_from` (the `putPoint` layout, three `i64` mm) after `launches`.
///   Bumped to 54 (PLAN-wrist-laser): `PlayerControls` carries `laser_held` (a bool after
///   `attach_held`) and `AgentLook` carries `laser_on` (a bool after `aim_target`). Bumped to 55
///   (PLAN-kill-cam): `PlayerState::vitals.hold_until_release` (`u8`, 0 or 1, any other value
///   rejected) lands right after `overcharge_remaining_ns`. Bumped to 56 (playtest fixup
///   large-laser dumb fire): `AgentLook` carries `large_laser_off` (a bool after `laser_on`).
///   Bumped to 57 (PLAN-marker-turret-fixes): every deployable carries `tracked_agent` (`u8`
///   presence, 0 or 1, any other value rejected; then the `u64` agent id when present) after
///   `marked_agent`. Bumped to 58 (PLAN-weapon-warmup): `PlayerControls` carries `fire_held` (a
///   bool after `laser_held`) and the intents encoding no longer does; `AgentSlots` carries
///   `spin_ns` (`i64` ns, like `cooldown_remaining`) then `spin_rising` (`u8`, 0 or 1, any other
///   value rejected) after `magazine_reload_remaining`; `AgentLook` carries `laser_warmup_ns`
///   (`i64` ns, like `spin_ns`) after `large_laser_off`. Bumped to 59 (PLAN-unify-force-damage):
///   the projectile, deployable and explosion records lose their `damage_percent` byte. Bumped
///   to 60 (PLAN-ski-and-attach-remodel): `AgentBody` drops the shaft-wall attach latch (a bool
///   after `structure_supported`), carries `ski_normal` and `ski_lock_drain_millis` where the
///   attach normal and the edge-hold remainder were (same codecs), and carries `ski_heading`
///   (the `ski_normal` codec) then `ski_locked` (a bool) after `ski_axis`. Bumped to 61
///   (PLAN-ski-board-visuals): `AgentBody` carries `ski_preparing` then `ski_lock_assisting`
///   (bools) after `ski_locked`.
inline constexpr std::uint8_t k_snapshot_format_version = 61;

/// \brief Section bits: which optional bodies a snapshot carries. Agents are ALWAYS present;
///   projectiles, explosions and deployables are toggled by bits. `k_loadouts`: each agent's
///   `AgentLoadout` follows its state. Without it, decoded agents carry a value-initialised
///   loadout (`AgentLoadout{}`). `k_full` is projectiles | explosions | deployables and does NOT
///   include `k_loadouts` (only the Welcome carries loadouts; `k_agent_loadouts` messages carry
///   later changes).
enum class SnapshotSections : std::uint8_t {
    k_agents_only = 0,
    k_projectiles = 0b0001,
    k_explosions = 0b0010,
    k_deployables = 0b0100,
    k_full = 0b0111,
    k_loadouts = 0b1000,
};

/// Bitwise union of two section masks.
[[nodiscard]] constexpr SnapshotSections operator|(SnapshotSections a, SnapshotSections b) {
    return static_cast<SnapshotSections>(static_cast<std::uint8_t>(a) |
                                         static_cast<std::uint8_t>(b));
}
/// Bitwise intersection of two section masks.
[[nodiscard]] constexpr SnapshotSections operator&(SnapshotSections a, SnapshotSections b) {
    return static_cast<SnapshotSections>(static_cast<std::uint8_t>(a) &
                                         static_cast<std::uint8_t>(b));
}
/// True if `bit` is set in `mask`.
[[nodiscard]] constexpr bool hasSection(SnapshotSections mask, SnapshotSections bit) {
    return (static_cast<std::uint8_t>(mask) & static_cast<std::uint8_t>(bit)) != 0;
}

/// Little-endian, fixed-width encoding of the authoritative sim state.
/// WorldState is the snapshot channel, WorldInput the input channel. Field
/// order/width is fixed, so a given value always encodes to the same bytes.
/// Each projectile ends with `ProjectileState::left_map_at`: a `u8` presence byte (0 empty, else
/// present) and, when present, the tick, encoded like `spawn_timestamp`.
// Netcode identity: ids are encoded as-is. The local-ego (0) <-> server-
// assigned-id remap is a caller concern at this boundary, not baked in here.
std::vector<std::byte> serializeWorldState(WorldState const& state,
                                           SnapshotSections sections = SnapshotSections::k_full);
std::vector<std::byte> serializeWorldInput(WorldInput const& input);

/// Encodes one agent's input -- the per-connection input message (the
/// server maps the connection to an agent id, so no id rides the wire).
std::vector<std::byte> serializePlayerInput(PlayerInputState const& input);

/// \brief Encodes a redundant controls batch (oldest first) for k_inputs: magic, version, `u32
///   count`, then each `PlayerControls` (tick, the movement/jet/ski/attach/laser levels, thrust_z,
///   view_yaw, view_pitch, then the aim target: a presence byte (0 = none, 1 = present; any other
///   value is rejected with std::runtime_error by every decoder), followed, when present, by the
///   point in the `putPoint` layout) in the layout `serializeWorldInput` uses for an agent's
///   controls.
std::vector<std::byte> serializePlayerControls(std::vector<PlayerControls> const& controls);

/// Encodes the session's movement clamp announcement -- its own wire message,
/// never part of a snapshot (see WorldState::constraint).
std::vector<std::byte> serializeMovementConstraint(MovementConstraint const& constraint);
/// @throws std::runtime_error on a bad magic/version or a truncated buffer.
MovementConstraint deserializeMovementConstraint(std::vector<std::byte> const& bytes);

/// Decodes a WorldState. If `sections_out` is non-null, writes the sections
/// bitmask that was present in the serialized data.
/// @throws std::runtime_error on a bad magic/version, an implausible element
/// count, a `PlayerState::suit_type` byte >= `toUnderlying(suit::SuitType::k_count)`, a
/// negative decoded `PlayerState::vitals.spawn_hold_remaining_ns`,
/// `overcharge_remaining_ns` or `jump_cooldown_remaining`, an
/// out-of-range team byte (the `checkedTeam` check shared by
/// `PlayerState::team_id`, `DeployableState::team_id` and
/// `ProjectileState::owner_team`), a `PlayerState::look.aim_target` presence byte other than 0/1,
/// a decoded `PlayerState::look.view_pitch` or
/// `PlayerState::melee.swing_pitch` outside `[-k_pitch_quarter_turn_units,
/// +k_pitch_quarter_turn_units]` (both share `checkedViewPitch`'s range check), a decoded
/// `DeployableState::burst_remaining` above `Protector::burst_shots_after_target_lost`, a
/// `PlayerState::grapple.target` at/past `k_grapple_target_kind_count`, a negative
/// `grapple.rest_length_mm`, a decoded `grapple.bend_count` above `k_grapple_max_bends`, a
/// `grapple.miss` at/past `k_grapple_miss_kind_count`, a `DeployableState::payload` other than
/// `k_explosive`, `k_impulse` or `k_shock` (`armThrowPayloads()`), a `PlayerState::arm.weapon`
/// at/past `weapon::WeaponType::k_count`, not `fitsArmSlot`, or whose `armItemForWeapon` differs
/// from a decoded `arm_item` other than `k_flag`, a `ProjectileState::weapon`
/// at/past `weapon::WeaponType::k_count` or whose body is `k_none` (a weapon that fires no
/// projectile: `k_none`, melee, the protector), a `ProjectileState::attach_offset` component
/// whose magnitude exceeds `k_max_wire_attach_offset_mm`, a `ProjectileState` with `weapon ==
/// k_flag_throw` whose `id` does not have bit 62 set and bit 63 clear (not a `flagProjectileId`,
/// physics/flag.hpp), an `Explosion::source_weapon`
/// at/past `weapon::WeaponType::k_count` or without a `weapon::Explosion`, or any read past the end
/// of `bytes` -- the decode path assumes hostile/corrupt input and never trusts a wire-supplied
/// count, length, or duration.
WorldState deserializeWorldState(std::vector<std::byte> const& bytes,
                                 SnapshotSections* sections_out = nullptr);
/// @throws std::runtime_error on a bad magic/version, a truncated buffer, an implausible count, an
///   agent input whose decisions tag is neither 0 (intents) nor 1 (action list), a controls
///   aim-target presence byte other than 0/1, a present
///   select slot at/past k_inventory_slot_count, or an action whose kind is at/past
///   k_action_kind_count, whose slot is at/past k_inventory_slot_count, whose basis pitch lies
///   outside the view-pitch range or whose thrust has a component outside {-1, 0, 1}.
WorldInput deserializeWorldInput(std::vector<std::byte> const& bytes);
/// @throws std::runtime_error on a bad magic/version, a truncated buffer or a controls aim-target
///   presence byte other than 0/1.
PlayerInputState deserializePlayerInput(std::vector<std::byte> const& bytes);
/// \brief Decodes `serializePlayerControls`.
/// @throws std::runtime_error on a bad magic/version, an implausible count, a truncated buffer,
///   a `thrust_z` outside {-1, 0, 1}, a `view_pitch` outside [-k_pitch_quarter_turn_units,
///   +k_pitch_quarter_turn_units], or an aim-target presence byte other than 0/1.
std::vector<PlayerControls> deserializePlayerControls(std::vector<std::byte> const& bytes);

}  // namespace unbound
