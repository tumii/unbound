# Plan: ship v0 — Linux + Windows executables

The next deliverable (user, 2026-08-03): a version of the prototype that ships
to **both Linux and Windows machines as executables**, featuring the
browser-based configuration/connecting/hosting. Not polished, but the rough
edges in graphics and physics ironed out. A simple tutorial "mission" map is
**out of scope here** (placeholder tracked in ISSUES "Tutorial mission map").

Status of each ingredient is in [STATUS.md](STATUS.md); defect-level items
live in [ISSUES.md](ISSUES.md) — this plan only orders the ship-gating topics.

## 1–2. Packaging + the Windows port

Both live in **[PLAN-packaging.md](PLAN-packaging.md)**: the hermetic
SDL3 + glslc toolchain (Phase 1), the Windows port (Phase 2, spike mp-units
on the Windows toolchain FIRST), the shippable artifacts (Phase 3), and an
Android/ARM64 evaluation. The platform seam and the client/server binary split
(Phase 0) have landed — the port surface is five files, all of them now behind
`src/unbound/platform/`. The biggest de-risker is that cross-machine
bit-determinism is deliberately not required, so a Windows client and a Linux
server interoperate by design.

## 3. Physics rough edges

- [PLAN-attach-contact.md](PLAN-attach-contact.md) — the attach brake +
  fresh-grab refusal (the one open high-priority movement defect).
- Confirm the landed-but-unplaytested movement work (ISSUES
  "Playtest-confirm backlog": energy edge hold, speed-scaled carve, jet-gated
  hold, speed park, compiled-map feel).

## 4. Graphics rough edges

- Spawn sphere must enclose the capsule (ISSUES, user-high).
- Attach hum continuity + authoritative pitch input (ISSUES, user-high —
  sound, but same "rough edge" bucket).
- Near-coplanar fringe shimmer at layer meeting lines (ISSUES).
- Trajectory traces ([PLAN-prediction-buffer.md](PLAN-prediction-buffer.md)
  Phase C) — nice-to-have for v0, judge after playtest.

## 5. Multiplayer robustness for strangers' machines

Multi-joiner hosting with `max_players` enforced at admission has landed (see
STATUS.md); it is untested against real strangers on real links, but that is
the playtest, not a build gap. Still open:

- Forged-Hello session hijack + WebSocket handshake parking (ISSUES) — trivial
  griefing vectors once binaries are public.
- UDP snapshot fragmentation bound (ISSUES) — check snapshot size against MTU
  before shipping bigger maps.

## 6. Playtest fallout (2026-08-08) — gating

Detail lives in ISSUES.md; this is only the ship-gating order.

1. **Bot count as config, `0` = none** (ISSUES, Config & front end, HIGH). Do
   this first: it is small, and "there are always bots" contaminates every
   other item below.
2. **Duel: the second player never gets a body** (ISSUES, Correctness, HIGH) —
   `duel` is unplayable. Write the headless two-joiner `game_host_test` first.
3. **Join funnel redesign** (ISSUES, Correctness, HIGH) — `--host` must walk
   the funnel like a joiner, and K/M must work from any live state.
4. **Spawn zones enlarged on all three maps** + a 2 m minimum separation rule
   in `selectSpawn` (ISSUES, Map & world).

## Open questions (user)

1. Is multi-joiner hosting required for v0, and for how many players?
2. Which game-modes phases gate the ship — roam only, or duel + chat too?
3. Is a separate headless `unbound-server` download wanted for v0, or only the
   client? (See PLAN-packaging.md's own open questions for this and the
   remote-admin / code-signing calls.) The binary itself now exists either way.
