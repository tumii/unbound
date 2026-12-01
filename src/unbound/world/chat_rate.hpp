/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

// One chat sender's escalating cooldown, shared by the server (which enforces it per joiner) and
// the client (which greys its chat field with its own copy). Pure, std only.
namespace unbound {

/// \brief The silence after a sender's first line, and what a lapsed window resets the silence to.
inline constexpr std::int64_t k_chat_base_cooldown_ns = 1'000'000'000;
/// \brief The longest silence doubling reaches.
inline constexpr std::int64_t k_chat_max_cooldown_ns = 32'000'000'000;
/// \brief The slack the server adds when judging a joiner's line (network jitter between two lines
///   the client's own copy accepted).
inline constexpr std::int64_t k_chat_server_tolerance_ns = 250'000'000;

/// \brief One sender's chat rate state: when its last accepted line was judged and the silence that
///   line started.
struct ChatCooldown {
    std::optional<std::int64_t> last_line_ns;            ///< nullopt until a first line is accepted
    std::int64_t cooldown_ns = k_chat_base_cooldown_ns;  ///< the silence after last_line_ns
};

/// \brief How long (ns) until `state` accepts a line at `now_ns`, without tolerance.
/// \detail 0 without a last line; else max(0, *last_line_ns + cooldown_ns - now_ns). Pure.
[[nodiscard]] std::int64_t chatCooldownRemainingNs(ChatCooldown const& state, std::int64_t now_ns);

/// \brief Judges one line at `now_ns` and records it when accepted; returns whether it was.
/// \pre tolerance_ns >= 0.
/// \detail Let C = state.cooldown_ns and e = (now_ns - *last_line_ns, taken as 0 when now_ns is
///   earlier) + tolerance_ns.
///   - No last line: accepted; last_line_ns = now_ns, cooldown_ns = k_chat_base_cooldown_ns.
///   - e < C (the silence): refused; state unchanged.
///   - C <= e < 2C (the window after the silence): accepted; cooldown_ns =
///     min(2C, k_chat_max_cooldown_ns), last_line_ns = now_ns.
///   - e >= 2C (the window lapsed): accepted; cooldown_ns = k_chat_base_cooldown_ns,
///     last_line_ns = now_ns.
[[nodiscard]] bool tryChatLine(ChatCooldown& state, std::int64_t now_ns,
                               std::int64_t tolerance_ns = 0);

}  // namespace unbound
