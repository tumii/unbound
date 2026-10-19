#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/reader.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief A typed authoritative point as the audio layer's raw-mm point.
[[nodiscard]] SoundVec3 toSoundVec3(Vec3Point<ExactLength> const& p);

/// \brief A typed velocity as the audio layer's raw mm/s vector.
[[nodiscard]] SoundVec3 toSoundVelocity(Vec3<ExactSpeed> const& v);

/// \brief The normalized [0,1] "carve work" rate from two consecutive velocities (mm/s): the
///   speed lost plus the direction change scaled by the current speed, over a reference rate,
///   capped at 1. Lifts the attach hum's pitch.
/// \todo ISSUE 26-07-19-05 Client-side sound lead and hum input across machines
[[nodiscard]] double carveWork(Vec3d const& prev_vel, Vec3d const& curr_vel);

/// \brief The sim's spin level of the chaingun in `slot`, per barrel cluster, in [0, 1]: 0 still,
///   1 fully spun up (the spin-up of continuous fire reached).
/// \detail Reads `state.live.slots.spin_ns` (the current slot's spin, ns of effective hold)
///   normalised by the sim's own `weaponSpinup(weapon)`; the sim keeps one value for both clusters
///   of the large chaingun, so both entries carry it there; entry [1] is 0 for s and m. {0, 0} when
///   the weapon in `slot` is not a chaingun, and when `slot` is not `state.live.slots.current` (the
///   sim spins the current slot only). The only code that reads the sim's spin field. Pure.
/// \pre slot < k_inventory_slot_count.
[[nodiscard]] std::array<double, 2> chaingunSpinLevels(PlayerState const& state,
                                                       InventorySlot slot);

/// \brief This iteration's scene of `world`.
/// \detail tape and stamp_ns as given. Per agent, in world order, in this order: k_jet when
///   body.jetting; k_attach when body.ski_locked (carve_work = carveWork against the agent's
///   entry in `prev_velocity`, 0 when absent); k_ski when body.skiing; k_overcharge when
///   vitals.overcharge_remaining_ns > 0; k_spin when spinRotorCount(weapon in slots.current) > 0,
///   spin_levels = chaingunSpinLevels(agent, current slot), weapon = that chaingun. All with
///   source_id = owner = agent_id, position = body.position (mm), velocity = body.velocity (mm/s).
///   Then per projectile, in world order, with motion k_free and hasFlyby(weapon): k_flyby with
///   source_id = id, owner, weapon, position, velocity. `prev_velocity` is replaced by this
///   world's agent velocities.
/// \pre prev_velocity is non-null.
[[nodiscard]] SoundScene collectSoundScene(WorldState const& world, TapeState tape,
                                           std::int64_t stamp_ns,
                                           std::map<std::uint64_t, Vec3d>* prev_velocity);

/// \brief The body velocity (mm/s) of agent `owner` in `agents`; zero when absent.
[[nodiscard]] SoundVec3 ownerVelocity(std::vector<PlayerState> const& agents, std::uint64_t owner);

/// \brief clamp(|velocity| / weapon::describe(weapon).launch_speed, 0, 1); 1 when that launch
///   speed is <= 0. Pure.
[[nodiscard]] double bounceIntensity(weapon::WeaponType weapon, SoundVec3 const& velocity);

/// \brief Admits one fire cue per shot of a weapon that fires several rounds per shot as one
///   cue (a `weapon::Shockwave` row: the boom blaster's seven parts are one boom).
/// \detail `admits(weapon, owner, tick)` is true for every weapon without a `weapon::Shockwave`
///   row; for one with a row it is true the first time a given (owner, tick) is seen by this
///   filter and false on every later call with the same pair. A fresh filter has seen nothing.
class ShotCueFilter {
   public:
    [[nodiscard]] bool admits(weapon::WeaponType weapon, std::uint64_t owner, TickPoint tick);

   private:
    std::vector<std::pair<std::uint64_t, TickPoint>> m_cued;
};

/// \brief The authoritative paths' one-shots of one tick, all origin k_local, play_at now_ns,
///   epoch `epoch_ns`.
/// \detail One k_fire per FireEvent (weapon, source_id owner, position muzzle, velocity
///   ownerVelocity(agents, owner)), one per (owner, tick) for a shockwave weapon
///   (`ShotCueFilter`); one k_melee_swing per MeleeSwingEvent (weapon k_none, same
///   source rules); one k_explosion per ExplosionEvent whose projectile_id is not in
///   `scheduled_explosions` (an id found there is erased and yields nothing: the look-ahead
///   already queued it; source_id owner, zero velocity); one k_bounce per BounceEvent (source_id
///   owner, position and velocity the event's, intensity bounceIntensity). Order: fires, swings,
///   explosions, bounces.
/// \pre scheduled_explosions is non-null.
[[nodiscard]] std::vector<SoundEvent> authoritativeEventSounds(
    WorldStepEvents const& events, std::vector<PlayerState> const& agents, std::int64_t now_ns,
    std::int64_t epoch_ns, std::unordered_set<std::uint64_t>* scheduled_explosions);

/// \brief The longest a delivered event batch is spread over, ns.
inline constexpr std::int64_t k_max_remote_spread_ns = 100'000'000;

