/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// this header holds convenience shorthands for fundamental types
// note that we guarantee bit sizes for portability (float/double do not)

namespace unbound {
inline namespace common {

using F32 = float;
static_assert(sizeof(F32) == sizeof(std::int32_t));

using F64 = double;
static_assert(sizeof(F64) == sizeof(std::int64_t));

using I8 = std::int8_t;
using I32 = std::int32_t;
using I64 = std::int64_t;

using U8 = std::uint8_t;
using U32 = std::uint32_t;

}  // namespace common
}  // namespace unbound