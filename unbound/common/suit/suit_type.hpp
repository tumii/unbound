/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace suit {

/// \brief The three armor classes; values are wire bytes and must not be reordered.
enum class SuitType : U8 {
    k_light = 0,
    k_medium,
    k_heavy,
    //
    k_count  ///< sentinel for size check (must stay last); never a valid suit
};

}  // namespace suit
}  // namespace common
}  // namespace unbound
