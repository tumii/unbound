/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound {
inline namespace common {

/// \brief Where a sign's words come from.
enum class SignSource : std::uint8_t {
    k_text,
    k_weapon_name,
    k_weapon_stats,
    k_suit_name,
    k_suit_stats,
};

/// \brief A sign's content: literal text, or a weapon's or suit's name or stats.
/// \detail `text` is read for k_text (the whole sign: printable ASCII and '\n') and, when
///   non-empty, for k_weapon_name and k_suit_name (a prefix line: printable ASCII, no '\n', at
///   most k_sign_wrap_columns characters); it is empty for the two stats sources. `weapon` for
///   the two weapon sources (never k_none); `suit` for the two suit sources. Equality compares
///   every field.
struct SignContent {
    SignSource source = SignSource::k_text;
    std::string text;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    suit::SuitType suit = suit::SuitType::k_light;

    /// \brief Field-wise equality.
    friend bool operator==(SignContent const&, SignContent const&) = default;
};

}  // namespace common
}  // namespace unbound
