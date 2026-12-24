/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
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
///   carried. Only the fields a kind carries are encoded (encodeGameEvents); the others decode as
///   zero.
enum class NetEventKind : std::uint8_t {
    k_fire = 0,
    k_explosion = 1,
    k_despawn = 2,
    k_attach = 3,
    k_bounce = 4,
    k_melee_swing = 5,
};

/// \brief Where a round ended, relative to the straight line it was launched on.
/// \detail Meaningful only with the round's k_fire event; see endPosition (net/launch_offset.hpp).
struct LaunchOffset {
    /// \brief How far before the end of its last tick the round stopped, in
    ///   1 / k_launch_units_per_tick ticks of its launch velocity.
    std::uint32_t back_off = 0;
    /// \brief The end position minus the point of the launch line, in mm.
    Vec3<ExactLength> residual{};
};

/// \brief A single game event in its wire-neutral form.
/// \detail velocity is meaningful only for k_fire (launch velocity) and k_bounce (the
///   post-bounce velocity); zero otherwise. For k_bounce, position is the BounceEvent's.
///   `attached_agent`/`attach_offset` are meaningful only for `k_attach` (the `AttachEvent`'s
///   `agent_id`/`offset`) and zero otherwise; a `k_attach` carries `k_none` as its `weapon` and a
///   zero `position`/`velocity`. Only the fields a kind carries are encoded (encodeGameEvents);
///   the others decode as zero.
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
    /// \brief Set only on a k_despawn whose position is given relative to the round's launch.
    ///   `position` is then zero and must not be read: endPosition(end, fire) gives the place.
    /// \detail Ignored by the encoder.
    std::optional<LaunchOffset> from_launch;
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

/// \brief The blocked hit `agent_id` earns in `events`: a BucklerBlockEvent with
///   source_owner == agent_id and target_agent != agent_id, on a tick that confirms no hit.
/// \detail nullopt when hitConfirmFor(events, agent_id) is set (a confirmed hit outranks a block
///   in the same tick) or when `events.buckler_blocks` holds no such event; otherwise the
///   target_agent of the first such event in `events.buckler_blocks` order. One per tick however
///   many blocks. A zero-amount DamageEvent (a forced flag drop) confirms no hit, so it does not
///   suppress the block. Pure.
[[nodiscard]] std::optional<std::uint64_t> blockedHitFor(WorldStepEvents const& events,
                                                         std::uint64_t agent_id);

/// \brief One k_bounce NetGameEvent per element of `bounces`, in order (tick, owner,
///   projectile_id, weapon, position, velocity copied; attach fields zero). For recordings only.
[[nodiscard]] std::vector<NetGameEvent> bounceNetEvents(std::vector<BounceEvent> const& bounces);

/// \brief The most events one k_game_events message carries (its count is one byte).
inline constexpr std::size_t k_max_game_events_per_message = 255;

/// \brief Bytes before the first event of a k_game_events datagram (type byte, u32
///   map_generation, u8 count).
inline constexpr std::size_t k_game_events_header_bytes = 6;
/// \brief The most bytes one event takes in a k_game_events datagram: a fire or bounce whose
///   varints all take their 10 bytes (see encodeGameEvents). Other kinds take less.
inline constexpr std::size_t k_max_game_event_wire_bytes = 92;
/// \brief How many worst-case events fit one k_game_events message carried alone in a reliable
///   bundle, in one unfragmented datagram: the fewest events any live batch but the last holds.
/// \detail encodeGameEvents(events) with this many events of any content plus
///   k_reliable_single_payload_overhead_bytes is at most k_max_whole_payload_bytes; with one more
///   event of k_max_game_event_wire_bytes it is not. GameHost cuts each joiner's pending events by
///   encoded size (encodeGameEventBatches with k_live_game_events_max_bytes), so a batch of typical
///   events holds several times this many; the record feed keeps batches of up to
///   k_max_game_events_per_message.
inline constexpr std::size_t k_game_events_per_datagram =
    (k_max_whole_payload_bytes - k_reliable_single_payload_overhead_bytes -
     k_game_events_header_bytes) /
    k_max_game_event_wire_bytes;
static_assert(k_game_events_per_datagram >= 1);

/// \brief The most bytes one live k_game_events message takes: the largest payload a default
///   reliable bundle carries alone, so every live batch travels as one unchunked entry.
inline constexpr std::size_t k_live_game_events_max_bytes = k_reliable_chunk_bytes;

/// \brief A complete k_game_events datagram: the type byte, `u32 map_generation` (little-endian;
///   GameHost's count of map changes when the batch was produced), `u8 count`, then per event:
///   `u8 kind`; the zigzag varint of (tick_ns - the previous event's tick_ns, 0 before the first),
///   subtracted in wrapping arithmetic; `varint owner`; then by kind -- fire and bounce:
///   `varint (projectile_id XOR (owner << 32))`, `u8 weapon`, position as 3 zigzag varints (mm),
///   velocity as 3 zigzag varints (mm/s); explosion and despawn: the id varint, `u8 weapon`,
///   position; attach: the id varint, `varint attached_agent`, attach_offset as 3 zigzag varints
///   (mm); melee swing: position. Varints are unsigned LEB128 (sync/varint.hpp). Fields a kind
///   does not carry are not written. Values are written verbatim (never clamped). At most
///   k_max_game_event_wire_bytes per event.
/// \pre `events.size() <= k_max_game_events_per_message`.
/// \detail decodeGameEvents(encodeGameEvents(e)) == e for every event whose fields its kind does
///   not carry are zero (weapon k_none), which is what toNetEvents and bounceNetEvents produce.
[[nodiscard]] std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                                      std::uint32_t map_generation = 0);

/// \brief `events` cut into consecutive k_game_events messages, each as large as fits
///   `max_datagram_bytes`.
/// \detail Greedy in event order: an event joins the open message when the message with it stays
///   at most `max_datagram_bytes` bytes and at most k_max_game_events_per_message events, else
///   it opens the next one. Each message is byte-identical to encodeGameEvents of its run of
///   events (so its first event carries its tick as a delta from 0), every message holds at least
///   one event, and the runs in order are exactly `events`. With `max_datagram_bytes` =
///   k_live_game_events_max_bytes every message but the last holds at least
///   k_game_events_per_datagram events. Empty `events` gives no message. Pure.
/// \pre `max_datagram_bytes >= k_game_events_header_bytes + k_max_game_event_wire_bytes`.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeGameEventBatches(
    std::span<NetGameEvent const> events, std::uint32_t map_generation,
    std::size_t max_datagram_bytes);

/// \brief The map generation of a k_game_events datagram; throws std::runtime_error on a wrong
///   type tag or a header cut short.
[[nodiscard]] std::uint32_t decodeGameEventsMapGeneration(std::vector<std::byte> const& datagram);

/// \brief Decodes k_game_events; the fields an event's kind does not carry are zero (weapon
///   k_none).
/// \throws std::runtime_error on a wrong type tag, a header cut short, a read past the end, a
///   malformed varint (more than 10 bytes, or above UINT64_MAX), a kind byte past k_melee_swing,
///   a weapon byte at/past `toUnderlying(weapon::WeaponType::k_count)`, a position or
///   attach_offset component whose magnitude exceeds k_max_wire_coordinate_mm, or a velocity
///   component whose magnitude exceeds k_max_wire_speed_mm_s (sync/serialization.hpp). Bytes
///   after the last event are ignored.
[[nodiscard]] std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);

}  // namespace unbound
