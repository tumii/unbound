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

}  // namespace unbound
