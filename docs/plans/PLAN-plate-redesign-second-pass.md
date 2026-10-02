# PLAN-plate-redesign-second-pass: armour on top of the undersuit, chevron scale mail, integrated pack with straps, round shapes, orb thrusters that fire only where they clear the body

Status: ready
High pair: yes (two shared mesh builders are rewritten under contracts that are tested to the vertex, plus a new aim rule; the first and second passes needed fix rounds on exactly these contracts)
Backlog source: docs/backlog/plate-redesign-second-pass-light-and-thrusters.md (quoted in full below); planning conversation with the developer 2026-10-02.
Concept sources: `csvs/unbound - armors - public summary.csv` rows `general` "build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere", `style` "thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail.", `commonalities` "... all armors have a fair amount of emissive highlights."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, verbatim:

> * armor plates shall be ontop of the the body, right now, a lot of the plates make, e.g., the feet long comically thin. Accept some clipping in extreme poses for now, at some point there will be a joint armor+animation path that find the balance, once we have the desired visual fidelity.
> * we focus on the light in the first run, if that is fine we will extend to the other models
>   * chinguards go into the right direction, make the whole construction go ontop of the undersuite rather than making the leg thinner. this will be the case for all plates, I will not repeat.
>   * chevron stacking shall have the lower further out, the upper further in.
>   * hip joints may be so large that they match the girth of the upper legs
>   * upper torso scale mail can go away, we shall remodel the backpack (dorsal ridge) together with the body to be more like aan integrated system. I.e., we could use belts out of smaller chevrons like real backpack straps, but integrated into the armor with a broadpath of it over the breast (which for the heavier armors will be covered by plates)
>   * no upper arm armor except a shoulder cap
>   * explain while planning: why do the meshes look much less poly then the "body" render when it comes to round surfaces. Can we get round shapes back and at what prize? The angular look of the paltes shall be more regarding their edges, and shall not make the helmet (and other round surfaces) look like they are super low poly
>   * thrusters shall again be round orbs with "cutout" orb areas that glow and where the flames originate.
>   * the shoulder thrusters shall be positioned in the backpack remodel such that they can fire straight down, too (should be easier with flatter/more embedded pack)
>   * in general, add a feature that swivels the thrusters into the current thrust direction and fires iff it won't hit the body (precomupted ranges, I guess rather than runtime ray tracing please...);

Developer decisions of 2026-10-02 (planning session), binding:

- **D1 All suits.** Every item applies to the light, the medium and the heavy in this plan, not to the light alone.
- **D2 Medium and heavy wear scale mail everywhere except the hands, feet and helmet.** "scale mail shall consist of overlapping small chevrons (5x8cm) rather than hexagons." The light wears no scale mail.
- **D3 Mapping.** Plates go on top of the full-girth undersuit (and, on medium and heavy, on top of the scale mail). The lower chevron of every stack lies further out, and the glowing lip is on its upper edge. Hip joints are as thick as the thigh. Round surfaces are smooth. Upper arms carry no plate except the shoulder cap: the light gets a 2-chevron cap, and the medium and heavy keep the 4-chevron pauldron. Every suit gets the pack remodel and straps. On the medium and heavy the breast band is replaced by the chest cascade, so their straps end at its top. Single shoulder pods (light, medium) move outboard so they fire straight down. The heavy's flank pod moves outboard and its top pod stays. Thigh plate bands are gone (scale mail replaces them). Boot pods stay where they are.
- **D4 Swivel rule** (amended by the developer the same day, after reading the first version). Each pod has a clear set of exhaust directions, precomputed at start-up from the full flame (its width and length) against the rest-pose body and the other pods.
  - If the wanted exhaust (opposite the thrust) is clear, the pod points exactly along it and fires.
  - Otherwise it turns to the closest clear direction. It still fires if that direction is within 45° of the wanted one ("thrusters may also fire if they contribute to the direction of the force"), so today's back-up thrust, with the mains down and the shoulder pods forward, keeps firing both.
  - Otherwise it goes dark at its rest axis.
  - The per-role ranges are gone; the 45° cone replaces them as one rule.
- **D7 Small flame brushes are accepted for now.** "do not spend too much effort on perfecting it before we have the looks down." The clear set is tested at cell centres only, and a flame brushing an edge or armour is not a defect. A flame through the pack, torso or head in the rest stance still is.
- **D5 Straps.** One strap per side runs from the pack's top over the shoulder (midway between neck and shoulder joint) and down the front into a broad horizontal band across the upper breast (light only). The abdomen stays bare on the light. A column of small chevrons down the pack's centre is the dorsal ridge.
- **D6 Light shoulder cap.** 2 chevrons, built like the medium's pauldron.

## Goal

The first pass sank every plate into the body's primitive solids and shrank the undersuit under them. That is why legs, shins and feet read comically thin. This plan puts all armour on top of a full-girth undersuit. It replaces the hexagon scale mail and thigh bands with chevron scale mail on the medium and heavy, and builds the pack and straps as one integrated harness. Round surfaces (helmet dome, joints, pods) come back as smooth shapes. Thruster pods become round orbs with a glowing cut-out. They swivel exactly into the thrust direction and fire only where the flame clears the suit. All of this is presentation only, with no simulation change. It moves the 3D suit toward TARGET's "custom 3D renderer" first impression without touching the deterministic sim.

## Scope

- In:
  1. `ArmorLayout` reshaped: scale mail on/off and thickness, strap band rows, shoulder chevrons on every suit; chest scales, thigh band and helmet facets removed; `armorReach`, `scaleMailCovers`.
  2. Undersuit at full girth on every part: no ring is held under armour any more.
  3. Chevron scale mail (`buildScaleMail`, `buildSurfaceChevron`) on the medium's and heavy's neck, chest, abdomen, upper arms, forearms, thighs and shins.
  4. Lower-outside chevron stacking with the lip on the upper edge (`buildChevron` re-specified) for cascades, shins, pauldrons, straps, band and ridge.
  5. Straps (every suit), the breast band (light), the dorsal-ridge column, and the remodelled pack shell (smooth rear, no slits).
  6. Hip joints at thigh girth, knees at the plain joint share, 24-segment lofts, 12-ring joint spheres, a smooth helmet dome.
  7. Orb pods with a glowing cut-out, and socket cups instead of nozzle collars. Outlet geometry is single-sourced in modelling (closes ISSUES Thruster-pods (c)).
  8. Shoulder pods outboard (`k_shoulder`, `k_shoulder_flank`).
  9. A per-pod clear-direction table (`buildThrusterClearance`), a width-aware `exhaustClearsBody` (closes ISSUES Thruster-pods (b)), and `thrusterAim` (exact along a clear wanted exhaust, else the nearest clear direction within 45°, else dark), all wired into `addThrusters`.
  10. Scene-viewer scripts for the art loop.
- Out (do not add; follow-ups are listed at the end):
  - Any change to `BodyProportions`, the firing table, carrier arms or anything the sim reads.
  - Pod slew rate (aims still snap).
  - A posed-body clearance (the table is rest pose by D4).
  - Joint armour (joints stay undersuit).
  - Colour-model changes, lip thickness / glow level tuning (ISSUES Plate-redesign (a)).
  - The heavy's outer shell (PLAN-deep-heavy-shell).
  - Arm/weapon stop fixes where pods meet carrier roots (ISSUES Thruster-pods (a); the draft accepts it).
  - The 2D view (it draws capsules).

## Current state

- Armour data: `unbound/modelling/suit/armor.hpp` (`ArmorLayout`, `k_armor_layouts`, `armorLayout`, `detail::armorLayoutValid`, `PlateBand`, `detail::plateBandValid`), target `//unbound/modelling:suit`.
- Pods: `unbound/modelling/suit/thruster.hpp` (`ThrusterGeometry`, `ThrusterRole`, `ThrusterSide`); `suit_geometry.hpp` `ThrusterLayout`, `derivedThrusters`, `thrusterBone`, `k_max_thrusters` 16. Light pods: 1 main pair, 1 shoulder pair, r 35. Medium: 2 main pairs, 1 shoulder, 1 boot, r 40. Heavy: 2+2 raised, top+flank, 2 boot, r 45. Physics reads none of this (`grep` of `src/unbound/physics|sync|net`): pods and the pack mesh are presentation only. `BodyProportions` feed `derivedArmRoot` → `firing[k_throw]`, which the sim reads, so proportions must not change.
- Aim: `src/unbound/animation/thruster_firing.hpp` (target `:thruster_firing`, header-only). `thrusterAim(role, side, wanted)` projects into per-role wedges and fires at cos ≥ 0.25. `exhaustClearsBody` is axis-only and used by tests only. `thrusterFlameRadiusMm` uses its own copy of the outlet ratio 0.525.
- Meshes: `src/unbound/render/suit_mesh.hpp/.cpp` (`buildLoft`, `buildFacetedSolid`, `buildFacetedLoft`, `buildPlateBand`, `buildChevron`, `buildTubeShell`, `podKeepOuts`, `armorOvershoot`, `buildNozzle`, `nozzleOutlet`, `buildThrusterPod`, `thrusterPodOutlet`, `buildThrusterSockets`, `appendMesh`, `buildSuitMeshes`). The envelope rule keeps every vertex inside the primitive, which is why the undersuit is shrunk under the armour (`underBandRadius`, the guard clearance `g`, the chest/abdomen pull-back).
- Drawing: `src/unbound/render/entity_effects.hpp/.cpp` `SuitMeshTable` (part, pod, socket meshes per suit), `addThrusters` (wanted = `-normalized(debug.thrust_accel)`, aims each pod, draws pod mesh, outlet disc via `addNozzleDisc`, flame cone `thrusterFlameRadiusMm`, backfire). Filled in `render/renderer3d_impl.cpp`.
- STATUS lines 347 (gimballed pods), 388-389 (Deep plates, first pass). ISSUES "Deep-plates leftovers" (a) flat pack, "Suit-mesh-pipeline leftovers" (b) faceted elbows, "Plate-redesign leftovers" (b)-(g), "Thruster-pods leftovers" (b), (c), (e). PLAYTEST §GO, §GT, §GV.
- Scenes: `tools/scene_viewer/scenes/deep_plates_*.sh`, `thruster_pods_a.sh` (flags `--suit --camera front|side|back|top --distance --size --do --at`).

