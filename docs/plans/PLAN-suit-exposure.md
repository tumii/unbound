# PLAN-suit-exposure: mesh suits draw at their palette colour

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (runway piece VF-01 of `PLAN-RUNWAY-visual-fidelity.md`)
Concept sources: none in `guidance/`. Art sources: `docs/background/core.md` "Primary | Dark slate blue | `#303E55`", `docs/background/deep.md` "Primary | Dull grey | `#383B40`", "Undersuit. Airtight nanomaterial in dull dark grey, a shade darker than the plates.", `docs/background/merc.md` "Surfaces. Bone white, clean and bright".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

CORE and DEEP mesh suits draw at about 0.6 of their palette colour, darker than the ground they stand on, so they read as black instead of slate blue and grey.
Suit-lit draws get an exposure gain with a soft cap: dark suits average their palette colour and keep their light-to-shadow contrast, MERC's bone white gets a little brighter and never clips.
The palette (`world/team_palette.hpp`) stays equal to the art docs.

## Scope

- In:
  - Two new fields of `EntityLighting`, `exposure` and `white`, through the uniform block, `entity.frag` and its C++ statement `entityLitColor`.
  - `k_suit_lighting` gets `exposure` 2 and `white` 2.
  - `k_mail_primary_shade` rises from 0.6 to 0.85, so DEEP's scale mail reads as plates and sits between the plates and the undersuit.
  - One canned scene for the art-critic and the playtest.
- Out:
  - The key light, ambient and diffuse numbers, the highlight, shadows, per-map light (runway VF-30 to VF-32).
  - `terrain.frag`, `structure.frag`, the `body` and `capsule` suit models, the mannequin.
  - The palette, `k_undersuit_tone_scale`, the rough-skin and hex-lattice constants.
  - Re-shooting the info page pictures (`src/unbound/serve/info_page/pictures/`): follow-up.

## Current state

- `src/unbound/render/entity_shader_uniforms.hpp`: `EntityLighting { ambient_ground, ambient_sky, diffuse, shininess, tone_specular[4] }`; `k_flat_entity_lighting {0.65, 0.65, 0.35, 1, {0,0,0,0}}`, `k_unlit_entity_lighting {1, 1, 0, 1, {0,0,0,0}}`, `k_suit_lighting {0.30, 0.55, 0.45, 24, {0.35, 0.30, 0, 0}}`. `EntityFragUniforms` is `palette[16], glow[4], tone_glow[4], light[4], tone_specular[4], view[4], clip[4]`, `static_assert(sizeof == 160)`. `setFragLighting` writes `light` and `tone_specular`.
- `src/unbound/render/shaders/entity.frag`: block `FragParams` in the same order; near its end `vec3 lit = min(color.rgb * (ambient + u.light.z * lambert) + highlight, vec3(1.0));`. The `k_milk_shell` and `k_glass_orb` branches return before it and ignore the lights. `tube.vert` draws through the same fragment shader.
- `src/unbound/render/entity_lighting.hpp` / `.cpp`: `entityLitColor`, the written definition of that line.
- `src/unbound/render/mail_pattern.hpp`: `k_mail_primary_shade = 0.6f`; `entity.frag` repeats it as `const float k_mail_primary_shade = 0.6;`. A plate-mail fragment takes `palette[k_primary] * k_mail_primary_shade * shade`.
- `src/unbound/render/renderer3d_impl.cpp`: `beginSuitLighting(model)` sets `k_suit_lighting` for suit-owned draws when the model is `k_mesh`; `endSuitLighting()` returns to flat.
- `src/unbound/render/entity_renderer.cpp` (about lines 930 and 957) fills `EntityFragUniforms` per draw with `setFragLighting(frag_uniforms, draw.lighting)`; `spawn_zone_renderer.cpp` builds its uniforms through `uniformColorFragUniforms`.
- The swapchain is SDR (`render/gpu_context.cpp`, `SDL_GPU_SWAPCHAINCOMPOSITION_SDR`): the shader's output is the pixel value.
- Shaders: the build embeds the checked-in `.spv`; after a GLSL edit run `tools/shaders/recompile.sh` and commit the `.spv` (STATUS "Build, run, test").
- Measured at commit `283d1e2` (pictures in `generated/sv/vf-baseline/`, medium suit, flat map, front camera at 3 m): CORE chest mean `29,36,47`, shin `29,36,47` against palette `48,62,85`; DEEP shin mean `37,38,39`, shoulder plate `46,48,52` against `56,59,64`; MERC chest `144,139,133`, peak `191,185,177` against `243,234,223`; ground `48,48,46`, sky `20,20,30`.
- Issues: `docs/issues/low-26-10-20-07-pack-shell-look.md` item (c) and `docs/issues/low-26-07-16-00-scene-lighting-and-shading.md` item (d) describe this darkness. The coder ticks neither; the developer judges them in the playtest.

