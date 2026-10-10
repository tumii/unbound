# Protector mine predicates and arm pouch extension

Area: weapons
Where: armPlaces, armCarriesMines (k_grenade, k_protector); src/unbound/physics/weapon.hpp Protector static_assert(pouch_reload == 5 * k_grenade_reload_ns)

Protector mine predicates and arm pouch extension. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) armPlaces vs armCarriesMines disagree for grenade+protector: `armPlaces(k_grenade, k_protector)` is false but `armCarriesMines(k_grenade, k_protector)` is true: an impossible, asymmetric combination. Make the two predicates agree (a k_placed weapon includes the protector) and test the pair.
- [ ] (b) Arm pouch extension for grenade, railgun, grapple, protector reloads: Add an "arm pouch" extension for the grenade, railgun, grapple and protector reloads. The protector's `static_assert(pouch_reload == 5 * k_grenade_reload_ns)` repeats `Protector::min_grenade_slots` as the literal 5.
