/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/game_events.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/events.hpp"

namespace unbound {

std::vector<NetGameEvent> toNetEvents(WorldStepEvents const& events) {
    std::vector<NetGameEvent> out;
    out.reserve(events.fires.size() + events.attaches.size() + events.explosions.size() +
                events.despawns.size());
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
    }
    for (DespawnEvent const& d : events.despawns) {
        out.push_back(NetGameEvent{
            .kind = NetEventKind::k_despawn,
            .tick = d.tick,
            .owner = d.owner,
            .projectile_id = d.projectile_id,
            .weapon = d.weapon,
            .position = d.position,
            .velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        });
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

}  // namespace

namespace {

/// \brief Appends the k_game_events header with `count` events.
void putGameEventsHeader(Bytes& out, std::uint32_t map_generation, std::size_t count) {
    putU8(out, static_cast<std::uint8_t>(MessageType::k_game_events));
    for (int i = 0; i < 4; ++i)
        putU8(out, static_cast<std::uint8_t>((map_generation >> (8 * i)) & 0xFF));
    putU8(out, static_cast<std::uint8_t>(count));
}

/// \brief Appends one event as encodeGameEvents writes it after an event at `previous_tick`
///   (0 before a batch's first event).
void putGameEvent(Bytes& out, NetGameEvent const& ev, std::uint64_t previous_tick) {
    putU8(out, static_cast<std::uint8_t>(ev.kind));
    auto const tick = std::bit_cast<std::uint64_t>(toNanos(ev.tick));
    appendZigzagVarint(out, std::bit_cast<std::int64_t>(tick - previous_tick));
    appendVarint(out, ev.owner);
    if (carriesWeapon(ev.kind)) {
        appendVarint(out, foldedId(ev.projectile_id, ev.owner));
        putU8(out, static_cast<std::uint8_t>(ev.weapon));
        putPosition(out, ev.position);
        if (carriesVelocity(ev.kind)) {
            appendZigzagVarint(out, ev.velocity.x.numerical_value_in(mm / s));
            appendZigzagVarint(out, ev.velocity.y.numerical_value_in(mm / s));
            appendZigzagVarint(out, ev.velocity.z.numerical_value_in(mm / s));
        }
    } else if (ev.kind == NetEventKind::k_attach) {
        appendVarint(out, foldedId(ev.projectile_id, ev.owner));
        appendVarint(out, ev.attached_agent);
        appendZigzagVarint(out, toMillimeters(ev.attach_offset.x));
        appendZigzagVarint(out, toMillimeters(ev.attach_offset.y));
        appendZigzagVarint(out, toMillimeters(ev.attach_offset.z));
    } else {
        putPosition(out, ev.position);
    }
}

/// \brief The tick bits encodeGameEvents subtracts for the event after `ev`.
std::uint64_t tickBits(NetGameEvent const& ev) {
    return std::bit_cast<std::uint64_t>(toNanos(ev.tick));
}

}  // namespace

std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                        std::uint32_t map_generation) {
    Bytes out;
    out.reserve(k_game_events_header_bytes + events.size() * k_max_game_event_wire_bytes);
    putGameEventsHeader(out, map_generation, events.size());
    std::uint64_t previous_tick = 0;
    for (NetGameEvent const& ev : events) {
        putGameEvent(out, ev, previous_tick);
        previous_tick = tickBits(ev);
    }
    return out;
}

std::vector<std::vector<std::byte>> encodeGameEventBatches(std::span<NetGameEvent const> events,
                                                           std::uint32_t map_generation,
                                                           std::size_t max_datagram_bytes) {
    std::vector<std::vector<std::byte>> batches;
    Bytes batch;
    Bytes encoded;
    std::size_t count = 0;
    std::uint64_t previous_tick = 0;
    auto const close_batch = [&] {
        batch[k_game_events_header_bytes - 1] = std::byte{static_cast<std::uint8_t>(count)};
        batches.push_back(std::move(batch));
        batch.clear();
        count = 0;
        previous_tick = 0;
    };
    for (NetGameEvent const& ev : events) {
        if (count == 0) putGameEventsHeader(batch, map_generation, 0);
        encoded.clear();
        putGameEvent(encoded, ev, previous_tick);
        if (count == k_max_game_events_per_message ||
            batch.size() + encoded.size() > max_datagram_bytes) {
            // The tick delta restarts at 0 in a new batch, so the event is encoded again there.
            close_batch();
            putGameEventsHeader(batch, map_generation, 0);
            encoded.clear();
            putGameEvent(encoded, ev, previous_tick);
        }
        batch.insert(batch.end(), encoded.begin(), encoded.end());
        ++count;
        previous_tick = tickBits(ev);
    }
    if (count > 0) close_batch();
    return batches;
}

std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_game_events) {
        throw std::runtime_error("net message: unexpected type");
    }
    Reader r(datagram, 1 + 4);
    std::uint8_t const count = r.u8();
    std::vector<NetGameEvent> out;
    out.reserve(count);
    std::uint64_t previous_tick = 0;
    for (std::uint8_t i = 0; i < count; ++i) {
        NetGameEvent ev;
        std::uint8_t const kind = r.u8();
        if (kind > static_cast<std::uint8_t>(NetEventKind::k_melee_swing)) {
            throw std::runtime_error("net message: bad game event kind");
        }
        ev.kind = static_cast<NetEventKind>(kind);
        previous_tick += std::bit_cast<std::uint64_t>(r.zigzagVarint());
        ev.tick = tickFromNanos(std::bit_cast<std::int64_t>(previous_tick));
        ev.owner = r.varint();
        if (carriesWeapon(ev.kind)) {
            ev.projectile_id = foldedId(r.varint(), ev.owner);
            ev.weapon = readWeapon(r);
            ev.position = readPosition(r);
            if (carriesVelocity(ev.kind)) ev.velocity = readVelocity(r);
        } else if (ev.kind == NetEventKind::k_attach) {
            ev.projectile_id = foldedId(r.varint(), ev.owner);
            ev.attached_agent = r.varint();
            ev.attach_offset = readOffset(r);
        } else {
            ev.position = readPosition(r);
        }
        out.push_back(ev);
    }
    return out;
}

std::uint32_t decodeGameEventsMapGeneration(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_game_events) {
        throw std::runtime_error("net message: unexpected type");
    }
    Reader r(datagram, 1);
    std::uint32_t generation = 0;
    for (int i = 0; i < 4; ++i) generation |= static_cast<std::uint32_t>(r.u8()) << (8 * i);
    return generation;
}

}  // namespace unbound
