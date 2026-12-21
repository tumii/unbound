/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>

namespace unbound {

/// \brief `s` as a JSON string literal, quotes included.
/// \detail Escapes `"`, `\` and every byte below 0x20; other bytes pass through unchanged. An
///   empty `s` gives `""`. Pure.
[[nodiscard]] std::string jsonString(std::string const& s);

}  // namespace unbound
