/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/voice_feed.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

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

PlayerState teamAgent(std::uint64_t id, std::uint8_t team) {
    PlayerState p = movingAgent(id);
    p.spawn.team_id = team;
    return p;
}

PlayerScore row(std::uint64_t id, std::uint8_t team) {
    PlayerScore score;
    score.agent_id = id;
    score.team_id = team;
    return score;
}

std::uint8_t bankOf(render::Faction faction) {
    return static_cast<std::uint8_t>(render::factionIndex(faction));
}

TEST(VoiceSpeakerTeamTest, ARowAloneGivesTheRowsTeam) {
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {row(2, 1), row(k_speaker, 2)}, {}), 2);
}

TEST(VoiceSpeakerTeamTest, ABodyAloneGivesItsSpawnTeam) {
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {}, {teamAgent(2, 1), teamAgent(k_speaker, 2)}), 2);
}

TEST(VoiceSpeakerTeamTest, TheRowWinsOverADisagreeingBody) {
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {row(k_speaker, 1)}, {teamAgent(k_speaker, 2)}), 1);
}

TEST(VoiceSpeakerTeamTest, NeitherRowNorBodyGivesZero) {
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {}, {}), 0);
}

TEST(VoiceSpeakerTeamTest, RowsAndBodiesOfOtherIdsGiveZero) {
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {row(2, 1)}, {teamAgent(3, 2)}), 0);
}

TEST(VoiceSpeakerTeamTest, EveryTeamComesBackUnchangedFromARow) {
    for (std::uint8_t const team :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}, k_spectator_team}) {
        EXPECT_EQ(voiceSpeakerTeam(k_speaker, {row(k_speaker, team)}, {}), team)
            << static_cast<int>(team);
    }
}

TEST(VoiceSpeakerTeamTest, TheFirstRowAndTheFirstBodyForAnIdCount) {
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {row(k_speaker, 1), row(k_speaker, 2)}, {}), 1);
    EXPECT_EQ(voiceSpeakerTeam(k_speaker, {}, {teamAgent(k_speaker, 2), teamAgent(k_speaker, 1)}),
              2);
}

TEST(VoiceLineSoundTest, TheBankIsTheFactionOfTheSpeakersTeam) {
    struct Case {
        std::uint8_t team;
        render::Faction faction;
    };
    for (Case const c : {Case{1, render::Faction::k_core}, Case{2, render::Faction::k_deep},
                         Case{0, render::Faction::k_merc}, Case{3, render::Faction::k_merc},
                         Case{k_spectator_team, render::Faction::k_merc}}) {
        std::vector<PlayerState> const agents{teamAgent(k_speaker, c.team)};
        std::vector<PlayerScore> const scores{row(k_speaker, c.team)};
        EXPECT_EQ(
            voiceLineSound(VoiceDelivery{k_speaker, k_vgs}, agents, scores, {}, k_now, k_epoch)
                .voice_bank,
            bankOf(c.faction))
            << static_cast<int>(c.team);
    }
}

TEST(VoiceLineSoundTest, ADeadSpeakerKeepsTheVoiceOfItsRowAndPlaysCentred) {
    std::vector<PlayerState> const agents{movingAgent(2)};
    std::vector<PlayerScore> const scores{row(k_speaker, 2)};
    SoundEvent const e =
        voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, agents, scores, {}, k_now, k_epoch);
    EXPECT_EQ(e.voice_bank, bankOf(render::Faction::k_deep));
    EXPECT_FALSE(e.source_id.has_value());
    EXPECT_DOUBLE_EQ(e.source_position.x, 0.0);
    EXPECT_DOUBLE_EQ(e.source_position.y, 0.0);
    EXPECT_DOUBLE_EQ(e.source_position.z, 0.0);
    EXPECT_DOUBLE_EQ(e.source_velocity.x, 0.0);
    EXPECT_DOUBLE_EQ(e.source_velocity.y, 0.0);
    EXPECT_DOUBLE_EQ(e.source_velocity.z, 0.0);
}

