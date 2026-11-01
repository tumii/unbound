# PLAN-faction-helmet-core: CORE's twin dome eyes and elongated chin

Status: ready
Pair: normal
Backlog source: developer brief of the faction series, quoted in full in `PLAN-faction-style-axis.md`. The part this plan implements:
> Helmet:
> • CORE: two large domes as glowing eyes (is enough for differentiation in this first step, tentacle element can come later -- though an elongated chin would be a good start)
> • DEEP: as current

Concept sources: `docs/background/core.md` "Suit style": "**Helmet.** Two orb-like visor domes and a ring of small tentacle-like sensors around the chin. The only place for ornament: eldritch styling is allowed."; "**Surfaces.** Slick, almost wet and glistening. Hardly a sharp edge. Organic layered forms". `docs/art/core/core_medium_suit_draft.png` (two large bulging dark orbs on the front-sides of a head that tapers down into the chin). `docs/background/suit.md` Systems "Helmet: Faction-specific". No `guidance/` row.
Depends on: `PLAN-faction-style-axis` (merged). Runs before `PLAN-faction-helmet-merc` (that plan extends the leaf this one adds) and before `PLAN-faction-armour-core` (whose heavy chin dome seats on this helmet).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

CORE suits get their own helmet: two large glowing orb eyes set into a smooth head that tapers into an elongated chin, instead of DEEP's compound-eye cluster.
The helmet is the first thing a player reads at range; after this plan a CORE agent is told from a DEEP agent by its head alone. The chin tentacles are a later step.

## Scope

- In:
  - `HelmetStyle::k_twin_domes` and a new render leaf that builds a helmet per style: the shell (team colour) and the glowing optics mesh. `k_compound_optics` returns today's shell and no optics mesh.
  - The CORE shell: today's dome-plus-jaw-guard solid with a lengthened, narrowed chin and two eye sockets; the two glowing domes seated in the sockets.
  - `SuitMeshTable::optics_mesh`, built per distinct style like the body meshes; the mesh model draws it on the head instead of today's optic spheres when the faction's helmet has one; death debris draws it on the head piece.
  - `helmetStyleOutsideMm`, the signed distance of each style's shell, for later plans that seat plates on the helmet.
  - The heavy's chin plates only on the `k_compound_optics` helmet.
  - `factionStyle(Faction::k_core).mesh.helmet = HelmetStyle::k_twin_domes`.
  - A scene script with every faction's head close up.
