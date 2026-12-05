/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

// The followed player's name announcement -- when a change of the spectator
// camera's follow target starts one, how long it lasts and how it fades. Pure; shell wall-clock
// nanoseconds in, no renderer.
namespace unbound::ui {

/// \brief How long the followed player's name stays fully opaque after a switch.
inline constexpr std::int64_t k_follow_announce_hold_ns = 1'500'000'000;
/// \brief How long the name then fades out to nothing.
inline constexpr std::int64_t k_follow_announce_fade_ns = 500'000'000;

/// \brief A running name announcement: whom and since when (shell wall-clock ns).
/// \todo ISSUE 26-09-30-05 Kill-cam and follow announcement UI gaps
struct FollowAnnouncement {
    std::uint64_t agent_id = 0;
    std::int64_t started_ns = 0;
};

/// \brief This frame's announcement from last frame's (`current`), last frame's follow target
///   (`previous_target`) and this frame's (`target`; nullopt = not following an agent).
/// \detail In order: `target` empty -> nullopt; `target != previous_target` (including from
///   nullopt) -> `{*target, now_ns}`; `current` set and `now_ns - current->started_ns <
///   k_follow_announce_hold_ns + k_follow_announce_fade_ns` -> `current`; else nullopt. So a
///   switch restarts the announcement for the new target, staying on one target lets it expire
///   (and an expired one is not announced again without a switch), and leaving the follow ends
///   it at once. Pure.
[[nodiscard]] inline std::optional<FollowAnnouncement> nextFollowAnnouncement(
    std::optional<FollowAnnouncement> const& current, std::optional<std::uint64_t> previous_target,
    std::optional<std::uint64_t> target, std::int64_t now_ns) {
    if (!target.has_value()) return std::nullopt;
    if (target != previous_target) return FollowAnnouncement{*target, now_ns};
    if (current.has_value() &&
        now_ns - current->started_ns < k_follow_announce_hold_ns + k_follow_announce_fade_ns) {
        return current;
    }
    return std::nullopt;
}

/// \brief The announcement's opacity at `age_ns` after it started: 1 for `0 <= age <
///   k_follow_announce_hold_ns`, falling linearly to 0 at `hold + fade`, 0 from there on and for a
///   negative age. Pure.
[[nodiscard]] inline float followAnnouncementAlpha(std::int64_t age_ns) {
    if (age_ns < 0) return 0.0f;
    if (age_ns < k_follow_announce_hold_ns) return 1.0f;
    std::int64_t const into_fade = age_ns - k_follow_announce_hold_ns;
    if (into_fade >= k_follow_announce_fade_ns) return 0.0f;
    return 1.0f - (static_cast<float>(into_fade) / static_cast<float>(k_follow_announce_fade_ns));
}

}  // namespace unbound::ui
