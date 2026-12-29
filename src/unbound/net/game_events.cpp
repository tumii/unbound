/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/game_events.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/types.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/events.hpp"

namespace unbound {

std::vector<NetGameEvent> toNetEvents(WorldStepEvents const& events) {
    std::vector<NetGameEvent> out;
    out.reserve(events.fires.size() + events.attaches.size() + events.explosions.size() +
                events.despawns.size() + events.melee_swings.size());
    for (FireEvent const& f : events.fires) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_fire,
            .tick = f.tick,
            .owner = f.owner,
            .projectile_id = f.projectile_id,
            .weapon = f.weapon,
            .position = f.position,
            .velocity = f.velocity,
        });
    }
    for (AttachEvent const& a : events.attaches) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_attach,
            .tick = a.tick,
            .owner = a.owner,
            .projectile_id = a.projectile_id,
            .weapon = weapon::WeaponType::k_none,
            .position = Vec3Point<ExactLength>{},
            .velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
            .attached_agent = a.agent_id,
            .attach_offset = a.offset,
        });
    }
    std::vector<bool> despawn_taken(events.despawns.size(), false);
    auto const push_despawn = [&](DespawnEvent const& d) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_despawn,
            .tick = d.tick,
            .owner = d.owner,
            .projectile_id = d.projectile_id,
            .weapon = d.weapon,
            .position = d.position,
            .velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        });
    };
    for (ExplosionEvent const& e : events.explosions) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_explosion,
            .tick = e.tick,
            .owner = e.owner,
            .projectile_id = e.projectile_id,
            .weapon = e.weapon,
            .position = e.position,
            .velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        });
        for (std::size_t i = 0; i < events.despawns.size(); ++i) {
            if (events.despawns[i].projectile_id != e.projectile_id) continue;
            if (!despawn_taken[i]) push_despawn(events.despawns[i]);
            despawn_taken[i] = true;
            break;
        }
    }
    for (std::size_t i = 0; i < events.despawns.size(); ++i) {
        if (!despawn_taken[i]) push_despawn(events.despawns[i]);
    }
    for (MeleeSwingEvent const& m : events.melee_swings) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_melee_swing,
            .tick = m.tick,
            .owner = m.owner,
            .projectile_id = 0,
            .weapon = weapon::WeaponType::k_none,
            .position = m.position,
            .velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        });
    }
    return out;
}

std::optional<DamageTakenData> damageTakenBy(WorldStepEvents const& events, std::uint64_t agent_id,
                                             std::int32_t pool_after) {
    std::optional<DamageTakenData> taken;
    std::int32_t largest = 0;
    for (DamageEvent const& d : events.damage) {
        if (d.target_agent != agent_id || d.amount <= 0) continue;
        if (!taken) {
            taken = DamageTakenData{0, std::max(0, pool_after), d.source};
            largest = d.amount;
        } else if (d.amount > largest) {
            largest = d.amount;
            taken->source = d.source;
        }
        taken->amount += d.amount;
    }
    return taken;
}

std::optional<HitConfirmData> hitConfirmFor(WorldStepEvents const& events, std::uint64_t agent_id) {
    std::optional<HitConfirmData> confirm;
    for (DamageEvent const& d : events.damage) {
        if (d.source_owner != agent_id || d.target_agent == agent_id || d.amount <= 0) continue;
        if (!confirm) confirm = HitConfirmData{d.target_agent, false};
        if (d.midair) return HitConfirmData{d.target_agent, true};
    }
    return confirm;
}

std::optional<std::uint64_t> blockedHitFor(WorldStepEvents const& events, std::uint64_t agent_id) {
    if (hitConfirmFor(events, agent_id)) return std::nullopt;
    for (BucklerBlockEvent const& b : events.buckler_blocks) {
        if (b.source_owner == agent_id && b.target_agent != agent_id) return b.target_agent;
    }
    return std::nullopt;
}

std::vector<NetGameEvent> bounceNetEvents(std::vector<BounceEvent> const& bounces) {
    std::vector<NetGameEvent> out;
    out.reserve(bounces.size());
    for (BounceEvent const& b : bounces) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_bounce,
            .tick = b.tick,
            .owner = b.owner,
            .projectile_id = b.projectile_id,
            .weapon = b.weapon,
            .position = b.position,
            .velocity = b.velocity,
        });
    }
    return out;
}