TEST(VoiceLineSoundTest, ABodyWithoutARowGivesTheBodysFaction) {
    SoundEvent const e = voiceLineSound(VoiceDelivery{k_speaker, k_vgs}, {teamAgent(k_speaker, 1)},
                                        {}, {}, k_now, k_epoch);
    EXPECT_EQ(e.voice_bank, bankOf(render::Faction::k_core));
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

TEST(VoiceLineSoundTest, CopiesTheCallsDirectionsAndTimeStep) {
    using D = VoiceDirection;
    for (VoiceCall const& call :
         {teamCall(VoiceLineId::k_grab_route, D::k_front, D::k_back, 4),
          teamCall(VoiceLineId::k_grab_exit, D::k_west, D::k_none, 9), k_vgs}) {
        SoundEvent const e =
            voiceLineSound(VoiceDelivery{k_speaker, call}, {}, {}, {}, k_now, k_epoch);
        EXPECT_EQ(e.voice_line, call.line);
        EXPECT_EQ(e.voice_direction, call.direction);
        EXPECT_EQ(e.voice_direction2, call.direction2);
        EXPECT_EQ(e.voice_time_step, call.time_step);
    }
}

TEST(VoiceLineSoundTest, APresentSpeakerGivesItsBodyAsTheSource) {
    std::vector<PlayerState> const agents{movingAgent(2), movingAgent(k_speaker)};
    SoundEvent const e =
        voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, agents, {}, {}, k_now, k_epoch);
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
        voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, agents, {}, {}, k_now, k_epoch);
    EXPECT_EQ(e.kind, SoundKind::k_voice_line);
    EXPECT_FALSE(e.source_id.has_value());
    EXPECT_DOUBLE_EQ(e.source_position.x, 0.0);
    EXPECT_DOUBLE_EQ(e.source_position.y, 0.0);
    EXPECT_DOUBLE_EQ(e.source_position.z, 0.0);
}

// --- voiceBank and the speaker's gender ----------------------------------------------------

TEST(VoiceBankTest, TheSixFactionGenderPairsGiveZeroToFiveInBankOrder) {
    using F = render::Faction;
    struct Case {
        F faction;
        Gender gender;
        std::uint8_t bank;
    };
    std::vector<std::uint8_t> seen;
    for (Case const c :
         {Case{F::k_merc, Gender::k_male, 0}, Case{F::k_core, Gender::k_male, 1},
          Case{F::k_deep, Gender::k_male, 2}, Case{F::k_merc, Gender::k_female, 3},
          Case{F::k_core, Gender::k_female, 4}, Case{F::k_deep, Gender::k_female, 5}}) {
        std::uint8_t const bank = voiceBank(c.faction, c.gender);
        EXPECT_EQ(bank, c.bank) << static_cast<int>(c.bank);
        EXPECT_LT(bank, k_voice_bank_count) << static_cast<int>(c.bank);
        EXPECT_EQ(std::count(seen.begin(), seen.end(), bank), 0) << static_cast<int>(c.bank);
        seen.push_back(bank);
    }
}

AgentIdentity entry(std::uint64_t id, Gender gender) {
    return AgentIdentity{.agent_id = id, .gender = gender};
}

std::uint8_t bankOfSpeaker(std::uint64_t speaker, std::uint8_t team,
                           std::vector<AgentIdentity> const& roster) {
    return voiceLineSound(VoiceDelivery{speaker, k_vgs}, {teamAgent(speaker, team)},
                          {row(speaker, team)}, roster, k_now, k_epoch)
        .voice_bank;
}

TEST(VoiceLineSoundTest, TheSpeakersRosterEntryChoosesTheGenderBank) {
    EXPECT_EQ(bankOfSpeaker(k_speaker, 2, {entry(k_speaker, Gender::k_female)}),
              voiceBank(render::Faction::k_deep, Gender::k_female));
    EXPECT_EQ(bankOfSpeaker(k_speaker, 2, {entry(k_speaker, Gender::k_male)}),
              voiceBank(render::Faction::k_deep, Gender::k_male));
}

TEST(VoiceLineSoundTest, AnEmptyRosterVoicesAnOddIdFemaleAndAnEvenIdMale) {
    EXPECT_EQ(bankOfSpeaker(7, 2, {}), voiceBank(render::Faction::k_deep, Gender::k_female));
    EXPECT_EQ(bankOfSpeaker(8, 2, {}), voiceBank(render::Faction::k_deep, Gender::k_male));
}

TEST(VoiceLineSoundTest, AMaleEntryAtAnOddIdWinsOverTheBotRule) {
    EXPECT_EQ(bankOfSpeaker(7, 2, {entry(7, Gender::k_male)}),
              voiceBank(render::Faction::k_deep, Gender::k_male));
}

TEST(VoiceLineSoundTest, EntriesOfOtherIdsLeaveTheBotRule) {
    EXPECT_EQ(bankOfSpeaker(k_speaker, 2, {entry(k_speaker + 1, Gender::k_female)}),
              voiceBank(render::Faction::k_deep, Gender::k_male));
}