### Why mesh mode looks lower-poly than `body` mode (the draft asks for this explanation)

`body` mode draws each round primitive with the shared smooth meshes in `render/entity_renderer.cpp`: spheres 16 rings × 24 segments, capsules 24 segments with 8 rings per cap, all with averaged per-vertex normals. Mesh mode builds its own lofts. They have 12 segments around (`k_loft_segments`), and joint spheres have only 6 rings pole to pole (`sphereMesh` reuses `k_loft_rings`). So the silhouette is a 12-gon, which is visible at 1080p in first person (ISSUES Suit-mesh-pipeline (b)). Worse, the helmet dome and the pod balls are `buildFacetedLoft` (one flat normal per triangle) with 12 and 8 sides, so every facet catches the light on its own. That reads as "super low poly" even where the silhouette would pass.

Getting round shapes back costs almost nothing:
- Smooth normals on the round surfaces are free.
- 24 segments and 12 sphere rings make an undersuit loft 146 instead of 74 vertices, and a joint sphere about 266 instead of 74.
- That is under 10 k vertices more per suit, with the same draw-call count (one rigid mesh per part).

The vertex budget of this plan is dominated by the chevron scale mail (about 50 k vertices for a heavy), not by roundness. Plates keep flat faces and hard edges: their angular look comes from their edges, as the draft asks.

## Design

### Module edges

- `//unbound/modelling:suit`: `armor.hpp` now includes `suit/body.hpp` (for `BodyPartKind`), which is in the same target, so there is no new edge. `thruster.hpp` gains the pod constants.
- New header-only target `//src/unbound/animation:thruster_clearance` (`animation/thruster_clearance.hpp`, a data leaf: the cell constants and `ThrusterClearance`). Deps: `//unbound/modelling:suit`. `:thruster_firing` depends on it, and so does `render:entity_effects`. Add `render:entity_effects -> animation` to `scripts/dependency_rules.txt` only if the package-level rule is not already there (it is used today for `thrusterAim`; check with `scripts/dependency-graph.sh --check`). No other new edges.
- `:thruster_firing` gains `thruster_firing.cpp` (the target stops being header-only) for `thrusterClearanceCell`, `thrusterClearanceCellCenter`, `exhaustClearsBody`, `buildThrusterClearance`, `thrusterAim`. `thrusterIdleAxis`, `thrusterFlameRadiusMm` and `detail::thrusterOutsideOf` stay inline.
- The flame length stays single-sourced in render (`k_thruster_flame_length_mm`, `entity_visual_tuning.hpp`). It is passed into `buildThrusterClearance` as an argument.

### Numbers and their sources

| Constant | Value | Where | Source |
|---|---|---|---|
| `scale_width` × `scale_length` | 50 × 80 mm | `k_armor_layouts` | developer D2 "5x8cm" |
| `scale_thickness` | 3 mm, every suit | `k_armor_layouts` | engineering: half the light's plate |
| `scale_overlap_percent` | 40 | `k_armor_layouts` | first pass value, kept |
| `strap_band_rows` | light 3, medium/heavy 0 | `k_armor_layouts` | D5; 3 rows of 80 mm at 48 mm pitch span ≈ the upper half of the light's breast |
| `shoulder_chevrons` | light 2, medium/heavy 4 | `k_armor_layouts` | D6, D3 |
| lap lift | 2 × layer thickness | `suit_mesh.cpp` | engineering: the lower piece's inner face clears the upper's outer face for every lap ≤ 50 % (needs `lift (1 − o) ≥ t`) |
| `armorReach` layer bound | 4 × layer thickness | `armor.hpp` | lift 2t + thickness t + seat ≤ t |
| `k_loft_segments` | 24 (was 12) | `suit_mesh.hpp` | matches `body` mode's 24 |
| `k_sphere_rings` (new) | 12 | `suit_mesh.hpp` | engineering: 24 × 12 gives squarish quads on a sphere |
| `k_suit_mesh_vertex_max` | 24000 (was 4000) | `suit_mesh.hpp` | estimate: heavy chest ≈ 12.5 k with scale mail; 2× headroom |
| `k_pod_outlet_radius_share` | 0.6 | `thruster.hpp` | engineering: 0.6² + 0.8² = 1, so the cut-out opens at 0.8 r |
| `k_pod_outlet_depth_share` | 0.55 | `thruster.hpp` | cut-out 0.25 r deep |
| `k_pod_cup_inner_share`, `_outer_share` | 1.05, 1.2 | `thruster.hpp` | engineering |
| `k_pod_cup_half_angle` | 45° | `thruster.hpp` | engineering: with the outlet's angular half width 34.85° the own-cup block ends 79.85° from the back pole, so straight down stays free for an outward-idling shoulder pod |
| `k_thruster_clearance_cells_per_edge` | 12 (864 cells) | `thruster_clearance.hpp` | engineering: 7.5° cells |
| `k_thruster_clearance_margin_mm` | 5 mm | `thruster_firing.hpp` | engineering |
| `k_thruster_fire_cone` | 45° | `thruster_firing.hpp` | developer 2026-10-02 ("within a margin (say, 45 degree), it still fires") |
| `detail::k_exhaust_sample_step_mm` | 10 mm (unchanged) | `thruster_firing.hpp` | engineering; no half-step padding: with it the light's two mains (72.5 mm apart at the outlet) would block each other straight down |

### Layering on a part (outermost last)

1. Undersuit loft at full primitive girth (tone `k_undersuit`, smooth, 24 segments).
2. Medium/heavy only, on the seven `scaleMailCovers` kinds: scale mail (`buildScaleMail` on the undersuit rings, thickness `scale_thickness`, tone `k_primary`, no emissive: hundreds of glowing laps would read as glitter at range, ISSUES Plate-redesign (a)).
3. Plates on the surface `S = 4 · scale_thickness` (scale mail) or 0 (light) outside the undersuit:
   - Shin: chevrons in front, the rear tube shell.
   - Forearm: the hull.
   - Chest: straps, plus the light's band or the medium/heavy cascade.
   - Abdomen: the medium/heavy cascade.
   - Shoulder joint: the pauldron/cap, in its virtual box inside the joint as today.

Lower-out stacking: every lapped piece tilts with its upper (trailing) edge `lift = 2 t` further out than its lower (leading) edge, and the lower piece of a lap lies over the upper. The glowing lip is the trailing (upper) face of every piece that laps over another, i.e. of every piece but the first of a run. Scale mail has no lip tone.

### Thruster aim (D4, D7)

`addThrusters`:
- For each pod `i`, map the wanted exhaust into the carrying bone and call `aim = thrusterAim(meshes.clearance[suit], suit, i, wanted_bone)`.
- Draw along `aim.exhaust` while `state.body.jetting && aim.fires`, else along `thrusterIdleAxis`.
- The pod mesh's forward is the drawn axis. The outlet disc sits at `k_pod_outlet_depth_share · r` along it with radius `k_pod_outlet_radius_share · r`. The flame base sits there with radius `thrusterFlameRadiusMm(r, 0, L)` (same value).

The 3D backend builds `meshes.clearance[s] = buildThrusterClearance(s, k_thruster_flame_length_mm)` once at start-up, beside the suit meshes. If PLAN-ski-board-visuals has landed (it changes the source of the wanted exhaust to `thrusterDemand`), keep its source; only the aim call changes.

### Pack (every suit)

