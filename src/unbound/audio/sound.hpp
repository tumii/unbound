#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

#include "src/unbound/physics/projectile_kind.hpp"

namespace unbound {

// The sound subsystem's event vocabulary, rendered on the sound thread. An
// event's origin distinguishes locally-predicted from server-confirmed: the
// same action plays a crisp local variant and a duller remote confirmation.
enum class SoundKind : std::uint8_t {
    k_fire,         // a projectile was spawned
    k_explosion,    // a projectile detonated
    k_melee_swing,  // a melee attack was committed
};

enum class SoundOrigin : std::uint8_t {
    k_local,   // produced by local prediction / this machine's authoritative sim
    k_remote,  // confirmed by a server snapshot
};

// A world point in raw millimetres. The audio layer is untyped (like render):
// the typed sim vectors cross into it as plain doubles at the producer bridge,
// so nothing here pulls in mp-units.
struct SoundVec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct SoundEvent {
    SoundKind kind = SoundKind::k_fire;
    SoundOrigin origin = SoundOrigin::k_local;
    // The firing/detonating projectile's kind -- selects the fire timbre and
    // (via the sim's own blast figure) scales the explosion's oomph. Meaningless for
    // k_melee_swing (a swing carries no projectile): synthesize()'s melee branch never reads it,
    // so producers pass k_test_ball there as inert filler, not a claim about what swung.
    ProjectileKind projectile_kind = ProjectileKind::k_test_ball;
    SoundVec3 source_position;  // where it happened, world mm -- for spatialization
    // When the sound should start, as steady_clock ns (producers convert the
    // sim tick to wall-clock). A past time -- or 0 -- plays as soon as possible;
    // events predicted a few ticks ahead thus fire exactly on time, not late.
    std::int64_t play_at_ns = 0;
};

// The synthesized tone for a sound -- a pure mapping (no audio device), so the
// kind/projectile -> sound decision is unit-testable. A sine at `freq_hz` plus
// an octave-down partial (`sub_amplitude`, for body/"bass") and broadband
// `noise_amount` (for an explosion's crack/rumble), under an `attack_ms`
// fade-in + linear decay across `duration_ms`.
struct ToneSpec {
    double freq_hz = 440.0;
    int duration_ms = 50;
    double amplitude = 0.2;
    int attack_ms = 3;
    double sub_amplitude = 0.0;  // an octave below freq_hz
    double noise_amount = 0.0;   // [0,1] broadband noise mixed in
};
ToneSpec synthesize(SoundEvent event);

// Renders a ToneSpec to mono float PCM at `sample_rate`: the partials + noise
// under the attack/decay envelope. Pure (deterministic noise), so it is
// unit-testable and shared by the one-shot sound thread. The mono tone is
// placed into stereo separately (see SoundMixer / StereoGain).
std::vector<float> renderTone(ToneSpec const& tone, int sample_rate);

// The listener (the local ego): world position + horizontal facing yaw
// (radians, +x is 0), published each frame by the app and read by the sound
// thread. Drives spatialize().
struct ListenerPose {
    SoundVec3 position;
    double facing_yaw = 0.0;
};

// A placed sound: distance attenuation `gain` in [0,1] and stereo `pan` in
// [-1 (hard left), +1 (hard right)]. The pure output of spatialize().
struct Spatialization {
    double gain = 1.0;
    double pan = 0.0;
};

// Per-channel linear gains a scheduled/looping voice is rendered with. Default
// {1,1} is centered and unattenuated -- a local "you" sound.
struct StereoGain {
    float left = 1.0F;
    float right = 1.0F;
};

// Distance attenuation + stereo pan of `source` heard from `listener`. Gain is
// an inverse-distance curve with a near-clamp (full inside k_sound_near_mm) and
// a linear taper to exactly 0 at k_sound_max_mm (nothing pops at the cutoff);
// pan is the source bearing projected onto the listener's right vector. Pure
// and unit-tested.
Spatialization spatialize(ListenerPose const& listener, SoundVec3 const& source);

// Equal-power pan law: maps a Spatialization to per-channel gains so total
// power is constant across the pan sweep (center = 0.707 each, hard sides = one
// channel silent). Pure.
StereoGain stereoGainFrom(Spatialization placement);

// A continuous, looping voice driven by agent state (jet thruster / attach
// hum), not one-shot events -- lives beside the scheduled PCM in the sound
// thread's mix.
enum class LoopKind : std::uint8_t {
    k_jet,     // bassy thruster (low fundamental + noise)
    k_attach,  // low steady hum
};

// One loop that should currently sound: which agent, which kind, and where.
// The producer republishes the whole active set each frame (see LoopQueue).
// `carve_work` is the normalized [0,1] rate at which an attach ride is
// dissipating energy (turning hard / biting a wall); it lifts the hum pitch
// (see loopPitchScale). 0 for a straight glide and for jet loops.
struct LoopSource {
    std::uint64_t agent_id = 0;
    LoopKind kind = LoopKind::k_jet;
    SoundVec3 position;
    double carve_work = 0.0;
};

// Maps a normalized carve-work rate to a loop pitch multiplier: 1.0 at rest
// (base hum) rising to 1 + a small musical range at full work, clamped -- a
// "bit up", not a siren. Pure.
double loopPitchScale(double carve_work);

// Latest-wins replace-set of the loops that should be sounding right now. The
// producer publishes the whole set each frame; the sound thread diffs it
// against its live voices to start (attack) / stop (release) with cross-fades.
// Not a queue -- only the current set matters. Thread-safe.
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

// A sustained looping voice: a continuous oscillator under an attack/release
// amplitude envelope, so it fades in on start and out on stop with no click.
// Its {left,right} gain tracks the moving source each chunk, smoothed per
// sample to avoid zipper noise. Pure (deterministic noise, no device), so the
// envelope + pan-follow are unit-testable; the sound thread advances it chunk
// by chunk and mixes its interleaved output.
class LoopVoice {
   public:
    LoopVoice(LoopKind kind, int sample_rate);

