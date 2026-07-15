#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

namespace fpsz {

// The sound subsystem's event vocabulary. Sounds are "rendered" on their own
// thread (like visuals), triggered by game events. An event carries its
// ORIGIN: a locally-predicted event (your own action, felt instantly) vs a
// server-confirmed remote event -- the SAME underlying thing (e.g. you firing
// a disc) can play a crisp LOCAL blip when you predict it and a duller REMOTE
// confirmation when its authoritative result (the explosion) comes back.
enum class SoundKind : std::uint8_t {
    k_fire,       // a projectile was spawned
    k_explosion,  // a projectile detonated
};

enum class SoundOrigin : std::uint8_t {
    k_local,   // produced by local prediction / this machine's authoritative sim
    k_remote,  // confirmed by a server snapshot
};

struct SoundEvent {
    SoundKind kind = SoundKind::k_fire;
    SoundOrigin origin = SoundOrigin::k_local;
    // When the sound should START playing, as a steady_clock timestamp in ns
    // (the producer converts the event's sim tick to wall-clock; both threads
    // share the process-monotonic steady_clock). The sound thread plays it then
    // -- or as soon as possible if that moment is already past. Predicting an
    // event a few ticks ahead (the look-ahead) lets its sound be queued to fire
    // exactly on time rather than late. 0 (default) means "as soon as possible".
    std::int64_t play_at_ns = 0;
};

// The synthesized tone for a sound -- a PURE mapping (no audio device), so the
// kind/origin -> sound decision is unit-testable. Local and remote variants of
// a kind deliberately differ. Rendered to PCM by the sound thread.
struct ToneSpec {
    double freq_hz = 440.0;
    int duration_ms = 50;
    double amplitude = 0.2;
};
ToneSpec synthesize(SoundEvent event);

// Thread-safe producer->sound-thread hand-off: the audio analogue of
// SnapshotBuffer, but a QUEUE (every event must play, not latest-wins). The
// producers (sim/session threads) push; the sound thread drains.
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

// Schedules rendered tones onto a timeline and MIXES overlapping ones into one
// PCM stream -- so a hit and its remote confirmation can sound at once (the old
// path concatenated tones into a single SDL stream, serializing them and
// dropping bursts). PURE: no SDL and no clock of its own -- the caller supplies
// the steady_clock `now_ns` and pulls fixed-size chunks -- so it is
// unit-testable. Tones arrive pre-rendered to float PCM (the caller's
// renderTone); the mixer only places and sums them. Not thread-safe: owned by
// the single sound thread.
class SoundMixer {
   public:
    explicit SoundMixer(int sample_rate) : m_sample_rate(sample_rate) {}

    // Begin `pcm` at wall-clock `play_at_ns` (steady_clock ns). A time already
    // behind the play cursor starts at the cursor (from the tone's first sample,
    // not mid-tone), i.e. as soon as possible.
    void schedule(std::int64_t play_at_ns, std::vector<float> pcm) {
        m_pending.push_back(Scheduled{play_at_ns, std::move(pcm)});
    }

    // Render the next `samples` mono frames as mixed, clipped float PCM,
    // advancing the play cursor. `now_ns` initializes the cursor on the first
    // call and resyncs it forward after an underrun (real time overran what was
    // produced), so playback can't drift arbitrarily behind wall-clock.
    std::vector<float> renderChunk(std::int64_t now_ns, int samples);

    std::int64_t cursorNs() const { return m_cursor_ns; }
    std::size_t pendingCount() const { return m_pending.size(); }

   private:
    struct Scheduled {
        std::int64_t play_at_ns = 0;
        std::vector<float> pcm;
        bool anchored = false;  // play_at fixed relative to the cursor once (see renderChunk)
    };
    int m_sample_rate;
    std::int64_t m_cursor_ns = 0;
    bool m_started = false;
    std::vector<Scheduled> m_pending;
};

}  // namespace fpsz
