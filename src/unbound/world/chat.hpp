#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace unbound {

/// \brief Who a line is addressed to.
/// \detail Client-declared INTENT only: the server decides the actual
/// recipients, so a k_team line never leaves the sender's team.
enum class ChatScope : std::uint8_t {
    k_all,
    k_team,
};

/// \brief Cap on one line's text, enforced on decode as well as at the UI --
/// chat is the first free-form player-authored string on the wire.
inline constexpr std::size_t k_max_chat_text_bytes = 128;

/// \brief How many recent lines the server retains; a joiner receives them on
/// connect so it is not talking into a void.
inline constexpr std::size_t k_max_chat_backlog = 16;

/// \brief What a client asks the server to say.
struct ChatMessage {
    ChatScope scope = ChatScope::k_all;
    std::string text;
};

/// \brief One line as the server publishes it: the author's stable agent id,
/// the scope it was validated in, and the sanitized text.
struct ChatLine {
    std::uint64_t from_agent = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
};

/// \brief Makes player-authored text safe to store, forward and render.
/// \detail Control bytes (newlines, escapes, NUL) are dropped, then the
/// result is truncated to k_max_chat_text_bytes. Pure; the server runs it on
/// every line it accepts.
[[nodiscard]] std::string sanitizeChatText(std::string_view raw);

}  // namespace unbound
