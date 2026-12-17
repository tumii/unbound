/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

/// \file
/// \brief An agent's gender as plain data: its config tokens and the rule for agents no identity
///   announces (bots).
namespace unbound {
inline namespace common {

/// \brief Which body and voice an agent is drawn and voiced with. Presentation only: no sim rule,
///   snapshot field, hitbox, hold table or tuning value reads it. The enumerator's value is the
///   byte the identity messages carry (`k_player_info`, `k_roster`, `k_roster_batch`).
enum class Gender : std::uint8_t { k_male = 0, k_female = 1 };

/// \brief How many `Gender` values there are; a wire byte at or above it is invalid.
inline constexpr std::size_t k_gender_count = 2;

/// \brief `gender`'s config token: "male" for `k_male`, "female" for `k_female`. Pure.
/// \pre `gender` is a declared enumerator.
[[nodiscard]] constexpr std::string_view genderName(Gender gender) {
    return gender == Gender::k_female ? std::string_view{"female"} : std::string_view{"male"};
}

/// \brief The `Gender` whose `genderName` equals `name` exactly (case-sensitive, no trimming);
///   `std::nullopt` for every other text, "", "Male", "FEMALE", "f" and "female " included. Pure.
[[nodiscard]] constexpr std::optional<Gender> genderFromName(std::string_view name) {
    if (name == genderName(Gender::k_male)) {
        return Gender::k_male;
    }
    if (name == genderName(Gender::k_female)) {
        return Gender::k_female;
    }
    return std::nullopt;
}

/// \brief The gender of an agent no identity announces (a bot): `k_female` for an odd
///   `agent_id`, `k_male` for an even one (0 included). Total, pure.
/// \detail Agent ids are minted sequentially, so bots spawned together alternate.
[[nodiscard]] constexpr Gender botGender(std::uint64_t agent_id) {
    return (agent_id % 2U) == 1U ? Gender::k_female : Gender::k_male;
}

}  // namespace common
}  // namespace unbound
