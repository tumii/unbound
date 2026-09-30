# PLAN-deep-plates: the Deep's scale armour, helmet and spine pack on the suit meshes

Status: ready (start only after PLAN-limb-hinge-roll and PLAN-suit-shading are merged; without the suit lighting overlapping plates differ by a few percent in brightness and the pictures cannot be judged)
High pair: no (the code is additive generators; the risk is in the look, which the art critic and the developer judge over several rounds)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "We'd start with the deep armors (mechanical look) and would basically do all in one. The idea is that the light version is basically just the undersuit (with a bit less bulky person in), the medium version adds the scale plate (it is not perfect in the art work, but the direction is okay) and the heavy version adds the additional ring of tank armor plates together with scaling due to a very large and bulky pilot and larger equipment (backpack etc. are all larger)."
- "the plates themself may be dull in the beginning and we can glow them up once they are where they should be."
- "we shall add the meshes, for L/M in the first run, then extend to H."
- Plate style, asked and answered 2026-09-30: "Faceted plates, smooth undersuit".
- `docs/art/deep/deep_medium_suit_draft_critique.md`: "Armor plates could be more overlapping overall (chest is good, chins are not)" and "thrusters are mainly BUILT-IN, external nozzles are not 30cm long".
- 2026-09-30, on thrusters and on what may move: "the current places (esp. of the shoulder thrusters) are not final. it may make sens to have them actually closer to the artwork, so they can also fire forward for braking etc., even then, just the round balls would look very alien to the rest of the suit. It all has to fit together in the end, that is the most important part, the exact positioning of each part is not yet final and nothing MUST be kept exaclty where it is remodelling the bodies, current positions and sizes (e.g. of backpacks etc.) were engineering choices for a) the bulky body approximation and b) the weapon bounding boxes -> they will also get slicker at some point and thus the clearances will be easier to keep, aux arms can get thinner too, etc. etc."
Concept sources: `docs/art/deep-core-armor-design-language.md` section 1, classes table, Light: "Skin-tight suit with plates only at thrusters (lower legs, forearms, shoulders) and a breastplate that anchors the backpack."; section 1 "Backpack: Deeply integrated ridge along the upper spine. It is not a separate rectangular pack."; section 3.3 "Scale-mail: overlapping, staggered, angular plates ... Chest: a cascade of downward-pointing chevron plates running from sternum to abdomen. This is the key recognition feature. Limbs: elongated hexagonal plates overlapping along the thighs and shins, with layered segments on the forearms and upper arms. Joints: clearly articulated. The dark undersuit shows at elbows, knees, hips, and waist."; section 3.4 "A faceted, angular dome ... A cluster of about 6–8 small round yellow optics ... A grille-like lower face, and a neck protected by layered segments."; section 3.6 "Base: the complete Medium suit with every scale plate kept."; section 3.7 "Undersuit dominant, with scale plates only at the thruster locations and on the breastplate."; section 4 "Plate thickness: give real thickness to both scale plates and shell plates."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The three suits wear the Deep's armour on their undersuit meshes: the light a breastplate, shoulder caps and plates on forearms and shins; the medium and the heavy the full scale mail with the chevron chest, hexagonal limb plates, a faceted helmet with its cluster of optics, layered neck rings and a spine-ridge pack.
This is the step that takes the figure from "a smooth dark body" to the silhouette and plate language of the concept art, and it makes the mesh model the default.
The heavy gets the medium's kit here; its bolted-on outer shell is the next plan.

## Scope

