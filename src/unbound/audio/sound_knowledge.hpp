/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"

// What a listener may hear when its side does not know of every enemy, round and deployable, and
// the filter that keeps the other sounds from the mixer. A sound that cannot be told to be known
// is not audible.
namespace unbound {

/// \brief A sphere in which the listener's side detects: world mm.
struct SoundSphere {
    SoundVec3 centre;
    double radius_mm = 0.0;
};

/// \brief What a listener may hear. Not `active`: everything.
struct SoundKnowledge {
    bool active = false;
    std::vector<std::uint64_t> agents;  ///< sorted
    /// Known rounds, blasts and deployables (as `SoundEvent::object_id` names them), sorted.
    std::vector<std::uint64_t> objects;
    std::vector<SoundSphere> spheres;
};

/// \brief Whether `event` may be heard with `knowledge`.
/// \pre `knowledge.agents` and `knowledge.objects` are sorted.
/// \detail Always true when not `active`. Otherwise by kind:
///   - k_fire, k_explosion, k_bounce, k_mine_armed, k_mine_alert: true when `source_id` is in
///     `agents`, or `object_id` is known, or `source_position` lies in a sphere (distance to its
///     centre <= radius_mm). `object_id` is known when it is in `objects`, or when it has
///     `k_deployable_projectile_id_flag` and the same id with its low 32 bits 0 is in `objects`
///     (a round of a known turret). An id that is not set is not known.
///   - k_melee_swing, k_buckler_block: true when `source_id` is in `agents`.
///   - k_death: true when `source_id` is in `agents` or not set (a death with no place).
///   - k_voice_line: true for VoicePlacement::k_radio; otherwise when `source_id` is in `agents`.
///   - every other kind (feedback, flag cues, k_kill): true.
///   Pure.
[[nodiscard]] bool soundAudible(SoundKnowledge const& knowledge, SoundEvent const& event);

/// \brief Whether `loop` may be heard with `knowledge`.
/// \pre as soundAudible.
/// \detail Always true when not `active`. k_flyby and k_beam_hum: `owner` is in `agents` or
///   `source_id` is known as an `object_id` is (soundAudible). Every other kind: `source_id` is in
///   `agents`. The spheres are not read. Pure.
[[nodiscard]] bool loopAudible(SoundKnowledge const& knowledge, LoopSource const& loop);

/// \brief `scene` with only its audible loops, in order; tape, stamp and agents unchanged. Pure.
/// \pre as soundAudible.
[[nodiscard]] SoundScene audibleScene(SoundKnowledge const& knowledge, SoundScene scene);

}  // namespace unbound