The pack is one mesh inside its tapered box, so its envelope is unchanged. The `BodyProportions` box is untouched (sim).
- **Shell.** Flat front face on the box front. Flat top and bottom faces. Side faces on the taper. A rear surface that is the box's rear face moved `4t` forward at the centre line and curves forward toward the sides: at half width `w(y)` its depth coordinate is `rear + 4t + (front − rear − 4t) · 0.5 · (x / w(y))²`. It is sampled in 8 columns per side and 2 rows, with averaged (smooth) normals across the rear surface and hard edges at its rim.
- **Dorsal ridge.** One column of `buildSurfaceChevron`s on the rear surface's centre line, pointing down, `scale_width` wide, `scale_length` long, `plate_thickness` thick, lift `2t`. Count `n = max(1, floor((2 half.up − scale_length) / p) + 1)` with `p = scale_length · (1 − scale_overlap_percent / 100)`. The first chevron's tip is `scale_length` below the top face, and each next tip is `p` lower. The lips of all but the first are `k_emissive`.
- No slits.

### Straps and band (chest mesh)

Let the strap surface be the chest box grown by `S` in x and z: `hx' = half.x + S`, `hz' = half.z + S`, `hy = half.y`. Let `x_s = (neck part radius + shoulder joint centre's |x|) / 2` (light 127.5 mm), `e = sqrt(1 − (x_s / hx')²)`, `p = scale_length · (1 − scale_overlap_percent / 100)`.

- **Top run.** Per strap side `±x_s` on the plane `y = hy`, from `z = −e hz'` to `z = +e hz'`. `n_top = max(1, floor((2 e hz' − scale_length) / p) + 1)` chevrons, pointing forward (+z), normal +y. The first tip is `scale_length` forward of the run's start, each next tip `p` further.
- **Front run.** On the ellipse front at `x = ±x_s`, `z = e hz'`, from `y = hy` down to `y_end`, pointing down, normal the ellipse normal at `(x_s, e hz')`. `n_front = (hy − y_end) ≥ scale_length ? floor((hy − y_end − scale_length) / p) + 1 : 0`.
  - `y_end = hy / 2` when `strap_band_rows > 0`.
  - Otherwise `y_end = hy − t`, the cascade's top, which gives `n_front = 0` on the current data: the medium/heavy straps lie over the shoulder top only.
- **Band** (`strap_band_rows > 0`). `n_c = max(1, round(1.6 hx' / scale_width))` columns. Column `c`'s tip is at `x = −0.8 hx' + (c + ½) 1.6 hx' / n_c` on the ellipse front, normal the ellipse normal there, pointing down. Row `r`'s tips are at `y = hy / 2 − scale_length − r p`, and the width is `1.6 hx' / n_c`. Row 0 has no lip; rows ≥ 1 have `k_emissive` lips. The first chevron of each strap run has no lip; the others do.
- All of them are `buildSurfaceChevron` with `plate_thickness`, lift `2t`, length `scale_length`.

### Pods (every suit)

- **Mesh.** `buildThrusterPod(r)` is an orb, a smooth sphere of `k_pod_segments = 24`, `k_pod_rings = 12`, tone `k_primary`, with the polar cap above `z = 0.8 r` removed. A hard-edged cylindrical recess wall of radius `0.6 r` runs from the cut down to a flat floor at `z = 0.55 r` (tone `k_secondary`). `thrusterPodOutlet(r) = {(0, 0, 0.55 r), 0.6 r}`.
- **Cups.** `buildThrusterSockets(suit, bone)` gives socket cups: per pod, a spherical shell between `1.05 r` and `1.2 r` about the pod centre over the polar cap of 45° about `−thrusterIdleAxis`. Smooth inner and outer surfaces, a hard rim, tone `k_primary`.
- **Positions.** `derivedThrusters`: `k_shoulder` (1 per side) at `(W + r, L.backpack_forward, L.backpack_top − r)`; `k_shoulder_flank` at `(W + r, L.backpack_forward, L.backpack_top − r)`. Mains, `k_shoulder_top` and boot pods are unchanged (D3). Light: (175, −135, 1485). The down flame's rim at x ≥ 154 clears the pack's 140 mm top half width and the 5 mm margin.

### Public API sketch

`unbound/modelling/suit/thruster.hpp` (additions):

```cpp
/// \brief A pod's glowing cut-out as shares of its ball radius `r`, in the pod frame (`+z` the
///   exhaust, origin the ball centre): the cut-out's flat floor is the disc of radius
///   `k_pod_outlet_radius_share * r` about `(0, 0, k_pod_outlet_depth_share * r)`; its wall is the
///   cylinder of that radius from the floor up to where it meets the ball (`z = 0.8 r`, since
///   `0.6^2 + 0.8^2 = 1`). The flame leaves the floor at the floor's radius. Read by
///   render/suit_mesh.hpp (`buildThrusterPod`, `thrusterPodOutlet`) and
///   animation/thruster_firing.hpp (`thrusterFlameRadiusMm`, `exhaustClearsBody`).
inline constexpr double k_pod_outlet_radius_share = 0.6;
inline constexpr double k_pod_outlet_depth_share = 0.55;
/// \brief A pod's socket cup: the spherical shell about the pod centre between
///   `k_pod_cup_inner_share * r` and `k_pod_cup_outer_share * r`, over the polar cap of half angle
///   `k_pod_cup_half_angle` about the direction opposite the pod's idle axis (`thrusterIdleAxis`).
inline constexpr double k_pod_cup_inner_share = 1.05;
inline constexpr double k_pod_cup_outer_share = 1.2;
inline constexpr DegreeI32 k_pod_cup_half_angle = 45 * deg;
```

`unbound/modelling/suit/armor.hpp` (replaces `ArmorLayout`; `PlateBand`, `plateBandValid` are deleted):

```cpp
/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none".
///   `scale_mail`: chevron scales of `scale_width` x `scale_length`, `scale_thickness` thick, on
///   every part `scaleMailCovers` names; rows lap by `scale_overlap_percent` of a scale's length.
///   `strap_band_rows`: rows of the breast band the straps run into (0: no band). Spans are the
///   percentage of a torso part's half width at which a chevron's wing ends.
///   `chevron_overlap_percent`: how far a torso or shoulder chevron laps over the next, as a
///   percentage of its pitch.
struct ArmorLayout {
    MilliMeterI32 plate_thickness;
    MilliMeterI32 scale_thickness;
    MilliMeterI32 scale_width;
    MilliMeterI32 scale_length;
    U8 scale_overlap_percent;
    bool scale_mail;
    U8 strap_band_rows;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    U8 neck_chevron_span_percent;
    U8 chest_chevron_span_percent;
    U8 abdomen_top_span_percent;
    U8 abdomen_bottom_span_percent;
    U8 shoulder_chevrons;
    U8 shin_chevrons;
    U8 helmet_optics;
    U8 helmet_crest_plates;
    constexpr bool operator==(ArmorLayout const&) const = default;
};

/// \brief The Deep armour layout of `suit`: `k_armor_layouts[suit]`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`; `scale_thickness > 0`;
///   `0 < scale_width <= scale_length`; `scale_overlap_percent <= 50` and
///   `chevron_overlap_percent <= 50` (a lower-outside lap needs it, see `armorReach`); every span
///   in (0, 100); `neck <= chest` span; `abdomen_bottom <= abdomen_top <= chest` span; the breast
///   is covered exactly one way (`strap_band_rows > 0` exactly when `chest_chevrons == 0`);
///   `abdomen_chevrons > 0` only with `chest_chevrons > 0`; `shoulder_chevrons >= 1`;
///   `shin_chevrons >= 1`; `helmet_optics` even and in [6, 8]; `helmet_crest_plates >= 1`.
///   Across suits: the light has no `scale_mail`, no chest or abdomen chevrons and fewer
///   shoulder chevrons than the medium; the medium has `scale_mail` and more shin chevrons and
///   more optics than the light; the heavy's layout equals the medium's in every field but
///   `plate_thickness`, which is not smaller.
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit);

/// \brief Whether a part of `kind` wears scale mail on a suit whose layout has `scale_mail`: true
///   for `k_neck`, `k_chest`, `k_abdomen`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; false
///   for every other kind (head, visor, pack, joints, feet: developer 2026-10-02 "everywhere
///   except the hands, feet and helmet"; joints stay bare undersuit).
[[nodiscard]] constexpr bool scaleMailCovers(BodyPartKind kind);

