# Kinematics reaches the whole world target for one type

Area: dependency structure
Where: unbound/kinematics/BUILD.bazel (`:deployable`), scripts/check_structural_deps.sh assertion 10

`//unbound/kinematics:deployable` needs only `StructurePrimitive` for `deployableSolid`, but `//src/unbound/world` is one target that also holds `map_data`, so kinematics carries the map library in its closure and assertion 10 has to allow all of `//src/unbound/world`. Nothing stops a later kinematics include of `map_data.hpp`; "never the map" is a comment in `scripts/dependency_rules.txt` only.

- [ ] Split `StructurePrimitive` (and what it needs) into its own world target, depend on that from `kinematics:deployable`, and narrow assertion 10 to it.