## Design

One module: `src/unbound/render`. No new target, no new dependency edge, no thread, config, wire or map change.

**The rule.** With `L = ambient + diffuse * lambert` as today, `c` the fragment's colour and `E = exposure`, `w = white`:

```
x = c * L * E                      (per channel)
p = max(x.r, x.g, x.b)
if w > 0 and p > 0:  x = x * g(p),  g(p) = (1 + p / w^2) / (1 + p)
lit = min(x + highlight, 1)
```

- `p * g(p)` is the extended Reinhard curve: slope 1 at 0, strictly increasing, and exactly 1 at `p = w`. One factor scales all three channels, so the hue is kept.
- `w <= 0` switches the curve off. With `E = 1` and `w = 0` the result is today's, bit for bit: the flat and unlit sets keep those defaults.

**Numbers.**

| Constant | Value | Source |
|---|---|---|
| `k_suit_lighting.exposure` | 2.0 | engineering: the mean lit primary of a dark suit lands on its palette colour (examples below) |
| `k_suit_lighting.white` | 2.0 | engineering: `exposure * (ambient_sky + diffuse) = 2 * 1.0 <= white`, so no colour within [0, 1] reaches 1 before the highlight |
| `k_mail_primary_shade` | 0.85 | engineering: scale mail between the plates (1) and the undersuit (`k_undersuit_tone_scale` 0.5); `mail_pattern.hpp` and `entity.frag` |

**Worked examples** (for the reviewer; the key light is `normalize(0.4, 0.5, 0.75)`; "lit" is a vertical face turned to it, `L = 0.425 + 0.45 * 0.6493 = 0.7172`; "shaded" a vertical face turned away, `L = 0.425`; "top" a face straight up, `L = 0.8922`; no highlight):

| Colour | Face | Today | After | After / palette |
|---|---|---|---|---|
| CORE `48,62,85` | lit | `34,44,61` | `52,67,92` | 1.09 |
| CORE | shaded | `20,26,36` | `34,44,60` | 0.71 |
| DEEP `56,59,64` | lit | `40,42,46` | `64,68,74` | 1.15 |
| DEEP | shaded | `24,25,27` | `41,44,47` | 0.74 |
| MERC `243,234,223` | lit | `174,168,160` | `198,190,181` | 0.81 |
| MERC | top | `217,209,199` | `229,220,210` | 0.94 |

Lit over shaded stays at about 1.5 for the dark suits (today 1.69).

### Public API sketch

`src/unbound/render/entity_shader_uniforms.hpp`:

