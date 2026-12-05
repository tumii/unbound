/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/requests.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound::shell {
namespace {

TEST(IssueTest, FirstIssueOfAKindStampsIdOne) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, RespawnRequest{});
    ASSERT_TRUE(out.respawn.has_value());
    EXPECT_EQ(out.respawn->request_id, 1U);
}

TEST(IssueTest, EveryKindStartsAtOne) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, RespawnRequest{});
    issue(ids, out, TeamRequest{});
    issue(ids, out, SuicideRequest{});
    issue(ids, out, IdentityRequest{});
    issue(ids, out, ChatRequest{});
    issue(ids, out, ReplayRequest{});
    issue(ids, out, PlaybackCommand{});
    issue(ids, out, SpawnReleaseRequest{});
    issue(ids, out, KillCamRequest{});
    issue(ids, out, ConstraintRequest{});
    EXPECT_EQ(out.respawn->request_id, 1U);
    EXPECT_EQ(out.team->request_id, 1U);
    EXPECT_EQ(out.suicide->request_id, 1U);
    EXPECT_EQ(out.identity->request_id, 1U);
    EXPECT_EQ(out.chat->request_id, 1U);
    EXPECT_EQ(out.replay->request_id, 1U);
    EXPECT_EQ(out.playback->request_id, 1U);
    EXPECT_EQ(out.spawn_release->request_id, 1U);
    EXPECT_EQ(out.killcam->request_id, 1U);
    EXPECT_EQ(out.constraint->request_id, 1U);
}

TEST(IssueTest, IssueSetsOnlyItsOwnField) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, SuicideRequest{});
    EXPECT_TRUE(out.suicide.has_value());
    EXPECT_FALSE(out.respawn.has_value());
    EXPECT_FALSE(out.team.has_value());
    EXPECT_FALSE(out.identity.has_value());
    EXPECT_FALSE(out.chat.has_value());
    EXPECT_FALSE(out.replay.has_value());
    EXPECT_FALSE(out.playback.has_value());
    EXPECT_FALSE(out.spawn_release.has_value());
    EXPECT_FALSE(out.killcam.has_value());
    EXPECT_FALSE(out.constraint.has_value());
    EXPECT_FALSE(out.time_scale.has_value());
}

TEST(IssueTest, IdsAdvanceByOneAcrossFrames) {
    RequestState ids;
    for (std::uint64_t expected = 1; expected <= 3; ++expected) {
        ShellRequests frame;
        issue(ids, frame, ChatRequest{});
        ASSERT_TRUE(frame.chat.has_value());
        EXPECT_EQ(frame.chat->request_id, expected);
    }
}

TEST(IssueTest, SecondIssueInOneFrameReplacesFirstAndConsumesBothIds) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, TeamRequest{.team_id = 1});
    issue(ids, out, TeamRequest{.team_id = 2});
    ASSERT_TRUE(out.team.has_value());
    EXPECT_EQ(out.team->team_id, 2);
    EXPECT_EQ(out.team->request_id, 2U);

    ShellRequests next;
    issue(ids, next, TeamRequest{});
    EXPECT_EQ(next.team->request_id, 3U);
}

TEST(IssueTest, KindsDoNotShareCounters) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, KillCamRequest{});
    issue(ids, out, KillCamRequest{});
    issue(ids, out, KillCamRequest{});
    issue(ids, out, ReplayRequest{});
    EXPECT_EQ(out.killcam->request_id, 3U);
    EXPECT_EQ(out.replay->request_id, 1U);
    issue(ids, out, KillCamRequest{});
    EXPECT_EQ(out.killcam->request_id, 4U);
}

TEST(IssueTest, CallerSetIdIsOverwritten) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, ChatRequest{.request_id = 99, .text = "hi"});
    ASSERT_TRUE(out.chat.has_value());
    EXPECT_EQ(out.chat->request_id, 1U);
    EXPECT_EQ(out.chat->text, "hi");
}

TEST(IssueTest, PayloadIsCarriedUnchanged) {
    RequestState ids;
    ShellRequests out;
    issue(ids, out, ReplayRequest{.kind = ReplayRequestKind::k_save_ring});
    issue(ids, out, KillCamRequest{.kind = KillCamRequestKind::k_skip});
    EXPECT_EQ(out.replay->kind, ReplayRequestKind::k_save_ring);
    EXPECT_EQ(out.killcam->kind, KillCamRequestKind::k_skip);
}

TEST(IssueTest, VoiceStampsAdvancesAndTheLatestOfAFrameWins) {
    RequestState ids;
    ShellRequests first;
    issue(ids, first, VoiceRequest{});
    ASSERT_TRUE(first.voice.has_value());
    EXPECT_EQ(first.voice->request_id, 1U);
    EXPECT_EQ(ids.next_voice, 2U);

    ShellRequests out;
    VoiceCall const nearby{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                           VoicePlacement::k_positional};
    issue(ids, out, VoiceRequest{});
    issue(ids, out, VoiceRequest{.call = nearby});
    ASSERT_TRUE(out.voice.has_value());
    EXPECT_EQ(out.voice->request_id, 3U);
    EXPECT_EQ(out.voice->call, nearby);
    EXPECT_EQ(ids.next_voice, 4U);
    EXPECT_FALSE(out.chat.has_value());
    EXPECT_FALSE(out.respawn.has_value());
    EXPECT_EQ(ids.next_chat, RequestState{}.next_chat);
}

TEST(IssueTest, PollStampsAdvancesKeepsTheActionAndTouchesNoOtherSlot) {
    RequestState ids;
    ShellRequests first;
    issue(ids, first, PollActionRequest{.request_id = 42, .action = PollAction::k_toggle_ready});
    ASSERT_TRUE(first.poll.has_value());
    EXPECT_EQ(first.poll->request_id, 1U);
    EXPECT_EQ(first.poll->action, PollAction::k_toggle_ready);

    ShellRequests second;
    issue(ids, second, PollActionRequest{.action = PollAction::k_vote_no});
    ASSERT_TRUE(second.poll.has_value());
    EXPECT_EQ(second.poll->request_id, 2U);
    EXPECT_EQ(second.poll->action, PollAction::k_vote_no);

    EXPECT_FALSE(second.chat.has_value());
    EXPECT_FALSE(second.voice.has_value());
    EXPECT_FALSE(second.respawn.has_value());
    EXPECT_FALSE(second.replay.has_value());
    EXPECT_EQ(ids.next_chat, RequestState{}.next_chat);
    EXPECT_EQ(ids.next_voice, RequestState{}.next_voice);
    EXPECT_EQ(ids.next_respawn, RequestState{}.next_respawn);
}

}  // namespace
}  // namespace unbound::shell
