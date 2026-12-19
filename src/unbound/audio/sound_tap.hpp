/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

namespace unbound {

/// \brief One mixed chunk as the device got it: interleaved stereo floats in [-1, 1] at
///   k_sound_sample_rate, `render_ns` the steady-clock time the mixer rendered it for.
struct SoundTapChunk {
    std::int64_t render_ns = 0;
    std::vector<float> samples;
};

/// \brief A thread-safe copy of the sound thread's output for a capture. Disabled at
///   construction. Every member may be called from any thread. While enabled the queue is
///   unbounded: nothing is dropped, so the caller must drain it.
class SoundTap {
   public:
    /// \brief Starts or stops copying; disabling keeps chunks already queued.
    void setEnabled(bool enabled);
    /// \brief Whether push currently copies.
    [[nodiscard]] bool enabled() const;
    /// \brief Appends a copy of `samples` with `render_ns` when enabled; a no-op otherwise, and
    ///   then lock-free.
    void push(std::int64_t render_ns, std::span<float const> samples);
    /// \brief Moves out every queued chunk, oldest first, leaving the queue empty.
    [[nodiscard]] std::vector<SoundTapChunk> drain();

   private:
    mutable std::mutex m_mutex;
    std::atomic<bool> m_enabled{false};
    std::vector<SoundTapChunk> m_chunks;
};

/// \brief One sound-thread chunk (441 frames at 44 100 Hz) in steady-clock ns.
inline constexpr std::int64_t k_sound_chunk_ns = 10'000'000;
/// \brief How far ahead of now a capturing sound thread renders.
inline constexpr std::int64_t k_capture_lead_ns = 20'000'000;
/// \brief How far the mixer cursor may trail now in a capture before rendering restarts at now.
inline constexpr std::int64_t k_capture_max_lag_ns = 250'000'000;

/// \brief The render times, oldest first, of the chunks a capturing sound thread renders in one
///   poll, given the mixer cursor `cursor_ns` (SoundMixer::cursorNs, 0 before the first render)
///   and the steady-clock `now_ns`. Pure.
/// \detail start = cursor_ns, or now_ns when cursor_ns < now_ns - k_capture_max_lag_ns (a cursor
///   exactly k_capture_max_lag_ns behind is kept; a never-started mixer, cursor 0, starts at
///   now_ns). The result is start + i * k_sound_chunk_ns for every i >= 0 with that time <
///   now_ns + k_capture_lead_ns, so consecutive times are exactly k_sound_chunk_ns apart; empty
///   when start >= now_ns + k_capture_lead_ns.
/// \pre now_ns >= k_capture_max_lag_ns.
[[nodiscard]] std::vector<std::int64_t> captureChunkTimes(std::int64_t cursor_ns,
                                                          std::int64_t now_ns);

}  // namespace unbound
