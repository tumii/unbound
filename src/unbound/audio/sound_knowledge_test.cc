/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_knowledge.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_known_agent = 3;
constexpr std::uint64_t k_unknown_agent = 4;
constexpr std::uint64_t k_known_round = (k_unknown_agent << 32) | 7;
constexpr std::uint64_t k_unknown_round = (k_unknown_agent << 32) | 8;
constexpr std::uint64_t k_known_deployable = 21;
constexpr std::uint64_t k_unknown_deployable = 22;
constexpr double k_radius_mm = 5'000.0;
constexpr SoundVec3 k_centre{10'000.0, 20'000.0, 30'000.0};
constexpr SoundVec3 k_far{900'000.0, 0.0, 0.0};

constexpr std::array k_object_kinds{SoundKind::k_fire, SoundKind::k_explosion, SoundKind::k_bounce,
                                    SoundKind::k_mine_armed, SoundKind::k_mine_alert};
constexpr std::array k_agent_kinds{SoundKind::k_melee_swing, SoundKind::k_buckler_block};
constexpr std::array k_always_kinds{
    SoundKind::k_hit_local,   SoundKind::k_hit_confirmed, SoundKind::k_hit_midair,
    SoundKind::k_hurt,        SoundKind::k_crash,         SoundKind::k_flag_grab,
    SoundKind::k_flag_drop,   SoundKind::k_flag_capture,  SoundKind::k_kill,
    SoundKind::k_hit_blocked, SoundKind::k_flag_alarm};
constexpr std::array k_agent_loops{LoopKind::k_jet, LoopKind::k_attach, LoopKind::k_ski,
                                   LoopKind::k_overcharge, LoopKind::k_spin};
constexpr std::array k_round_loops{LoopKind::k_flyby, LoopKind::k_beam_hum};

SoundKnowledge knowledge() {
    SoundKnowledge k;
    k.active = true;
    k.agents = {1, k_known_agent};
    k.objects = {5, k_known_round, deployableProjectileId(k_known_deployable, 0)};
    std::ranges::sort(k.objects);
    k.spheres = {SoundSphere{SoundVec3{-500'000.0, 0.0, 0.0}, k_radius_mm},
                 SoundSphere{k_centre, k_radius_mm}};
    return k;
}

SoundEvent event(SoundKind kind, std::optional<std::uint64_t> source,
                 std::optional<std::uint64_t> object = std::nullopt, SoundVec3 at = k_far) {
    SoundEvent e;
    e.kind = kind;
    e.source_id = source;
    e.object_id = object;
    e.source_position = at;
    return e;
}

LoopSource loop(LoopKind kind, std::uint64_t source, std::uint64_t owner, SoundVec3 at = k_far) {
    LoopSource l;
    l.kind = kind;
    l.source_id = source;
    l.owner = owner;
    l.position = at;
    return l;
}

// ---- soundAudible -----------------------------------------------------------------------

TEST(SoundAudibleTest, TheGroupsBelowCoverEverySoundKindOnce) {
    std::vector<SoundKind> covered{SoundKind::k_death, SoundKind::k_voice_line};
    covered.insert(covered.end(), k_object_kinds.begin(), k_object_kinds.end());
    covered.insert(covered.end(), k_agent_kinds.begin(), k_agent_kinds.end());
    covered.insert(covered.end(), k_always_kinds.begin(), k_always_kinds.end());
    std::ranges::sort(covered);
    std::vector<SoundKind> every;
    for (int k = 0; k <= static_cast<int>(SoundKind::k_flag_alarm); ++k) {
        every.push_back(static_cast<SoundKind>(k));
    }
    EXPECT_EQ(covered, every);
}

TEST(SoundAudibleTest, AListThatIsNotActiveLetsEveryKindThrough) {
    SoundKnowledge inactive = knowledge();
    inactive.active = false;
    for (int k = 0; k <= static_cast<int>(SoundKind::k_flag_alarm); ++k) {
        auto const kind = static_cast<SoundKind>(k);
        SoundEvent unknown = event(kind, k_unknown_agent, k_unknown_round);
        unknown.voice_placement = VoicePlacement::k_positional;
        EXPECT_TRUE(soundAudible(inactive, unknown)) << k;
        EXPECT_TRUE(soundAudible(SoundKnowledge{}, unknown)) << k;
    }
}

TEST(SoundAudibleTest, AnObjectSoundIsHeardFromAKnownAgentOnly) {
    for (SoundKind const kind : k_object_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, k_known_agent, k_unknown_round)));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, k_known_agent)));
        EXPECT_FALSE(soundAudible(knowledge(), event(kind, k_unknown_agent, k_unknown_round)));
        EXPECT_FALSE(soundAudible(knowledge(), event(kind, k_unknown_agent)));
    }
}