- Out (non-goals and follow-ups):
  - The ring of chin tentacles (core.md); a later CORE helmet plan.
  - The CORE heavy's chin protection: `PLAN-faction-armour-core` (translucent dome on this chin, seated with `helmetStyleOutsideMm`).
  - Optics colour: the domes keep today's optics rule (`eyeOrbColor(body_color)`, `k_glow_suit_optics`); ISSUE 26-09-28-06 stays open.
  - The `body` and `capsule` models, the 2D renderer, first person (head not drawn there), the gameplay eye orbs (`suitEyeOrbs`, look rig, vision): untouched.
  - Any edit of `//unbound/modelling` (`suitHelmetOptics`, `buildEyeOrbs`, `helmetShellOutsideMm`, `anatomy.hpp`'s doc sentence on the helmet envelope, which keeps describing the `k_compound_optics` helmet).
  - Arm layout or hold changes: the new head stays inside the head clearance the arms already respect (below).

## Current state

- `render/faction_style.hpp` (`PLAN-faction-style-axis`): `Faction`, `factionOfTeam`, `HelmetStyle { k_compound_optics }`, `SuitMeshStyle`, `FactionStyle`, `factionStyle` (every row `FactionStyle{}`).
- `render/anatomy_mesh.hpp`: `buildHelmetShellMesh(suit)`: surface nets (cell `mannequinCellMm` of the grown head) of `helmetShellOutsideMm` (modelling/anatomy.hpp: `smin` of the core head ellipsoid and the core jaw box, each grown by `inflation - plate_thickness`, blend `k_h` = the core jaw's `rounding`), every vertex `k_primary`, in the head bone's rest frame.
- `render/suit_mesh.cpp` `buildSuitMeshes` (around line 1711): `k_head` base `buildHelmetShellMesh(suit)`; armour `chinShell(suit, joint)` when `armorLayout(suit).chin_shell` (heavy): two double-layer plates cast onto `helmetShellOutsideMm`, below the lowest `suitHelmetOptics` centre. The `k_head` clause of `buildSuitMeshes`' `\detail` (suit_mesh.hpp) states `helmetEnvelopeOutsideMm <= 0.5` for the base and its own bound for the chin plates.
- `render/entity_effects.cpp`: `addEyeOrbs` draws `eyeOrbPosesOn(state, pose, seat)` (animation/body_pose.hpp: `suitHelmetOptics` on the posed head bone for `k_mesh`) as `addSphere(center, radius, eyeOrbColor(body_color), glowForAlpha(k_glow_suit_optics, 1))`; `addSuitBody` calls it for `k_mesh` and `k_body`. `suitMeshDraws` puts every part's base and armour on the part's posed bone frame (`posedBodyPartPoses`); `SuitMeshScope::k_first_person_body` skips `k_head` and `k_jaw` (`isHeadPart`); first person draws no optics.
- `EntityRenderer::addRigidMesh` (entity_renderer.hpp): only `k_emissive` vertices glow (`tone_glow`), at `emissive_glow`.
- `render/debris.hpp` / `addDebris`: each piece draws its part's base and armour from its faction's table (`PLAN-faction-style-axis`); today no optics on debris.
- Proportions (unbound/modelling/suit/suit_geometry.hpp, `body_proportions`): `helmet_half` (light 78/98/110, medium 80/100/115, heavy 83/103/120 mm, right/forward/up), `helmet_forward` 10, `jaw_half`, `jaw_bottom_half_right`, `jaw_forward`, `jaw_rounding`, `eye_up`, `chin_up`, `inflation` (20/40/60); `armorLayout(suit).plate_thickness` (6/9/10). `bodyLandmarks(p)` (body.hpp): `head_center = (0, helmet_forward, inflation + stature - helmet_half.up)`, `head_reach = max(helmet_half) + inflation`.
- Head clearance the arms respect: `animation/arm_layout.hpp` clause (c): idle arm segments 1 and 2 keep `head_reach + r + k_arm_head_margin_mm` from the posed head centre; (d) no segment above `head_center.up + head_reach` at pitch 0. Stow solids: `armLayoutStows(suit)` (animation/arm_layout.hpp), `weaponBoxOutsideMm` (animation/thruster_layout_check.hpp), `k_stow_gap` (5 mm, suit_geometry.hpp).
- `tools/scene_viewer/scenes/anatomy_b_heads.sh`: today's helmet close-up (1.5 m, front and side, per suit, `--suit-model mesh`).

## Design

### Files

- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- New `src/unbound/render/helmet_style_mesh.hpp` / `.cpp`, target `//src/unbound/render:helmet_style_mesh` (namespace `unbound::render3d`). Deps: `:faction_style`, `:anatomy_mesh`, `:entity_vertex`, `:loft_mesh`, `:mannequin_mesh` (`mannequinCellMm`), `:surface_nets`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/modelling:anatomy`, `//unbound/modelling:body_solid`, `//unbound/modelling:frame_offset`, `//unbound/modelling:suit`. Not `:suit_mesh` (it depends on this leaf). New `helmet_style_mesh_test.cc`; its clearance assertions add the test-only deps `//src/unbound/animation:arm_layout` (`armLayoutStows`) and `//src/unbound/animation:thruster_layout_check` (`weaponBoxOutsideMm`) (render already depends on animation, MAP.md).
- `faction_style.hpp`: `HelmetStyle` gains `k_twin_domes`; `factionStyle(k_core).mesh.helmet` set to it (last step).
- `suit_mesh.hpp/.cpp`: `k_head` base from `buildHelmetStyleMeshes(suit, style.helmet).shell`; `chinShell` only for `k_compound_optics`; `k_head` clause rewritten per style; dep `:helmet_style_mesh`.
- `entity_effects.hpp/.cpp`: `SuitMeshTable::optics_mesh`; new `helmetOpticsDraw`; `addSuitBody` and `addDebris` use it; dep `:helmet_style_mesh` is not needed (the table only holds indices).
- `renderer3d_impl.cpp` `buildSuitMeshUpload`: per distinct `SuitMeshStyle`, upload `buildHelmetStyleMeshes(suit, style.helmet).optics` when non-empty and set `optics_mesh[s]` (shared between factions with equal styles exactly as `base_mesh`). The shell is already in `base_mesh` through `buildSuitMeshes`; build the helmet once per style (pass the built shell in or call the builder twice; the second call is a deterministic duplicate costing one surface-nets pass, accepted).
- New `tools/scene_viewer/scenes/faction_b_heads.sh`.

### The CORE shell (`k_twin_domes`)

All in the body frame `(right, forward, up)`, mm, then meshed in the head bone's rest frame like `buildHelmetShellMesh`. With `p = suitGeometry(suit).body_proportions`, `g = p.inflation - armorLayout(suit).plate_thickness` (the shell growth of today's helmet):

- Head `E`: the core head ellipsoid grown by `g` (as today).
- Chin `J'`: the core jaw box (`k_rounded_box`, taper `jaw_bottom_half_right`) with its top face kept and its bottom face lowered by `k_core_chin_drop_share * jaw_half.up` (`half_extents.up` grown by half that, centre lowered by half that), its bottom half width `k_core_chin_taper_share * jaw_bottom_half_right`, then grown by `g`. Constants: `k_core_chin_drop_share = 0.6`, `k_core_chin_taper_share = 0.6` (engineering: a chin about a quarter of the head's height longer, narrowing to a rounded point; tuned in playtest P-REN). If the rest-clearance test (below) fails for a suit, lower `k_core_chin_drop_share` in steps of 0.1 until it holds for every suit, and record the value in the constant's `\brief`.
- Blend: `B = smin(E, J', k_b)`, `k_b = 2 * jaw_rounding` (engineering: twice today's blend, so the chin flows out of the dome with no crease: "hardly a sharp edge").
- Domes: for side `σ = ±1`, cast from `(σ k_core_dome_right_share * helmet_half.right, head_center.forward + 1000, eye_up)` along `-forward` onto `B` (`surfaceHit(outside, origin, direction, max_mm)` with `max_mm = 2000`; step 1 moves that overload out of `suit_mesh` into the new leaf `render/surface_hit.hpp`, so this leaf calls it instead of copying it); hit point `h`, normal `n`. Dome radius `R = k_core_dome_radius_share * helmet_half.right`; centre `c_σ = h - (R - k_core_dome_proud_share * R) n`. Constants: `k_core_dome_right_share = 0.5`, `k_core_dome_radius_share = 0.36` (28 to 30 mm, about three times today's 10 mm optic: "large domes"), `k_core_dome_proud_share = 0.5` (the dome stands half its radius out of the shell), all engineering, tuned in playtest.
- Sockets: `shell(q) = max(B(q), k_core_socket_gap_mm + R - min_σ |q - c_σ|)`: each dome's ball grown by `k_core_socket_gap_mm = 3` (engineering: a dark ring one cell wide around each eye) is carved out of `B`.
- `helmetStyleOutsideMm(suit, k_twin_domes, ·) = shell`. It is a lower bound of the distance (max of a smooth-min of lower bounds and a sphere's exact distance), as `surfaceHit` needs.
- Mesh: surface nets of `shell` over the bounds of `E` and `J'` (the lowered box) grown by two cells, cell `mannequinCellMm` of `E`, tone `k_primary`; in the head bone's rest frame.

### The CORE optics mesh

Two smooth sphere lofts (`buildLoft`, `k_dome_rings = 12` rings of `k_dome_segments = 24` points, end rings 5 degrees from the poles: the joint spheres' resolution, `k_suit_sphere_rings` and `k_loft_segments` of suit_mesh.hpp, restated as leaf constants because `suit_mesh` depends on this leaf), radius `R`, centres `c_+` and `c_-`, every vertex `k_emissive`, in the head bone's rest frame. Drawn with all four palette entries `eyeOrbColor(body_color)` and `emissive_glow = glowForAlpha(k_glow_suit_optics, 1)`: the same colour and glow as today's optic spheres.

### Clearance (why no arm or hold table changes)

Every CORE helmet vertex (shell and optics) lies, at rest in the body frame, within `head_reach` of `head_center` (the sphere the arm layout keeps its idle segments out of) and at least `k_stow_gap - 1 mm` from every stow solid of `armLayoutStows(suit)`; every shell vertex lies outside the drawn `k_chest` and `k_yoke` parts of `suitBody(suit)` (`bodyPartOutsideMm > 0`). With the shares above the domes' outermost points lie about 126 / 145 / 167 mm from the head centre (light / medium / heavy) against `head_reach` 130 / 155 / 180. Posed (head pitch, held guns near the cheek) the clearance is measured by the art critic's shots, not promised. The `k_compound_optics` helmet keeps today's `helmetEnvelopeOutsideMm` bound.

### Draws

- `SuitMeshTable::optics_mesh[s]`: the uploaded optics mesh of suit `s` in this table's faction style, empty when the style has none (`k_compound_optics`).
- `helmetOpticsDraw(state, presentation, aim, now, motion, meshes)`: nothing when `optics_mesh[s]` is empty; otherwise one `SuitMeshDraw` of that mesh on the posed `k_head` part's bone frame (the same frame `suitMeshDraws` uses for the head base), `skin`/`mail_pattern` off.
- `addSuitBody`, `k_mesh`: after the suit mesh draws, when `helmetOpticsDraw` has a value draw it with `addRigidMesh(..., {o, o, o, o}, glowForAlpha(k_glow_suit_optics, 1))`, `o = eyeOrbColor(body_color)`, and do not call `addEyeOrbs`; otherwise `addEyeOrbs` as today. `k_body` unchanged.
- `addDebris`, `k_mesh`: a piece whose part is the `k_head` of `suitBody(piece.suit_type)` also draws its table's `optics_mesh[s]`, when present, on the piece's frame with the piece's own palette and glow (so the sockets are never empty; the domes take the palette's emissive entry there).
- First person: unchanged (no head, no optics).

### Numbers

All new constants live in `helmet_style_mesh.hpp` with `\brief` and the source "engineering (tuned in playtest)": `k_core_chin_drop_share`, `k_core_chin_taper_share`, `k_core_dome_right_share`, `k_core_dome_radius_share`, `k_core_dome_proud_share`, `k_core_socket_gap_mm`. The blend `2 * jaw_rounding` and the cast distance 1000 mm are stated in the `\detail`.

### Public API sketch

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief The helmet a suit mesh draws. `k_compound_optics`: the dome with the chin guard and
///   `2 * eyes_per_side` small optics (DEEP). `k_twin_domes`: a smooth head tapering into an
///   elongated chin, with two large glowing dome eyes in sockets (CORE).
enum class HelmetStyle : std::uint8_t { k_compound_optics, k_twin_domes };
```

```cpp
// src/unbound/render/helmet_style_mesh.hpp (new)
namespace unbound::render3d {

/// \brief How much longer (share of the core jaw's `half_extents.up`, applied as a lowered
///   bottom face) the `k_twin_domes` chin is than the core jaw. Engineering, tuned in playtest.
inline constexpr double k_core_chin_drop_share = 0.6;
/// \brief The `k_twin_domes` chin's bottom half width as a share of `jaw_bottom_half_right`.
inline constexpr double k_core_chin_taper_share = 0.6;
/// \brief Where a `k_twin_domes` dome is cast from: `right = ±share * helmet_half.right`.
inline constexpr double k_core_dome_right_share = 0.5;
/// \brief A `k_twin_domes` dome's radius as a share of `helmet_half.right`.
inline constexpr double k_core_dome_radius_share = 0.36;
/// \brief How far a dome stands out of the unsocketed shell, as a share of its radius.
inline constexpr double k_core_dome_proud_share = 0.5;
/// \brief The gap (mm) between a dome and its socket.
inline constexpr double k_core_socket_gap_mm = 3.0;
/// \brief Rings pole to pole and points per ring of a dome's sphere loft (the suit meshes' joint
///   sphere resolution).
inline constexpr int k_dome_rings = 12;
inline constexpr int k_dome_segments = 24;

/// \brief One helmet: `shell` the team-colour head mesh (the `k_head` part's base), `optics`
///   the glowing parts drawn in the optics colour, empty when the style draws today's optic
///   spheres instead. Both in the head bone's rest frame (local `(x, y, z) = (right, up,
///   forward)` minus `suitSkeleton(suit).joint[k_head]`), mm.
struct HelmetMeshes {
    EntityMeshData shell;
    EntityMeshData optics;
};

/// \brief One glowing dome of the `k_twin_domes` helmet: centre (body frame `(right, forward,
///   up)`, mm) and radius (mm).
struct HelmetDome {
    std::array<double, 3> center{};
    double radius = 0.0;
};

/// \brief The two domes of `suit`'s `k_twin_domes` helmet, the right one (`right > 0`) first.
/// \pre `suit` valid.
/// \detail With `B` the blended head-and-chin solid (Design), each dome is cast from
///   `(σ k_core_dome_right_share helmet_half.right, head_center.forward + 1000, eye_up)` along
///   `-forward` onto `B` (`surfaceHit(outside, origin, direction, 2000)`, render/surface_hit.hpp: steps of `0.9 B`, hit
///   at `B <= 0.01`, normal the unit central-difference gradient with half step 0.5 mm), radius `R =
///   k_core_dome_radius_share helmet_half.right`, centre the hit point moved `R (1 -
///   k_core_dome_proud_share)` against the hit normal. The left dome is the right one mirrored in
///   `right` (built from the right one, so both share `forward` and `up` exactly). The two balls
///   are disjoint (centre distance > `2 R` on every shipped suit). Pure, deterministic.
[[nodiscard]] std::array<HelmetDome, 2> coreHelmetDomes(suit::SuitType suit);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the shell of `suit`'s
///   helmet in `style`; negative inside; never above the Euclidean distance to the shell (usable
///   by `surfaceHit`).
/// \pre `suit` valid; `style` a declared enumerator.
/// \detail `k_compound_optics`: `helmetShellOutsideMm(suit, ·)` (modelling/anatomy.hpp).
///   `k_twin_domes`: `max(B, k_core_socket_gap_mm + R - min over the two domes of |q - c|)` with
///   `B = smin(E, J', 2 jaw_rounding)`: `E` the core head ellipsoid and `J'` the core jaw box with
///   its bottom face lowered by `k_core_chin_drop_share jaw_half.up` and its bottom half width
///   `k_core_chin_taper_share jaw_bottom_half_right`, both grown by `inflation -
///   plate_thickness`. Consequences for `k_twin_domes`: every point of the core head lies inside
///   unless it lies within a socket (`|q - c| < R + k_core_socket_gap_mm`); the chin reaches below
///   the `k_compound_optics` shell's lowest point. Pure.
[[nodiscard]] double helmetStyleOutsideMm(suit::SuitType suit, HelmetStyle style, double right,
                                          double forward, double up);

/// \brief The helmet of `suit` in `style`.
/// \pre `suit` valid; `style` a declared enumerator.
/// \detail `k_compound_optics`: `shell = buildHelmetShellMesh(suit)` (identical vertices and
///   indices), `optics` empty. `k_twin_domes`: `shell` the surface nets of
///   `helmetStyleOutsideMm(suit, k_twin_domes, ·)` over the bounds of the grown head ellipsoid
///   and the grown lowered jaw box, grown by two cells, cell `mannequinCellMm` of the grown head;
///   every vertex `k_primary`; closed; every vertex within one cell of the shell's zero set.
///   `optics`: for each dome of `coreHelmetDomes(suit)` (right first) a smooth `buildLoft` sphere
///   of `k_dome_rings` rings of `k_dome_segments` points (end rings 5 degrees from the
///   poles) of the dome's radius about its centre; every vertex `k_emissive`; every vertex on its
///   sphere (1e-3 mm). Both meshes: counter-clockwise seen from outside, unit normals,
///   mirror-symmetric in `x` (right) within one cell for the shell, exactly for the optics.
///   Clearance (body frame, at rest): every vertex of both meshes within `head_reach` of
///   `head_center` (`bodyLandmarks`); at least `k_stow_gap - 1 mm` from every stow solid of
///   `armLayoutStows(suit)` (`weaponBoxOutsideMm`); every shell vertex outside the drawn `k_chest`
///   and `k_yoke` parts of `suitBody(suit)`. Deterministic.
[[nodiscard]] HelmetMeshes buildHelmetStyleMeshes(suit::SuitType suit, HelmetStyle style);

}  // namespace unbound::render3d
```

```cpp
// src/unbound/render/suit_mesh.hpp (the k_head clause of buildSuitMeshes' \detail, rewritten)
///   - `k_head`: base `buildHelmetStyleMeshes(suit, style.helmet).shell` (render/
///     helmet_style_mesh.hpp), every vertex `k_primary`. With `k_compound_optics`:
///     `helmetEnvelopeOutsideMm <= 0.5` (anatomy.hpp) and, with `A.chin_shell`, the two chin
///     plates (today's clause, unchanged). With any other helmet style: armour empty (the chin
///     plates belong to the compound-optics helmet; a faction's own armour plan seats its chin
///     armour with `helmetStyleOutsideMm`) and the base obeys `buildHelmetStyleMeshes`' clearance
///     clause instead of the envelope. No `k_head` vertex is `k_secondary`.
```

```cpp
// src/unbound/render/entity_effects.hpp (SuitMeshTable gains one member; its \brief gains:)
///   `optics_mesh[s]`: the glowing helmet parts of suit `s` in this table's faction style
///   (`buildHelmetStyleMeshes(suit, factionStyle(faction).mesh.helmet).optics`), empty when that
///   style has none (then the optics are today's spheres, `eyeOrbPosesOn`).
    std::array<std::optional<std::size_t>, k_suits> optics_mesh{};

/// \brief The helmet optics draw of `state`: nothing when
///   `meshes.optics_mesh[state.spawn.suit_type]` is empty; otherwise that mesh on the posed
///   `k_head` part's bone frame of `posedBodyPartPoses(state, aim, now, motion, presentation)`
///   (`frame_origin`, `frame_right`, `frame_up`, `frame_forward`; the same frame `suitMeshDraws`
///   gives the head's base draw), `mail_pattern` false. Pure.
/// \pre as `posedBodyPartPoses`.
[[nodiscard]] std::optional<SuitMeshDraw> helmetOpticsDraw(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes);

/// addSuitBody \detail, k_mesh, changed sentence: "then, when `helmetOpticsDraw(...)` has a
///   value, one `addRigidMesh` of it with all four palette entries `eyeOrbColor(body_color)` and
///   glow `glowForAlpha(k_glow_suit_optics, 1)`, and no optic spheres; otherwise the optic
///   spheres of `eyeOrbPosesOn(..., k_mesh)` as before". `k_body` unchanged.
/// addDebris \detail gains: "a `k_mesh` piece whose part is `k_head` also draws its table's
///   `optics_mesh[piece.suit_type]`, when present, on the piece's frame with the piece's palette
///   and glow".
```

(If `PLAN-faction-skins` has already replaced `SuitMeshDraw::mail_pattern` by a skin field when this plan lands, set that field to "no pattern" instead.)

### Blast radius

Static count from the BUILD files (`python3 rdeps.py`; `bazel query` could not reach the registry from the planning session):

| Target | Dependents |
|---|---|
| `//src/unbound/render:helmet_style_mesh` (new) | 0 today; after: `suit_mesh` and its 24 |
| `//src/unbound/render:faction_style` (enum gains a value) | `suit_mesh`, `entity_effects`, `debris` and theirs (about 60) |
| `//src/unbound/render:suit_mesh` | 24 |
| `//src/unbound/render:entity_effects` | 18 |
| `//src/unbound/render:backend_3d` | 9 |

Nothing in `//unbound/modelling` or `//src/unbound/animation` changes. Expected size: 3 new files (`helmet_style_mesh.hpp/.cpp/_test.cc`) plus the scene script; about 8 changed (`render/BUILD.bazel`, `faction_style.hpp`, `suit_mesh.hpp/.cpp`, `suit_mesh_test.cc` (k_head clause per style), `entity_effects.hpp/.cpp`, `entity_effects_test.cc`, `renderer3d_impl.cpp`); one module; about 90 coder turns.

## Acceptance criteria

- `buildHelmetStyleMeshes(suit, k_compound_optics)` equals today's `buildHelmetShellMesh(suit)` with no optics, for every suit; every DEEP agent looks exactly as before.
- For every suit, the `k_twin_domes` shell is closed, `k_primary` only, mirror-symmetric, and its chin reaches lower than the `k_compound_optics` shell's lowest vertex; its two domes are disjoint, at one height, each standing out of the shell around it.
- Every `k_twin_domes` vertex meets the clearance clause (head-reach sphere, stow solids, chest and yoke) on every suit.
- `buildSuitMeshes(suit, style)` draws the chin plates only with `k_compound_optics`.
- `factionStyle(k_core).mesh.helmet == k_twin_domes`; MERC and DEEP rows unchanged.
- In the mesh model a CORE agent's head shows the two glowing domes in the optics colour and no small optic spheres; MERC and DEEP heads show today's optic spheres; the `body` model is unchanged for every faction.
- A CORE agent's death debris head carries its domes.
- `faction_b_heads.sh` runs; the art critic sees two large glowing orb eyes in a smooth head with a longer, narrower chin on all three CORE classes, front and side, the optics colour readable at 5 m (`faction_a_lineup.sh`), no gaps between dome and socket wider than the dark ring, no dome clipping a held gun.
- Merge gate: `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `scripts/check_docs_refs.py --check`.

## Test contract

- `coreHelmetDomes(suit)`, every suit: right dome `right > 0`, left the exact mirror; equal radii, radius greater than twice `k_eye_orb_radius` (larger than today's optics); centre distance greater than twice the radius; both centres at the same `up`; each centre inside the blended solid (`helmetStyleOutsideMm` of the unsocketed solid is not public: assert instead that the dome's frontmost point lies outside the `k_twin_domes` shell and its centre lies at least half a radius behind that point along `forward`).
- `helmetStyleOutsideMm`: `k_compound_optics` equals `helmetShellOutsideMm` at sample points (inside the head, far outside, on the chin); `k_twin_domes`: negative at the core head centre, positive at each dome centre (inside a socket), positive far outside; a point just below today's chin (`helmetShellOutsideMm > 0` there) at the centre line is inside the CORE shell (the longer chin); Lipschitz check: over sample pairs `|f(a) - f(b)| <= |a - b| + 1e-6` (a lower bound of the distance).
- `buildHelmetStyleMeshes`: `k_compound_optics` shell equal to `buildHelmetShellMesh` vertex for vertex, optics empty; `k_twin_domes` per suit: shell non-empty, closed (every edge two triangles), every vertex `k_primary`, positive volume, within one cell of the zero set, mirror-symmetric within one cell, its lowest vertex below the `k_compound_optics` shell's lowest vertex; optics: two connected spheres, every vertex `k_emissive`, on its dome's sphere; clearance clause (head-reach sphere, stow solids, chest and yoke) for every vertex of both meshes.
- `buildSuitMeshes`: with `SuitMeshStyle{.helmet = k_twin_domes}` the heavy's `k_head` armour is empty and its base equals `buildHelmetStyleMeshes(heavy, k_twin_domes).shell`; with the default style every existing assertion holds.
- `helmetOpticsDraw`: a table without `optics_mesh` gives nothing; with an optics index set for the agent's suit it gives one draw of that index whose frame equals the head base draw's frame in `suitMeshDraws` (same origin and axes) for a standing and a pitched-head state.
- Smoke: `faction_b_heads.sh` and `faction_a_lineup.sh` through the scene viewer (orchestrator, art critic).
- Do not test: the constants' values, the exact dome radius or chin length, vertex counts of the surface nets, glow levels.

## Playtest steps

- P-REN (new): Host a local match with bots on both teams (`./play --host`, default settings), stand 5 m and 30 m from a CORE bot in third person. Correct: two large glowing eyes in the player colour on a smooth dark head with a longer chin, readable as "CORE" at 30 m; the eyes stay seated when the bot looks up and down. Wrong: eyes floating off the head or buried, a dark gap ring wider than a finger, the chin poking into the chest when the bot looks down. Over-corrected: eyes so large they read as goggles covering the face, or the chin as a beak.
- P-REN (new): Same match, a CORE bot holding a two-handed gun at aim, seen from the side at 3 m. Correct: no gun passes through a dome. Wrong: the gun stock or barrel inside an eye.

## Sequencing

1. Move the `std::function` overload of `surfaceHit` and `SurfaceHit` from `suit_mesh.hpp/.cpp` into a new leaf `render/surface_hit.hpp/.cpp` (`//src/unbound/render:surface_hit`, no deps but the standard library; contract and Doxygen moved verbatim); `suit_mesh.hpp` includes it and keeps the parts overload; `suit_mesh` gains the dep `:surface_hit` (edge `render:suit_mesh -> render:surface_hit` in `scripts/dependency_rules.txt`). No behaviour change; `suit_mesh_test` stays green unchanged.
2. `faction_style.hpp`: add `k_twin_domes` (row values unchanged). Add `helmet_style_mesh` (library with the dep `:surface_hit`, test, BUILD) with `HelmetMeshes`, `HelmetDome`, `coreHelmetDomes`, `helmetStyleOutsideMm`, `buildHelmetStyleMeshes` and the constants. Green on its own (nothing uses it yet; P1's exhaustive switches over `HelmetStyle`, if any, gain the case here).
3. `buildSuitMeshes`: `k_head` base from `buildHelmetStyleMeshes(suit, style.helmet).shell`, `chinShell` only for `k_compound_optics`, the `k_head` clause rewritten; `suit_mesh_test` cases for the CORE style.
4. `SuitMeshTable::optics_mesh`, `helmetOpticsDraw`, `addSuitBody` and `addDebris` changes, the upload in `renderer3d_impl.cpp`; `entity_effects_test` for `helmetOpticsDraw`.
5. `factionStyle(Faction::k_core).mesh.helmet = HelmetStyle::k_twin_domes`; `faction_b_heads.sh` (per faction team 0, 1, 2 via `--ego-team`, per suit, front and side at 1.5 m like `anatomy_b_heads.sh`, plus one side shot per suit with a two-handed gun at aim, using the gun arguments of `hands_b_two_handed_front.sh`; header comment with correct and wrong as in `anatomy_b_heads.sh`).
6. STATUS "Rendering 3D" (orchestrator): the mesh model's helmet per faction (CORE twin domes, DEEP compound optics).

Not parallel with `PLAN-faction-helmet-merc` (same new file), `PLAN-faction-skins`, `PLAN-faction-armour-*` (all edit `suit_mesh.cpp`). May run in parallel with `PLAN-faction-arms-*` and `PLAN-faction-thrusters` except for step 3's `entity_effects.cpp` and `renderer3d_impl.cpp` edits, which they also touch: merge in series order.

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
