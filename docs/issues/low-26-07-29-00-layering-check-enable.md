# Enable layering_check (fmt module layering, missing BUILD deps)

Area: build/hygiene
Where: fmt (via mp-units); .bazelrc; sync:serialization, net:messages, physics:sim BUILD deps

Done when `bazel build --features=layering_check //...` passes and the feature is on in `.bazelrc`.

- [ ] (a) `--features=layering_check //...` fails immediately (even `//src/unbound/physics:types` alone) because `fmt`, pulled in via mp-units, does not declare its transitive STL includes (`<string>`, `<new>`, ...) as module deps of its own target. Needs a patched/hermetic `fmt` build; then enable the feature in `.bazelrc`.
- [ ] (b) `--features=layering_check` fails widely on main; e.g. `sync:serialization`, `net:messages`, `physics:sim` lack core/world deps. Declare the missing deps (also blocked on fmt's own module layering, see the hermetic fmt item).
