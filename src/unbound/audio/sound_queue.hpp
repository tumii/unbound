/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound {

/// \brief Thread-safe producer -> sound-thread FIFO of one-shots: every pushed event is returned by
///   exactly one later drain(), in push order.
class SoundQueue {
   public:
    /// \brief Appends `event`.
    void push(SoundEvent event) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_events.push_back(event);
    }
    /// \brief Every event pushed since the last drain, in push order; empties the queue.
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

/// \brief Thread-safe latest-wins SoundScene.
/// \detail read() returns the last published scene, a default SoundScene before the first publish.
class SoundSceneQueue {
   public:
    /// \brief Replaces the held scene with `scene`.
    void publish(SoundScene scene) {
        auto shared = std::make_shared<SoundScene const>(std::move(scene));
        std::lock_guard<std::mutex> lock(m_mutex);
        m_scene = std::move(shared);
    }
    /// \brief A copy of the last published scene.
    SoundScene read() const { return *readShared(); }
    /// \brief The last published scene, shared without copying; never null. Every publish makes a
    ///   new pointer, so an unchanged pointer means no publish since it was read.
    std::shared_ptr<SoundScene const> readShared() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_scene;
    }

   private:
    mutable std::mutex m_mutex;
    std::shared_ptr<SoundScene const> m_scene = std::make_shared<SoundScene const>();
};

}  // namespace unbound
