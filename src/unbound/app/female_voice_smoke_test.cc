/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/app/voice_samples.hpp"
#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/local_voice.hpp"
#include "src/unbound/session/session_agent.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// A female ego's own Shazbot call in local play sounds from the shipped female DEEP bank.
namespace unbound {
namespace {

TEST(FemaleVoiceSmokeTest, AFemaleEgoOnTeamTwoSaysShazbotFromTheFemaleDeepBank) {
    PlayerIdentity identity;
    identity.name = "ego";
    identity.gender = Gender::k_female;
    std::vector<AgentIdentity> const roster{toAgentIdentity(identity, k_ego_agent_id)};
    PlayerScore ego;
    ego.agent_id = k_ego_agent_id;
    ego.team_id = 2;
    VoiceCall const shazbot{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};

    LocalVoiceOutcome const outcome =
        localVoiceOutcome(GameServer::VoiceAdmission{GameServer::VoiceAdmissionKind::k_said, 0},
                          k_ego_agent_id, shazbot, {}, {ego}, roster, 0, 0);
    ASSERT_TRUE(outcome.sound.has_value());
    EXPECT_EQ(outcome.sound->voice_bank, voiceBank(render::Faction::k_deep, Gender::k_female));

    VoiceBanks const banks = app::loadVoiceBanks({std::filesystem::current_path().string()},
                                                 app::voicePacksOf(GameConfig{}));
    SoundMixer mixer(48'000, banks);
    mixer.setListener(ListenerPose{.agent_id = k_ego_agent_id});
    mixer.push(*outcome.sound);
    std::vector<float> const out = mixer.renderChunk(0, 4'800);
    float peak = 0.0F;
    for (float const v : out) peak = std::max(peak, std::abs(v));
    EXPECT_GT(peak, 0.0F);
}

}  // namespace
}  // namespace unbound