```cpp
/// \brief How an entity draw is lit: the ambient for a face turned straight to the ground
///   (`ambient_ground`) and for one turned straight to the sky (`ambient_sky`), the weight of the
///   key light's Lambert term (`diffuse`), the highlight's exponent (`shininess`) and its strength
///   per tone (`tone_specular`, indexed by `MeshTone`), the gain on the lit colour (`exposure`)
///   and the lit value the soft cap maps to 1 (`white`; 0 or less: no soft cap). `entityLitColor`
///   (render/entity_lighting.hpp) is the formula.
/// \pre `exposure > 0`.
struct EntityLighting {
    float ambient_ground;
    float ambient_sky;
    float diffuse;
    float shininess;
    float tone_specular[4];
    float exposure = 1.0f;
    float white = 0.0f;
};

/// \brief The lighting of suit-owned draws in the mesh suit model.
/// \detail Relations: `ambient_ground < ambient_sky < k_flat_entity_lighting.ambient_sky`;
///   `ambient_sky + diffuse <= 1`; the primary and secondary highlights are positive and at most
///   0.5; the undersuit and emissive highlights are zero; `exposure > 1`; `white > 0` and
///   `exposure * (ambient_sky + diffuse) <= white`, so without a highlight no channel of a colour
///   within [0, 1] exceeds 1 on any face. A colour whose peak channel lies between 1/4 and 1/3 (the
///   CORE and DEEP primaries) draws, on a vertical face turned to the key light's heading and
///   without a highlight, at between 1.0 and 1.2 times itself.
inline constexpr EntityLighting k_suit_lighting{0.30f, 0.55f, 0.45f, 24.0f, {0.35f, 0.30f, 0, 0},
                                                2.0f, 2.0f};

/// \brief Mirrors `shaders/entity.frag`'s fragment uniform block byte-for-byte (std140: a
///   `vec4[4]` and seven `vec4`): ... (the existing text) ..., `clip`, and `exposure` (x:
///   `EntityLighting::exposure`, y: `EntityLighting::white`, z and w zero).
struct EntityFragUniforms {
    float palette[16];
    float glow[4];
    float tone_glow[4];
    float light[4];
    float tone_specular[4];
    float view[4];
    float clip[4];
    float exposure[4];  ///< x: exposure, y: white (0 or less: no soft cap); z, w: 0
};
static_assert(sizeof(EntityFragUniforms) == 176);

/// \brief Writes `lighting` into `uniforms`' `light` (ambient_ground, ambient_sky, diffuse,
///   shininess), `tone_specular` and `exposure` (x: exposure, y: white, z and w: 0); every other
///   field is left as it is. Usable in constant expressions.
constexpr void setFragLighting(EntityFragUniforms& uniforms, EntityLighting const& lighting);
```

`k_flat_entity_lighting` and `k_unlit_entity_lighting` keep their initialisers (so `exposure` 1, `white` 0); their Doxygen gains "no exposure gain, no soft cap". `uniformColorFragUniforms`' Doxygen gains "`exposure` that of `k_flat_entity_lighting`".

`src/unbound/render/entity_lighting.hpp`:

```cpp
/// \brief The soft cap's factor on a lit colour whose peak channel is `peak`:
///   `(1 + peak / white^2) / (1 + peak)`.
/// \pre `peak >= 0`; `white > 0`.
/// \detail 1 at `peak == 0`; strictly decreasing in `peak`; `peak * softCapScale(peak, white)` is
///   strictly increasing in `peak`, at most `peak`, and exactly 1 at `peak == white`. Pure.
[[nodiscard]] float softCapScale(float peak, float white);

/// \brief The lit colour `shaders/entity.frag` computes before the emissive term, for a fragment
///   of `color` and tone `tone` with unit normal `normal`, unit light direction `light_dir` and
///   unit surface-to-camera direction `view_dir` (zero: no highlight).
/// \pre `normal` and `light_dir` unit; `view_dir` unit or zero; `0 <= tone < 4`;
///   `lighting.exposure > 0`. A non-unit normal or a tone outside 0..3 is undefined.
/// \detail `ambient = ambient_ground + (ambient_sky - ambient_ground) * (normal.z * 0.5 + 0.5)`;
///   `lambert = max(dot(normal, light_dir), 0)`; `x = color * (ambient + diffuse * lambert) *
///   exposure` per channel. With `white > 0` and `p = max(x.r, x.g, x.b) > 0`, `x` becomes `x *
///   softCapScale(p, white)`: one factor for the three channels, so their ratios are kept; with
///   `white <= 0` or `p == 0`, `x` stays. `highlight` as before (`tone_specular[tone] *
///   pow(max(dot(normal, normalize(light_dir + view_dir)), 0), shininess)`, 0 when the strength
///   is 0 or less, `view_dir` is zero or `light_dir + view_dir` is zero); it is added after the
///   cap. The result is `min(x + highlight, 1)` per channel. With `exposure == 1` and `white <=
///   0` it is `min(color * (ambient + diffuse * lambert) + highlight, 1)`, so with
///   `k_flat_entity_lighting` it is `color * (0.65 + 0.35 * lambert)` for every normal, view and
///   tone and every `color` within [0, 1]. Pure.
/// \todo ISSUE 26-07-16-00 Improve scene lighting and shading contrast
[[nodiscard]] std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                                  std::array<float, 3> const& color, int tone,
                                                  std::array<float, 3> const& normal,
                                                  std::array<float, 3> const& light_dir,
                                                  std::array<float, 3> const& view_dir);
