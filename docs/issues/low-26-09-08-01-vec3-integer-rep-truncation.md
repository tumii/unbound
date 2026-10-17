# vec3 normalized()/magnitude() truncate for integer reps

Area: core
Where: common/vec3.hpp normalized(), magnitude()

Component-wise division on an integer-rep `mp_units::quantity` (e.g. `ExactSpeed`) is integer division, so `normalized()` of a real velocity collapses to `{0,0,0}`. Current callers use double reps (the two railgun callers convert first). Add a `static_assert`/deleted overload rejecting integer reps, or a specialisation that promotes.
