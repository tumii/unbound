#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {

/// \brief The sound subsystem's event vocabulary, rendered on the sound thread.
enum class SoundKind : std::uint8_t {
    k_fire,         // a projectile was spawned
    k_explosion,    // a projectile detonated
    k_melee_swing,  // a melee attack was committed
    k_mine_armed,   // a mine's arm timer just reached 0 (PLAN-mine-behaviour)
    k_mine_alert,   // an agent just entered an armed mine's capture radius
};

/// \brief An event's local-vs-remote origin: the same action plays a crisp local variant and a
///   duller remote confirmation (see synthesize()).
enum class SoundOrigin : std::uint8_t {
    k_local,   // produced by local prediction / this machine's authoritative sim
    k_remote,  // confirmed by a server snapshot
};

/// \brief A world point in raw millimetres.
/// \detail The audio layer is untyped (like render): the typed sim vectors cross into it as plain
///   doubles at the producer bridge, so nothing here pulls in mp-units.
struct SoundVec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief The smallest replay playback rate magnitude a sound honours (tape-like playback,
///   PLAN-replay-playback): a slower rate plays as if it were this one.
inline constexpr double k_playback_rate_min = 0.25;
/// \brief The largest replay playback rate magnitude a sound honours (tape-like playback,
///   PLAN-replay-playback): a faster rate plays as if it were this one.
inline constexpr double k_playback_rate_max = 4.0;

/// \brief One sound to play: what/why (kind/origin/projectile_kind), where, and when.
struct SoundEvent {
    SoundKind kind = SoundKind::k_fire;
    SoundOrigin origin = SoundOrigin::k_local;
    /// The weapon that fired the round or detonated -- selects the fire timbre
    ///   (by its projectile) and, via its own `weapon::Explosion`, scales the explosion's oomph.
    ///   Meaningless for k_melee_swing and k_mine_armed/k_mine_alert (fixed tones,
    ///   PLAN-mine-behaviour): producers pass k_none there.
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    SoundVec3 source_position;  // where it happened, world mm -- for spatialization
    /// When the sound should start, as steady_clock ns (producers convert the sim tick to
    ///   wall-clock). A past time -- or 0 -- plays as soon as possible; events predicted a few
    ///   ticks ahead thus fire exactly on time, not late.
    std::int64_t play_at_ns = 0;
    /// Replay playback speed (speed percent / 100); 1.0 for live play. Its magnitude scales pitch
    ///   and duration (clamped to [k_playback_rate_min, k_playback_rate_max], see retimeTone); a
    ///   negative value plays the tone reversed. Never 0.
    double playback_rate = 1.0;
};

/// \brief The synthesized tone for a sound: a sine at `freq_hz` plus an octave-down partial
///   (`sub_amplitude`, for body/"bass") and broadband `noise_amount` (for an explosion's
///   crack/rumble), under an `attack_ms` fade-in + linear decay across `duration_ms`.
struct ToneSpec {
    double freq_hz = 440.0;
    int duration_ms = 50;
    double amplitude = 0.2;
    int attack_ms = 3;
    double sub_amplitude = 0.0;  // an octave below freq_hz
    double noise_amount = 0.0;   // [0,1] broadband noise mixed in
};

/// \brief Maps a sound event to the ToneSpec that synthesizes it.
/// \detail Dispatches on `event.kind` to the per-projectile fire timbre, the melee whoosh, the
///   blast-scaled explosion tone, or (PLAN-mine-behaviour, `event.weapon` ignored for
///   both) one of the mine's own fixed beeps: `k_mine_armed` a single 880 Hz/60 ms/0.25-amplitude
///   tone, `k_mine_alert` the same tone a musical fifth higher (1320 Hz) -- the caller (the
///   producer, `app::MineSoundEdges`'s consumer) is what turns one `k_mine_alert` cue into the
///   double beep, by pushing two `k_mine_alert` events 120 ms apart, not this function. A
///   `SoundOrigin::k_remote` event then has its frequency, amplitude, and sub_amplitude scaled
///   down for a duller confirmation. Pure (no audio device), so the kind/projectile -> sound
///   decision is unit-testable.
ToneSpec synthesize(SoundEvent event);

/// \brief Renders a ToneSpec to mono float PCM at `sample_rate`: the partials + noise under the
///   attack/decay envelope.
/// \detail Pure (deterministic noise), so it is unit-testable and shared by the one-shot sound
///   thread. The mono tone is placed into stereo separately (see SoundMixer / StereoGain).
std::vector<float> renderTone(ToneSpec const& tone, int sample_rate);

/// \brief `pcm` played at `rate`, like a tape: with r = clamp(|rate|, k_playback_rate_min,
///   k_playback_rate_max), `round(pcm.size() / r)` samples, sample i the linear interpolation of
///   `pcm` at position i*r (the last sample of `pcm` repeats past its end); the whole result
///   reversed when rate < 0. Empty in, empty out. Pure.
/// \detail Rate 1 returns `pcm` unchanged; rate 2 returns every second sample (pcm[2i]); rate -1
///   returns `pcm` reversed. The sound thread applies it to every event whose `playback_rate` is
///   not 1.0.
/// \pre rate != 0.
[[nodiscard]] std::vector<float> retimeTone(std::vector<float> const& pcm, double rate);

/// \brief The listener (the local ego): world position + horizontal facing yaw (radians, +x is
///   0), published each frame by the app and read by the sound thread. Drives spatialize().
struct ListenerPose {
    SoundVec3 position;
    double facing_yaw = 0.0;
};

/// \brief A placed sound: distance attenuation `gain` in [0,1] and stereo `pan` in [-1 (hard
///   left), +1 (hard right)]. The pure output of spatialize().
struct Spatialization {
    double gain = 1.0;
    double pan = 0.0;
};

/// \brief Per-channel linear gains a scheduled/looping voice is rendered with. Default {1,1} is
///   centered and unattenuated -- a local "you" sound.
struct StereoGain {
    float left = 1.0F;
    float right = 1.0F;
};

/// \brief Distance attenuation + stereo pan of `source` heard from `listener`.
/// \detail Gain is an inverse-distance curve with a near-clamp (full inside k_sound_near_mm) and
///   a linear taper to exactly 0 at k_sound_max_mm (nothing pops at the cutoff); pan is the
///   source bearing projected onto the listener's right vector. Pure and total (any input,
///   including a source coincident with the listener, is handled without a precondition).
Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source);