```

`src/unbound/render/mail_pattern.hpp`: `inline constexpr float k_mail_primary_shade = 0.85f;` with the brief "The mail colour's factor on the primary palette colour: below 1, above `k_undersuit_tone_scale` (render/entity_visual_tuning.hpp), so scale mail draws between the plates and the undersuit."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `entity_shader_uniforms.hpp` | `//src/unbound/render:entity_shader_uniforms` | 32 |
| `mail_pattern.hpp` | `//src/unbound/render:mail_pattern` | 39 |
| `entity_lighting.hpp` | `//src/unbound/render:entity_lighting` | 2 |

All inside `render` and its users; no header the whole tree includes. Expected size: 7 changed files plus 1 new scene script, one module, about 40 coder turns.

### Derived data

- `src/unbound/render/shaders/entity.frag.spv`: regenerated and committed in the same step as the GLSL edit.
- Kernel hash, snapshot version, maps, hold tables: untouched (render only).
- Scene pictures and the info page's embedded suit pictures were shot with the old lighting. Out of scope.
- STATUS "Current versions": no entry changes.

## Acceptance criteria

1. `EntityLighting`, `EntityFragUniforms` (176 bytes), `setFragLighting`, `softCapScale` and `entityLitColor` are declared with the Doxygen above; `k_suit_lighting` is `{0.30, 0.55, 0.45, 24, {0.35, 0.30, 0, 0}, 2, 2}`; the flat and unlit sets have `exposure` 1 and `white` 0.
2. `entity.frag`'s `FragParams` ends with `vec4 exposure;` after `clip`, its header comment says "seven vec4s", and its lit line implements the rule of "Design" with the cap applied before the highlight; the `k_milk_shell` and `k_glass_orb` branches are unchanged.
3. `k_mail_primary_shade` is 0.85 in `mail_pattern.hpp` and in `entity.frag`.
4. `tools/shaders/recompile.sh --check` exits 0.
5. `tools/scene_viewer/scenes/suit_exposure_a_factions.sh` exists, is executable and writes the nine pictures of "Sequencing" step 4.
6. Every draw recorded with the flat or unlit lighting renders as before: `entity_renderer.cpp` pushes `exposure` through `setFragLighting` for both draw lists, and no other file writes `EntityFragUniforms::exposure`.
7. `tools/run_tests.sh` passes.

## Test contract

`softCapScale(peak, white)`:
- Classes: `peak == 0` (returns 1); `0 < peak < white` (in `(1 / white^2 ... 1)`, and `peak * scale < peak`); `peak == white` (`peak * scale == 1` within float tolerance); `peak > white` (`peak * scale > 1`).
- Relations: for increasing `peak`, the scale strictly falls and `peak * scale` strictly rises.
- Violated precondition (`white <= 0`, `peak < 0`): undefined; not tested.

`entityLitColor`:
- `exposure == 1`, `white <= 0`: equals `min(color * (ambient + diffuse * lambert) + highlight, 1)`; the existing flat and unlit expectations hold unchanged.
- `white <= 0`, `exposure == E`: equals the `exposure == 1` result of `color * E` where no channel is capped.
- `white > 0`: the three channels of the result (no highlight, black excluded) keep the ratios of `color`; a brighter `color` (same hue), a normal nearer the light and a larger `exposure` each give a result at least as bright; a black `color` stays black.
- Cap: with `exposure * (ambient_sky + diffuse) <= white`, no highlight and any `color` within [0, 1], no channel exceeds 1 for normals up, down, toward and away from the light; at `color` white, normal chosen so that `(ambient + diffuse * lambert) * exposure == white`, the peak channel is 1 within tolerance.
- The highlight is added after the cap: for a black `color` the result equals the highlight alone, as today.

