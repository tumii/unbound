# PLAN-server-view-policy: a server can forbid the 2D slice view

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: docs/TARGET.md "the original **2D slice view** (permanent — the movement/gunplay/netcode test bench ...)"; csvs/unbound - core features.csv row "...customization,from weapons over hud to avatar, all in player's hand" (the view is the player's unless the server rules otherwise).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog line, quoted:

> * server-side shall be able to disable 2d view or ENFORCE 2d view (at a fixed or variable (slice-wars) axis)

"Enforce at a fixed axis" already exists: `server_clamp = "y0"` clamps every client to the y = 0 slice and blocks mouselook. "Variable (slice-wars) axis" belongs to the slice-wars mode (backlog `REDO-BROKEN--add-gamemode-slice-wars.md`) and is out of scope here. This plan adds the missing half: forbidding the slice view.

## Precondition: runs after PLAN-client-actions

**Step 0:** on that `main`, re-read `config/game_config.hpp` (`server_clamp`), `config/game_config_fields.cpp`, `net/messages.{hpp,cpp}` (`SessionInfoData`, `encodeSessionInfo`, its decoder), `app/server_main.cpp` ~82, `app/main.cpp` (~508 constraint from `server_clamp`, view-mode state ~963, `mouselook_blocked`, `enter_mouselook`/`leave_mouselook`, the `toggle_view` and `toggle_slice_view` handlers ~1826–1875, the render-backend hot swap), and the client's `SessionInfo` in `app/session_view.hpp`. Map names and record any mapping in the first commit message. If PLAN-client-session-fixes has landed, mouse capture is reconciled per frame: do not add `apply_mouse_mode` calls.

## Goal

A server running a 3D-only match (e.g. an internet game where a 2D player would see through the slice's abstraction) can say so. Every client in its session then plays in the mouselook views only, and the slice view and the 2D backend are unreachable until they leave that server. Clamped (`y0`) sessions keep forcing the slice view as today.

## Scope

- In:
  1. `server_clamp` accepts `"no_slice"`: unclamped (free heading, like `"none"`) and the slice view forbidden.
  2. `SessionInfoData::slice_view_allowed` announces it (false only for `"no_slice"`); the client's `SessionInfo` carries it.
  3. Client: while the announced session forbids the slice view, the view is a mouselook view. Entering the session from `k_side` enters the last-used mouselook view (third person by default), swapping a 2D backend to 3D on the way. `bind_toggle_slice_view` does nothing. No other path reaches `k_side` or the 2D backend.
  4. Local play and the tutorial are unaffected; a listen host obeys its own setting.
- Out: variable-axis slices (slice wars), per-player exceptions, spectator-specific rules beyond "no side view", a server-side check of the client's view (the view is presentation; the sim is already unclamped).

## Current state

- `config/game_config.hpp` ~127: `std::string server_clamp = "none"` ("none" unclamped, "y0" clamped to the y = 0 slice), `game_config_fields.cpp` ~260 `EnumField{&GameConfig::server_clamp, {"none", "y0"}}` (drives the browser config form and validation).
- `app/server_main.cpp` ~82 and `app/main.cpp` ~508: `server_clamp == "y0" ? clampedTo(Slice{}) : freeHeading()`.
- `net/messages.hpp` `SessionInfoData{constraint, respawn_delay_s, spawn_reservation_distance_m, map_name}`, `encodeSessionInfo` / its decoder. Sent at join and re-broadcast on cadence.
- `app/main.cpp`: `view_mode` starts at `k_side`. `enter_mouselook(target)` requires a free-heading session (`mouselook_blocked()`). `bind_toggle_view` (Z) enters mouselook from side (swapping a 2D backend to 3D). `bind_toggle_slice_view` (X) leaves mouselook to side, or in side hot-swaps the backend 2D ↔ 3D.

## Design

Files: `config/game_config.hpp` (comment), `config/game_config_fields.cpp` (enum value), `net/messages.{hpp,cpp}` (field and codec), `server/game_host.cpp` and the dedicated server's session-info fill (wherever `SessionInfoData` is built), `app/server_main.cpp`, `app/main.cpp`, `app/session_view.hpp` / `app/session.cpp` (carry the flag into `SessionInfo`), a new pure header `app/view_policy.hpp`. No new dependency edge.

- Config: `server_clamp` values `"none"`, `"y0"`, `"no_slice"`. The comment gains: "`no_slice` = unclamped like `none`, and clients may not use the 2D slice view (mouselook only)." The constraint mapping: `"y0"` → `clampedTo(Slice{})`, else `freeHeading()`.
- Wire: `SessionInfoData` gains `bool slice_view_allowed = true;`, encoded as one byte (0/1) after `map_name`. The decoder requires it (no back-compat) and rejects a value other than 0/1 by throwing `std::runtime_error`, like its other malformed fields.
- Host: `GameHost` builds `SessionInfoData` in three places (`game_host.cpp` ~293, ~363, ~827) from its own state. It gains `setSliceViewAllowed(bool)` (member default true), and all three constructions pass the member. `app/server_main.cpp` (dedicated) and the listen-host path in `app/main.cpp`/`app/session.cpp` call it right after constructing the host with `server_clamp != "no_slice"`.
- Client: `SessionInfo` (the app-side copy in `SessionView::session`) gains `slice_view_allowed`. Local play and the tutorial set it to true. `main.cpp` evaluates `forcesMouselook(policy)` each frame (the pure predicate below). While it holds: if `view_mode == k_side` and not spectating, call `enter_mouselook(last_mouselook)` (with the pending 2D → 3D swap when the backend has no mouselook); the `toggle_slice_view` handler returns without effect; `leave_mouselook` is never called except on leaving the session. A spectator's follow camera already uses a mouselook camera; a spectator not following stays on the fly camera (never `k_side`).
- `app/view_policy.hpp` (pure): `ViewPolicyInputs{bool networked; bool session_clamped; bool slice_view_allowed;}`, `forcesMouselook(inputs) = networked && !session_clamped && !slice_view_allowed`, and `sliceToggleAllowed(inputs) = !forcesMouselook(inputs)`.

### Public API sketch

```cpp
// net/messages.hpp
struct SessionInfoData {
    MovementConstraint constraint;
    double respawn_delay_s = 1.0;
    double spawn_reservation_distance_m = 5.0;
    std::string map_name;
    /// False when the server forbids the 2D slice view (`server_clamp = "no_slice"`): clients
    /// stay in the mouselook views. Always true for a clamped session.
    bool slice_view_allowed = true;
};
/// \brief (Changed) ... then one byte `slice_view_allowed` (0 or 1) after `map_name`.
std::vector<std::byte> encodeSessionInfo(SessionInfoData const& info);
/// \brief (Changed) Decodes k_session_info. Throws std::runtime_error on a wrong tag, truncation
///   (including a missing `slice_view_allowed` byte) or a `slice_view_allowed` byte other than
///   0 or 1.
SessionInfoData decodeSessionInfo(std::vector<std::byte> const& datagram);  // existing name

// app/view_policy.hpp
/// \brief What the view-mode rules need to know about the current session.
struct ViewPolicyInputs {
    bool networked = false;          ///< host or client (not local play, not the tutorial)
    bool session_clamped = false;    ///< the announced constraint has a plane (`y0`)
    bool slice_view_allowed = true;  ///< the announced SessionInfoData flag
};
/// \brief Whether the client must stay in a mouselook view: a networked, unclamped session whose
///   server forbids the slice view. Pure.
[[nodiscard]] bool forcesMouselook(ViewPolicyInputs const& inputs);
/// \brief Whether `bind_toggle_slice_view` may switch to the slice view or the 2D backend:
///   `!forcesMouselook(inputs)`. Pure.
[[nodiscard]] bool sliceToggleAllowed(ViewPolicyInputs const& inputs);
```

```cpp
// server/game_host.hpp
/// \brief Whether the session info this host sends (at join and on its re-broadcast cadence)
///   allows the 2D slice view; true until set. Takes effect from the next session info sent.
void setSliceViewAllowed(bool allowed);
```

## Acceptance criteria

1. `server_clamp = "no_slice"` is accepted by the config loader and the browser form; any other unknown value is rejected as today.
2. `SessionInfoData` round-trips with both flag values; truncation and a flag byte of 2 throw.
3. A joiner of a `no_slice` host (started with either the 2D or the 3D backend) is in third person after joining, and X does nothing; Z still flips third ↔ first.
4. A joiner of a `none` host and of a `y0` host behaves exactly as before; local play and the tutorial are unaffected.
5. `bazel test //...` green after each step; `scripts/dependency-graph.sh --check` unchanged.

## Test contract

Names the tester may use: `SessionInfoData`, `encodeSessionInfo` and its decoder, `forcesMouselook`, `sliceToggleAllowed`, `ViewPolicyInputs`, the config field loader's public entry point.

- Codec: round trip for `slice_view_allowed` true and false with the other fields set; truncation at every byte of the trailing flag throws; flag byte 2 throws.
- `forcesMouselook`: true only for `{networked = true, session_clamped = false, slice_view_allowed = false}`; false for each of the other seven combinations. `sliceToggleAllowed` is its negation on all eight.
- Config: parsing a server config with `server_clamp = no_slice` yields that value; `server_clamp = bogus` is rejected as other enum fields are.
- Smoke: a `GameHost` (net test utilities) with `setSliceViewAllowed(false)` and a free-heading world sends a joiner a session info that decodes with `slice_view_allowed == false` and an unclamped constraint; a host never given the setter sends `true`.
- Do not test: `main.cpp` view switching (playtest), SDL.

## Playtest steps

1. `./play --host` with `server_clamp = no_slice` in the server config; join from a second client started in 2D. Correct: after joining, the client is in third person on the 3D backend, X does nothing, Z flips first/third. Wrong: the slice view appears.
2. The same with `none`: X still reaches the slice view. With `y0`: forced slice as before, Z blocked.
3. Leave the no-slice server and play locally: X works again.

## Sequencing

1. Config enum value and comment; the constraint mapping in `server_main.cpp`/`main.cpp` treats `no_slice` as unclamped.
2. `SessionInfoData::slice_view_allowed`, codec, host and dedicated fill, and the client carrying it into `SessionInfo`; tests.
3. `app/view_policy.hpp` with tests (no caller).
4. `main.cpp`: enforce `forcesMouselook` per frame and gate the X handler.

Each step builds alone. Parallel-safe with every sim, HUD, tracer and loadout plan. Not parallel with PLAN-client-session-fixes (`main.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
