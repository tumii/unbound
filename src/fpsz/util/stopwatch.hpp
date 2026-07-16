#pragma once

#include <chrono>
#include <cstdint>

namespace fpsz {

// Wall-clock stopwatch; elapsedMicros() reads without resetting. Not
// thread-safe -- each thread doing its own timing should own its own
// instance.
class Stopwatch {
   public:
    Stopwatch() { start(); }

    void start() { m_start = std::chrono::steady_clock::now(); }

    std::int64_t elapsedMicros() const {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now() - m_start)
            .count();
    }

   private:
    std::chrono::steady_clock::time_point m_start;
};

}  // namespace fpsz
