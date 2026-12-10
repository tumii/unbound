/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/serialization.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

namespace {

using Bytes = std::vector<std::byte>;

// Distinct magics so a WorldState buffer can't be mistaken for a WorldInput
// one. Bump k_snapshot_format_version (serialization.hpp) on any wire-layout change -- dev
// formats are unversioned across commits, so there is no backward-compat reader.
constexpr std::uint32_t k_world_state_magic = 0x5A57'5346;      // "FSWZ"
constexpr std::uint32_t k_world_input_magic = 0x5A49'5346;      // "FSIZ"
constexpr std::uint32_t k_player_input_magic = 0x5A50'5346;     // "FSPZ"
constexpr std::uint32_t k_constraint_magic = 0x5A43'5346;       // "FSCZ" (session clamp)
constexpr std::uint32_t k_player_controls_magic = 0x5A4B'5346;  // "FSKZ" (controls batch)

// --- Little-endian fixed-width primitives ---

void putU8(Bytes& b, std::uint8_t v) { b.push_back(std::byte{v}); }
void putU16(Bytes& b, std::uint16_t v) {
    for (int i = 0; i < 2; ++i) putU8(b, static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
}
void putU32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) putU8(b, static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
}
void putU64(Bytes& b, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) putU8(b, static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
}
void putI8(Bytes& b, std::int8_t v) { putU8(b, std::bit_cast<std::uint8_t>(v)); }
void putI16(Bytes& b, std::int16_t v) { putU16(b, std::bit_cast<std::uint16_t>(v)); }
void putI32(Bytes& b, std::int32_t v) { putU32(b, std::bit_cast<std::uint32_t>(v)); }
void putI64(Bytes& b, std::int64_t v) { putU64(b, std::bit_cast<std::uint64_t>(v)); }
void putF64(Bytes& b, double v) { putU64(b, std::bit_cast<std::uint64_t>(v)); }
void putBool(Bytes& b, bool v) { putU8(b, v ? 1 : 0); }

/// \brief Bounds-checked little-endian cursor over serialized bytes.
/// \detail With a trace, every u8, u16, u32 and u64 read (and so every signed, f64 and bool read
///   built on them) appends one WireField {offset, width}.
class Reader {
   public:
    /// \brief Reads from `bytes`, which outlive the reader; appends to `trace` when not null.
    explicit Reader(std::span<std::byte const> bytes, std::vector<WireField>* trace = nullptr)
        : m_bytes(bytes), m_trace(trace) {}

    /// \brief Reads one byte.
    std::uint8_t u8() { return static_cast<std::uint8_t>(fixed(1)); }
    /// \brief Reads a little-endian u16.
    std::uint16_t u16() { return static_cast<std::uint16_t>(fixed(2)); }
    /// \brief Reads a little-endian u32.
    std::uint32_t u32() { return static_cast<std::uint32_t>(fixed(4)); }
    /// \brief Reads a little-endian u64.
    std::uint64_t u64() { return fixed(8); }
    std::int8_t i8() { return std::bit_cast<std::int8_t>(u8()); }
    std::int16_t i16() { return std::bit_cast<std::int16_t>(u16()); }
    std::int32_t i32() { return std::bit_cast<std::int32_t>(u32()); }
    std::int64_t i64() { return std::bit_cast<std::int64_t>(u64()); }
    double f64() { return std::bit_cast<double>(u64()); }
    bool boolean() { return u8() != 0; }

    std::size_t remaining() const { return m_bytes.size() - m_pos; }

   private:
    /// \brief Reads a `width`-byte little-endian unsigned value as one traced field.
    /// \throws std::runtime_error past the end.
    std::uint64_t fixed(std::uint8_t width) {
        if (width > remaining()) throw std::runtime_error("deserialize: buffer underflow");
        if (m_trace != nullptr)
            m_trace->push_back(WireField{static_cast<std::uint32_t>(m_pos), width});
        std::uint64_t v = 0;
        for (std::uint8_t i = 0; i < width; ++i)
            v |= std::uint64_t{std::to_integer<std::uint8_t>(m_bytes[m_pos + i])} << (8 * i);
        m_pos += width;
        return v;
    }

    std::span<std::byte const> m_bytes;
    std::vector<WireField>* m_trace = nullptr;
    std::size_t m_pos = 0;
};

// A hostile/corrupt element count must be rejected BEFORE reserve() -- a forged
// count of 0xFFFFFFFF would otherwise attempt a multi-GB allocation. Every
// element type encodes to well over 8 bytes, so any plausible count is bounded
// by remaining/8; this stays valid however the per-element layouts evolve.
std::uint32_t checkedCount(Reader& r) {
    std::uint32_t const count = r.u32();
    if (count > r.remaining() / 8) throw std::runtime_error("deserialize: implausible count");
    return count;
}

// Enum bytes off the wire index arrays (weapon cooldowns, suit/projectile
// tables), so an out-of-range value is UB downstream -- reject it here.
suit::SuitType checkedSuit(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= toUnderlying(suit::SuitType::k_count))
        throw std::runtime_error("deserialize: bad SuitType");
    return static_cast<suit::SuitType>(raw);
}
weapon::WeaponType checkedWeapon(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= toUnderlying(weapon::WeaponType::k_count))
        throw std::runtime_error("deserialize: bad weapon::WeaponType");
    return static_cast<weapon::WeaponType>(raw);
}
// An inventory-slot index off the wire (AgentLive::slots.current, PlayerIntents::
// select_slot) indexes straight into a k_inventory_slot_count-wide array downstream -- reject
// anything at or past it, the same as every other index byte this module decodes.
std::uint8_t checkedInventorySlot(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_inventory_slot_count) throw std::runtime_error("deserialize: bad inventory slot");
    return raw;
}
// A team byte off the wire is either a team in [0, k_max_teams] (0 = MERC,
// k_merc_team) or the spectator sentinel -- anything else is corrupt/forged.
std::uint8_t checkedTeam(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw > k_max_teams && raw != k_spectator_team)
        throw std::runtime_error("deserialize: bad team_id");
    return raw;
}
ArmItem checkedArmItem(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_arm_item_count) throw std::runtime_error("deserialize: bad ArmItem");
    return static_cast<ArmItem>(raw);
}
/// \brief Reads a `weapon::PayloadType` byte.
/// \return The payload the byte names.
/// \detail Throws `std::runtime_error` for a byte at/past `weapon::PayloadType::k_count`.
weapon::PayloadType checkedPayload(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= toUnderlying(weapon::PayloadType::k_count))
        throw std::runtime_error("deserialize: bad weapon::PayloadType");
    return static_cast<weapon::PayloadType>(raw);
}
/// \brief Reads a mine's payload: `checkedPayload`, and one of `armThrowPayloads()` (explosive,
///   impulse, shock, rubber), else throws `std::runtime_error`.
weapon::PayloadType checkedMinePayload(Reader& r) {
    weapon::PayloadType const payload = checkedPayload(r);
    std::span<weapon::PayloadType const> const payloads = armThrowPayloads();
    if (std::find(payloads.begin(), payloads.end(), payload) == payloads.end()) {
        throw std::runtime_error("deserialize: bad mine payload");
    }
    return payload;
}
/// \brief Reads a `ProjectileSpawn::weapon`: `checkedWeapon`, and a weapon whose body is not
///   `k_none`, else throws `std::runtime_error`.
/// \detail A projectile's body, behavior and payload are read off its weapon (`projectileBody` et
///   al., which assert on a body-less weapon).
weapon::WeaponType checkedProjectileWeapon(Reader& r) {
    weapon::WeaponType const w = checkedWeapon(r);
    if (weapon::projectile(w) == weapon::ProjectileType::k_none) {
        throw std::runtime_error("deserialize: projectile weapon fires no body");
    }
    return w;
}
/// \brief Reads a `AgentSpawn::arm_weapon` for an already decoded `arm_item`: `checkedWeapon`,
///   `fitsArmSlot`, and `arm_item` is `k_flag` or `armItemForWeapon` of it (state.hpp's legal set),
///   else throws `std::runtime_error`.
/// \detail A throwing arm (`k_grenade`) then always holds a body-bearing throwable.
weapon::WeaponType checkedArmWeapon(Reader& r, ArmItem arm_item) {
    weapon::WeaponType const w = checkedWeapon(r);
    if (!fitsArmSlot(w) || (arm_item != ArmItem::k_flag && arm_item != armItemForWeapon(w))) {
        throw std::runtime_error("deserialize: arm_weapon does not match the arm");
    }
    return w;
}
/// \brief Reads one i64 length component (mm) whose magnitude is at most
///   `k_max_wire_coordinate_mm`, else throws `std::runtime_error`.
ExactLength checkedLen(Reader& r) {
    std::int64_t const raw = r.i64();
    if (raw > k_max_wire_coordinate_mm || raw < -k_max_wire_coordinate_mm) {
        throw std::runtime_error("deserialize: length component out of range");
    }
    return exactLengthFromMm(raw);
}
/// \brief Reads one i64 velocity component (mm/s) whose magnitude is at most
///   `k_max_wire_speed_mm_s`, else throws `std::runtime_error`.
ExactSpeed checkedSpeed(Reader& r) {
    std::int64_t const raw = r.i64();
    if (raw > k_max_wire_speed_mm_s || raw < -k_max_wire_speed_mm_s) {
        throw std::runtime_error("deserialize: velocity component out of range");
    }
    return raw * (mm / s);
}
ProjectileMotion checkedProjectileMotion(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_projectile_motion_count) {
        throw std::runtime_error("deserialize: bad ProjectileMotion");
    }
    return static_cast<ProjectileMotion>(raw);
}
DeployableKind checkedDeployableKind(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_deployable_kind_count) {
        throw std::runtime_error("deserialize: bad DeployableKind");
    }
    return static_cast<DeployableKind>(raw);
}
FlagPhase checkedFlagPhase(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_flag_phase_count) throw std::runtime_error("deserialize: bad FlagPhase");
    return static_cast<FlagPhase>(raw);
}
/// \brief Reads a `FlagSpawn::team_id` byte: the owning stand's team in [0, k_max_teams], where 0
///        is the MERC flag; any byte above `k_max_teams`, the spectator byte 255 included, throws
///        `std::runtime_error("deserialize: bad flag team_id")`.
std::uint8_t checkedFlagTeam(Reader& r) {
    std::uint8_t const team = r.u8();
    if (team > k_max_teams) throw std::runtime_error("deserialize: bad flag team_id");
    return team;
}

