/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <vector>

#include "unbound/state/spectator_list.hpp"

// The message that tells every client who watches the match (k_spectators).
namespace unbound {

/// \brief The most names one k_spectators datagram carries.
inline constexpr std::size_t k_max_listed_spectators = 32;

/// \brief A k_spectators datagram: `u8 type | u8 total | u8 name count`, then per name `u8 length`
///   and that many bytes. Pure.
/// \detail Names are untrusted bytes (see SpectatorList) and pass through unchanged, here and in
///   decodeSpectators: NUL, control bytes, invalid UTF-8 and a character cut in half included.
///   They are cleaned where the host takes them in (GameHost) and where a client builds its view
///   (SessionViewBuilder::setSpectators); drawing code does not clean them.
/// \pre list.names.size() <= k_max_listed_spectators, list.names.size() <= list.total, and every
///   name is at most k_max_player_name_bytes long.
[[nodiscard]] std::vector<std::byte> encodeSpectators(SpectatorList const& list);

/// \brief The list encodeSpectators wrote, equal to the encoded one.
/// \throws std::runtime_error on another message type, a datagram that ends inside the two counts
///   or inside a name, a name count above k_max_listed_spectators or above `total`, or a name
///   length above k_max_player_name_bytes. Bytes after the last name are ignored.
[[nodiscard]] SpectatorList decodeSpectators(std::vector<std::byte> const& datagram);

}  // namespace unbound
