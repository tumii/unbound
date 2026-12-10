/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/sync/snapshot_records.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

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
/// \detail Bumped whenever a wire field is added, removed, reordered or reinterpreted, or a wire
///   range check (a `weapon::*` / `MatchEventKind` / `DeployableKind` count, a motion byte)
///   changes,
///   so a decoder on the other semantics rejects the buffer instead of misreading it. The field
///   order is the one in `putPlayer`/`getPlayer` (and the sibling put/get pairs),
///   serialization.cpp. A shockwave part's projectile record ends with its `ShockwaveHits`
///   (agent count and ids, flag count and ids, bounces); no other round carries those bytes.
///   An agent's `AgentGrapple` is encoded as `u8 phase, u8 target, u64 target_id, i32
///   attach_length_mm, anchor (i64 per axis), hook_velocity (i32 mm/s per axis), remaining_ns
///   (i64), u8 pivot_count`, then per live pivot (index below `pivot_count`) `u8 kind, u16
///   structure, u8 feature, i8 winding, i32 wrapped_urad, far_point (i32 per axis), owner_point
///   (i32 per axis)`; entries at or past `pivot_count` are not written and decode as
///   `RopePivot{}`. A flag record ends with `plant_normal` as three `i16` (each component times
///   `k_attach_normal_scale`, rounded), decoded as `i16 / k_attach_normal_scale` with no range
///   check.
inline constexpr std::uint8_t k_snapshot_format_version = 85;

/// \brief The largest magnitude (mm) a decoded i64 length component may have: every point, offset
///   and length deserializeWorldState, deserializeWorldInput, deserializePlayerInput and
///   deserializePlayerControls read, the points decodeActions and the spawn coordinates
///   decodeSpawnRequest and decodeSpawnMarkers (net/messages) read, and the points
///   decodeGameEvents (net/game_events) read. A component beyond it throws std::runtime_error;
///   +-k_max_wire_coordinate_mm itself decodes.
/// \detail 2^31 mm, far beyond any map: with every wire coordinate and speed bounded, a sum the sim
///   forms from them (a position plus an attach offset, a position plus one tick of travel) stays
///   far inside int64 and inside the sim's double-to-integer rounding.
inline constexpr std::int64_t k_max_wire_coordinate_mm = std::int64_t{1} << 31;
/// \brief The largest magnitude (mm/s) a decoded i64 velocity component may have, for the same
///   decoders (AgentBody::velocity, ProjectileLive::velocity, an action's shooter_velocity, a game
///   event's velocity). A component beyond it throws std::runtime_error; the bound itself decodes.
inline constexpr std::int64_t k_max_wire_speed_mm_s = std::int64_t{1} << 31;