// --- Typed sim-quantity helpers (canonical units: mm, mm/s, ns) ---

void putTick(Bytes& b, TickPoint t) { putI64(b, toNanos(t)); }
TickPoint getTick(Reader& r) { return tickFromNanos(r.i64()); }

void putNanos(Bytes& b, NanosecondI64 n) { putI64(b, toNanos(n)); }
NanosecondI64 getNanos(Reader& r) { return fromNanos(r.i64()); }

// AgentLive::vitals.spawn_hold_remaining_ns is counted down by step() and never negative on any
// legitimately produced state -- reject a forged/corrupt negative value here, same spirit as the
// checked* enum readers above.
NanosecondI64 checkedNonNegativeNanos(Reader& r, std::string_view field) {
    std::int64_t const raw = r.i64();
    if (raw < 0) throw std::runtime_error("deserialize: negative " + std::string(field));
    return fromNanos(raw);
}

// AgentLive::grapple.remaining_ns is counted down by step() and never
// negative on any legitimately produced state -- reject a forged/corrupt negative value here,
// same spirit as checkedNonNegativeNanos above.
NanosecondI64 checkedGrappleRemainingNs(Reader& r) {
    std::int64_t const raw = r.i64();
    if (raw < 0) throw std::runtime_error("deserialize: bad grapple.remaining_ns");
    return fromNanos(raw);
}

// AgentLive::grapple.target is a GrappleTargetKind byte -- reject any
// raw value at/past k_grapple_target_kind_count, same spirit as the checked* enum readers above.
GrappleTargetKind checkedGrappleTargetKind(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_grapple_target_kind_count) {
        throw std::runtime_error("deserialize: bad grapple.target");
    }
    return static_cast<GrappleTargetKind>(raw);
}

// AgentLive::grapple.attach_length_mm is a rounded rope path length, never negative on any
// legitimately produced state.
std::int32_t checkedGrappleAttachLengthMm(Reader& r) {
    std::int32_t const raw = r.i32();
    if (raw < 0) throw std::runtime_error("deserialize: bad grapple.attach_length_mm");
    return raw;
}

// AgentLive::grapple.phase is a GrapplePhase byte -- reject any raw value at/past
// k_grapple_phase_count.
GrapplePhase checkedGrapplePhase(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw >= k_grapple_phase_count) throw std::runtime_error("deserialize: bad grapple.phase");
    return static_cast<GrapplePhase>(raw);
}

// AgentLive::grapple.pivot_count never legitimately exceeds k_rope_max_pivots.
std::uint8_t checkedGrapplePivotCount(Reader& r) {
    std::uint8_t const raw = r.u8();
    if (raw > k_rope_max_pivots) throw std::runtime_error("deserialize: bad grapple.pivot_count");
    return raw;
}

// One live RopePivot's scalar fields: its kind byte below k_rope_pivot_kind_count, a winding of
// -1, 0 or +1 and a non-negative wrapped angle.
RopePivot checkedRopePivot(Reader& r) {
    RopePivot pivot;
    std::uint8_t const kind = r.u8();
    if (kind >= k_rope_pivot_kind_count) throw std::runtime_error("deserialize: bad pivot.kind");
    pivot.kind = static_cast<RopePivotKind>(kind);
    pivot.structure = r.u16();
    pivot.feature = r.u8();
    pivot.winding = r.i8();
    if (pivot.winding < -1 || pivot.winding > 1) {
        throw std::runtime_error("deserialize: bad pivot.winding");
    }
    pivot.wrapped_urad = r.i32();
    if (pivot.wrapped_urad < 0) throw std::runtime_error("deserialize: bad pivot.wrapped_urad");
    return pivot;
}

// Shared by AgentLive::look.view_pitch and AgentLive::melee.swing_pitch, both of which mirror
// PlayerInputState::view_pitch's own CLAMPED convention (common/angle.hpp) -- a forged/corrupt
// value outside the clamp bound is rejected here, same spirit as the checked* enum readers above.
// `field_name` names the offending field in the thrown message so a decode failure points at the
// field that actually failed rather than always blaming view_pitch.
std::int16_t checkedViewPitch(Reader& r, std::string_view field_name) {
    std::int16_t const raw = r.i16();
    if (raw < -k_pitch_quarter_turn_units || raw > k_pitch_quarter_turn_units) {
        throw std::runtime_error("deserialize: " + std::string(field_name) + " out of range");
    }
    return raw;
}

void putLen(Bytes& b, ExactLength q) { putI64(b, toMillimeters(q)); }
/// \brief Reads one range-checked i64 length component (`checkedLen`).
ExactLength getLen(Reader& r) { return checkedLen(r); }

void putSpeed(Bytes& b, ExactSpeed q) { putI64(b, q.numerical_value_in(mm / s)); }
/// \brief Reads one range-checked i64 velocity component (`checkedSpeed`).
ExactSpeed getSpeed(Reader& r) { return checkedSpeed(r); }

void putPoint(Bytes& b, Vec3Point<ExactLength> const& p) {
    putLen(b, p.x);
    putLen(b, p.y);
    putLen(b, p.z);
}
Vec3Point<ExactLength> getPoint(Reader& r) {
    ExactLength const x = getLen(r);
    ExactLength const y = getLen(r);
    ExactLength const z = getLen(r);
    return Vec3Point<ExactLength>{x, y, z};
}