namespace {

using Bytes = std::vector<std::byte>;

void putU8(Bytes& b, std::uint8_t v) { b.push_back(std::byte{v}); }

/// \brief a + b modulo 2^64.
std::int64_t wrappingAdd(std::int64_t a, std::int64_t b) {
    return std::bit_cast<std::int64_t>(std::bit_cast<std::uint64_t>(a) +
                                       std::bit_cast<std::uint64_t>(b));
}

/// \brief a - b modulo 2^64.
std::int64_t wrappingSubtract(std::int64_t a, std::int64_t b) {
    return std::bit_cast<std::int64_t>(std::bit_cast<std::uint64_t>(a) -
                                       std::bit_cast<std::uint64_t>(b));
}

/// \brief Reader over one datagram that throws on a read past its end or a malformed varint.
class Reader {
   public:
    Reader(Bytes const& bytes, std::size_t pos) : m_bytes(bytes), m_pos(pos) {}

    /// \brief The next byte; throws on truncation.
    std::uint8_t u8() {
        if (m_pos >= m_bytes.size()) throw std::runtime_error("net message: truncated game events");
        return std::to_integer<std::uint8_t>(m_bytes[m_pos++]);
    }
    /// \brief The next unsigned varint; throws as readVarint.
    std::uint64_t varint() { return readVarint(m_bytes, m_pos); }
    /// \brief The next zigzag varint; throws as readVarint.
    std::int64_t zigzagVarint() { return readZigzagVarint(m_bytes, m_pos); }

