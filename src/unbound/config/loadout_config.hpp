/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <string_view>

#include "src/unbound/config/game_config.hpp"
#include "unbound/game/loadout.hpp"

// The bridge between the `loadouts` config domain (plain strings, so `config` stays free of a
// `physics` dependency) and unbound/game/loadout.hpp's `Loadout`, in the `app` namespace;
// the config reader and writer and the model shot share its token mapping.
// ISSUE 26-10-21-09 loadout_config: stale comments and namespace after the move to config
namespace unbound::app {

/// \brief Fills the `loadouts` domain's eight per-loadout `EnumField` choice lists (suit, melee,
///   weapon_1/2/3/4 position, arm weapon) from the game's own tables (the suit table
///   `suit::k_suits`, unbound/common/weapon/weapon_table.hpp). Call once at startup before the
///   schema is used
///   (config dir seeding, `/schema`, any parse of a `.loadouts.cfg` file). Idempotent: recomputes
///   the same lists from the same constant tables every call.
/// \detail Suit choices are every `suit::k_suits` row's `name`, in table order (today
///   `light`/`medium`/`heavy`). Each of the four numbered positions'
///   choices is the SAME list (a position carries no size of its own):
///   `none` plus the `weapon::name` (unbound/common/weapon/weapon_table.hpp -- a lowercase
///   snake_case
///   token, e.g. "disc_launcher_s", NOT `weapon::WeaponDescription::name`'s capitalized display
///   text) of every `weapon::k_weapons` row whose own catalogue category is NOT melee, in table
///   order, excluding an arm throwable (`weapon::isArmThrowable`) and `k_none` (`none` already
///   covers "empty"). Filtering by what actually fits a suit/position happens in the loadout screen
///   (`weaponFitsLoadout`), not in this schema. The melee choices are
///   every `weapon::k_weapons` row whose own catalogue category IS melee, in table order (today:
///   `sword`, `shock_baton`, `speed_lance`, `buckler`) -- no `none` entry, the melee slot may never
///   sit empty. The arm weapon's choices are `none` plus every `weapon::k_weapons` row that is
///   `arm_only` or whose own category is small (the arm slot's own fixed capacity), in table order:
///   the railgun
///   (`arm_only`) plus every small-category weapon (a chaingun S...); never a side arm.
void installLoadoutChoices();

/// \brief A loadout's config tokens: the `loadouts` domain's per-loadout fields other than its
///   name, as plain strings.
struct LoadoutTokens {
    std::string suit;
    std::string melee;
    std::string weapon_1;
    std::string weapon_2;
    std::string weapon_3;
    std::string weapon_4;
    std::string grenade_chassis;
    std::string grenade_payload;
    std::string arm_item;
    std::string arm_weapon;
    [[nodiscard]] bool operator==(LoadoutTokens const&) const = default;
};

/// \brief `tokens` as the sim's `Loadout`, by exactly the mapping `loadoutFromConfig` documents
///   (unknown suit token -> `k_light`, unknown weapon or melee token -> `k_none`, grenade
///   chassis/payload through `armThrowFromNames`, `arm_item` through `armItemFromToken`,
///   `arm_weapon` read only for `arm_item = weapon`, where a token that is unrecognized, `none`,
///   an arm item or does not fit the arm slot reads as `k_railgun`), then `sanitizeLoadout`; the
///   result always satisfies `validateLoadout`. Pure.
[[nodiscard]] Loadout loadoutFromTokens(LoadoutTokens const& tokens);

/// \brief `loadout`'s tokens, exactly as `loadoutToConfig` writes them (the grenade
///   chassis/payload name the arm weapon when it is an arm throwable, `weapon::k_default_arm_throw`
///   otherwise; `arm_weapon` is `none` unless the arm item is `k_weapon`). `loadoutFromTokens` of
///   the result is `loadout` for every `loadout` satisfying `validateLoadout`. Pure.
[[nodiscard]] LoadoutTokens loadoutTokens(Loadout const& loadout);

/// \brief The `i`-th (1-based) loadout, read out of `config` as the sim's `Loadout`: the suit,
///   melee and weapon-slot token fields (`weapon::name`) mapped through the tables (a suit token is
///   recognized iff it is exactly a `suit::name`, case-sensitive, via `suit::suitFromName`; an
///   unrecognized suit token reads as `k_light`, an unrecognized weapon or melee token as
///   `k_none` -- `sanitizeLoadout` below then repairs an empty melee slot back to `k_sword`, the
///   blade, per its own rule), the grenade chassis/payload fields mapped
///   through `armThrowFromNames` to one arm throwable (a token no arm throwable's behavior/payload
///   has reads as `k_bouncy`/`k_explosive`), `arm_item` through `armItemFromToken`, and
///   `weapons[InventorySlot::k_arm]` from those through `setArmChoices`, then passed through
///   `sanitizeLoadout` so the result always satisfies `validateLoadout` even for a hand-edited or
///   ill-fitting file. `arm_weapon` is read only for `arm_item = weapon`: a token that is
///   unrecognized, `none`, an arm item or does not fit the arm slot (a side arm, a medium or large
///   weapon) reads as `k_railgun`, not as an empty slot as a numbered position's mismatch does.
///   For any other `arm_item`, `arm_weapon` is ignored. Equal to `loadoutFromTokens` of the
///   loadout's fields.
/// \pre `1 <= i && i <= 9`.
[[nodiscard]] Loadout loadoutFromConfig(GameConfig const& config, int i);

/// \brief Writes `loadout` (suit, melee, weapon-slot, grenade chassis/payload, arm_item and
///   arm_weapon config tokens) and `name` into the `i`-th loadout's fields of `config` -- the
///   grenade chassis/payload are the behavior and payload names of the arm weapon when it is an
///   arm throwable, of `weapon::k_default_arm_throw` otherwise -- as the
///   same tokens `loadoutFromConfig` reads back -- so a `loadoutToConfig` followed by
///   `loadoutFromConfig` on the same index is the identity for every `loadout` that satisfies
///   `validateLoadout`.
/// \pre `1 <= i && i <= 9`.
void loadoutToConfig(GameConfig& config, int i, std::string_view name, Loadout const& loadout);

/// \brief The `i`-th loadout's display name: its `name` field, or "Loadout `i`" when that field is
///   empty.
/// \pre `1 <= i && i <= 9`.
[[nodiscard]] std::string loadoutName(GameConfig const& config, int i);

}  // namespace unbound::app