// A narrower point encoding (i32 per axis) for the rope pivots' contact points
// (AgentLive::grapple.pivots) -- these never legitimately leave a map's own +-2.1km-plus range, so
// the wider i64 putPoint/getPoint pair would only spend bytes a live rope never needs.
void putI32Point(Bytes& b, Vec3Point<ExactLength> const& p) {
    putI32(b, static_cast<std::int32_t>(toMillimeters(p.x)));
    putI32(b, static_cast<std::int32_t>(toMillimeters(p.y)));
    putI32(b, static_cast<std::int32_t>(toMillimeters(p.z)));
}
Vec3Point<ExactLength> getI32Point(Reader& r) {
    std::int32_t const x = r.i32();
    std::int32_t const y = r.i32();
    std::int32_t const z = r.i32();
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

void putVel(Bytes& b, Vec3<ExactSpeed> const& v) {
    putSpeed(b, v.x);
    putSpeed(b, v.y);
    putSpeed(b, v.z);
}
Vec3<ExactSpeed> getVel(Reader& r) {
    ExactSpeed const x = getSpeed(r);
    ExactSpeed const y = getSpeed(r);
    ExactSpeed const z = getSpeed(r);
    return Vec3<ExactSpeed>{x, y, z};
}

// A (near-)unit normal as three fixed-point int16 axes (scaled by
// k_attach_normal_scale) -- integer wire, no raw-float escape hatch, matching
// how step() quantizes the same field into authoritative state.
void putNormal(Bytes& b, Vec3<double> const& n) {
    auto q = [](double v) {
        return static_cast<std::int16_t>(std::llround(v * k_attach_normal_scale));
    };
    putI16(b, q(n.x));
    putI16(b, q(n.y));
    putI16(b, q(n.z));
}
Vec3<double> getNormal(Reader& r) {
    double const x = r.i16() / k_attach_normal_scale;
    double const y = r.i16() / k_attach_normal_scale;
    double const z = r.i16() / k_attach_normal_scale;
    return Vec3<double>{x, y, z};
}

void putVec3d(Bytes& b, Vec3d const& v) {
    putF64(b, v.x);
    putF64(b, v.y);
    putF64(b, v.z);
}
Vec3d getVec3d(Reader& r) {
    double const x = r.f64();
    double const y = r.f64();
    double const z = r.f64();
    return Vec3d{x, y, z};
}

void putOptTick(Bytes& b, std::optional<TickPoint> const& o) {
    putBool(b, o.has_value());
    if (o.has_value()) putTick(b, *o);
}
std::optional<TickPoint> getOptTick(Reader& r) {
    if (!r.boolean()) return std::nullopt;
    return getTick(r);
}

// --- Aggregate encoders/decoders ---

void putSlice(Bytes& b, Slice const& s) {
    putVec3d(b, s.origin);
    putVec3d(b, s.direction);
}
Slice getSlice(Reader& r) {
    Slice s;
    s.origin = getVec3d(r);
    s.direction = getVec3d(r);
    return s;
}

/// \brief Writes an optional aim point: a presence byte (0 = none, 1 = present), then the point in
///   the `putPoint` layout when present.
void putOptionalPoint(Bytes& b, std::optional<Vec3Point<ExactLength>> const& point) {
    putBool(b, point.has_value());
    if (point.has_value()) putPoint(b, *point);
}
/// \brief Reads what `putOptionalPoint` wrote; throws on a presence byte other than 0/1.
std::optional<Vec3Point<ExactLength>> getOptionalPoint(Reader& r, char const* what) {
    std::uint8_t const present = r.u8();
    if (present > 1) throw std::runtime_error(std::string("deserialize: bad ") + what + " flag");
    if (present == 0) return std::nullopt;
    return getPoint(r);
}

void putControls(Bytes& b, PlayerControls const& controls) {
    putTick(b, controls.tick);
    putBool(b, controls.move_left);
    putBool(b, controls.move_right);
    putBool(b, controls.move_forward);
    putBool(b, controls.move_back);
    putBool(b, controls.jet_held);
    putI8(b, controls.thrust_z);
    putBool(b, controls.ski_held);
    putBool(b, controls.attach_held);
    putBool(b, controls.laser_held);
    putBool(b, controls.fire_held);
    putBool(b, controls.melee_held);
    putU16(b, controls.view_yaw);
    putI16(b, controls.view_pitch);
    putOptionalPoint(b, controls.aim_target);
}
PlayerControls getControls(Reader& r) {
    PlayerControls controls;
    controls.tick = getTick(r);
    controls.move_left = r.boolean();
    controls.move_right = r.boolean();
    controls.move_forward = r.boolean();
    controls.move_back = r.boolean();
    controls.jet_held = r.boolean();
    controls.thrust_z = r.i8();
    controls.ski_held = r.boolean();
    controls.attach_held = r.boolean();
    controls.laser_held = r.boolean();
    controls.fire_held = r.boolean();
    controls.melee_held = r.boolean();
    controls.view_yaw = r.u16();
    controls.view_pitch = r.i16();
    controls.aim_target = getOptionalPoint(r, "aim_target");
    return controls;
}

/// \brief Reads PlayerControls from the wire; throws on a thrust_z outside {-1, 0, 1}, a
///   view_pitch outside the view-pitch range or an aim-target presence byte other than 0/1.
PlayerControls getCheckedControls(Reader& r) {
    PlayerControls controls;
    controls.tick = getTick(r);
    controls.move_left = r.boolean();
    controls.move_right = r.boolean();
    controls.move_forward = r.boolean();
    controls.move_back = r.boolean();
    controls.jet_held = r.boolean();
    controls.thrust_z = r.i8();
    if (controls.thrust_z < -1 || controls.thrust_z > 1) {
        throw std::runtime_error("deserialize: thrust_z out of range");
    }
    controls.ski_held = r.boolean();
    controls.attach_held = r.boolean();
    controls.laser_held = r.boolean();
    controls.fire_held = r.boolean();
    controls.melee_held = r.boolean();
    controls.view_yaw = r.u16();
    controls.view_pitch = checkedViewPitch(r, "view_pitch");
    controls.aim_target = getOptionalPoint(r, "aim_target");
    return controls;
}

void putIntents(Bytes& b, PlayerIntents const& intents) {
    putBool(b, intents.jump_pressed);
    putBool(b, intents.dash_pressed);
    putBool(b, intents.fire_pressed);
    putBool(b, intents.melee_pressed);
    putBool(b, intents.reload_pressed);
    putBool(b, intents.throw_held);
    putBool(b, intents.select_slot.has_value());
    putU8(b, intents.select_slot.value_or(0));
}
/// \brief Reads PlayerIntents; throws on a select-slot presence byte other than 0/1 or a present
///   slot at/past k_inventory_slot_count.
PlayerIntents getIntents(Reader& r) {
    PlayerIntents intents;
    intents.jump_pressed = r.boolean();
    intents.dash_pressed = r.boolean();
    intents.fire_pressed = r.boolean();
    intents.melee_pressed = r.boolean();
    intents.reload_pressed = r.boolean();
    intents.throw_held = r.boolean();
    std::uint8_t const has_select = r.u8();
    if (has_select > 1) throw std::runtime_error("deserialize: bad select_slot flag");
    std::uint8_t const select = checkedInventorySlot(r);
    if (has_select == 1) intents.select_slot = select;
    return intents;
}

void putInput(Bytes& b, PlayerInputState const& in) {
    putControls(b, in.controls);
    putIntents(b, in.intents);
}
PlayerInputState getInput(Reader& r) {
    PlayerInputState in;
    in.controls = getControls(r);
    in.intents = getIntents(r);
    return in;
}

void putAction(Bytes& b, AgentAction const& action) {
    putU8(b, static_cast<std::uint8_t>(action.kind));
    putTick(b, action.tick);
    putU64(b, action.seq);
    putU8(b, action.slot);
    putU64(b, action.first_projectile_id);
    putPoint(b, action.basis.origin);
    putPoint(b, action.basis.aim_target);
    putVel(b, action.basis.shooter_velocity);
    putU16(b, action.basis.yaw);
    putI16(b, action.basis.pitch);
    for (std::int8_t const component : action.thrust) putI8(b, component);
}
/// \brief Reads one AgentAction; throws on a kind at/past k_action_kind_count, a slot at/past
///   k_inventory_slot_count, a basis pitch outside the view-pitch range or a thrust component
///   outside {-1, 0, 1}.
AgentAction getAction(Reader& r) {
    AgentAction action;
    std::uint8_t const kind = r.u8();
    if (kind >= k_action_kind_count) throw std::runtime_error("deserialize: bad action kind");
    action.kind = static_cast<ActionKind>(kind);
    action.tick = getTick(r);
    action.seq = r.u64();
    action.slot = checkedInventorySlot(r);
    action.first_projectile_id = r.u64();
    action.basis.origin = getPoint(r);
    action.basis.aim_target = getPoint(r);
    action.basis.shooter_velocity = getVel(r);
    action.basis.yaw = r.u16();
    action.basis.pitch = checkedViewPitch(r, "action pitch");
    for (std::int8_t& component : action.thrust) {
        component = r.i8();
        if (component < -1 || component > 1) {
            throw std::runtime_error("deserialize: action thrust out of range");
        }
    }
    return action;
}

void putAgentInput(Bytes& b, AgentInput const& in) {
    putControls(b, in.controls);
    if (PlayerIntents const* intents = std::get_if<PlayerIntents>(&in.decisions)) {
        putU8(b, 0);
        putIntents(b, *intents);
        return;
    }
    std::vector<AgentAction> const& actions = std::get<std::vector<AgentAction>>(in.decisions);
    putU8(b, 1);
    putU32(b, static_cast<std::uint32_t>(actions.size()));
    for (AgentAction const& action : actions) putAction(b, action);
}
/// \brief Reads one AgentInput; throws on a decisions tag other than 0 (intents) or 1 (actions).
AgentInput getAgentInput(Reader& r) {
    PlayerControls const controls = getControls(r);
    std::uint8_t const tag = r.u8();
    if (tag == 0) return AgentInput{PlayerInputState{controls, getIntents(r)}};
    if (tag != 1) throw std::runtime_error("deserialize: bad AgentInput tag");
    std::uint32_t const count = checkedCount(r);
    std::vector<AgentAction> actions;
    actions.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) actions.push_back(getAction(r));
    return AgentInput{controls, std::move(actions)};
}

void putLoadout(Bytes& b, AgentLoadout const& loadout) {
    for (weapon::WeaponType const& weapon : loadout.weapons)
        putU8(b, static_cast<std::uint8_t>(weapon));
}
AgentLoadout getLoadout(Reader& r) {
    AgentLoadout loadout;
    for (weapon::WeaponType& weapon : loadout.weapons) weapon = checkedWeapon(r);
    return loadout;
}

/// \brief Writes `body`; `prev_position` and both drains only when `owner_fields`.
void putBody(Bytes& b, AgentBody const& body, bool owner_fields) {
    putPoint(b, body.position);
    if (owner_fields) putPoint(b, body.prev_position);
    putVel(b, body.velocity);
    putBool(b, body.grounded);
    putNormal(b, body.ski_normal);
    if (owner_fields) {
        putI32(b, body.ski_lock_drain_millis);
        putI32(b, body.jet_drain_millis);
    }
    putBool(b, body.jetting);
    putNormal(b, body.jet_thrust_dir);
    putBool(b, body.skiing);
    putNormal(b, body.ski_heading);
    putBool(b, body.ski_locked);
    putU16(b, body.attach_work_mm_s);
    putNanos(b, body.jump_cooldown_remaining);
}
/// \brief Reads a body; without `owner_fields`, `prev_position` = `position` and both drains 0.
AgentBody getBody(Reader& r, bool owner_fields) {
    AgentBody body;
    body.position = getPoint(r);
    body.prev_position = owner_fields ? getPoint(r) : body.position;
    body.velocity = getVel(r);
    body.grounded = r.boolean();
    body.ski_normal = getNormal(r);
    if (owner_fields) {
        body.ski_lock_drain_millis = r.i32();
        body.jet_drain_millis = r.i32();
    }
    body.jetting = r.boolean();
    body.jet_thrust_dir = getNormal(r);
    body.skiing = r.boolean();
    body.ski_heading = getNormal(r);
    body.ski_locked = r.boolean();
    body.attach_work_mm_s = r.u16();
    body.jump_cooldown_remaining = checkedNonNegativeNanos(r, "jump_cooldown_remaining");
    return body;
}

void putVitals(Bytes& b, AgentVitals const& vitals, bool hold_until_release) {
    putI32(b, vitals.energy);
    putI32(b, vitals.armor);
    putI32(b, vitals.shield);
    putOptTick(b, vitals.last_damage);
    putNanos(b, vitals.spawn_hold_remaining_ns);
    putNanos(b, vitals.overcharge_remaining_ns);
    putBool(b, hold_until_release);
}
AgentVitals getVitals(Reader& r, bool* hold_until_release) {
    AgentVitals vitals;
    vitals.energy = r.i32();
    vitals.armor = r.i32();
    vitals.shield = r.i32();
    vitals.last_damage = getOptTick(r);
    vitals.spawn_hold_remaining_ns = checkedNonNegativeNanos(r, "spawn_hold_remaining_ns");
    vitals.overcharge_remaining_ns = checkedNonNegativeNanos(r, "overcharge_remaining_ns");
    std::uint8_t const hold_until_release_raw = r.u8();
    if (hold_until_release_raw > 1) {
        throw std::runtime_error("deserialize: bad hold_until_release");
    }
    *hold_until_release = hold_until_release_raw != 0;
    return vitals;
}

