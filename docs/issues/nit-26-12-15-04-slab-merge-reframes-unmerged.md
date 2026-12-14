# Slab merge re-emits unmerged slabs in the group's first frame

Area: maps (classic import)
Where: `maps/tools/interior_slabs.py` (`_merged`)

`_merged` groups boxes whose normals agree within 1e-3 per component and whose plane offsets agree within 1 cm, then re-emits every box of a group in the first member's frame, merged or not.
An unmerged slab can thus move up to 1 cm along its normal and about 1e-3 times its distance from the local origin within the plane; only merged boxes should change. Coplanar BSP faces usually share one exact plane, so the shift is likely zero in practice.

Done when a slab that merges with nothing is emitted unchanged.
