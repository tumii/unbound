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
    /// \detail Host recordings never use it. Ignored by the encoder on other kinds.
    std::optional<LaunchOffset> from_launch;
};

/// \brief Convert a WorldStepEvents (produced by one stepWorld() tick) to a flat vector of
///   NetGameEvents: fires, attaches, then every explosion in order, each directly followed by the
///   first despawn with its projectile id that follows no earlier explosion, if there is one, then
///   the other despawns in order, then the melee swings.
/// \detail Each event of `events` that has a NetEventKind here gives one NetGameEvent; one
///   k_melee_swing per MeleeSwingEvent, fields as NetEventKind documents. The bounces are not
///   included (bounceNetEvents). No event has from_launch.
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

/// \brief The most entries one k_game_events message carries (its count is one byte). An explosion
///   and the despawn of its round are one entry.
inline constexpr std::size_t k_max_game_events_per_message = 255;

/// \brief The most bytes before the first entry of a k_game_events datagram: the type byte, 5 of
///   the map generation, 6 of the header tick, the count.
inline constexpr std::size_t k_game_events_max_header_bytes = 13;
/// \brief The most bytes one entry takes in a k_game_events datagram: a fire or bounce whose
///   varints all take their 10 bytes (see encodeGameEvents). Other forms take less.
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
     k_game_events_max_header_bytes) /
    k_max_game_event_wire_bytes;
static_assert(k_game_events_per_datagram >= 1);

/// \brief The most bytes one live k_game_events message takes: the largest payload a default
///   reliable bundle carries alone, so every live batch travels as one unchunked entry.
inline constexpr std::size_t k_live_game_events_max_bytes = k_reliable_chunk_bytes;

/// \brief A complete k_game_events datagram.
/// \detail Varints are unsigned LEB128, "zigzag" is a zigzag varint (sync/varint.hpp), a position,
///   velocity or offset is 3 zigzags (mm or mm/s).
///   Header: `u8 type`, `varint map_generation` (GameHost's count of map changes when the batch was
///   produced), `zigzag header_tick`, `u8 entry count`. header_tick is the greatest time in
///   `events` that is a whole multiple of k_physics_tick_ns, in ticks; 0 when there is none.
///   Entry: `u8 head`, then what the head asks for, in the order tick, owner, id, weapon, the
///   form's own fields. Owner is a varint, id is `varint (projectile_id XOR (owner << 32))`, weapon
///   one byte.
///   Head bits 0-2, the form: 0 fire and 4 bounce (owner, id, weapon, position, velocity);
///   1 explosion, 2 despawn and 6 explosion and despawn (owner, id, weapon, position); 3 attach
///   (owner, id, `varint attached_agent`, attach_offset); 5 melee swing (owner, position);
///   7 despawn with from_launch (owner, id, weapon, `varint back_off`, residual).
///   Head bits 3-4, the tick: 0 the header tick, nothing written; 1 `varint n`, n ticks before the
///   header tick; 2 `zigzag` of the time in ns; 3 is invalid. A time that is a whole number of
///   ticks is written as 0 or 1, any other as 2.
///   Head bit 5, same shot: owner, id and weapon are not written, because the event before it in
///   the message carries a weapon (any kind but attach and swing), and this one does too, with the
///   same owner and weapon and the id one higher (wrapping). When both are fires, the position is
///   written as the wrapping difference from the previous one's. Always set when that holds.
///   Head bits 6-7 are 0.
///   Form 6 is written when a k_explosion is directly followed by a k_despawn without from_launch
///   and with the same tick, owner, id, weapon and position; the two are one entry.
///   Values are written verbatim (never clamped). Fields a kind does not carry are not written, and
///   from_launch counts on a k_despawn only. At most k_max_game_event_wire_bytes per entry.
/// \pre `events.size() <= k_max_game_events_per_message`.
/// \detail decodeGameEvents(encodeGameEvents(e)) == e, order included, for every event whose time
///   is within [0, 2^62] ns, whose fields its kind does not carry are zero (weapon k_none,
///   from_launch empty) and, for a k_despawn with from_launch, whose position is zero.
[[nodiscard]] std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                                      std::uint32_t map_generation = 0);

/// \brief `events` cut into consecutive k_game_events messages, each as large as fits
///   `max_datagram_bytes`.
/// \detail Greedy in event order, by entries: an explosion and the despawn joined to it are never
///   parted. An entry joins the open message when the message stays at most `max_datagram_bytes`
///   bytes and k_max_game_events_per_message entries, else it opens the next one. Every message
///   decodes alone, and the decoded messages in order are exactly `events` when each event is one
///   that encodeGameEvents round-trips. All messages carry the same header tick, that of
///   encodeGameEvents(events); so a message whose run holds an event at that tick is byte-identical
///   to encodeGameEvents of its run. With `max_datagram_bytes` = k_live_game_events_max_bytes every
///   message but the last holds at least k_game_events_per_datagram events. Empty `events` gives no
///   message. Pure.
/// \pre `max_datagram_bytes >= k_game_events_max_header_bytes + k_max_game_event_wire_bytes`.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeGameEventBatches(
    std::span<NetGameEvent const> events, std::uint32_t map_generation,
    std::size_t max_datagram_bytes);

/// \brief The map generation of a k_game_events datagram; throws std::runtime_error on a wrong
///   type tag, or a generation that is cut short, malformed or above UINT32_MAX.
[[nodiscard]] std::uint32_t decodeGameEventsMapGeneration(std::vector<std::byte> const& datagram);

/// \brief Decodes k_game_events; the fields an event's kind does not carry are zero (weapon
///   k_none, from_launch empty). An entry of explosion and despawn gives the k_explosion, then the
///   k_despawn, so the result may hold twice as many events as entries.
/// \throws std::runtime_error on a wrong type tag; a read past the end; a malformed varint (more
///   than 10 bytes, or above UINT64_MAX); a generation above UINT32_MAX; a header tick beyond
///   +-(INT64_MAX / k_physics_tick_ns); a tick count that leaves that range; an entry whose time,
///   however it is given, is outside [0, 2^62] ns; tick code 3; head bit 6 or 7 set; "same shot" on
///   an attach, a swing, the first entry, or after an attach or a swing; a weapon at/past
///   `toUnderlying(weapon::WeaponType::k_count)`; a back_off above UINT32_MAX; a position,
///   attach_offset or residual component beyond +-k_max_wire_coordinate_mm (for a fire of the same
///   shot as the fire before it, the sum with that one's position), or a velocity component beyond
///   +-k_max_wire_speed_mm_s (sync/serialization.hpp). Bytes after the last entry are ignored.
[[nodiscard]] std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);

}  // namespace unbound
