/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/reader.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief A typed authoritative point as the audio layer's raw-mm point.
[[nodiscard]] SoundVec3 toSoundVec3(Vec3Point<ExactLength> const& p);

/// \brief A typed velocity as the audio layer's raw mm/s vector.
[[nodiscard]] SoundVec3 toSoundVelocity(Vec3<ExactSpeed> const& v);

/// \brief Where the attach hum's carve level reaches 1 (engineering; tuned in playtest).
inline constexpr double k_attach_work_reference_mm_s = 1'500.0;

/// \brief min(1, attach_work_mm_s / k_attach_work_reference_mm_s): 0 at 0, non-decreasing,
///   1 at and above the reference. Lifts the attach hum's pitch. Pure.
[[nodiscard]] double attachCarveLevel(std::uint16_t attach_work_mm_s);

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
///   body.jetting; k_attach when body.ski_locked (carve_work =
///   attachCarveLevel(body.attach_work_mm_s)); k_ski when body.skiing; k_overcharge when
///   vitals.overcharge_remaining_ns > 0; k_spin when spinRotorCount(weapon in slots.current) > 0,
///   spin_levels = chaingunSpinLevels(agent, current slot), weapon = that chaingun. All with
///   source_id = owner = agent_id, position = body.position (mm), velocity = body.velocity (mm/s);
///   k_jet carries body.jet_thrust_dir as thrust_dir, every other loop a zero thrust_dir. Then per
///   projectile, in world order, with motion k_free and hasFlyby(weapon): k_flyby with source_id =
///   id, owner, weapon, position, velocity. Then per agent, in world order: SourcePose{agent_id,
///   body.position, body.velocity} in `agents`. No state is carried between calls. Pure.
[[nodiscard]] SoundScene collectSoundScene(WorldState const& world, TapeState tape,
                                           std::int64_t stamp_ns);

/// \brief The beam hum sources of `rounds` at world tick `now`.
/// \detail One LoopSource per round whose weapon fires a beam (isBeamProjectile(
///   weapon::projectile(round.weapon))) and whose age, toNanos(now) - toNanos(round.spawn_tick),
///   has beamFadeLevel(age) > 0, in `rounds` order: kind k_beam_hum, source_id = round.id,
///   owner = round.owner, weapon = round.weapon, position = round.muzzle, path_end =
///   round.end_position (both mm), velocity zero, thrust_dir zero, level = beamFadeLevel(age).
///   Every other round contributes nothing. Pure.
[[nodiscard]] std::vector<LoopSource> beamHumLoops(std::span<EndedRound const> rounds,
                                                   TickPoint now);

/// \brief `world` with every remote agent's loop inputs from `snapshot`.
/// \detail For each agent of `world` whose agent_id != local_agent and that `snapshot` holds
///   under the same agent_id: body.skiing, body.ski_locked, body.attach_work_mm_s,
///   vitals.overcharge_remaining_ns, slots.current and slots.spin_ns become the snapshot agent's;
///   every other field stays `world`'s, body.jetting included (the client's prediction already
///   carries each remote's jet bit). The local agent and agents absent from `snapshot` are
///   unchanged; a null `snapshot` returns `world` unchanged. Pure.
[[nodiscard]] WorldState withSnapshotLoopFields(WorldState world, WorldState const* snapshot,
                                                std::uint64_t local_agent);

/// \brief Writes toSoundVec3(body.position) of every agent in `agents` into `positions` under its
///   agent_id (overwriting); ids not in `agents` keep their entry.
/// \pre positions is non-null.
void observeAgentPositions(std::vector<PlayerState> const& agents,
                           std::map<std::uint64_t, SoundVec3>* positions);

/// \brief The cues of one match event, all play_at `play_at_ns`, epoch `epoch_ns`, reversed false.
/// \detail Empty unless event.kind == k_kill. Then, in order:
///   1. k_death, origin k_local, weapon k_none: when `last_positions` holds event.subject_agent
///      (the victim), source_id = the victim and source_position = that position; otherwise no
///      source_id and a zero position (isPositional then centres it).
///   2. k_kill, origin k_local, no source_id, zero position: only when `local_agent` is set,
///      event.other_agent == *local_agent and event.other_agent != event.subject_agent.
///   Pure.
[[nodiscard]] std::vector<SoundEvent> killSoundEvents(
    MatchEventData const& event, std::optional<std::uint64_t> local_agent,
    std::map<std::uint64_t, SoundVec3> const& last_positions, std::int64_t play_at_ns,
    std::int64_t epoch_ns);

