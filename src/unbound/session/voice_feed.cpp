/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/voice_feed.hpp"

#include <algorithm>
#include <cmath>
#include <exception>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/voice_rules.hpp"

namespace unbound {

static_assert(render::k_faction_count * k_gender_count == k_voice_bank_count);

bool voiceDeliveryShown(VoiceDelivery const& delivery) {
    return voiceCallWellFormed(delivery.call);
}

ChatLine voiceChatLine(VoiceDelivery const& delivery) {
    return ChatLine{
        delivery.speaker,
        delivery.call.audience == VoiceAudience::k_team ? ChatScope::k_team : ChatScope::k_all,
        ui::voiceChatText(delivery.call)};
}

std::uint8_t voiceSpeakerTeam(std::uint64_t const speaker, std::vector<PlayerScore> const& scores,
                              std::vector<PlayerState> const& agents) {
    auto const row = std::ranges::find_if(
        scores, [speaker](PlayerScore const& score) { return score.agent_id == speaker; });
    if (row != scores.end()) {
        return row->team_id;
    }
    auto const body = std::ranges::find_if(
        agents, [speaker](PlayerState const& agent) { return agent.spawn.agent_id == speaker; });
    if (body != agents.end()) {
        return body->spawn.team_id;
    }
    return 0;
}

SoundEvent voiceLineSound(VoiceDelivery const& delivery, std::vector<PlayerState> const& agents,
                          std::vector<PlayerScore> const& scores,
                          std::vector<AgentIdentity> const& roster, std::int64_t now_ns,
                          std::int64_t epoch_ns) {
    SoundEvent event;
    event.kind = SoundKind::k_voice_line;
    event.origin = SoundOrigin::k_local;
    event.weapon = weapon::WeaponType::k_none;
    event.voice_line = delivery.call.line;
    event.voice_placement = delivery.call.placement;
    event.intensity = 1.0;
    event.play_at_ns = now_ns;
    event.tape_epoch_ns = epoch_ns;
    event.reversed = false;
    event.voice_bank =
        voiceBank(render::factionOfTeam(voiceSpeakerTeam(delivery.speaker, scores, agents)),
                  agentGender(roster, delivery.speaker));
    auto const speaker = std::ranges::find_if(agents, [&delivery](PlayerState const& agent) {
        return agent.spawn.agent_id == delivery.speaker;
    });
    if (speaker != agents.end()) {
        event.source_id = delivery.speaker;
        event.source_position = toSoundVec3(speaker->live.body.position);
        event.source_velocity = toSoundVelocity(speaker->live.body.velocity);
    }
    return event;
}

std::vector<SoundEvent> playbackVoiceSounds(std::vector<replay::TimedMessage> const& messages,
                                            NanosecondI64 from, NanosecondI64 to,
                                            std::vector<PlayerState> const& agents,
                                            std::vector<PlayerScore> const& scores,
                                            std::vector<AgentIdentity> const& roster,
                                            TapeState tape, std::int64_t now_ns) {
    std::vector<SoundEvent> out;
    std::int64_t const from_ns = from.numerical_value_in(ns);
    std::int64_t const to_ns = to.numerical_value_in(ns);
    if (tape.rate <= 0.0 || to_ns <= from_ns) return out;
    for (replay::TimedMessage const& message : messages) {
        std::int64_t const t = message.time.numerical_value_in(ns);
        if (t <= from_ns || t > to_ns) continue;
        VoiceDelivery delivery{};
        try {
            if (messageType(message.datagram) != MessageType::k_voice_line) continue;
            delivery = decodeVoiceLine(message.datagram);
        } catch (std::exception const&) {
            continue;
        }
        if (!voiceDeliveryShown(delivery)) continue;
        std::int64_t const play_at =
            now_ns + std::llround(static_cast<double>(t - from_ns) / tape.rate);
        out.push_back(voiceLineSound(delivery, agents, scores, roster, play_at, tape.epoch_ns));
    }
    return out;
}

}  // namespace unbound