TEST(VoiceLineSoundTest, TheFirstRosterEntryForTheSpeakerCounts) {
    EXPECT_EQ(bankOfSpeaker(k_speaker, 2,
                            {entry(k_speaker, Gender::k_female), entry(k_speaker, Gender::k_male)}),
              voiceBank(render::Faction::k_deep, Gender::k_female));
}

TEST(VoiceLineSoundTest, AFemaleSpeakerTakesTheFemaleBankOfHerTeamsFaction) {
    struct Case {
        std::uint8_t team;
        render::Faction faction;
    };
    for (Case const c :
         {Case{1, render::Faction::k_core}, Case{2, render::Faction::k_deep},
          Case{0, render::Faction::k_merc}, Case{k_spectator_team, render::Faction::k_merc}}) {
        EXPECT_EQ(bankOfSpeaker(k_speaker, c.team, {entry(k_speaker, Gender::k_female)}),
                  voiceBank(c.faction, Gender::k_female))
            << static_cast<int>(c.team);
    }
}

TEST(VoiceLineSoundTest, TheRowsTeamWinsOverTheBodysWithTheRostersGender) {
    SoundEvent const e =
        voiceLineSound(VoiceDelivery{k_speaker, k_vgs}, {teamAgent(k_speaker, 1)},
                       {row(k_speaker, 2)}, {entry(k_speaker, Gender::k_female)}, k_now, k_epoch);
    EXPECT_EQ(e.voice_bank, voiceBank(render::Faction::k_deep, Gender::k_female));
}

TEST(VoiceLineSoundTest, AFemaleSpeakersSourceIsHerBodyWhenPresentElseNone) {
    std::vector<AgentIdentity> const roster{entry(k_speaker, Gender::k_female)};
    std::vector<PlayerState> const agents{movingAgent(2), movingAgent(k_speaker)};
    SoundEvent const present =
        voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, agents, {}, roster, k_now, k_epoch);
    EXPECT_EQ(present.kind, SoundKind::k_voice_line);
    EXPECT_EQ(present.origin, SoundOrigin::k_local);
    EXPECT_EQ(present.voice_line, k_vvs.line);
    EXPECT_EQ(present.voice_placement, k_vvs.placement);
    EXPECT_EQ(present.play_at_ns, k_now);
    EXPECT_EQ(present.tape_epoch_ns, k_epoch);
    EXPECT_FALSE(present.reversed);
    ASSERT_EQ(present.source_id, std::optional<std::uint64_t>{k_speaker});
    SoundVec3 const pos = toSoundVec3(agents[1].live.body.position);
    EXPECT_DOUBLE_EQ(present.source_position.x, pos.x);
    EXPECT_DOUBLE_EQ(present.source_position.y, pos.y);
    EXPECT_DOUBLE_EQ(present.source_position.z, pos.z);

    SoundEvent const absent = voiceLineSound(VoiceDelivery{k_speaker, k_vvs}, {movingAgent(2)}, {},
                                             roster, k_now, k_epoch);
    EXPECT_FALSE(absent.source_id.has_value());
    EXPECT_DOUBLE_EQ(absent.source_position.x, 0.0);
    EXPECT_DOUBLE_EQ(absent.source_position.y, 0.0);
    EXPECT_DOUBLE_EQ(absent.source_position.z, 0.0);
}

// --- playbackVoiceSounds ---------------------------------------------------------------------

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

constexpr std::int64_t k_from = 10'000;
constexpr std::int64_t k_to = 20'000;

replay::TimedMessage voiceAt(std::int64_t t, VoiceDelivery const& delivery) {
    return replay::TimedMessage{at(t), encodeVoiceLine(delivery)};
}

TapeState forward(double rate = 1.0) { return TapeState{rate, k_epoch}; }

std::vector<SoundEvent> voiceSounds(std::vector<replay::TimedMessage> const& messages,
                                    std::int64_t from, std::int64_t to, TapeState tape,
                                    std::vector<PlayerState> const& agents = {},
                                    std::vector<PlayerScore> const& scores = {}) {
    return playbackVoiceSounds(messages, at(from), at(to), agents, scores, {}, tape, k_now);
}

