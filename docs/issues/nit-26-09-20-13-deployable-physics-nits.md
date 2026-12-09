# Deployable/mine physics doc, include and test nits

Area: build/hygiene
Where: unbound/kinematics/deployable.hpp (`livePlacedCountForArm`, the `game/arm.hpp` include)

Done when each item below is fixed or decided.

- [ ] (b) `unbound/kinematics/deployable.hpp` (data leaf) includes `unbound/game/arm.hpp` only for `livePlacedCountForArm`/`armPouchTiedToPlaced` (`armCarriesMines`). Move them into an algorithm header, or accept the include. Decided: move `livePlacedCountForArm` (and `armPouchTiedToPlaced`) into an algorithm header.
