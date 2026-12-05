/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/step_timing_scopes.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "unbound/profile/thread_profile.hpp"

namespace unbound::app {
namespace {

WorldStepTiming knownTiming() {
    WorldStepTiming t;
    t.started_ns = 1000;
    t.solids_ns = 1;
    t.agents_ns = 2;
    t.projectiles_ns = 3;
    t.collisions_ns = 4;
    t.tethers_mines_ns = 5;
    t.explosions_ns = 6;
    t.deployables_ns = 7;
    t.flags_ns = 8;
    t.finish_ns = 9;
    t.total_ns = 45;
    return t;
}

class StepTimingScopesTest : public ::testing::Test {
   protected:
    void SetUp() override { m_previous = profile::install(nullptr); }
    void TearDown() override { profile::install(m_previous); }

    profile::ThreadProfile m_profile{profile::ThreadProfileSettings{"sim", {}, 0, {}}};

   private:
    profile::ThreadProfile* m_previous = nullptr;
};

TEST_F(StepTimingScopesTest, NinePhasesBackToBackUnderTheOpenScope) {
    profile::install(&m_profile);
    m_profile.beginFrame(0);
    profile::ScopeToken const parent = m_profile.open("parent", 500);
    recordStepTiming(knownTiming());
    m_profile.close(parent, 2000);
    m_profile.endFrame(3000);

    std::vector<profile::ScopeEvent> const s = m_profile.capture().frames.at(0).scopes;
    ASSERT_EQ(s.size(), 10u);
    std::array<std::int64_t, 9> const durations = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    std::int64_t start = 1000;
    for (std::size_t i = 0; i < 9; ++i) {
        profile::ScopeEvent const& e = s[i + 1];
        EXPECT_EQ(e.name, k_step_phase_scope_names[i]);
        EXPECT_EQ(e.depth, s[0].depth + 1);
        EXPECT_EQ(e.start_ns, start);
        EXPECT_EQ(e.duration_ns, durations[i]);
        start += durations[i];
    }
}

TEST_F(StepTimingScopesTest, NoFrameRecordsNothing) {
    profile::install(&m_profile);
    recordStepTiming(knownTiming());
    m_profile.beginFrame(0);
    m_profile.endFrame(10);
    EXPECT_TRUE(m_profile.capture().frames.at(0).scopes.empty());
}

TEST_F(StepTimingScopesTest, NoProfileDoesNotCrash) {
    recordStepTiming(knownTiming());
    EXPECT_EQ(profile::current(), nullptr);
}

}  // namespace
}  // namespace unbound::app