void putSlots(Bytes& b, AgentSlots const& slots) {
    putU8(b, slots.current);
    putOptTick(b, slots.switched_at);
    for (NanosecondI64 const& cooldown : slots.cooldown_remaining) putNanos(b, cooldown);
    for (std::uint8_t const& rounds : slots.magazine_rounds) putU8(b, rounds);
    for (NanosecondI64 const& reload : slots.magazine_reload_remaining) putNanos(b, reload);
    putNanos(b, slots.spin_ns);
}
AgentSlots getSlots(Reader& r) {
    AgentSlots slots;
    slots.current = checkedInventorySlot(r);
    slots.switched_at = getOptTick(r);
    for (NanosecondI64& cooldown : slots.cooldown_remaining) cooldown = getNanos(r);
    for (std::uint8_t& rounds : slots.magazine_rounds) rounds = r.u8();
    for (NanosecondI64& reload : slots.magazine_reload_remaining) reload = getNanos(r);
    slots.spin_ns = getNanos(r);
    return slots;
}

void putArm(Bytes& b, AgentArm const& arm, weapon::WeaponType arm_weapon) {
    putNanos(b, arm.charge_ns);
    putNanos(b, arm.cooldown_remaining);
    putU8(b, static_cast<std::uint8_t>(arm.item));
    putU8(b, static_cast<std::uint8_t>(arm_weapon));
    putU8(b, arm.items_ready);
    putNanos(b, arm.refill_remaining_ns);
}
AgentArm getArm(Reader& r, weapon::WeaponType* arm_weapon) {
    AgentArm arm;
    arm.charge_ns = getNanos(r);
    arm.cooldown_remaining = getNanos(r);
    arm.item = checkedArmItem(r);
    *arm_weapon = checkedArmWeapon(r, arm.item);
    arm.items_ready = r.u8();
    arm.refill_remaining_ns = getNanos(r);
    return arm;
}

void putGrapple(Bytes& b, AgentGrapple const& grapple) {
    putU8(b, static_cast<std::uint8_t>(grapple.phase));
    putU8(b, static_cast<std::uint8_t>(grapple.target));
    putU64(b, grapple.target_id);
    putI32(b, grapple.attach_length_mm);
    putPoint(b, grapple.anchor);
    putI32(b, static_cast<std::int32_t>(grapple.hook_velocity.x.numerical_value_in(mm / s)));
    putI32(b, static_cast<std::int32_t>(grapple.hook_velocity.y.numerical_value_in(mm / s)));
    putI32(b, static_cast<std::int32_t>(grapple.hook_velocity.z.numerical_value_in(mm / s)));
    putNanos(b, grapple.remaining_ns);
    putU8(b, grapple.pivot_count);
    for (std::uint8_t i = 0; i < grapple.pivot_count; ++i) {
        RopePivot const& pivot = grapple.pivots[i];
        putU8(b, static_cast<std::uint8_t>(pivot.kind));
        putU16(b, pivot.structure);
        putU8(b, pivot.feature);
        putI8(b, pivot.winding);
        putI32(b, pivot.wrapped_urad);
        putI32Point(b, pivot.far_point);
        putI32Point(b, pivot.owner_point);
    }
}
AgentGrapple getGrapple(Reader& r) {
    AgentGrapple grapple;
    grapple.phase = checkedGrapplePhase(r);
    grapple.target = checkedGrappleTargetKind(r);
    grapple.target_id = r.u64();
    grapple.attach_length_mm = checkedGrappleAttachLengthMm(r);
    grapple.anchor = getPoint(r);
    std::int32_t const vx = r.i32();
    std::int32_t const vy = r.i32();
    std::int32_t const vz = r.i32();
    grapple.hook_velocity = Vec3<ExactSpeed>{vx * (mm / s), vy * (mm / s), vz * (mm / s)};
    grapple.remaining_ns = checkedGrappleRemainingNs(r);
    grapple.pivot_count = checkedGrapplePivotCount(r);
    for (std::uint8_t i = 0; i < grapple.pivot_count; ++i) {
        RopePivot pivot = checkedRopePivot(r);
        pivot.far_point = getI32Point(r);
        pivot.owner_point = getI32Point(r);
        grapple.pivots[i] = pivot;
    }
    return grapple;
}

void putMelee(Bytes& b, AgentMelee const& melee) {
    putNanos(b, melee.swing_remaining_ns);
    putNanos(b, melee.cooldown_remaining);
    putU16(b, melee.swing_yaw);
    putI16(b, melee.swing_pitch);
    putBool(b, melee.deployed);
    putOptTick(b, melee.deployed_at);
}
AgentMelee getMelee(Reader& r) {
    AgentMelee melee;
    melee.swing_remaining_ns = getNanos(r);
    melee.cooldown_remaining = getNanos(r);
    melee.swing_yaw = r.u16();
    melee.swing_pitch = checkedViewPitch(r, "melee.swing_pitch");
    melee.deployed = r.boolean();
    melee.deployed_at = getOptTick(r);
    return melee;
}

/// \brief Writes `held` as one u16: bits 0-8 the nine level flags, bits 9-10 the thrust code
///   (0 for 0, 1 for +1, 2 for -1; any other thrust_z as 0), bits 11-15 zero.
void putHeld(Bytes& b, HeldControls const& held) {
    unsigned const thrust_code = held.thrust_z == 1 ? 1U : held.thrust_z == -1 ? 2U : 0U;
    unsigned const bits = (held.move_left ? 1U : 0U) | (held.move_right ? 1U << 1 : 0U) |
                          (held.move_forward ? 1U << 2 : 0U) | (held.move_back ? 1U << 3 : 0U) |
                          (held.jet_held ? 1U << 4 : 0U) | (held.ski_held ? 1U << 5 : 0U) |
                          (held.attach_held ? 1U << 6 : 0U) | (held.fire_held ? 1U << 7 : 0U) |
                          (held.melee_held ? 1U << 8 : 0U) | (thrust_code << 9);
    putU16(b, static_cast<std::uint16_t>(bits));
}
/// \brief Reads putHeld's u16.
/// \throws std::runtime_error on thrust code 3 or any bit 11-15 set.
HeldControls getHeld(Reader& r) {
    unsigned const bits = r.u16();
    if ((bits >> 11) != 0) throw std::runtime_error("deserialize: bad look.held high bits");
    unsigned const thrust_code = (bits >> 9) & 3U;
    if (thrust_code == 3) throw std::runtime_error("deserialize: bad look.held thrust code");
    HeldControls held;
    held.move_left = (bits & 1U) != 0;
    held.move_right = (bits & (1U << 1)) != 0;
    held.move_forward = (bits & (1U << 2)) != 0;
    held.move_back = (bits & (1U << 3)) != 0;
    held.jet_held = (bits & (1U << 4)) != 0;
    held.ski_held = (bits & (1U << 5)) != 0;
    held.attach_held = (bits & (1U << 6)) != 0;
    held.fire_held = (bits & (1U << 7)) != 0;
    held.melee_held = (bits & (1U << 8)) != 0;
    held.thrust_z = static_cast<std::int8_t>(thrust_code == 1 ? 1 : thrust_code == 2 ? -1 : 0);
    return held;
}

/// \brief Writes `look`; `aim_target` only when `owner_fields`.
void putLook(Bytes& b, AgentLook const& look, bool owner_fields) {
    putU16(b, look.view_yaw);
    putI16(b, look.view_pitch);
    if (owner_fields) putOptionalPoint(b, look.aim_target);
    putBool(b, look.laser_on);
    putHeld(b, look.held);
    putBool(b, look.large_laser_off);
    putNanos(b, look.laser_warmup_ns);
    putBool(b, look.laser_mark.has_value());
    if (look.laser_mark.has_value()) putU64(b, *look.laser_mark);
}
/// \brief Reads a look; without `owner_fields`, no aim target.
AgentLook getLook(Reader& r, bool owner_fields) {
    AgentLook look;
    look.view_yaw = r.u16();
    look.view_pitch = checkedViewPitch(r, "view_pitch");
    if (owner_fields) look.aim_target = getOptionalPoint(r, "aim_target");
    look.laser_on = r.boolean();
    look.held = getHeld(r);
    look.large_laser_off = r.boolean();
    look.laser_warmup_ns = getNanos(r);
    std::uint8_t const mark_raw = r.u8();
    if (mark_raw > 1) throw std::runtime_error("deserialize: bad laser_mark");
    if (mark_raw == 1) look.laser_mark = r.u64();
    return look;
}

/// \brief Writes `p`; its loadout only when `with_loadout` (SnapshotSections::k_loadouts); the
///   owner-only fields only when `owner_fields`.
void putPlayer(Bytes& b, PlayerState const& p, bool with_loadout, bool owner_fields) {
    putU64(b, p.spawn.agent_id);
    putU64(b, p.live.projectiles_spawned);
    putU8(b, static_cast<std::uint8_t>(p.spawn.suit_type));
    putU8(b, p.spawn.team_id);
    if (with_loadout) putLoadout(b, p.spawn.loadout);
    putBody(b, p.live.body, owner_fields);
    putVitals(b, p.live.vitals, p.spawn.hold_until_release);
    putSlots(b, p.live.slots);
    putArm(b, p.live.arm, p.spawn.arm_weapon);
    putGrapple(b, p.live.grapple);
    putMelee(b, p.live.melee);
    putLook(b, p.live.look, owner_fields);
}
/// \brief Reads an agent; its loadout only when `with_loadout`, else `AgentLoadout{}`; the
///   owner-only fields only when `owner_fields`, else as publicAgentView fills them.
PlayerState getPlayer(Reader& r, bool with_loadout, bool owner_fields) {
    PlayerState p;
    p.spawn.agent_id = r.u64();
    p.live.projectiles_spawned = r.u64();
    p.spawn.suit_type = checkedSuit(r);
    p.spawn.team_id = checkedTeam(r);
    if (with_loadout) p.spawn.loadout = getLoadout(r);
    p.live.body = getBody(r, owner_fields);
    p.live.vitals = getVitals(r, &p.spawn.hold_until_release);
    p.live.slots = getSlots(r);
    p.live.arm = getArm(r, &p.spawn.arm_weapon);
    p.live.grapple = getGrapple(r);
    p.live.melee = getMelee(r);
    p.live.look = getLook(r, owner_fields);
    return p;
}

