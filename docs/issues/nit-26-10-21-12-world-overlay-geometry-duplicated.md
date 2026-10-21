# World overlay geometry exists twice

Area: app
Where: `src/unbound/app/world_overlays.cpp` (`buildWorldOverlayParts`), `src/unbound/app/preview_overlays.cpp` (`buildMarkerPart`)

- [ ] The agent-beam, turret-beam and tracked-tube geometry (including the tube trimming at the agent's body) is written once for `buildWorldOverlayParts` and once for `buildPreviewOverlays`' marker part. `world_overlays` depends on `preview_overlays`, so the two cannot call each other; a small internal helper target both depend on would hold one copy. The equivalence tests (`GeometryMatchesBuildPreviewOverlaysPositionForPosition`, `PartsOfAWorldAssembleToBuildPreviewOverlaysWorldOverlays`) catch drift meanwhile.
