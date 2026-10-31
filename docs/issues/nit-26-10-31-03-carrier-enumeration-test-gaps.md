# Carrier enumerations: side-arm coverage of the mount list and slot order untested

Area: animation
Where: `src/unbound/animation/arm_layout_test.cc`, `src/unbound/animation/tube_hold_test.cc`, `src/unbound/animation/arm_layout.cpp` (`stowsOn`, `handMountViolations`), `unbound/game/loadout_stats_test.cc`

`handMountViolations` promises the side-arm carrier, but the moved-grip test only checks the filter on larger carriers, so dropping the side-arm pairs would pass. `tubeSlotGuns` promises the weapon table's order; its test sorts first. The moved-grip test's non-empty carrier lists hold by a hold value no header promises, so a retune can turn them red. The explicit `k_large` conditions in `stowsOn` and `handMountViolations` are dead beside `carrierTakes`. `CapacityPipRowsTest.SidearmsBorrowBiggerRowsLowerPositionFirst` pins rows of an array `capacityHolds` rejects.

Done when the side-arm carrier and the slot order are tested and the dead conditions and the unreachable pip row case are gone.
