# Heavy shell plates read as one slab; light ankle cuff

Area: render-3d
Where: `src/unbound/render/plate_mesh.hpp` (`buildShellPlate`: standoffs, two layers), `src/unbound/render/suit_mesh.hpp` (`k_shin`: heavy shin shell, greave and chevron stack bottom at `b`; `k_chest`: the heavy's chest shell); shots in `generated/sv/armor-4-shins/` (`extra/heavy_shin_graze`, `extra/light_ankle_close`)

Art review of the shin and chest armour. Done when each item is fixed or accepted; (a) and (e) share their cause in `buildShellPlate`.

- [ ] (a) [heavy shin plate] The plate does not read as separate on dark posts from the front, side or a grazing angle: the posts are 2-3 px specks of near-black on dark navy, and the double layer reads as one plate with a raised, stair-stepped middle panel. Design language §3.6 asks for visible standoffs. The boot plate's two layers do read.
- [ ] (b) [heavy shin plate, front] The plate is straight-sided and wider than the thigh (a bucket gaiter), against the plan's "the plates follow the leg's taper".
- [ ] (c) [light, ankle] A near-black notched cuff shows between the greave's bottom edge and the boot, and thin dark slivers (the lowest chevron's wing ends) hang from the greave's back corners: the greave and the chevron stack end at the ankle joint `b` (90 mm) while the light's boot top reaches only 92 mm, so the undersuit ankle shows between them. Fix needs a plan decision (stack bottom at the boot top, or a taller light boot).
- [ ] (d) [taste, every suit] The top shin chevron stands forward of the leg over the knee as a fin instead of hugging it.
- [ ] (e) [heavy chest shell, every view] The two-layer chest shell reads as one flat dark rectangle: the layers are 3 mm apart and the dark posts sit 15% in from the plate's edges, behind it. The shell already fills the full-inflation envelope, so it cannot grow or stand further out; showing the posts needs a larger inset, edge posts or a narrower shell. Shots: `generated/sv/armor-6-chest/r2/torso/heavy/front_1m5`, `r2/extra/heavy/chest_three_quarter`.
