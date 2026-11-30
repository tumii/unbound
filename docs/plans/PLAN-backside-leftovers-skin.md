# PLAN-backside-leftovers-skin: faction skin on every up-facing torso surface and on the heavy's anvil, no comb streaks on DEEP's ridge

Status: ready
Pair: art-ultra (the result is judged by how the skin reads; every rule below is still asserted by numbers)
Backlog source: docs/backlog/final-backside-redesign.md, "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float" (the series' art direction); umbrella docs/plans/PLAN-backside-leftovers.md, L1.
Concept sources: none (render look).
Closes: ISSUE 26-11-25-07 (anvil top bare), ISSUE 26-11-26-01 (DEEP heavy foot comb streaks).
Order: lands before PLAN-backside-leftovers-deep (both edit `src/unbound/render/suit_mesh.cpp`; never in parallel with it).

## Goal

The heavy's anvil top is a bare plateau and DEEP's heavy ridge shows its scales squeezed into comb streaks near the foot. Both come from one parametrisation fault: the torso skin is a ring about the down axis, so an up-facing face gets no pattern (the shader's end-cap fade), and on the heavy the anvil doubles the ridge's ring girth, compressing the pattern on the narrow stem and foot. The developer decided that every up-facing torso skin surface (yoke tops, chest tops, ridge ledges and the anvil top), on every suit and faction, gets a flat top mapping, the heavy's anvil gets flat per-face mapping, and DEEP's heavy ridge bakes its ring without the anvil.

## Scope

- In:
  - a new leaf `render/skin_plane` that classifies each mail triangle (ring, top, rear, side) and re-maps non-ring triangles flat onto copies of their vertices;
  - `spineAnvil(suit)` in `render/pack_ridge.hpp`: the anvil's half width, front and top, or nothing;
  - `bakeSkinRingFrom` in `render/suit_mesh.hpp`: a ring whose outline comes from a subset of vertices;
  - in `buildSuitMeshes`: DEEP's ridge ring on a suit with an anvil from the ridge's vertices below `T`; plane mapping on every mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) and on DEEP's ridge slot, the anvil box on `k_chest` and the ridge slot only;
  - the issue files and code links of 26-11-25-07 and 26-11-26-01.
- Out:
  - the shader (`render/shaders/entity.frag`, `entity.vert`): unchanged; the flat mapping is expressed in the existing vertex attributes;
  - down-facing faces (end caps, the foot's underside): they stay ring-mapped and draw plain and matte (decided in the foot-art step);
  - limb skin (arms, legs, boots, the CORE foot) and DEEP's armour plates;
  - the root sockets and the pauldron (PLAN-backside-leftovers-deep), tube stripes and the heavy's specular blobs (L2).

## Current state

- `bakeSkinRing(mesh, along)` (`src/unbound/render/suit_mesh.hpp:220`, body `suit_mesh.cpp:2361`): centre is the mean of all vertices across `along`, outline the mean radius per 72 angular bins, smoothed; `skin_girth_mm` its length, `skin_t_mm = dot(position, along)`, `skin_ring = (cos φ, sin φ)`. Reads vertex positions only (no indices).
- Torso skin: `buildSuitMeshes` (`suit_mesh.cpp:2750`) bakes each mailed part about `mailAxis` (`k_neg_y` for neck to pelvis, `suit_mesh.cpp` `mailAxis`), then `join_kinds` (`suit_mesh.cpp:2849`) joins neck..pelvis into one chain (`joinSkinChain`: shared girth, `skin_t_mm` continued). CORE (`k_grown_muscle`) uses `buildCoreSkinPartMesh`; its `k_chest` carries the spine ridge and the heavy's anvil (`render/core_muscle.hpp:387`).
- DEEP's ridge slot (`suit_mesh.cpp:2876-2884`): `buildDrawnSpineRidgeMesh(suit, chest_joint, inset)`, every vertex `mailTone(k_undersuit, k_neg_y)`, `bakeSkinRing(slot, k_neg_y)` over the whole slot (anvil included), then the arm pads appended.
- The shader (`render/shaders/entity.frag:219-230, 396-427`; `entity.vert:101-108`): `arc = n·cell·atan(ring)/τ`, `t = skin_t·n·cell/girth`, `n = skinRingCells(girth, cell)`; the pattern fades plain where `|n · axis|` runs from `k_skin_cap_fade_start` 0.5 to `k_skin_cap_fade_end` 0.85; `v_mail_axis` is `flat`, `v_around = cross(axis, normal)` and points toward increasing arc. Cells (`render/mail_pattern.hpp`): `k_mail_scale_width_mm` 50, `k_hex_cell_mm` 48, `k_skin_cell_mm` 10.
- The anvil: `topExtensionOutsideMm` (`pack_ridge.cpp:403`), box `|r| <= X`, `rear <= f <= G`, `T <= u <= U`, edges `2t`, from the private `AnvilBox{half_width, top, front}` (`pack_ridge.cpp:52, 165-183`); only the heavy has it (sockets off the ridge's top). `spineRidgeBounds` covers it grown by `2t` in `|right|` and `up`, `t` in front (`pack_ridge.hpp:267-278`).
- Measured, probe `generated/probe/backside-leftovers-deep-1/` (BASE ddf3091): per triangle the pattern's stretch `σ1 ≥ σ2` (singular values of d(arc, t)/d(surface), pattern mm per surface mm, plate-mail cell), over triangles with cap weight > 0.25, area fractions with `σ1 > 2`:

  | ridge (DEEP) | below `F` | `F..T` | girth |
  |---|---|---|---|
  | heavy, shipped ring | 0.240 | 0.406 | 741.9 |
  | heavy, outline from vertices below `T` | 0.000 | 0.028 | 362.7 |
  | medium, shipped | 0.000 | 0.062 | 340.3 |

  The heavy's anvil above `T` as shipped: 38 % of its visible area has `σ2 < 0.5` (plates drawn at twice their size); CORE heavy chest above `T`: 57 %. The anvil top draws plain (cap fade): `generated/sv/backside-anvil/t{1,2}_{empty,full}_top`.
- Issue links: `pack_ridge.hpp:92` (`\todo ISSUE 26-11-26-01`), `pack_ridge.hpp:332` (`\todo ISSUE 26-11-25-07`).

## Design

Modules: `render` only. New leaf target `//src/unbound/render:skin_plane` (`skin_plane.hpp`, `skin_plane.cpp`), deps `:entity_vertex`, `:mail_pattern` (for the `static_assert`s), `//unbound/modelling:frame_offset`, `//unbound/common:units`. New edges in `scripts/dependency_rules.txt`: `render:skin_plane -> render:entity_vertex`, `render:skin_plane -> render:mail_pattern`, `render:skin_plane -> modelling`, `render:suit_mesh -> render:skin_plane`. No new edge into `pack_ridge`.

The flat mapping in the existing attributes: a plane-mapped vertex has `skin_girth_mm = G = k_skin_plane_girth_mm = 1200` (engineering: a whole multiple of all three cells, 24·50, 25·48, 120·10, so `skinRingCells(G, cell)·cell == G` and the shader's `arc` equals the coordinate `a` modulo `G`, its `t` equals `skin_t_mm`), `skin_ring = (cos 2πa/G, sin 2πa/G)`, `skin_t_mm = t`. Per class (body point `b` of the vertex, `(right, forward, up)`):

| class | axis | `a` | `t` |
|---|---|---|---|
| `k_top` | `k_neg_z` | `b.right` | `-b.forward` |
| `k_rear` | `k_neg_y` | `b.right` | `-b.up` |
| `k_side` | `k_neg_y` | `b.forward` where `b.right >= 0`, else `-b.forward` | `-b.up` |

So `t = dot(b, axis)` (rows lap rearward on the top, down on rear and sides, as on the ring) and `a` increases along `cross(axis, normal)`, the shader's `v_around`, on each class's facing. A flat projection never stretches the pattern (`σ1 <= 1`) and compresses it by at most the face's tilt from the projection plane.

Classification by the triangle's face normal `n` (unit, mesh axes x right, y up, z forward): `k_top` where `n.y >= k_skin_top_min_up = cos 45°` (engineering: there the ring's cap fade and the top's leave the same 37 % of the pattern, so the seam is soft); else, inside the anvil box, `k_rear` where `|n.z| >= |n.x|`, `k_side` otherwise; else `k_ring`. The anvil box (body frame) is `|right| <= X + 2t`, `L.backpack_rear - 2t <= forward <= G + t`, `T <= up <= U + 2t` (`spineRidgeBounds`' anvil growth), passed for `k_chest` and the ridge slot only. A vertex shared by triangles of different classes is copied once per non-ring class (the ring keeps the original), so no triangle mixes two mappings (the shader interpolates the ring and takes the axis from the provoking vertex).

Order in `buildSuitMeshes`: bake and join as today; then, on a suit with `spineAnvil(suit)`, DEEP's ridge slot is baked with `bakeSkinRingFrom(slot, k_neg_y, below)`, `below` the slot's vertices whose body `up < T` (the measured row "outline from vertices below `T`"); then `planeMapSkin` on every mailed torso part with the part's rest joint, and on the ridge slot with the chest joint, before the arm pads are appended. Light and medium keep the ridge's whole-mesh ring.

### Public API sketch

`src/unbound/render/pack_ridge.hpp`, added (target `:pack_ridge`):

```cpp
/// \brief The heavy's anvil as `spineRidgeOutsideMm` builds it, body frame (mm): `half_width`
///   `X`, `front` `G`, `top` `U` (its rear is `L.backpack_rear`, its bottom `T =
///   L.backpack_top`).
struct SpineAnvil {
    double half_width = 0.0;
    double front = 0.0;
    double top = 0.0;
};

/// \brief The anvil of `suit`'s spine ridge, or nullopt on a suit without one (no arm socket
///   off the ridge's top: the light and the medium).
/// \pre `suit` valid.
/// \detail The same `X`, `G`, `U` as `spineRidgeOutsideMm`'s Doxygen defines. Consequences on a
///   suit with an anvil: `X > spineRidgeHalfWidthMm(suit, T)`, `U > T`, `G > L.backpack_rear`;
///   `(0, (L.backpack_rear + G) / 2, (T + U) / 2)` and `(X - 2t, (L.backpack_rear + G) / 2,
///   U - 2t)` lie inside `spineRidgeOutsideMm` unless a firable column or the helmet's sweep carves
///   them; `spineRidgeBounds(suit)` covers `|right| <= X + 2t`, `forward <= G + t`, `up <= U + 2t`
///   (`t = k_pack_shell_mm`). Pure, deterministic.
[[nodiscard]] std::optional<SpineAnvil> spineAnvil(suit::SuitType suit);
```

`src/unbound/render/skin_plane.hpp` (new; namespace `unbound::render3d`):

```cpp
// Flat skin mapping for mail triangles a ring about the part's axis cannot cover: up-facing
// faces, and the faces of a box-like block (the heavy's anvil). Pure; works on built meshes.

/// \brief The girth (mm) every plane-mapped vertex carries: a whole multiple of
///   `k_mail_scale_width_mm`, `k_hex_cell_mm` and `k_skin_cell_mm` (static_asserted), so the
///   shader's arc and row coordinates equal the plane's millimetres.
inline constexpr float k_skin_plane_girth_mm = 1200.0f;

/// \brief The least `up` component of a face normal that maps flat from above: cos 45°.
inline constexpr double k_skin_top_min_up = 0.70710678118654752;

/// \brief How a mail triangle maps its skin.
enum class SkinFace : std::uint8_t { k_ring, k_top, k_rear, k_side };

/// \brief An axis-aligned box in the body frame `(right, forward, up)`, mm, bounds inclusive.
struct SkinBox {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The class of a triangle with unit face normal `normal` (mesh axes `(x, y, z)` =
///   right, up, forward) and centroid `centroid` (body frame `(right, forward, up)`).
/// \pre `normal` unit within 1e-3.
/// \detail `k_top` when `normal[1] >= k_skin_top_min_up` (everywhere, box or not); else, when
///   `box` is set and holds `centroid` (bounds inclusive), `k_rear` when `|normal[2]| >=
///   |normal[0]|` and `k_side` otherwise; else `k_ring`. Pure.
[[nodiscard]] SkinFace skinFaceOf(std::array<double, 3> const& normal,
                                  std::array<double, 3> const& centroid,
                                  std::optional<SkinBox> const& box);

/// \brief `vertex` mapped flat for class `face`, its part's rest joint at `joint` (so its body
///   point is `b = (x + joint.right, z + joint.forward, y + joint.up)` of its mesh position).
/// \pre `face != SkinFace::k_ring`; `vertex.tone` has the mail bit (`mailAxisOf` set).
/// \detail With `G = k_skin_plane_girth_mm` and per class (axis, `a`, `t`): `k_top`
///   (`k_neg_z`, `b.right`, `-b.forward`); `k_rear` (`k_neg_y`, `b.right`, `-b.up`); `k_side`
///   (`k_neg_y`, `b.forward` when `b.right >= 0` else `-b.forward`, `-b.up`). The result has
///   the same position and normal, tone `mailTone(paletteToneOf(vertex.tone), axis)` with every
///   other tone bit of `vertex` kept, `skin_ring = (cos(2π a / G), sin(2π a / G))`,
///   `skin_girth_mm = G`, `skin_t_mm = t`. Consequences: `t` is `dot(b, axis)`; `a` grows along
///   `cross(axis, n)` for a normal `n` of the class's facing (`+y`, `-z`, `±x`); with
///   `skinRingCells(G, cell) * cell == G` for each of the three cells, the shader's arc is
///   `a` modulo `G` and its row coordinate is `t`. Pure.
[[nodiscard]] EntityVertex planeSkinVertex(EntityVertex const& vertex, SkinFace face,
                                           FrameOffsetMm joint);

/// \brief Maps every mail triangle of `mesh` (rest joint `joint`) that `skinFaceOf` does not
///   call `k_ring` flat, on copies of its vertices.
/// \detail For each triangle in index order whose three vertices have the mail bit and whose face
///   normal `cross(p1 - p0, p2 - p0)` is longer than 1e-9 (unit-scaled): `face =
///   skinFaceOf(unit normal, body centroid, box)`. A `k_ring` triangle is kept. Otherwise each of
///   its corners `i` is replaced by the index of `planeSkinVertex(mesh.vertices[i], face, joint)`,
///   one copy per distinct `(i, face)`, appended after the original vertices in the order of
///   first use (triangle order, then corner order). Original vertices stay in place and
///   unchanged, also where no triangle uses them any more. Triangles with a non-mail vertex and
///   degenerate triangles are kept. Consequences: index count and every triangle's corner
///   positions and normals unchanged; vertex count grows by the number of distinct `(i, face)`
///   pairs; no triangle mixes two classes or a ring and a flat vertex; every vertex of a
///   non-ring triangle has `skin_girth_mm == k_skin_plane_girth_mm`; on a non-degenerate flat
///   triangle the map from surface to `(arc, t)` has singular values at most 1 (+1e-3) and at
///   least `|n · d|`, `d` the projection direction (`+y` for `k_top`, `+z` for `k_rear`, `+x` for
///   `k_side`); a mesh without mail is returned unchanged. Deterministic.
void planeMapSkin(EntityMeshData& mesh, FrameOffsetMm joint, std::optional<SkinBox> const& box);
```

`src/unbound/render/suit_mesh.hpp`, added next to `bakeSkinRing`:

```cpp
/// \brief `bakeSkinRing(mesh, along)` with the centre and the outline taken from `outline`'s
///   vertex positions instead of `mesh`'s, then every vertex of `mesh` given its ring from that
///   outline (its angle about that centre).
/// \pre `outline` holds at least one vertex.
/// \detail `bakeSkinRingFrom(m, a, m.vertices)` equals `bakeSkinRing(m, a)` bit for bit. An
///   outline of no extent across `along` leaves `mesh` unchanged. Pure in `mesh`'s other fields.
void bakeSkinRingFrom(EntityMeshData& mesh, MeshAxis along, std::span<EntityVertex const> outline);
```

`buildSuitMeshes` Doxygen (`suit_mesh.hpp`): the Skin clause, the `k_backpack` `k_scale_plates` clause and the `k_grown_muscle` block change to:
- every mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`), after the chain join, is `planeMapSkin(base, joint, box)`, `joint` its bone's rest joint, `box` the anvil box (below) on `k_chest` and nullopt otherwise; the mail tone of a ring vertex stays `mailTone(k_undersuit, k_neg_y)`, a flat vertex's is `planeSkinVertex`'s;
- DEEP's ridge slot: tones as today; on a suit with `spineAnvil(suit)` the ring is `bakeSkinRingFrom(slot, k_neg_y, below)`, `below` the slot vertices with body `up < L.backpack_top`; else `bakeSkinRing(slot, k_neg_y)`; then `planeMapSkin(slot, chest_joint, box)`; then the arm pads, as today;
- the anvil box: `{(-(X + 2t), L.backpack_rear - 2t, T), (X + 2t, G + t, U + 2t)}` from `spineAnvil(suit)`, `t = k_pack_shell_mm`, nullopt on a suit without an anvil;
- the "No other vertex has the mail bit" clause and the vertex cap `k_suit_mesh_vertex_max` hold as before (the copies are mail vertices of covered parts).

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/pack_ridge.hpp` | `//src/unbound/render:pack_ridge` | 61 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 44 |
| `render/skin_plane.hpp` (new) | `//src/unbound/render:skin_plane` | 1 (suit_mesh) + its test |

No header the whole tree includes. Files: `pack_ridge.hpp`, `pack_ridge.cpp`, `skin_plane.hpp`, `skin_plane.cpp`, `suit_mesh.hpp`, `suit_mesh.cpp`, `src/unbound/render/BUILD.bazel`, `scripts/dependency_rules.txt` (8), one module. About 60 to 90 coder turns plus the art rounds.

### Derived data

- Uploaded suit meshes are built at start-up: nothing baked to disk. No snapshot, wire or kernel change.
- Tests that pin the old composition change (tester): `suit_mesh_test` `ThePackBaseIsTheRidgeThenTheSockets` and `CoveredPartsCarryTheMailToneOnExactlyTheirUndersuit` (every ridge vertex `k_neg_y`), and any core-muscle or skin-chain test that compares torso vertex counts or rings to a fresh bake.
- `docs/status/presentation.md` sentence "the three skin patterns ... fade plain on end caps" and "DEEP's ridge ... carries its scale rows on one skin ring": orchestrator writeback.

## Acceptance criteria

1. `spineAnvil(k_heavy)` is set and `spineAnvil(k_light)`, `spineAnvil(k_medium)` are nullopt (`pack_ridge` test).
2. `skin_plane_test` covers every `skinFaceOf` class boundary and the `planeSkinVertex` / `planeMapSkin` consequences in the sketch.
3. On every suit and faction, no mailed torso triangle and no DEEP ridge triangle with face normal `up >= k_skin_top_min_up` keeps a ring vertex: each such triangle's vertices have `skin_girth_mm == k_skin_plane_girth_mm` and axis `k_neg_z` (`suit_mesh_test`).
4. Heavy, CORE `k_chest` and DEEP ridge slot: every mail triangle whose centroid lies in the anvil box is flat-mapped (`suit_mesh_test`).
5. DEEP heavy ridge slot, ring-mapped mail triangles (girth not `G`) with cap weight `1 - smoothstep(0.5, 0.85, |n · (0, -1, 0)|) > 0.25`: the area share with `σ1 > 2` is at most 0.02 below `F` and at most 0.05 between `F` and `T` (measured 0.000 and 0.028; shipped 0.240 and 0.406) (`suit_mesh_test`).
6. Light and medium DEEP ridge rings: the ring-mapped vertices' `skin_ring`, `skin_girth_mm` and `skin_t_mm` equal `bakeSkinRing(slot, k_neg_y)`'s (`suit_mesh_test`).
7. `bakeSkinRingFrom(m, a, m.vertices)` equals `bakeSkinRing(m, a)` bit for bit (`suit_mesh_test`).
8. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` pass; the two issue files and their `\todo` links are gone.
9. Shots (art critic, see Playtest's shot list) show the anvil top carrying CORE's pebbles and DEEP's scales on the heavy (both factions, empty and full stows), and DEEP heavy's foot rows reading as down-lapping scales with no streak or glint larger than a scale.

## Test contract

- `spineAnvil`: per suit presence (criterion 1); on the heavy the stated consequences (`X` past the ridge's top half width, `U > T`, `G > rear`, the two inside points unless carved, the bounds' cover). Not tested: the values of `X`, `G`, `U`.
- `skinFaceOf` (`skin_plane_test`): classes `k_top` / rear / side / ring; boundaries one unit (1e-6) either side of `normal[1] == k_skin_top_min_up`; `|n.z| == |n.x|` gives `k_rear`; a centroid on a box face counts as inside; nullopt box never gives rear or side; a top normal inside the box is `k_top`.
- `planeSkinVertex`: each class's axis, `t == dot(b, axis)`, `a` from the ring angle modulo `G`; position, normal and the palette index and non-axis tone bits unchanged; arc direction equals `cross(axis, n)` for a class-facing normal (sign check by a small step in `a`). Precondition violations (ring class, non-mail vertex) are undefined: not tested.
- `planeMapSkin`: synthetic meshes (a box of 12 triangles, all mail; a mixed mesh with a non-mail triangle; a degenerate triangle): index count unchanged; corner positions unchanged; vertex count `= original + distinct (i, face)`; no triangle mixes classes; non-mail and degenerate triangles untouched; the singular-value bounds on each flat triangle; determinism (two runs equal).
- `bakeSkinRingFrom`: criterion 7; an outline of a subset changes the girth to the subset's (a tall mesh whose upper half is twice as wide: the girth from the lower half is the lower half's).
- `buildSuitMeshes`: criteria 3 to 6 for every suit and the three factions; the stretch metric of criterion 5: per triangle with corners `P_k`, `arc_k = n·cell·atan2(ring.y, ring.x)/(2π)` unwrapped to corner 0 by the period `n·cell`, `t_k = skin_t·n·cell/girth`, `n = skinRingCells(girth, k_mail_scale_width_mm)`, cell `k_mail_scale_width_mm`; the Jacobian on the triangle's own 2D frame and its singular values; area-weighted shares; triangles under 0.25 mm² skipped. Existing clauses (vertex cap, unit normals, winding, clearances) keep holding.
- Smoke: `buildSuitMeshes(k_heavy, factionStyle(k_deep).mesh)` and `(..., k_core)`: the anvil top's triangles (box, `n.y >= 0.9`) all flat-mapped with axis `k_neg_z`.
- Do not test: `k_skin_plane_girth_mm`'s value beyond its multiples, the measured shares' exact values, vertex counts.

## Playtest steps

`P-REN-140` Skin on top faces and the anvil (stills: the art-critic shots below). `./play`, `suit_model = mesh`, 1280x720 then 1920x1080, third person.
1. Heavy, CORE then DEEP, sword and pistol, then a full loadout: look down on the anvil from above-behind at 1.5 m and from the side. Correct: CORE's pebbles and DEEP's scales cover the anvil's top face and run over its rear edge; a soft seam along the rounded edges. Wrong: a smooth plateau; scales stretched into stripes across the top. Over-corrected: a hard bright line along every edge.
2. Every suit, each faction: look down over a shoulder at the yoke and chest tops beside the neck. Correct: the faction skin continues over the shoulder tops. Wrong: a plain band where the surface turns up.
3. DEEP heavy, from behind and from the rear quarter at 0.9 m, at the stow floor and the foot. Correct: the scale rows lap down evenly; no vertical comb streaks, no white glint larger than a scale between the foot's brim plates. Wrong: the streak patch under the lower launcher.
Not photographed: the moving view (seams crawling while turning).

Art-critic shot list (scene viewer, `--at 200 --slot 1 --suit-model mesh --camera free --camera-frame body`): the `t{1,2}_{empty,full}_top` and `_quarter` cameras of `generated/sv/backside-anvil/shots.sh`; `g2_heavy_foot` and a close `--camera-at 300,-600,1300 --look-at 40,-160,1220 --size 1920x1080` heavy DEEP; a shoulder-top shot per suit and faction `--camera-at 300,-300,<shoulder up + 400> --look-at 150,-40,<shoulder up>`.

## Sequencing

1. `pack_ridge`: `SpineAnvil`, `spineAnvil` (declaration, Doxygen, body from the cached spine model's `AnvilBox`); delete the `\todo ISSUE 26-11-26-01` and `\todo ISSUE 26-11-25-07` lines (`pack_ridge.hpp:92`, `:332`) in the same edit, so the 61 dependents rebuild once. Builds alone.
2. `skin_plane` leaf: header, source, BUILD target, `dependency_rules.txt` lines. Builds alone (nothing uses it yet).
3. `suit_mesh`: `bakeSkinRingFrom` (header and body; `bakeSkinRing` becomes `bakeSkinRingFrom(mesh, along, mesh.vertices)`), then the `buildSuitMeshes` changes and Doxygen; BUILD dep on `:skin_plane`.
4. Shots for the art critic (list above); tune only `k_skin_top_min_up` if the critic asks, keeping criteria 3 to 5.
5. Orchestrator: delete `docs/issues/low-26-11-25-07-anvil-top-bare.md` and `docs/issues/low-26-11-26-01-deep-heavy-foot-scale-streaks.md`; P-REN-132's "known on the heavy" note goes.

Not in parallel with PLAN-backside-leftovers-deep (shared `suit_mesh.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The stretch premise carries probe results (`generated/probe/backside-leftovers-deep-1/`, BASE ddf3091, sanity lines passed); derived data listed.
- [x] Playtest ID free (P-REN-140); no scene-viewer times off the 10 ms grid; no "with tests".
- [x] New edges listed; no include cycle (`skin_plane` reaches no render target but `entity_vertex`, `mail_pattern`).
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
