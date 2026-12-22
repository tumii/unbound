/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The sound thread with a listener's knowledge, on SDL's dummy audio device and heard through the
// tap. A sound pushed just before a later "bell" was drained no later than the bell, so once the
// bell rings, the tap up to it shows whether the sound was dropped.
#include "src/unbound/audio/sound_player.hpp"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stop_token>
#include <thread>
#include <utility>

#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_tap.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_listener = 1;
constexpr std::uint64_t k_enemy = 4;
constexpr std::int64_t k_bell_delay_ns = 300'000'000;
constexpr std::chrono::seconds k_deadline{20};

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

SoundEvent enemyShot() {
    SoundEvent e;
    e.kind = SoundKind::k_fire;
    e.origin = SoundOrigin::k_remote;
    e.weapon = weapon::WeaponType::k_disc_launcher_m;
    e.source_id = k_enemy;
    e.object_id = (k_enemy << 32) | 1;
    e.source_position = SoundVec3{3'000.0, 0.0, 0.0};
    return e;
}

SoundKnowledge ownSideOnly() {
    SoundKnowledge k;
    k.active = true;
    k.agents = {k_listener};
    return k;
}

SoundScene enemyJetScene(std::int64_t stamp_ns) {
    SoundScene scene;
    scene.stamp_ns = stamp_ns;
    LoopSource jet;
    jet.source_id = k_enemy;
    jet.owner = k_enemy;
    jet.kind = LoopKind::k_jet;
    jet.position = SoundVec3{3'000.0, 0.0, 0.0};
    jet.thrust_dir = SoundVec3{0.0, 0.0, 1.0};
    scene.loops = {jet};
    return scene;
}

bool audible(SoundTapChunk const& chunk) {
    return std::ranges::any_of(chunk.samples, [](float s) { return std::abs(s) > 1e-5F; });
}

class SoundPlayerKnowledgeTest : public ::testing::Test {
   protected:
    void SetUp() override {
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
        m_volume.publish(1.0F);
        ListenerPose pose;
        pose.agent_id = k_listener;
        m_listener.publish(pose);
        m_tap.setEnabled(true);
    }
    void start(SnapshotBuffer<SoundKnowledge>* list) {
        m_thread = std::jthread([this, list](std::stop_token stop) {
            runSoundThread(std::move(stop), &m_queue, &m_listener, &m_scenes, &m_volume, &m_kind_volumes,
                           m_banks.get(), &m_tap, list);
        });
    }
    // The first chunk for which `wanted` holds, by render time; -1 at the deadline.
    template <typename Pred>
    std::int64_t waitFor(Pred wanted) {
        auto const until = std::chrono::steady_clock::now() + k_deadline;
        while (std::chrono::steady_clock::now() < until) {
            std::int64_t found = -1;
            for (SoundTapChunk const& chunk : m_tap.drain()) {
                if (found < 0 && wanted(chunk)) found = chunk.render_ns;
            }
            if (found >= 0) return found;
            if (m_session_runs) m_scenes.publish(enemyJetScene(nowNs()));
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return -1;
    }
    // Rings a feedback cue a while from now and expects nothing to sound before it.
    void expectSilenceUntilABell() {
        SoundEvent bell;
        bell.kind = SoundKind::k_hit_confirmed;
        bell.play_at_ns = nowNs() + k_bell_delay_ns;
        m_queue.push(bell);
        std::int64_t const first = waitFor(audible);
        ASSERT_GE(first, 0) << "the bell is feedback, so it is heard";
        EXPECT_GE(first + 2 * k_sound_chunk_ns, bell.play_at_ns) << "a sound before the bell";
    }
    void waitForQuiet() {
        int quiet = 0;
        ASSERT_GE(waitFor([&quiet](SoundTapChunk const& chunk) {
                      quiet = audible(chunk) ? 0 : quiet + 1;
                      return quiet >= 30;
                  }),
                  0)
            << "a sound goes on";
    }

    // While set, waiting publishes the enemy's jet scene anew, as a session does every iteration (a
    // loop's end is measured on the scenes' stamps).
    bool m_session_runs = false;
    SoundQueue m_queue;
    SnapshotBuffer<ListenerPose> m_listener;
    SoundSceneQueue m_scenes;
    SnapshotBuffer<float> m_volume;
    SnapshotBuffer<SoundKindVolumes> m_kind_volumes;
    std::unique_ptr<VoiceBanks> m_banks = std::make_unique<VoiceBanks>();
    SoundTap m_tap;
    SnapshotBuffer<SoundKnowledge> m_knowledge;
    std::jthread m_thread;  // last: stopped and joined before what it reads goes
};

TEST_F(SoundPlayerKnowledgeTest, WithoutAListAnEnemysShotIsHeard) {
    start(nullptr);
    m_queue.push(enemyShot());
    EXPECT_GE(waitFor(audible), 0);
}

TEST_F(SoundPlayerKnowledgeTest, WithAListThatIsNotActiveAnEnemysShotIsHeard) {
    start(&m_knowledge);
    m_queue.push(enemyShot());
    EXPECT_GE(waitFor(audible), 0);
}

TEST_F(SoundPlayerKnowledgeTest, AnUnknownEnemysShotIsDroppedForGood) {
    m_knowledge.publish(ownSideOnly());
    start(&m_knowledge);
    m_queue.push(enemyShot());
    expectSilenceUntilABell();
    waitForQuiet();
    // Judged once: the shot does not come back with the end of the watching.
    m_knowledge.publish(SoundKnowledge{});
    expectSilenceUntilABell();
}

TEST_F(SoundPlayerKnowledgeTest, AnUnknownEnemysJetIsHeardOnlyWhileTheListIsNotActive) {
    m_knowledge.publish(ownSideOnly());
    m_scenes.publish(enemyJetScene(nowNs()));
    start(&m_knowledge);
    expectSilenceUntilABell();
    waitForQuiet();

    m_knowledge.publish(SoundKnowledge{});
    ASSERT_GE(waitFor(audible), 0) << "heard from the scene published before the list changed";
    m_session_runs = true;
    m_knowledge.publish(ownSideOnly());
    waitForQuiet();
}

}  // namespace
}  // namespace unbound
