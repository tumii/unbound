# Jet trails: blunt open ends read as hoops and bands

Area: render, jet trails
Where: src/unbound/render/jet_trail.hpp `jetTrailSegments`; the trail draw in `renderer3d_impl.cpp` (`render.jet_trails`, `addTranslucentFrustumSide`)

Every trail is a hard-edged translucent tube with full-radius open ends. A short burst (a light suit sputtering on low energy) reads as a floating hoop of two stacked drums with visible rims; on the medium and heavy each pod's trail starts and ends at its own height, so the column shows hard horizontal bands and reads as stacked glass pipes rather than one contrail (stills `generated/sv/jet-trails/column/light/{3000,5000,8000}`, `medium/3000`). A soft-edge shader is the planned follow-up. Done when trail ends fade out instead of cutting off, or the developer accepts the look in P-REN-107.
