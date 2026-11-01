# PLAN-faction-style-axis: a faction axis for the drawn suit

Status: ready
Pair: normal
Backlog source: developer brief in the planning session of the faction series (no backlog file); quoted in full under "Developer brief" below. Every plan of the series quotes the part it implements.
Concept sources: `docs/background/suit.md` ("Each faction builds the same classes in its own style and three colours"), `docs/background/world.md` ("The faction (CORE, DEEP, MERC) is livery and style only"; "Team matches are CORE against DEEP. Free-for-all matches are played as MERC"), `docs/background/core.md`, `deep.md`, `merc.md` "Suit style". No `guidance/` row covers suit art; `guidance/deviation-thruster-orb-pairs.md` (orb count) is untouched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## The faction series

The drawn suit today is one mixture of the three factions: DEEP's compound-eye helmet, DEEP's chevron plates and scale mail, CORE's striped tubes as auxiliary arms, MERC's jointed utility arm and MERC's thruster orbs, every agent alike. The series gives each faction its own look, one aspect per plan, in this order:

1. `PLAN-faction-style-axis` (this plan): the faction axis, no visible change.
2. Skins, in two plans:
   - 2a `PLAN-faction-skins`: the per-draw skin-pattern selector in the entity shader and DEEP's plate mail (rounded-bottom overlapping plates).
   - 2b `PLAN-faction-skins-merc-core`: MERC's glowing crimson hex lattice, CORE's rough skin, full-colour CORE and MERC undersuits.
3. `PLAN-faction-helmet-core`: CORE's two large glowing dome eyes and elongated chin (adds the leaves `surface_hit` and `helmet_style_mesh`).
4. `PLAN-faction-helmet-merc`: MERC's slit visor with stitch marks (1/2/4 by class) and swept-back side blades.
5. `PLAN-faction-armour-merc`: MERC's flat faceted plates with a low glow, per class.
6. CORE armour, in two plans:
   - 6a `PLAN-faction-armour-core`: grown muscle layers, thicker from light to heavy.
   - 6b `PLAN-faction-armour-core-domes`: the heavy's translucent dome plates.
7. `PLAN-faction-arms-core`: CORE tentacles for the utility and the large arm (adds the leaf `tube_path`).
8. `PLAN-faction-arms-deep`: DEEP telescoping arms with glowing rings, auxiliary arms included.
9. `PLAN-faction-thrusters`: CORE and DEEP thrusters on short tentacle or antenna stalks.

Order and parallelism. Every plan needs this one landed first. Items 2a to 6b form one chain in the order listed (each states its own prerequisites; 2b, both helmets and the three armour plans edit `render/suit_mesh.cpp`, 2a only its header's contract). Items 7 to 9 form a second chain (8 reuses 7's curve helper, 9 reuses 7's and 8's draw helpers); it works in `entity_effects` and new leaves, not in `suit_mesh`, so it may run beside the first chain except where both edit `entity_effects.hpp/.cpp` or `entity.frag` in the same window (the orchestrator serialises those merges).

### Developer brief

