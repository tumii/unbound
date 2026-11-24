# Capsule crease test cannot catch a creased side seam

Area: render tests (structure mesh)
Where: `src/unbound/render/structure_mesh_capsule_test.cc` `OnlyTheRimEdgesCrease`

The test accepts any finite `edge_mm` slot at distance 0 on a vertex lying on a rim. A side-band quad's vertical seam ends at rim vertices, so a wrongly creased seam would still pass. `buildStructureMesh`'s header says only the two rim circles carry finite `edge_mm`; the code is right by inspection (side quad flags crease the rims only).
Done when the test fails on a creased side seam, e.g. by checking that an interior point of every seam edge has no finite crease distance.