TEST(PlaybackVoiceSoundsTest, ALineInsideTheSpanGivesOneVoiceEvent) {
    VoiceDelivery const delivery{k_speaker, k_vgs};
    std::vector<SoundEvent> const out =
        voiceSounds({voiceAt(15'000, delivery)}, k_from, k_to, forward());
    ASSERT_EQ(out.size(), 1u);
    SoundEvent const expected = voiceLineSound(delivery, {}, {}, {}, out[0].play_at_ns, k_epoch);
    EXPECT_EQ(out[0].kind, SoundKind::k_voice_line);
    EXPECT_EQ(out[0].voice_line, expected.voice_line);
    EXPECT_EQ(out[0].voice_placement, expected.voice_placement);
    EXPECT_EQ(out[0].voice_bank, expected.voice_bank);
    EXPECT_EQ(out[0].tape_epoch_ns, k_epoch);
    EXPECT_FALSE(out[0].reversed);
}

TEST(PlaybackVoiceSoundsTest, TheSpanIsOpenAtFromAndClosedAtTo) {
    VoiceDelivery const delivery{k_speaker, k_vgs};
    EXPECT_TRUE(voiceSounds({voiceAt(k_from, delivery)}, k_from, k_to, forward()).empty());
    EXPECT_EQ(voiceSounds({voiceAt(k_to, delivery)}, k_from, k_to, forward()).size(), 1u);
    EXPECT_TRUE(voiceSounds({voiceAt(k_to + 1, delivery)}, k_from, k_to, forward()).empty());
}

TEST(PlaybackVoiceSoundsTest, APausedOrReversedTapeGivesNothing) {
    std::vector<replay::TimedMessage> const messages{voiceAt(15'000, {k_speaker, k_vgs})};
    EXPECT_TRUE(voiceSounds(messages, k_from, k_to, forward(0.0)).empty());
    EXPECT_TRUE(voiceSounds(messages, k_from, k_to, forward(-1.0)).empty());
}

TEST(PlaybackVoiceSoundsTest, AnEmptyOrBackwardSpanGivesNothing) {
    std::vector<replay::TimedMessage> const messages{voiceAt(15'000, {k_speaker, k_vgs})};
    EXPECT_TRUE(voiceSounds(messages, 15'000, 15'000, forward()).empty());
    EXPECT_TRUE(voiceSounds(messages, k_to, k_from, forward()).empty());
}

TEST(PlaybackVoiceSoundsTest, OtherTypesUndecodableAndUnshownLinesAreSkipped) {
    std::vector<std::byte> truncated = encodeVoiceLine({k_speaker, k_vgs});
    truncated.resize(truncated.size() - 2);
    VoiceDelivery const unshown{
        k_speaker,
        teamCall(VoiceLineId::k_attack_via, VoiceDirection::k_none, VoiceDirection::k_none, 0)};
    ASSERT_FALSE(voiceDeliveryShown(unshown));
    std::vector<replay::TimedMessage> const messages{
        replay::TimedMessage{
            at(11'000), std::vector<std::byte>{static_cast<std::byte>(MessageType::k_game_events)}},
        replay::TimedMessage{at(12'000),
                             encodeChatLine(ChatLine{k_speaker, ChatScope::k_all, "hi"})},
        replay::TimedMessage{at(13'000), truncated},
        replay::TimedMessage{at(14'000), {}},
        voiceAt(15'000, unshown),
        voiceAt(16'000, {k_speaker, k_vgs}),
    };
    std::vector<SoundEvent> out;
    EXPECT_NO_THROW(out = voiceSounds(messages, k_from, k_to, forward()));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].kind, SoundKind::k_voice_line);
}

TEST(PlaybackVoiceSoundsTest, LinesComeInMessageOrder) {
    VoiceCall const quiet{VoiceLineId::k_quiet, VoiceAudience::k_all, VoicePlacement::k_radio};
    std::vector<SoundEvent> const out =
        voiceSounds({voiceAt(12'000, {k_speaker, k_vgs}), voiceAt(18'000, {k_speaker, quiet})},
                    k_from, k_to, forward());
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].voice_line, VoiceLineId::k_shazbot);
    EXPECT_EQ(out[1].voice_line, VoiceLineId::k_quiet);
}

TEST(PlaybackVoiceSoundsTest, ASpeakerWithABodyIsTheSource) {
    std::vector<PlayerState> const agents{movingAgent(2), movingAgent(k_speaker)};
    std::vector<SoundEvent> const present =
        voiceSounds({voiceAt(15'000, {k_speaker, k_vvs})}, k_from, k_to, forward(), agents);
    ASSERT_EQ(present.size(), 1u);
    EXPECT_EQ(present[0].source_id, std::optional<std::uint64_t>{k_speaker});
    std::vector<SoundEvent> const absent = voiceSounds({voiceAt(15'000, {k_speaker, k_vvs})},
                                                       k_from, k_to, forward(), {movingAgent(2)});
    ASSERT_EQ(absent.size(), 1u);
    EXPECT_FALSE(absent[0].source_id.has_value());
}

TEST(PlaybackVoiceSoundsTest, TheBankFollowsTheSpeakersRowThenItsBody) {
    std::vector<replay::TimedMessage> const messages{voiceAt(15'000, {k_speaker, k_vgs})};
    std::vector<SoundEvent> const by_row = voiceSounds(
        messages, k_from, k_to, forward(), {teamAgent(k_speaker, 1)}, {row(k_speaker, 2)});
    ASSERT_EQ(by_row.size(), 1u);
    EXPECT_EQ(by_row[0].voice_bank, bankOf(render::Faction::k_deep));
    std::vector<SoundEvent> const by_body =
        voiceSounds(messages, k_from, k_to, forward(), {teamAgent(k_speaker, 1)}, {});
    ASSERT_EQ(by_body.size(), 1u);
    EXPECT_EQ(by_body[0].voice_bank, bankOf(render::Faction::k_core));
}

TEST(PlaybackVoiceSoundsTest, AFemaleSpeakerPlaysFromTheFemaleBankOfHerTeam) {
    std::vector<SoundEvent> const out = playbackVoiceSounds(
        {voiceAt(15'000, {k_speaker, k_vgs})}, at(k_from), at(k_to), {}, {row(k_speaker, 2)},
        {entry(k_speaker, Gender::k_female)}, forward(), k_now);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].voice_bank, voiceBank(render::Faction::k_deep, Gender::k_female));
}

TEST(PlaybackVoiceSoundsTest, PlayAtIsNowPlusTheTapeDistanceOverTheRate) {
    constexpr std::int64_t k_t = 16'000;
    std::vector<SoundEvent> const out =
        voiceSounds({voiceAt(k_t, {k_speaker, k_vgs})}, k_from, k_to, forward(2.0));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].play_at_ns, k_now + ((k_t - k_from) / 2));
    std::vector<SoundEvent> const unit =
        voiceSounds({voiceAt(k_t, {k_speaker, k_vgs})}, k_from, k_to, forward(1.0));
    ASSERT_EQ(unit.size(), 1u);
    EXPECT_EQ(unit[0].play_at_ns - k_now, 2 * (out[0].play_at_ns - k_now));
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
    mixer.push(voiceLineSound(delivery, agents, {}, {}, 0, 0));
    std::vector<float> const out = mixer.renderChunk(k_now, 2'400);
    bool audible = false;
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) {
        audible = audible || out[i] != 0.0F;
        ASSERT_EQ(out[i], out[i + 1]) << i;
    }
    EXPECT_TRUE(audible);
}

float peakOf(std::vector<float> const& out) {
    float peak = 0.0F;
    for (float const v : out) {
        peak = std::max(peak, std::abs(v));
    }
    return peak;
}

// The bank a received line plays from follows the speaker's scoreboard row: three banks hold the
// same clip at three distinct levels, and the rendered level is the row's faction's.
TEST(VoiceFeedSmokeTest, ADeliveryRendersFromTheBankOfTheSpeakersRowFaction) {
    VoiceBanks banks;
    auto const put = [&banks](render::Faction faction, float level) {
        banks[render::factionIndex(faction)][static_cast<std::size_t>(VoiceLineId::k_shazbot)] =
            PcmClip{.sample_rate = 48'000, .samples = std::vector<float>(4'800, level)};
    };
    put(render::Faction::k_merc, 0.1F);
    put(render::Faction::k_core, 0.3F);
    put(render::Faction::k_deep, 0.6F);
    VoiceDelivery const delivery{k_speaker, k_vgs};
    auto const render = [&](std::vector<PlayerScore> const& scores) {
        SoundMixer mixer(48'000, banks);
        mixer.setListener(ListenerPose{.agent_id = 1});
        mixer.push(voiceLineSound(delivery, {}, scores, {}, 0, 0));
        return peakOf(mixer.renderChunk(k_now, 2'400));
    };
    float const merc = render({row(k_speaker, 0)});
    float const core = render({row(k_speaker, 1)});
    float const deep = render({row(k_speaker, 2)});
    EXPECT_GT(merc, 0.0F);
    EXPECT_GT(core, merc);
    EXPECT_GT(deep, core);
}

}  // namespace
}  // namespace unbound