> Create a series of plans with the goal to differentiate the three teams.
> The current mesh model is a mixture of the three.
>
> Helmet:
> • CORE: two large domes as glowing eyes (is enough for differentiation in this first step, tentacle element can come later -- though an elongated chin would be a good start)
> • DEEP: as current
> • MERC: one long horizontal slit Viso. The L has a central thing vertical triangular up and triangular down shape (like a stitch), the medium has two (one at each normal eye position), the heavy has two at each position where the M has one (total of 4); note the elongated shapes at the left and right back of the head (see art)
>
> Under suit:
> Each in its fraction color, merc has hex marking (like current armor scales, but dark red lines)
>
> Armor plates:
> • CORE: no plates but muscle shapes with rough skin texture; only heavy has translucent plates (dome shaped)
> • DEEP: current staggered plates, what is now hex shall become like plate mail (overlapping small plates)
> • Merc: under-arm and shin become simple cylinders with one edge on the outside (middle finger to elbow line and front of shins) (radar breaking stealth fighter style); body armor also become one plate with at least one outwards facing angle; breast plate should have a vertical and horizontal line; no under armor like Deep, the large off-white plates themselves have a low glow to them.
>
> Arm design:
> • CORE: like current aux arms: stretchy round tentacles with three glowing lines for all arms (positions of end effector remains exactly the same)
> • DEEP: new design: extending segments with glowing rings where the conic segments meet. Can get very short (ring next to ring) or extend far. Size and form roughly like CORE
> • MERC: like current utility arm (cylinders and balls) aux arms out of scope for now.
>
> Thrusters:
> • CORE: thrusters are at the end of short tentacles (just a bit thicker than the flame). Always moving such that they "look" into the fireing direction, then curve to the socket on the suit
> • DEEP: like core but with the segmented antennae instead of the tentacles
> • MERC: Orbs as today, adding moving parts out of scope for now.
> • thrusters tentacle/antennae in effect color instead of player color (arms are in player color); but else the style is the same

### Decisions taken with the developer (binding for the whole series)

- Which team draws which faction: team 1 CORE, team 2 DEEP, every other team id (0, the teamless modes; the placeholder teams 3 and 4; the spectator sentinel; out of range) MERC, as the colour fallback does.
- The faction styles apply to the `mesh` suit model (`SuitModel::k_mesh`, the default) only. `body` and `capsule` keep today's draws for every faction.
- DEEP plate mail is a shader pattern (no new geometry); its plates are chevron-like with a rounded lower edge, overlapping.
- Undersuit: CORE and MERC in their full team colour (no darkening); DEEP keeps today's darker shade. MERC's hex lines are crimson (the effect colour) and glow.
- Colours of arms and thruster stalks: bodies in the team (armour) colour on every arm and stalk; only the glow differs: glowing lines and rings in the player colour on arms, in the effect colour on thruster stalks.
- MERC plates (clarified after the first draft): the main plates carry no emissive feature; the breastplate and every other torso, shoulder, upper-arm, thigh and shell plate is pure bone white; only the forearm and shin plates have a low glow; the glowing pattern is the undersuit's.
- MERC armour per class: light forearms, shins and the chest plate; medium adds upper arms and thighs as edged cylinders, the torso plate down to the pelvis and flat shoulder plates; heavy adds today's heavy shell sites (chest, shoulders, shins, boots, chin) as flat faceted double plates.
- MERC auxiliary arms keep today's striped tubes, unchanged, until a later MERC aux-arm plan.
- CORE heavy: translucent dome plates at today's heavy shell sites (chest, shoulders, shins, boots, chin); CORE muscle layers on every class, thicker and fuller from light to heavy.
- CORE and DEEP thrusters (clarified after the first draft, superseding an earlier "two orb diameters" stalk length): the thrust exhaust positions stay exactly as they are today, so no new blocker of the flames appears and no layout, clearance or arm search has to be re-run; the stalk is a short, thick trunk within the old orb's place, its nozzle at today's outlet.

## Goal

Give the renderer a faction axis: which faction an agent is drawn as, a constexpr table of each faction's style choices, and suit meshes built and looked up per faction.
Nothing looks different yet: every faction's table row holds today's look, so the series' later plans each change one row field and the code behind it, without touching the plumbing again.

## Scope

- In:
  - A new render leaf `faction_style.hpp`: `Faction`, `factionOfTeam`, the style enums with today's look as their only value, `SuitMeshStyle`, `FactionStyle`, `factionStyle`.
  - `buildSuitMeshes(suit, SuitMeshStyle)`: the style becomes an input of the suit mesh builder; output unchanged for today's style.
  - The 3D backend builds one `SuitMeshTable` per faction, building each suit's meshes once per distinct `SuitMeshStyle` and sharing the uploaded meshes between factions with equal styles; it draws every agent (ego, others, first person, debris) with its faction's table.
  - `SuitMeshTable::faction`, so a draw function knows the faction it draws.
  - `DebrisPiece::faction`, so death debris keeps the faction's meshes.
  - A scene script with all nine faction-class combinations.