TEST(SoundAudibleTest, AnObjectSoundIsHeardFromAKnownRoundWhoeverFiredIt) {
    for (SoundKind const kind : k_object_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, k_unknown_agent, k_known_round)));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, std::nullopt, k_known_round)));
        EXPECT_FALSE(soundAudible(knowledge(), event(kind, std::nullopt, k_unknown_round)));
    }
}

TEST(SoundAudibleTest, AnObjectSoundWithNeitherIdIsHeardInASphereOnly) {
    for (SoundKind const kind : k_object_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_FALSE(soundAudible(knowledge(), event(kind, std::nullopt)));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, std::nullopt, std::nullopt, k_centre)));
    }
}

TEST(SoundAudibleTest, AnIdThatIsNotSetIsNotTheIdZero) {
    SoundKnowledge k = knowledge();
    k.agents = {0};
    k.objects = {0};
    EXPECT_FALSE(soundAudible(k, event(SoundKind::k_explosion, std::nullopt)));
    EXPECT_FALSE(soundAudible(k, event(SoundKind::k_melee_swing, std::nullopt)));
    EXPECT_TRUE(soundAudible(k, event(SoundKind::k_explosion, 0)));
    EXPECT_TRUE(soundAudible(k, event(SoundKind::k_explosion, std::nullopt, 0)));
}

TEST(SoundAudibleTest, ATurretsRoundIsHeardWhenItsTurretIsKnown) {
    for (SoundKind const kind : {SoundKind::k_fire, SoundKind::k_explosion, SoundKind::k_bounce}) {
        SCOPED_TRACE(static_cast<int>(kind));
        for (std::uint32_t const counter : {1U, 250U, 0xFFFF'FFFFU}) {
            EXPECT_TRUE(soundAudible(
                knowledge(),
                event(kind, k_unknown_agent, deployableProjectileId(k_known_deployable, counter))));
            EXPECT_FALSE(soundAudible(
                knowledge(), event(kind, k_unknown_agent,
                                   deployableProjectileId(k_unknown_deployable, counter))));
        }
    }
}

TEST(SoundAudibleTest, AnAgentsRoundIsNotKnownThroughItsIdsUpperHalf) {
    SoundKnowledge k = knowledge();
    k.objects = {k_unknown_agent << 32};
    EXPECT_FALSE(soundAudible(k, event(SoundKind::k_fire, k_unknown_agent, k_unknown_round)));
}

TEST(SoundAudibleTest, AMinesCuesAndBlastAreHeardWhenTheMineIsKnown) {
    for (SoundKind const kind :
         {SoundKind::k_mine_armed, SoundKind::k_mine_alert, SoundKind::k_explosion}) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(soundAudible(
            knowledge(), event(kind, std::nullopt, deployableProjectileId(k_known_deployable, 0))));
        EXPECT_FALSE(soundAudible(
            knowledge(),
            event(kind, std::nullopt, deployableProjectileId(k_unknown_deployable, 0))));
    }
}

TEST(SoundAudibleTest, TheSpheresEdgeDecidesForAnUnknownObject) {
    auto const at = [](double distance_mm) {
        return SoundVec3{k_centre.x, k_centre.y, k_centre.z + distance_mm};
    };
    for (SoundKind const kind : k_object_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        auto const heard = [&](double distance_mm) {
            return soundAudible(knowledge(),
                                event(kind, k_unknown_agent, k_unknown_round, at(distance_mm)));
        };
        EXPECT_TRUE(heard(k_radius_mm - 1.0));
        EXPECT_TRUE(heard(k_radius_mm));
        EXPECT_FALSE(heard(k_radius_mm + 1.0));
    }
}