/// \brief One agent's record in a snapshot with `sections`, countdowns as held: with k_per_viewer
///   the form byte (1 when `owner_form`) and the matching form, else the whole agent.
void putAgentRecordForm(Bytes& b, PlayerState const& p, SnapshotSections sections,
                        bool owner_form) {
    bool const with_loadouts = hasSection(sections, SnapshotSections::k_loadouts);
    if (!hasSection(sections, SnapshotSections::k_per_viewer)) {
        putPlayer(b, p, with_loadouts, true);
        return;
    }
    putU8(b, owner_form ? std::uint8_t{1} : std::uint8_t{0});
    putPlayer(b, p, with_loadouts, owner_form);
}

/// \brief A countdown `v` as its expiry tick: 0 when `v` is 0, else `tick_ns + k * v`.
/// \pre tick_ns >= 0, v >= 0, tick_ns + k * v <= INT64_MAX.
NanosecondI64 toExpiry(NanosecondI64 v, std::int64_t tick_ns, std::int64_t k) {
    std::int64_t const raw = toNanos(v);
    return fromNanos(raw == 0 ? 0 : tick_ns + k * raw);
}

/// \brief The countdown an expiry tick `w` stands for: 0 when `w` is 0, else `(w - tick_ns) / k`.
/// \pre tick_ns >= 0.
/// \throws std::runtime_error when `w` is non-zero and at most `tick_ns`, or `w - tick_ns` is not
///   a multiple of `k`.
NanosecondI64 fromExpiry(NanosecondI64 w, std::int64_t tick_ns, std::int64_t k) {
    std::int64_t const raw = toNanos(w);
    if (raw == 0) return fromNanos(0);
    if (raw <= tick_ns)
        throw std::runtime_error("deserialize: expiry tick not after snapshot tick");
    std::int64_t const span = raw - tick_ns;
    if (span % k != 0) throw std::runtime_error("deserialize: odd half-rate expiry tick");
    return fromNanos(span / k);
}

/// \brief Applies `convert(field, k)` to every countdown of `p` that k_expiry_ticks lists, with
///   k = 2 for the slot countdowns of every slot other than `p`'s current one, else 1.
template <typename Convert>
void forEachAgentCountdown(PlayerState& p, Convert convert) {
    AgentLive& live = p.live;
    convert(live.body.jump_cooldown_remaining, 1);
    convert(live.vitals.spawn_hold_remaining_ns, 1);
    convert(live.vitals.overcharge_remaining_ns, 1);
    for (std::size_t i = 0; i < live.slots.cooldown_remaining.size(); ++i) {
        std::int64_t const k = i == live.slots.current ? 1 : 2;
        convert(live.slots.cooldown_remaining[i], k);
        convert(live.slots.magazine_reload_remaining[i], k);
    }
    convert(live.arm.cooldown_remaining, 1);
    convert(live.arm.refill_remaining_ns, 1);
    convert(live.grapple.remaining_ns, 1);
    convert(live.melee.swing_remaining_ns, 1);
    convert(live.melee.cooldown_remaining, 1);
}

/// \brief `p` with every listed countdown replaced by its expiry tick (see toExpiry).
PlayerState agentWithExpiryTicks(PlayerState p, std::int64_t tick_ns) {
    forEachAgentCountdown(
        p, [tick_ns](NanosecondI64& v, std::int64_t k) { v = toExpiry(v, tick_ns, k); });
    return p;
}

/// \brief Turns every listed countdown of a decoded `p` back from its expiry tick (see
///   fromExpiry; throws as it does).
void agentFromExpiryTicks(PlayerState& p, std::int64_t tick_ns) {
    forEachAgentCountdown(
        p, [tick_ns](NanosecondI64& w, std::int64_t k) { w = fromExpiry(w, tick_ns, k); });
}

/// \brief `d` with its mine arm and fire cooldown countdowns as expiry ticks (k = 1).
DeployableState deployableWithExpiryTicks(DeployableState d, std::int64_t tick_ns) {
    d.live.mine_arm_remaining_ns = toExpiry(d.live.mine_arm_remaining_ns, tick_ns, 1);
    d.live.fire_cooldown_remaining_ns = toExpiry(d.live.fire_cooldown_remaining_ns, tick_ns, 1);
    return d;
}

/// \brief Turns a decoded `d`'s two countdowns back from expiry ticks (throws as fromExpiry).
void deployableFromExpiryTicks(DeployableState& d, std::int64_t tick_ns) {
    d.live.mine_arm_remaining_ns = fromExpiry(d.live.mine_arm_remaining_ns, tick_ns, 1);
    d.live.fire_cooldown_remaining_ns = fromExpiry(d.live.fire_cooldown_remaining_ns, tick_ns, 1);
}

/// \brief `f` with its return countdown as an expiry tick (k = 1).
FlagState flagWithExpiryTicks(FlagState f, std::int64_t tick_ns) {
    f.live.return_remaining_ns = toExpiry(f.live.return_remaining_ns, tick_ns, 1);
    return f;
}

/// \brief Turns a decoded `f`'s return countdown back from its expiry tick (throws as fromExpiry).
void flagFromExpiryTicks(FlagState& f, std::int64_t tick_ns) {
    f.live.return_remaining_ns = fromExpiry(f.live.return_remaining_ns, tick_ns, 1);
}

/// \brief putAgentRecordForm of `p`, with its listed countdowns as expiry ticks relative to
///   `tick_ns` when `sections` has k_expiry_ticks.
void putAgentRecord(Bytes& b, PlayerState const& p, SnapshotSections sections, bool owner_form,
                    std::int64_t tick_ns) {
    if (!hasSection(sections, SnapshotSections::k_expiry_ticks)) {
        putAgentRecordForm(b, p, sections, owner_form);
        return;
    }
    putAgentRecordForm(b, agentWithExpiryTicks(p, tick_ns), sections, owner_form);
}

void putShockwaveHits(Bytes& b, ShockwaveHits const& h) {
    std::size_t const agents = std::min<std::size_t>(h.agent_count, h.agents.size());
    putU8(b, static_cast<std::uint8_t>(agents));
    for (std::size_t i = 0; i < agents; ++i) putU64(b, h.agents[i]);
    std::size_t const flags = std::min<std::size_t>(h.flag_count, h.flags.size());
    putU8(b, static_cast<std::uint8_t>(flags));
    for (std::size_t i = 0; i < flags; ++i) putU64(b, h.flags[i]);
    putU8(b, h.bounces);
}
ShockwaveHits getShockwaveHits(Reader& r) {
    ShockwaveHits h;
    h.agent_count = r.u8();
    if (h.agent_count > h.agents.size()) {
        throw std::runtime_error("deserialize: shockwave agent count above capacity");
    }
    for (std::size_t i = 0; i < h.agent_count; ++i) h.agents[i] = r.u64();
    h.flag_count = r.u8();
    if (h.flag_count > h.flags.size()) {
        throw std::runtime_error("deserialize: shockwave flag count above capacity");
    }
    for (std::size_t i = 0; i < h.flag_count; ++i) h.flags[i] = r.u64();
    h.bounces = r.u8();
    return h;
}

void putProjectile(Bytes& b, ProjectileState const& p) {
    putU64(b, p.spawn.id);
    putU64(b, p.spawn.owner);
    putU8(b, p.spawn.owner_team);
    putTick(b, p.spawn.spawn_timestamp);
    putPoint(b, p.spawn.origin);
    putPoint(b, p.live.position);
    putPoint(b, p.live.prev_position);
    putVel(b, p.live.velocity);
    putBool(b, p.live.should_despawn);
    putU8(b, static_cast<std::uint8_t>(p.spawn.weapon));
    putU8(b, static_cast<std::uint8_t>(p.live.motion));
    putNanos(b, p.live.armed_remaining_ns);
    putU64(b, p.live.attached_agent);
    putLen(b, p.live.attach_offset.x);
    putLen(b, p.live.attach_offset.y);
    putLen(b, p.live.attach_offset.z);
    putOptTick(b, p.live.left_map_at);
    if (weapon::projectile(p.spawn.weapon) == weapon::ProjectileType::k_shockwave) {
        putShockwaveHits(b, p.live.shockwave_hits);
    }
}
ProjectileState getProjectile(Reader& r) {
    ProjectileState p;
    p.spawn.id = r.u64();
    p.spawn.owner = r.u64();
    p.spawn.owner_team = checkedTeam(r);
    p.spawn.spawn_timestamp = getTick(r);
    p.spawn.origin = getPoint(r);
    p.live.position = getPoint(r);
    p.live.prev_position = getPoint(r);
    p.live.velocity = getVel(r);
    p.live.should_despawn = r.boolean();
    p.spawn.weapon = checkedProjectileWeapon(r);
    bool const flag_projectile_id = (p.spawn.id & k_flag_projectile_id_flag) != 0 &&
                                    (p.spawn.id & k_deployable_projectile_id_flag) == 0;
    if (p.spawn.weapon == weapon::WeaponType::k_flag_throw && !flag_projectile_id) {
        throw std::runtime_error("deserialize: flag projectile without a flag projectile id");
    }
    p.live.motion = checkedProjectileMotion(r);
    p.live.armed_remaining_ns = getNanos(r);
    p.live.attached_agent = r.u64();
    p.live.attach_offset.x = getLen(r);
    p.live.attach_offset.y = getLen(r);
    p.live.attach_offset.z = getLen(r);
    p.live.left_map_at = getOptTick(r);
    if (weapon::projectile(p.spawn.weapon) == weapon::ProjectileType::k_shockwave) {
        p.live.shockwave_hits = getShockwaveHits(r);
    }
    return p;
}

