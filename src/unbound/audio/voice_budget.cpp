/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/voice_budget.hpp"

#include <algorithm>
#include <cstddef>
#include <tuple>
#include <vector>

namespace unbound {

namespace {

/// \brief Whether `kind` plays monophonically (a new one replaces the playing one).
bool isMonophonic(SoundKind kind) {
    return kind == SoundKind::k_hit_local || kind == SoundKind::k_hit_confirmed ||
           kind == SoundKind::k_hit_midair || kind == SoundKind::k_hit_blocked;
}

}  // namespace

Admission admitOneShot(std::span<OneShotCandidate const> active, OneShotCandidate const& incoming) {
    if (incoming.audible_gain <= 0.0) return {AdmissionKind::k_drop, 0};
    if (isMonophonic(incoming.kind)) {
        for (std::size_t i = 0; i < active.size(); ++i) {
            if (active[i].kind == incoming.kind) return {AdmissionKind::k_steal, i};
        }
    }
    if (incoming.source_id) {
        std::size_t same = 0;
        std::optional<std::size_t> oldest;
        for (std::size_t i = 0; i < active.size(); ++i) {
            if (active[i].source_id != incoming.source_id || active[i].kind != incoming.kind) {
                continue;
            }
            ++same;
            if (!oldest || active[i].started_ns < active[*oldest].started_ns) oldest = i;
        }
        if (same >= k_max_voices_per_source) return {AdmissionKind::k_steal, *oldest};
    }
    if (active.size() < k_max_one_shot_voices) return {AdmissionKind::k_admit, 0};
    std::size_t lowest = 0;
    for (std::size_t i = 1; i < active.size(); ++i) {
        auto const key = [&](std::size_t at) {
            return std::make_tuple(active[at].voice_class, active[at].audible_gain,
                                   active[at].started_ns, at);
        };
        if (key(i) < key(lowest)) lowest = i;
    }
    bool const below = std::make_tuple(active[lowest].voice_class, active[lowest].audible_gain) <
                       std::make_tuple(incoming.voice_class, incoming.audible_gain);
    if (below) return {AdmissionKind::k_steal, lowest};
    return {AdmissionKind::k_drop, 0};
}

std::size_t loopCap(LoopKind kind) {
    switch (kind) {
        case LoopKind::k_jet:
            return 6;
        case LoopKind::k_attach:
            return 4;
        case LoopKind::k_ski:
            return 6;
        case LoopKind::k_overcharge:
            return 4;
        case LoopKind::k_spin:
            return 6;
        case LoopKind::k_flyby:
            return 8;
        case LoopKind::k_beam_hum:
            return 3;
    }
    return 0;
}

std::vector<std::size_t> selectLoops(std::span<LoopCandidate const> candidates) {
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (candidates[i].audible_gain > 0.0) order.push_back(i);
    }
    std::ranges::sort(order, [&](std::size_t a, std::size_t b) {
        LoopCandidate const& ca = candidates[a];
        LoopCandidate const& cb = candidates[b];
        if (ca.kind != cb.kind) return ca.kind < cb.kind;
        if (ca.audible_gain != cb.audible_gain) return ca.audible_gain > cb.audible_gain;
        if (ca.source_id != cb.source_id) return ca.source_id < cb.source_id;
        return a < b;
    });
    std::vector<std::size_t> picked;
    std::size_t taken = 0;
    for (std::size_t n = 0; n < order.size(); ++n) {
        if (n > 0 && candidates[order[n]].kind != candidates[order[n - 1]].kind) taken = 0;
        if (taken < loopCap(candidates[order[n]].kind)) {
            picked.push_back(order[n]);
            ++taken;
        }
    }
    std::ranges::sort(picked);
    return picked;
}

}  // namespace unbound