/// \brief A joined client's one-shots of one delivered k_game_events batch, origin k_remote.
/// \detail k_fire (one per (owner, tick) for a shockwave weapon, `ShotCueFilter`) and
///   k_explosion whose owner != local_agent; every other kind (k_attach,
///   k_despawn, a k_bounce from a malformed peer) yields nothing. play_at = now_ns + min(tick - the
///   earliest tick of any event in `events`, k_max_remote_spread_ns). Source rules as
///   authoritativeEventSounds; epoch `epoch_ns`. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> liveNetEventSounds(std::vector<NetGameEvent> const& events,
                                                         std::uint64_t local_agent,
                                                         std::vector<PlayerState> const& agents,
                                                         std::int64_t now_ns,
                                                         std::int64_t epoch_ns);

/// \brief One k_bounce per element of `bounces` (a joined client's PredictedTick::bounces with
///   origin k_local, its RemoteProjectileReconstructor::bounces() with k_remote): weapon, source_id
///   owner, position and velocity the event's, intensity bounceIntensity, play_at now_ns, epoch
///   `epoch_ns`. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> bounceSoundEvents(std::vector<BounceEvent> const& bounces,
                                                        SoundOrigin origin, std::int64_t now_ns,
                                                        std::int64_t epoch_ns);

/// \brief k_flag_taken -> k_flag_grab, k_flag_dropped -> k_flag_drop (dropped or thrown),
///   k_flag_captured -> k_flag_capture, every other kind -> nullopt. Pure.
[[nodiscard]] std::optional<SoundKind> flagCueFor(MatchEventData const& event);

/// \brief The playback one-shots due while the tape moved from `from` to `to` (recording ns).
/// \detail Empty when tape.rate == 0 or from == to. Sources: each k_game_events datagram's
///   k_fire, k_explosion, k_bounce (source rules as authoritativeEventSounds and
///   bounceSoundEvents, origin k_local when the event's owner == viewer, else k_remote) and each
///   k_match_event datagram with a flagCueFor cue (origin k_local, no source); undecodable
///   datagrams and other types and kinds are skipped. Each event is timed at its datagram's
///   recording time t (TimedMessage::time): forward (from < to) it is due when from < t <= to,
///   play_at = now_ns + (t - from) / |tape.rate|; reverse (to < from) it is due when
///   to <= t + lead < from with lead = reverseLeadNs(cueDurationNs(event), tape.rate), play_at =
///   now_ns + (from - (t + lead)) / |tape.rate| (so a reversed cue ends when the tape passes t).
///   tape_epoch_ns = tape.epoch_ns. Order: messages order, then events order. Pure.
[[nodiscard]] std::vector<SoundEvent> playbackSoundEvents(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::optional<std::uint64_t> viewer, std::vector<PlayerState> const& agents, TapeState tape,
    std::int64_t now_ns);

/// \brief How critical a hit was, in [0, 1]: amount <= 0 -> 0; else pool_after <= 0 -> 1;
///   otherwise amount / (amount + pool_after), the share of the remaining shield + armor the hit
///   took. The single home of the severity rule: hurtSoundEvent is its only caller, so a
///   different rule replaces this body and its test only. Pure.
[[nodiscard]] double hurtSeverity(std::int32_t amount, std::int32_t pool_after);

/// \brief k_crash for source k_environment or k_collision, k_hurt otherwise; origin k_local,
///   intensity hurtSeverity(amount, pool_after), no source_id, zero position and velocity, the
///   given play_at and epoch. Pure.
[[nodiscard]] SoundEvent hurtSoundEvent(DamageTakenData const& taken, std::int64_t play_at_ns,
                                        std::int64_t epoch_ns);

/// \brief A feedback one-shot of `kind` at play_at_ns: origin k_local, no source_id, zero
///   position and velocity, the given epoch. A joined client calls it with k_hit_local when
///   PredictedTick::local_hit. Pure.
/// \pre kind is k_hit_local, k_hit_confirmed or k_hit_midair.
[[nodiscard]] SoundEvent hitSoundEvent(SoundKind kind, std::int64_t play_at_ns,
                                       std::int64_t epoch_ns);

/// \brief The confirmation cue of `confirm`: hitSoundEvent(k_hit_midair, play_at_ns, epoch_ns)
///   when confirm.midair, else hitSoundEvent(k_hit_confirmed, play_at_ns, epoch_ns). A joined
///   client calls it on each k_hit_confirm. Pure.
[[nodiscard]] SoundEvent hitConfirmSoundEvent(HitConfirmData const& confirm,
                                              std::int64_t play_at_ns, std::int64_t epoch_ns);

/// \brief The authoritative duo (local detection and confirmation are the same fact here): when
///   hitConfirmFor(events, local_agent) is set, {hitSoundEvent(k_hit_local, now_ns, epoch_ns),
///   hitConfirmSoundEvent(that confirmation, now_ns, epoch_ns)}; empty otherwise. Pure.
[[nodiscard]] std::vector<SoundEvent> authoritativeHitSounds(WorldStepEvents const& events,
                                                             std::uint64_t local_agent,
                                                             std::int64_t now_ns,
                                                             std::int64_t epoch_ns);

}  // namespace unbound
