# Gate runtime 2D/3D backend switching to solo or 2D-clamped servers

Area: render-3d
Where: backend switch (X key); GameHost re-clamp

Runtime 2D<->3D backend switching works (X cycles side-3D <-> side-2D; hosts re-clamp their session on X) but is parked with a narrowed design: availability only in SOLO play, or when the SERVER was started in 2D/clamped mode (forcing every client onto that slice; clients may still render 3D there). When resumed, add that gating; the host-side X-re-clamps-the-session behaviour is superseded by it.
