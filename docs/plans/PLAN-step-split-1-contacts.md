# PLAN-step-split-1-contacts: the body's surface resolution out of step()

Status: done (merged; kept only for its Series section, which the later plans of the step-split series cite; deleted with the series' last plan)

## Series

`step()` (`src/unbound/physics/physics_world.cpp`, about 1435 lines at 8041898) is split into phase functions in five plans, run one after another (each edits `physics_world.cpp` and `physics_world.hpp`, so none runs in parallel with another):

1. **step-split-1-contacts** (this plan): integration of the position and every surface contact.
2. **step-split-2-drive**: move keys, tick-start support, jet, gravity share, jump, dash, flag-carry load; `AuthoredActions` into its own header.
3. **step-split-3-hand-weapons**: slot switch, slot cooldowns, magazines and reload, fire, melee.
4. **step-split-4-arm-vitals**: energy pool, shield regen, overcharge, arm pouch, arm commit/launch/cut/throw, grapple carry.
5. **step-split-5-action-ledger**: one shared helper for the repeated late / in-time authored-action pattern (behaviour-neutral).

Every move plan obeys the same guard: **a pure move**. The moved expressions keep their text and evaluation order, `kernel_identity_test` passes with the pinned `k_kernel_identity_hash`, and no `*_test.cc` file is edited in the move commits. A bug found on the way goes into the hand-off, not into a fix. After plan 4, `step()` keeps the phase order, the held-body override, the output assembly, the debug and presentation samples and the action record.

