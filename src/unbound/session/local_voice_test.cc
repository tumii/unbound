/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_voice.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

// Local play's ego voice call: said -> chat line and sound, rate-limited -> the wait line only.
namespace unbound {
namespace {

constexpr std::int64_t k_now = 7'000'000'000;
constexpr std::int64_t k_epoch = 2'000'000'000;
constexpr std::uint64_t k_speaker = 3;
constexpr VoiceCall k_team_call{VoiceLineId::k_shazbot, VoiceAudience::k_team,
                                VoicePlacement::k_radio};

TEST(LocalVoiceOutcomeTest, ASaidCallPublishesItsChatLineWithTheCallAndPlaysItsLine) {
    std::vector<PlayerState> const agents{makeAgent(1'000.0, 2'000.0, k_speaker)};
    LocalVoiceOutcome const outcome =
        localVoiceOutcome(GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_said, 0},
                          k_speaker, k_team_call, agents, {}, {}, k_now, k_epoch);

    ASSERT_TRUE(outcome.chat_line.has_value());
    EXPECT_EQ(outcome.chat_line->from_agent, k_speaker);
    EXPECT_EQ(outcome.chat_line->scope, ChatScope::k_team);
    EXPECT_EQ(outcome.chat_line->text, ui::voiceChatText(k_team_call));
    ASSERT_TRUE(outcome.chat_call.has_value());
    EXPECT_EQ(*outcome.chat_call, k_team_call);
    ASSERT_TRUE(outcome.sound.has_value());
    EXPECT_EQ(outcome.sound->kind, SoundKind::k_voice_line);
    EXPECT_EQ(outcome.sound->voice_line, k_team_call.line);
    EXPECT_EQ(outcome.sound->source_id, k_speaker);
    EXPECT_EQ(outcome.sound->play_at_ns, k_now);
    EXPECT_EQ(outcome.sound->tape_epoch_ns, k_epoch);
}

TEST(LocalVoiceOutcomeTest, ARateLimitedCallGetsOnlyTheServerWaitLine) {
    std::int64_t const wait_ns = 1'500'000'000;
    LocalVoiceOutcome const outcome = localVoiceOutcome(
        GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_rate_limited, wait_ns},
        k_speaker, k_team_call, {}, {}, {}, k_now, k_epoch);

    ASSERT_TRUE(outcome.chat_line.has_value());
    EXPECT_EQ(outcome.chat_line->from_agent, k_server_chat_agent_id);
    EXPECT_EQ(outcome.chat_line->scope, ChatScope::k_all);
    EXPECT_EQ(outcome.chat_line->text, GameServer::voiceBlockedLine(wait_ns));
    EXPECT_FALSE(outcome.chat_call.has_value());
    EXPECT_FALSE(outcome.sound.has_value());
}

TEST(LocalVoiceOutcomeTest, ARefusedCallPublishesNothing) {
    LocalVoiceOutcome const outcome =
        localVoiceOutcome(GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_refused, 0},
                          k_speaker, k_team_call, {}, {}, {}, k_now, k_epoch);

    EXPECT_FALSE(outcome.chat_line.has_value());
    EXPECT_FALSE(outcome.chat_call.has_value());
    EXPECT_FALSE(outcome.sound.has_value());
}

TEST(LocalVoiceOutcomeTest, ASaidCallFromAnEgoOnTeamOnePlaysFromTheCoreBank) {
    PlayerScore ego;
    ego.agent_id = k_speaker;
    ego.team_id = 1;
    LocalVoiceOutcome const outcome =
        localVoiceOutcome(GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_said, 0},
                          k_speaker, k_team_call, {makeAgent(1'000.0, 2'000.0, k_speaker)}, {ego},
                          {AgentIdentity{.agent_id = k_speaker}}, k_now, k_epoch);
    ASSERT_TRUE(outcome.sound.has_value());
    EXPECT_EQ(outcome.sound->voice_bank, render::factionIndex(render::Faction::k_core));
}

TEST(LocalVoiceOutcomeTest, ARateLimitedOrRefusedCallFromARowedEgoStillPlaysNothing) {
    PlayerScore ego;
    ego.agent_id = k_speaker;
    ego.team_id = 1;
    for (GameServer::VoiceAdmission const admission :
         {GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_rate_limited, 1'000},
          GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_refused, 0}}) {
        EXPECT_FALSE(
            localVoiceOutcome(admission, k_speaker, k_team_call, {}, {ego}, {}, k_now, k_epoch)
                .sound.has_value());
    }
}

// An even id, so the bot rule alone would voice it male.
constexpr std::uint64_t k_female_ego = 4;

TEST(LocalVoiceOutcomeTest, ASaidCallFromAFemaleEgoPlaysFromTheFemaleBankOfHerTeam) {
    PlayerScore ego;
    ego.agent_id = k_female_ego;
    ego.team_id = 2;
    LocalVoiceOutcome const outcome = localVoiceOutcome(
        GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_said, 0}, k_female_ego,
        k_team_call, {makeAgent(1'000.0, 2'000.0, k_female_ego)}, {ego},
        {AgentIdentity{.agent_id = k_female_ego, .gender = Gender::k_female}}, k_now, k_epoch);
    ASSERT_TRUE(outcome.sound.has_value());
    EXPECT_EQ(outcome.sound->voice_bank, voiceBank(render::Faction::k_deep, Gender::k_female));
}

TEST(LocalVoiceOutcomeTest, ARateLimitedOrRefusedCallFromAFemaleEgoStillPlaysNothing) {
    std::vector<AgentIdentity> const roster{
        AgentIdentity{.agent_id = k_female_ego, .gender = Gender::k_female}};
    LocalVoiceOutcome const limited = localVoiceOutcome(
        GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_rate_limited, 1'000},
        k_female_ego, k_team_call, {}, {}, roster, k_now, k_epoch);
    EXPECT_FALSE(limited.sound.has_value());
    EXPECT_FALSE(limited.chat_call.has_value());
    ASSERT_TRUE(limited.chat_line.has_value());
    EXPECT_EQ(limited.chat_line->from_agent, k_server_chat_agent_id);
    LocalVoiceOutcome const refused =
        localVoiceOutcome(GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_refused, 0},
                          k_female_ego, k_team_call, {}, {}, roster, k_now, k_epoch);
    EXPECT_FALSE(refused.sound.has_value());
    EXPECT_FALSE(refused.chat_line.has_value());
    EXPECT_FALSE(refused.chat_call.has_value());
}

}  // namespace
}  // namespace unbound
