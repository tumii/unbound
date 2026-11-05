# Side view: gun heading swings out of the slice at steep cursor angles

Area: weapons
Where: weaponAim, weaponAimOf, WorldState::constraint, view_yaw

In side view (`view_yaw` = the slice direction) a cursor steeply up or down behind that direction lands on the steep band's one discontinuity, so the gun's heading swings out of the slice between 75 and 85 degrees; `weaponAim` cannot see the side-view constraint (it lives on `WorldState::constraint`). Fix: thread the session's optional slice into `weaponAim`/`weaponAimOf` and every caller (launch bases, `spawnFromBasis`, `world_step`, the action-gate check, `preview/grapple_aim`, both renderers via `FrameScene`) and blend toward the slice end nearer the target. Making `view_yaw` face the cursor was tried and rejected: the sim reads `view_yaw` for wall ride, melee yaw, placement and launch bases.

Sim half done; drawing in PLAN-side-view-aim-draw.
