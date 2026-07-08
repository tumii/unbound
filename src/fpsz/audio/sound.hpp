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

}  // namespace fpsz
