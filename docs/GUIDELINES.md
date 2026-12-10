# Coding guidelines

Short and enforced. The default house style is fine; these are the deviations
and hard rules that matter to the maintainer.

## Language & idiom

- **C++20.**
  Use it: `std::clamp`/`std::min`/`std::max` over hand-rolled `if`  chains.
  Ranges/algorithms over manual loops where they read cleaner, structured bindings, etc.
  Use `std::optional` for "maybe a value", `[[nodiscard]]` where ignoring a result is a bug.
- **No runtime polymorphism unless strictly necessary.**
  Prefer compile-time  dispatch (templates / CRTP). Use template-type specialized functions on call site.
  Alternatively, runtime `switch` on a small enum at the call site is preferred over a virtual hierarchy.
  The `Channel` interface is the deliberate exception (genuine runtime transport choice).
- **References and `std::optional`/`std::variant` over pointers.** A raw pointer
  means "nullable, non-owning, and I mean it" — not "I didn't want to type `&`".
  Owning = value or smart pointer; nullable-optional = `std::optional`;
  by-ref-out-param = pointer *only* when the call site benefits from the `&`
  being visible (the existing `T* out` convention), otherwise return a value.
- **Prefer immutability**: `const` by default, `constexpr` where possible.
- **Separate data from algorithm.** Plain data (enums, POD structs, tables) belongs in its own leaf header, apart from the functions that operate on it,
  so neutral consumers can name the data without pulling in — or cycling through — the algorithms.
  E.g. `weapon::ProjectileType` lives in `unbound/common/weapon/projectile_type.hpp`; `projectile.hpp` adds the step/collision functions on top, and `events.hpp` names the enum in a `FireEvent` with no include cycle.
  Reach for this the moment a type needs strong typing across a dependency edge that would otherwise cycle — never downgrade to a raw `int`/`uint8_t` to dodge an  include!

## Architecture

- source code lies under `src/unbound/`; everything is in the `unbound::` namespace
- data is separated, e.g., configs, maps, etc. (repo is its own documentation)
- Main idiom is **separation of concerns** and portability to other render/sound etc. engines.
- The core of this project are
  - physics: simulation shall work independent, deterministically
  - netcode: deterministic re-play, optimal zero-ping feel through user-authorative shot placement and local forward simulation
  - configurability via uniform web interface, runnable via linux (primary development platform) and windows (test platform with highest user count)
- working horses are audo/render2d/render3d -> these may change at any time, but are also important for testing and first impressions
- dependencies between modules must be warranted, most times, splitting out the data from the algorithm shall be enough api
- the main loop shall be only minimal orchestration, everything that can be made into separate modules shall move there

## Simulation invariants (do not break casually)

- `stepWorld` is **pure and deterministic**: same (state, input, map) → same
  result. No wall-clock, no RNG, no I/O inside it. Time is the affine
  `TickPoint`; never add two timestamps.
- Authoritative state is **fixed-point** (int mm / mm-s). Rounding happens at
  the boundary; render/camera code is untyped and crosses via the explicit
  helpers in `unbound/common/units.hpp` — do not push mp-units types into render code.
- **render3d conventions are canonical in `render3d/camera3d.hpp`'s header
  comment** — read it before touching 3D code. The one that bites: SDL_GPU
  NDC is **y-up on every backend** (SDL flips internally for Vulkan); never
  bake a y-flip into a projection matrix or shader.
- **mp-units:** wrap every quantity in a named `UnitNameRepType` alias (e.g.
  `MilliMeterF64`), never spell `mp_units::quantity<...>` inline. Add the alias
  in `unbound/common/units.hpp` the first time a unit/rep combo is needed.

## Comments

- Never use inline comments (GLSL shaders included: a field's comment goes on the line above it).
- Documentation shall happen via speaking variable names (the source is the truth)
- Use a Doxygen-style comment block over each function that has at least a \brief
- Do not over-explain simple parameter (antipattern: \par length  length in meter ; esp. if the type is already strong)
- More complicated logic shall be explained in the \detail block.
- Any preconditions/assumptions must be documented as \pre
- The doxygen documentation must suffice for another agent to write the unit test of the function.

## Conventions

- **Naming** (clang-tidy): functions `camelBack`; types `CamelCase`; variables/ params `snake_case`; constants `k_snake_case`; private members `m_snake_case`.
  Write constants as `k_snake_case` directly, never `kCamelCase`: the clang-tidy fix-it turns `kN` into `k_k_n`.
  No declaration shadows an outer one (clang-tidy reports `-Wshadow`); a nested `k_<name>` initialised from a file-scope `k_<name>` reads itself.
- **Verification:** unit tests (gtest `*_test.cc`) are the safety net — add/adjust them with logic changes.
  Never test determinism by calling a state-free function twice on the same input: the kernel-identity hashes and the replay tests hold determinism. A call-twice test is only for code with mutable hidden state (a cache whose contents depend on earlier calls, a memo, private object state, an RNG, the clock, the file system); a function-local `static const` table or a write-once value built at first use from the arguments alone (`std::call_once`) counts as state-free.
  Use the game's built-in screenshot key (`bind_screenshot`, default PrintScreen or P) to capture visual state for review.
- **Data, one source of truth.** Values shown in UI/tools (suit stats, etc.) must read from the game's own tables, never be duplicated.
- **On-disk formats have no backward compatibility in dev.** Binary/asset formats (`.map.ubd`,…) carry a single current layout — the repo (git) is the version of record.
  Do **not** add backward-compat readers for old dev files: nothing is released.
  A hand-bumped format version word that only makes a stale file fail with a clear message is fine (`.map.ubd` has one: `k_map_format_version`).
  A release pipeline will replace the dev magic with a `vXYZ` — major/minor/bugfix — stamp; that pipeline is out of scope at the moment.
- Keep game **events** flowing through the sim, not buried in render code — the event stream is what stats and sounds will consume.
- **Living plans.** `docs/plans/PLAN-*.md` hold only the forward path: as phases complete, delete their detail — the capability is described in STATUS.md (rewritten in place),
  deferred/off-path items become files in docs/issues/, and a fully finished plan is removed entirely.
  Cold-starting readers get state from TARGET/STATUS/docs/issues/GUIDELINES, never from archaeology in mostly-done plans.
  Note: TARGET.md still changes only with explicit user confirmation!