- Out (non-goals and follow-ups):
  - Any visible change (plans 2 to 9).
  - Faction looks in the `body` and `capsule` models, the 2D renderer, HUD, menus, the info page, the model shot's options (the model shot already takes `team merc|core|deep`).
  - Colour changes (`suitMeshPalette` stays as is; `PLAN-faction-skins` changes the undersuit shade).
  - The ISSUE 26-09-28-06 visor colour role (stays open).

## Current state

- `render/entity_effects.hpp`: `SuitMeshTable` (indices of every uploaded suit mesh per `SuitType`: `base_mesh`, `armor_mesh`, `hand_mesh`, `mannequin_mesh`, `pod_mesh`, `clearance`, `arm`). Every suit draw (`suitMeshDraws`, `addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody`, `addArm`, `addCarrierArms`, `addThrusters`, `addDebris`) takes one `SuitMeshTable const&` and indexes it by `state.spawn.suit_type` (debris: `DebrisPiece::suit_type`).
- `render/renderer3d_impl.cpp`: `buildSuitMeshUpload()` (anonymous namespace, lines ~166-230) loops the three suits and appends `buildSuitMeshes`, hands, arm set, mannequin and orb meshes to one list; the renderer keeps one `render::SuitMeshTable m_suit_meshes` and passes it to every draw (lines ~745, ~1514-1675).
- `render/suit_mesh.hpp`: `buildSuitMeshes(suit::SuitType suit)` (the two layers of every part; contract in its `\detail`). Callers: `renderer3d_impl.cpp`, `suit_mesh_test.cc` (5), `tests/render_sim/suit_mesh_step_world_test.cc` (3), `tests/render_sim/mannequin_step_world_test.cc` (1), `tests/render_sim/pack_shell_measure_test.cc` (1).
- `render/debris.hpp`: `DebrisPiece` (`suit_type`, `part_index`, palettes), `spawnDebris` fills them from a `DebrisSuit` (whose `state` carries `spawn.team_id`).
- Team ids: `unbound/state/agent.hpp` `AgentSpawn::team_id` (0 no team, 1..`k_max_teams`, or `k_spectator_team`); colours `world/team_palette.hpp` `canonicalTeamColors` (1 CORE, 2 DEEP, MERC for everything else but the placeholders 3 and 4).
- STATUS "Rendering 3D" line on `suit_model` (`mesh` = per-part undersuit, armour, helmet, ...).
- The scene viewer takes `--ego-team <0..4>` and `--agent "...,team=<0..4>"` (`tools/scene_viewer/scene_script.hpp`).

## Design

- Dependency rules for this plan, added to `scripts/dependency_rules.txt` with the BUILD change: `render:suit_mesh -> render:faction_style`, `render:entity_effects -> render:faction_style`, `render:debris -> render:faction_style`, `render:backend_3d -> render:faction_style`.
- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- New leaf `src/unbound/render/faction_style.hpp`, target `//src/unbound/render:faction_style`, header-only, no deps but the standard library. Namespace `unbound::render`. Nothing in it reads `world`, `game` or `state`: the team id comes in as a plain `std::uint8_t`.
- The style enums each hold today's look as their one value; later plans add values. Every `switch` over them is exhaustive with no `default`, so a new value is a compile error until handled.
- `buildSuitMeshes` takes a `SuitMeshStyle` (the part of the style the body meshes depend on). With today's style its output is byte-for-byte today's (`suit_mesh_test` keeps passing with the extra argument). `suit_mesh` gains the dep `:faction_style`.
- `SuitMeshTable` gains `Faction faction = Faction::k_merc` (the faction whose meshes it holds). `entity_effects` gains the dep `:faction_style`. The draw functions keep their signatures and keep indexing by suit type; they do not yet read `faction` (later plans do, through `factionStyle(meshes.faction)`).
- `renderer3d_impl.cpp`:
  - `buildSuitMeshUpload()` returns `std::array<render::SuitMeshTable, render::k_faction_count> tables` instead of one table. For each suit (light, medium, heavy) and each faction in `Faction` order: when an earlier faction (same suit) has an equal `factionStyle(f).mesh`, copy that faction's `base_mesh[s]` and `armor_mesh[s]` indices; otherwise call `buildSuitMeshes(suit, factionStyle(f).mesh)` and append its base and armour layers as today. The hand, arm set, mannequin and orb meshes and the clearance table are built once per suit (as today) and their indices copied into every faction's table. `tables[i].faction = Faction(i)`. Mesh order within the list stays as today for the first faction (MERC), so a single-faction look is uploaded exactly as before.
  - The member becomes `std::array<render::SuitMeshTable, render::k_faction_count> m_suit_meshes`. A local helper `[[nodiscard]] render::SuitMeshTable const& meshesFor(PlayerState const& state) const` returns `m_suit_meshes[factionIndex(factionOfTeam(state.spawn.team_id))]`; every draw call that passed `m_suit_meshes` passes `meshesFor(<that agent's state>)` (remote agents' `agent.state`, the ego's `s.ego`).
  - `addDebris` receives the whole array (below).
