/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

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

/// \brief The voice bank of a speaker drawn as `faction` with `gender`:
///   `factionIndex(faction) + k_faction_count * toUnderlying(gender)`, so 0..2 male MERC, CORE,
///   DEEP and 3..5 female MERC, CORE, DEEP; always below `k_voice_bank_count`. Pure.
/// \pre `faction` and `gender` are declared enumerators.
[[nodiscard]] constexpr std::uint8_t voiceBank(render::Faction faction, Gender gender) {
    return static_cast<std::uint8_t>(render::factionIndex(faction) +
                                     render::k_faction_count * toUnderlying(gender));
}

/// \brief The one-shot a delivered voice line plays.
/// \detail kind k_voice_line, origin k_local, weapon k_none, voice_line = call.line,
///   voice_placement = call.placement, voice_direction = call.direction, voice_direction2 =
///   call.direction2, voice_time_step = call.time_step, intensity 1, play_at now_ns, tape epoch
///   epoch_ns, reversed false, voice_bank = voiceBank(render::factionOfTeam(voiceSpeakerTeam(
///   delivery.speaker, scores, agents)), agentGender(roster, delivery.speaker)): the faction
///   CORE for team 1, DEEP for team 2, MERC for every other team, including 0 and
///   k_spectator_team; the gender that of the first roster entry whose agent_id ==
///   delivery.speaker, or botGender(delivery.speaker) (odd id female) when the roster has none.
///   When `agents` holds an agent with spawn.agent_id == delivery.speaker: source_id = speaker,
///   source_position and source_velocity its body's (toSoundVec3, toSoundVelocity); otherwise no
///   source_id and zero vectors (so it plays centred). Pure.
[[nodiscard]] SoundEvent voiceLineSound(VoiceDelivery const& delivery,
                                        std::vector<PlayerState> const& agents,
                                        std::vector<PlayerScore> const& scores,
                                        std::vector<AgentIdentity> const& roster,
                                        std::int64_t now_ns, std::int64_t epoch_ns);

/// \brief The voice samples due while the tape moved forward from `from` to `to` (recording ns).
/// \detail Empty when tape.rate <= 0 (reverse or paused: voice never plays backward) or when
///   to <= from. Otherwise, for each datagram of `messages` in order whose type is k_voice_line,
///   whose time t satisfies from < t <= to, and whose decoded delivery is voiceDeliveryShown:
///   one voiceLineSound(delivery, agents, scores, roster, play_at, tape.epoch_ns) with play_at =
///   now_ns + (t - from) / tape.rate (the forward timing of playbackSoundEvents, rounded to the
///   nearest ns), reversed false. Datagrams of other types, undecodable ones (messageType or
///   decodeVoiceLine throws) and lines voiceDeliveryShown rejects are skipped. Pure.
[[nodiscard]] std::vector<SoundEvent> playbackVoiceSounds(
    std::vector<replay::TimedMessage> const& messages, NanosecondI64 from, NanosecondI64 to,
    std::vector<PlayerState> const& agents, std::vector<PlayerScore> const& scores,
    std::vector<AgentIdentity> const& roster, TapeState tape, std::int64_t now_ns);

}  // namespace unbound
