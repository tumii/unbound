# PLAN-flag-patch-faint-glow: a carried flag's patch keeps its team hue

Status: ready
Pair: art-ultra
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A2 (second of two plans; the first is `PLAN-clean-capture-frames.md`). Replanned after the art critic's round on the `k_faint` design (run log `docs/reports/2026-12-06-ready-plans.md` D6, O3). Developer decision (replan session): the patch is self-lit below the bloom threshold, with no halo, like the flag's own marks; this replaces the earlier "faint glow" decision.
Concept sources: none; `docs/background/suit.md` asks for emissive only as a small glow.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A flag carrier seen close up shows a white rectangle (about 390x390 px at 1080p) where the 1 m team patch should be (ISSUE 26-12-06-04).
After this plan the patch reads in its team's effect hue at every camera distance and light, never clips to white or lemon, and does not bloom.

## Scope

- In: the patch's drawn colour and glow peak (a pure colour rule and two constants in `render/flag_mesh.hpp`), the draw call in `renderer3d_impl.cpp`, its comment, the misplaced issue link.
- Out: the flag meshes and their marks (`flagMarkGlow` unchanged), the CAPTURE marker, the name plate, any `GlowLevel` or shader change. The coder branch `worktree-agent-a38c771a40196dcab` (commit 33a8e99, `k_faint`) is superseded; the coder starts from `main`.

## Current state

