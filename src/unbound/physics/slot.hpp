#pragma once

namespace unbound {

/// \brief Suit weapon-slot categories, per "csvs/unbound - loadout.csv": melee (cc) and sidearm
///   (sa) are always available; small (s)/medium (m)/large (l) are the "default" weapon sizes,
///   gated by armor class.
/// \detail Lives in its own header (not suit.hpp or weapon.hpp) because both of those need it: a
///   suit declares which slots it has, a weapon declares which slot it needs, and neither should
///   depend on the other to get this enum.
enum class SlotCategory {
    k_melee,
    k_sidearm,
    k_small,
    k_medium,
    k_large,
};

/// \brief Whether a slot of category `available` can hold a weapon whose own category is
///   `required`.
/// \detail Declaration order of SlotCategory doubles as a capacity ranking: a slot of category
///   `available` can hold any weapon whose own category is <= `available` (a large slot can also
///   take a small weapon; a small slot can't take a large one). melee/sidearm aren't really
///   "smaller" militarily, but they sit lowest on the same ranking for this prototype's simplified
///   check.
constexpr bool slotMeetsCapacity(SlotCategory required, SlotCategory available) {
    return static_cast<int>(available) >= static_cast<int>(required);
}

}  // namespace unbound