TEST(SoundAudibleTest, ASwingOrABlockIsHeardFromAKnownAgentOnlyAlsoInsideASphere) {
    for (SoundKind const kind : k_agent_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, k_known_agent)));
        EXPECT_FALSE(soundAudible(knowledge(), event(kind, k_unknown_agent)));
        EXPECT_FALSE(soundAudible(knowledge(), event(kind, std::nullopt)));
        EXPECT_FALSE(
            soundAudible(knowledge(), event(kind, k_unknown_agent, std::nullopt, k_centre)));
    }
}

TEST(SoundAudibleTest, ADeathIsHeardOfAKnownVictimOrWithoutAPlace) {
    EXPECT_TRUE(soundAudible(knowledge(), event(SoundKind::k_death, k_known_agent)));
    EXPECT_TRUE(soundAudible(knowledge(), event(SoundKind::k_death, std::nullopt)));
    EXPECT_FALSE(soundAudible(knowledge(), event(SoundKind::k_death, k_unknown_agent)));
    EXPECT_FALSE(soundAudible(knowledge(),
                              event(SoundKind::k_death, k_unknown_agent, std::nullopt, k_centre)));
}

TEST(SoundAudibleTest, ARadioLineIsAlwaysHeardAPlacedOneFromAKnownSpeaker) {
    auto const line = [](std::optional<std::uint64_t> speaker, VoicePlacement placement) {
        SoundEvent e = event(SoundKind::k_voice_line, speaker);
        e.voice_placement = placement;
        return e;
    };
    for (std::optional<std::uint64_t> const speaker :
         {std::optional<std::uint64_t>{k_known_agent},
          std::optional<std::uint64_t>{k_unknown_agent}, std::optional<std::uint64_t>{}}) {
        EXPECT_TRUE(soundAudible(knowledge(), line(speaker, VoicePlacement::k_radio)));
    }
    EXPECT_TRUE(soundAudible(knowledge(), line(k_known_agent, VoicePlacement::k_positional)));
    EXPECT_FALSE(soundAudible(knowledge(), line(k_unknown_agent, VoicePlacement::k_positional)));
    EXPECT_FALSE(soundAudible(knowledge(), line(std::nullopt, VoicePlacement::k_positional)));
}

TEST(SoundAudibleTest, FeedbackAndFlagCuesAreAlwaysHeard) {
    for (SoundKind const kind : k_always_kinds) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, std::nullopt)));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, k_known_agent)));
        EXPECT_TRUE(soundAudible(knowledge(), event(kind, k_unknown_agent)));
    }
}

TEST(SoundAudibleTest, AnActiveListThatKnowsNothingStillLetsFeedbackThrough) {
    SoundKnowledge nothing;
    nothing.active = true;
    EXPECT_FALSE(soundAudible(nothing, event(SoundKind::k_fire, k_known_agent, k_known_round)));
    EXPECT_TRUE(soundAudible(nothing, event(SoundKind::k_hurt, std::nullopt)));
}

// ---- loopAudible ------------------------------------------------------------------------

TEST(LoopAudibleTest, AListThatIsNotActiveLetsEveryLoopThrough) {
    SoundKnowledge inactive = knowledge();
    inactive.active = false;
    for (LoopKind const kind : k_agent_loops) {
        EXPECT_TRUE(loopAudible(inactive, loop(kind, k_unknown_agent, k_unknown_agent)));
    }
    for (LoopKind const kind : k_round_loops) {
        EXPECT_TRUE(loopAudible(inactive, loop(kind, k_unknown_round, k_unknown_agent)));
    }
}

TEST(LoopAudibleTest, AnAgentsLoopIsHeardFromAKnownAgentOnlyAlsoInsideASphere) {
    for (LoopKind const kind : k_agent_loops) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(loopAudible(knowledge(), loop(kind, k_known_agent, k_known_agent)));
        EXPECT_FALSE(loopAudible(knowledge(), loop(kind, k_unknown_agent, k_unknown_agent)));
        EXPECT_FALSE(
            loopAudible(knowledge(), loop(kind, k_unknown_agent, k_unknown_agent, k_centre)));
    }
}