/// \brief One k_melee_swing per element of `swings`: origin `origin`, weapon k_none, source_id
///   owner, source_position the event's, source_velocity ownerVelocity(agents, owner), play_at
///   now_ns, epoch `epoch_ns`. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> meleeSwingSounds(std::vector<MeleeSwingEvent> const& swings,
                                                       std::vector<PlayerState> const& agents,
                                                       SoundOrigin origin, std::int64_t now_ns,
                                                       std::int64_t epoch_ns);

/// \brief One k_buckler_block per wielder of `blocks`: for each BucklerBlockEvent whose
///   target_agent no earlier element of `blocks` has, origin `origin`, weapon k_none, source_id
///   the target_agent, source_position toSoundVec3(the event's position), source_velocity
///   ownerVelocity(agents, target_agent), play_at now_ns, epoch `epoch_ns`; in order of first
///   appearance. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> bucklerBlockSounds(
    std::vector<BucklerBlockEvent> const& blocks, std::vector<PlayerState> const& agents,
    SoundOrigin origin, std::int64_t now_ns, std::int64_t epoch_ns);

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
/// \detail One k_fire per FireEvent (weapon, source_id owner, object_id projectile_id, position
///   muzzle, velocity ownerVelocity(agents, owner)), one per (owner, tick) for a shockwave weapon
///   (`ShotCueFilter`, its object_id the admitted first round's); one k_melee_swing per
///   MeleeSwingEvent (weapon k_none, same source rules, no object_id); one k_explosion per
///   ExplosionEvent whose projectile_id is not in `scheduled_explosions` (an id found there is
///   erased and yields nothing: the look-ahead already queued it; source_id owner, object_id
///   projectile_id, zero velocity); one k_bounce per BounceEvent (source_id owner, object_id
///   projectile_id, position and velocity the event's, intensity bounceIntensity); then
///   bucklerBlockSounds(events.buckler_blocks, agents, k_local, now_ns, epoch_ns). Order: fires,
///   swings, explosions, bounces, blocks.
/// \pre scheduled_explosions is non-null.
[[nodiscard]] std::vector<SoundEvent> authoritativeEventSounds(
    WorldStepEvents const& events, std::vector<PlayerState> const& agents, std::int64_t now_ns,
    std::int64_t epoch_ns, std::unordered_set<std::uint64_t>* scheduled_explosions);

/// \brief The longest a delivered event batch is spread over, ns.
inline constexpr std::int64_t k_max_remote_spread_ns = 100'000'000;

/// \brief How long a joined client remembers an explosion it led or was sent (equals
///   RemoteExplosionFeed's retention), ns.
inline constexpr std::int64_t k_led_explosion_retention_ns = 2'000'000'000;

/// \brief The explosions a joined client already played ahead of the server's event.
class LedExplosions {
   public:
    /// \brief Holds `projectile_id` as led at `position` (mm) at `now_ns`; a second lead of the
    ///   same id replaces the first.
    void lead(std::uint64_t projectile_id, SoundVec3 const& position, std::int64_t now_ns);
    /// \brief Whether the server's explosion of `projectile_id` at `position` was already played:
    ///   true when the id is held and the distance from its led position is <=
    ///   k_led_explosion_match_mm. A held id is forgotten by either outcome; an unheld id gives
    ///   false.
    [[nodiscard]] bool consume(std::uint64_t projectile_id, SoundVec3 const& position);
    /// \brief Forgets every lead with now_ns - its lead time > k_led_explosion_retention_ns.
    void prune(std::int64_t now_ns);
    /// \brief Forgets every lead.
    void clear();
    /// \brief How many leads are held.
    [[nodiscard]] std::size_t size() const;

   private:
    struct Lead {
        SoundVec3 position;
        std::int64_t led_at_ns = 0;
    };
    std::map<std::uint64_t, Lead> m_leads;
};

/// \brief The round blasts a joined client has led itself (shown or sounded ahead of the server),
///   or whose server event already arrived, so each is led at most once.
/// \detail Holds projectile ids with the time each was first held. A fresh set holds nothing.
class OwnBlastLeads {
   public:
    /// \brief True iff `projectile_id` is not held; holds it from `now_ns` either way (a held id
    ///   keeps its first time).
    [[nodiscard]] bool tryLead(std::uint64_t projectile_id, std::int64_t now_ns);
    /// \brief Holds `projectile_id` from `now_ns` unless it is already held (then nothing
    ///   changes): a delivered server blast of any round.
    void hold(std::uint64_t projectile_id, std::int64_t now_ns);
    /// \brief Forgets every id with now_ns - its first time > k_led_explosion_retention_ns (one
    ///   held exactly that long stays).
    void prune(std::int64_t now_ns);
    /// \brief Forgets every id.
    void clear();
    /// \brief How many ids are held.
    [[nodiscard]] std::size_t size() const;

