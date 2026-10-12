# Wire positions not range-checked everywhere

Area: netcode
Where: src/unbound/sync/serialization.cpp (snapshot positions); position adds in the sim; `k_max_wire_attach_offset_mm`

`decodeGameEvents` rejects event positions beyond `k_max_wire_attach_offset_mm`, but other wire-supplied positions are still unchecked, so a hostile or corrupt value can overflow an integer add such as `position + attach_offset`.

- [ ] (a) Range-check snapshot positions at decode in `sync/serialization.cpp` with the same bound.
- [ ] (b) Make position adds saturating or checked (sim code; needs a sim-change plan).
- [ ] (c) `k_max_wire_attach_offset_mm` now also bounds positions; rename it.
