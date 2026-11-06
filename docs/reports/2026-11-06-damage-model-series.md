Next: D4, O1

# Damage model series (unattended)

Plans: `PLAN-damage-model-1-blasts` first; later parts as the developer marks them ready. Every part re-pins the kernel hash, so they run one at a time.

## Decisions

- D1 Plans of the series run strictly in sequence (each re-pins the kernel hash and builds on the previous part's constants), no second lane.
- D2 Part 1 changes balance values only; nothing a player sees changes shape (the loadout panel's numbers follow the tables), so it runs without an art critic. Its visible checks are P-WPN-63 and P-MOV-24.
- D3 `PLAN-damage-model-1-blasts.md` is trimmed to its "Out of scope / follow-ups" section with `Status: done` instead of deleted: part 2 and the planner handover cite it. Delete it when every part exists as a plan.

## Open points

## Plans

### PLAN-damage-model-1-blasts

One blunt constant κ = 1/16 hp per N·s; every blast row is push part plus yield (impulse payload pure push, discs half and half), the boom blaster's parts deal their full push damage, the impulse rating factor is 42 % and the physics projectile classes read the explosion table. One fix round corrected four player-facing texts that still said "half damage" or "no damage" (loadout panel, `PayloadType` docs, info page, tutorial popup) and dropped a test pinning an undocumented 2x ratio. Not photographed (no visual change, D2); crash, bounce and blunt direct-hit damage are halved as an interim until parts 3 and 4.

MERGED e676f12, 607 unit + 2 smoke tests green; kernel hash 0x036f5fc9f508a1c8.

- STATUS: touched: Current versions (kernel hash), Simulation core (damage bullet).
- issues: touched: `low-26-09-19-14` item (b) removed by the coder; no new issues (nits below go into the summary).
- PLAYTEST: touched: P-WPN-63 and P-MOV-24 added, P-MOV-08 head-on crash shares, P-HUD-09 impulse wording.
- KEYS: unchanged: no bindings.
- MAP: unchanged: seven headers modified, none added, moved or deleted.
- plan file: trimmed (D3).
- worktree and branch: removed; journals deleted.

Nits: the boom blaster smoke test accepts a per-event range (exact rule covered by unit tests); the formatter split the loadout impulse string at "a "; plan steps 1 and 2 were not rerun in isolation by the reviewer.

### PLAN-damage-model-2-round-masses

A round's mass is now per weapon (`roundMass`): bullets 0.04 kg, disc and shuriken rounds 4/5/6 kg by size; direct hits, the round pair pass and blast pushes on free rounds read it. Mergeable at the first review with nits only; the tester's one allowlist line went to the coder before review. Not photographed (no visual change).

MERGED 9e57e04, 609 unit + 2 smoke tests green; kernel hash 0x7a0520dae15194a9.

- STATUS: touched: Current versions (kernel hash), Simulation core (round mass).
- issues: touched: `nit-26-09-19-09` item (c) closed.
- PLAYTEST: touched: P-WPN-64 added, P-WPN-08 per-hit nudge.
- KEYS: unchanged: no bindings.
- MAP: touched: `round_mass` in `//unbound/common:weapon`'s extensions.
- plan file: deleted.
- worktree and branch: removed (an empty mount point may remain under `.claude/worktrees/`); journals deleted.

Nits: `bodyMass` / `body_at_launch` test helpers now return round mass; the smoke tolerance of 1 mm/s does not cover per-component rounding (told the planner); two flag tests compute the bullet mass from the body, equal today.

### PLAN-damage-model-3a-yields-and-contact

`Firing::hit_yield` on the 17 direct-hit rows and the two-body contact rule (`game/contact.hpp`), read by no production code yet; no behaviour change, kernel hash unchanged. Low pair; mergeable at the first review.

MERGED 3e6cc14, 610 unit + 2 smoke tests green; kernel hash unchanged (0x7a0520dae15194a9).

- STATUS: unchanged: no behaviour change.
- issues: unchanged: nothing deferred.
- PLAYTEST: unchanged: nothing visible.
- KEYS: unchanged: no bindings.
- MAP: touched: `contact.hpp` in `//unbound/game`.
- plan file: deleted.
- worktree and branch: removed; journals deleted.

Nits (passed to the planner): AC4 "no change under physics" contradicted the plan's own physics cross-check test; the one-shot bound and the yield-row list are pinned by the plan, not by a header.