/// \brief How far (mm) the armour of a part of `kind` may reach outside the part's primitive
///   solid on a suit with `layout`: the scale layer `4 * scale_thickness` when `layout.scale_mail
///   && scaleMailCovers(kind)`, else 0, plus the plate layer: `4 * plate_thickness` for `k_shin`
///   and `k_chest`, for `k_abdomen` when `abdomen_chevrons > 0` and for `k_shoulder_joint` when
///   `shoulder_chevrons > 0`; `plate_thickness` for `k_forearm`; 0 for every other kind.
/// \detail A lapped layer of thickness `t` tilts each piece by a lift of `2 t` (its upper edge
///   further out than its lower), so the lower piece's inner face clears the upper piece's outer
///   face wherever they lap by at most half a piece; with the seat over a curved surface (at most
///   `t`) a layer reaches at most `4 t`. The forearm hull is one unlapped plate. Pure integer
///   arithmetic.
[[nodiscard]] constexpr MilliMeterI32 armorReach(ArmorLayout const& layout, BodyPartKind kind);
```

`unbound/modelling/suit/suit_geometry.hpp` `derivedThrusters`: only the Doxygen's shoulder line and the code change:

```cpp
///   - Shoulders: 1 per side: `k_shoulder` at `(W + r, L.backpack_forward, L.backpack_top - r)`
///     (outboard of the pack's top corner, so its flame clears the pack straight down; developer
///     2026-10-02); 2 per side: `k_shoulder_top` at `(W - r, L.backpack_forward, L.backpack_top +
///     r / 2)`, then `k_shoulder_flank` at `(W + r, L.backpack_forward, L.backpack_top - r)`.
```

and `k_suit_geometries`' static_asserts add: every `k_shoulder` and `k_shoulder_flank` centre has `right >= backpack_half.right + radius` (its sphere outside the pack's top width).

`src/unbound/animation/thruster_clearance.hpp` (new, data leaf):

```cpp
/// \brief Cells per cube-face edge of the exhaust-direction grid, and the grid's cell count
///   (6 faces).
inline constexpr std::size_t k_thruster_clearance_cells_per_edge = 12;
inline constexpr std::size_t k_thruster_clearance_cells =
    6 * k_thruster_clearance_cells_per_edge * k_thruster_clearance_cells_per_edge;

/// \brief `ThrusterClearance::nearest`'s value for a pod with no clear cell at all.
inline constexpr std::uint16_t k_thruster_no_clear_cell =
    static_cast<std::uint16_t>(k_thruster_clearance_cells);

/// \brief Which exhaust directions each pod of one suit may fire along, by cell of
///   `thrusterClearanceCell` (animation/thruster_firing.hpp). `clear[i]` bit `c` set: pod `i` of
///   `suitThrusters(suit)` may fire along the directions of cell `c`. `nearest[i][c]`: the clear
///   cell of pod `i` closest to cell `c` (itself when `c` is clear), or `k_thruster_no_clear_cell`
///   when pod `i` has none. `pods` is the suit's pod count; entries at or past `pods` have no bit
///   set and every `nearest` value `k_thruster_no_clear_cell`.
struct ThrusterClearance {
    std::array<std::bitset<k_thruster_clearance_cells>, k_max_thrusters> clear{};
    std::array<std::array<std::uint16_t, k_thruster_clearance_cells>, k_max_thrusters> nearest{};
    std::size_t pods = 0;
};
```

`src/unbound/animation/thruster_firing.hpp`. Deleted: `k_main_min_down_tilt`, `k_thruster_min_fire_cos`, `k_thruster_flame_outlet_radius_share`, `detail::WedgeVector`, `detail::projectOntoWedge`, the role-wedge `thrusterAim`, the axis-only `exhaustClearsBody`. Kept unchanged: `k_boot_shin_back_tilt`, `ThrusterAim`, `thrusterIdleAxis`, `detail::thrusterOutsideOf`. Changed and added:

```cpp
/// \brief The extra clearance (mm) a flame keeps from every obstacle in `exhaustClearsBody`.
inline constexpr double k_thruster_clearance_margin_mm = 5.0;

/// \brief As before, with the share `k_pod_outlet_radius_share` (modelling/suit/thruster.hpp):
///   `0.6 * pod_radius * (1 - along / length)` clamped to `[0, 0.6 * pod_radius]`; `0.6 *
///   pod_radius` for every `along` when `length <= 0`. Pure.
[[nodiscard]] inline double thrusterFlameRadiusMm(MilliMeterI32 pod_radius, double along,
                                                  double length);

/// \brief The grid cell of the direction `d` (bone axes `(x, y, z) = (right, forward, up)`).
/// \pre `d` non-zero (it need not be unit). A zero `d` gives an unspecified cell.
/// \detail `N = k_thruster_clearance_cells_per_edge`. The major axis `m` is the axis of the
///   largest `|d_m|` (a tie goes to the earlier of x, y, z); face `f = 2 m + (d_m < 0 ? 1 : 0)`.
///   `(u, v)` are the other two components in axis order, divided by `|d_m|` (so in [-1, 1]);
///   `i = min(N - 1, floor((u + 1) / 2 * N))`, `j` likewise from `v`; the cell is `f N^2 + i N +
///   j`, in `[0, k_thruster_clearance_cells)`. Scaling `d` by a positive factor keeps the cell.
///   Pure.
[[nodiscard]] std::size_t thrusterClearanceCell(Vec3<double> const& d);

/// \brief The unit centre direction of `cell`: the face's major component `+-1`, `u = -1 + (2 i +
///   1) / N`, `v = -1 + (2 j + 1) / N`, normalised. `thrusterClearanceCell` of it returns `cell`.
/// \pre `cell < k_thruster_clearance_cells`.
[[nodiscard]] Vec3<double> thrusterClearanceCellCenter(std::size_t cell);

/// \brief The widest angle between the wanted exhaust and the closest clear direction at which a
///   pod still fires (developer 2026-10-02).
inline constexpr DegreeI32 k_thruster_fire_cone = 45 * deg;

/// \brief Whether pod `index` of `suitThrusters(suit)`, exhausting along `exhaust` (body frame,
///   rest pose), fires without its flame of length `length` touching the suit.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
/// \detail With `c`, `r` the pod's centre and radius, `idle = thrusterIdleAxis(role, side)`
///   (at rest the bone's axes are the body frame's): false when the angle between `exhaust` and
///   `-idle` is below `k_pod_cup_half_angle + asin(k_pod_outlet_radius_share /
///   k_pod_cup_inner_share)` (the flame would leave into the pod's own cup). Otherwise samples
///   `a_k = min(10 k, length)` mm for `k = 0, 1, ...` up to and including `a_k = length`, points
///   `p_k = c + exhaust * (k_pod_outlet_depth_share * r + a_k)`, flame radius `f_k =
///   thrusterFlameRadiusMm(r, a_k, length)`, `m = k_thruster_clearance_margin_mm`; false iff some
///   `p_k` lies too close to an obstacle:
///   - a part of `suitBody(suit)` that is the pod's mount (`thrusterOutsideOf(part, c) < r`: the
///     pod's ball touches its primitive, e.g. the pack under a main, the shin behind a boot pod):
///     `thrusterOutsideOf(part, p_k) < m` (the flame's axis only: a flame may brush its own
///     mount's armour);
///   - any other part: `thrusterOutsideOf(part, p_k) < g(part) + f_k + m`, with `A =
///     armorLayout(suit)`, `g = armorReach(A, kind)` for `k_neck`, `k_upper_arm`, `k_forearm`,
///     `k_thigh`, `k_shin`, `k_shoulder_joint`; `4 * scale_thickness` for `k_chest` and
///     `k_abdomen` when `A.scale_mail` (their plates are on the front, away from every pod), else
///     0; 0 for every other kind;
///   - another pod (centre `c'`, radius `r'`): `|p_k - c'| < k_pod_cup_outer_share * r' + f_k + m`.
///   The test is sampled: a graze shorter than the 10 mm step between samples may pass. An
///   implementation may stop sampling once every remaining sample provably clears (e.g. the
///   point has left the bounding box of all grown obstacles and moves away from it); the result
///   is as if every sample were tested. Pure, deterministic.
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief The clear-direction table of `suit` for flames of `length`: `pods =
///   suitThrusters(suit).size()`; bit `c` of `clear[i]` set iff `exhaustClearsBody(suit, i,
///   thrusterClearanceCellCenter(c), length)`; `nearest[i][c]` the clear cell `n` of pod `i`
///   with the largest `dot(centre(n), centre(c))` (the lowest index on a tie), `c` itself when
///   `c` is clear, `k_thruster_no_clear_cell` when pod `i` has no clear cell.
/// \pre `suit` valid; `length >= 0`.
/// \detail Cell centres only (D7: a flame may brush an edge inside a clear cell). Mirror symmetry
///   of `clear`: for a mirror pair (entries `2q`, `2q + 1`), bit `c` of `clear[2q]` equals bit
///   `c'` of `clear[2q + 1]` with `c' = thrusterClearanceCell` of cell `c`'s centre with `x`
///   negated (`nearest` may break mirror ties differently). Built once per suit at start-up
///   (the 3D backend); deterministic.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length);

