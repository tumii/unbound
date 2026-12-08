# Carved boot leftovers

Area: render (mesh suits, boots)
Where: `src/unbound/render/boot_form.cpp` (`buildCarvedBootMesh`, `bootSolidOutsideMm`), `src/unbound/render/boot_form.hpp`, `src/unbound/render/suit_mesh.cpp` (CORE skin ring of a carved boot)

- (a) Start-up: carved boots add about 2.1 s to the medium MERC suit mesh at ultra (2.6-2.8 s against 0.58 s uncarved) and about 0.8 s to the heavy MERC at high, about 2.8 s in all at ultra; the 27-shift search on MERC's eight-sided section seems to walk many shifts before a fold-free one (not profiled). `suit_mesh_test` needs `timeout = "long"`.
- (b) MERC's carved boot shades its facets softly with rounded, highlighted edges instead of flat faces; in 1080p close-ups the creases wobble, with a comb of ticks along the heavy's inner socket edge on the sole side and a small sawtooth on the toe silhouette (`generated/sv/carved-heel-boots/close/team0/*`, `extra/team0/heavy_under_clay/100.png`). `k_ultra` does not help.
- (c) The heavy: a narrow mottled ridge with bright single pixels where the inner and outer scoops of one boot meet, on every faction (`extra/team2/heavy_under/100.png`).
- (d) CORE: the lattice stretches into streaks on the cut face beside the orb (`close/team1/medium_heel_rear/100.png`, `extra/team1/medium_under/100.png`).

Done when (a) is brought under about 1 s or accepted, (b) MERC's facets light flat with straight edges, and (c) and (d) are smooth.
