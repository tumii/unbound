/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

// What local play publishes for the ego's own voice call once the server admitted or refused it.
namespace unbound {

/// \brief The chat line and sound local play publishes for one admitted voice call.
struct LocalVoiceOutcome {
    std::optional<ChatLine> chat_line;
    /// \brief The voice call the chat line carries (publishChatLine's `voice_call`); set only
    ///   for a said call.
    std::optional<VoiceCall> chat_call;
    std::optional<SoundEvent> sound;
};

/// \brief What local play shows for `speaker`'s `call` given the server's `admission`. Pure.
/// \detail k_said: chat_line = voiceChatLine(delivery), chat_call = `call` and sound =
///   voiceLineSound(delivery, agents, scores, roster, now_ns, epoch_ns),
///   with delivery = {speaker, call}.
///   k_rate_limited: chat_line = {k_server_chat_agent_id, k_all,
///   GameServer::voiceBlockedLine(admission.wait_ns)} (the private wait line), no call, no sound.
///   k_refused: nothing.
/// \pre For k_said, voiceDeliveryShown({speaker, call}); for k_rate_limited, admission.wait_ns > 0.
[[nodiscard]] LocalVoiceOutcome localVoiceOutcome(GameServer::VoiceAdmission admission,
                                                  std::uint64_t speaker, VoiceCall const& call,
                                                  std::vector<PlayerState> const& agents,
                                                  std::vector<PlayerScore> const& scores,
                                                  std::vector<AgentIdentity> const& roster,
                                                  std::int64_t now_ns, std::int64_t epoch_ns);

}  // namespace unbound
