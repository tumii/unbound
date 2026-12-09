# Projectile, tracer and rail-beam doc/test nits

Area: docs
Where: drawTracer (renderer3d_impl.cpp); render headers

Done when each item below is fixed.

- [ ] (d) mp-units types (`Vec3Point`, `TickPoint`, `MilliMeterF64`) in render headers (against GUIDELINES); the 3D tracer uses max(tapered radius, floor) instead of `projectileTrailRadiusMm` per sample; hover-mine heads are not floored.
