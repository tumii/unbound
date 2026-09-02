#pragma once

#include <cstddef>
#include <cstdint>

namespace unbound {

/// \brief What the arm currently holds and would throw. Only grenades exist today; ctf/roughball
/// add the
///   flag and the ball (on pickup the item changes and the throw launches it instead -- CSV "on
///   flag pickup, grenades are lost, throw key now triggers flag throw").
enum class ArmItem : std::uint8_t {
    k_grenade,
};

/// \brief Number of ArmItem values -- the wire-decode range check (sync/serialization) rejects any
/// raw
///   byte at/past this.
inline constexpr std::size_t k_arm_item_count = 1;

}  // namespace unbound
