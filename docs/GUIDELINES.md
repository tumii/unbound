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
- **render3d conventions are canonical in `render3d/camera3d.hpp`'s header
  comment** — read it before touching 3D code. The one that bites: SDL_GPU
  NDC is **y-up on every backend** (SDL flips internally for Vulkan); never
  bake a y-flip into a projection matrix or shader.
- **mp-units:** wrap every quantity in a named `UnitNameRepType` alias (e.g.
  `MilliMeterF64`), never spell `mp_units::quantity<...>` inline. Add the alias
  in `core/units.hpp` the first time a unit/rep combo is needed.

## Comments

- Keep comments short: one or two lines.
- A comment may only say what the code cannot: a contract, an invariant, a
  warning, a why. Never restate what the code does. Never narrate history
  ("moved from…", "this used to…", "added in phase…").
- Never reference plan documents (`docs/PLAN-*`) in code. For future work,
  reference an ISSUES.md entry instead — if none exists, add one first.
  A todo that is not tracked in ISSUES.md is forbidden.
- If code needs a long comment to be understood, make the code speak instead:
  better names, smaller functions. Truth lives in the code; comments rot and
  flood the context of both developers and bots.

## Conventions

- **Naming** (clang-tidy): functions `camelBack`; types `CamelCase`; variables/
  params `snake_case`; constants `k_snake_case`; private members `m_snake_case`.
- **Verification:** unit tests (gtest `*_test.cc`) are the safety net — add/adjust
  them with logic changes. Use the game's built-in screenshot key
  (`bind_screenshot`, default PrintScreen) to capture visual state for review.
- **Tuning constants** (balance numbers) are hand-edited between sessions —
  never silently revert one; check for stale test pins when touching nearby.
- **Data, one source of truth.** Values shown in UI/tools (suit stats, etc.)
  must read from the game's own tables, never be duplicated.
- **On-disk formats are unversioned in dev.** Binary/asset formats (`.fpsmap`,
  …) carry a single current layout — the repo (git) is the version of record.
  Do **not** add in-file version numbers or backward-compat readers for old dev
  files: nothing is released, so a format change is just "change the layout,
  keep one magic, regenerate the checked-in assets". (A release pipeline will
  replace the dev magic with a `VXYZ` — major/minor/bugfix — stamp; that
  pipeline is out of scope.)
- Keep game **events** flowing through the sim, not buried in render code — the
  event stream is what stats and sounds will consume.
- **Session budget protocol (AI orchestration).** At ~90% of the session's
  token/credit budget: (1) **compact the current status** — write the
  session's state into STATUS/ISSUES (and a short handover note if work is
  mid-flight) so any orchestrator can cold-start from the docs alone;
  (2) drive running subagents to a **cleanly continuable checkpoint** (tests
  green, report filed) rather than starting them on new ground; (3) be ready
  to **hand orchestration from Fable to Opus** — briefs and docs must not
  assume the orchestrator's private context; (4) **no new efforts past 90%
  without the user's explicit greenlight** — finish and consolidate only.
- **Living plans.** `docs/PLAN-*.md` hold only the forward path: as phases
  complete, delete their detail — landed capability moves to STATUS.md,
  deferred/off-path items to ISSUES.md, and a fully finished plan is removed
  entirely. Cold-starting readers get state from TARGET/STATUS/ISSUES/
  GUIDELINES, never from archaeology in mostly-done plans. (TARGET.md still
  changes only with explicit user confirmation.)
