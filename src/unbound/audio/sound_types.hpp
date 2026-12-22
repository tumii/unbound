/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_words.hpp"

namespace unbound {

/// \brief What a one-shot sound is.
enum class SoundKind : std::uint8_t {
    k_fire,
    k_explosion,
    k_melee_swing,
    k_mine_armed,
    k_mine_alert,
    k_bounce,
    k_hit_local,
    k_hit_confirmed,
    k_hit_midair,  ///< the midair confirmation (the ka-tching): plays instead of k_hit_confirmed
    k_hurt,
    k_crash,
    k_flag_grab,
    k_flag_drop,
    k_flag_capture,
    k_death,       ///< an agent died: placed at the victim, centred when the listener is the victim
    k_kill,        ///< the listener's agent killed another agent (never on a self-kill)
    k_voice_line,  ///< a voice line's recorded sample (SoundEvent::voice_line, voice_placement)
    k_buckler_block,  ///< a raised buckler absorbed a hit: placed at the buckler, centred for the
                      ///< wielder (source_id)
    k_hit_blocked,    ///< the listener's shot was absorbed whole by another agent's buckler: plays
                      ///< instead of the hit duo
    k_flag_alarm,     ///< the listener's own flag was taken from its stand: plays instead of
                      ///< k_flag_grab for the flag's team (session/sound_feed.hpp flagCueFor)
};

/// \brief Per-cue one-shot volumes, linear [0,1], multiplied into the mix before the master gain.
/// \detail `hit_local` scales k_hit_local, `hit_confirmed` k_hit_confirmed, k_hit_midair,
///   k_hit_blocked and k_kill, `hurt` k_hurt, `voice_line` k_voice_line. Every other kind plays
///   at 1.
struct SoundKindVolumes {
    float hit_local = 1.0F;
    float hit_confirmed = 1.0F;
    float hurt = 1.0F;
    float voice_line = 1.0F;
};

/// \brief An event's local-vs-remote origin: the same action plays a crisp local variant and a
///   duller remote confirmation. Selects the timbre only.
enum class SoundOrigin : std::uint8_t {
    k_local,
    k_remote,
};

/// \brief A world point (mm) or velocity (mm/s) as raw doubles.
/// \detail The audio layer is untyped (like render): the typed sim vectors cross into it as plain
///   doubles at the producer bridge, so nothing here pulls in mp-units.
struct SoundVec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief The smallest replay playback rate magnitude a sound honours (tape-like playback): a
///   slower rate plays as if it were this one.
inline constexpr double k_playback_rate_min = 0.25;
/// \brief The largest replay playback rate magnitude a sound honours (tape-like playback): a
///   faster rate plays as if it were this one.
inline constexpr double k_playback_rate_max = 4.0;

/// \brief The tape the current sounds play from.
/// \detail `rate` is the signed playback speed (percent / 100); 1.0 in live play; 0.0 while
///   paused. `epoch_ns` is the steady_clock ns at which the current uninterrupted stretch of tape
///   began (session start, a jump, a sign change of the speed, entering spooling, returning live);
///   a producer's epochs never decrease.
struct TapeState {
    double rate = 1.0;
    std::int64_t epoch_ns = 0;
};

/// \brief One one-shot to play.
/// \detail `weapon` selects the fire timbre, the explosion payload and the bounce body; producers
///   pass k_none where the kind names no weapon. `source_id`: the agent the sound belongs to
///   (shooter for k_fire, swinger for k_melee_swing, round owner for k_explosion and k_bounce, the
///   wielder for k_buckler_block); nullopt when none (mine cues, feedback, announcer).
///   `source_position` world mm. `source_velocity` mm/s: the shooter's body velocity for k_fire and
///   k_melee_swing, the post-bounce velocity for k_bounce, zero otherwise. `intensity` [0,1]:
///   severity for k_hurt/k_crash, impact strength for k_bounce, ignored for every other kind.
///   `play_at_ns` steady_clock ns (0 or past = as soon as possible). `tape_epoch_ns` the
///   TapeState::epoch_ns it was produced under. `reversed`: the cue plays backwards. Set by the
///   producer from the tape it was produced under (playback at a negative rate); false for every
///   live producer. The mixer reads this, never the tape rate at push time. `voice_line` and
///   `voice_placement` are read by k_voice_line only: which sample plays and whether it is placed.
///   For a k_voice_line, `source_id` is the speaker (nullopt when the producer does not know the
///   speaker's body) and `source_position`/`source_velocity` the speaker's body at push time.
struct SoundEvent {
    SoundKind kind = SoundKind::k_fire;
    SoundOrigin origin = SoundOrigin::k_local;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::optional<std::uint64_t> source_id;
    /// The round the sound belongs to (`ProjectileSpawn::id`, an explosion's `projectile_id`) for
    /// k_fire, k_explosion and k_bounce; `deployableProjectileId(id, 0)` of the mine for
    /// k_mine_armed and k_mine_alert; nullopt for every other kind.
    std::optional<std::uint64_t> object_id;
    SoundVec3 source_position;
    SoundVec3 source_velocity;
    double intensity = 1.0;
    std::int64_t play_at_ns = 0;
    std::int64_t tape_epoch_ns = 0;
    bool reversed = false;
    VoiceLineId voice_line = VoiceLineId::k_shazbot;
    VoicePlacement voice_placement = VoicePlacement::k_radio;
    /// \brief Read by k_voice_line only: the bank whose clip of voice_line plays. A value of
    ///   k_voice_bank_count or more plays nothing.
    std::uint8_t voice_bank = 0;
    /// \brief Read by k_voice_line only: the call's arguments (VoiceCall::direction, direction2,
    ///   time_step), which pick the word clips voiceCallClips appends.
    VoiceDirection voice_direction = VoiceDirection::k_none;
    VoiceDirection voice_direction2 = VoiceDirection::k_none;
    std::uint8_t voice_time_step = 0;
};

/// \brief Where the sound is heard from: world mm, velocity mm/s, horizontal facing (radians,
///   +x is 0), and the agent being listened through (ego or followed agent; nullopt for a free
///   camera).
struct ListenerPose {
    SoundVec3 position;
    SoundVec3 velocity;
    double facing_yaw = 0.0;
    std::optional<std::uint64_t> agent_id;
};

/// \brief A continuous, looping voice driven by agent or round state, not one-shot events.
/// \detail k_beam_hum: a beam's hum along the segment from `position` to `path_end`, at `level`.
enum class LoopKind : std::uint8_t {
    k_jet,
    k_attach,
    k_ski,
    k_overcharge,
    k_spin,
    k_flyby,
    k_beam_hum
};

/// \brief One continuous source that should sound now.
/// \detail `source_id`: the agent id for agent loops, the projectile id for k_flyby, the round's id
///   for k_beam_hum. `owner`: the round's owner for k_flyby and k_beam_hum, equal to `source_id`
///   otherwise. `weapon`: the chaingun for k_spin, the round's weapon for k_flyby and k_beam_hum,
///   k_none otherwise. `position` mm, `velocity` mm/s.
///   `carve_work` [0,1] for k_attach only. `spin_levels` for k_spin only: the sim's spin level per
///   barrel cluster in [0, 1] (chaingunSpinLevels; [1] is meaningful only when
///   spinRotorCount(weapon) == 2).
struct LoopSource {
    std::uint64_t source_id = 0;
    LoopKind kind = LoopKind::k_jet;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::uint64_t owner = 0;
    SoundVec3 position;
    SoundVec3 velocity;
    /// The jet thrust direction of the agent (unit, world frame) for k_jet; zero for every other
    /// kind. The exhaust points the opposite way.
    SoundVec3 thrust_dir;
    double carve_work = 0.0;
    std::array<double, 2> spin_levels{0.0, 0.0};
    /// The far end of the beam for k_beam_hum (`position` is its muzzle end), mm; zero for every
    /// other kind.
    SoundVec3 path_end;
    /// The beam's fade in [0, 1] for k_beam_hum (1 while it holds, falling to 0 as it fades);
    /// 1 for every other kind and ignored there.
    double level = 1.0;
};

/// \brief One agent's body pose of a producer iteration: world mm, mm/s.
struct SourcePose {
    std::uint64_t source_id = 0;
    SoundVec3 position;
    SoundVec3 velocity;
};

/// \brief One producer iteration's continuous state: the tape, the steady_clock ns the positions
///   were sampled at, and every loop source.
/// \detail `agents`: every agent's body pose of the iteration (the source a positional
///   k_voice_line follows), in world order.
struct SoundScene {
    TapeState tape;
    std::int64_t stamp_ns = 0;
    std::vector<LoopSource> loops;
    std::vector<SourcePose> agents;
};

/// \brief Mono PCM in [-1, 1] at `sample_rate` Hz.
struct PcmClip {
    int sample_rate = 0;
    std::vector<float> samples;
};

/// \brief Every voice clip of one bank, indexed by voiceLineClip / voiceWordClip; an empty
///   entry has none.
using VoiceSampleBank = std::array<std::optional<PcmClip>, k_voice_clip_count>;

/// \brief How many voice banks the mixer holds: one per faction a speaker is drawn as and gender,
///   numbered `factionIndex + 3 × gender` (`voiceBank`, session/voice_feed.hpp): 0 MERC, 1 CORE,
///   2 DEEP male; 3 MERC, 4 CORE, 5 DEEP female.
inline constexpr std::size_t k_voice_bank_count = 6;

/// \brief Every voice bank's clips, indexed [bank][voiceLineClip / voiceWordClip]; an empty entry
/// has none.
using VoiceBanks = std::array<VoiceSampleBank, k_voice_bank_count>;

}  // namespace unbound
