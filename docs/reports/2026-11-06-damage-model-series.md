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
