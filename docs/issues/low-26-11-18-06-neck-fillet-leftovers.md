# Neck fillet: double ridge from behind, contract sentence, start-up cost

Area: render/suit mesh
Where: render/neck_form.hpp/.cpp (`neckFormOutsideMm`, `k_neck_fillet_*`); render/suit_mesh.hpp yoke clause; render/core_beard.cpp drape freeze; renderer3d_impl.cpp `buildSuitMeshUpload`

Done when each item below is fixed, accepted in playtest P-REN-101 or pinned.

- [ ] (a) From straight behind on the light and medium undersuits the fillet shows as a second bright band above the yoke's rear edge with a groove between them, from the neck to the shoulder; on the heavy from rear-above it reads as a roll on the slab (ridge, flat strip, then the slab's own rounded edge). Wanted: the ridge's rear flank runs into the yoke's rear edge as one rounded surface.
- [ ] (b) MERC and DEEP heavy from straight behind: two low crests still flank the neck with the yoke top lower between them (read as ridge ends, not ears); the cap's neck end carries a short hard highlight in clay from above.
- [ ] (c) The headers call the fillet a "smooth union" of width `k_neck_fillet_blend_mm` but never name the formula; `NeckFormSuitMeshTest.NothingIsAddedBehindTheNeck`'s half-blend filter rests on the polynomial smooth minimum `min(a,b) - max(k-|a-b|,0)^2/(4k)` (about 0.2 mm of slack). State it in `neck_form.hpp`.
- [ ] (d) Each yoke base mesh now evaluates the helmet sweep (140 shell calls per sample near the cone, uncached): 190 to 340 ms per mesh in fastbuild against 14 to 26 before, up to nine at client start-up, and the CORE beard's drape pays it again. Not timed in an optimised build.
- [ ] (e) The CORE beard's freeze rule turns on thresholds crossed by fractions (chord 0.899 against 0.9); the heavy's outermost strand is the only one the "Clear" clause can catch frozen, and a later change to the look rig, helmet or yoke can trip it again (it did at the fillet's first sink value).
- [ ] (f) On the CORE skin `TheFilletRisesBesideTheNeck` would pass if a muscle already rose there without the form; not checked.
- [ ] (g) The scene script `generated/sv/neck-fillet/shots.sh`'s `quarter_down` shots cannot show the fillets (the helmet covers them from the front); the camera positions predate the neck bend.
