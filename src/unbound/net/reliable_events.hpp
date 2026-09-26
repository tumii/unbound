#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <utility>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/events.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// Wire-neutral event taxonomy -- one enum for all game events the server
/// reliably streams to each client.
enum class NetEventKind : std::uint8_t {
    k_fire = 0,
    k_explosion = 1,
    k_despawn = 2,
    k_attach = 3,
};

/// \brief A single game event in its wire-neutral form.
/// \detail velocity is meaningful only for k_fire (launch velocity); zero
///   otherwise. `attached_agent`/`attach_offset` are meaningful only for `k_attach` (the
///   `AttachEvent`'s `agent_id`/`offset`) and zero otherwise; a `k_attach` carries `k_none` as
///   its `weapon` and a zero `position`/`velocity`. Every field is encoded for every kind.
struct NetGameEvent {
    NetEventKind kind = NetEventKind::k_fire;
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    /// \brief The weapon that fired the round, or whose blast a `k_explosion` is; its body is
    ///   `weapon::projectile(weapon)`, a blast's payload `weapon::payload(weapon)`.
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    std::uint64_t attached_agent = 0;
    Vec3<ExactLength> attach_offset{};
};

/// \brief Convert a WorldStepEvents (produced by one stepWorld() tick) to a flat
///   vector of NetGameEvents, in fires -> attaches -> explosions -> despawns order.
[[nodiscard]] std::vector<NetGameEvent> toNetEvents(WorldStepEvents const& events);

// --- Reliable delivery: server side ---

/// \brief Holds unacked events in a ring with monotonic sequence numbers.
/// \detail The server calls push/pushStepEvents to enqueue, unacked() to build
///   each outgoing batch (all unacked, up to a cap), and onAck() when the client
///   acks.
class ReliableEventSender {
   public:
    void push(NetGameEvent event);
    void pushStepEvents(WorldStepEvents const& events);

    /// Drop ring entries with seq <= acked_seq (the client confirmed delivery).
    void onAck(std::uint64_t acked_seq);

    /// The front of the ring (oldest-first), up to max_events entries.
    [[nodiscard]] std::vector<std::pair<std::uint64_t, NetGameEvent>> unacked(
        std::size_t max_events = k_max_ring) const;

    [[nodiscard]] std::uint64_t nextSeq() const { return m_next_seq; }

    /// \brief Clear the ring and reset the sequence counter -- used when a fresh
    ///   client connects so it doesn't receive a backlog of pre-join events.
    void reset();

    static constexpr std::size_t k_max_ring = 4096;

   private:
    std::deque<std::pair<std::uint64_t, NetGameEvent>> m_ring;
    std::uint64_t m_next_seq = 1;
};

// --- Reliable delivery: client side ---

/// Tracks the highest contiguous delivered seq, buffers out-of-order arrivals,
/// and deduplicates.
class ReliableEventReceiver {
   public:
    /// \brief Ingest a batch of (seq, event) pairs (possibly out of order, with
    ///   duplicates).
    /// \detail Returns newly-delivered events in strict seq order.
    [[nodiscard]] std::vector<NetGameEvent> ingest(
        std::vector<std::pair<std::uint64_t, NetGameEvent>> const& batch);

    /// The highest contiguous seq delivered -- the value the client should ack.
    [[nodiscard]] std::uint64_t ackSeq() const { return m_delivered_seq; }

   private:
    std::uint64_t m_delivered_seq = 0;
    std::map<std::uint64_t, NetGameEvent> m_buffer;
};

// --- Serialization ---

/// Encode a batch of (seq, event) pairs into a byte payload (no message-type
/// tag; the caller prepends that).
[[nodiscard]] std::vector<std::byte> encodeEvents(
    std::vector<std::pair<std::uint64_t, NetGameEvent>> const& batch);

/// Decode a payload produced by encodeEvents. Malformed input (a truncated record, a kind byte
/// past `k_attach`, a weapon byte past `weapon::WeaponType::k_count`, or an `attach_offset`
/// component whose magnitude exceeds `k_max_wire_attach_offset_mm`) yields an empty vector,
/// never UB; `attached_agent` is taken as sent for every kind.
[[nodiscard]] std::vector<std::pair<std::uint64_t, NetGameEvent>> decodeEvents(
    std::vector<std::byte> const& payload);

/// \brief Decodes one raw k_events DATAGRAM exactly as received off the wire
///   (WITH its leading MessageType byte -- decodeEvents itself takes the
///   tag-free payload) and delivers the newly-contiguous events through
///   `event_receiver`.
/// \detail `datagram` being anything other than a k_events message is a
///   PROGRAMMING ERROR (a caller routed the wrong datagram here, or a future
///   edit reintroduces the tag/payload mismatch this function exists to
///   prevent) and throws loudly -- unlike decodeEvents' own malformed-PAYLOAD
///   handling, which stays silent because that path parses bytes a network peer
///   controls, where refusing quietly (not throwing) is the correct response to
///   hostile input. The one shared call site for every consumer of the reliable
///   event channel (app/session.cpp's runClientThread and its regression test,
///   server/game_host_test.cc, net/net_session_test.cc) so the wire framing can
///   never again drift out of sync between them.
/// \pre `datagram` is a k_events message.
[[nodiscard]] std::vector<NetGameEvent> decodeDeliveredEvents(
    std::vector<std::byte> const& datagram, ReliableEventReceiver* event_receiver);

/// \brief The event ack (client -> server: highest contiguous seq), as a
///   COMPLETE tagged datagram -- `link.send(encodeEventAck(seq))` is the whole
///   call, and decodeEventAck takes the datagram exactly as received.
/// \detail Unlike encodeEvents above, which is a payload builder, this pair owns
///   its MessageType byte: an ack the sender forgot to tag is routed by its
///   seq's low byte instead and silently never prunes the server's ring
///   (playtest 2026-08-10). Anything but a k_event_ack datagram decodes to 0
///   (ack nothing), never a throw -- these are bytes a network peer controls.
[[nodiscard]] std::vector<std::byte> encodeEventAck(std::uint64_t seq);
[[nodiscard]] std::uint64_t decodeEventAck(std::vector<std::byte> const& datagram);

}  // namespace unbound
