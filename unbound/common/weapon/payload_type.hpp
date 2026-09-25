#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief What a hit does, independent of what carries it (\ref ProjectileType or melee)
enum class PayloadType : U8 {
    k_none = 0,
    k_explosive,
    k_kinetic,
    k_shock,
    //
    k_count  ///< sentinel for size check (must stay last)
};
}  // namespace weapon
}  // namespace common
}  // namespace unbound
