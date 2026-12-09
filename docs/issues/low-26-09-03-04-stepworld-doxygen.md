# Complete the projectile-resolution Doxygen and the scene trace for mines

Area: docs
Where: resolveProjectileCollisions (src/unbound/physics/projectile.hpp); scene trace (tools/scene_viewer/scene_runner.cpp)

Done when the neighbouring physics docs and the trace state each point below.

- [ ] (e) `resolveProjectileCollisions` says a mine's proximity is gated on motion but no mine projectile reaches it (the sentence was not located in the current header: find it or close this point); the scene trace prints body `mine` for a thrown mine (say what it should print). Fix the wording/trace.