/// \brief Equal-power pan law: maps a Spatialization to per-channel gains so total power is
///   constant across the pan sweep (center = 0.707 each, hard sides = one channel silent). Pure;
///   `placement.pan` outside [-1, 1] is clamped.
StereoGain stereoGainFrom(Spatialization placement);

/// \brief A continuous, looping voice driven by agent state (jet thruster / attach hum), not
///   one-shot events -- lives beside the scheduled PCM in the sound thread's mix.
enum class LoopKind : std::uint8_t {
    k_jet,     // bassy thruster (low fundamental + noise)
    k_attach,  // low steady hum
};

/// \brief One loop that should currently sound: which agent, which kind, and where.
/// \detail The producer republishes the whole active set each frame (see LoopQueue).
struct LoopSource {
    std::uint64_t agent_id = 0;
    LoopKind kind = LoopKind::k_jet;
    SoundVec3 position;
    /// The normalized [0,1] rate at which an attach ride is dissipating energy (turning hard /
    ///   biting a wall); it lifts the hum pitch (see loopPitchScale). 0 for a straight glide and
    ///   for jet loops.
    double carve_work = 0.0;
    /// Replay playback speed (speed percent / 100); 1.0 for live play. The voice's pitch is
    ///   multiplied by clamp(|rate|, k_playback_rate_min, k_playback_rate_max)
    ///   (LoopVoice::setRate).
    double rate = 1.0;
};

/// \brief Maps a normalized carve-work rate to a loop pitch multiplier: 1.0 at rest (base hum)
///   rising to 1 + a small musical range at full work, clamped -- a "bit up", not a siren. Pure
///   and total (any input, including outside [0,1], is clamped).
double loopPitchScale(double carve_work);

/// \brief Latest-wins replace-set of the loops that should be sounding right now.
/// \detail The producer publishes the whole set each frame; the sound thread diffs it against its
///   live voices to start (attack) / stop (release) with cross-fades. Not a queue -- only the
///   current set matters. Thread-safe.
class LoopQueue {
   public:
    void publish(std::vector<LoopSource> loops) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_loops = std::move(loops);
    }
    std::vector<LoopSource> read() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_loops;
    }

   private:
    mutable std::mutex m_mutex;
    std::vector<LoopSource> m_loops;
};

/// \brief A sustained looping voice: a continuous oscillator under an attack/release amplitude
///   envelope, so it fades in on start and out on stop with no click.
/// \detail Its {left,right} gain tracks the moving source each chunk, smoothed per sample to
///   avoid zipper noise. Pure (deterministic noise, no device), so the envelope + pan-follow are
///   unit-testable; the sound thread advances it chunk by chunk and mixes its interleaved output.
class LoopVoice {
   public:
    LoopVoice(LoopKind kind, int sample_rate);