    // Track the source's current placement (called per chunk).
    void setPlacement(StereoGain gain) { m_target = gain; }
    // Track the source's carve-work this chunk -> target hum pitch.
    void setCarveWork(double carve_work) { m_pitch_target = loopPitchScale(carve_work); }
    // (Re)sustain: keep the voice alive at full level. Called every frame the
    // loop is wanted, so a voice mid-fade from a one-frame flag drop is revived
    // rather than dying + being recreated (which reset phase -> a click). This
    // is the fix for the attach hum's "taktaktak" retrigger.
    void attack() { m_releasing = false; }
    // Begin the fade-out. Idempotent.
    void release() { m_releasing = true; }
    bool releasing() const { return m_releasing; }
    // True once released AND faded to silence: safe to drop.
    bool finished() const { return m_releasing && m_level <= 0.0; }

    // Mix `samples` interleaved L/R frames into `out` (which must be 2*samples
    // long), advancing phase, envelope, and the smoothed gain.
    void render(std::vector<float>* out, int samples);

   private:
    LoopKind m_kind;
    int m_sample_rate;
    double m_phase = 0.0;
    double m_level = 0.0;  // envelope, [0,1]
    bool m_releasing = false;
    double m_pitch_target = 1.0;                // requested freq multiplier (carve-work driven)
    double m_pitch = 1.0;                       // ramped toward m_pitch_target (no zipper)
    StereoGain m_target{};                      // requested placement
    StereoGain m_smoothed{0.0F, 0.0F};          // ramped toward m_target
    std::uint32_t m_noise_state = 0x9E3779B9u;  // deterministic LCG for the jet noise
};

// Thread-safe producer->sound-thread hand-off. A queue, not latest-wins:
// every event must play. Producers push; the sound thread drains.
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

// Schedules pre-rendered float-PCM tones onto a timeline and mixes overlapping
// ones into one STEREO stream, so simultaneous sounds play together instead of
// serializing. Each tone carries a {left,right} gain (its spatial placement);
// mono PCM in, interleaved L/R out. Pure -- no SDL, no clock of its own (the
// caller supplies `now_ns` and pulls fixed-size chunks) -- so it is
// unit-testable. Not thread-safe: owned by the single sound thread.
class SoundMixer {
   public:
    explicit SoundMixer(int sample_rate) : m_sample_rate(sample_rate) {}

    // Begin `pcm` at wall-clock `play_at_ns` (steady_clock ns), placed with
    // `gain`. A time already behind the play cursor starts at the cursor (from
    // the tone's first sample, not mid-tone), i.e. as soon as possible.
    void schedule(std::int64_t play_at_ns, std::vector<float> pcm, StereoGain gain = {}) {
        m_pending.push_back(Scheduled{play_at_ns, std::move(pcm), gain, false});
    }

    // Render the next `samples` frames as mixed, clipped, INTERLEAVED L/R float
    // PCM (the returned vector has 2*samples entries), advancing the play
    // cursor. `now_ns` initializes the cursor on the first call and resyncs it
    // forward after an underrun (real time overran what was produced), so
    // playback can't drift arbitrarily behind wall-clock.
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
