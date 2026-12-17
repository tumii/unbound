# PLAN-female-look-pass: a slimmer female upper waist

Status: ready
Pair: low (one constant and its Doxygen in one header, one issue file deleted; no sim, wire or threading change)
Backlog source: none. The developer's look pass after the art critic's FB-3d verdict (26-12-17), recorded in `docs/plans/PLAN-RUNWAY-female.md` (FB-3e).
Concept sources: none (`guidance/` has no row on body shape).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` at or after `fa6f92123` (FB-3a … FB-3d merged).

## Goal

The female ribcage tapers more toward the waist: the chest's lower width and the abdomen's top keep 88 % of the male widths instead of 91.6 %.
The developer judged probe images of the alternatives and kept everything else as shipped: the bust, the glutes and the 5 % hip flare.
The "underbust ledge" of issue 26-12-17-14 turned out to be the breasts' underside. The developer accepted it as intended, so this plan closes the issue without a further form change.

## Scope

- In:
  - `unbound/modelling/suit/female_body.hpp`: `k_female_chest_waist_permille` 916 → 880, its Doxygen, and removal of the `ISSUE 26-12-17-14` link.
  - Delete `docs/issues/low-26-12-17-14-female-underbust-ledge.md`.
- Out:
  - The bust, glute and flare forms (`render/female_form.hpp`): unchanged by the developer's choice.
  - Issue 26-12-17-12, the duplicated seat helpers in the mannequin: this plan does not touch the seat join, so the issue stays open.
  - DEEP's near-black undersuit: ISSUE 26-09-28-06 covers it.
  - Armour (FB-5 … FB-7).

## Current state (`feature/female` at `fa6f92123`)

- `unbound/modelling/suit/female_body.hpp` (`//unbound/modelling:female_body`, 102 dependents):
  - `k_female_chest_waist_permille = 916`, documented as "the upper waist" and carrying the link `\todo ISSUE 26-12-17-14 Female underbust ledge`.
  - `femaleProportions` scales `chest.bottom_half_right` and `abdomen.top_half_right` by it with `femaleScaled(v, k) = (v * k + 500) / 1000`.
  - The header static_asserts the female invariants (P1 narrowing torso, silhouette relations against the male) for all three suits.
- `bodySilhouette`'s `chest` is `chest.top_half_right + h` and its `waist` is `abdomen.bottom_half_right + h`. Neither reads the two fields this plan changes, so the silhouette and its static_asserts do not move.
- The forms read `chest.top_half_right` (bust centre) and `torsoHalfForwardAt` (depths), never the changed widths. So the bust, glute and flare and their measured contacts are unchanged.
- The female tests compute expected rows from the constants (no literal 916 or literal row values; `git grep` over `*_test.cc`).

## Design

`k_female_chest_waist_permille = 880`, with the Doxygen of the sketch below, word for word. Code comments describe the state, not the history, so the comment does not mention 916 or the probes.

Remove the `/// \todo ISSUE 26-12-17-14 Female underbust ledge` line above it, and delete the issue file.

The resulting rows, for the reviewer to recompute: `chest.bottom_half_right` / `abdomen.top_half_right` become light 114 / 114 (were 119 / 119), medium 145 / 145 (151 / 151), heavy 176 / 167 (183 / 174).
P1 still holds on every suit:
- light: 161 > 114 ≥ 114 ≥ 99 ≥ 99 > 48;
- medium: 198 > 145 ≥ 145 ≥ 120 ≥ 120 > 55;
- heavy: 239 > 176 ≥ 167 ≥ 163 ≥ 163 > 65.

Probe evidence (`probes/female-look-4`, `probes/female-look-5`, BASE `59352489b`; all sanity lines reproduced the shipped forms and rows):
- **The developer's choice:** the images `female_look6_*` and `female_look7_*`, column `T88`.
- **Torso-only front outline, without arms or pack:** with 880, the largest drop of the half width over 10 mm of height is 4 / 6 / 8 mm (light / medium / heavy), against 4 / 6 / 10 mm shipped. So the taper adds no step.
- **Bust projection from the side:** unchanged, 44 / 54 mm (light / medium).

### Public API sketch

```cpp
/// \brief The share (per mille) of the male chest bottom and abdomen top half widths a female body
///   keeps: the ribcage tapering into the waist.
inline constexpr I32 k_female_chest_waist_permille = 880;
```

No signature changes.

### Blast radius

- `female_body.hpp`: 102 dependents (render and shell presentation targets; no sim target).
- One header, one issue file. About 5–10 coder turns.

### Derived data

- The female undersuit and mannequin meshes are built at start-up from the proportions, so no baked data exists.
- Kernel hashes, snapshot version and hold tables are untouched, because no sim target depends on `:female_body`.
- The art critic's scene `female_a_bodies.sh` changes its front and back shots.

## Acceptance criteria

- `k_female_chest_waist_permille` is 880, with the Doxygen above.
- `grep -rn "26-12-17-14" unbound src tools docs/issues` finds nothing.
- `tools/run_tests.sh` passes with the existing female tests unedited.
- `python3 scripts/check_docs_refs.py --check` passes.
- The art critic's front shots from `tools/scene_viewer/scenes/female_a_bodies.sh` show a ribcage that narrows toward the waist below the breasts, on all three suits. The breasts' horizontal underside is intended and is not a finding.

## Test contract

- The existing `female_body_test` cases (scaled fields equal `femaleScaled(male, constant)`, P1, the silhouette relations, the same skeleton) cover the change. There are no new cases.
- Must not be tested: the value 880 itself, or the resulting mm rows.

## Playtest steps

None new. `P-REN-149`, held in the runway until the main merge, already expects "a narrower waist". It stays as written.

## Sequencing

1. Edit the constant and its Doxygen, and remove the issue link in `female_body.hpp`. Delete `docs/issues/low-26-12-17-14-female-underbust-ledge.md`. Build `//...`.

## Open questions

None.

## Ready checklist (planner)

- [x] The changed declaration has its Doxygen in the sketch.
- [x] Every number has a source: the developer's pick from `female-look-4`/`-5` (BASE `59352489b`, sanity reproduced), and the rows recomputed from the rule for all three suits.
- [x] Current state cited from `female_body.hpp` on `feature/female` at `fa6f92123`.
- [x] No playtest step needed; P-REN-149 still holds.
- [x] No dependency change.
- [x] Blast radius filled in.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
