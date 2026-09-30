# PLAN-suit-shading: light that shows the plates, and a shadow under the feet

Status: ready (start only after PLAN-suit-mesh-pipeline is merged; it must land before PLAN-deep-plates takes its pictures)
High pair: yes (it changes the shared entity fragment uniforms a second time; the pass that shares them broke silently once)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "rendering improvements are fine"
- "If all of these are acceptable, we might improve the rendering, but that is some way down the road."
- "the plates themself may be dull in the beginning and we can glow them up once they are where they should be."
- "It all has to fit together in the end, that is the most important part"
- 2026-09-30, asked whether the shading avenue was covered and offered a small shading plan in the slot after the mesh pipeline (lower ambient with a sky and ground tint, stronger diffuse, a modest specular on the primary and secondary tones only, a simple contact shadow; projectiles, shells and effects unchanged): "write it after the pipeline as suggsted".
Concept sources: `docs/art/deep-core-armor-design-language.md` section 3.2 "Primary: dull, rough, matte gray metal with light abrasion and edge wear."; section 1 "Undersuit: Dark flexible nanomaterial suit"; section 2 (the Core) "Surfaces: slick and almost wet or glistening."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A suit drawn from meshes is lit so that its shapes read: faces turned away from the light are clearly darker, the sky side is lighter than the ground side, armour catches a modest highlight while the undersuit stays matte, and a soft dark patch on the ground shows where the suit stands or how high it flies.
The entity shader lights everything at 65 % ambient and 35 % diffuse today, under which two overlapping plates differ by a few percent and the armour plans' geometry would not be seen.
Only suits in the mesh model change; every projectile, shell, trail, zone and the two cheaper suit models look exactly as they do now.

## Scope

- In:
  - Per-draw lighting parameters in the entity fragment uniforms: ground and sky ambient, diffuse, a specular strength per tone and a shininess.
  - `EntityRenderer::setLighting`: the lighting the following draws are recorded with.
  - Suit lighting for everything that belongs to a suit in the mesh model: body meshes, hands, the wrist laser box, robotic arms and grippers, held and stowed weapons, debris.
  - A contact shadow under every suit in the mesh model.
- Out (non-goals and follow-ups):
  - Terrain, structures, sky: untouched. The light direction is not changed.
  - Cast shadows, shadow maps, ambient occlusion, textures, normal maps, panel lines in the shader, edge wear, reflections.
  - Any change to projectiles, explosions, trails, beams, shield and spawn shells, the ski dish, spawn zones, deployables, flags.
  - The `body` and `capsule` suit models and the 2D backend: pixel-identical to before.
  - A faction-specific material (the Core's wet look): the parameters are per draw, so it is a later data choice.
  - Bloom from highlights: the lit colour is capped at 1 before the emissive term, so only emissive faces bloom.

## Current state

- `render/shaders/entity.frag`: `out = palette[tone].rgb * (k_ambient + k_diffuse * lambert) + emissive` with `k_ambient = 0.65`, `k_diffuse = 0.35`, `k_light_dir = normalize(0.4, 0.5, 0.75)`, the same constants as `terrain.frag` ("keep the two in sync so entities and terrain share one light direction").
- `render/entity_shader_uniforms.hpp` (PLAN-suit-mesh-pipeline): `EntityFragUniforms {palette[16], glow[4], tone_glow[4]}` (96 bytes), `uniformColorFragUniforms`; shared by `entity_renderer.cpp` and `spawn_zone_renderer.cpp`.
- `render/entity_renderer.*`: `begin(view_proj, camera_pos_mm, camera_forward, emissive)`; `PendingDraw` carries the rim falloff's view direction (camera to the draw's centre) when a rim is asked for; `addRigidMesh`, the primitive `add*` calls.
- `render/entity_effects.*`: `addSuitBody`, `addFirstPersonArms`, `addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addCarrierArms`, `addHeldPlaceable`, `addHeldThrowable`, `addThrusters`, `addDebris`, each given the suit model or called per suit by the backend.
- `world/jet_clearance.hpp`: `clearanceAlong(map, start, direction, range, step, probe)`.
- `render/ski_dish.*`: the precedent for a ground-hugging translucent draw under a suit.
- The scene target is HDR with a bloom pass (PLAN-add-glow): values above 1 bloom.
- ISSUES.md "Mine-behaviour leftovers" (d) ("one flat tone with no underside value, shadow or bob") names the same flatness for another object; not closed here.

## Design

### Lighting model