`k_suit_lighting` (relations of its Doxygen, never the literals): `exposure > 1`, `white > 0`, `exposure * (ambient_sky + diffuse) <= white`; for each of the CORE and DEEP primaries from `canonicalTeamColors`, the result on a vertical face turned to the key light's heading is between 1.0 and 1.2 times the colour per channel, and on a vertical face turned away it is at least half the colour; for MERC's primary no channel reaches 1 on a face straight up.

`setFragLighting` and `EntityFragUniforms`: the size is 176; `exposure[0]` and `exposure[1]` take the lighting's fields, `exposure[2]` and `[3]` are 0; `palette`, `glow`, `tone_glow`, `view`, `clip` are left as they were. `uniformColorFragUniforms` gives `exposure` `{1, 0, 0, 0}`.

`k_mail_primary_shade`: `k_undersuit_tone_scale < k_mail_primary_shade < 1`.

Smoke: none beyond the above; the shader itself is confirmed by the scene pictures and the playtest.

Must not be tested: the values 2.0, 2.0 and 0.85; the worked examples' pixel values; the curve's shape beyond the stated relations; any pixel of a rendered picture.

## Playtest steps

- P-REN-78 Suit exposure. Run `tools/scene_viewer/scenes/suit_exposure_a_factions.sh generated/sv/suit-exposure` after `bazel build //tools/scene_viewer //maps:all`, then play a round on `drop` and one on `katabatic_ta` with `suit_model = mesh`, once per faction.
  - Correct: CORE plates and muscles read slate blue and DEEP plates and scale mail read grey, each close to its art colour; DEEP's undersuit is a shade darker than its plates; every suit still has a lit and a clearly darker shaded side; MERC is bone white with visible facets.
  - Wrong: CORE or DEEP still read black against the ground or the night sky; a suit looks flat, without a shaded side.
  - Over-corrected: CORE reads light blue or DEEP light grey; MERC's lit faces are one white patch without facets; guns, hands or flags glare.
  - If CORE and DEEP are right but still hard to see on dark ground, say so: that is a lighting follow-up, not this plan.

## Sequencing

Each step builds on its own.

1. `entity_shader_uniforms.hpp`: `EntityLighting` gains `exposure` and `white` with their defaults; `k_suit_lighting` keeps today's behaviour for now by leaving the two new initialisers out. `EntityFragUniforms` gains `exposure[4]`, the size assert becomes 176, `setFragLighting` writes it. `entity.frag`: add `vec4 exposure;` to `FragParams` and the rule to the lit line; update the header comment. Run `tools/shaders/recompile.sh`; commit the `.spv` with the sources. (The block and its mirror must change in one commit.)
2. `entity_lighting.hpp` / `.cpp`: `softCapScale`, and `entityLitColor` by the rule.
3. `k_suit_lighting` gets `2.0f, 2.0f`; `k_mail_primary_shade` becomes 0.85 in `mail_pattern.hpp` and `entity.frag`; recompile and commit the `.spv`.
4. `tools/scene_viewer/scenes/suit_exposure_a_factions.sh`, modelled on `faction_a_lineup.sh` (same header-comment form: what it shows, output layout, correct, wrong). For each `--ego-team` 0, 1, 2 and each `--suit` light, medium, heavy: one picture, `--map flat --spawn-xy 0,0 --camera front --distance 3000 --size 1280x720 --suit-model mesh --at 100`, into `<out>/<faction>_<suit>/`. Default `out` as the other scenes'.

No step can run in parallel with another plan that edits `entity.frag` or `entity_shader_uniforms.hpp`. It is disjoint from `PLAN-mesh-inspection` except for `entity_renderer.cpp`, where this plan changes nothing by hand (the two `setFragLighting` calls already cover it).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none. The formula's examples are hand-computed; today's values agree with the measured pictures (`generated/sv/vf-baseline/`, BASE `283d1e2`). No prober run.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
