# PLAN-female-body-draw: female mesh tables and the renderer drawing by gender

Status: ready
Pair: normal (render plumbing over a 290-dependent header and the renderer's start-up upload; nothing is judged by look here, because the shell sets no gender until FB-3d)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-3c).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` with `PLAN-female-body-data` (FB-3a) and `PLAN-female-body-meshes` (FB-3b) merged.

## Goal

The 3D renderer holds a female mesh table per faction next to the male one. It draws every suit (ego, other agents, the agent a spectator follows, death debris) from the table of that agent's gender, in every suit model (`mesh`, `body`) and mesh quality.
After this plan the renderer can draw a female body; the shell starts setting the gender in FB-3d.

## Scope

- In:
  - `RenderAgent::gender` and `FrameScene::ego_gender` (render api).
  - The female mannequin `buildMannequinMeshes(suit, gender)`.
  - The female mesh tables in `buildSuitMeshUpload`.
  - `meshesFor(state, gender)` at every draw site.
  - `DebrisSuit::gender`, `DebrisPiece::gender`, and `addDebris` picking the table by gender.
- Out:
  - Filling the gender from the roster, the config and the scene viewer (FB-3d).
  - Armour over the female body (FB-5 … FB-7): the female table keeps the male armour, shell and optics indices.
  - The 2D renderer (capsules).
  - The `capsule` suit model.

## Current state

- `src/unbound/render/renderer_api.hpp` (`//src/unbound/render:api`, 290 dependents):
  - `struct RenderAgent {state, presentation, colors, name, info}` (line 90).
  - `FrameScene` with `ego_has_body`, `ego`, `ego_presentation`, `ego_colors`, `ego_name`, `agents` (lines 430–446).
- `src/unbound/render/renderer3d_impl.cpp`:
  - `buildSuitMeshUpload(quality)` (line 235) builds `SuitMeshUpload {meshes, tables[k_faction_count], flag_mesh}`. Per suit and per distinct `factionStyle(f).mesh` it calls `buildSuitMeshes`, then hand, arm, mannequin (`buildMannequinMeshes(suit)`), clearance and pod meshes once per suit. Every faction's table copies them.
  - `meshesFor(state)` (line 938) returns `m_suit_meshes[factionIndex(factionOfTeam(team))]`. It is called at lines 932, 1609, 1620, 1663, 1672, 1682, 1971, 2000, 2022, 2031, 2064 and 2094.
  - `struct FirstPersonDraw` (line 1569).
  - The debris fill builds one `DebrisSuit` for the ego and one per `RenderAgent` (lines 962–981), then calls `addDebris(..., m_suit_meshes)` (line 998).
- `src/unbound/render/mannequin_mesh.hpp` (`:mannequin_mesh`, 60 dependents):
  - `buildMannequinPartMesh(part, bone_joint)`.
  - `buildMannequinMeshes(suit)` over `suitBody(suit)`.
  - `k_mannequin_suit_triangle_max = 60000`. The male mannequins measure 57068 / 51528 / 52264 triangles (`probes/female-build-1/output.txt`, BASE `5ffefa16c`).
- `src/unbound/render/debris.hpp` (`:debris`, 41 dependents):
  - `DebrisSuit {state, presentation, aim, motion, body_color, armor_color, effect_color}`.
  - `DebrisPiece` with `suit_type`, `part_index`, `faction`.
  - `spawnDebris(suit, explosions, pose_ns)`.
- `src/unbound/render/entity_effects.hpp` (`:entity_effects`, 30 dependents): `addDebris(entity_renderer, pieces, pose_ns, model, std::span<SuitMeshTable const, k_faction_count> tables)` draws each piece with `tables[factionIndex(piece.faction)]`.
- From FB-3b:
  - `anatomyBaseMeshes(suit, gender, style)`.
  - `bustForm`, `bustBlendMm`, `femaleGluteForm`, `hipFlareForm`, `eggFormOutsideMm`.
  - `k_flare_blend_mm`, `k_female_seat_blend_mm`, `bustBounds`, `femaleSeatJoinBounds`.
- From FB-3a: `genderBody(suit, gender)`.
- `drawnInflation(kind, inflation)` (`body.hpp`) is `inflation / 2` for the torso kinds: light 10, medium 20, heavy 30 mm.
- Start-up cost, measured in `-c opt` (`probes/female-build-1`): the undersuit takes 108–141 ms per suit and the mannequin 21–26 ms per suit, 436 ms for all three suits. So the female tables are built eagerly at start-up. The estimate is about 0.4 s per non-grown style plus 0.07 s, against the measured 0.3–7.3 s per male `buildSuitMeshes` call.

## Design

**api.**
- `RenderAgent` gains `Gender gender = Gender::k_male;` ("the agent's body, `agentGender` of the roster; set by the shell").
- `FrameScene` gains `Gender ego_gender = Gender::k_male;` next to `ego_name`.
- `:api` gains the dep `//unbound/common:gender`. The edge is allowed by `* -> common`.
- This is the plan's only edit to a 290-dependent header. It goes in step 1 of its own, and it only adds fields.

**Mannequin.** `buildMannequinMeshes(suit, Gender::k_male)` equals `buildMannequinMeshes(suit)`. `k_female` builds `buildMannequinPartMesh`-style meshes over `genderBody(suit, k_female)`, with `g = drawnInflation(k_chest, inflation)` (= the pelvis's), as follows:
- **Chest:** `smin(bodyPartOutsideMm(part, ·), eggFormOutsideMm(grown(bustForm(suit), g), ·), bustBlendMm(suit))`.
- **Pelvis:** `smin(bodyPartOutsideMm(part, ·), seat_g, k_female_seat_blend_mm)`, where `seat_g = smin(egg(grown glute), egg(grown flare), k_flare_blend_mm)`.
- **Every other part:** plain.
- `grown(e, g)` adds `g` to every semi-axis and to `radius_down`. For the glute only, it also moves the centre forward by `g`, so the glute's rearmost point stays `k_glute_pack_inset_mm` in front of the pack's rear face. The pack is never inflated, so the pack rule holds on both layers.
- The chest and pelvis bounds are the part's box joined with `bustBounds(suit)` and with `femaleSeatJoinBounds(suit)` respectively, each grown by `g`, then grown by two cells and rounded as today.
- The cell is `mannequinCellMm(part)` of the female part.
- Budget: `k_female_mannequin_suit_triangle_max = 90000`, the same engineering ceiling as FB-3b's female undersuit.

**Upload.**
- `SuitMeshUpload` gains `female_tables[k_faction_count]`. `Renderer3d` keeps them as `m_female_suit_meshes`.
- After the male suit loop, and before the flags, each `female_tables[f]` starts as a copy of `tables[f]`. Then, per suit `s`:
  - **Not grown** (`style.armour != k_grown_muscle`) and not a twin of an earlier faction (the twin rule of the male loop): for every anatomy part `i` of `anatomyBaseMeshes(suit, k_female, style)`, append the mesh and set `female_tables[f].base_mesh[s][i]` to its index. A twin copies the indices of the faction it twins.
  - **Grown:** keep the male base indices. The female grown skin belongs to FB-7.
  - Then append the 30 meshes of `buildMannequinMeshes(suit, k_female)` and set `mannequin_mesh[s][i]` in every `female_tables[f]`.
- All other members of a female table (`armor_mesh`, `shell_mesh`, `optics_mesh`, hands, arm, pod, clearance, faction) are the male table's.
- There is no lazy path: the measured cost is below the 1500 ms rule.

**Drawing.**
- `meshesFor(state, gender)` returns `(gender == k_female ? m_female_suit_meshes : m_suit_meshes)[factionIndex(factionOfTeam(team))]`. The one-argument form is removed.
- Each call site passes the drawn agent's gender:
  - the ego's draws: `s.ego_gender`;
  - a `RenderAgent`'s draws: `agent.gender`;
  - `FirstPersonDraw` gains `Gender gender`, filled from `s.ego_gender` for the ego and from `agent.gender` for a followed agent;
  - `observeUndrawnThrusters` takes the gender of the agent it observes. Its pod and clearance members are equal across genders, but it passes the real gender anyway.

**Debris.**
- `DebrisSuit` and `DebrisPiece` gain `Gender gender = Gender::k_male;`.
- `spawnDebris` copies `suit.gender` into every piece.
- The renderer fills `DebrisSuit::gender` from `s.ego_gender` and `agent.gender`.
- `addDebris` takes a second span `female_tables` and draws a piece with `(piece.gender == k_female ? female_tables : tables)[factionIndex(piece.faction)]`.
- Piece sizes and contact radii stay those of the posed male parts. This is a look-only difference, below a debris piece's tumble.

**Dependencies.**
- `:mannequin_mesh` gains `:female_form`, `//unbound/modelling:female_body` and `//unbound/common:gender`.
- `:debris` and `:entity_effects` gain `//unbound/common:gender`.
- `scripts/dependency_rules.txt` gains `render:mannequin_mesh -> render:female_form` (in the mannequin block). There is no cycle: `female_form` reaches `seat_form`, `modelling` and `common` only.

### Public API sketch

```cpp
// src/unbound/render/renderer_api.hpp (additions)
struct RenderAgent {
    // ...
    /// The body the agent is drawn with: `agentGender` of the roster for its id (a bot without a
    ///   roster entry: `botGender`), set by the shell. Presentation only.
    Gender gender = Gender::k_male;
};
struct FrameScene {
    // ...
    /// The body the ego is drawn with (the local `player_gender`), set by the shell; read only
    ///   while `ego_has_body`.
    Gender ego_gender = Gender::k_male;
};

// src/unbound/render/mannequin_mesh.hpp (additions)
/// \brief The female mannequin's triangle budget: the 30 meshes of `buildMannequinMeshes(suit,
///   k_female)` together have at most this many triangles, on every suit.
inline constexpr std::size_t k_female_mannequin_suit_triangle_max = 90000;

/// \brief The mannequin of `suit`'s body of `gender`, part by part in `suitBody` order, each in its
///   bone's rest frame (`suitSkeleton(suit).joint[bodyPartBones(kind, side).bone]`).
///   `k_male`: exactly `buildMannequinMeshes(suit)`. `k_female`: `buildMannequinPartMesh` of each
///   part of `genderBody(suit, k_female)`, except that, with `g = drawnInflation(k_chest,
///   inflation)`, the `k_chest` part meshes `smin(part, eggFormOutsideMm(bust grown by g),
///   bustBlendMm(suit))` over its box joined with `bustBounds(suit)` grown by `g`, and the
///   `k_pelvis` part meshes `smin(part, smin(glute grown by g, flare grown by g,
///   k_flare_blend_mm), k_female_seat_blend_mm)` over its box joined with
///   `femaleSeatJoinBounds(suit)` grown by `g` (`smin` as in render/female_form.hpp). An egg
///   grown by `g` has every semi-axis and `radius_down` plus `g`; the grown glute's centre also
///   moves `g` forward, so its rearmost point stays `k_glute_pack_inset_mm` in front of the
///   pack's rear face. Each mesh is closed, non-empty and deterministic, with every vertex within
///   one cell (`mannequinCellMm` of the female part) of its solid and with
///   `mannequinTone(kind)`.
/// \pre `suit` valid; `gender` declared.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit,
                                                                               Gender gender);

// src/unbound/render/debris.hpp (additions)
struct DebrisSuit {
    // ...
    /// The body the suit was drawn with: which gender's meshes draw its pieces.
    Gender gender = Gender::k_male;
};
struct DebrisPiece {
    // ...
    /// The body the suit was drawn with (`DebrisSuit::gender`).
    Gender gender = Gender::k_male;
};
// spawnDebris \detail gains: "`gender = suit.gender`".

// src/unbound/render/entity_effects.hpp (changed)
/// \brief ... (as today), with `meshes = (piece.gender == Gender::k_female ? female_tables :
///   tables)[factionIndex(piece.faction)]`.
/// \pre as today.
void addDebris(unbound::render3d::EntityRenderer& entity_renderer,
               std::span<DebrisPiece const> pieces, std::int64_t pose_ns, SuitModel model,
               std::span<SuitMeshTable const, k_faction_count> tables,
               std::span<SuitMeshTable const, k_faction_count> female_tables);
```

`buildSuitMeshUpload`'s Doxygen (`renderer3d_impl.cpp`) gains the female paragraph of "Upload" above, word for word.

### Blast radius

| changed header | target | dependents |
|---|---|---|
| `renderer_api.hpp` | `//src/unbound/render:api` | 290 (step 1 alone, fields only) |
| `mannequin_mesh.hpp` | `:mannequin_mesh` | 60 |
| `debris.hpp` | `:debris` | 41 |
| `entity_effects.hpp` | `:entity_effects` | 30 |

The coder changes 10 files:
- `renderer_api.hpp`;
- `mannequin_mesh.hpp`, `mannequin_mesh.cpp`;
- `renderer3d_impl.cpp`;
- `debris.hpp`, `debris.cpp`;
- `entity_effects.hpp`, `entity_effects.cpp`;
- `src/unbound/render/BUILD.bazel`;
- `scripts/dependency_rules.txt`.

That is one module plus the rules file, about 70–100 coder turns. `addDebris` has one production caller (`renderer3d_impl.cpp:998`) plus its tests.

### Derived data

- No simulation data: render only, and `Gender` reaches the api as a presentation field.
- GPU memory: the female meshes add, per suit, two non-grown undersuit sets (MERC, DEEP; 13 parts, under 90000 triangles each) and one mannequin (under 90000). Start-up time grows by about 1 s in `-c opt` (from the measured per-set times).
- Male output is unchanged: every male table and male draw is the same (asserted).

## Acceptance criteria

- `RenderAgent::gender` and `FrameScene::ego_gender` exist, defaulting to `k_male`.
- `buildMannequinMeshes(suit, gender)` meets its contract.
- `buildSuitMeshUpload` builds `female_tables` as stated, and `meshesFor` takes a gender at every call site: `grep -n "meshesFor(" src/unbound/render/renderer3d_impl.cpp` shows two arguments on every line.
- `addDebris` takes `female_tables`. `spawnDebris` carries the gender.
- With every gender `k_male` (the state until FB-3d), each existing scene-viewer and render test passes unedited, apart from the `addDebris` call sites, which gain the second span.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`mannequin_mesh_test.cc` additions, for each suit:
- `buildMannequinMeshes(suit, k_male)` equals `buildMannequinMeshes(suit)`, mesh for mesh and vertex for vertex.
- `buildMannequinMeshes(suit, k_female)`:
  - 30 meshes, each closed, non-empty and deterministic (two calls equal), every vertex `mannequinTone(kind)`.
  - Every vertex lies within one cell of its documented solid: rebuild the solid in the test from the public form functions and the grown-egg rule.
  - The bust shows: some female chest vertex lies in front of the male mannequin's frontmost chest vertex. In the bone frame `z` is forward.
  - The glutes show: some female pelvis vertex lies behind the male mannequin's rearmost pelvis vertex.
  - The pack rule: no female pelvis vertex lies behind the pack's rear face `P` (FB-3b's `P`) by more than one cell.
  - The limbs are thinner: the radial extent of each female `k_upper_arm`, `k_forearm` and `k_shin` mesh about its axis is below the male one.
  - The total triangle count is at most `k_female_mannequin_suit_triangle_max`.
- The parts whose `genderBody` part equals the male one (head, jaw, backpack, hands, feet) give meshes equal to the male ones.

`debris_test.cc` additions:
- `spawnDebris` with `suit.gender = k_female` gives pieces that all have `gender == k_female`.
- Every other field equals the `k_male` call with the same arguments.

`entity_effects` `addDebris` test (where the existing ones observe drawn mesh indices):
- A female piece draws the indices of `female_tables[factionIndex(faction)]`; a male piece those of `tables`.
- With `female_tables` equal to `tables`, the output equals today's.

The upload lives in the anonymous namespace of `renderer3d_impl.cpp` and is not unit-tested. The smoke covers it: `//:smoke` and the scene-viewer smoke tests start the 3D renderer, which builds both table sets.

Must not be tested:
- triangle counts below the budgets;
- vertex positions;
- the start-up time.

## Playtest steps

None: no gender reaches the renderer until FB-3d, which carries the step.

## Sequencing

1. `renderer_api.hpp` fields and the `:api` dep. Build `//...` (290 dependents; nothing else changes).
2. `mannequin_mesh.hpp/.cpp` gender overload, its deps, and the rules line. Build `//src/unbound/render:mannequin_mesh`.
3. `debris.hpp/.cpp` and `entity_effects.hpp/.cpp`: the gender fields and `addDebris(..., female_tables)`. Update the one production call to pass `m_suit_meshes` twice, so the tree stays green.
4. `renderer3d_impl.cpp`:
   - add `female_tables` to the upload;
   - add `meshesFor(state, gender)` at every site;
   - pass `FirstPersonDraw::gender`;
   - fill `DebrisSuit::gender`;
   - make the `addDebris` call pass `m_female_suit_meshes`.

Not beside FB-3d (FB-3d builds on it); may run beside FB-2.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: the measured timings and triangle counts (`probes/female-build-1`, BASE `5ffefa16c`); the inflation from `drawnInflation`; the budgets are stated as engineering ceilings.
- [x] Current state cited from `renderer_api.hpp`, `renderer3d_impl.cpp` (lines named), `mannequin_mesh.hpp/.cpp`, `debris.hpp` and `entity_effects.hpp`, read for this plan.
- [x] No playtest step (FB-3d's).
- [x] New dependency edge named; no cycle.
- [x] Blast radius filled in; the 290-dependent header is step 1 of its own and only adds fields.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.

What could not be established without building:
- the female mannequin triangle totals (ceiling 90000; the male counts are 51.5k–57.1k);
- the exact added start-up time (estimate about 1 s in `-c opt`).