   private:
    std::map<std::uint64_t, std::int64_t> m_first_held_ns;
};

/// \brief The local cues of one forward predicted step of a joined client, and the blasts it
///   newly leads.
struct OwnStepCues {
    std::vector<SoundEvent> sounds;
    /// The elements of the call's `explosions` this call led, in their order.
    std::vector<ExplosionEvent> led;
};

/// \brief A joined client's cues of one forward predicted step: its own shots, its own led
///   blasts and its blocked hit, all origin k_local, play_at `play_at_ns`, epoch `epoch_ns`.
/// \pre leads is non-null.
/// \detail `sounds`, in order:
///   - one k_fire per element of `fires` that a ShotCueFilter fresh for this call admits (weapon,
///     owner, tick), so a shockwave weapon's parts of one tick are one cue: weapon the event's,
///     source_id its owner, object_id its projectile_id, source_position toSoundVec3(its
///     position), source_velocity ownerVelocity(agents, owner);
///   - one k_explosion per element `e` of `explosions` for which leads->tryLead(e.projectile_id,
///     play_at_ns) is true: weapon e.weapon, source_id e.owner, object_id e.projectile_id,
///     source_position toSoundVec3(e.position), zero velocity; `e` is appended to `led`.
///     An element whose id is already held yields nothing and is not in `led`;
///   - hitSoundEvent(k_hit_blocked, play_at_ns, epoch_ns) when `blocked_hit`.
///   No owner filter: the caller passes PredictedTick's own lists. Empty in, empty out.
[[nodiscard]] OwnStepCues ownStepCues(std::vector<FireEvent> const& fires,
                                      std::vector<ExplosionEvent> const& explosions,
                                      bool blocked_hit, std::vector<PlayerState> const& agents,
                                      std::int64_t play_at_ns, std::int64_t epoch_ns,
                                      OwnBlastLeads* leads);

/// \brief A joined client's one-shots of one delivered k_game_events batch, origin k_remote.
/// \detail k_fire (one per (owner, tick) for a shockwave weapon, `ShotCueFilter`) and
///   k_melee_swing whose owner != local_agent, and k_explosion of any owner, the local agent
///   included (its own blasts that were not led: mines, turret rounds, hits on agents,
///   proximity-armed rounds that blew up near an agent, and a blast the prediction never
///   produced). A k_explosion for which led->consume(projectile_id, position) is true yields
///   nothing (its blast was led, see k_led_explosion_match_mm). Every other kind (k_attach,
///   k_despawn, a k_bounce from a malformed peer) yields nothing. play_at = now_ns + min(tick -
///   the earliest tick of any event in `events`, k_max_remote_spread_ns). Source rules as
///   authoritativeEventSounds (k_melee_swing as meleeSwingSounds), object_id the event's
///   projectile_id for k_fire and k_explosion; epoch `epoch_ns`. Empty in, empty out.
/// \pre led is non-null.
[[nodiscard]] std::vector<SoundEvent> liveNetEventSounds(std::vector<NetGameEvent> const& events,
                                                         std::uint64_t local_agent,
                                                         std::vector<PlayerState> const& agents,
                                                         std::int64_t now_ns, std::int64_t epoch_ns,
                                                         LedExplosions* led);

/// \brief One k_bounce per element of `bounces` (a joined client's PredictedTick::bounces with
///   origin k_local, its RemoteProjectileReconstructor::bounces() with k_remote): weapon, source_id
///   owner, object_id projectile_id, position and velocity the event's, intensity bounceIntensity,
///   play_at now_ns, epoch `epoch_ns`. Empty in, empty out. Pure.
[[nodiscard]] std::vector<SoundEvent> bounceSoundEvents(std::vector<BounceEvent> const& bounces,
                                                        SoundOrigin origin, std::int64_t now_ns,
                                                        std::int64_t epoch_ns);