- In:
  - `unbound/modelling/suit/armor.hpp`: the armour layout per suit as integer data.
  - `render/suit_mesh.*`: faceted loft, plate band, chevron and nozzle builders; `buildSuitMeshes` adds the layout's armour to each part's mesh and insets the undersuit under it.
  - Built-in thrusters: every thruster of `suitThrusters` gets a housing with a recessed nozzle in the mesh of the part it sits on (the pack for the back row and the shoulder thrusters, the shin for the boot thrusters); in the mesh model `addThrusters` no longer draws a ball for the thruster's body.
  - The default `suit_model` becomes `mesh` (`GameConfig`, `configs/default.graphics.cfg`, the scene viewer's default).
- Out (non-goals and follow-ups):
  - The heavy's outer shell, its asymmetric dorsal layout and hazard stripes: the next plan.
  - Moving thrusters to new places (shoulder-level pods nearer the artwork that can also fire forward) and pods that swivel: a decision for an art round or its own plan; the housings here follow wherever `suitThrusters` puts a thruster.
  - Gauntlets and finger armour, weapon meshes, robotic-arm meshes.
  - The Core faction, female variants, per-player customisation.
  - The colour model (team-fixed main tones, player emissive): its own plan; this one only assigns tones.
  - Lighting, textures, weathering, decals.
  - No change to proportions, bones, poses, the simulation or the 2D backend.

## Current state

- `render/suit_mesh.hpp` (PLAN-suit-mesh-pipeline): `buildLoft`, `buildFacetedSolid`, `buildSuitMeshes(suit)` (one mesh per `suitBody` part in its bone's rest frame; every vertex inside the part's primitive; undersuit lofts, a faceted pack and visor), `k_suit_mesh_vertex_max` (400).
- `render/entity_vertex.hpp`: `MeshTone`, `EntityVertex`, `EntityMeshData`.
- Limb bones roll with the elbow and knee hinge (PLAN-limb-hinge-roll): in a limb bone's frame, local `right` is the hinge axis and stays on the limb's side.
- `unbound/modelling/suit/`: `BodyPart`, `suitBody`, `bodyPartBones`, `suitSkeleton`, `BodyProportions`, `suit::describe(t).capacity`.
- Thrusters are not body parts. `render::addThrusters` (`render/entity_effects.*`) draws, for every entry of `suitThrusters(suit)` (centre and radius in the body frame; the back row on the pack's bottom face, the shoulder columns on its side faces, the boots on the back of the shins): a darkened sphere as the thruster's body, a glowing outlet sphere in the effect colour, and cone flames while jetting. It does so in every suit model. Thruster positions are presentation data; the simulation does not read them.
- `config/game_config.hpp` `suit_model = "body"`; `configs/default.graphics.cfg` `suit_model = body`; `SceneScript::suit_model` default `k_body`.
- `docs/art/deep/deep_medium_suit_draft.png` and its critique are the visual reference.

## Design

### Principle

Everything still lies inside each part's primitive solid, so no pose, reach or clearance promise moves. Where a part carries armour, its undersuit is drawn thinner and the armour fills the space up to the primitive's surface.

### What is fixed and what is not

The developer's priority is that the suit fits together as one design; no current position or size has to survive (see his words above). The pack's size, the thruster places, the carrier arms' thickness and the weapon envelopes were engineering choices for the box body and will change.

This plan therefore does two things:
- It builds everything from the data in `//unbound/modelling` (`suitBody`, `suitThrusters`, `armorLayout`) and hard-codes no position in a generator, so moving or resizing something later is a data change that the meshes follow.
- It keeps that data as it is in its own first pass, so the first pictures show the armour and nothing else changes at the same time.

An art round after the first pictures may change modelling data (a thruster's place, the pack's proportions, a limb radius) when the design needs it. The procedure is the one PLAN-human-proportions set: change the input, re-solve every input that a documented rule derives from it (carrier lengths, idle tilt, the large-arm firing offset, the steep-aim standoff, the crouch drop), and keep every relation test passing unedited. A change that cannot keep them is reported, not forced.

### Thrusters

For every entry `T` of `suitThrusters(suit)` the mesh of the part it sits on gains a nozzle: a faceted housing ring of radius `T.radius` around `T.center` with a recessed floor, the ring in the primary tone and the floor in the secondary tone, its axis pointing out of the part's surface there (down for the back row, the pack side face's outward normal for the shoulder thrusters, back for the boots), sunk into the part so nothing protrudes past the part's primitive.
The shoulder nozzles therefore open sideways in this first pass. The artwork's canon (compact pods facing back and down, able to fire forward for braking) cannot be had on the pack's side face inside the pack; it needs the thrusters moved, which the developer has opened (see "What is fixed and what is not") and which is listed as the first art-round decision.
- Back row and shoulder thrusters: part of the `k_backpack` mesh, set into the side lobes of the spine ridge.
- Boot thrusters (medium, heavy): part of each `k_shin` mesh, set into the rear of its plate band; the band leaves that place free.

`addThrusters` gains the suit model. In `k_mesh` it draws no body sphere; it draws the glowing outlet as a flat disc (a short cylinder) on the nozzle's floor instead of a sphere, and the flames and the backfire as before. In `k_body` and `k_capsule` it draws exactly what it draws today.

### Layout data (modelling, integer)

`armorLayout(suit)`:

| Field | Light | Medium | Heavy | Meaning |
|---|---|---|---|---|
| `upper_arm` rows x plates, arc % | none | 2 x 8, 100 | 2 x 8, 100 | plate band on each upper arm |
| `forearm` | 2 x 5, 60 | 3 x 8, 100 | 3 x 8, 100 | on each forearm |
| `thigh` | none | 3 x 8, 100 | 3 x 8, 100 | on each thigh |
| `shin` | 2 x 5, 60 | 3 x 8, 100 | 3 x 8, 100 | on each shin |
| `limb_overlap_percent` | 40 | 40 | 40 | how far a row laps over the next |
| `chest_chevrons` | 2 | 4 | 4 | chevron plates on the chest |
| `abdomen_chevrons` | 0 | 3 | 3 | on the abdomen |
| `chevron_overlap_percent` | 30 | 30 | 30 | |
| `plate_thickness` | 6 mm | 9 mm | 10 mm | every plate |
| `shoulder_caps` | yes | yes | yes | a faceted cap over each shoulder joint |
| `neck_rings` | 0 | 3 | 3 | layered rings on the neck |
| `helmet_facets` | 8 | 8 | 8 | sides of the faceted helmet dome |
| `helmet_optics` | 6 | 8 | 8 | optics in the cluster |
| `boots` | no | yes | yes | a faceted boot shell |

Sources: the class table and sections 3.3, 3.4, 3.7 of the design language (where plates go per class, 6 to 8 optics); the critique (more overlap on the shins, hence 40 % on limbs against 30 % on the chest the developer called good); plate counts and thicknesses are engineering first values, thin enough that the undersuit under them keeps at least two thirds of the limb's radius.

### Builders

- `buildFacetedLoft(rings, segments)`: as `buildLoft` with flat, unshared normals (the helmet dome, the neck rings, the shoulder caps, the pack ridge, the boot).
- `buildPlateBand(band)`: rows of elongated hexagonal plates around a limb segment, staggered from row to row, each row lapping over the next toward the far end, each plate a closed prism of the layout's thickness with its upper edge tucked under the row above.
- `buildChevron(chevron)`: one downward-pointing chevron as two mirrored wings on the front of a torso part, swept back toward the sides to follow the torso's ellipse, upper edge tucked in.
- `appendMesh(into, mesh)`: concatenation with index offset.

### Per part

| Part | Armour (primary tone unless stated) | Undersuit under it |
|---|---|---|
| `k_head` | faceted dome inscribed in the head sphere (`helmet_facets` sides); three horizontal grille slats on the lower front (undersuit tone) | replaced by the dome |
| `k_visor` | `helmet_optics` small hexagonal prisms in two rows inside the visor box (secondary tone) | none |
| `k_neck` | `neck_rings` faceted rings stacked along the neck | loft inset by the ring thickness |
| `k_chest` | `chest_chevrons` chevrons down the front; one emissive slit (a thin strip, emissive tone) under the lowest chevron on each side | loft inset by twice the plate thickness on its front half |
| `k_abdomen` | `abdomen_chevrons` chevrons continuing the cascade | likewise; none on the light |
| `k_backpack` | a faceted spine ridge (a tall central ridge, full height, and a lobe on each side) inscribed in the tapered pack box; one nozzle per back-row and shoulder thruster set into the lobes; one emissive slit per side | none (equipment) |
| `k_shoulder_joint` | a faceted half dome over the upper half of the joint sphere when `shoulder_caps` | sphere inset under the cap |
| `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin` | the layout's band; bands with an arc below 100 % are centred on the limb's outer side (arms: away from the body; shins: the front); on a suit with boot thrusters each shin also carries that thruster's nozzle at its rear | circular loft of radius `r cos(half the plate's angular step) - 2 * plate_thickness` where a band lies, the pipeline's radius elsewhere |
| `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`, `k_knee_joint` | none: the undersuit shows at the joints | unchanged |
| `k_foot` | a faceted boot shell inscribed in the foot box when `boots` | replaced by the shell; the pipeline's rounded foot on the light |

Left parts mirror right parts. One mesh per part as before, so one draw per part.

### Default

`suit_model` defaults to `mesh` in `GameConfig`, in `configs/default.graphics.cfg` and in the scene viewer. Existing personal configs keep what they set.

### Files and dependency direction

- New `unbound/modelling/suit/armor.hpp` in `//unbound/modelling:suit` (common units only; integer).
- `render/suit_mesh.hpp` / `.cpp`. `render:suit_mesh -> modelling` exists.
- `render/entity_effects.hpp` / `.cpp` (`addThrusters`' model parameter) and its two call sites in `render/renderer3d_impl.cpp`; `render:entity_effects -> render:suit_mesh` is a new rule line (for `suitNozzle`, `nozzleOutlet`).
- `config/game_config.hpp`, `configs/default.graphics.cfg`, `tools/scene_viewer/scene_script.*`.
- No new target; the one new edge above.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| the layout table | above | `armor.hpp` | design language and engineering, as stated |
| `k_suit_mesh_vertex_max` | 1 500 (was 400) | `suit_mesh.hpp` | engineering: a plated thigh is 24 plates of 36 vertices plus its loft |
| chevron sweep | the wing's outer end at four fifths of the torso's half width | `suit_mesh.cpp` | engineering: follows the inscribed ellipse |
| slit height | one plate thickness | same | engineering |

### Public API sketch

```cpp
// unbound/modelling/suit/armor.hpp

/// \brief A band of plates on a limb segment: `rows` along it, `plates` per row around it, over
///   `arc_percent` of the circumference (100 = all around). `rows == 0`: no band.
struct PlateBand {
    U8 rows;
    U8 plates;
    U8 arc_percent;
    constexpr bool operator==(PlateBand const&) const = default;
};

/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none".
struct ArmorLayout {
    PlateBand upper_arm;
    PlateBand forearm;
    PlateBand thigh;
    PlateBand shin;
    U8 limb_overlap_percent;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    MilliMeterI32 plate_thickness;
    bool shoulder_caps;
    U8 neck_rings;
    U8 helmet_facets;
    U8 helmet_optics;
    bool boots;
    constexpr bool operator==(ArmorLayout const&) const = default;
};

/// \brief The Deep armour layout of `suit`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`; every band with `rows > 0` has
///   `plates >= 3` and `0 < arc_percent <= 100`; both overlaps below 100; `helmet_facets >= 6`;
///   `helmet_optics` in [6, 8]; the forearm and shin bands and `chest_chevrons` are present on
///   every suit; the light has no upper-arm band, no thigh band and no abdomen chevrons; the
///   heavy's layout equals the medium's in every field but `plate_thickness`, which is not
///   smaller.
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit);
```

```cpp
// src/unbound/render/suit_mesh.hpp  (additions)

