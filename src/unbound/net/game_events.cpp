#include "src/unbound/net/game_events.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"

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
void putU64(Bytes& b, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) putU8(b, static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
}
void putI64(Bytes& b, std::int64_t v) { putU64(b, std::bit_cast<std::uint64_t>(v)); }

/// \brief Little-endian reader over one datagram that throws on a read past its end.
class Reader {
   public:
    Reader(Bytes const& bytes, std::size_t pos) : m_bytes(bytes), m_pos(pos) {}

    /// \brief The next byte; throws on truncation.
    std::uint8_t u8() {
        if (m_pos >= m_bytes.size()) throw std::runtime_error("net message: truncated game events");
        return std::to_integer<std::uint8_t>(m_bytes[m_pos++]);
    }
    /// \brief The next little-endian u64; throws on truncation.
    std::uint64_t u64() {
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(u8()) << (8 * i);
        return v;
    }
    /// \brief The next little-endian i64; throws on truncation.
    std::int64_t i64() { return std::bit_cast<std::int64_t>(u64()); }

   private:
    Bytes const& m_bytes;
    std::size_t m_pos;
};

/// \brief The next attach-offset component; throws when its magnitude exceeds
///   `k_max_wire_attach_offset_mm`.
std::int64_t checkedOffset(Reader& r) {
    std::int64_t const v = r.i64();
    if (v > k_max_wire_attach_offset_mm || v < -k_max_wire_attach_offset_mm) {
        throw std::runtime_error("net message: attach offset out of range");
    }
    return v;
}

/// \brief The next event-position component; throws when its magnitude exceeds
///   `k_max_wire_attach_offset_mm`, the same bound the attach offset uses.
/// \todo ISSUE 26-09-26-07 Carrier position + attach_offset not range-checked
std::int64_t checkedPosition(Reader& r) {
    std::int64_t const v = r.i64();
    if (v > k_max_wire_attach_offset_mm || v < -k_max_wire_attach_offset_mm) {
        throw std::runtime_error("net message: position out of range");
    }
    return v;
}

}  // namespace

std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                        std::uint32_t map_generation) {
    Bytes out;
    out.reserve(6 + events.size() * 106);
    putU8(out, static_cast<std::uint8_t>(MessageType::k_game_events));
    for (int i = 0; i < 4; ++i)
        putU8(out, static_cast<std::uint8_t>((map_generation >> (8 * i)) & 0xFF));
    putU8(out, static_cast<std::uint8_t>(events.size()));
    for (NetGameEvent const& ev : events) {
        putU8(out, static_cast<std::uint8_t>(ev.kind));
        putI64(out, toNanos(ev.tick));
        putU64(out, ev.owner);
        putU64(out, ev.projectile_id);
        putU8(out, static_cast<std::uint8_t>(ev.weapon));
        putI64(out, toMillimeters(ev.position.x));
        putI64(out, toMillimeters(ev.position.y));
        putI64(out, toMillimeters(ev.position.z));
        putI64(out, ev.velocity.x.numerical_value_in(mm / s));
        putI64(out, ev.velocity.y.numerical_value_in(mm / s));
        putI64(out, ev.velocity.z.numerical_value_in(mm / s));
        putU64(out, ev.attached_agent);
        putI64(out, toMillimeters(ev.attach_offset.x));
        putI64(out, toMillimeters(ev.attach_offset.y));
        putI64(out, toMillimeters(ev.attach_offset.z));
    }
    return out;
}

std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_game_events) {
        throw std::runtime_error("net message: unexpected type");
    }
    Reader r(datagram, 1 + 4);
    std::uint8_t const count = r.u8();
    std::vector<NetGameEvent> out;
    out.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        NetGameEvent ev;
        std::uint8_t const kind = r.u8();
        if (kind > static_cast<std::uint8_t>(NetEventKind::k_melee_swing)) {
            throw std::runtime_error("net message: bad game event kind");
        }
        ev.kind = static_cast<NetEventKind>(kind);
        ev.tick = tickFromNanos(r.i64());
        ev.owner = r.u64();
        ev.projectile_id = r.u64();
        std::uint8_t const weapon = r.u8();
        if (weapon >= toUnderlying(weapon::WeaponType::k_count)) {
            throw std::runtime_error("net message: bad weapon");
        }
        ev.weapon = static_cast<weapon::WeaponType>(weapon);
        std::int64_t const px = checkedPosition(r);
        std::int64_t const py = checkedPosition(r);
        std::int64_t const pz = checkedPosition(r);
        ev.position = Vec3Point<ExactLength>{exactLengthFromMm(px), exactLengthFromMm(py),
                                             exactLengthFromMm(pz)};
        std::int64_t const vx = r.i64();
        std::int64_t const vy = r.i64();
        std::int64_t const vz = r.i64();
        ev.velocity = Vec3<ExactSpeed>{vx * (mm / s), vy * (mm / s), vz * (mm / s)};
        ev.attached_agent = r.u64();
        std::int64_t const ox = checkedOffset(r);
        std::int64_t const oy = checkedOffset(r);
        std::int64_t const oz = checkedOffset(r);
        ev.attach_offset =
            Vec3<ExactLength>{exactLengthFromMm(ox), exactLengthFromMm(oy), exactLengthFromMm(oz)};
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