/// \brief Section bits: which optional bodies a snapshot carries. Agents are ALWAYS present;
///   projectiles, explosions and deployables are toggled by bits. `k_loadouts`: each agent's
///   `AgentLoadout` follows its state. Without it, decoded agents carry a value-initialised
///   loadout (`AgentLoadout{}`). `k_full` is projectiles | explosions | deployables and does NOT
///   include `k_loadouts` (the Welcome carries loadouts; `k_agent_loadouts` messages carry later
///   changes and every agent's loadout after a Hello and after a map change). `k_presentation`
///   (replay only: the recorder sets it, the network never does): a `WorldPresentation` follows the
///   rubber patches (see `serializeWorldState`). `k_per_viewer` (network only): each agent record
///   starts with a form byte (see `serializeWorldState`). `k_expiry_ticks` (network only): running
///   countdowns are written as the tick they expire on (see `serializeWorldState`).
enum class SnapshotSections : std::uint8_t {
    k_agents_only = 0,
    k_projectiles = 0b0001,
    k_explosions = 0b0010,
    k_deployables = 0b0100,
    k_full = 0b0111,
    k_loadouts = 0b1000,
    k_presentation = 0b10000,
    /// Per-viewer agent records: each agent record starts with a u8 form; 1 = owner form (the
    /// record as without this bit), 0 = public form (the owner-only fields left out, see
    /// publicAgentView). Only network snapshots set it.
    k_per_viewer = 0b100000,
    /// Countdowns as expiry ticks: each countdown serializeWorldState lists is written as 0 when
    /// it is 0, else as the tick (ns) it expires on. Only network snapshots set it.
    k_expiry_ticks = 0b1000000,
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
/// Each projectile ends with `ProjectileLive::left_map_at`: a `u8` presence byte (0 empty, else
/// present) and, when present, the tick, encoded like `spawn_timestamp`.
// Netcode identity: ids are encoded as-is. The local-ego (0) <-> server-
// assigned-id remap is a caller concern at this boundary, not baked in here.
/// After the flags, every snapshot (no section bit) carries `u32` rubber patch count and per patch
/// its `center` (encoded like every other point), `source_weapon` (u8) and `spawn_tick` (encoded
/// like every other tick). The decoder throws `std::runtime_error` for a `source_weapon` whose
/// payload is not `k_rubber` or that has no `weapon::Explosion`.
/// With `k_presentation` in `sections`, `*presentation` follows the rubber patches: `u32` agent
/// count, then
/// per entry in ascending agent id `u64 agent_id`, `ski_axis` (as `ski_normal`), the
/// `ski_preparing`, `ski_lock_assisting` and `structure_supported` bytes, `last_dash_at` and
/// `last_shield_block` (presence byte + tick), `u16 last_damage_yaw`, `u8 previous_slot`,
/// `hand_slot` (presence byte, then `u8` when present), the `spin_rising` byte,
/// then per inventory slot in index order `slot_paths[i]`: `u8 kind` (0 none, 1 draw, 2 stow)
/// and, when `kind` is not 0, `u8 reversed` and `i64 at` (ns). A `k_none` record is written as
/// the one byte and decodes as a default `SlotPath`; then `f64 step_dip` (mm) and `step_dip_at`
/// (presence byte + tick). Then `u32` flag
/// count and per flag `grabbed_at` (presence byte + tick) and `grabbed_from` (i64 per axis). No
/// other section ever carries presentation.
/// A projectile whose body is `k_shockwave` ends its record with its `ShockwaveHits`: `u8`
/// agent count, that many `u64` agent ids, `u8` flag count, that many `u64` flag ids, `u8`
/// bounces. A count above its array's capacity is written as the capacity (only the first
/// capacity ids), so the encoder never writes a record the decoder rejects.
/// Every i64 length and velocity component is written verbatim (never clamped), so a state
/// holding one out of range serializes into bytes deserializeWorldState rejects. Two fields are
/// not written as held: a ShockwaveHits count above its capacity is written as the capacity (see
/// above), and a deployable's half extents are narrowed to i32 per axis (a value outside i32
/// wraps; a non-positive decoded one throws), so their width alone keeps them inside
/// k_max_wire_coordinate_mm.
/// A deployable record ends with `..., tracked_agent, u8 falling (0/1), fall_velocity` (i64 mm/s
/// per axis).
/// With `k_per_viewer` in `sections`, each agent record starts with `u8 form`: 1 for the agent
/// whose agent_id equals `*owner`, followed by the record as without k_per_viewer; 0 for every
/// other agent (every agent when `owner` is empty or names none), followed by the same fields in
/// the same order minus `prev_position`, `ski_lock_drain_millis`, `jet_drain_millis` and
/// `look.aim_target` (its presence byte and point). A public record is thus 33 bytes shorter than
/// the owner record of the same agent without an aim target and 57 bytes shorter with one.
/// Without k_per_viewer, `owner` is ignored and no form byte is written.
/// With `k_expiry_ticks` in `sections`, with T = toNanos(state.tick), each of these countdowns
/// is written in its usual i64 field as w = 0 when its value v is 0, else w = T + k * v:
/// the agent's body.jump_cooldown_remaining, vitals.spawn_hold_remaining_ns,
/// vitals.overcharge_remaining_ns, every slots.cooldown_remaining[i], every
/// slots.magazine_reload_remaining[i], arm.cooldown_remaining, arm.refill_remaining_ns,
/// grapple.remaining_ns, melee.swing_remaining_ns, melee.cooldown_remaining; a deployable's
/// mine_arm_remaining_ns and fire_cooldown_remaining_ns; a flag's return_remaining_ns. k = 2 for
/// slots.cooldown_remaining[i] and slots.magazine_reload_remaining[i] with i != slots.current
/// (the record's own current), k = 1 for every other. Count-up timers (arm.charge_ns,
/// slots.spin_ns, look.laser_warmup_ns), projectiles and every other field are written as
/// without the bit. deserializeWorldState reads v = 0 for w = 0, else v = (w - T) / k.
/// Independent of k_per_viewer (either may be set alone; both apply to public and owner forms).
/// Every agent record (owner and public form) writes `look.held` right after `laser_on` as one
/// `u16`: bit 0 move_left, 1 move_right, 2 move_forward, 3 move_back, 4 jet_held, 5 ski_held,
/// 6 attach_held, 7 fire_held, 8 melee_held, bits 9-10 thrust_z (0 for 0, 1 for +1, 2 for -1; any
/// other thrust_z is written as 0), bits 11-15 zero. deserializeWorldState throws
/// std::runtime_error on thrust code 3 or a set bit 11-15.
/// Equals `joinSnapshotRecords(snapshotRecords(state, sections, presentation, owner))`.
/// \detail Every multi-byte integer is little-endian.
/// \pre `presentation != nullptr` when `sections` has `k_presentation`.
/// \pre agent ids in `state.agents` are unique.
/// \pre with k_expiry_ticks: state.tick >= 0, every listed countdown >= 0 and
///   T + 2 * v <= INT64_MAX (a sim-produced state meets all three).
std::vector<std::byte> serializeWorldState(WorldState const& state,
                                           SnapshotSections sections = SnapshotSections::k_full,
                                           WorldPresentation const* presentation = nullptr,
                                           std::optional<std::uint64_t> owner = std::nullopt);

/// \brief serializeWorldState's bytes cut into keyed records.
/// \detail For every input, `joinSnapshotRecords(snapshotRecords(state, sections, presentation,
///   owner))` equals `serializeWorldState(state, sections, presentation, owner)`. `head` is every
///   byte before the agent count (magic, version, sections, tick, next_deployable_id,
///   flag_return_ns, slice). Records per section, in the state's vector order, each holding exactly
///   the bytes serializeWorldState writes for that element: agents keyed by `spawn.agent_id`,
///   projectiles by `spawn.id`, deployables by `spawn.id`; explosions, flags and rubber patches by
///   their index in their vector (0, 1, ...). Projectiles, explosions and deployables have no
///   records when `sections` lacks their bit, whatever `state` holds; agents, flags and rubber
///   patches always have theirs. `tail` is the presentation's bytes when `sections` has
///   `k_presentation`, else empty. With k_per_viewer an agent record includes its form byte (owner
///   form for `*owner`). With k_expiry_ticks agent, deployable and flag records hold the listed
///   countdowns as expiry ticks.
/// \pre `presentation != nullptr` when `sections` has `k_presentation`.
/// \pre agent ids in `state.agents` are unique.
/// \pre with k_expiry_ticks: as serializeWorldState.
[[nodiscard]] SnapshotRecords snapshotRecords(WorldState const& state,
                                              SnapshotSections sections = SnapshotSections::k_full,
                                              WorldPresentation const* presentation = nullptr,
                                              std::optional<std::uint64_t> owner = std::nullopt);

/// \brief The records `snapshotRecords(state, narrower, presentation, owner)` gives, cut from
///   `records == snapshotRecords(state, wider, presentation, owner)` without serializing again.
/// \detail The head's sections byte (offset 5) becomes `narrower`; the agent, flag and rubber
///   patch records are copied; the projectile, explosion and deployable records are copied when
///   `narrower` has their bit and left empty otherwise; the tail is copied when `narrower` has
///   k_presentation and left empty otherwise. Pure.
/// \pre `records` came from snapshotRecords with some `wider` that has every bit of `narrower`
///   and agrees with it on k_loadouts, k_per_viewer and k_expiry_ticks (so every copied record's
///   bytes are the same under both).
[[nodiscard]] SnapshotRecords narrowedRecords(SnapshotRecords const& records,
                                              SnapshotSections narrower);

/// \brief `agent` as a viewer other than its owner receives it in a per-viewer snapshot: every
///   field as given except the owner-only ones, which only the owner's own prediction reads:
///   `live.body.prev_position` = `live.body.position`, `live.body.ski_lock_drain_millis` = 0,
///   `live.body.jet_drain_millis` = 0, `live.look.aim_target` empty. Pure.
[[nodiscard]] PlayerState publicAgentView(PlayerState agent);

/// \brief `state` as a per-viewer snapshot for `owner` carries it: every agent whose `agent_id`
///   differs from `*owner` (every agent when `owner` is empty) replaced by its publicAgentView;
///   everything else as given. Pure.
[[nodiscard]] WorldState viewedBy(WorldState state, std::optional<std::uint64_t> owner);

/// \brief The owner-form record of the agent `agent_id` of `state` in a per-viewer snapshot with
///   `sections`: key `agent_id`, bytes the form byte 1 followed by the agent's record as written
///   without k_per_viewer (its loadout only when `sections` has k_loadouts; its listed countdowns
///   as expiry ticks of `state.tick` when `sections` has k_expiry_ticks); nullopt when no agent
///   of `state` has that id.
/// \detail Equals the agent's record in `snapshotRecords(state, sections | k_per_viewer, p,
///   agent_id)` (any presentation `p`), so a host can serialize the public records once and put
///   one owner record in per viewer. Takes the whole state, not the agent, so the contract does
///   not depend on which state fields a record reads.
/// \pre agent ids in `state.agents` are unique.
[[nodiscard]] std::optional<SnapshotRecord> ownerAgentRecord(WorldState const& state,
                                                             SnapshotSections sections,
                                                             std::uint64_t agent_id);
std::vector<std::byte> serializeWorldInput(WorldInput const& input);

/// Encodes one agent's input -- the per-connection input message (the
/// server maps the connection to an agent id, so no id rides the wire).
std::vector<std::byte> serializePlayerInput(PlayerInputState const& input);

/// \brief Encodes a controls batch (oldest first) for the replay's k_own_controls record
///   (replay/replay_format.hpp): magic, version, `u32 count`, then each `PlayerControls` (tick, the
///   movement/jet/ski/attach/laser levels, thrust_z, view_yaw, view_pitch, then the aim target: a
///   presence byte (0 = none, 1 = present; any other value is rejected with std::runtime_error by
///   every decoder), followed, when present, by the point in the `putPoint` layout) in the layout
///   `serializeWorldInput` uses for an agent's controls.
std::vector<std::byte> serializePlayerControls(std::vector<PlayerControls> const& controls);

/// Encodes the session's movement clamp announcement -- its own wire message,
/// never part of a snapshot (see SessionRules::constraint).
std::vector<std::byte> serializeMovementConstraint(MovementConstraint const& constraint);
/// @throws std::runtime_error on a bad magic/version or a truncated buffer.
MovementConstraint deserializeMovementConstraint(std::vector<std::byte> const& bytes);

/// Decodes a WorldState. If `sections_out` is non-null, writes the sections
/// bitmask that was present in the serialized data. If `presentation_out` is non-null, writes the
/// decoded `WorldPresentation` when the data has `k_presentation`, an empty one otherwise; without
/// `presentation_out` a carried presentation is decoded (and range-checked) and dropped.
/// With k_per_viewer, a form-0 agent decodes as publicAgentView of what was written
/// (prev_position = position, drains 0, no aim target). If `owner_out` is non-null, writes the
/// agent_id of the form-1 agent, or empty when there is none or the data lacks k_per_viewer.
/// @throws std::runtime_error on:
///   - a bad magic/version
///   - an implausible element count
///   - a `look.held` u16 with thrust code 3 or a set bit 11-15
///   - an agent form byte other than 0/1 or a second form-1 agent record (k_per_viewer)
///   - with k_expiry_ticks: a negative tick, a countdown written non-zero and at most T, or a half-
///     rate countdown whose written value minus T is odd
///   - a `AgentSpawn::suit_type` byte >= `toUnderlying(suit::SuitType::k_count)`
///   - a negative decoded `AgentLive::vitals.spawn_hold_remaining_ns`, `overcharge_remaining_ns` or
///     `jump_cooldown_remaining`, a negative flag `return_remaining_ns` or a negative
///     `SessionRules::flag_return_ns`, with a message naming the field
///   - an out-of-range team byte (the `checkedTeam` check shared by `AgentSpawn::team_id`,
///     `DeployableSpawn::team_id` and `ProjectileSpawn::owner_team`)
///   - a flag `FlagSpawn::team_id` byte above `k_max_teams` (0, the MERC flag, is valid; 255 is
///     not), message "deserialize: bad flag team_id"
///   - a `FlagLive::phase` byte at/past `k_flag_phase_count`, message "deserialize: bad FlagPhase"
///   - a `AgentLive::look.aim_target` presence byte other than 0/1
///   - a `AgentLive::look.laser_mark` presence byte other than 0/1
///   - a decoded `AgentLive::look.view_pitch` or `AgentLive::melee.swing_pitch` outside
///     `[-k_pitch_quarter_turn_units, +k_pitch_quarter_turn_units]` (both share
///     `checkedViewPitch`'s range check)
///   - a decoded `DeployableLive::burst_remaining` above `Protector::burst_shots_after_target_lost`
///   - a deployable `half_extents` component <= 0 after decoding
///   - a deployable `falling` byte other than 0/1 ("deserialize: bad deployable falling"), or a
///     non-zero `fall_velocity` with `falling` 0 ("deserialize: bad deployable fall_velocity")
///   - a `AgentLive::grapple.phase` at/past `k_grapple_phase_count`, a `grapple.target` at/past
///     `k_grapple_target_kind_count`, a negative `grapple.attach_length_mm` or
///     `grapple.remaining_ns`, a `grapple.pivot_count` above `k_rope_max_pivots`, a live pivot's
///     `kind` at/past `k_rope_pivot_kind_count`, `winding` outside {-1, 0, 1} or negative
///     `wrapped_urad`
///   - a presentation's `previous_slot` at/past `k_inventory_slot_count`
///   - a presentation's `hand_slot` presence byte above 1 or its slot at/past
///     `k_inventory_slot_count`
///   - a presentation's `slot_paths` `kind` above 2, `reversed` byte above 1, or negative `at`
///   - a presentation `step_dip` that is not finite or is negative
///   - a `DeployableSpawn::payload` other than `k_explosive`, `k_impulse` or `k_shock`
///     (`armThrowPayloads()`)
///   - a `AgentSpawn::arm_weapon` at/past `weapon::WeaponType::k_count`, not `fitsArmSlot`, or
///     whose `armItemForWeapon` differs from a decoded `arm_item` other than `k_flag`
///   - a `ProjectileSpawn::weapon` at/past `weapon::WeaponType::k_count` or whose body is `k_none`
///     (a weapon that fires no projectile: `k_none`, melee, the protector)
///   - any i64 length component (a point, an attach offset) beyond `k_max_wire_coordinate_mm`
///   - any i64 velocity component beyond `k_max_wire_speed_mm_s`
///   - a `ProjectileState` with `weapon == k_flag_throw` whose `id` does not have bit 62 set and
///     bit 63 clear (not a `flagProjectileId`, physics/flag.hpp)
///   - a shockwave part's `ShockwaveHits::agent_count` above `weapon::k_shockwave_max_pushes` or
///     `flag_count` above `k_max_teams`
///   - an `Explosion::source_weapon` at/past `weapon::WeaponType::k_count` or without a
///     `weapon::Explosion`
///   - any read past the end of `bytes`
/// The decode path assumes hostile/corrupt input and never trusts a wire-supplied count, length,
/// or duration.
WorldState deserializeWorldState(std::vector<std::byte> const& bytes,
                                 SnapshotSections* sections_out = nullptr,
                                 WorldPresentation* presentation_out = nullptr,
                                 std::optional<std::uint64_t>* owner_out = nullptr);
/// @throws std::runtime_error on a bad magic/version, a truncated buffer, an implausible count, an
///   agent input whose decisions tag is neither 0 (intents) nor 1 (action list), a controls
///   aim-target presence byte other than 0/1, a present
///   select slot at/past k_inventory_slot_count, or an action whose kind is at/past
///   k_action_kind_count, whose slot is at/past k_inventory_slot_count, whose basis pitch lies
///   outside the view-pitch range or whose thrust has a component outside {-1, 0, 1}, an aim
///   target or action basis point component beyond k_max_wire_coordinate_mm, or an action
///   shooter_velocity component beyond k_max_wire_speed_mm_s.
WorldInput deserializeWorldInput(std::vector<std::byte> const& bytes);
/// @throws std::runtime_error on a bad magic/version, a truncated buffer, a controls aim-target
///   presence byte other than 0/1, or an aim target component beyond k_max_wire_coordinate_mm.
PlayerInputState deserializePlayerInput(std::vector<std::byte> const& bytes);
/// \brief Decodes `serializePlayerControls`.
/// @throws std::runtime_error on a bad magic/version, an implausible count, a truncated buffer,
///   a `thrust_z` outside {-1, 0, 1}, a `view_pitch` outside [-k_pitch_quarter_turn_units,
///   +k_pitch_quarter_turn_units], an aim-target presence byte other than 0/1, or an aim target
///   component beyond k_max_wire_coordinate_mm.
std::vector<PlayerControls> deserializePlayerControls(std::vector<std::byte> const& bytes);

/// \brief The sections byte and tick a snapshot head (SnapshotRecords::head) carries.
struct SnapshotHead {
    SnapshotSections sections = SnapshotSections::k_agents_only;
    std::int64_t tick_ns = 0;
    bool operator==(SnapshotHead const&) const = default;
};

/// \brief Reads the sections and tick of `head`.
/// \detail A head starts `u32 magic, u8 version, u8 sections, i64 tick_ns` (little-endian; the
///   tick at byte offset 6). Returns nullopt when `head` is shorter than 14 bytes, its magic is
///   not the one serializeWorldState writes, or its version byte is not
///   k_snapshot_format_version. `sections` is the byte as written (bits this build does not know
///   are kept); bytes past offset 14 are not read. For every state, sections and owner,
///   `readSnapshotHead(snapshotRecords(state, sections, p, owner).head)` is
///   `SnapshotHead{sections, toNanos(state.tick)}`. Pure.
[[nodiscard]] std::optional<SnapshotHead> readSnapshotHead(std::span<std::byte const> head);

/// \brief One fixed-width little-endian integer of a serialized record.
struct WireField {
    /// Byte offset in the record.
    std::uint32_t offset = 0;
    /// 1, 2, 4 or 8.
    std::uint8_t width = 0;
    bool operator==(WireField const&) const = default;
};

/// \brief An agent record cut into its wire fields.
struct AgentRecordLayout {
    /// Every field in byte order: the first at offset 0, each next one at the previous offset
    /// plus its width, the last ending at the record's size.
    std::vector<WireField> fields;
    /// Index in `fields` of body.position.x; .y and .z are the next two.
    std::size_t position = 0;
    /// Index in `fields` of body.velocity.x; .y and .z are the next two.
    std::size_t velocity = 0;
    bool operator==(AgentRecordLayout const&) const = default;
};

/// \brief `record` cut into the fields deserializeWorldState reads for one agent record of a
///   snapshot with `sections`; nullopt when it is not exactly one such record.
/// \detail One field per primitive read: a u8, i8 or bool is width 1, a u16 or i16 width 2, a
///   u32 or i32 width 4, a u64, i64 or tick width 8. So a point or velocity is three width-8
///   fields, a normal three width-2 fields, and an optional tick or point a width-1 presence field
///   followed, when present, by its fields. With k_per_viewer the first field is the form byte
///   and the rest follow that form (the owner form has prev_position between position and
///   velocity, so `velocity == position + 6`; the public form has `velocity == position + 3`);
///   without it, the owner-form fields without a form byte. k_loadouts adds the loadout's weapon
///   bytes before the body. k_expiry_ticks changes no field: the same state with and without it
///   has the same layout, and no expiry check is applied. The field values are not part of the
///   result. For every record r in `snapshotRecords(state, sections, p, owner)`'s agent section,
///   `agentRecordLayout(sections, r.bytes)` has a value, and the three i64 at `position` and at
///   `velocity` are the agent's position (mm) and velocity (mm/s) as written.
///   nullopt when: a read runs past the end of `record`; a value is one deserializeWorldState
///   rejects in an agent record (form byte above 1, suit, team, weapon or other enum bytes out
///   of range, a coordinate or speed beyond its wire bound, a bool byte above 1 where the decode
///   rejects it, a negative countdown, a pivot count above capacity); or bytes are left after the
///   record. Pure.
[[nodiscard]] std::optional<AgentRecordLayout> agentRecordLayout(SnapshotSections sections,
                                                                 std::span<std::byte const> record);

/// \brief The bits of `sections` agentRecordLayout reads: k_loadouts and k_per_viewer.
/// \detail For every `sections` and record, `agentRecordLayout(sections, record) ==
///   agentRecordLayout(agentLayoutSections(sections), record)`.
[[nodiscard]] constexpr SnapshotSections agentLayoutSections(SnapshotSections sections) {
    return sections & (SnapshotSections::k_loadouts | SnapshotSections::k_per_viewer);
}

}  // namespace unbound