/// \brief As `buildLoft`, hard-edged: every triangle has its own three vertices with its flat
///   normal. `vertices = 3 * triangles`, `triangles` as `buildLoft`. Closed in the sense that
///   every geometric edge has two faces; counter-clockwise seen from outside.
/// \pre as `buildLoft`.
[[nodiscard]] EntityMeshData buildFacetedLoft(std::span<LoftRing const> rings, int segments,
                                              MeshTone tone);

/// \brief A plate band on the segment from `start` to `end` (mm, model space) of envelope radius
///   `radius`, centred around the unit direction `side` (orthogonal to the segment).
struct PlateBandShape {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
    std::array<float, 3> side{};
    float radius = 0.0f;
    int rows = 0;
    int plates = 0;
    float arc = 1.0f;      ///< share of the circumference, (0, 1]
    float overlap = 0.0f;  ///< share of a row's pitch it laps over the next, [0, 1)
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief `rows * plates` closed, hard-edged hexagonal plates.
/// \pre `rows >= 1`, `plates >= 3`, `0 < arc <= 1`, `0 <= overlap < 1`, `0 < thickness <
///   radius`, `start != end`, `side` unit and orthogonal to the segment. Returns an empty mesh
///   when a count, the radius or the thickness is not positive.
/// \detail With `L` the segment's length, pitch `p = L / rows`, angular step `D = 2 pi arc /
///   plates`: row `i` spans `[i p, min(L, i p + p (1 + overlap))]` along the segment; plate `j` of
///   a row is centred at the angle `(j - (plates - 1) / 2) D` from `side` about the segment, odd
///   rows shifted by `D / 2`. A plate is a hexagon (a point at each end along the segment, two
///   shoulders a quarter of its length in from each end, half width `radius sin(D / 2)`) extruded
///   inward by `thickness`. Its outer face is `radius cos(D / 2)` from the segment at its far
///   (lower) end and `thickness` closer at its near end, so each row's near edge lies under the
///   row before. Every vertex is within `radius` of the segment (1e-3 mm) and between the planes
///   through `start` and `end`. `vertices = 36 * rows * plates`, `triangles = 20 * rows * plates`;
///   each plate is closed and wound counter-clockwise seen from outside; all vertices have `tone`.
[[nodiscard]] EntityMeshData buildPlateBand(PlateBandShape const& band);

/// \brief One chevron on the front (`+z`, forward) of a torso box centred on the origin with half
///   extents `half` (x right, y up, z forward): its point on the centre line at height `top_y -
///   drop`, its two ends at `x = +-(half.x * 4 / 5)` and height `top_y`, `height` tall.
struct ChevronShape {
    std::array<float, 3> half{};
    float top_y = 0.0f;
    float drop = 0.0f;
    float height = 0.0f;
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief Two mirrored, closed, hard-edged wings.
/// \pre every half extent, `height` and `thickness` positive; `drop >= 0`; `top_y <= half.y` and
///   `top_y - drop - height >= -half.y`. Returns an empty mesh when a size is not positive.
/// \detail The outer surface of a wing runs from the centre line, where it is on the box's front
///   face (`z = half.z`), to its end at `x = half.x * 4 / 5`, where it is at `z = half.z * 3 /
///   5` (the inscribed ellipse's depth there); its upper edge is `thickness` further in than its
///   lower edge; the wing is `thickness` thick. Every vertex is inside the box. `vertices = 72`,
///   `triangles = 24`; the left wing is the right wing mirrored in `x`; all vertices have `tone`.
[[nodiscard]] EntityMeshData buildChevron(ChevronShape const& chevron);

/// \brief A built-in thruster nozzle: a hard-edged ring of outer radius `radius` around `center`
///   (mm, model space) whose opening faces along the unit `axis`, with a recessed floor.
struct NozzleShape {
    std::array<float, 3> center{};
    std::array<float, 3> axis{};
    float radius = 0.0f;
    float depth = 0.0f;
    int segments = 8;
    MeshTone ring_tone = MeshTone::k_primary;
    MeshTone floor_tone = MeshTone::k_secondary;
};

/// \brief The ring and its floor as one closed, hard-edged solid.
/// \pre `radius > 0`, `depth > 0`, `segments >= 3`, `axis` unit. Returns an empty mesh when a
///   size or the segment count is not positive.
/// \detail The rim is a flat annulus in the plane through `center` perpendicular to `axis`, from
///   `radius * 3 / 4` to `radius`; the inner wall runs from the rim `depth` against `axis` to the
///   floor, a disc of radius `radius * 3 / 4` centred on `center - axis * depth`; the outer wall
///   and a back face close the solid. Every vertex is within `radius` of the line through `center`
///   along `axis` and between the rim's plane and the plane `depth` behind it (nothing reaches
///   past the rim along `axis`). Floor vertices have `floor_tone`, all others `ring_tone`. Wound
///   counter-clockwise seen from outside; the floor's normal is `axis`.
[[nodiscard]] EntityMeshData buildNozzle(NozzleShape const& nozzle);

/// \brief Where the glowing outlet of a nozzle built with `nozzle` sits: `center - axis * depth`
///   (the floor's centre) and the floor's radius `radius * 3 / 4`.
struct NozzleOutlet {
    std::array<float, 3> center{};
    float radius = 0.0f;
};
[[nodiscard]] NozzleOutlet nozzleOutlet(NozzleShape const& nozzle);

/// \brief The nozzle of thruster `index` of `suitThrusters(suit)` in the local frame of the part
///   whose mesh contains it (`k_backpack` for a thruster of side `k_none`, `k_left` or `k_right`;
///   the shin of its side for `k_down`): `radius` the thruster's; `depth` half the radius; `axis`
///   out of the part's surface (body frame: down for `k_none`; for `k_left` / `k_right` the
///   outward normal of the pack's slanted side face on that side; back for `k_down`); `center` the
///   thruster's centre in that frame, moved against `axis` by the smallest whole number of
///   millimetres for which every point of the nozzle lies inside the part's primitive solid.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`.
/// \detail Reads only `suitThrusters`, `suitBody` and `suitSkeleton`: a thruster moved or a part
///   resized in the modelling data moves the nozzle with it.
[[nodiscard]] NozzleShape suitNozzle(suit::SuitType suit, std::size_t index);

/// \brief Appends `mesh` to `into`, offsetting its indices.
void appendMesh(EntityMeshData& into, EntityMeshData const& mesh);

/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 1500;
```

`buildSuitMeshes(suit)`'s `\detail` keeps its general clauses (order, frame, not empty, the vertex maximum, unit normals, valid tones, outward winding, every vertex inside or within 0.5 mm of the part's primitive, left mirrors right, determinism) and replaces the per-kind clause by:

```cpp
///   With `A = armorLayout(suit)`:
///   - `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`, `k_knee_joint`: only `k_undersuit`
///     vertices (the undersuit shows at the joints).
///   - a limb segment whose band has `rows > 0` contains exactly `rows * plates` plates of
///     `k_primary` (`36 * rows * plates` primary vertices) and an undersuit loft; one whose band
///     has `rows == 0` has no `k_primary` vertex.
///   - `k_chest` has `72 * A.chest_chevrons` primary vertices from chevrons and at least one
///     `k_emissive` triangle on each side of `x = 0`; `k_abdomen` has `72 * A.abdomen_chevrons`
///     primary vertices and an undersuit loft.
///   - `k_head` is hard-edged with `k_primary` and `k_undersuit` vertices (the dome and the
///     grille); `k_visor` has only `k_secondary` vertices, in `A.helmet_optics` separate closed
///     solids.
///   - `k_neck` has `k_primary` vertices exactly when `A.neck_rings > 0`.
///   - `k_shoulder_joint` has `k_primary` vertices exactly when `A.shoulder_caps`; they lie in
///     the upper half of the joint sphere.
///   - `k_foot` has `k_primary` vertices exactly when `A.boots`.
///   - `k_backpack` is hard-edged with `k_primary`, `k_secondary` and `k_emissive` vertices.
///   - Thrusters: for every thruster `i` of `suitThrusters(suit)` the mesh of its part (see
///     `suitNozzle`) contains `buildNozzle(suitNozzle(suit, i))`: it has `k_secondary` vertices
///     within the nozzle's floor radius of `nozzleOutlet(suitNozzle(suit, i)).center`, and every
///     `k_secondary` vertex of the pack and of a shin belongs to such a floor. A suit without boot
///     thrusters has no `k_secondary` vertex on its shins. No plate of a shin's band overlaps its
///     nozzle's ring.
///   - every `k_primary`, `k_secondary` and `k_emissive` triangle is hard-edged (its three vertex
///     normals equal its face normal); every undersuit loft is smooth.
///   - under a band, the undersuit loft's radius is at most the band's `radius cos(D / 2) - 2 *
///     thickness`.
```

`addThrusters` (`render/entity_effects.hpp`) gains a `SuitModel model` parameter; its `\brief` gains:

```cpp
///   `model == k_mesh`: no body sphere (the housing is part of the suit's mesh); the outlet is a
///   disc of `nozzleOutlet(suitNozzle(suit, i))`'s radius and a thickness of a tenth of it on that
///   outlet's centre, facing along the nozzle's axis, placed with the part's posed frame, in
///   `effect_color` with the glow the outlet sphere had; flames and backfire start from that
///   centre. `k_body` and `k_capsule`: exactly the spheres, flames and backfire of before.
```

## Acceptance criteria

Each holds for the light, the medium and the heavy suit and at 1280x720 and 1920x1080.

1. `armorLayout(suit)` holds its `static_assert`ed relations; `unbound/modelling` gains no dependency and no floating point.
2. `buildSuitMeshes(suit)` satisfies every clause of its Doxygen for all 26 parts; every part is one mesh and one draw.
3. Every vertex is inside or within 0.5 mm of its part's primitive, so the pictures of held guns, stows and arms show no new intersection with the body.
4. The light shows a breastplate, shoulder caps and plates on the outer forearms and the front of the shins, and bare undersuit on upper arms, thighs and abdomen. The medium and the heavy show the chevron cascade from sternum to abdomen, plates all around all four limb segments, neck rings, boots.
5. All three show the faceted helmet with its optics in the secondary colour and the spine ridge on the back; elbows, knees, hips and the waist show undersuit.
5a. With `mesh` no thruster is drawn as a ball: every back, shoulder and boot thruster is a recessed nozzle in the pack or the shin, its glow and flame come out of that nozzle, and nothing of it protrudes past the pack's or the shin's primitive. With `body` and `capsule` thrusters look exactly as before.
5b. No generator contains a position or size literal for a thruster, the pack or a limb: moving a thruster in `derivedThrusters` or resizing the pack in `k_suit_geometry_inputs` moves the nozzle, its glow and its flame with no other edit.
6. Plates stay on their side of a limb while it moves: through a weapon hand-over, a stride and a crouch no band rotates around its limb.
7. With no `suit_model` set, the game and the scene viewer draw `mesh`; `body` and `capsule` look exactly as before.
8. Frame time with sixteen mesh suits in view is within 10 % of the same scene with `body` on the development machine (the draw count per suit is unchanged; the vertex count rises to about 15 000 per suit).
9. Nothing under `src/unbound/physics/`, `src/unbound/animation/` is modified; `bazel build //...`, `tools/run_tests.sh` (including `config/default_config_files_test`), `scripts/dependency-graph.sh --check` pass.
10. Pictures: front, three-quarter, side and back of each suit standing; the three suits side by side from the front at 5 m and at 50 m; the medium mid-stride, looking straight up, and in a small-gun hand-over; first person with a small gun. At 50 m the three classes are told apart by silhouette. In the close views the chevrons read as overlapping plates, not as stripes.

## Test contract

Relations only; no plate size, position or count as a literal other than through `armorLayout`.

- `armorLayout` (`//unbound/modelling:armor_test`): the `static_assert`ed relations; constant-expression use.
- `buildFacetedLoft`: counts by closed form; flat normals; closed; outward; the documented empty results.
- `buildPlateBand`: counts by closed form; each plate closed and outward; every vertex within the radius and between the end planes; the near edge of a row lies closer to the segment than the far edge of the row before it; odd rows are staggered by half a step; with `arc < 1` every plate centre is within half the arc of `side`; boundary classes: one row, three plates, zero overlap, full and partial arc; the documented empty results. A non-unit or non-orthogonal `side` is undefined, not tested.
- `buildChevron`: counts; both wings closed and outward; mirror symmetry; every vertex inside the box; the point is lower than the ends by `drop`; the upper edge is further in than the lower; boundary: `drop == 0`; the documented empty results; a chevron reaching outside the box is a precondition violation, not tested.
- `buildNozzle`, `nozzleOutlet`: closed and outward; every vertex within the radius of the axis line and between the rim plane and the plane `depth` behind it; floor vertices have the floor tone and the floor's normal is the axis; the outlet is the floor's centre and radius; axes along each coordinate direction and one oblique; the documented empty results. A non-unit axis is undefined, not tested.
- `suitNozzle`: for every thruster of every suit, the centre lies on the line through the thruster's centre (in its part's frame) along the axis, at or behind it; the radius is the thruster's; the axis is unit and points away from the part's interior (its dot with the vector from the part's centre to the thruster's centre is positive); every vertex of `buildNozzle(suitNozzle(...))` is inside or within 0.5 mm of the part's primitive, and moving the centre 1 mm back along the axis toward the thruster would not be (unless it is already on the thruster's centre). An index out of range is undefined, not tested.
- Criterion 5b: for each suit every thruster of `suitThrusters` has its floor in the mesh at `nozzleOutlet(suitNozzle(...))`, and no secondary vertex of a pack or shin lies anywhere else; the reviewer checks the generators for position literals.
- `appendMesh`: vertex and index counts add; indices of the appended part are offset; appending to an empty mesh copies.
- `buildSuitMeshes`: every clause, per suit and part, reading `armorLayout`, `suitBody`, `suitSkeleton`; the visor's solids counted as connected components.
- Config and scene script: the default is `mesh`; `body` and `capsule` still parse.
- Smoke scenario: the pipeline's smoke in `tests/render_sim/` (every posed part's mesh inside its posed primitive through a stepped world) passes with the armoured meshes for all three suits.
- Must not be tested: the layout's numbers, the chevron sweep, slit sizes, colours, picture content, frame time.