void putHalfExtents(Bytes& b, Vec3<ExactLength> const& v) {
    putI32(b, static_cast<std::int32_t>(toMillimeters(v.x)));
    putI32(b, static_cast<std::int32_t>(toMillimeters(v.y)));
    putI32(b, static_cast<std::int32_t>(toMillimeters(v.z)));
}
Vec3<ExactLength> getHalfExtents(Reader& r) {
    ExactLength const x = exactLengthFromMm(r.i32());
    ExactLength const y = exactLengthFromMm(r.i32());
    ExactLength const z = exactLengthFromMm(r.i32());
    return Vec3<ExactLength>{x, y, z};
}

void putDeployable(Bytes& b, DeployableState const& d) {
    putU64(b, d.spawn.id);
    putU64(b, d.spawn.owner);
    putU8(b, d.spawn.team_id);
    putPoint(b, d.live.center);
    putHalfExtents(b, d.spawn.half_extents);
    putU16(b, d.spawn.yaw);
    putI32(b, d.live.hitpoints);
    putI32(b, d.spawn.hitpoints_max);
    putI32(b, d.live.shield);
    putI32(b, d.spawn.shield_max);
    putOptTick(b, d.live.last_damage);
    putU8(b, static_cast<std::uint8_t>(d.spawn.kind));
    putU8(b, static_cast<std::uint8_t>(d.spawn.payload));
    putBool(b, d.live.mine_armed);
    putI32(b, d.live.mine_nearest_mm);
    putI64(b, toNanos(d.live.mine_arm_remaining_ns));
    putTick(b, d.live.mine_armed_at);
    putBool(b, d.live.mine_alert);
    putBool(b, d.spawn.mine_hovers);
    putU16(b, d.live.aim_yaw);
    putI16(b, d.live.aim_pitch);
    putI32(b, d.live.aim_yaw_rate);
    putI64(b, toNanos(d.live.fire_cooldown_remaining_ns));
    putU32(b, d.live.rounds_fired);
    putU8(b, d.live.burst_remaining);
    putBool(b, d.live.marked_agent.has_value());
    if (d.live.marked_agent.has_value()) putU64(b, *d.live.marked_agent);
    putBool(b, d.live.tracked_agent.has_value());
    if (d.live.tracked_agent.has_value()) putU64(b, *d.live.tracked_agent);
    putBool(b, d.live.falling);
    putVel(b, d.live.fall_velocity);
}
DeployableState getDeployable(Reader& r) {
    DeployableState d;
    d.spawn.id = r.u64();
    d.spawn.owner = r.u64();
    d.spawn.team_id = checkedTeam(r);
    d.live.center = getPoint(r);
    d.spawn.half_extents = getHalfExtents(r);
    if (d.spawn.half_extents.x <= 0 * mm || d.spawn.half_extents.y <= 0 * mm ||
        d.spawn.half_extents.z <= 0 * mm) {
        throw std::runtime_error("deserialize: bad deployable half_extents");
    }
    d.spawn.yaw = r.u16();
    d.live.hitpoints = r.i32();
    d.spawn.hitpoints_max = r.i32();
    if (d.spawn.hitpoints_max < 1)
        throw std::runtime_error("deserialize: bad deployable hitpoints_max");
    if (d.live.hitpoints > d.spawn.hitpoints_max)
        throw std::runtime_error("deserialize: bad deployable hitpoints");
    d.live.shield = r.i32();
    d.spawn.shield_max = r.i32();
    if (d.spawn.shield_max < 0) throw std::runtime_error("deserialize: bad deployable shield_max");
    if (d.live.shield < 0 || d.live.shield > d.spawn.shield_max) {
        throw std::runtime_error("deserialize: bad deployable shield");
    }
    d.live.last_damage = getOptTick(r);
    d.spawn.kind = checkedDeployableKind(r);
    d.spawn.payload = checkedMinePayload(r);
    std::uint8_t const mine_armed_raw = r.u8();
    if (mine_armed_raw > 1) throw std::runtime_error("deserialize: bad deployable mine_armed");
    d.live.mine_armed = mine_armed_raw != 0;
    d.live.mine_nearest_mm = r.i32();
    if (d.live.mine_nearest_mm < 0) {
        throw std::runtime_error("deserialize: bad deployable mine_nearest_mm");
    }
    std::int64_t const mine_arm_remaining_raw = r.i64();
    if (mine_arm_remaining_raw < 0) {
        throw std::runtime_error("deserialize: bad deployable mine_arm_remaining_ns");
    }
    d.live.mine_arm_remaining_ns = fromNanos(mine_arm_remaining_raw);
    d.live.mine_armed_at = getTick(r);
    std::uint8_t const mine_alert_raw = r.u8();
    if (mine_alert_raw > 1) throw std::runtime_error("deserialize: bad deployable mine_alert");
    d.live.mine_alert = mine_alert_raw != 0;
    std::uint8_t const mine_hovers_raw = r.u8();
    if (mine_hovers_raw > 1) throw std::runtime_error("deserialize: bad deployable mine_hovers");
    d.spawn.mine_hovers = mine_hovers_raw != 0;
    d.live.aim_yaw = r.u16();
    d.live.aim_pitch = r.i16();
    if (d.live.aim_pitch < -k_pitch_quarter_turn_units ||
        d.live.aim_pitch > k_pitch_quarter_turn_units) {
        throw std::runtime_error("deserialize: bad deployable aim_pitch");
    }
    d.live.aim_yaw_rate = r.i32();
    // A generous (2x) margin over the turret's own documented turn-rate limit -- the wire value
    // is a deterministic sim output, never hand-authored, so this is a corruption guard, not a
    // tight bound.
    double const turn_rate_max_rad_per_s =
        d.spawn.kind == DeployableKind::k_marker_turret
            ? extension<weapon::Marker>(weapon::WeaponType::k_marker)->turn_rate_max_rad_per_s
            : weapon::k_protector_spec.turn_rate_max_rad_per_s;
    double const max_aim_yaw_rate_units =
        2.0 * angleUnitsPerSecondFromRadians(turn_rate_max_rad_per_s);
    if (static_cast<double>(std::abs(d.live.aim_yaw_rate)) > max_aim_yaw_rate_units) {
        throw std::runtime_error("deserialize: bad deployable aim_yaw_rate");
    }
    std::int64_t const cooldown_raw = r.i64();
    if (cooldown_raw < 0) throw std::runtime_error("deserialize: bad deployable fire_cooldown");
    d.live.fire_cooldown_remaining_ns = fromNanos(cooldown_raw);
    d.live.rounds_fired = r.u32();
    d.live.burst_remaining = r.u8();
    if (d.live.burst_remaining > weapon::k_protector_spec.burst_shots_after_target_lost) {
        throw std::runtime_error("deserialize: bad deployable burst_remaining");
    }
    std::uint8_t const marked_raw = r.u8();
    if (marked_raw > 1) throw std::runtime_error("deserialize: bad deployable marked_agent");
    if (marked_raw == 1) d.live.marked_agent = r.u64();
    std::uint8_t const tracked_raw = r.u8();
    if (tracked_raw > 1) throw std::runtime_error("deserialize: bad deployable tracked_agent");
    if (tracked_raw == 1) d.live.tracked_agent = r.u64();
    std::uint8_t const falling_raw = r.u8();
    if (falling_raw > 1) throw std::runtime_error("deserialize: bad deployable falling");
    d.live.falling = falling_raw == 1;
    d.live.fall_velocity = getVel(r);
    if (!d.live.falling &&
        (d.live.fall_velocity.x != 0 * mm / s || d.live.fall_velocity.y != 0 * mm / s ||
         d.live.fall_velocity.z != 0 * mm / s))
        throw std::runtime_error("deserialize: bad deployable fall_velocity");
    return d;
}

void putFlag(Bytes& b, FlagState const& f) {
    putU8(b, f.spawn.team_id);
    putU8(b, static_cast<std::uint8_t>(f.live.phase));
    putPoint(b, f.spawn.stand);
    putPoint(b, f.live.position);
    putVel(b, f.live.velocity);
    putU64(b, f.live.holder);
    putNanos(b, f.live.return_remaining_ns);
    putU32(b, f.live.launches);
    putNormal(b, f.live.plant_normal);
}
FlagState getFlag(Reader& r) {
    FlagState f;
    f.spawn.team_id = checkedFlagTeam(r);
    f.live.phase = checkedFlagPhase(r);
    f.spawn.stand = getPoint(r);
    f.live.position = getPoint(r);
    f.live.velocity = getVel(r);
    f.live.holder = r.u64();
    f.live.return_remaining_ns = checkedNonNegativeNanos(r, "return_remaining_ns");
    f.live.launches = r.u32();
    f.live.plant_normal = getNormal(r);
    return f;
}

