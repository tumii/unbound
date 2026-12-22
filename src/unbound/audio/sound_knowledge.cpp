/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_knowledge.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "unbound/game/deployable.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound {

namespace {

/// \brief The bits of a deployable's round id that count its rounds (`deployableProjectileId`).
constexpr std::uint64_t k_round_counter_mask = 0xFFFF'FFFF;

/// \brief Whether `id` is set and in `knowledge.agents`.
bool agentKnown(SoundKnowledge const& knowledge, std::optional<std::uint64_t> id) {
    return id.has_value() && std::ranges::binary_search(knowledge.agents, *id);
}

/// \brief Whether `id` is set and known, itself or through the deployable that fired it (see
///   soundAudible's `object_id`).
bool objectKnown(SoundKnowledge const& knowledge, std::optional<std::uint64_t> id) {
    if (!id.has_value()) return false;
    if (std::ranges::binary_search(knowledge.objects, *id)) return true;
    return (*id & k_deployable_projectile_id_flag) != 0 &&
           std::ranges::binary_search(knowledge.objects, *id & ~k_round_counter_mask);
}

/// \brief Whether `position` lies in any of `knowledge.spheres`, boundary included.
bool detected(SoundKnowledge const& knowledge, SoundVec3 const& position) {
    return std::ranges::any_of(knowledge.spheres, [&](SoundSphere const& sphere) {
        return std::hypot(position.x - sphere.centre.x, position.y - sphere.centre.y,
                          position.z - sphere.centre.z) <= sphere.radius_mm;
    });
}

}  // namespace

bool soundAudible(SoundKnowledge const& knowledge, SoundEvent const& event) {
    if (!knowledge.active) return true;
    switch (event.kind) {
        case SoundKind::k_fire:
        case SoundKind::k_explosion:
        case SoundKind::k_bounce:
        case SoundKind::k_mine_armed:
        case SoundKind::k_mine_alert:
            return agentKnown(knowledge, event.source_id) ||
                   objectKnown(knowledge, event.object_id) ||
                   detected(knowledge, event.source_position);
        case SoundKind::k_melee_swing:
        case SoundKind::k_buckler_block:
            return agentKnown(knowledge, event.source_id);
        case SoundKind::k_death:
            return !event.source_id.has_value() || agentKnown(knowledge, event.source_id);
        case SoundKind::k_voice_line:
            return event.voice_placement == VoicePlacement::k_radio ||
                   agentKnown(knowledge, event.source_id);
        case SoundKind::k_hit_local:
        case SoundKind::k_hit_confirmed:
        case SoundKind::k_hit_midair:
        case SoundKind::k_hurt:
        case SoundKind::k_crash:
        case SoundKind::k_flag_grab:
        case SoundKind::k_flag_drop:
        case SoundKind::k_flag_capture:
        case SoundKind::k_kill:
        case SoundKind::k_hit_blocked:
        case SoundKind::k_flag_alarm:
            break;
    }
    return true;
}

bool loopAudible(SoundKnowledge const& knowledge, LoopSource const& loop) {
    if (!knowledge.active) return true;
    if (loop.kind == LoopKind::k_flyby || loop.kind == LoopKind::k_beam_hum) {
        return agentKnown(knowledge, loop.owner) || objectKnown(knowledge, loop.source_id);
    }
    return agentKnown(knowledge, loop.source_id);
}

SoundScene audibleScene(SoundKnowledge const& knowledge, SoundScene scene) {
    std::erase_if(scene.loops,
                  [&](LoopSource const& loop) { return !loopAudible(knowledge, loop); });
    return scene;
}

}  // namespace unbound