## Playtest steps

1. `./play` with default settings, third person (Z). Walk around each suit.
   - Correct: the light is a slim dark figure with a few grey plates; the medium is plated all over with the chevron chest; the heavy is the medium's kit on a bulkier body.
   - Wrong: plates floating off the body, plates inside each other so they flicker, a band turning around an arm as it moves, the helmet's optics missing or facing backward, the undersuit poking through a plate.
   - Over-corrected: so many small plates that the suit reads as noise at 10 m; say which part.
2. Compare with `docs/art/deep/deep_medium_suit_draft.png` side by side: note the three largest differences in silhouette. Those are the next art round.
3. 50 m apart on open ground: tell light, medium and heavy apart at a glance.
4. A full fight with bots: note any frame-rate drop against `suit_model = body`.
5. First person: the forearm plates are visible and sit on the outside of the arm.
6. Kill a bot: the pieces are the armoured parts.
7. Jet, dash and ski with each suit and look at the back and the shins: glow and flames come out of recessed nozzles, no ball anywhere. Judge the shoulder nozzles in particular: they open sideways in this pass. Decide whether they should move toward the artwork's shoulder pods; that is the first art-round decision.
8. Judge the whole: does the pack, with its ridge, nozzles, stowed guns and arms, read as one piece of equipment that belongs to the suit? Name what looks bolted on from another design; sizes and places may change.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `armor.hpp`, its `static_assert`s and test.
2. `buildFacetedLoft`, `buildPlateBand`, `buildChevron`, `appendMesh`; tests.
3. `buildSuitMeshes`: limbs (bands, inset lofts).
4. Torso (chevrons, slits), shoulder caps, neck rings.
5. Helmet, optics, pack ridge, boots.
6. `buildNozzle`, `nozzleOutlet`, `suitNozzle`; nozzles in the pack and shin meshes; `addThrusters` with the suit model and its call sites.
7. The default `suit_model`; gates; pictures.

