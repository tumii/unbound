# Housing mesh: silent fold fallback, build-time margin

Area: render-3d
Where: `src/unbound/render/mount_mesh.hpp` (`buildThrusterHousingMesh`, its grid-shift search), `src/unbound/animation/thruster_firing.hpp` (`suitExhaustRays`)

- [ ] (a) `buildThrusterHousingMesh` tries up to 27 grid shifts and, if none is fold-free, silently returns the one with the fewest folded triangles; nothing reports whether a shipped housing falls back, and the search can hide sub-cell features (as the pack shell's, issue 26-10-20-06).
- [ ] (b) `buildSuitMeshes` takes about 0.87 s on the heavy (limit 1 s): every housing call rebuilds `buildThrusterClearance` inside `suitExhaustRays`, and the shift search can multiply the surface-nets cost. Cache the clearance per suit if the margin is needed.
