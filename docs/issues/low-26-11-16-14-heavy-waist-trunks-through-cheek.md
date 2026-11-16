# Heavy waist trunks start inside the seat form's cheek

Area: render-3d, suits
Where: `src/unbound/render/thruster_root.hpp` (`thrusterRoots`, `k_waist` rule)

The heavy's two `k_waist` pods (orbs at `(±290, -190, 1411)`) root on the lower-back cast, which does not see the seat form, so their roots at `(±116, -121, 1202)` lie inside the cheek and each waist trunk emerges through the cheek's upper outer surface instead of growing from the lower back. Casting the waist roots onto parts plus seat form, as the main roots are, would fix it. Related: ISSUE 26-11-16-02 (the same trunks and the stowed small-slot gun). Done when the waist trunks leave the drawn surface at their roots.