void putExplosion(Bytes& b, Explosion const& e) {
    putPoint(b, e.position);
    putU8(b, static_cast<std::uint8_t>(e.source_weapon));
    putTick(b, e.spawn_timestamp);
}
/// \brief Reads an `Explosion::source_weapon`: `checkedWeapon`, and a weapon with a
///   `weapon::Explosion`, else throws `std::runtime_error`.
/// \detail An explosion's radius, push and payload are read off that extension (`explosionRadius`
///   et al., which assert on its absence).
weapon::WeaponType checkedExplosionWeapon(Reader& r) {
    weapon::WeaponType const w = checkedWeapon(r);
    if (!yieldPropertiesForWeapon(w).has_explosion) {
        throw std::runtime_error("deserialize: explosion source weapon does not explode");
    }
    return w;
}
void putRubberPatch(Bytes& b, RubberPatch const& patch) {
    putPoint(b, patch.center);
    putU8(b, static_cast<std::uint8_t>(patch.source_weapon));
    putTick(b, patch.spawn_tick);
}
/// \brief Reads one `RubberPatch`; throws `std::runtime_error` for a `source_weapon` whose payload
///   is not `k_rubber` or that has no `weapon::Explosion`.
RubberPatch getRubberPatch(Reader& r) {
    RubberPatch patch;
    patch.center = getPoint(r);
    weapon::WeaponType const w = checkedWeapon(r);
    if (weapon::payload(w) != weapon::PayloadType::k_rubber ||
        !yieldPropertiesForWeapon(w).has_explosion) {
        throw std::runtime_error("deserialize: bad rubber patch");
    }
    patch.source_weapon = w;
    patch.spawn_tick = getTick(r);
    return patch;
}
Explosion getExplosion(Reader& r) {
    Explosion e;
    e.position = getPoint(r);
    e.source_weapon = checkedExplosionWeapon(r);
    e.spawn_timestamp = getTick(r);
    return e;
}

// ISSUE 26-11-18-17 Replays lose the buckler block and break flashes
void putAgentPresentation(Bytes& b, std::uint64_t agent_id, AgentPresentation const& p) {
    putU64(b, agent_id);
    putNormal(b, p.ski_axis);
    putBool(b, p.ski_preparing);
    putBool(b, p.ski_lock_assisting);
    putBool(b, p.structure_supported);
    putOptTick(b, p.last_dash_at);
    putOptTick(b, p.last_shield_block);
    putU16(b, p.last_damage_yaw);
    putU8(b, p.previous_slot);
    putU8(b, p.hand_slot.has_value() ? 1 : 0);
    if (p.hand_slot.has_value()) putU8(b, *p.hand_slot);
    putBool(b, p.spin_rising);
    for (SlotPath const& path : p.slot_paths) {
        putU8(b, static_cast<std::uint8_t>(path.kind));
        if (path.kind == SlotPathKind::k_none) continue;
        putBool(b, path.reversed);
        putNanos(b, path.at);
    }
    putF64(b, p.step_dip.numerical_value_in(mm));
    putOptTick(b, p.step_dip_at);
}
AgentPresentation getAgentPresentation(Reader& r) {
    AgentPresentation p;
    p.ski_axis = getNormal(r);
    p.ski_preparing = r.boolean();
    p.ski_lock_assisting = r.boolean();
    p.structure_supported = r.boolean();
    p.last_dash_at = getOptTick(r);
    p.last_shield_block = getOptTick(r);
    p.last_damage_yaw = r.u16();
    p.previous_slot = checkedInventorySlot(r);
    std::uint8_t const hand_slot_presence = r.u8();
    if (hand_slot_presence > 1) throw std::runtime_error("deserialize: bad hand_slot presence");
    if (hand_slot_presence == 1) p.hand_slot = checkedInventorySlot(r);
    p.spin_rising = r.boolean();
    for (SlotPath& path : p.slot_paths) {
        std::uint8_t const kind = r.u8();
        if (kind > static_cast<std::uint8_t>(SlotPathKind::k_stow)) {
            throw std::runtime_error("deserialize: bad slot path kind");
        }
        if (kind == 0) continue;
        path.kind = static_cast<SlotPathKind>(kind);
        std::uint8_t const reversed = r.u8();
        if (reversed > 1) throw std::runtime_error("deserialize: bad slot path direction");
        path.reversed = reversed == 1;
        path.at = getNanos(r);
        if (path.at < 0 * ns) throw std::runtime_error("deserialize: negative slot path time");
    }
    double const step_dip = r.f64();
    if (!std::isfinite(step_dip) || step_dip < 0.0) {
        throw std::runtime_error("deserialize: bad presentation step dip");
    }
    p.step_dip = step_dip * mm;
    p.step_dip_at = getOptTick(r);
    return p;
}

void putPresentation(Bytes& b, WorldPresentation const& presentation) {
    putU32(b, static_cast<std::uint32_t>(presentation.agents.size()));
    for (auto const& [agent_id, agent] : presentation.agents) {
        putAgentPresentation(b, agent_id, agent);
    }
    putU32(b, static_cast<std::uint32_t>(presentation.flags.size()));
    for (FlagPresentation const& flag : presentation.flags) {
        putOptTick(b, flag.grabbed_at);
        putPoint(b, flag.grabbed_from);
    }
}
WorldPresentation getPresentation(Reader& r) {
    WorldPresentation presentation;
    std::uint32_t const agent_count = checkedCount(r);
    for (std::uint32_t i = 0; i < agent_count; ++i) {
        std::uint64_t const agent_id = r.u64();
        presentation.agents[agent_id] = getAgentPresentation(r);
    }
    std::uint32_t const flag_count = checkedCount(r);
    presentation.flags.reserve(flag_count);
    for (std::uint32_t i = 0; i < flag_count; ++i) {
        FlagPresentation flag;
        flag.grabbed_at = getOptTick(r);
        flag.grabbed_from = getPoint(r);
        presentation.flags.push_back(flag);
    }
    return presentation;
}

}  // namespace

PlayerState publicAgentView(PlayerState agent) {
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.ski_lock_drain_millis = 0;
    agent.live.body.jet_drain_millis = 0;
    agent.live.look.aim_target.reset();
    return agent;
}

WorldState viewedBy(WorldState state, std::optional<std::uint64_t> owner) {
    for (PlayerState& a : state.agents) {
        if (owner != a.spawn.agent_id) a = publicAgentView(std::move(a));
    }
    return state;
}

std::optional<SnapshotRecord> ownerAgentRecord(WorldState const& state, SnapshotSections sections,
                                               std::uint64_t agent_id) {
    for (PlayerState const& a : state.agents) {
        if (a.spawn.agent_id != agent_id) continue;
        SnapshotRecord r;
        r.key = agent_id;
        putAgentRecord(r.bytes, a, sections | SnapshotSections::k_per_viewer, true,
                       toNanos(state.tick));
        return r;
    }
    return std::nullopt;
}

SnapshotRecords snapshotRecords(WorldState const& state, SnapshotSections sections,
                                WorldPresentation const* presentation,
                                std::optional<std::uint64_t> owner) {
    SnapshotRecords records;
    Bytes& head = records.head;
    putU32(head, k_world_state_magic);
    putU8(head, k_snapshot_format_version);
    putU8(head, static_cast<std::uint8_t>(sections));
    putTick(head, state.tick);
    std::int64_t const tick_ns = toNanos(state.tick);
    bool const expiry_ticks = hasSection(sections, SnapshotSections::k_expiry_ticks);
    putU64(head, state.next_deployable_id);
    putNanos(head, state.rules.flag_return_ns);
    putSlice(head, state.rules.slice);
    auto section = [&records](RecordSection s) -> std::vector<SnapshotRecord>& {
        return records.sections[static_cast<std::size_t>(s)];
    };
    for (PlayerState const& a : state.agents) {
        SnapshotRecord& r = section(RecordSection::k_agents).emplace_back();
        r.key = a.spawn.agent_id;
        putAgentRecord(r.bytes, a, sections, owner == a.spawn.agent_id, tick_ns);
    }
    if (hasSection(sections, SnapshotSections::k_projectiles)) {
        for (ProjectileState const& p : state.projectiles) {
            SnapshotRecord& r = section(RecordSection::k_projectiles).emplace_back();
            r.key = p.spawn.id;
            putProjectile(r.bytes, p);
        }
    }
    if (hasSection(sections, SnapshotSections::k_explosions)) {
        for (std::size_t i = 0; i < state.explosions.size(); ++i) {
            SnapshotRecord& r = section(RecordSection::k_explosions).emplace_back();
            r.key = i;
            putExplosion(r.bytes, state.explosions[i]);
        }
    }
    if (hasSection(sections, SnapshotSections::k_deployables)) {
        for (DeployableState const& d : state.deployables) {
            SnapshotRecord& r = section(RecordSection::k_deployables).emplace_back();
            r.key = d.spawn.id;
            putDeployable(r.bytes, expiry_ticks ? deployableWithExpiryTicks(d, tick_ns) : d);
        }
    }
    // Flags ride EVERY snapshot, lean or full alike -- not gated by any SnapshotSections bit,
    // since a carried flag moves every tick and a joined client must see it without asking for
    // the heavier sections.
    for (std::size_t i = 0; i < state.flags.size(); ++i) {
        SnapshotRecord& r = section(RecordSection::k_flags).emplace_back();
        r.key = i;
        FlagState const& f = state.flags[i];
        putFlag(r.bytes, expiry_ticks ? flagWithExpiryTicks(f, tick_ns) : f);
    }
    for (std::size_t i = 0; i < state.rubber_patches.size(); ++i) {
        SnapshotRecord& r = section(RecordSection::k_rubber_patches).emplace_back();
        r.key = i;
        putRubberPatch(r.bytes, state.rubber_patches[i]);
    }
    if (hasSection(sections, SnapshotSections::k_presentation))
        putPresentation(records.tail, *presentation);
    return records;
}