TEST(LoopAudibleTest, AFlybyOrABeamIsHeardThroughItsOwnerOrItsRound) {
    std::uint64_t const known_turrets = deployableProjectileId(k_known_deployable, 9);
    std::uint64_t const unknown_turrets = deployableProjectileId(k_unknown_deployable, 9);
    for (LoopKind const kind : k_round_loops) {
        SCOPED_TRACE(static_cast<int>(kind));
        EXPECT_TRUE(loopAudible(knowledge(), loop(kind, k_unknown_round, k_known_agent)));
        EXPECT_TRUE(loopAudible(knowledge(), loop(kind, k_known_round, k_unknown_agent)));
        EXPECT_TRUE(loopAudible(knowledge(), loop(kind, known_turrets, k_unknown_agent)));
        EXPECT_FALSE(loopAudible(knowledge(), loop(kind, k_unknown_round, k_unknown_agent)));
        EXPECT_FALSE(loopAudible(knowledge(), loop(kind, unknown_turrets, k_unknown_agent)));
        EXPECT_FALSE(
            loopAudible(knowledge(), loop(kind, k_unknown_round, k_unknown_agent, k_centre)))
            << "the spheres are not read";
    }
}

TEST(LoopAudibleTest, ARoundsIdIsNotReadAsAnAgents) {
    // A round whose id has the value of a known agent's id, and an agent with a known round's.
    EXPECT_FALSE(loopAudible(knowledge(), loop(LoopKind::k_flyby, k_known_agent, k_unknown_agent)));
    EXPECT_FALSE(loopAudible(knowledge(), loop(LoopKind::k_jet, k_known_round, k_known_round)));
}

// ---- audibleScene -----------------------------------------------------------------------

SoundScene mixedScene() {
    SoundScene scene;
    scene.tape = TapeState{.rate = 0.5, .epoch_ns = 77};
    scene.stamp_ns = 1234;
    scene.loops = {loop(LoopKind::k_ski, k_known_agent, k_known_agent),
                   loop(LoopKind::k_jet, k_unknown_agent, k_unknown_agent),
                   loop(LoopKind::k_flyby, k_known_round, k_unknown_agent),
                   loop(LoopKind::k_beam_hum, k_unknown_round, k_unknown_agent),
                   loop(LoopKind::k_jet, 1, 1)};
    scene.agents = {SourcePose{k_unknown_agent, k_far, {}},
                    SourcePose{k_known_agent, k_centre, {}}};
    return scene;
}

void expectTapeStampAndAgentsOf(SoundScene const& out, SoundScene const& in) {
    EXPECT_EQ(out.tape.rate, in.tape.rate);
    EXPECT_EQ(out.tape.epoch_ns, in.tape.epoch_ns);
    EXPECT_EQ(out.stamp_ns, in.stamp_ns);
    ASSERT_EQ(out.agents.size(), in.agents.size());
    for (std::size_t i = 0; i < in.agents.size(); ++i) {
        EXPECT_EQ(out.agents[i].source_id, in.agents[i].source_id);
        EXPECT_EQ(out.agents[i].position.x, in.agents[i].position.x);
    }
}

std::vector<std::pair<LoopKind, std::uint64_t>> kindsAndSources(SoundScene const& scene) {
    std::vector<std::pair<LoopKind, std::uint64_t>> out;
    for (LoopSource const& l : scene.loops) out.emplace_back(l.kind, l.source_id);
    return out;
}

TEST(AudibleSceneTest, KeepsTheAudibleLoopsInOrderAndEverythingElse) {
    SoundScene const in = mixedScene();
    SoundScene const out = audibleScene(knowledge(), in);
    EXPECT_EQ(kindsAndSources(out),
              (std::vector<std::pair<LoopKind, std::uint64_t>>{{LoopKind::k_ski, k_known_agent},
                                                               {LoopKind::k_flyby, k_known_round},
                                                               {LoopKind::k_jet, 1}}));
    expectTapeStampAndAgentsOf(out, in);
}

TEST(AudibleSceneTest, AListThatIsNotActiveKeepsTheWholeScene) {
    SoundScene const in = mixedScene();
    SoundScene const out = audibleScene(SoundKnowledge{}, in);
    EXPECT_EQ(kindsAndSources(out), kindsAndSources(in));
    expectTapeStampAndAgentsOf(out, in);
}

}  // namespace
}  // namespace unbound