- `src/unbound/render/renderer3d_impl.cpp:1876-1892` (the flags loop): the faction mesh via `addRigidMesh(..., suitMeshPalette(team, player, effect), flagMarkGlow(faction), flagSkinPattern(faction))`, then `endSuitLighting()` (flat lighting, `renderer3d_impl.cpp:1549`), then the patch: `addOrientedBox(patch_center, half_extents, tbar_axis, patch_normal, up, opaqueSdlColor(team.effect), glowForAlpha(GlowLevel::k_bright, 1.0F))`. Its comment says "The patch glows (k_bright) in its team's effect colour in every phase."
- Shader rule (`render/entity_renderer.hpp:71-74`, `shaders/entity.frag:12-32`): output = lit colour (capped at 1) + `color.rgb / max(color.rgb) * glow`. Under `k_flat_entity_lighting` the lit colour is `color * (0.65 + 0.35 * lambert)` with no highlight (`render/entity_lighting.hpp:38`). `k_bloom_threshold = 1.0`; every `GlowLevel` peak is above it (`k_faint` 1.25, `k_bright` 2.0; `render/glow_tuning.hpp`).
- Art critic's finding on `k_faint` (shots `generated/sv/flag-patch/r2_*`, scripts `shots.sh` and `extra.sh` beside them): the Deep patch reads (255,255,219) at 2 m, (255,255,203-209) at 6 m and (255,255,177) at 30 m. That is hue 60° against the effect colour's 42° (#F2C14E), with a spread of 0.13-0.20. Red and green clip to 1 before bloom, and the patch then blooms onto itself. The T-bar marks in the same frames read (255,208,103), hue 41°. They keep their hue because their peak (`k_glow_peak_telescope_ring = 0.75` for Deep) stays below the threshold.
- `flag_mesh.hpp` (`//src/unbound/render:flag_mesh`, 17 dependents) already includes `glow_tuning.hpp` and holds `flagMarkGlow`. `flag_mesh.cpp` carries `// ISSUE 26-12-06-04 ... (locus unconfirmed)` above `buildDeepFlag` (the wrong locus).

## Design

- The patch is drawn in a dark shade of the effect colour, `flagPatchColor(effect)` = the effect's RGB × `k_flag_patch_shade`, with emissive peak `k_glow_peak_flag_patch` (a plain float, not a `GlowLevel`). Both are tuned so that shade + peak ≤ `k_bloom_threshold`.
- Under flat lighting each output channel is then `hue_i × (k_flag_patch_shade × max(effect) × L + k_glow_peak_flag_patch)`, where L ∈ [0.65, 1] and hue = effect / max(effect). No channel exceeds 1, so the ratio between channels is the effect colour's, nothing clips and nothing blooms, for every effect colour, every team and every player override.
- Values (engineering, the art critic judges): `k_flag_patch_shade = 0.25`, `k_glow_peak_flag_patch = 0.75` (the Deep marks' peak, which reads at full value in the critic's frames). For Deep's effect colour (max 0.95) the brightest channel is 0.90-0.99, so the patch sits at near full value and varies by under a tenth with its facing.
- Draw: `addOrientedBox(..., render3d::flagPatchColor(opaqueSdlColor(team.effect)), render3d::k_glow_peak_flag_patch)`. New comment: "The patch is self-lit in its team's effect hue below the bloom threshold (flagPatchColor): it never clips or blooms."

### Public API sketch

```cpp
// src/unbound/render/flag_mesh.hpp (namespace as flagMarkGlow's)

/// \brief The share of the team effect colour a flag's patch is drawn in (`flagPatchColor`):
///   dark, so the lit colour stays small under the patch's emissive term. Engineering.
inline constexpr float k_flag_patch_shade = 0.25f;

/// \brief The emissive peak a flag's patch is drawn with: below the bloom threshold, so the
///   patch is self-lit in its hue and draws no halo. Engineering.
inline constexpr float k_glow_peak_flag_patch = 0.75f;
static_assert(k_flag_patch_shade + k_glow_peak_flag_patch <= render::k_bloom_threshold,
              "a flag patch neither clips nor blooms");

/// \brief The colour a flag's patch is drawn in: `effect` with RGB scaled by
///   `k_flag_patch_shade`, alpha kept. Pure. A black `effect` stays black (and then glows not
///   at all).
/// \detail The entity shader adds `color.rgb / max(color.rgb) * glow` to the lit colour. Drawn
///   in this shade with glow `k_glow_peak_flag_patch`, under flat lighting each channel is
///   `effect_i / max(effect) * (k_flag_patch_shade * max(effect) * L + k_glow_peak_flag_patch)`
///   with L in [0.65, 1]. That is at most 1 by the static_assert, so the output has the exact
///   ratio between channels of `effect`, clips no channel and never blooms.
[[nodiscard]] constexpr SDL_FColor flagPatchColor(SDL_FColor effect);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `render/flag_mesh.hpp` | `//src/unbound/render:flag_mesh` | 17 |

`renderer3d_impl.cpp` (source of the 3D backend) and `flag_mesh.cpp` (link removal). 3 files, module render, about 25 coder turns including the shots. No new dependency edge (`flag_mesh` already depends on `glow_tuning`; the coder adds the SDL pixels header include if `SDL_FColor` is not already declared through `entity_vertex.hpp`).

### Derived data

None.

## Acceptance criteria

- The patch draw uses `flagPatchColor(opaqueSdlColor(team.effect))` and `k_glow_peak_flag_patch` (diff); the static_assert holds.
- Shots, re-run with the critic's scripts `generated/sv/flag-patch/shots.sh` and `extra.sh` (both flag teams: `carry_t1_f2_*`, `carry_t2_f1_*`, `r2_t1_*`, `r2_t2_*`; 2 m, 6 m and 30 m; 1280x720 plus the `_1080` shots; `kata_carry_back_6000` on the bright map). For each flag team and distance, the patch centre pixel:
  - has an HSV hue within 4° of its team effect colour's;
  - has a spread ((max - min) / max) at least 0.75 times the effect colour's;
  - has no 255 channel unless the effect colour itself has one.
  The coder names the shot files and lists the measured pixels in the commit message.
- The art critic judges that the patch reads as a lit team panel at 30 m, not as a flat dark square.
- `flag_mesh.cpp` has no ISSUE 26-12-06-04 link, and the issue file is deleted.

## Test contract

`flagPatchColor` (pure):
- RGB equals `effect`'s RGB times `k_flag_patch_shade`, and alpha is kept;
- black stays black;
- the ratio between channels equals `effect`'s (Deep-like amber, teal, pure red, white).

Relation, through `entityLitColor(k_flat_entity_lighting, ...)` (`render/entity_lighting.hpp`) for normals facing the light, away from it and sideways: for each of these colours, lit(`flagPatchColor(c)`) + `c / max(c) × k_glow_peak_flag_patch` is at most `k_bloom_threshold` in every channel, and its ratio between channels equals `c`'s to within 1e-5.

Do not test: the values 0.25 and 0.75, or pixel values of the draw.

## Playtest steps

`P-REN-145`: run `./play --replay generated/advent/02/katabatic_ta.ubreplay` in third person on the carrier after the grab.
- Correct: a patch in the team's yellow with the pole visible through its middle, the same hue close up and far away, and no halo.
- Wrong: white or lemon.
- Over-corrected: a dull, dark square at distance.

## Sequencing

1. `flag_mesh.hpp`: the constants, the static_assert and `flagPatchColor`.
2. `renderer3d_impl.cpp`: the patch draw and its comment.
3. Remove the link in `flag_mesh.cpp`, delete the issue file, take the shots.

Shares `renderer3d_impl.cpp` with `PLAN-clean-capture-frames.md` and `PLAN-smooth-slow-motion-rounds.md` (other functions).

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\detail` on every API item; the bound comes from the shader rule as written in `entity_renderer.hpp` and `entity_lighting.hpp`.
- [x] Numbers sourced (0.75 as the Deep marks' peak; 0.25 engineering; the critic's measurements cited).
- [x] Acceptance holds for both flag teams and every distance, because the bound does not depend on the colour.
- [x] P-REN-145 free; the issue exists.
- [x] Fits the size limit; simulation untouched; open questions empty.