- Debris: `DebrisPiece` gains `Faction faction = Faction::k_merc`; `spawnDebris` sets it to `factionOfTeam(suit.state.spawn.team_id)`. `addDebris` takes `std::span<SuitMeshTable const, k_faction_count> tables` and draws each piece with `tables[factionIndex(piece.faction)]`, otherwise as today. `debris` (deps today `:api`, `:entity_visual_tuning`) gains the dep `:faction_style`, a leaf, so no cycle.
- New scene script `tools/scene_viewer/scenes/faction_a_lineup.sh`: nine agents on `--map flat`, three rows of three (light, medium, heavy left to right, 2.5 m apart; rows 3 m apart front to back: MERC team 0 front, CORE team 1 middle, DEEP team 2 back), all facing `+x`; shots front, side and back at 5 m and front at 50 m, 1280x720, `--suit-model mesh`. Header comment in the style of `deep_plates_b_lineup.sh` (what is correct, what is wrong). After this plan all three rows look alike; later plans reuse the script for their art shots.
- No config key, binding, wire or map format change. No new dependency edge outside the render package.
- Startup cost: unchanged in this plan (one `buildSuitMeshes` per suit, the styles are equal). Later plans that make styles differ pay one extra build per distinct style.

### Public API sketch

```cpp
// src/unbound/render/faction_style.hpp
namespace unbound::render {

/// \brief The faction a suit is drawn as. The values index per-faction arrays (`factionIndex`).
enum class Faction : std::uint8_t { k_merc = 0, k_core = 1, k_deep = 2 };

/// \brief How many `Faction` values there are.
inline constexpr std::size_t k_faction_count = 3;

/// \brief `faction` as an array index: `k_merc` 0, `k_core` 1, `k_deep` 2. Pure.
[[nodiscard]] constexpr std::size_t factionIndex(Faction faction);

/// \brief The faction team `team_id` is drawn as: `k_core` for 1, `k_deep` for 2, `k_merc` for
///   every other value (0 the teamless modes, 3 and 4, the spectator sentinel, any other id).
///   Total. Pure.
[[nodiscard]] constexpr Faction factionOfTeam(std::uint8_t team_id);

/// \brief The helmet a suit mesh draws. `k_compound_optics`: the dome with the chin guard and
///   `2 * eyes_per_side` small optics (today's).
enum class HelmetStyle : std::uint8_t { k_compound_optics };

/// \brief The armour layer a suit mesh draws. `k_scale_plates`: the chevron cascades, hulls,
///   greaves and heavy shells of `armorLayout` (today's).
enum class ArmourStyle : std::uint8_t { k_scale_plates };

/// \brief The pattern on a suit's undersuit. `k_scale_mail`: the shader's scale mail on the
///   parts `scaleMailCovers` names, on suits whose layout has `scale_mail` (today's).
enum class SkinStyle : std::uint8_t { k_scale_mail };

/// \brief The style choices the suit's body meshes (`buildSuitMeshes`) depend on. Two factions
///   with equal `SuitMeshStyle` share their uploaded body meshes.
struct SuitMeshStyle {
    HelmetStyle helmet = HelmetStyle::k_compound_optics;
    ArmourStyle armour = ArmourStyle::k_scale_plates;
    SkinStyle skin = SkinStyle::k_scale_mail;
    friend constexpr bool operator==(SuitMeshStyle const&, SuitMeshStyle const&) = default;
};

/// \brief How the utility arm and the large (heavy-weapon) arm are drawn. `k_jointed`: segments,
///   joint balls and the gripper (today's `addArm` / `addCarrierArms`).
enum class RobotArmStyle : std::uint8_t { k_jointed };

/// \brief How the auxiliary (tube) arms are drawn. `k_striped_tube`: today's `addTubeArms`.
enum class AuxArmStyle : std::uint8_t { k_striped_tube };

/// \brief How the thrusters are drawn. `k_orb`: today's orbs (`addThrusters`).
enum class ThrusterStyle : std::uint8_t { k_orb };

/// \brief Every style choice of one faction.
struct FactionStyle {
    SuitMeshStyle mesh;
    RobotArmStyle arms = RobotArmStyle::k_jointed;
    AuxArmStyle aux_arms = AuxArmStyle::k_striped_tube;
    ThrusterStyle thrusters = ThrusterStyle::k_orb;
    friend constexpr bool operator==(FactionStyle const&, FactionStyle const&) = default;
};

/// \brief `faction`'s style row. Every row is the default `FactionStyle{}` (today's look for
///   every faction). Pure.
[[nodiscard]] constexpr FactionStyle factionStyle(Faction faction);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/suit_mesh.hpp (changed)
/// \brief ... (today's brief) ... in the style `style`.
/// \pre `suit` valid; every field of `style` a declared enumerator.
/// \detail (today's \detail, unchanged) The clauses above describe the style
///   `SuitMeshStyle{}` (`k_compound_optics`, `k_scale_plates`, `k_scale_mail`), the only style
///   there is; for it the result equals the former one-argument build.
[[nodiscard]] std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(
    suit::SuitType suit, SuitMeshStyle const& style);
```

