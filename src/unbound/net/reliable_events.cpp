#include "src/unbound/net/reliable_events.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/projectile.hpp"

namespace unbound {

// --- toNetEvents ---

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
    return out;
}

// --- ReliableEventSender ---

void ReliableEventSender::push(NetGameEvent event) {
    if (m_ring.size() >= k_max_ring) {
        m_ring.pop_front();
    }
    m_ring.emplace_back(m_next_seq++, std::move(event));
}

void ReliableEventSender::pushStepEvents(WorldStepEvents const& events) {
    for (NetGameEvent& e : toNetEvents(events)) {
        push(std::move(e));
    }
}

void ReliableEventSender::onAck(std::uint64_t acked_seq) {
    while (!m_ring.empty() && m_ring.front().first <= acked_seq) {
        m_ring.pop_front();
    }
}

void ReliableEventSender::reset() {
    m_ring.clear();
    m_next_seq = 1;
}

std::vector<std::pair<std::uint64_t, NetGameEvent>> ReliableEventSender::unacked(
    std::size_t max_events) const {
    std::size_t const n = std::min(m_ring.size(), max_events);
    return {m_ring.begin(), m_ring.begin() + static_cast<std::ptrdiff_t>(n)};
}

// --- ReliableEventReceiver ---

std::vector<NetGameEvent> ReliableEventReceiver::ingest(
    std::vector<std::pair<std::uint64_t, NetGameEvent>> const& batch) {
    // Buffer anything strictly above m_delivered_seq that we haven't seen yet.
    for (auto const& [seq, event] : batch) {
        if (seq <= m_delivered_seq) continue;     // already delivered
        if (m_buffer.count(seq) != 0U) continue;  // already buffered
        m_buffer.emplace(seq, event);
    }
    // Deliver contiguously from m_delivered_seq + 1.
    std::vector<NetGameEvent> delivered;
    while (true) {
        auto it = m_buffer.find(m_delivered_seq + 1);
        if (it == m_buffer.end()) break;
        delivered.push_back(std::move(it->second));
        m_buffer.erase(it);
        ++m_delivered_seq;
    }
    return delivered;
}

// --- Serialization primitives (local, replicated from sync/serialization) ---
//
// The Writer/Reader helpers in sync/serialization.cpp are file-local (anonymous
// namespace), so we can't reuse them directly. Rather than exposing them (which
// touches the serialization module's interface and every downstream rebuild) we
// replicate the trivial LE put/get for the few widths we need. This is the
// lower-churn option: 6 small functions vs. a header-change that ripples through
// the entire serialization dep graph.

namespace {

using Bytes = std::vector<std::byte>;

void putU8(Bytes& b, std::uint8_t v) { b.push_back(std::byte{v}); }
void putU64(Bytes& b, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) putU8(b, static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
}
void putI64(Bytes& b, std::int64_t v) { putU64(b, std::bit_cast<std::uint64_t>(v)); }

class Reader {
   public:
    explicit Reader(Bytes const& bytes) : m_bytes(bytes) {}

    [[nodiscard]] bool ok() const { return !m_fail; }
    [[nodiscard]] std::size_t remaining() const { return m_bytes.size() - m_pos; }

    std::uint8_t u8() {
        if (m_pos + 1 > m_bytes.size()) {
            m_fail = true;
            return 0;
        }
        return std::to_integer<std::uint8_t>(m_bytes[m_pos++]);
    }
    std::uint64_t u64() {
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(u8()) << (8 * i);
        return v;
    }
    std::int64_t i64() { return std::bit_cast<std::int64_t>(u64()); }

   private:
    Bytes const& m_bytes;
    std::size_t m_pos = 0;
    bool m_fail = false;
};

}  // namespace

// Wire layout per event: u64 seq, u8 kind, i64 tick_ns, u64 owner,
// u64 projectile_id, u8 weapon, 3×i64 position (mm),
// 3×i64 velocity (mm/s), u64 attached_agent, 3×i64 attach_offset (mm). Total per event:
// 8+1+8+8+8+1+24+24+8+24 = 114 bytes, the same uniform record for every kind. Batch: u16 count,
// then count × event.

