# Pouch Doxygen, test gaps and ArmPouch placement

Area: docs
Where: resetWorld, removeAgent, addAgent; ChangeToALargerCapacityKeepsTheCountAndTheRunningRefill, server item-change test, session smoke; ArmPouch (arm.hpp)

Done when pouch behaviour is documented and tested and ArmPouch sits in a data header.

- [ ] (a) `resetWorld`/`removeAgent` Doxygen do not say they erase pouch records; `addAgent` does not say it keeps `arm.items_ready` (the server tests rely on it). Document.
- [ ] (b) `ChangeToALargerCapacityKeepsTheCountAndTheRunningRefill` changes no item (name misleads); the server item-change test does not assert the refill; the session smoke is timing-based (1 s held throw, spin-up constant) and runs in roam; the "r <= 0 gives full" branch is dead for every current item; the flag-carrier clause is untested.
- [ ] (c) `ArmPouch` (plain data) sits in `arm.hpp` beside algorithms; move it to a data header if the module split wants it.
