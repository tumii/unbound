#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/events.hpp"

namespace unbound {

/// \brief Wire-neutral event taxonomy -- one enum for all game events the server reliably
///   streams to each client.
/// \detail `k_bounce` is RECORD-ONLY: written into replay files (bounceNetEvents), never sent to
///   a joiner; every live consumer ignores one received from a peer. `k_melee_swing`: one per
///   MeleeSwingEvent; tick, owner and position (the swinger's) are the event's; weapon k_none,
///   projectile_id 0, velocity, attached_agent and attach_offset zero. Its direction is not
///   carried.
enum class NetEventKind : std::uint8_t {
    k_fire = 0,
    k_explosion = 1,
    k_despawn = 2,
    k_attach = 3,
    k_bounce = 4,
    k_melee_swing = 5,
};

/// \brief A single game event in its wire-neutral form.
/// \detail velocity is meaningful only for k_fire (launch velocity) and k_bounce (the
///   post-bounce velocity); zero otherwise. For k_bounce, position is the BounceEvent's.
///   `attached_agent`/`attach_offset` are meaningful only for `k_attach` (the `AttachEvent`'s
///   `agent_id`/`offset`) and zero otherwise; a `k_attach` carries `k_none` as its `weapon` and a
///   zero `position`/`velocity`. Every field is encoded for every kind.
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
///   vector of NetGameEvents, in fires -> attaches -> explosions -> despawns -> melee swings order
///   (one k_melee_swing per MeleeSwingEvent, fields as NetEventKind documents).
[[nodiscard]] std::vector<NetGameEvent> toNetEvents(WorldStepEvents const& events);

/// \brief The damage `agent_id` took in `events`: nullopt when no DamageEvent with that
///   target_agent has amount > 0; otherwise amount = the sum of those amounts, source = the source
///   of the largest of them (the first on ties), pool_after = max(0, pool_after). Pure.
[[nodiscard]] std::optional<DamageTakenData> damageTakenBy(WorldStepEvents const& events,
                                                           std::uint64_t agent_id,
                                                           std::int32_t pool_after);

/// \brief The hit confirmation `agent_id` earns in `events`. A confirmed hit is a DamageEvent
///   with source_owner == agent_id, target_agent != agent_id and amount > 0.
/// \detail nullopt when there is none. Otherwise `midair` = any confirmed hit has `midair` set,
///   and `target_agent` = the target of the first confirmed hit with `midair` set when `midair`,
///   else the target of the first confirmed hit (event order). One per tick however many hits.
///   Pure.
[[nodiscard]] std::optional<HitConfirmData> hitConfirmFor(WorldStepEvents const& events,
                                                          std::uint64_t agent_id);

/// \brief One k_bounce NetGameEvent per element of `bounces`, in order (tick, owner,
///   projectile_id, weapon, position, velocity copied; attach fields zero). For recordings only.
[[nodiscard]] std::vector<NetGameEvent> bounceNetEvents(std::vector<BounceEvent> const& bounces);

/// \brief The most events one k_game_events message carries (its count is one byte).
inline constexpr std::size_t k_max_game_events_per_message = 255;

/// \brief Bytes before the first event of a k_game_events datagram (type byte, u32
///   map_generation, u8 count).
inline constexpr std::size_t k_game_events_header_bytes = 6;
/// \brief Bytes of one event in a k_game_events datagram (the layout encodeGameEvents documents).
inline constexpr std::size_t k_game_event_wire_bytes = 106;
/// \brief The most events one live k_game_events batch carries: as many as fit, inside a reliable
///   envelope, one unfragmented datagram.
/// \detail encodeReliable(seq, encodeGameEvents(events)) with this many events is at most
///   k_max_whole_payload_bytes; with one more it is not. GameHost sends each joiner's pending
///   events in event order, in batches of at most this many; the record feed keeps batches of up to
///   k_max_game_events_per_message.
inline constexpr std::size_t k_game_events_per_datagram =
    (k_max_whole_payload_bytes - k_reliable_envelope_header_bytes - k_game_events_header_bytes) /
    k_game_event_wire_bytes;
static_assert(k_game_events_per_datagram >= 1);

/// \brief A complete k_game_events datagram: the type byte, `u32 map_generation` (GameHost's
///   count of map changes when the batch was produced), `u8 count`, then per event `u8 kind,
///   i64 tick_ns, u64 owner, u64 projectile_id, u8 weapon, 3 x i64 position mm, 3 x i64 velocity
///   mm/s, u64 attached_agent, 3 x i64 attach_offset mm` (k_game_event_wire_bytes), every
///   multi-byte field little-endian. Values are written verbatim (never clamped).
/// \pre `events.size() <= k_max_game_events_per_message`.
[[nodiscard]] std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                                      std::uint32_t map_generation = 0);

/// \brief The map generation of a k_game_events datagram; throws std::runtime_error on a wrong
///   type tag or a header cut short.
[[nodiscard]] std::uint32_t decodeGameEventsMapGeneration(std::vector<std::byte> const& datagram);

/// \brief Decodes k_game_events. Throws std::runtime_error on a wrong type tag, a truncated
///   payload (the map generation or the count byte missing, or any event cut short), a kind byte
///   past `k_melee_swing`, a
///   weapon byte at/past `toUnderlying(weapon::WeaponType::k_count)`, a `position` or
///   `attach_offset` component whose magnitude exceeds `k_max_wire_coordinate_mm`, or a `velocity`
///   component whose magnitude exceeds `k_max_wire_speed_mm_s` (sync/serialization.hpp).
///   `attached_agent` is taken as sent for every kind. Bytes after the last event are ignored.
[[nodiscard]] std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);

}  // namespace unbound