Steps 3 to 5 each leave a complete, valid mesh set. Step 1 is independent of step 2.
Not parallel with any plan that edits `render/suit_mesh.*`.
The art critic judges criterion 10's pictures after the reviewer; expect more than one art round, each changing layout numbers or generator shapes inside the same contract.

Orchestrator write-back: MAP.md (`modelling`: `armor.hpp`; `render:suit_mesh` builders), STATUS.md, PLAYTEST.md (the six steps).

## Out of scope / follow-ups

- PLAN for the heavy: the bolted-on outer shell (double-layered plates with standoffs over chest, lower face, upper arms, lower legs), the asymmetric dorsal layout, the larger pack.
- First art-round decision (developer, 2026-09-30): where the shoulder thrusters go. Nearer the artwork (shoulder-level pods that face back and down and can fire forward for braking) means new positions in `derivedThrusters`, possibly their own small part with a pivot so they swivel, and a look at what they do to the stows and carrier roots on the pack. The nozzle builder and `addThrusters` follow the data.
- Slimmer equipment, as the developer expects: a smaller pack, thinner auxiliary arms, slicker weapon envelopes. Each is a modelling-data change under the re-solve procedure above, and each makes the clearances easier.
- Gauntlets; weapon and robotic-arm meshes.
- The colour model (developer, 2026-09-30): main tones fixed per team, the player's colour on emissives and effects, an option to force team colours per side. The tones assigned here (plates primary, optics and nozzle housings secondary, slits emissive, undersuit) are what that plan recolours.
- Hazard stripes as decals; weathering; lighting.
- Forearm pronation and a clavicle, if plates on the forearm or shoulder look wrong in motion.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (no edge is added).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
