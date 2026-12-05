/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/voice_feed.hpp"

#include <algorithm>

#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "unbound/game/voice_rules.hpp"

namespace unbound {

bool voiceDeliveryShown(VoiceDelivery const& delivery) {
    return voiceCallWellFormed(delivery.call);
}

ChatLine voiceChatLine(VoiceDelivery const& delivery) {
    return ChatLine{
        delivery.speaker,
        delivery.call.audience == VoiceAudience::k_team ? ChatScope::k_team : ChatScope::k_all,
        ui::voiceChatText(delivery.call)};
}

SoundEvent voiceLineSound(VoiceDelivery const& delivery, std::vector<PlayerState> const& agents,
                          std::int64_t now_ns, std::int64_t epoch_ns) {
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

}  // namespace unbound
