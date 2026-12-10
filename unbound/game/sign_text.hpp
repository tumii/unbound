/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/common/sign_content.hpp"

namespace unbound {
inline namespace game {

/// \brief Most characters per line of a wrapped weapon or suit name.
inline constexpr std::size_t k_sign_wrap_columns = 14;

/// \brief `name` with every non-ASCII UTF-8 sequence and every other byte outside 0x20..0x7E made
///   one space, wrapped greedily at spaces to at most k_sign_wrap_columns characters per line.
/// \detail Runs of spaces separate words and print as one space. A one-character word is bound to
///   the word before it (when there is one), the pair wrapping as one word. A word or bound pair
///   longer than k_sign_wrap_columns stands alone on its own line, unbroken (no table name has
///   one; the rule is defensive). Empty for a name with no word. Pure.
[[nodiscard]] std::vector<std::string> wrapSignName(std::string_view name);

/// \brief The lines a sign shows, top to bottom, every line printable ASCII (0x20..0x7E).
/// \detail Per `content.source`:
///   - k_text: `text` split at '\n' (an empty segment gives an empty line).
///   - k_weapon_name / k_suit_name: a non-empty `text` first, as one line (a prefix), then the
///     table's display name (`weapon::displayName`, `suit::displayName`) as `wrapSignName` wraps
///     it (a one-character size suffix such as "S" never starts a line unless it is the name's
///     first word).
///   - k_weapon_stats: for a melee-category weapon, `meleeStatLines(weapon)`. Otherwise, when
///     `weapon::describe(weapon).firing.pellets > 0`, from `weaponStats(weapon)` in this order,
///     each only when its value is > 0 (for DPS and SPLASH DPS the rounded value): "DPS
///     <round(dps)>", "SPLASH DPS <round(splash_dps)>",
///     for `pouch_refill_s > 0` (the railgun) "HITS <l>/<m>/<h>" (`hits_to_kill`, slash-joined)
///     and "REFILL <round(pouch_refill_s)> S", "PER HIT <round(shot_damage)>",
///     "SHOTS/S <shots_per_second, one decimal>", "SPEED <round(muzzle_speed_kph)> KM/H",
///     "SPLASH <splash_radius_m, one decimal> M", "MAGAZINE <magazine>, RELOAD
///     <magazine_reload_s, one decimal> S" (one line, when magazine > 0). Any other weapon gives
///     no lines.
///   - k_suit_stats: six lines from `loadoutStats(defaultLoadout(suit))`: "ARMOR <armor_max>",
///     "SHIELD <shield_max>", "ENERGY <energy_max>", "REGEN <energy_regen_per_s>/S",
///     "MASS <round(mass_kg)> KG", "WEAPONS <weapon_slot_count>".
///   `round(dps)` and `round(splash_dps)` are `shownDps`; every other `round` is `llround`; both
///   round an exact tie half away from zero.
///   Each non-ASCII UTF-8 sequence of a table string becomes one space; any other byte outside
///   0x20..0x7E becomes a space too. Pure.
/// \pre content.source == k_text implies non-empty text; a name source's non-empty `text` is
///   printable ASCII without '\n'; a stats source's `text` is empty; the weapon sources imply
///   weapon != k_none and a valid weapon; the suit sources imply a valid suit (< k_count).
[[nodiscard]] std::vector<std::string> signLines(SignContent const& content);

}  // namespace game
}  // namespace unbound