/// \brief The team `agent` is counted on: the team_id of the first row of `scores` whose
///   agent_id == agent; else the spawn.team_id of the first agent of `agents` whose
///   spawn.agent_id == agent; else 0. Pure.
/// \detail The row wins over the body, so a dead player (whose body carries no team) and a
///   player whose body disagrees with the server's row both take the row's team. The one home of
///   this rule: voiceSpeakerTeam and the flag alarm's listener read it.
[[nodiscard]] std::uint8_t agentTeam(std::uint64_t agent, std::vector<PlayerScore> const& scores,
                                     std::vector<PlayerState> const& agents);

/// \brief The flag cue of `event` for a listener on `listener_team`: k_flag_taken ->
///   k_flag_alarm when event.detail == 0 (taken from the stand), listener_team is a numbered
///   team (1..k_max_teams, world/team_palette.hpp isNumberedTeam) and listener_team ==
///   event.winner_team (the flag's own team, for a zone's flag the zone's owner); every other
///   k_flag_taken -> k_flag_grab; k_flag_dropped -> k_flag_drop (dropped or thrown);
///   k_flag_captured -> k_flag_capture; every other kind -> nullopt. Pure.
/// \detail MERC (0), the spectator sentinel and any team above k_max_teams never hear the alarm.
[[nodiscard]] std::optional<SoundKind> flagCueFor(MatchEventData const& event,
                                                  std::uint8_t listener_team);

/// \brief The playback one-shots due while the tape moved from `from` to `to` (recording ns).
/// \detail Empty when tape.rate == 0 or from == to. Sources: each k_game_events datagram's
///   k_fire, k_explosion, k_bounce (source rules as authoritativeEventSounds and
///   bounceSoundEvents, object_id the event's projectile_id for k_fire, k_explosion and k_bounce,
///   origin k_local when the event's owner == viewer, else k_remote), its
///   k_melee_swing (same origin rule; source rules as meleeSwingSounds) and each k_match_event
///   datagram's flagCueFor(event, listener team) cue (origin k_local, no source; the listener
///   team being agentTeam(*viewer, scores, agents) when viewer is set, else 0) followed by its
///   killSoundEvents(event, viewer, last_positions, ...); undecodable datagrams and other types and
///   kinds are skipped. Each event is timed at its datagram's recording time t
///   (TimedMessage::time): forward (from < to) it is due when from < t <= to, play_at = now_ns + (t
///   - from) / |tape.rate|; reverse (to < from) it is due when to <= t + lead < from with lead =
///   reverseLeadNs(cueDurationNs(event), tape.rate), play_at = now_ns + (from - (t + lead)) /
///   |tape.rate| (so a reversed cue ends when the tape passes t). tape_epoch_ns = tape.epoch_ns;
///   reversed = (tape.rate < 0). Order: messages order, then events order. Pure.
[[nodiscard]] std::vector<SoundEvent> playbackSoundEvents(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::optional<std::uint64_t> viewer, std::vector<PlayerState> const& agents,
    std::vector<PlayerScore> const& scores,
    std::map<std::uint64_t, SoundVec3> const& last_positions, TapeState tape, std::int64_t now_ns);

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
/// \pre kind is k_hit_local, k_hit_confirmed, k_hit_midair or k_hit_blocked.
[[nodiscard]] SoundEvent hitSoundEvent(SoundKind kind, std::int64_t play_at_ns,
                                       std::int64_t epoch_ns);

/// \brief The confirmation cue of `confirm`: hitSoundEvent(k_hit_midair, play_at_ns, epoch_ns)
///   when confirm.midair, else hitSoundEvent(k_hit_confirmed, play_at_ns, epoch_ns). A joined
///   client calls it on each k_hit_confirm. Pure.
[[nodiscard]] SoundEvent hitConfirmSoundEvent(HitConfirmData const& confirm,
                                              std::int64_t play_at_ns, std::int64_t epoch_ns);

/// \brief The authoritative feedback of the local agent's shots this tick: when
///   hitConfirmFor(events, local_agent) is set, {hitSoundEvent(k_hit_local, now_ns, epoch_ns),
///   hitConfirmSoundEvent(that confirmation, now_ns, epoch_ns)} (local detection and confirmation
///   are the same fact here); otherwise, when blockedHitFor(events, local_agent) is set,
///   {hitSoundEvent(k_hit_blocked, now_ns, epoch_ns)}; empty otherwise. Pure.
[[nodiscard]] std::vector<SoundEvent> authoritativeHitSounds(WorldStepEvents const& events,
                                                             std::uint64_t local_agent,
                                                             std::int64_t now_ns,
                                                             std::int64_t epoch_ns);

}  // namespace unbound
