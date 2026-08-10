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

- Attach hum continuity + authoritative pitch input (ISSUES, user-high —
  sound, but same "rough edge" bucket).
- Trajectory traces ([PLAN-prediction-buffer.md](PLAN-prediction-buffer.md)
  Phase C) — nice-to-have for v0, judge after playtest.

## 5. Multiplayer robustness for strangers' machines

Multi-joiner hosting with `max_players` enforced at admission has landed, and
so has admission hardening — an address-bound token answered SYN-cookie style,
plus a WebSocket handshake deadline (see STATUS.md). None of it is tested
against real strangers on real links, but that is the playtest, not a build
gap. Still open:

- UDP snapshot fragmentation bound (ISSUES) — check snapshot size against MTU
  before shipping bigger maps.

## 6. Playtest fallout (2026-08-08) — gating

**All four items have landed** (STATUS.md): the bot-count config field, the
spawn-zone/separation work, the duel spawn-on-promotion fix and the join-funnel
redesign. One caveat carried into the playtest-confirm backlog: the funnel
redesign fixed the mechanism the ISSUES entry named plus two concrete bugs
found alongside it, but the reason the symptom appeared under `--host` and not
in local play was never identified, so "`--host` lands you in the funnel" wants
confirming on a real host start.

## 7. Playtest fallout (2026-08-09) — gating

Detail lives in ISSUES.md; this is only the ship-gating order.

1. ~~Projectiles are not rendered on a client~~ — **landed** (STATUS.md): a
   one-byte `MessageType` tag offset made every `k_events` batch decode to
   silently empty on the client, so no remote shot ever reached the
   reconstructor. Closes the older "no projectiles while spectating" report
   against the same cause. Wants the PLAYTEST.md §E confirmation.
2. ~~The spawn screen's prompts sit on top of what you must click~~ —
   **landed** (STATUS.md): fixed-position dialogs with the owed step's prompt
   attached beneath its panel, the map overview shifted left into its own
   strip, and the live spawn pick moved off the depth-tested path. Wants the
   PLAYTEST.md §G confirmation.
3. ~~The funnel does not enforce its own order at the picker~~ — **landed**
   with the §6 redesign: the first click of the two-click pick is gated by
   `canRequestSpawn`, and a watcher's F1-F4/K/M now answer. Wants the same
   playtest as the rest of the funnel work.

Non-gating from the same session: the scoreboard visual pass + per-mode
scoring ([PLAN-scoreboard.md](PLAN-scoreboard.md)), whose scoring half still
needs the user.

## 8. Playtest fallout (2026-08-10)

The `--host` funnel bypass is **confirmed fixed**. Landed since: remote
projectile/explosion continuity (three independent event-stream defects) and a
spectator's event feed; the duel respawn loop's spawn-clearance fix is in
review. Open from that session: the spawn-countdown/view-switch race (ISSUES).
Everything else from it is in [PLAYTEST.md](PLAYTEST.md).

## Open questions (user)

1. Is multi-joiner hosting required for v0, and for how many players?
2. Which game-modes phases gate the ship — roam only, or duel + chat too?
3. Is a separate headless `unbound-server` download wanted for v0, or only the
   client? (See PLAN-packaging.md's own open questions for this and the
   remote-admin / code-signing calls.) The binary itself now exists either way.