Per fragment, with `n` the unit normal, `L` the unit light direction (unchanged), `V` the unit direction from the draw's centre to the camera (one per draw), `H = normalize(L + V)`, `c = palette[tone].rgb`:

- `ambient = mix(ambient_ground, ambient_sky, n.z * 0.5 + 0.5)`
- `lit = c * (ambient + diffuse * max(dot(n, L), 0)) + tone_specular[tone] * pow(max(dot(n, H), 0), shininess)`
- `out.rgb = min(lit, 1) + emissive`, `out.a = palette[tone].a`

Two parameter sets:

| | `ambient_ground` | `ambient_sky` | `diffuse` | `shininess` | `tone_specular` (primary, secondary, undersuit, emissive) |
|---|---|---|---|---|---|
| Flat (every draw today) | 0.65 | 0.65 | 0.35 | 1 | 0, 0, 0, 0 |
| Suit | 0.30 | 0.55 | 0.45 | 24 | 0.20, 0.30, 0, 0 |

With the flat set `lit` is `c * (0.65 + 0.35 * lambert)`, which never exceeds 1 for a colour within [0, 1], so the cap changes nothing and the output equals today's.
With the suit set a face turned straight at the light is about `c * 0.97` (the light comes from 50 degrees above the horizon, so that face's ambient is 0.52), a face turned from the light and toward the ground `c * 0.30`: a contrast of more than three to one where it was about one and a half to one. The undersuit and emissive tones take no highlight.

One view direction per draw is an approximation that is good for parts the size of a limb and cheap: it needs no world position in the fragment stage and no vertex change. The renderer already computes it for the rim falloff.

### Uniforms

`EntityFragUniforms` becomes `{palette[16], glow[4], tone_glow[4], light[4], tone_specular[4], view[4]}` (144 bytes, std140, six `vec4`-aligned members after the palette array): `light = (ambient_ground, ambient_sky, diffuse, shininess)`, `view = (V.x, V.y, V.z, 0)`.
`uniformColorFragUniforms` fills the flat set and a zero `view`, so `spawn_zone_renderer.cpp`, which already builds its uniforms through it, needs no change beyond recompiling against the new struct.
`entity.frag` and its `.spv` are regenerated with `tools/shaders/recompile.sh`; `--check` must pass. `entity.vert` is unchanged.

### EntityRenderer

- `setLighting(EntityLighting const&)`: every draw recorded after the call carries that lighting; `begin()` resets it to the flat set. Each `PendingDraw` stores its lighting and its view direction (the unit vector from the draw's centre to the camera; zero when the camera sits on the centre).
- No `add*` signature changes.

### Who gets suit lighting

In the 3D backend, when `scene.suit_model == k_mesh`: `setLighting(k_suit_lighting)` before the suit-owned draws of each suit (body meshes, hands and laser box, first-person arms, weapon boxes, the arm weapon box, the utility arm, carrier arms, grippers, the held placeable's and throwable's draw is excluded, see below) and before the debris, and `setLighting(k_flat_entity_lighting)` after them.
Excluded on purpose, always flat: thruster outlets, flames and backfire; the held round and the held deployable (they are the same objects as the flying round and the placed deployable, which stay flat); shields, overcharge and spawn shells; the ski dish; nameplate bars.
With `k_body` or `k_capsule` nothing is switched: all flat.

### Contact shadow

`contactShadow(state, map)`, pure: casts straight down from the feet with `clearanceAlong(map, feet, (0, 0, -1), k_contact_shadow_range_mm, k_contact_shadow_step_mm, 0)`. No hit within the range: no shadow. A hit at height `h` below the feet: a disc centred on the hit point lifted by `k_contact_shadow_lift_mm`, radius `capsule radius * (1 + h / range * k_contact_shadow_spread)`, alpha `k_contact_shadow_alpha * (1 - h / range)`.
The 3D backend draws it for the ego (when it has a body and the view is not first person) and every agent when the suit model is the mesh: a black translucent cylinder of that radius and a thickness of 2 mm with a vertical axis, flat lighting, no glow.
On a slope the flat disc cuts into the uphill side; that is accepted in this plan.

### Files and dependency direction

- `render/entity_shader_uniforms.hpp`: the struct, `EntityLighting`, the two constant sets, `uniformColorFragUniforms`.
- New `render/entity_lighting.hpp` (`:entity_lighting`, pure, no deps but `:entity_shader_uniforms`): `entityLitColor`, the C++ statement of the shader's formula, for tests and as the one written definition.
- New `render/contact_shadow.hpp` / `.cpp` (`:contact_shadow`, pure; deps `//src/unbound/core`, `//src/unbound/physics:types`, `//src/unbound/world`, `//unbound/common:suit`). New rule lines: `render:contact_shadow -> core`, `-> physics`, `-> world`, `-> common`; `render:backend_3d -> render:contact_shadow`; `render:entity_lighting -> render:entity_shader_uniforms`.
- `render/shaders/entity.frag` and `.spv`; `render/entity_renderer.*`; `render/renderer3d_impl.cpp`; `render/entity_effects.cpp` only if it, not the backend, brackets the suit draws.
- No config key, no thread, wire or map change.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| flat set | 0.65, 0.65, 0.35 | `entity_shader_uniforms.hpp` | the shader's existing constants, unchanged |
| suit ambient ground / sky | 0.30 / 0.55 | same | engineering: the shaded side stays readable ("entities are gameplay signals and must stay readable at range", `entity.frag`), and sky ambient plus diffuse is exactly 1, so no unlit-highlight face can exceed the colour itself |
| suit diffuse | 0.45 | same | engineering |
| suit specular primary / secondary | 0.20 / 0.30 | same | design language: primary "dull, rough, matte"; developer: "dull in the beginning" |
| suit shininess | 24 | same | engineering: a broad highlight |
| `k_contact_shadow_range_mm` | 6 000 | `contact_shadow.hpp` | engineering: gone above 6 m |
| `k_contact_shadow_step_mm` | 100 | same | engineering |
| `k_contact_shadow_lift_mm` | 20 | same | engineering: above the terrain, below the ski dish |
| `k_contact_shadow_alpha` | 0.35 | same | engineering |
| `k_contact_shadow_spread` | 0.5 | same | engineering: half as wide again at the range's end |

First values to be judged in pictures; tests must not pin them.

### Public API sketch

```cpp
// src/unbound/render/entity_shader_uniforms.hpp

/// \brief How an entity draw is lit: the ambient for a face turned to the ground and for one
///   turned to the sky, the diffuse weight, the highlight's exponent and its strength per tone
///   (indexed by `MeshTone`).
struct EntityLighting {
    float ambient_ground;
    float ambient_sky;
    float diffuse;
    float shininess;
    float tone_specular[4];
};

/// \brief The lighting of every entity draw before PLAN-suit-shading: equal ground and sky
///   ambient, no highlight. With it the shader's output equals the former `colour * (0.65 + 0.35 *
///   lambert) + emissive`.
inline constexpr EntityLighting k_flat_entity_lighting{0.65f, 0.65f, 0.35f, 1.0f, {0, 0, 0, 0}};

/// \brief The lighting of suit-owned draws in the mesh suit model.
/// \detail Relations: `ambient_ground < ambient_sky < k_flat_entity_lighting.ambient_sky`;
///   `ambient_sky + diffuse <= 1`; the primary and secondary highlights are positive and at most
///   0.5; the undersuit and emissive highlights are zero.
inline constexpr EntityLighting k_suit_lighting{0.30f, 0.55f, 0.45f, 24.0f, {0.20f, 0.30f, 0, 0}};

/// \brief Mirrors `shaders/entity.frag`'s fragment uniform block byte-for-byte: `palette`, `glow`,
///   `tone_glow` as before; `light` = (ambient_ground, ambient_sky, diffuse, shininess);
///   `tone_specular`; `view` = the unit direction from the draw's centre to the camera in xyz (zero
///   when unknown), w unused.
struct EntityFragUniforms {
    float palette[16];
    float glow[4];
    float tone_glow[4];
    float light[4];
    float tone_specular[4];
    float view[4];
};
static_assert(sizeof(EntityFragUniforms) == 144);

/// \brief The fragment uniforms of a one-colour, flat-lit draw: four copies of `color`, `glow`,
///   `tone_glow` all 1, `k_flat_entity_lighting`, a zero `view`.
[[nodiscard]] constexpr EntityFragUniforms uniformColorFragUniforms(float const color[4],
                                                                    float const glow[4]);
```

```cpp
// src/unbound/render/entity_lighting.hpp

/// \brief The lit colour `shaders/entity.frag` computes before the emissive term, for a fragment
///   of `color` and tone `tone` with unit normal `normal`, unit light direction `light_dir` and
///   unit surface-to-camera direction `view_dir` (zero: no highlight).
/// \pre `normal` and `light_dir` unit; `view_dir` unit or zero; `tone < 4`.
/// \detail `ambient = ambient_ground + (ambient_sky - ambient_ground) * (normal.z * 0.5 + 0.5)`;
///   `lambert = max(dot(normal, light_dir), 0)`; `highlight = tone_specular[tone] *
///   pow(max(dot(normal, normalize(light_dir + view_dir)), 0), shininess)` (0 when `view_dir` is
///   zero); the result is `min(color * (ambient + diffuse * lambert) + highlight, 1)` per channel.
///   With `k_flat_entity_lighting` it is `color * (0.65 + 0.35 * lambert)` for every normal, view
///   and tone.
[[nodiscard]] std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                                  std::array<float, 3> const& color, int tone,
                                                  std::array<float, 3> const& normal,
                                                  std::array<float, 3> const& light_dir,
                                                  std::array<float, 3> const& view_dir);
```

```cpp
// src/unbound/render/entity_renderer.hpp  (addition)

    /// \brief Sets the lighting every draw recorded from now on is rendered with, until the next
    ///   call or the next `begin()`, which resets it to `k_flat_entity_lighting`.
    /// \detail A draw also records the unit direction from its centre (its model matrix's
    ///   translation) to the camera of `begin()`, which the highlight uses; it is zero when the
    ///   camera is on the centre.
    void setLighting(EntityLighting const& lighting);
```

```cpp
// src/unbound/render/contact_shadow.hpp

/// \brief A suit's shadow patch on the ground: a horizontal disc.
struct ContactShadow {
    Vec3d center_mm;
    double radius_mm = 0.0;
    float alpha = 0.0f;
};

/// \brief The shadow under `state`, or `nullopt` when no solid lies within
///   `k_contact_shadow_range_mm` below its feet.
/// \pre `state.suit_type` valid.
/// \detail With the feet `F = state.body.position`, `hit = clearanceAlong(map, F, (0, 0, -1),
///   k_contact_shadow_range_mm, k_contact_shadow_step_mm, 0)`, `h` its distance and `q = h /
///   k_contact_shadow_range_mm` in [0, 1]: `center = F - (0, 0, h) + (0, 0,
///   k_contact_shadow_lift_mm)`; `radius = describe(suit).radius * (1 + q *
///   k_contact_shadow_spread)`; `alpha = k_contact_shadow_alpha * (1 - q)`. So a standing suit has
///   the darkest and smallest patch under its feet, a flying suit a fainter and wider one on the
///   ground below it, and none above the range. Depends on `state` only through its position and
///   suit. Pure.
[[nodiscard]] std::optional<ContactShadow> contactShadow(PlayerState const& state,
                                                         GameMap const& map);
```

## Acceptance criteria

Each holds at 1280x720 and 1920x1080.

1. With `suit_model` `body` or `capsule`, every picture equals the picture before this plan, pixel for pixel in the scene viewer.
2. With `suit_model = mesh`, every draw that is not suit-owned (projectiles, explosions, trails, beams, shells, the ski dish, spawn zones, deployables, flags, thruster glow and flames, the held round and deployable) equals its picture before this plan.
3. `tools/shaders/recompile.sh --check` passes; `sizeof(EntityFragUniforms) == 144`; spawn zones draw correctly (the pass that shares the layout).
4. For the light, the medium and the heavy suit in the mesh model: faces toward the light are clearly lighter than faces away from it, upward faces lighter than downward ones; the pack, the visor and the plates of later plans show a highlight that moves with the camera, the undersuit none.
5. Hands, robotic arms, grippers and weapons of a mesh suit are lit like its body: no part of a suit looks flat beside another.
6. No suit surface blooms; only emissive faces and effects do.
7. Each of the three suits has a dark patch under its feet when standing, a fainter, wider one on the ground when flying below 6 m, none above; none in first person under the own body; none with `body` or `capsule`.
8. A suit's darkest face is still readable against dark terrain at 50 m, and its team or player colour is still recognisable.
9. Nothing under `src/unbound/physics/`, `src/unbound/animation/`, `unbound/` is modified; `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; `scripts/dependency_rules.txt` gains exactly the listed edges.
10. Pictures: each suit with `mesh`, front, side and back, standing on light and on dark terrain; one flying at 3 m; one in first person with a small gun; the same frames with `body` for criterion 1; a spawn zone and a fight with projectiles and an explosion for criteria 2 and 3.

## Test contract

Relations only; no lighting value as a literal.

- `k_flat_entity_lighting`, `k_suit_lighting`: the documented relations.
- `uniformColorFragUniforms`: four equal palette entries, `tone_glow` all 1, `light` and `tone_specular` equal to the flat set, `view` zero; constant-expression use.
- `entityLitColor` (`//src/unbound/render:entity_lighting_test`):
  - flat set: equals `color * (0.65 + 0.35 * lambert)` read from the flat set's fields, for normals toward, across and away from the light, any view, every tone;
  - suit set: an upward normal is lighter than a downward one at equal lambert; a normal toward the light is lighter than one away from it; the highlight is largest when the normal bisects light and view, zero for the undersuit and emissive tones, zero for a zero view; no channel exceeds 1; monotone in lambert;
  - boundaries: normal straight up, straight down, exactly perpendicular to the light.
  - A non-unit normal or a tone outside 0..3 is undefined, not tested.
- `contactShadow` (`//src/unbound/render:contact_shadow_test`, maps from `testing/map_fixtures.hpp`): standing on flat ground (centre under the feet at the lift height, the smallest radius, the largest alpha); at several heights (radius grows, alpha falls, both monotone); just inside and just outside the range; above a structure (the patch is on the structure); over a pit deeper than the range (none); each suit's radius follows its capsule radius; fields of the state other than position and suit do not matter.
- `EntityRenderer::setLighting`, the shader and the backend's bracketing are GPU code: not unit-tested; criteria 1 to 7 cover them by pictures and `recompile.sh --check` by the merge gate.
- Smoke scenario (in `tests/render_sim/`): a world from `testing/map_fixtures.hpp` stepped through `stepWorld` while an agent jets up beyond the shadow range and lands: `contactShadow` is present on the ground, fades and widens monotonically with height, disappears beyond the range, and returns at landing under the feet.
- Must not be tested: the constants' values, picture content, frame time.

## Playtest steps

1. `suit_model = mesh`. Walk around each suit in daylight: the body has a lit side and a shaded side, the pack and visor catch a soft highlight as you move, the undersuit stays matte.
   - Wrong: a part of a suit that stays flat beside the rest (a hand, a weapon, a carrier arm); a highlight on the undersuit; a white-hot glare.
   - Over-corrected: the shaded side so dark that an enemy in shadow is hard to see, or its team colour cannot be told; say at what distance.
2. Look at a fight: projectiles, explosions, trails, shields, the ski dish and spawn zones look exactly as before.
3. Stand, jump, fly: the dark patch sits under the feet, fades and widens as you rise, is gone above about 6 m, and marks where you will land.
4. Stand on a steep slope: the patch cuts into the hill on the uphill side. Note how bad it looks; it is a known limit.
5. Switch to `body` and to `capsule`: everything is as it always was, no patch.
6. First person: the arms and gun are lit like the third-person suit; no patch under you.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `EntityLighting`, the two sets, the new `EntityFragUniforms`, `uniformColorFragUniforms`; `entity.frag` and its `.spv`; `EntityRenderer` storing and pushing lighting and view per draw, `setLighting`; `entity_lighting.hpp` and its tests. Every draw still uses the flat set: pictures must be unchanged after this step alone, spawn zones included.
2. The 3D backend brackets suit-owned draws with the suit lighting in the mesh model.
3. `contact_shadow.*`, its tests and rule lines; the backend draws it.
4. Gates; pictures.

Step 1 cannot be split (shader, struct and both users together). Step 3 is independent of step 2.
Not parallel with any plan that edits the entity shaders, `entity_shader_uniforms.hpp`, `entity_renderer.*` or `renderer3d_impl.cpp`. It can run beside PLAN-limb-hinge-roll (animation only).
The art critic judges criterion 10's pictures after the reviewer.

Orchestrator write-back: MAP.md (`render`: `:entity_lighting`, `:contact_shadow`, the uniform layout), STATUS.md, PLAYTEST.md (the six steps).

## Out of scope / follow-ups

- "Glow them up" (developer): stronger highlights, emissive seams, per-faction materials (the Core's wet look is a higher specular and shininess on the same parameters).
- The shadow patch following the ground's slope (the ski dish's approach), and cast shadows.
- Suit lighting for the `body` model, deployables and flags, if the contrast between a mesh suit and a flat turret looks wrong.
- Panel lines and edge wear in the shader; the plates carry that detail as geometry for now.
- Terrain lighting, which shares the light direction and would need the same treatment to match.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (the new edges are listed).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes; render code stays untyped).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