/// \brief The aim of pod `index` of `suit` for the wanted exhaust `wanted` (bone axes).
/// \pre `clearance` is `buildThrusterClearance(suit, ...)`; `index < clearance.pods`; `wanted`
///   unit (a non-unit, non-zero `wanted` is returned unchanged in case 1 and normalised for the
///   cone test; zero is unspecified).
/// \detail With `c = thrusterClearanceCell(wanted)`, `n = clearance.nearest[index][c]`, `idle =
///   thrusterIdleAxis(role, side)` (role, side of `suitThrusters(suit)[index]`):
///   1. bit `c` of `clearance.clear[index]` set: `{wanted, true}` (exactly along the wanted
///      exhaust);
///   2. else, `n != k_thruster_no_clear_cell` and `dot(thrusterClearanceCellCenter(n),
///      unit(wanted)) >= cos(k_thruster_fire_cone)`: `{thrusterClearanceCellCenter(n), true}`
///      (the closest clear direction, which still contributes to the force);
///   3. else `{idle, false}`.
///   "Closest" is measured from the centre of `wanted`'s cell, so case 2 may pick a clear cell
///   up to half a cell farther from `wanted` itself. A firing aim's exhaust is always within
///   `k_thruster_fire_cone` of `wanted` and in a clear cell. Pure.
[[nodiscard]] ThrusterAim thrusterAim(ThrusterClearance const& clearance, suit::SuitType suit,
                                      std::size_t index, Vec3<double> const& wanted);
```

`src/unbound/render/suit_mesh.hpp`. Deleted: `PlateBandShape`, `buildPlateBand`, `NozzleShape`, `buildNozzle`, `nozzleOutlet` (no caller remains). `NozzleOutlet` (struct) stays. Constants: `k_loft_segments = 24`, new `k_sphere_rings = 12` ("rings pole to pole of every suit joint and gluteal sphere loft"), `k_pod_segments = 24`, `k_pod_rings = 12`, `k_suit_mesh_vertex_max = 24000`. `buildLoft`, `buildFacetedSolid`, `buildFacetedLoft`, `buildTubeShell`, `podKeepOuts`, `armorOvershoot`, `appendMesh` are unchanged.

```cpp
/// \brief One chevron on the front (`+z`) of a virtual box centred on the origin with half
///   extents `half` (x right, y up, z forward): its point on the centre line at height `top_y -
///   drop`, its two ends at `x = +-(span * half.x)` and height `top_y`, `height` tall; `drop < 0`
///   points it up. It sits ON the box: its inner surface's lower edge lies on the box's inscribed
///   front (z = half.z on the centre line, z = e * half.z at the end, e = sqrt(1 - span^2)), its
///   upper edge `lift` further out.
struct ChevronShape {
    std::array<float, 3> half{};
    float top_y = 0.0f;
    float drop = 0.0f;
    float height = 0.0f;
    float thickness = 0.0f;
    float lift = 0.0f;
    float span = 0.8f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
};

/// \brief Two mirrored, closed, hard-edged wings.
/// \pre every half extent, `height`, `thickness` positive; `lift >= 0`; `0 < span < 1`;
///   `max(top_y, top_y - drop) <= half.y`; `min(top_y, top_y - drop) - height >= -half.y`.
///   Returns an empty mesh when a half extent, `height` or `thickness` is not positive, `lift < 0`
///   or `span` is outside (0, 1).
/// \detail The right wing (`x >= 0`) is a hexahedron. Its inner surface runs from the centre
///   line, where its lower edge is on `z = half.z`, to its end at `x = span * half.x`, where its
///   lower edge is on `z = e * half.z`; at both places its upper edge (`height` above the lower)
///   is `lift` further out (larger `z`) than its lower edge; heights as before (the point's edges
///   `drop` lower than the ends'). Its outer surface is the inner moved `thickness` along `+z`.
///   The top face (the two upper edges, inner and outer) is the lip: where this chevron is the
///   lower of a lap it is the visible step. Each of the six quads is two triangles of their own
///   three vertices with their flat normal (36 vertices, 12 triangles); the top face's two
///   triangles (6 vertices) have `lip_tone`, the other 30 `tone`. The left wing is the right
///   mirrored in `x` (winding kept outward). `vertices = 72`, `triangles = 24`. Every vertex lies
///   in `|x| <= half.x`, `|y| <= half.y`, `z <= half.z + lift + thickness`, and no vertex of the
///   inner surface lies inside the inscribed elliptic cylinder `(x / half.x)^2 + (z / half.z)^2 <
///   1` (1e-3 mm).
[[nodiscard]] EntityMeshData buildChevron(ChevronShape const& chevron);

/// \brief A small chevron laid on a surface: its leading point `tip` (mm), pointing along the unit
///   tangent `toward`, the surface's outward unit normal `normal` at the tip (orthogonal to
///   `toward`), `width` across, `length` along, `thickness`, `lift`.
struct SurfaceChevron {
    std::array<float, 3> tip{};
    std::array<float, 3> toward{};
    std::array<float, 3> normal{};
    float width = 0.0f;
    float length = 0.0f;
    float thickness = 0.0f;
    float lift = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
};

/// \brief Two closed, hard-edged wings meeting at the tip.
/// \pre `width`, `length`, `thickness` positive, `lift >= 0`; `toward`, `normal` unit and
///   orthogonal. Returns an empty mesh when `width`, `length` or `thickness` is not positive or
///   `lift < 0`; non-unit or non-orthogonal axes give an unspecified result.
/// \detail In the tip's frame (`A = cross(normal, toward)` across, `T = toward`, `N = normal`),
///   with `h = length / 2`: the leading V runs from the tip `(0, 0)` to the ends `(+-width / 2,
///   -(length - h))`, the trailing V is the leading one moved `-h` along `T`, so the chevron spans
///   `[-length, 0]` along `T`. A corner at along-coordinate `y` has its inner face at `lift * (-y
///   / length)` along `N` (0 at the tip, `lift` at the trailing ends) and its outer face
///   `thickness` further out. Each wing is `buildFacetedSolid` of its 6 planar quads (24
///   vertices, 12 triangles); the `+A` wing first. The trailing quad of each wing (4 vertices) has
///   `lip_tone`, the others `tone`. `vertices = 48`, `triangles = 24`. Every vertex's
///   `N`-coordinate is in `[0, lift + thickness]`; every inner-face vertex's is `lift * (-y /
///   length)` exactly (1e-3 mm). Mirror-symmetric in the plane through the tip spanned by `T`
///   and `N`.
[[nodiscard]] EntityMeshData buildSurfaceChevron(SurfaceChevron const& chevron);

