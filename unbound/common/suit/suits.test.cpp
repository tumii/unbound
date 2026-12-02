/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/suit/suits.hpp"  // file under test

#include <gtest/gtest.h>

namespace unbound {
inline namespace common {
namespace suit {
namespace test {

static_assert(name(SuitType::k_heavy) == "heavy");
static_assert(displayName(SuitType::k_heavy) == "Heavy");
static_assert(suitFromName("heavy") == SuitType::k_heavy);

}  // namespace test
}  // namespace suit
}  // namespace common
}  // namespace unbound