std::vector<std::byte> encodeEvents(
    std::vector<std::pair<std::uint64_t, NetGameEvent>> const& batch) {
    Bytes out;
    // Cap at 65535 events per datagram (u16 count).
    std::uint16_t const count =
        static_cast<std::uint16_t>(std::min<std::size_t>(batch.size(), 65535));
    putU8(out, static_cast<std::uint8_t>(count & 0xFF));
    putU8(out, static_cast<std::uint8_t>((count >> 8) & 0xFF));
    for (std::uint16_t i = 0; i < count; ++i) {
        auto const& [seq, ev] = batch[i];
        putU64(out, seq);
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

std::vector<std::pair<std::uint64_t, NetGameEvent>> decodeEvents(
    std::vector<std::byte> const& payload) {
    Reader r(payload);
    std::uint16_t const count =
        static_cast<std::uint16_t>(r.u8()) | (static_cast<std::uint16_t>(r.u8()) << 8);
    if (!r.ok()) return {};
    // Sanity: each event is 114 bytes; reject implausible counts.
    if (count > r.remaining() / 8) return {};

    std::vector<std::pair<std::uint64_t, NetGameEvent>> out;
    out.reserve(count);
    for (std::uint16_t i = 0; i < count; ++i) {
        std::uint64_t const seq = r.u64();
        auto const kind_raw = r.u8();
        if (kind_raw > static_cast<std::uint8_t>(NetEventKind::k_attach)) return {};
        auto const tick_ns = r.i64();
        auto const owner = r.u64();
        auto const projectile_id = r.u64();
        auto const weapon_raw = r.u8();
        if (weapon_raw >= toUnderlying(weapon::WeaponType::k_count)) return {};
        auto const px = r.i64();
        auto const py = r.i64();
        auto const pz = r.i64();
        auto const vx = r.i64();
        auto const vy = r.i64();
        auto const vz = r.i64();
        auto const attached_agent = r.u64();
        auto const ox = r.i64();
        auto const oy = r.i64();
        auto const oz = r.i64();
        if (!r.ok()) return {};
        auto const offset_in_range = [](std::int64_t v) {
            return v <= k_max_wire_attach_offset_mm && v >= -k_max_wire_attach_offset_mm;
        };
        if (!offset_in_range(ox) || !offset_in_range(oy) || !offset_in_range(oz)) return {};

        NetGameEvent ev;
        ev.kind = static_cast<NetEventKind>(kind_raw);
        ev.tick = tickFromNanos(tick_ns);
        ev.owner = owner;
        ev.projectile_id = projectile_id;
        ev.weapon = static_cast<weapon::WeaponType>(weapon_raw);
        ev.position = Vec3Point<ExactLength>{exactLengthFromMm(px), exactLengthFromMm(py),
                                             exactLengthFromMm(pz)};
        ev.velocity = Vec3<ExactSpeed>{vx * (mm / s), vy * (mm / s), vz * (mm / s)};
        ev.attached_agent = attached_agent;
        ev.attach_offset =
            Vec3<ExactLength>{exactLengthFromMm(ox), exactLengthFromMm(oy), exactLengthFromMm(oz)};
        out.emplace_back(seq, std::move(ev));
    }
    return out;
}

std::vector<NetGameEvent> decodeDeliveredEvents(std::vector<std::byte> const& datagram,
                                                ReliableEventReceiver* event_receiver) {
    // messageType() throws on an empty datagram before this ever reaches
    // datagram[1:] below, and requireType-style: any type other than
    // k_events here is OUR bug, not a peer's malformed bytes, so it throws
    // too (see this function's header comment for the malformed-PAYLOAD
    // contrast, which stays silent in decodeEvents on purpose).
    if (messageType(datagram) != MessageType::k_events) {
        throw std::runtime_error("decodeDeliveredEvents: expected a k_events datagram");
    }
    std::vector<std::byte> const payload(datagram.begin() + 1, datagram.end());
    return event_receiver->ingest(decodeEvents(payload));
}

std::vector<std::byte> encodeEventAck(std::uint64_t seq) {
    Bytes out;
    out.push_back(static_cast<std::byte>(MessageType::k_event_ack));
    putU64(out, seq);
    return out;
}

std::uint64_t decodeEventAck(std::vector<std::byte> const& datagram) {
    // Byte-compared rather than messageType()'d: that throws on an unknown
    // type byte, and hostile bytes must ack nothing instead of unwinding.
    if (datagram.size() < 1 + 8) return 0;
    if (datagram[0] != static_cast<std::byte>(MessageType::k_event_ack)) return 0;
    Reader r(datagram);
    (void)r.u8();  // the type byte
    std::uint64_t const seq = r.u64();
    if (!r.ok()) return 0;
    return seq;
}

}  // namespace unbound