/// \brief Chevron scale mail laid on the surface through `rings` (in order; the scales point from
///   the first ring toward the last).
struct ScaleMailShape {
    std::vector<LoftRing> rings;
    float width = 0.0f;
    float length = 0.0f;
    float overlap = 0.0f;  ///< share of a scale's length a row laps over the next, [0, 0.5]
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief Rows of `buildSurfaceChevron` scales, every scale cut whole when it meets `keep_out`.
/// \pre at least 2 rings, consecutive centres distinct, every ring's axes non-zero, orthogonal;
///   `width`, `length`, `thickness` positive; `0 <= overlap <= 0.5`. Returns an empty mesh when a
///   condition but the axes' orthogonality is violated.
/// \detail Let `C` be the polyline through the ring centres, `S` its length, and the ring at
///   arc length `s` the linear interpolation (centre and both axes) of the two rings around `s`.
///   Pitch `p = length * (1 - overlap)`; `R = S >= length ? floor((S - length) / p) + 1 : 0` rows.
///   Row `i` has its tips at `s_i = i p + length`; its column count is `n_i = max(3, round(2 pi
///   rho_i / width))`, `rho_i` the mean of the two axis lengths of the ring at `i p + length / 2`.
///   Scale `j` of row `i` has its tip on the ring at `s_i` at angle `t = 2 pi (j + (i odd ? 1/2 :
///   0)) / n_i` (point `centre + axis_a cos t + axis_b sin t`), `toward` the unit direction of the
///   polyline segment containing `s_i` (toward the last ring), `normal` the unit ring-point
///   direction from the centre made orthogonal to `toward`, `width = 2 rho_tip tan(pi / n_i)`
///   (`rho_tip` the mean axis length of the ring at `s_i`), `length`, `thickness`, `lift = 2 *
///   thickness`, `tone` and `lip_tone` both `tone` (no lip). Scales are emitted row by row, column
///   by column; a scale any of whose vertices lies inside a `keep_out` sphere is left out.
///   Without keep-outs `vertices = 48 * sum(n_i)`. On a straight circular tube (equal circular
///   rings of radius `rho` along a line) every vertex lies at least `rho - 1e-3` and at most
///   `rho / cos(pi / n) + 3 * thickness` from the axis, and in every overlap the lower row (larger
///   `s`) lies outside: each trailing-edge inner vertex of row `i + 1` is farther from the axis
///   than the outer vertices of row `i` at the same along-coordinate. When every ring's centre and
///   `axis_a` lie in a plane `P` and `axis_b` is orthogonal to `P`, the mesh is mirror-symmetric in
///   `P` as a set of triangles. Deterministic.
[[nodiscard]] EntityMeshData buildScaleMail(ScaleMailShape const& shape,
                                            std::span<KeepOutSphere const> keep_out);

/// \brief The undersuit loft rings of part `part_index` of `suitBody(suit)` in the frame of its
///   bone (as `buildSuitMeshes`), ordered by decreasing height at rest (body-frame up); empty for
///   a part without an undersuit loft (`k_head`, `k_visor`, `k_backpack`, `k_foot`, and the joint
///   spheres, whose lofts are sphere lofts).
/// \pre `suit` valid; `part_index < suitBody(suit).size()`.
/// \detail Limb segments and the neck: `k_loft_rings` circles perpendicular to the segment,
///   centred on it, ring `i` at `along = i / (k_loft_rings - 1)` from `a` with radius exactly `r
///   (1 - (1 - k_limb_taper) along^2)` (limbs) or `r` (neck), never reduced for armour. Chest and
///   abdomen: the torso profile rings, each symmetric front to back about its centre (its forward
///   half axis equals its backward one; no pull-back); the chest's lowest and the abdomen's
///   highest ring coincide in the body frame. Deterministic.
[[nodiscard]] std::vector<LoftRing> undersuitRings(suit::SuitType suit, std::size_t part_index);

/// \brief A thruster orb of ball radius `radius` (mm) in its own frame, `+z` the exhaust.
/// \pre `radius > 0`; otherwise the mesh is empty.
/// \detail The ball surface: `k_pod_segments` x `k_pod_rings`, smooth (every ball vertex's normal
///   is its unit position, 1e-3), tone `k_primary`, missing the cap above `z = 0.8 radius`. The
///   cut-out: a hard-edged cylindrical wall of radius `k_pod_outlet_radius_share * radius` from
///   the cut down to the floor disc at `z = k_pod_outlet_depth_share * radius`; the floor's
///   vertices tone `k_secondary`, normal `+z`, exactly on that plane. Every vertex within `radius`
///   of the origin (1e-3) and at `z <= 0.8 radius`; the mesh is closed (every geometric edge has
///   two faces) and counter-clockwise seen from outside. Deterministic.
[[nodiscard]] EntityMeshData buildThrusterPod(float radius);

/// \brief The glowing outlet of `buildThrusterPod(radius)`: centre `(0, 0,
///   k_pod_outlet_depth_share * radius)`, radius `k_pod_outlet_radius_share * radius`.
[[nodiscard]] NozzleOutlet thrusterPodOutlet(float radius);

/// \brief The socket cups of every pod of `suitThrusters(suit)` whose `thrusterBone` is `bone`,
///   in suit order, in that bone's rest frame (mesh axes `(right, up, forward)`, origin on
///   `suitSkeleton(suit).joint[bone]`): per pod a closed shell about the pod centre between radii
///   `k_pod_cup_inner_share * r` and `k_pod_cup_outer_share * r` over the polar cap of half angle
///   `k_pod_cup_half_angle` about `-thrusterIdleAxis` (in mesh axes); inner and outer surfaces
///   smooth (normals radial, inward on the inner surface), the rim annulus hard-edged; tone
///   `k_primary`. Every vertex's distance from its pod centre is in `[1.05 r, 1.2 r]` (1e-3) and
///   its direction from the centre within 45 degrees (1e-6 rad) of `-idle`. Empty when no pod
///   rides `bone`.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildThrusterSockets(suit::SuitType suit, Bone bone);

/// \brief One mesh per part of `suitBody(suit)`, in its order, each in the rest frame of the
///   part's bone (as before).
/// \pre `suit` valid.
/// \detail With `A = armorLayout(suit)`, `t = A.plate_thickness`, `ts = A.scale_thickness`, `S =
///   A.scale_mail ? 4 ts : 0`, `p_s = A.scale_length (1 - A.scale_overlap_percent / 100)`, for
///   every part:
///   - not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone a `MeshTone`
///     value, counter-clockwise seen from outside;
///   - envelope: every vertex, moved into the body frame, lies within `armorReach(A, kind) +
///     k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (the backpack's tapered
///     box; for `k_shin` and `k_forearm` the capsule from `a - armorOvershoot(suit, kind) u` to
///     `b`);
///   - every plate (chevron, surface chevron, scale, hull, tube facet, boot, brow, cheek, crest,
///     optic) is hard-edged; the undersuit lofts, joint spheres, gluteals, the helmet dome and the
///     pack's rear surface are smooth (vertices shared between neighbouring triangles);
///   - a part with `undersuitRings` non-empty starts with `buildLoft(undersuitRings(suit, i),
///     k_loft_segments, k_undersuit)`, vertex for vertex; then, when `A.scale_mail &&
///     scaleMailCovers(kind)`, exactly `buildScaleMail({undersuitRings(suit, i), A.scale_width,
///     A.scale_length, A.scale_overlap_percent / 100, ts, k_primary}, K)` with `K =
///     podKeepOuts(suit, the part's bone)` for `k_shin` and empty otherwise; then the plates below;
///     no scale vertex is `k_emissive`;
///   - joint spheres (`k_elbow_joint`, `k_wrist_joint`, `k_knee_joint`): a smooth `k_undersuit`
///     sphere loft of `k_sphere_rings` rings and `k_loft_segments` points, radius
///     `k_joint_draw_share * r`; `k_hip_joint`: the same with radius `min(r, r_thigh)` (`r_thigh`
///     the thigh part's radius: the hip as thick as the thigh); `k_shoulder_joint`: the sphere
///     loft, then `72 * A.shoulder_chevrons` chevron vertices, the pauldron cascade as before (box
///     `(3/4, 3/5, 4/5) r` turned outward-up) with `lift = 2 t`, the lower chevron outside, lips
///     of all but the topmost `k_emissive` (`12 * (A.shoulder_chevrons - 1)` vertices);
///   - `k_head`: the dome is a smooth `buildLoft` of `k_loft_segments` points through
///     `k_helmet_rings` rings of the head ovoid scaled by `(h - 2 t) / h`, tone `k_primary`; brow,
///     cheeks, crest as before (hard-edged); every vertex within the head sphere;
///   - `k_visor`: as before;
///   - `k_backpack`: hard-edged rim and smooth rear surface (Design "Pack"), `k_primary`, then the
///     ridge column: `n = max(1, floor((2 half.up - A.scale_length) / p_s) + 1)` surface chevrons
///     (`48 n` vertices) whose `k_emissive` vertices are exactly the lips of all but the first, `8
///     (n - 1)`; no other `k_emissive` vertex;
///   - `k_chest`: loft, scale mail (medium/heavy), then the two straps' surface chevrons (Design
///     "Straps and band"), then with `A.strap_band_rows > 0` the band's `A.strap_band_rows * n_c`
///     surface chevrons, else `72 * A.chest_chevrons` cascade vertices as before but with `lift = 2
///     t`, on the box grown by `S` in x and z, the lower chevron outside, lips of all but the
///     first (topmost) `k_emissive`;
///   - `k_abdomen`: loft, two smooth `k_undersuit` gluteal sphere lofts (`k_sphere_rings` x
///     `k_loft_segments`, placement as before), scale mail (medium/heavy), the abdomen cascade as
///     the chest's (medium/heavy);
///   - `k_neck`: loft, scale mail (medium/heavy);
///   - `k_upper_arm`, `k_thigh`: loft, scale mail (medium/heavy); nothing else (no plate band, no
///     hexagon);
///   - `k_forearm`: loft, scale mail (medium/heavy), then `buildTubeShell({a, b - min(r / 2, L /
///     3) u, side, r + S + t, 1/2, 6, t, r_elbow, k_primary}, {})` (side as before): 144 vertices;
///   - `k_shin` (`n = A.shin_chevrons`): loft, scale mail (medium/heavy, cut by the pods'
///     keep-outs), `72 n` chevron vertices pointing up on the front in a virtual box of half
///     extents `(R + S, Sp / 2, R + S)` (stack span and raise rule as before), `lift = 2 t`, each
///     lower chevron outside the one above, lips of all but the topmost `k_emissive` (`12 (n -
///     1)`), then `buildTubeShell({a + R u, b, rear, R + S + t, 3/4, 8, t, -R, k_primary},
///     podKeepOuts(suit, shin bone))`; no `k_secondary` vertex;
///   - `k_foot`: as before;
///   - a left part's mesh is its right twin's mirrored in `x` (as before).
///   Deterministic: two calls give identical meshes.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildSuitMeshes(suit::SuitType suit);
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief ... (as before) and `clearance[s]`, `buildThrusterClearance(s,
///   k_thruster_flame_length_mm)` (animation/thruster_firing.hpp), which the 3D backend builds
///   once beside the meshes.
struct SuitMeshTable {
    // part_mesh, pod_mesh, socket_mesh as before
    std::array<unbound::ThrusterClearance, k_suits> clearance{};
};
```

`addThrusters` keeps its signature. Its Doxygen changes: each pod is aimed with `thrusterAim(meshes.clearance[suit], suit, index, wanted)` (in every suit model). The outlet disc and flame base are at `thrusterPodOutlet` (the cut-out floor) with the outlet radius. Everything else is as before.

## Acceptance criteria

Each criterion holds for every suit (light, medium, heavy) unless it names one.

1. No file under `src/unbound/physics`, `sync`, `net`, `server`, `client`, `replay` changes. `BodyProportions`, the firing table and carrier inputs in `k_suit_geometry_inputs` are byte-identical. No snapshot or map format change. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` are green, and `scripts/dependency-graph.sh --check` passes.
2. `k_armor_layouts` holds the table values of Design "Numbers". The `armorLayout` Doxygen relations are static_asserted. `PlateBand`, `plateBandValid`, `chest_scales`, `thigh`, `helmet_facets` no longer exist.
3. `armorReach` and `scaleMailCovers` meet their Doxygen.
4. `derivedThrusters` places `k_shoulder` and `k_shoulder_flank` at `(W + r, backpack_forward, backpack_top − r)`, and every other pod as before. The outboard static_assert holds.
5. `thrusterClearanceCell` / `thrusterClearanceCellCenter` meet their Doxygen. The centre round-trips for all 864 cells.
6. `exhaustClearsBody` and `buildThrusterClearance` meet their Doxygen, including mirror symmetry.
7. With `buildThrusterClearance(suit, 3000 mm)` (the drawn flame length) and the chest bone at rest:
   - For exhaust `(0, 0, −1)` (straight down) every `k_main`, `k_shoulder` and `k_shoulder_flank` pod fires.
   - For the back-up thrust case, exhaust `unit(0, 1, −2)` (forward and down), every `k_main`, `k_shoulder` and `k_shoulder_flank` pod fires (D4: "backwards upwards fires both the main thrusters down and the shoulder thrusters forward" remains).
8. With the same table: for the horizontal inward exhaust `(−σ, 0, 0)` no `k_shoulder` or `k_shoulder_flank` pod fires (its own cup blocks about 80° around it, more than the 45° cone).
9. `thrusterAim` meets its three cases: exactly `wanted` in a clear cell; the nearest clear cell's centre within `k_thruster_fire_cone`; exactly `thrusterIdleAxis` and dark otherwise.
10. `addThrusters` draws per its new Doxygen. The flame base radius equals the outlet radius (`0.6 r`).
11. `buildThrusterPod`, `thrusterPodOutlet`, `buildThrusterSockets` meet their Doxygen.
12. `buildChevron`, `buildSurfaceChevron`, `buildScaleMail`, `undersuitRings` meet their Doxygen.
13. `buildSuitMeshes` meets every clause of its Doxygen, in particular:
    - the full-girth undersuit (limb rings exactly the taper, torso rings front/back symmetric);
    - the `armorReach` envelope;
    - no scale vertex on the light;
    - scale mail on the medium's and heavy's seven kinds;
    - the hip at thigh girth;
    - the light's 2-chevron cap;
    - the emissive-lip counts;
    - the vertex cap.
14. The new scene script (below) and an updated `thruster_pods_a.sh` exist, run at 1280x720 and 1920x1080, and the art critic finds no hard artifact. Hard artifacts are: undersuit through a plate or scale, plates flickering inside each other, a pod inside the pack, a flame through the suit's pack, torso or head in the rest stance, a pod flame from anywhere but its cut-out. A flame brushing an edge, a limb or armour is not a hard artifact (D7).

## Test contract

General rules:
- Do not test tuning values: the scale size, thicknesses, counts in `k_armor_layouts`, 12 cells, 5 mm margin, 45°, 0.6/0.55, 24/12 segments, or `k_suit_mesh_vertex_max`'s value. Assert relations to the named constants.
- Delete tests that pin removed API or removed behaviour: wedge projection, `k_main_min_down_tilt`, `k_thruster_min_fire_cos`, `buildPlateBand`, `buildNozzle`, the inset envelope, the pull-back, the knee/thigh guard clearance, the lip-below rule, faceted dome/pod.
- Mesh tests use `1e-3` mm unless a clause states another tolerance.

- **`armorLayout` / `scaleMailCovers` / `armorReach`.**
  - Every suit: each static relation via the public fields.
  - `scaleMailCovers`: true for exactly the seven kinds, false for each other `BodyPartKind`.
  - `armorReach`: for every suit and every kind, equals the formula built from the layout's fields. The classes are: scale-covered with and without `scale_mail`; the plate kinds shin/chest (always), abdomen and shoulder (count 0 vs > 0, using light vs medium), forearm, other kinds 0.
- **`derivedThrusters`.**
  - For each suit row: shoulder/flank centres equal the formula from `bodyLandmarks` and the pod radius, and all other entries equal the previous formulas (mains, top, boots).
  - Synthetic `BodyProportions`/`ThrusterLayout` with 1 and with 2 shoulder pods per side.
- **`thrusterClearanceCell` family.**
  - Classes: each of the 6 faces (directions near ±x, ±y, ±z).
  - Boundaries: `u` exactly −1, 0 and +1 (`i` clamps to `N − 1` at +1); a tie `|x| = |y|` goes to x.
  - Scale invariance (×0.001, ×1000).
  - The centre round-trip for every cell; every centre is unit.
- **`thrusterFlameRadiusMm`.** `along` 0 gives `0.6 r`; `along = length` gives 0; past `length` clamps to 0; `length ≤ 0` gives `0.6 r`; it is linear in between.
- **`exhaustClearsBody`.**
  - The own-cup class: an exhaust 79° from `−idle` is false, 81° is decided by the body and the pods only. For the light's right shoulder pod, `(0, 0, −1)` is true and `(1, 0, 0)` is true.
  - The body class: the light's right main, exhaust `(0, 1, 0)` (forward, outside its own cup, into the abdomen), is false.
  - The mount class: the light's right main straight down is true although its ball touches the pack (the mount is tested on the axis only).
  - The other-pod class: the light's right main, exhaust `(−1, 0, 0)` toward its twin, is false.
  - Length monotonicity: clear at length L implies clear at every L' < L (spot-check 0, 500, 3000 mm on 50 directions).
  - Length 0 still tests the outlet sample.
  - Preconditions (index out of range, non-unit) are undefined; do not test them.
- **`buildThrusterClearance`.**
  - `pods` equals the suit's pod count, and entries past it are empty.
  - Bit equals `exhaustClearsBody` at the cell centre on 100 sampled cells per pod.
  - `nearest`: for a clear cell, itself. For a blocked cell, a clear cell such that no clear cell has a strictly larger centre dot (check on 50 blocked cells per pod against a brute-force scan). Entries past `pods` are `k_thruster_no_clear_cell`.
  - Mirror relation of `clear` for every pair and cell.
  - Determinism (two builds equal).
- **`thrusterAim`.** Use hand-made `ThrusterClearance` tables (the struct is plain data) for the three classes, plus the real tables for criteria 7 and 8.
  - Case 1: a clear cell gives `{wanted, true}` bit-exact; a non-unit wanted is returned unchanged.
  - Case 2 at the boundary: nearest centre at 44° fires along that centre; at 46° it gives `{idle, false}`.
  - Case 3: no clear cell at all gives `{idle, false}`.
  - Property on the real tables: every firing aim is within 45° of `wanted` and lies in a clear cell.
- **`buildChevron`.**
  - Empty-mesh classes: each non-positive input; `lift < 0`; `span` 0 and 1.
  - Vertex/triangle counts; exactly 12 lip vertices, all on the top face.
  - The inner-surface lower edge on the inscribed front (centre and ends); the upper edge exactly `lift` further out; outer = inner + `thickness` along z.
  - Bounds clause; mirror in x; `drop < 0` (pointing up).
- **`buildSurfaceChevron`.**
  - Empty classes.
  - 48 vertices / 24 triangles; 8 lip vertices on the trailing quads.
  - `N`-coordinates: inner exactly `lift · (−y / length)`, every vertex in `[0, lift + thickness]`.
  - The along extent is `[−length, 0]`, the across extent `±width/2`.
  - Mirror symmetry; hard-edged; closed per wing.
- **`buildScaleMail`.**
  - Empty classes: 1 ring, non-positive sizes, overlap < 0 and > 0.5.
  - Row count at the boundaries: `S < length` gives 0 rows, `S == length` gives 1, `S = length + p` gives 2.
  - Vertex count `48 · Σ n_i` on a straight circular tube and on a tapered one (compute `n_i` from the formula).
  - Radial bounds and the lower-row-outside relation on the straight tube.
  - Odd-row half offset.
  - A keep-out sphere removes exactly the scales touching it, in multiples of 48.
  - Mirror symmetry for rings in a plane.
  - No vertex has a tone other than `tone`.
- **`undersuitRings`.**
  - For every suit and part: emptiness by kind.
  - Limb/neck ring radii exactly the taper or `r`, perpendicular and centred.
  - Torso rings front/back symmetric.
  - Shared torso ring coincidence.
  - Ordering by decreasing height.
- **`buildThrusterPod` / `thrusterPodOutlet` / `buildThrusterSockets`.**
  - Pod: empty for radius ≤ 0; smooth ball normals; floor vertices `k_secondary` on the floor plane with normal +z; bounds; closed; outlet equals the floor centre and radius.
  - Sockets: per bone, empty for a bone without pods (e.g. the light's shins); shell radius and angle bounds; tone; one closed shell per pod.
- **`buildSuitMeshes`.**
  - Every clause, for every suit and part.
  - Undersuit prefix equals `buildLoft(undersuitRings)`.
  - Scale-mail segment equals `buildScaleMail` of the stated shape (medium/heavy), and the light has none.
  - Envelope against `armorReach`.
  - Hip radius `min(r, r_thigh)`.
  - Pauldron/cap counts against `shoulder_chevrons`.
  - Strap/band/ridge counts from the stated formulas.
  - Emissive counts.
  - Smooth vs. hard-edged per clause.
  - Mirror twins; determinism.
- **Smoke** (`src/unbound/animation/thruster_firing_test.cc`, deps on `physics:sim` test helpers allowed in the test target):
  1. For each suit, step a single jetting agent (jet held, no move) through the real `step()` for 30 ticks.
  2. Take `wanted = −normalized(debug.thrust_accel)` mapped into the rest chest bone.
  3. With `buildThrusterClearance(suit, 3000 mm)`, assert every main and every `k_shoulder`/`k_shoulder_flank` pod fires, and its exhaust is within 45° of `wanted` (exactly `wanted` where its cell is clear).

## Playtest steps

The orchestrator copies these into PLAYTEST.md. Settings: `./play`, defaults (`suit_model = mesh`), `roam` (team 0), third person (Z), each suit in turn, unless stated.

1. **On top, not thinner.** Stand, walk, crouch and stride with each suit.
   - Correct: legs, arms and shins as thick as in `suit_model = body` or thicker, with plates sitting on them. The light has bare upper arms and thighs, a 2-chevron shoulder cap, straps over the shoulders into a band across the upper breast, and a bare waist. The medium and heavy are covered in small overlapping chevron scales from neck to ankle (not on joints, hands, feet or helmet), with the chest cascade, 4-chevron pauldron, forearm hull and shin chevrons over the scales. On every stack the lower chevron sits further out with a thin glow along its upper edge.
   - Wrong: undersuit poking through scales or plates, a stack whose upper chevron is outside, plates flickering inside each other, a hip ball smaller than the thigh.
   - Over-corrected: the medium/heavy limbs look inflated (say which part and how much), or the scales read as noise at 10 m.
2. **Round things are round.** First person, look down at the forearms. Third person: the helmet from the front and side at 2 m, then the joints and the pods.
   - Correct: smooth silhouettes and smooth shading on the helmet dome, the joints and the orbs; plates crisp-edged.
   - Wrong: visible facets on the dome or the orbs.
3. **Pack and straps.** From behind and three-quarter: the pack reads as part of the suit (curved shell, a chevron spine, straps over the shoulders, pods in cups on its corners), not a box strapped on.
4. **Thrusters.** Jet straight up, then jet while moving each direction (W, A, S, D), dash, and the thrust-down key.
   - Correct:
     - Every orb turns its glowing cut-out away from the thrust, and the flame leaves the cut-out.
     - In the up case the mains and the shoulder pods (the heavy's flank pods) fire straight down past the pack and legs.
     - Jet + back (thrust back and up): the mains fire down-forward and the shoulder pods forward-down, as today.
     - A pod that cannot point at the wanted direction fires along the nearest free direction if it is within 45°, else stays dark at its rest direction.
     - A flame brushing an edge or a limb is accepted for now.
   - Wrong: a flame through the pack, torso or head in a standing pose; a flame not from the cut-out; a shoulder pod firing into the pack on a sideways jet.
   - Over-corrected: so many pods dark that the jetting suit no longer reads as jetting at 30 m (CSV "all main thrusters leave a visible trail").
5. **Clipping in motion.** Hand-over, steep aim up/down, ski crouch. Some clipping in extreme poses is accepted by the draft. Note any that is visible in normal play.
6. **Friend or foe.** A `tdm` match, a teammate and an enemy at 30 m and 50 m: tell them apart.
7. **Frame rate and start-up.** Host with 16 bots, all heavy if the loadout allows. Note the frame rate against `suit_model = body`, and whether start-up (to the first frame in 3D) is noticeably slower than before this plan. The heavy is ≈ 50 k vertices per suit, and the clearance table is built at start-up.

## Sequencing

Each step builds and keeps `tools/run_tests.sh` green. Tests that pin a contract this step replaces are updated or deleted in the same step. Run the depgraph check after steps 1 and 2. **Do not run in parallel with PLAN-ski-board-visuals** (both edit `addThrusters` and `entity_effects.hpp`): start after it has merged, and keep its `thrusterDemand` source.

1. **modelling.** `thruster.hpp` constants. `armor.hpp`: the new `ArmorLayout` with new and old fields side by side would break `suit_mesh.cpp` initialisers, so do this:
   - Add `scale_thickness`, `scale_mail`, `strap_band_rows`, `scaleMailCovers`, `armorReach` now.
   - Set the new values (light `shoulder_chevrons = 2`).
   - Keep `chest_scales`, `thigh`, `helmet_facets` until step 4. Relax their static_asserts to what still holds: light `chest_scales` stays true until step 4.
   - `derivedThrusters` shoulder/flank move and its static_assert.

   Builds alone. Mesh tests that pinned the light's zero shoulder chevrons are updated.
2. **animation.**
   - Add the new `:thruster_clearance` target and header.
   - In `thruster_firing.hpp`: cell functions, the new `exhaustClearsBody`, `buildThrusterClearance`, the new `thrusterAim`; delete the wedges; `thrusterFlameRadiusMm` reads `k_pod_outlet_radius_share`.
   - Same commit, so the tree builds: `SuitMeshTable::clearance`, built in `renderer3d_impl.cpp`, plus the `addThrusters` aim call and its Doxygen.
   - Update `thruster_firing_test.cc` and add the smoke test.
3. **render primitives.**
   - Constants (`k_loft_segments`, `k_sphere_rings`, pod constants, vertex cap).
   - `buildChevron` re-specified; existing callers pass `lift = 2t` with the stack order and lip flipped, so the inset suit still builds. Chevrons now sit on their virtual box and reach up to `3t` past it, so the same commit switches the `buildSuitMeshes` envelope clause and its test from "inside the primitive" to "within `armorReach`" (available since step 1).
   - Add `buildSurfaceChevron`, `buildScaleMail`.
   - The orb `buildThrusterPod`, `thrusterPodOutlet`, the cup `buildThrusterSockets`; delete `buildNozzle`, `NozzleShape`, `nozzleOutlet`; `addThrusters` places the outlet disc from `thrusterPodOutlet`.
4. **suit meshes on top.**
   - Add `undersuitRings`.
   - Rewrite `buildSuitMeshes` per its new Doxygen: full-girth undersuit; scale mail; plates on `S`; straps, band, ridge, pack shell; hip, knee, smooth dome and spheres.
   - Delete `PlateBandShape`, `buildPlateBand`, and the old `ArmorLayout` fields (`chest_scales`, `thigh`, `PlateBand`, `plateBandValid`, `helmet_facets`) with their static_asserts.
   - `suit_mesh_test.cc` rewritten against the new contract.
5. **scenes and art loop.**
   - Add `tools/scene_viewer/scenes/plate_second_pass_a.sh`. It covers each suit standing at 3.5 m from front, side, back and three-quarter (look at 0 ms, front camera), 1280x720 and 1920x1080. It adds a 1.5 m helmet close-up from front and side, and first person looking down at -60. The header comment carries "Correct/Wrong" from Playtest 1-3.
   - Update `thruster_pods_a.sh`'s expectations:
     - orbs in cups, shoulder/flank pods outboard firing straight down in the up case;
     - in back_up, the mains down and the shoulder pods forward, both firing;
     - pods beyond the 45° cone dark at their rest axis;
     - no flame through pack, torso or head; brushes accepted (D7).
   - Do not spend fix rounds on flame brushes (D7).
   - Run both. Fix art findings within the contracts above; contract changes go back to the planner.

## Open questions

None.

## Out of scope / follow-ups (for the orchestrator's ISSUES or backlog)

- A posed-body clearance or pod slew rate, if snapping or flames through posed limbs show in play.
- Joint armour (elbow/knee cops) — the draft's "joint armor+animation path".
- Thinner lips and a lower seam glow level (ISSUES Plate-redesign (a)), now that lips sit on upper edges.
- Pods vs carrier roots and stowed weapons (ISSUES Thruster-pods (a)).
- If the 50 k-vertex heavy hurts the Windows test machine: a scale-mail level of detail.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`armor.hpp` → `body.hpp` is inside `//unbound/modelling:suit`; new `animation:thruster_clearance` → `modelling:suit`).
- [x] Simulation invariants hold: nothing the sim reads changes (criterion 1).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
