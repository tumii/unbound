/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"

// What a delivered voice line becomes on its receiver: a chat line and a one-shot sound.
namespace unbound {

/// \brief Whether a delivered voice line shows and plays on its receiver:
///   voiceCallWellFormed(delivery.call). Pure.
/// \detail The client session drops a received k_voice_line for which this is false: no chat
///   line, no sound. A well-formed server never sends one (GameServer::acceptsVoiceCall refuses
///   it); the wire decoder checks byte ranges only.
[[nodiscard]] bool voiceDeliveryShown(VoiceDelivery const& delivery);

/// \brief The chat line a delivered voice line shows: from_agent = delivery.speaker, scope
///   k_team when the audience is k_team else k_all, text ui::voiceChatText(delivery.call). Pure.
/// \pre voiceDeliveryShown(delivery).
[[nodiscard]] ChatLine voiceChatLine(VoiceDelivery const& delivery);

/// \brief The team `speaker`'s voice lines are voiced as: the team_id of the row of `scores`
///   whose agent_id == speaker; else the spawn.team_id of the agent of `agents` whose
///   spawn.agent_id == speaker; else 0. Pure.
/// \detail The row wins over the body, so a dead speaker (whose body carries no team) and a
///   speaker whose body disagrees with the server's row both take the row's team. With several
///   rows or agents for one id the first in order counts.
[[nodiscard]] std::uint8_t voiceSpeakerTeam(std::uint64_t speaker,
                                            std::vector<PlayerScore> const& scores,
                                            std::vector<PlayerState> const& agents);

/// \brief The one-shot a delivered voice line plays.
/// \detail kind k_voice_line, origin k_local, weapon k_none, voice_line = call.line,
///   voice_placement = call.placement, intensity 1, play_at now_ns, tape epoch epoch_ns,
///   reversed false, voice_bank = render::factionIndex(render::factionOfTeam(
///   voiceSpeakerTeam(delivery.speaker, scores, agents))): 1 (CORE) for team 1, 2 (DEEP) for
///   team 2, 0 (MERC) for every other team, including 0 and k_spectator_team. When `agents` holds
///   an agent with spawn.agent_id == delivery.speaker: source_id = speaker, source_position and
///   source_velocity its body's (toSoundVec3, toSoundVelocity); otherwise no source_id and zero
///   vectors (so it plays centred). Pure.
[[nodiscard]] SoundEvent voiceLineSound(VoiceDelivery const& delivery,
                                        std::vector<PlayerState> const& agents,
                                        std::vector<PlayerScore> const& scores, std::int64_t now_ns,
                                        std::int64_t epoch_ns);

}  // namespace unbound