```cpp
// src/unbound/render/entity_effects.hpp (SuitMeshTable gains one field; its \brief gains:)
///   `faction`: the faction whose body meshes `base_mesh` and `armor_mesh` hold (built by
///   `buildSuitMeshes(suit, factionStyle(faction).mesh)`); every other member is the same for
///   every faction.
    Faction faction = Faction::k_merc;

/// \brief (addDebris, changed parameter) ... each piece drawn with
///   `tables[factionIndex(piece.faction)]`, otherwise as before.
void addDebris(unbound::render3d::EntityRenderer& entity_renderer,
               std::span<DebrisPiece const> pieces, std::int64_t pose_ns, SuitModel model,
               std::span<SuitMeshTable const, k_faction_count> tables);
```

```cpp
// src/unbound/render/debris.hpp (DebrisPiece gains one field; spawnDebris \detail gains:)
///   `faction = factionOfTeam(suit.state.spawn.team_id)`.
    Faction faction = Faction::k_merc;
```

### Blast radius

Static count from the BUILD files (`bazel query` could not reach the module registry from the planning session; the orchestrator may re-run `bazel query 'rdeps(//..., T)' | wc -l`):

| Target | Dependents |
|---|---|
| `//src/unbound/render:faction_style` (new) | 0 today; after: `suit_mesh`, `entity_effects`, `debris` and theirs |
| `//src/unbound/render:suit_mesh` | 24 |
| `//src/unbound/render:entity_effects` | 18 |
| `//src/unbound/render:debris` | 29 |
| `//src/unbound/render:backend_3d` | 9 |

