/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/voice_feed.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/voice_line.hpp"

// A delivered voice line as its receiver's chat line and one-shot sound.
namespace unbound {
namespace {

constexpr std::int64_t k_now = 5'000'000'000;
constexpr std::int64_t k_epoch = 4'000'000'000;
constexpr std::uint64_t k_speaker = 6;

constexpr VoiceCall k_vgs{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};
constexpr VoiceCall k_vvs{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                          VoicePlacement::k_positional};
constexpr VoiceCall k_team_radio{VoiceLineId::k_shazbot, VoiceAudience::k_team,
                                 VoicePlacement::k_radio};

PlayerState movingAgent(std::uint64_t id) {
    PlayerState p = makeAgent(1'000.0 * static_cast<double>(id), 2'000.0, id);
    p.live.body.velocity = Vec3<ExactSpeed>{10 * mm / s, -20 * mm / s, 30 * mm / s};
    return p;
}

TEST(VoiceChatLineTest, ShowsTheMenuTextFromTheSpeakerScopedByAudience) {
    for (VoiceCall const& call : {k_vgs, k_vvs, k_team_radio}) {
        ChatLine const line = voiceChatLine(VoiceDelivery{k_speaker, call});
        EXPECT_EQ(line.from_agent, k_speaker);
        EXPECT_EQ(line.text, ui::voiceChatText(call));
        EXPECT_EQ(line.scope,
                  call.audience == VoiceAudience::k_team ? ChatScope::k_team : ChatScope::k_all);
    }
}

VoiceCall teamCall(VoiceLineId line, VoiceDirection d1, VoiceDirection d2, std::uint8_t step) {
    return VoiceCall{line, VoiceAudience::k_team, VoicePlacement::k_radio, d1, d2, step};
}

TEST(VoiceDeliveryShownTest, AWellFormedDeliveryOfEachShapeIsShown) {
    using D = VoiceDirection;
    for (VoiceCall const& call : {
             k_vgs,
             teamCall(VoiceLineId::k_attack_via, D::k_east, D::k_none, 0),
             teamCall(VoiceLineId::k_grab_exit, D::k_west, D::k_none, 0),
             teamCall(VoiceLineId::k_grab_exit, D::k_west, D::k_none, k_voice_time_steps),
             teamCall(VoiceLineId::k_grab_route, D::k_front, D::k_back, 4),
             teamCall(VoiceLineId::k_capper_incoming, D::k_none, D::k_none, 7),
         }) {
        EXPECT_TRUE(voiceDeliveryShown(VoiceDelivery{k_speaker, call}))
            << static_cast<int>(call.line);
    }
}

TEST(VoiceDeliveryShownTest, AMalformedDeliveryIsNotShown) {
    using D = VoiceDirection;
    EXPECT_FALSE(voiceDeliveryShown(
        VoiceDelivery{k_speaker, teamCall(VoiceLineId::k_shazbot, D::k_none, D::k_none, 1)}));
    EXPECT_FALSE(voiceDeliveryShown(
        VoiceDelivery{k_speaker, teamCall(VoiceLineId::k_attack_via, D::k_none, D::k_none, 0)}));
    EXPECT_FALSE(voiceDeliveryShown(
        VoiceDelivery{k_speaker, teamCall(VoiceLineId::k_grab_route, D::k_front, D::k_front, 2)}));
}

TEST(VoiceLineSoundTest, APresentSpeakerGivesItsBodyAsTheSource) {
    std::vector<PlayerState> const agents{movingAgent(2), movingAgent(k_speaker)};
    SoundEvent const e =
        voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, agents, {}, k_now, k_epoch);
    EXPECT_EQ(e.kind, SoundKind::k_voice_line);
    EXPECT_EQ(e.origin, SoundOrigin::k_local);
    EXPECT_EQ(e.voice_line, k_vvs.line);
    EXPECT_EQ(e.voice_placement, k_vvs.placement);
    EXPECT_EQ(e.play_at_ns, k_now);
    EXPECT_EQ(e.tape_epoch_ns, k_epoch);
    EXPECT_FALSE(e.reversed);
    ASSERT_EQ(e.source_id, std::optional<std::uint64_t>{k_speaker});
    SoundVec3 const pos = toSoundVec3(agents[1].live.body.position);
    SoundVec3 const vel = toSoundVelocity(agents[1].live.body.velocity);
    EXPECT_DOUBLE_EQ(e.source_position.x, pos.x);
    EXPECT_DOUBLE_EQ(e.source_position.y, pos.y);
    EXPECT_DOUBLE_EQ(e.source_position.z, pos.z);
    EXPECT_DOUBLE_EQ(e.source_velocity.x, vel.x);
    EXPECT_DOUBLE_EQ(e.source_velocity.y, vel.y);
    EXPECT_DOUBLE_EQ(e.source_velocity.z, vel.z);
}

TEST(VoiceLineSoundTest, AnAbsentSpeakerHasNoSource) {
    std::vector<PlayerState> const agents{movingAgent(2)};
    SoundEvent const e =
        voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, agents, {}, k_now, k_epoch);
    EXPECT_EQ(e.kind, SoundKind::k_voice_line);
    EXPECT_FALSE(e.source_id.has_value());
    EXPECT_DOUBLE_EQ(e.source_position.x, 0.0);
    EXPECT_DOUBLE_EQ(e.source_position.y, 0.0);
    EXPECT_DOUBLE_EQ(e.source_position.z, 0.0);
}

// The receiving end of the VGS smoke scenario: the delivered call shows "[VGS] Shazbot" and a
// mixer with the line's clip renders it audible and centred.
TEST(VoiceFeedSmokeTest, AVgsDeliveryShowsItsChatLineAndSoundsCentred) {
    VoiceDelivery const delivery{k_speaker, k_vgs};
    EXPECT_EQ(voiceChatLine(delivery).text, "[VGS] Shazbot");

    VoiceBanks bank;
    bank[0][static_cast<std::size_t>(VoiceLineId::k_shazbot)] =
        PcmClip{.sample_rate = 48'000, .samples = std::vector<float>(4'800, 0.5F)};
    SoundMixer mixer(48'000, bank);
    mixer.setListener(ListenerPose{.agent_id = 1});
    std::vector<PlayerState> const agents{movingAgent(k_speaker)};
    mixer.push(voiceLineSound(delivery, agents, {}, 0, 0));
    std::vector<float> const out = mixer.renderChunk(k_now, 2'400);
    bool audible = false;
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) {
        audible = audible || out[i] != 0.0F;
        ASSERT_EQ(out[i], out[i + 1]) << i;
    }
    EXPECT_TRUE(audible);
}

}  // namespace
}  // namespace unbound
