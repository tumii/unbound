/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_voice.hpp"

#include "src/unbound/session/voice_feed.hpp"

namespace unbound {

LocalVoiceOutcome localVoiceOutcome(GameServer::VoiceAdmission const admission,
                                    std::uint64_t const speaker, VoiceCall const& call,
                                    std::vector<PlayerState> const& agents,
                                    std::vector<PlayerScore> const& scores,
                                    std::vector<AgentIdentity> const& roster,
                                    std::int64_t const now_ns, std::int64_t const epoch_ns) {
    switch (admission.kind) {
        case GameServer::VoiceAdmissionKind::k_said: {
            VoiceDelivery const delivery{speaker, call};
            return LocalVoiceOutcome{
                voiceChatLine(delivery), call,
                voiceLineSound(delivery, agents, scores, roster, now_ns, epoch_ns)};
        }
        case GameServer::VoiceAdmissionKind::k_rate_limited:
            return LocalVoiceOutcome{ChatLine{k_server_chat_agent_id, ChatScope::k_all,
                                              GameServer::voiceBlockedLine(admission.wait_ns)},
                                     std::nullopt, std::nullopt};
        case GameServer::VoiceAdmissionKind::k_refused:
            break;
    }
    return LocalVoiceOutcome{};
}

}  // namespace unbound
