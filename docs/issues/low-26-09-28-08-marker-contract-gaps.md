# Marker contract gaps: basis vs protector, dead agent blocking beam

Area: physics
Where: deployPlacement, stepMarker

The action-gate test cannot tell the marker basis from the protector's on a flat floor (`deployPlacement` does not state how kinds differ); `stepMarker` does not say whether a dead or spawn-held agent first on the ray blocks the beam from a live enemy behind it.
