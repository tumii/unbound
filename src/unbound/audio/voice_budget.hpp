/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound {

/// \brief Voice priority classes, ascending.
enum class VoiceClass : std::uint8_t {
    k_impact,
    k_fire,
    k_explosion,
    k_alert,
    k_feedback,
    k_announcer
};

/// \brief The most one-shot voices that play at once.
inline constexpr std::size_t k_max_one_shot_voices = 32;
/// \brief The most one-shot voices one (source, kind) holds at once.
inline constexpr std::size_t k_max_voices_per_source = 3;
/// \brief How long a loop voice sustains after its source left the scene or the selection.
inline constexpr std::int64_t k_loop_grace_ns = 150'000'000;

/// \brief One playing (or incoming) one-shot as the budget sees it.
struct OneShotCandidate {
    VoiceClass voice_class = VoiceClass::k_impact;
    double audible_gain = 0.0;
    std::optional<std::uint64_t> source_id;
    SoundKind kind = SoundKind::k_fire;
    std::int64_t started_ns = 0;
};

/// \brief What admitOneShot decided.
enum class AdmissionKind : std::uint8_t { k_admit, k_steal, k_drop };

/// \brief admitOneShot's verdict; `victim` indexes the active voices, meaningful for k_steal only.
struct Admission {
    AdmissionKind kind = AdmissionKind::k_admit;
    std::size_t victim = 0;
};

/// \brief Whether `incoming` gets a voice next to `active` (the playing one-shots).
/// \detail In order: audible_gain <= 0 -> k_drop. If incoming.kind is k_hit_local,
///   k_hit_confirmed, k_hit_midair or k_hit_blocked and `active` holds a voice of that kind ->
///   k_steal it (the lowest index; the four feedback cues are monophonic, so every detection and
///   every confirmation is heard as a new onset and none is dropped). If source_id is set and
///   `active` holds >= k_max_voices_per_source voices with the same source_id and kind -> k_steal
///   the oldest of them (smallest started_ns, then lowest index). Else if active.size() <
///   k_max_one_shot_voices -> k_admit. Else the candidate victim is the active voice lowest by
///   (voice_class, audible_gain, started_ns, index); k_steal it when its (voice_class,
///   audible_gain) is lexicographically below incoming's, otherwise k_drop. Pure.
[[nodiscard]] Admission admitOneShot(std::span<OneShotCandidate const> active,
                                     OneShotCandidate const& incoming);

/// \brief The most simultaneous voices of `kind`: jet 6, attach 4, ski 6, overcharge 4, spin 6,
///   fly-by 8, beam hum 3.
[[nodiscard]] std::size_t loopCap(LoopKind kind);

/// \brief One loop source competing for a voice.
struct LoopCandidate {
    LoopKind kind = LoopKind::k_jet;
    std::uint64_t source_id = 0;
    double audible_gain = 0.0;
};

/// \brief Indices (ascending) of the candidates to voice: per kind, among those with
///   audible_gain > 0, the loopCap(kind) highest by gain (ties: lower source_id, then lower
///   index). Pure.
[[nodiscard]] std::vector<std::size_t> selectLoops(std::span<LoopCandidate const> candidates);

}  // namespace unbound