SnapshotRecords narrowedRecords(SnapshotRecords const& records, SnapshotSections narrower) {
    constexpr std::size_t k_sections_byte = 5;
    SnapshotRecords narrowed;
    narrowed.head = records.head;
    if (narrowed.head.size() > k_sections_byte)
        narrowed.head[k_sections_byte] = static_cast<std::byte>(narrower);
    auto const keep = [&](RecordSection s) {
        auto const i = static_cast<std::size_t>(s);
        narrowed.sections[i] = records.sections[i];
    };
    keep(RecordSection::k_agents);
    if (hasSection(narrower, SnapshotSections::k_projectiles)) keep(RecordSection::k_projectiles);
    if (hasSection(narrower, SnapshotSections::k_explosions)) keep(RecordSection::k_explosions);
    if (hasSection(narrower, SnapshotSections::k_deployables)) keep(RecordSection::k_deployables);
    keep(RecordSection::k_flags);
    keep(RecordSection::k_rubber_patches);
    if (hasSection(narrower, SnapshotSections::k_presentation)) narrowed.tail = records.tail;
    return narrowed;
}

std::vector<std::byte> serializeWorldState(WorldState const& state, SnapshotSections sections,
                                           WorldPresentation const* presentation,
                                           std::optional<std::uint64_t> owner) {
    return joinSnapshotRecords(snapshotRecords(state, sections, presentation, owner));
}

WorldState deserializeWorldState(std::vector<std::byte> const& bytes,
                                 SnapshotSections* sections_out,
                                 WorldPresentation* presentation_out,
                                 std::optional<std::uint64_t>* owner_out) {
    Reader r(bytes);
    if (r.u32() != k_world_state_magic)
        throw std::runtime_error("deserialize: bad WorldState magic");
    if (r.u8() != k_snapshot_format_version)
        throw std::runtime_error("deserialize: unsupported version");
    auto const sections = static_cast<SnapshotSections>(r.u8());
    if (sections_out) *sections_out = sections;
    WorldState state;
    state.tick = getTick(r);
    std::int64_t const tick_ns = toNanos(state.tick);
    bool const expiry_ticks = hasSection(sections, SnapshotSections::k_expiry_ticks);
    if (expiry_ticks && tick_ns < 0)
        throw std::runtime_error("deserialize: negative tick with expiry ticks");
    state.next_deployable_id = r.u64();
    if (state.next_deployable_id < 1) {
        throw std::runtime_error("deserialize: bad next_deployable_id");
    }
    state.rules.flag_return_ns = checkedNonNegativeNanos(r, "flag_return_ns");
    state.rules.slice = getSlice(r);
    std::uint32_t const agent_count = checkedCount(r);
    state.agents.reserve(agent_count);
    bool const with_loadouts = hasSection(sections, SnapshotSections::k_loadouts);
    bool const per_viewer = hasSection(sections, SnapshotSections::k_per_viewer);
    std::optional<std::uint64_t> owner;
    for (std::uint32_t i = 0; i < agent_count; ++i) {
        if (!per_viewer) {
            state.agents.push_back(getPlayer(r, with_loadouts, true));
            if (expiry_ticks) agentFromExpiryTicks(state.agents.back(), tick_ns);
            continue;
        }
        std::uint8_t const form = r.u8();
        if (form > 1) throw std::runtime_error("deserialize: bad agent form");
        if (form == 1 && owner.has_value())
            throw std::runtime_error("deserialize: second owner-form agent");
        state.agents.push_back(getPlayer(r, with_loadouts, form == 1));
        if (expiry_ticks) agentFromExpiryTicks(state.agents.back(), tick_ns);
        if (form == 1) owner = state.agents.back().spawn.agent_id;
    }
    if (owner_out != nullptr) *owner_out = owner;
    std::uint32_t const projectile_count = checkedCount(r);
    state.projectiles.reserve(projectile_count);
    for (std::uint32_t i = 0; i < projectile_count; ++i)
        state.projectiles.push_back(getProjectile(r));
    std::uint32_t const explosion_count = checkedCount(r);
    state.explosions.reserve(explosion_count);
    for (std::uint32_t i = 0; i < explosion_count; ++i) state.explosions.push_back(getExplosion(r));
    std::uint32_t const deployable_count = checkedCount(r);
    state.deployables.reserve(deployable_count);
    for (std::uint32_t i = 0; i < deployable_count; ++i) {
        state.deployables.push_back(getDeployable(r));
        if (expiry_ticks) deployableFromExpiryTicks(state.deployables.back(), tick_ns);
    }
    std::uint32_t const flag_count = checkedCount(r);
    state.flags.reserve(flag_count);
    for (std::uint32_t i = 0; i < flag_count; ++i) {
        state.flags.push_back(getFlag(r));
        if (expiry_ticks) flagFromExpiryTicks(state.flags.back(), tick_ns);
    }
    std::uint32_t const rubber_patch_count = checkedCount(r);
    state.rubber_patches.reserve(rubber_patch_count);
    for (std::uint32_t i = 0; i < rubber_patch_count; ++i) {
        state.rubber_patches.push_back(getRubberPatch(r));
    }
    if (hasSection(sections, SnapshotSections::k_presentation)) {
        WorldPresentation presentation = getPresentation(r);
        if (presentation_out != nullptr) *presentation_out = std::move(presentation);
    } else if (presentation_out != nullptr) {
        *presentation_out = WorldPresentation{};
    }
    return state;
}

std::vector<std::byte> serializeWorldInput(WorldInput const& input) {
    Bytes b;
    putU32(b, k_world_input_magic);
    putU8(b, k_snapshot_format_version);
    putU32(b, static_cast<std::uint32_t>(input.agent_inputs.size()));
    for (AgentInput const& in : input.agent_inputs) putAgentInput(b, in);
    return b;
}

WorldInput deserializeWorldInput(std::vector<std::byte> const& bytes) {
    Reader r(bytes);
    if (r.u32() != k_world_input_magic)
        throw std::runtime_error("deserialize: bad WorldInput magic");
    if (r.u8() != k_snapshot_format_version)
        throw std::runtime_error("deserialize: unsupported version");
    WorldInput input;
    std::uint32_t const count = checkedCount(r);
    input.agent_inputs.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) input.agent_inputs.push_back(getAgentInput(r));
    return input;
}

std::vector<std::byte> serializePlayerInput(PlayerInputState const& input) {
    Bytes b;
    putU32(b, k_player_input_magic);
    putU8(b, k_snapshot_format_version);
    putInput(b, input);
    return b;
}

PlayerInputState deserializePlayerInput(std::vector<std::byte> const& bytes) {
    Reader r(bytes);
    if (r.u32() != k_player_input_magic)
        throw std::runtime_error("deserialize: bad PlayerInput magic");
    if (r.u8() != k_snapshot_format_version)
        throw std::runtime_error("deserialize: unsupported version");
    return getInput(r);
}

std::vector<std::byte> serializePlayerControls(std::vector<PlayerControls> const& controls) {
    Bytes b;
    putU32(b, k_player_controls_magic);
    putU8(b, k_snapshot_format_version);
    putU32(b, static_cast<std::uint32_t>(controls.size()));
    for (PlayerControls const& entry : controls) putControls(b, entry);
    return b;
}

std::vector<PlayerControls> deserializePlayerControls(std::vector<std::byte> const& bytes) {
    Reader r(bytes);
    if (r.u32() != k_player_controls_magic)
        throw std::runtime_error("deserialize: bad PlayerControls magic");
    if (r.u8() != k_snapshot_format_version)
        throw std::runtime_error("deserialize: unsupported version");
    std::vector<PlayerControls> controls;
    std::uint32_t const count = checkedCount(r);
    controls.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) controls.push_back(getCheckedControls(r));
    return controls;
}

std::vector<std::byte> serializeMovementConstraint(MovementConstraint const& constraint) {
    Bytes b;
    putU32(b, k_constraint_magic);
    putU8(b, k_snapshot_format_version);
    putBool(b, constraint.clamped());
    if (constraint.clamped()) putSlice(b, constraint.slice());
    return b;
}

MovementConstraint deserializeMovementConstraint(std::vector<std::byte> const& bytes) {
    Reader r(bytes);
    if (r.u32() != k_constraint_magic)
        throw std::runtime_error("deserialize: bad MovementConstraint magic");
    if (r.u8() != k_snapshot_format_version)
        throw std::runtime_error("deserialize: unsupported version");
    if (!r.boolean()) return freeHeading();
    return clampedTo(getSlice(r));
}

std::optional<SnapshotHead> readSnapshotHead(std::span<std::byte const> head) {
    if (head.size() < 14) return std::nullopt;
    Reader r(head);
    if (r.u32() != k_world_state_magic) return std::nullopt;
    if (r.u8() != k_snapshot_format_version) return std::nullopt;
    SnapshotHead out;
    out.sections = static_cast<SnapshotSections>(r.u8());
    out.tick_ns = r.i64();
    return out;
}

std::optional<AgentRecordLayout> agentRecordLayout(SnapshotSections sections,
                                                   std::span<std::byte const> record) {
    AgentRecordLayout layout;
    Reader r(record, &layout.fields);
    bool const with_loadouts = hasSection(sections, SnapshotSections::k_loadouts);
    bool const per_viewer = hasSection(sections, SnapshotSections::k_per_viewer);
    bool owner_fields = true;
    try {
        if (per_viewer) {
            std::uint8_t const form = r.u8();
            if (form > 1) return std::nullopt;
            owner_fields = form == 1;
        }
        static_cast<void>(getPlayer(r, with_loadouts, owner_fields));
    } catch (std::runtime_error const&) {
        return std::nullopt;
    }
    if (r.remaining() != 0) return std::nullopt;
    layout.position =
        (per_viewer ? 1 : 0) + 4 + (with_loadouts ? AgentLoadout{}.weapons.size() : 0);
    layout.velocity = layout.position + (owner_fields ? 6 : 3);
    return layout;
}

}  // namespace unbound
