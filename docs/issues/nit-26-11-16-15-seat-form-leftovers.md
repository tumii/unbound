# Seat form leftovers

Area: render-3d, suits
Where: `src/unbound/render/seat_form.hpp` (`seatForm`, `seatJoinOutsideMm`, `seatJoinBounds`), `src/unbound/render/core_muscle.hpp`

Seen by the art critic and the reviewer on `generated/sv/seat-form/after2/`. Done when each is fixed or accepted.

- [ ] (a) MERC and DEEP heavy: the hip ball's crown stands about 14 mm above the cheek (cheek vertical radius about 85 mm, capped by the stow floor, against the ball's 108 mm); the 6 mm fillet (`k_seat_hip_blend_mm`, capped by the DEEP tassets' column clearance) softens but does not close it (`after2/merc/heavy/side_clay` (650–665, 305–340)). Needs the stow floor or the box model to move.
- [ ] (b) DEEP heavy: the outer main trunk's root sits under the tasset's rear upper corner with slivers beside it (`after2/deep/heavy/quarter_shaded` about (755–800, 335–365)).
- [ ] (c) CORE's pelvis skin unites the plain seat form, the plated base the filled one; the plan named the seat form for both. Decide whether CORE wants the fillet.
- [ ] (d) `seatJoinBounds` claims the solid grows by at most `k_seat_hip_blend_mm / 4`; that is a drop in value, so along a long axis the solid can reach about 7 mm past the ellipsoid on the light.
- [ ] (e) Taste: on plated suits the cheek's lower third curls under to the thigh (`after2/*/medium/low_*`); the pelvis's tapered underside hangs below the gluteal fold as a third lump (crotch follow-up).