   private:
    Bytes const& m_bytes;
    std::size_t m_pos;
};

/// \brief The next length component (a position or attach-offset axis, mm); throws when its
///   magnitude exceeds `k_max_wire_coordinate_mm`.
std::int64_t checkedLength(Reader& r) {
    std::int64_t const v = r.zigzagVarint();
    if (v > k_max_wire_coordinate_mm || v < -k_max_wire_coordinate_mm) {
        throw std::runtime_error("net message: coordinate out of range");
    }
    return v;
}

/// \brief The next velocity component (mm/s); throws when its magnitude exceeds
///   `k_max_wire_speed_mm_s`.
std::int64_t checkedSpeed(Reader& r) {
    std::int64_t const v = r.zigzagVarint();
    if (v > k_max_wire_speed_mm_s || v < -k_max_wire_speed_mm_s) {
        throw std::runtime_error("net message: velocity out of range");
    }
    return v;
}

/// \brief The next three checked length components (mm) as a point.
Vec3Point<ExactLength> readPosition(Reader& r) {
    std::int64_t const x = checkedLength(r);
    std::int64_t const y = checkedLength(r);
    std::int64_t const z = checkedLength(r);
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

/// \brief The next three zigzag varints (mm) as differences from `previous`; throws when a sum is
///   beyond +-k_max_wire_coordinate_mm.
Vec3Point<ExactLength> readPositionAfter(Reader& r, Vec3Point<ExactLength> const& previous) {
    auto const next = [&](ExactLength before) {
        std::int64_t const v = wrappingAdd(toMillimeters(before), r.zigzagVarint());
        if (v > k_max_wire_coordinate_mm || v < -k_max_wire_coordinate_mm) {
            throw std::runtime_error("net message: coordinate out of range");
        }
        return exactLengthFromMm(v);
    };
    ExactLength const x = next(previous.x);
    ExactLength const y = next(previous.y);
    ExactLength const z = next(previous.z);
    return Vec3Point<ExactLength>{x, y, z};
}

/// \brief The next three checked length components (mm) as an offset.
Vec3<ExactLength> readOffset(Reader& r) {
    std::int64_t const x = checkedLength(r);
    std::int64_t const y = checkedLength(r);
    std::int64_t const z = checkedLength(r);
    return Vec3<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

/// \brief The next three checked velocity components (mm/s).
Vec3<ExactSpeed> readVelocity(Reader& r) {
    std::int64_t const x = checkedSpeed(r);
    std::int64_t const y = checkedSpeed(r);
    std::int64_t const z = checkedSpeed(r);
    return Vec3<ExactSpeed>{x * (mm / s), y * (mm / s), z * (mm / s)};
}

/// \brief The next weapon byte; throws when it is at or past `k_count`.
weapon::WeaponType readWeapon(Reader& r) {
    std::uint8_t const weapon = r.u8();
    if (weapon >= toUnderlying(weapon::WeaponType::k_count)) {
        throw std::runtime_error("net message: bad weapon");
    }
    return static_cast<weapon::WeaponType>(weapon);
}

/// \brief Appends the three axes of a point as zigzag varints (mm).
void putPosition(Bytes& out, Vec3Point<ExactLength> const& p) {
    appendZigzagVarint(out, toMillimeters(p.x));
    appendZigzagVarint(out, toMillimeters(p.y));
    appendZigzagVarint(out, toMillimeters(p.z));
}

/// \brief Appends the three axes of an offset as zigzag varints (mm).
void putOffset(Bytes& out, Vec3<ExactLength> const& v) {
    appendZigzagVarint(out, toMillimeters(v.x));
    appendZigzagVarint(out, toMillimeters(v.y));
    appendZigzagVarint(out, toMillimeters(v.z));
}

/// \brief The projectile id XOR (owner << 32): a round's id becomes its count. Its own inverse.
std::uint64_t foldedId(std::uint64_t projectile_id, std::uint64_t owner) {
    return projectile_id ^ (owner << 32);
}

/// \brief Whether a kind carries a projectile id and a weapon (fire, bounce, explosion, despawn).
bool carriesWeapon(NetEventKind kind) {
    return kind == NetEventKind::k_fire || kind == NetEventKind::k_bounce ||
           kind == NetEventKind::k_explosion || kind == NetEventKind::k_despawn;
}

/// \brief Whether a kind carries a velocity (fire, bounce).
bool carriesVelocity(NetEventKind kind) {
    return kind == NetEventKind::k_fire || kind == NetEventKind::k_bounce;
}

/// \brief What an entry holds: bits 0 to 2 of its head byte. The first six are the NetEventKind
///   of the same value.
enum class EntryForm : std::uint8_t {
    k_fire = toUnderlying(NetEventKind::k_fire),
    k_explosion = toUnderlying(NetEventKind::k_explosion),
    k_despawn = toUnderlying(NetEventKind::k_despawn),
    k_attach = toUnderlying(NetEventKind::k_attach),
    k_bounce = toUnderlying(NetEventKind::k_bounce),
    k_melee_swing = toUnderlying(NetEventKind::k_melee_swing),
    k_explosion_and_despawn = 6,
    k_despawn_from_launch = 7,
};

/// \brief How an entry gives its time: bits 3 and 4 of its head byte.
enum class TickCode : std::uint8_t {
    k_header = 0,        ///< the header tick, nothing written
    k_ticks_before = 1,  ///< a varint of whole ticks before the header tick
    k_nanoseconds = 2,   ///< the zigzag varint of the time itself, ns
};

constexpr std::uint8_t k_form_mask = 0x07;
constexpr int k_tick_code_shift = 3;
constexpr std::uint8_t k_tick_code_mask = 0x03;
constexpr std::uint8_t k_same_shot_bit = 0x20;
constexpr std::uint8_t k_unused_head_bits = 0xC0;

/// \brief The farthest tick from 0, either way, whose time in ns fits 64 bits.
constexpr std::int64_t k_max_header_tick =
    std::numeric_limits<std::int64_t>::max() / k_physics_tick_ns;

/// \brief The latest time an entry may give, ns: a time in [0, this] can be shifted by a tick, and
///   two of them subtracted, without overflow.
constexpr std::int64_t k_max_event_time_ns = std::int64_t{1} << 62;

/// \brief Whether `ev`'s time is a whole number of ticks.
bool onWholeTick(NetGameEvent const& ev) { return toNanos(ev.tick) % k_physics_tick_ns == 0; }

/// \brief The header tick of a message with `events`: their greatest whole tick, 0 without one.
std::int64_t headerTick(std::span<NetGameEvent const> events) {
    std::optional<std::int64_t> latest;
    for (NetGameEvent const& ev : events) {
        if (!onWholeTick(ev)) continue;
        std::int64_t const tick = toNanos(ev.tick) / k_physics_tick_ns;
        latest = std::max(latest.value_or(tick), tick);
    }
    return latest.value_or(0);
}

/// \brief Whether `despawn` is the end of the round whose blast `explosion` is, at the same tick
///   and place, so that both go out as one entry.
bool joins(NetGameEvent const& explosion, NetGameEvent const& despawn) {
    return explosion.kind == NetEventKind::k_explosion && despawn.kind == NetEventKind::k_despawn &&
           !despawn.from_launch && explosion.tick == despawn.tick &&
           explosion.owner == despawn.owner && explosion.projectile_id == despawn.projectile_id &&
           explosion.weapon == despawn.weapon && explosion.position.x == despawn.position.x &&
           explosion.position.y == despawn.position.y && explosion.position.z == despawn.position.z;
}

/// \brief The form of the entry that starts with `events.front()`.
/// \pre `events` is not empty.
EntryForm entryForm(std::span<NetGameEvent const> events) {
    NetGameEvent const& ev = events.front();
    if (events.size() > 1 && joins(ev, events[1])) return EntryForm::k_explosion_and_despawn;
    if (ev.kind == NetEventKind::k_despawn && ev.from_launch) {
        return EntryForm::k_despawn_from_launch;
    }
    return static_cast<EntryForm>(ev.kind);
}

/// \brief How many events an entry of `form` holds.
std::size_t eventsIn(EntryForm form) { return form == EntryForm::k_explosion_and_despawn ? 2 : 1; }

/// \brief Whether `ev` continues the shot of the event before it in its message: both carry a
///   weapon, the same one, the owner is the same and the id one higher (wrapping).
bool sameShot(NetGameEvent const& previous, NetGameEvent const& ev) {
    return carriesWeapon(previous.kind) && carriesWeapon(ev.kind) && previous.owner == ev.owner &&
           previous.weapon == ev.weapon && ev.projectile_id == previous.projectile_id + 1;
}

/// \brief Appends the k_game_events header; its last byte is the entry count.
void putGameEventsHeader(Bytes& out, std::uint32_t map_generation, std::int64_t header_tick,
                         std::size_t count) {
    putU8(out, static_cast<std::uint8_t>(MessageType::k_game_events));
    appendVarint(out, map_generation);
    appendZigzagVarint(out, header_tick);
    putU8(out, static_cast<std::uint8_t>(count));
}

/// \brief Appends the entry of `form` for `ev` as encodeGameEvents writes it; `previous` is the
///   event before it in the message, null for the first entry.
/// \detail The first entry of a message continues no shot, so an entry that moves to a new message
///   is encoded again with `previous` null.
void putEntry(Bytes& out, NetGameEvent const& ev, EntryForm form, std::int64_t header_tick,
              NetGameEvent const* previous) {
    std::int64_t const time_ns = toNanos(ev.tick);
    std::int64_t const ticks_before =
        onWholeTick(ev) ? header_tick - (time_ns / k_physics_tick_ns) : 0;
    TickCode tick_code = TickCode::k_header;
    if (!onWholeTick(ev)) {
        tick_code = TickCode::k_nanoseconds;
    } else if (ticks_before != 0) {
        tick_code = TickCode::k_ticks_before;
    }
    bool const same_shot = previous != nullptr && sameShot(*previous, ev);

    putU8(out, static_cast<std::uint8_t>(toUnderlying(form) |
                                         (toUnderlying(tick_code) << k_tick_code_shift) |
                                         (same_shot ? k_same_shot_bit : 0)));
    if (tick_code == TickCode::k_ticks_before) {
        appendVarint(out, static_cast<std::uint64_t>(ticks_before));
    } else if (tick_code == TickCode::k_nanoseconds) {
        appendZigzagVarint(out, time_ns);
    }
    if (!same_shot) {
        appendVarint(out, ev.owner);
        if (ev.kind != NetEventKind::k_melee_swing) {
            appendVarint(out, foldedId(ev.projectile_id, ev.owner));
        }
        if (carriesWeapon(ev.kind)) putU8(out, static_cast<std::uint8_t>(ev.weapon));
    }
    if (form == EntryForm::k_attach) {
        appendVarint(out, ev.attached_agent);
        putOffset(out, ev.attach_offset);
    } else if (form == EntryForm::k_despawn_from_launch) {
        appendVarint(out, ev.from_launch->back_off);
        putOffset(out, ev.from_launch->residual);
    } else if (same_shot && ev.kind == NetEventKind::k_fire &&
               previous->kind == NetEventKind::k_fire) {
        Vec3Point<ExactLength> const& p = ev.position;
        Vec3Point<ExactLength> const& q = previous->position;
        appendZigzagVarint(out, wrappingSubtract(toMillimeters(p.x), toMillimeters(q.x)));
        appendZigzagVarint(out, wrappingSubtract(toMillimeters(p.y), toMillimeters(q.y)));
        appendZigzagVarint(out, wrappingSubtract(toMillimeters(p.z), toMillimeters(q.z)));
    } else {
        putPosition(out, ev.position);
    }
    if (carriesVelocity(ev.kind)) {
        appendZigzagVarint(out, ev.velocity.x.numerical_value_in(mm / s));
        appendZigzagVarint(out, ev.velocity.y.numerical_value_in(mm / s));
        appendZigzagVarint(out, ev.velocity.z.numerical_value_in(mm / s));
    }
}

/// \brief The next varint as a map generation; throws when it is above UINT32_MAX.
std::uint32_t readMapGeneration(Reader& r) {
    std::uint64_t const generation = r.varint();
    if (generation > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("net message: bad map generation");
    }
    return static_cast<std::uint32_t>(generation);
}

/// \brief The next entry's time, given as `code` says; throws when it is beyond the ticks 64 bits
///   of ns hold, or `code` is none of TickCode.
TickPoint readTick(Reader& r, TickCode code, std::int64_t header_tick) {
    switch (code) {
        case TickCode::k_header:
            return tickFromNanos(header_tick * k_physics_tick_ns);
        case TickCode::k_ticks_before: {
            std::uint64_t const before = r.varint();
            if (before > static_cast<std::uint64_t>(header_tick + k_max_header_tick)) {
                throw std::runtime_error("net message: game event tick out of range");
            }
            return tickFromNanos((header_tick - static_cast<std::int64_t>(before)) *
                                 k_physics_tick_ns);
        }
        case TickCode::k_nanoseconds:
            return tickFromNanos(r.zigzagVarint());
    }
    throw std::runtime_error("net message: bad game event tick code");
}

/// \brief Reads the next entry and appends its event, or its two, to `out`, which holds the
///   message's events so far. Throws as decodeGameEvents.
void readEntry(Reader& r, std::int64_t header_tick, std::vector<NetGameEvent>& out) {
    std::uint8_t const head = r.u8();
    if ((head & k_unused_head_bits) != 0) {
        throw std::runtime_error("net message: bad game event head");
    }
    auto const form = static_cast<EntryForm>(head & k_form_mask);
    NetGameEvent ev;
    if (form == EntryForm::k_explosion_and_despawn) {
        ev.kind = NetEventKind::k_explosion;
    } else if (form == EntryForm::k_despawn_from_launch) {
        ev.kind = NetEventKind::k_despawn;
    } else {
        ev.kind = static_cast<NetEventKind>(form);
    }
    ev.tick = readTick(r, static_cast<TickCode>((head >> k_tick_code_shift) & k_tick_code_mask),
                       header_tick);
    if (toNanos(ev.tick) < 0 || toNanos(ev.tick) > k_max_event_time_ns) {
        throw std::runtime_error("net message: game event time out of range");
    }
    bool const same_shot = (head & k_same_shot_bit) != 0;
    if (same_shot) {
        if (!carriesWeapon(ev.kind) || out.empty() || !carriesWeapon(out.back().kind)) {
            throw std::runtime_error("net message: game event continues no shot");
        }
        ev.owner = out.back().owner;
        ev.projectile_id = out.back().projectile_id + 1;
        ev.weapon = out.back().weapon;
    } else {
        ev.owner = r.varint();
        if (ev.kind != NetEventKind::k_melee_swing) {
            ev.projectile_id = foldedId(r.varint(), ev.owner);
        }
        if (carriesWeapon(ev.kind)) ev.weapon = readWeapon(r);
    }
    if (form == EntryForm::k_attach) {
        ev.attached_agent = r.varint();
        ev.attach_offset = readOffset(r);
    } else if (form == EntryForm::k_despawn_from_launch) {
        std::uint64_t const back_off = r.varint();
        if (back_off > std::numeric_limits<std::uint32_t>::max()) {
            throw std::runtime_error("net message: launch back-off out of range");
        }
        ev.from_launch = LaunchOffset{.back_off = static_cast<std::uint32_t>(back_off),
                                      .residual = readOffset(r)};
    } else if (same_shot && ev.kind == NetEventKind::k_fire &&
               out.back().kind == NetEventKind::k_fire) {
        ev.position = readPositionAfter(r, out.back().position);
    } else {
        ev.position = readPosition(r);
    }
    if (carriesVelocity(ev.kind)) ev.velocity = readVelocity(r);
    out.push_back(ev);
    if (form == EntryForm::k_explosion_and_despawn) {
        ev.kind = NetEventKind::k_despawn;
        out.push_back(ev);
    }
}

}  // namespace

std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                        std::uint32_t map_generation) {
    std::int64_t const header_tick = headerTick(events);
    Bytes out;
    out.reserve(k_game_events_max_header_bytes + events.size() * k_max_game_event_wire_bytes);
    putGameEventsHeader(out, map_generation, header_tick, 0);
    std::size_t const count_at = out.size() - 1;
    std::size_t count = 0;
    NetGameEvent const* previous = nullptr;
    std::span<NetGameEvent const> rest = events;
    while (!rest.empty()) {
        EntryForm const form = entryForm(rest);
        putEntry(out, rest.front(), form, header_tick, previous);
        previous = &rest[eventsIn(form) - 1];
        rest = rest.subspan(eventsIn(form));
        ++count;
    }
    out[count_at] = std::byte{static_cast<std::uint8_t>(count)};
    return out;
}

std::vector<std::vector<std::byte>> encodeGameEventBatches(std::span<NetGameEvent const> events,
                                                           std::uint32_t map_generation,
                                                           std::size_t max_datagram_bytes) {
    std::int64_t const header_tick = headerTick(events);
    Bytes header;
    putGameEventsHeader(header, map_generation, header_tick, 0);
    std::vector<std::vector<std::byte>> batches;
    Bytes batch = header;
    Bytes encoded;
    std::size_t count = 0;
    NetGameEvent const* previous = nullptr;
    auto const close_batch = [&] {
        batch[header.size() - 1] = std::byte{static_cast<std::uint8_t>(count)};
        batches.push_back(std::move(batch));
        batch = header;
        count = 0;
        previous = nullptr;
    };
    std::span<NetGameEvent const> rest = events;
    while (!rest.empty()) {
        EntryForm const form = entryForm(rest);
        encoded.clear();
        putEntry(encoded, rest.front(), form, header_tick, previous);
        if (count == k_max_game_events_per_message ||
            batch.size() + encoded.size() > max_datagram_bytes) {
            close_batch();
            encoded.clear();
            putEntry(encoded, rest.front(), form, header_tick, previous);
        }
        batch.insert(batch.end(), encoded.begin(), encoded.end());
        ++count;
        previous = &rest[eventsIn(form) - 1];
        rest = rest.subspan(eventsIn(form));
    }
    if (count > 0) close_batch();
    return batches;
}

std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_game_events) {
        throw std::runtime_error("net message: unexpected type");
    }
    Reader r(datagram, 1);
    std::ignore = readMapGeneration(r);
    std::int64_t const header_tick = r.zigzagVarint();
    if (header_tick > k_max_header_tick || header_tick < -k_max_header_tick) {
        throw std::runtime_error("net message: game event tick out of range");
    }
    std::uint8_t const count = r.u8();
    std::vector<NetGameEvent> out;
    out.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) readEntry(r, header_tick, out);
    return out;
}

std::uint32_t decodeGameEventsMapGeneration(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_game_events) {
        throw std::runtime_error("net message: unexpected type");
    }
    Reader r(datagram, 1);
    return readMapGeneration(r);
}

}  // namespace unbound
