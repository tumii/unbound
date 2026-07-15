# Coding guidelines

Short and enforced. The default house style is fine; these are the deviations
and hard rules that matter to the maintainer.

## Language & idiom

- **C++20.** Use it: `std::clamp`/`std::min`/`std::max` over hand-rolled `if`
  chains, ranges/algorithms over manual loops where they read cleaner,
  structured bindings, `std::optional` for "maybe a value", `[[nodiscard]]`
  where ignoring a result is a bug.
- **No runtime polymorphism unless strictly necessary.** Prefer compile-time
  dispatch (templates / CRTP, as with `step<Suit>`). Runtime `switch` on a
  small enum at the call site is preferred over a virtual hierarchy. The
  `Channel` interface is the deliberate exception (genuine runtime transport
  choice).
- **References and `std::optional`/`std::variant` over pointers.** A raw pointer
  means "nullable, non-owning, and I mean it" — not "I didn't want to type `&`".
  Owning = value or smart pointer; nullable-optional = `std::optional`;
  by-ref-out-param = pointer *only* when the call site benefits from the `&`
  being visible (the existing `T* out` convention), otherwise return a value.
- **Prefer immutability**: `const` by default, `constexpr` where possible.
- **Separate data from algorithm.** Plain data (enums, POD structs, tables)
  belongs in its own leaf header, apart from the functions that operate on it,
  so neutral consumers can name the data without pulling in — or cycling through
  — the algorithms. E.g. `ProjectileKind` lives in `projectile_kind.hpp`;
  `projectile.hpp` adds the step/collision functions on top, and `events.hpp`
  names the enum in a `FireEvent` with no include cycle. Reach for this the
  moment a type needs strong typing across a dependency edge that would
  otherwise cycle — never downgrade to a raw `int`/`uint8_t` to dodge an
  include.

## Simulation invariants (do not break casually)

- `stepWorld` is **pure and deterministic**: same (state, input, map) → same
  result. No wall-clock, no RNG, no I/O inside it. Time is the affine
  `TickPoint`; never add two timestamps.
- Authoritative state is **fixed-point** (int mm / mm-s). Rounding happens at
  the boundary; render/camera code is untyped and crosses via the explicit
  helpers in `core/units.hpp` — do not push mp-units types into render code.
- **mp-units:** wrap every quantity in a named `UnitNameRepType` alias (e.g.
  `MilliMeterF64`), never spell `mp_units::quantity<...>` inline. Add the alias
  in `core/units.hpp` the first time a unit/rep combo is needed.

## Conventions

- **Naming** (clang-tidy): functions `camelBack`; types `CamelCase`; variables/
  params `snake_case`; constants `k_snake_case`; private members `m_snake_case`.
- **Verification:** unit tests (gtest `*_test.cc`) are the safety net — add/adjust
  them with logic changes. Do **not** self-verify visual/gameplay changes by
  launching the binary or screenshotting; ask the user to playtest.
- **Tuning constants** (balance numbers) are hand-edited between sessions —
  never silently revert one; check for stale test pins when touching nearby.
- **Data, one source of truth.** Values shown in UI/tools (suit stats, etc.)
  must read from the game's own tables, never be duplicated.
- Keep game **events** flowing through the sim, not buried in render code — the
  event stream is what stats and sounds will consume.
