# Deployable/mine physics doc, include and test nits

Area: build/hygiene
Where: unbound/kinematics/deployable.hpp (`livePlacedCountForArm`, the `game/arm.hpp` include); the marker tube in teamless mode

Done when each item below is fixed or decided.

- [ ] (b) `unbound/kinematics/deployable.hpp` (data leaf) includes `unbound/game/arm.hpp` only for `livePlacedCountForArm`/`armPouchTiedToPlaced` (`armCarriesMines`). Move them into an algorithm header, or accept the include. Decided: move `livePlacedCountForArm` (and `armPouchTiedToPlaced`) into an algorithm header.
- [ ] (c) A spectator who still owns a live marker sees its tube (teamless mode). Decide whether that is intended; hide it if the spectator view should be neutral. Decided: hide the tube: the spectator view is neutral.
