#pragma once

#include <memory>
#include <mutex>
#include <utility>

namespace fpsz {

// Mutex-protected single-slot "latest wins" snapshot. Writers overwrite
// the slot; readers always get the most recently published value. This
// is the right semantic for both continuous (held-key) input state and
// physics state that a render loop just wants "as of now" — neither side
// needs a backlog of historical values.
//
// Internally the slot is an immutable shared_ptr, so the critical section
// is only ever a pointer swap/copy: publish() builds the new value outside
// the lock, and readShared() hands out the snapshot without copying it —
// the old "deep-copy whole vectors under the lock, on both sides, at
// 100-240 Hz" cost is gone. A reader's snapshot stays valid (and unchanged)
// however many publishes happen after it.
template <typename T>
class SnapshotBuffer {
   public:
    void publish(T value) {
        auto next = std::make_shared<T const>(std::move(value));  // built outside the lock
        std::lock_guard<std::mutex> lock(m_mutex);
        m_value = std::move(next);
    }

    // Owned-copy read — for small Ts (input state, one PlayerState) where a
    // copy is cheaper than carrying the shared_ptr around.
    T read() const { return *readShared(); }

    // Zero-copy read: O(1) pointer copy under the lock. Prefer this for the
    // vector-valued buffers (bots/projectiles/explosions).
    std::shared_ptr<T const> readShared() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_value;
    }

   private:
    mutable std::mutex m_mutex;
    // Never null: starts as a default-constructed T, same "read() always
    // returns something" contract as the original single-slot design.
    std::shared_ptr<T const> m_value = std::make_shared<T const>();
};

}  // namespace fpsz
