#pragma once

#include <mutex>

namespace fpsz {

// Mutex-protected single-slot "latest wins" snapshot. Writers overwrite
// the slot; readers always get the most recently published value. This
// is the right semantic for both continuous (held-key) input state and
// physics state that a render loop just wants "as of now" — neither side
// needs a backlog of historical values.
template <typename T>
class SnapshotBuffer {
   public:
    void publish(T value) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_value = std::move(value);
    }

    T read() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_value;
    }

   private:
    mutable std::mutex m_mutex;
    T m_value{};
};

}  // namespace fpsz
