/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

// The one rule that makes a player's name safe to show.
namespace unbound {

/// \brief What stands for a player whose name holds nothing that can be shown.
inline constexpr std::string_view k_invalid_player_name = "invalid name";
/// \brief What stands for a connected player whose name has not arrived yet.
inline constexpr std::string_view k_connecting_name = "connecting...";

/// \brief `raw` as one line of whole, visible UTF-8 characters, at most `max_bytes` long. Pure.
/// \detail Empty `raw` gives an empty result: no name was given, which callers tell apart.
///   Dropped, the rest keeping its order: every byte that is not part of a well-formed UTF-8
///   sequence (a stray or missing continuation byte, an overlong form, a surrogate, a value above
///   U+10FFFF; reading goes on at the next byte that is not part of the bad one); the control
///   characters U+0000..U+001F and U+007F..U+009F; the line and paragraph separators U+2028 and
///   U+2029; the invisible and direction characters U+00AD, U+061C, U+200B..U+200F,
///   U+202A..U+202E, U+2060..U+206F and U+FEFF.
///   The result ends before the first kept character that would take it past `max_bytes`; no
///   character is ever cut. When nothing is left, or only spaces (U+0020, U+00A0, U+3000), the
///   result is k_invalid_player_name; this is judged after the length cut, so visible characters
///   past the cut do not count. Cleaning a cleaned name with the same `max_bytes` returns it
///   unchanged.
/// \pre max_bytes >= k_invalid_player_name.size().
[[nodiscard]] std::string cleanPlayerName(std::string_view raw, std::size_t max_bytes);

}  // namespace unbound