    /// Tracks the source's current placement. Called per chunk.
    void setPlacement(StereoGain gain) { m_target = gain; }
    /// Tracks the source's carve-work this chunk -> target hum pitch.
    void setCarveWork(double carve_work) { m_carve_pitch = loopPitchScale(carve_work); }
    /// \brief Tracks the source's playback rate this chunk: the target pitch (carve-work pitch)
    ///   is multiplied by clamp(|rate|, k_playback_rate_min, k_playback_rate_max); 1.0 restores
    ///   the live pitch. Rate 0 counts as k_playback_rate_min.
    void setRate(double rate);
    /// \brief (Re)sustains the voice at full level.
    /// \detail Called every frame the loop is wanted, so a voice mid-fade from a one-frame flag
    ///   drop is revived rather than dying + being recreated (which reset phase -> a click). This
    ///   is the fix for the attach hum's "taktaktak" retrigger.
    void attack() { m_releasing = false; }
    /// Begins the fade-out. Idempotent.
    void release() { m_releasing = true; }
    bool releasing() const { return m_releasing; }
    /// True once released AND faded to silence: safe to drop.
    bool finished() const { return m_releasing && m_level <= 0.0; }

    /// Mixes `samples` interleaved L/R frames into `out` (which must be 2*samples long),
    ///   advancing phase, envelope, and the smoothed gain.
    void render(std::vector<float>* out, int samples);

   private:
    LoopKind m_kind;
    int m_sample_rate;
    double m_phase = 0.0;
    double m_level = 0.0;  // envelope, [0,1]
    bool m_releasing = false;
    double m_carve_pitch = 1.0;
    double m_rate_pitch = 1.0;
    double m_pitch = 1.0;
    StereoGain m_target{};                      // requested placement
    StereoGain m_smoothed{0.0F, 0.0F};          // ramped toward m_target
    std::uint32_t m_noise_state = 0x9E3779B9u;  // deterministic LCG for the jet noise
};

/// \brief Thread-safe producer->sound-thread hand-off. A queue, not latest-wins: every event must
///   play. Producers push; the sound thread drains.
class SoundQueue {
   public:
    void push(SoundEvent event) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_events.push_back(event);
    }
    std::vector<SoundEvent> drain() {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<SoundEvent> out;
        out.swap(m_events);
        return out;
    }

   private:
    std::mutex m_mutex;
    std::vector<SoundEvent> m_events;
};

/// \brief Schedules pre-rendered float-PCM tones onto a timeline and mixes overlapping ones into
///   one STEREO stream, so simultaneous sounds play together instead of serializing.
/// \detail Each tone carries a {left,right} gain (its spatial placement); mono PCM in, interleaved
///   L/R out. Pure -- no SDL, no clock of its own (the caller supplies `now_ns` and pulls
///   fixed-size chunks) -- so it is unit-testable. Not thread-safe: owned by the single sound
///   thread.
class SoundMixer {
   public:
    explicit SoundMixer(int sample_rate) : m_sample_rate(sample_rate) {}

    /// \brief Begins `pcm` at wall-clock `play_at_ns` (steady_clock ns), placed with `gain`.
    /// \detail A time already behind the play cursor starts at the cursor (from the tone's first
    ///   sample, not mid-tone), i.e. as soon as possible.
    void schedule(std::int64_t play_at_ns, std::vector<float> pcm, StereoGain gain = {}) {
        m_pending.push_back(Scheduled{play_at_ns, std::move(pcm), gain, false});
    }

    /// \brief Renders the next `samples` frames as mixed, clipped, INTERLEAVED L/R float PCM (the
    ///   returned vector has 2*samples entries), advancing the play cursor.
    /// \detail `now_ns` initializes the cursor on the first call and resyncs it forward after an
    ///   underrun (real time overran what was produced), so playback can't drift arbitrarily
    ///   behind wall-clock.
    std::vector<float> renderChunk(std::int64_t now_ns, int samples);

    std::int64_t cursorNs() const { return m_cursor_ns; }
    std::size_t pendingCount() const { return m_pending.size(); }

   private:
    struct Scheduled {
        std::int64_t play_at_ns = 0;
        std::vector<float> pcm;
        StereoGain gain{};
        bool anchored = false;  // play_at fixed relative to the cursor once (see renderChunk)
    };
    int m_sample_rate;
    std::int64_t m_cursor_ns = 0;
    bool m_started = false;
    std::vector<Scheduled> m_pending;
};

}  // namespace unbound
