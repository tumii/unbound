# clearanceAlong recomputes structure bounds on every call

Area: world (overlays)
Where: `src/unbound/world/jet_clearance.cpp` `clearanceAlong`

`clearanceAlong` calls `structureBounds` for every structure on every call to build its span list (laser and ballistic previews). On a 6 s bench with 1352 structures that is 15.2 M calls, 28 % of the bench's instructions on the overlays worker (`generated/probe/broadphase-2/`). Cheap answer: a per-map bounds cache computed once at load, read here instead of recomputing.