No header the whole tree includes is touched. Expected size: 2 new files (`faction_style.hpp`, `faction_style_test.cc`), 1 new scene script, about 12 changed files (`render/BUILD.bazel`, `suit_mesh.hpp/.cpp`, `suit_mesh_test.cc`, three `tests/render_sim/*_test.cc` call sites, `entity_effects.hpp/.cpp`, `debris.hpp/.cpp`, `debris_test.cc` if it builds pieces by hand, `renderer3d_impl.cpp`), one module (render) plus its tests; about 60 coder turns.

## Acceptance criteria

- `factionOfTeam(1) == k_core`, `factionOfTeam(2) == k_deep`, every other `std::uint8_t` maps to `k_merc`.
- `factionStyle(f) == FactionStyle{}` for every faction.
- `buildSuitMeshes(suit, SuitMeshStyle{})` returns, for every suit, exactly the meshes the former one-argument build returned (every existing `suit_mesh_test` and render_sim assertion passes unchanged apart from the added argument).
- The 3D backend uploads the same number of meshes as before (one build per suit), and every faction's table holds the same indices.
- Every suit draw (`addSuitBody`, `addThrusters`, `addArm`, `addCarrierArms`, `addFirstPersonBody`, `addFirstPersonArms`) for an agent receives the table of `factionOfTeam(state.spawn.team_id)`; `addDebris` draws each piece with its own faction's table.
- A spawned debris piece's `faction` is `factionOfTeam` of its suit's team.
- `faction_a_lineup.sh` runs and writes its shots; all nine suits look as before this plan.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `scripts/check_docs_refs.py --check` pass.

## Test contract

- `factionIndex`: each of the three values maps to its position 0, 1, 2; the three are distinct and below `k_faction_count`.
- `factionOfTeam`: classes 1, 2, 0, the placeholder teams 3 and 4, the spectator sentinel (`k_spectator_team`, game/game_mode.hpp, from the test only), 255 and one other out-of-range id. Boundaries: 0, 1, 2, 3.
- `factionStyle`: for every faction equals `FactionStyle{}`; `SuitMeshStyle` and `FactionStyle` equality is member-wise (two defaults equal; changing nothing else makes no difference: there is no second value to change yet, so test only equality of defaults and the `constexpr` use: `static_assert(factionStyle(Faction::k_core) == FactionStyle{})`).
- `buildSuitMeshes(suit, SuitMeshStyle{})`: the existing contract tests, with the argument added. Do not add a test that compares against a stored mesh dump.
- `spawnDebris`: a suit on team 1 yields pieces with `faction == k_core`, team 2 `k_deep`, team 0 `k_merc`; every piece of one suit shares it.
- `addDebris`: no new test (no draw sink, ISSUE 26-10-12-01).
- Smoke: `faction_a_lineup.sh` (the orchestrator's scene-viewer run) produces nine visible suits; the art critic compares the rows (they must look alike in this plan).
- Do not test: the order of meshes in the upload list, `meshesFor` (a private helper), any constant.

## Playtest steps

None: nothing visible changes. The art critic's lineup shot is the check.

## Sequencing

1. Add `faction_style.hpp` with its `cc_library` and `faction_style_test.cc` with its `cc_test` (green on its own).
2. `buildSuitMeshes(suit, style)`: add the parameter (unused body logic), the `:faction_style` dep, update the four test files' call sites to pass `SuitMeshStyle{}`, and the one call in `renderer3d_impl.cpp`.
3. `SuitMeshTable::faction`, `DebrisPiece::faction` (+ `spawnDebris`), `addDebris`'s table span, deps; update `renderer3d_impl.cpp` (per-faction upload with style sharing, `m_suit_meshes` array, `meshesFor`) in the same step, since `addDebris`'s signature change breaks its one caller.
4. `faction_a_lineup.sh`.
5. STATUS "Rendering 3D": one clause that the mesh model draws every agent with its faction's table (`render/faction_style.hpp`: team 1 CORE, team 2 DEEP, every other MERC) is left to the orchestrator (it owns STATUS).

Steps 1 and 4 may run in parallel with anything; steps 2 and 3 touch `suit_mesh` and `entity_effects` and run before every other plan of the series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in (static count); shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
