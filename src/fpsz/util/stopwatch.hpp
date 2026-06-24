#pragma once

#include <chrono>
#include <cstdint>

namespace fpsz {

// A simple wall-clock stopwatch: start() (also done by the constructor)
// marks the beginning, elapsedMicros() reads time since then without
// stopping anything. Not thread-safe -- each thread doing its own
// timing should own its own instance.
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
