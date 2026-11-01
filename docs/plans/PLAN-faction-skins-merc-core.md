# PLAN-faction-skins-merc-core: MERC hex lattice, CORE rough skin, undersuit colours

Status: ready
Pair: normal
Backlog source: developer brief of the faction series, quoted in `PLAN-faction-style-axis.md` "Developer brief"; the part this plan implements:
> Under suit:
> Each in its fraction color, merc has hex marking (like current armor scales, but dark red lines)
> • CORE: no plates but muscle shapes with rough skin texture; ...

Developer decisions (planning session): CORE and MERC undersuits in their full team colour (no darkening); DEEP keeps today's darker shade. MERC's hex lines are crimson (the effect colour) and glow. The CORE muscle shapes themselves are `PLAN-faction-armour-core`; this plan gives CORE's undersuit the rough skin and states how a muscle mesh takes it on.
Concept sources: `docs/background/merc.md` "Undersuit. A lattice of hexagonal cells with glowing seams shows between the plates", colours "Secondary Crimson #B82132"; `docs/background/core.md` "Surfaces. Slick, almost wet and glistening", "Undersuit. Thin, skin-tight, glistening slate-blue nanomaterial"; `docs/background/deep.md` "Undersuit ... dull dark grey, a shade darker than the plates"; `docs/background/suit.md` "Undersuit ... Colour per faction". Concept art `docs/art/merc/merc_medium_suit_draft.png` (white cells, red lines), `docs/art/core/core_medium_suit_draft.png` (pebbled skin).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Series: item 2b of the faction series (`PLAN-faction-style-axis.md` "The faction series"). Depends on `PLAN-faction-style-axis` and `PLAN-faction-skins` (2a: `SkinPattern`, `skinPatternSwitch`, `drawPatternOf`, `SuitMeshDraw::skin`, the plate mail).

## Goal

Each faction's undersuit reads as its own: MERC a bone-white lattice of puffy hexagonal cells with glowing crimson seams, CORE a glistening slate-blue pebbled skin, DEEP the plate mail of 2a in its darker shade.
With it the light MERC stops reading half grey (P-MERC-01 "Known"), and the factions tell apart at a glance even where no plate covers the body.

## Scope

- In:
  - `SkinStyle` and `SkinPattern` gain `k_hex_lattice` and `k_rough_skin`; `factionStyle` rows: MERC `k_hex_lattice`, CORE `k_rough_skin`, DEEP `k_plate_mail`.
  - CPU statements `hexLatticeAt` and `roughSkinAt` (+ the shared cell hash) in `mail_pattern.hpp`, mirrored in `entity.frag` (regenerated `.spv`); `MailSample` gains `tilt_around` and `seam`.
  - Coverage: the hex lattice and the rough skin cover every class (the light included) on the `scaleMailCovers` parts; the plate mail keeps today's coverage (`ArmorLayout::scale_mail`).
  - Undersuit colour per skin: `undersuitToneScale`, `suitBodyPalette`; the suit body draws (`addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody`) and death debris use it.
  - Death debris draws its pieces' pattern.
  - The rule by which a later armour mesh (CORE's muscles) takes the faction's skin.
- Out (non-goals and follow-ups):
  - Muscle geometry and CORE's bioluminescent stripes (`PLAN-faction-armour-core`); MERC plates and their glow (`PLAN-faction-armour-merc`).
  - Colours of robot arms and thrusters (`addArm`, `addCarrierArms`, `addThrusters` keep `suitMeshPalette` with today's darkening; the arms and thruster plans decide theirs).
  - Hands, helmets, joints: they keep their tones; the CORE and MERC undersuit tone they carry becomes the full team colour through the palette (decided with the colours above).
  - `body` and `capsule` models, the 2D view, the `mannequinPalette`.
  - The ISSUE 26-09-28-06 visor colour role.

## Current state

After 2a:
- `render/mail_pattern.hpp`: `SkinPattern {k_none = 0, k_plate_mail = 1}`, `skinPatternSwitch`, `drawPatternOf(SkinStyle)`, `MailSample {shade, tilt}`, `mailPatternAt` (plate mail), the `k_mail_*` constants.
- `render/shaders/entity.frag`: branches on `int(view.w + 0.5)`; the plate-mail fragment takes `palette[0].rgb * k_mail_primary_shade * shade`, tone 0's highlight, no emissive; normal leaned along `v_mail_axis` (world, unit; zero off mail vertices).
- `render/faction_style.hpp`: `SkinStyle {k_plate_mail}`; every row `FactionStyle{}`.
- `render/suit_mesh.cpp` ~1706: `if (layout.scale_mail && scaleMailCovers(part.kind))` every anatomy undersuit vertex gets `mailTone(k_undersuit, mailAxis(part, joint))`. `buildSuitMeshes(suit, style)` documents it in its `\brief` "Scale mail:" clause; `suit_mesh_test.cc` ~2661-2704 pins it.
- `render/entity_visual_tuning.hpp` (`:entity_visual_tuning`, 52 dependents): `k_undersuit_tone_scale = 0.5`, `suitMeshPalette(armor, identity, effect)` (undersuit = armor RGB times the scale), `mannequinPalette`.
- `render/entity_shader_uniforms.hpp`: `k_suit_lighting` (`tone_specular` primary 0.35, secondary 0.30, undersuit 0, emissive 0; shininess 24).
- `render/entity_effects.cpp`: `addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody` (~1403, ~1430, ~1457) pass `suitMeshPalette(armor_color, body_color, effect_color)` and `draw.skin`; every body draw has glow `k_glow_peak_suit_seam`.
- `render/debris.cpp` ~212: `spawnDebris` stores `palette = suitMeshPalette(armor, body, effect)`; `DebrisPiece::faction` (axis plan); `addDebris` draws base and armour without a pattern. `debris_test.cc` ~572 builds the expected palette.
- STATUS "Rendering 3D" (mail line); PLAYTEST P-REN-02, P-REN-05, P-REN-07 ("undersuit matte"), P-MERC-01.

## Design

- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- Module: render only. Files: `faction_style.hpp` (+ test), `mail_pattern.hpp/.cpp` (+ test), `shaders/entity.frag` + `.spv`, `entity_shader_uniforms.hpp` (doc), `entity_visual_tuning.hpp`, `suit_mesh.hpp/.cpp` (+ `suit_mesh_test.cc`), `entity_effects.hpp/.cpp`, `debris.hpp/.cpp` (+ `debris_test.cc`), `BUILD.bazel`. New edges: `:entity_visual_tuning -> :faction_style`, `:suit_mesh -> :mail_pattern` (both leaves; no cycle).
- One parametrisation for every pattern, the plate mail's: `t = dot(p, a)` along the mail axis, `arc` around it (steps 1 of `mailPatternAt`), the planar point `q = (arc, t)` in mm.
- Hex lattice (MERC): pointy cells of across-flats `H = k_hex_cell_mm`, centres on the lattice spanned by `(H, 0)` and `(H/2, H sqrt(3)/2)` in `q`. The offset `g` from the nearest centre: with `r = (H, H sqrt(3))`, `h = r / 2`, `g1 = mod(q, r) - h`, `g2 = mod(q - h, r) - h` (`mod` the floored remainder, per component), `g` the shorter of the two (`g1` on a tie). Distance to the cell's border `d = H/2 - max(|g.x|, |g.x|/2 + |g.y| sqrt(3)/2)`, in `[0, H/2]`. `seam = 1 - smoothstep(0, k_hex_half_line_mm, d)`; `shade = mix(k_hex_bevel_shade, 1, smoothstep(0, k_hex_bevel_mm, d))`; with `lean = k_hex_tilt (1 - smoothstep(0, k_hex_bevel_mm, d))` and `u = g / |g|` (zero at the centre): `tilt = lean u.y`, `tilt_around = lean u.x` (each cell bulges: its rim leans outward). Fade: footprint `max(fwidth(t / H), fwidth(arc / H))`, `w` as the plate mail's (`k_mail_fade_start`, `k_mail_fade_end`); result `{mix(1, shade, w), w tilt, w tilt_around, mix(k_hex_far_seam_share, seam, w)}` with `k_hex_far_seam_share = 2 k_hex_half_line_mm / (H / 2)` (the share of a cell's area within half a line of its border, to first order), so a far suit keeps the lattice's average hue without shimmer.
- Rough skin (CORE): the same hex lattice with `H = k_skin_cell_mm` gives each pebble a centre offset `g` and border distance `d`; the pebble's integer cell indices `(col, row) = (round(2 c.x / H), round(c.y / (H sqrt(3) / 2)))` of its centre `c = q - g`; `b = k_skin_bump_min + (1 - k_skin_bump_min) skinHashUnit(skinCellHash(col, row))` its height share; `lean = k_skin_tilt b min(1, |g| / (H / 2))`, `tilt = lean u.y`, `tilt_around = lean u.x`; `shade = 1 - k_skin_crevice_shade (1 - smoothstep(0, k_skin_crevice_mm, d))`; `seam = 0`. Fade as the hex lattice's with `H = k_skin_cell_mm`, far result `{1, 0, 0, 0}`.
- Cell hash, identical on CPU (`std::uint32_t`, wrapping) and GPU (`uint`): `h = uint(col) * 0x8da6b343u + uint(row) * 0xd8163841u; h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15`; `skinHashUnit(h) = float(h >> 8) / 16777215` in `[0, 1]`. A negative `col` or `row` converts by two's complement on both sides.
- Fragment terms in `entity.frag` (a mail-bit fragment of a draw with that pattern; everything else as today):
  - `k_hex_lattice`: colour `mix(palette[2].rgb * shade, palette[1].rgb, seam)` (undersuit tone, then the effect colour on the seam), alpha `palette[2].a`; normal leaned `k_mail_tilt`-style by `tilt` along `v_mail_axis` and by `tilt_around` along `cross(v_mail_axis, n)` normalised (no lean when shorter than 1e-3); highlight of tone 0 (`tone_specular[0]`) times `1 - seam`; emissive `hue(palette[1]) * glow.x * k_hex_seam_glow_share * seam` (independent of `tone_glow`; `glow.x` is the body draws' `k_glow_peak_suit_seam`, 0 with emissives off).
  - `k_rough_skin`: colour `palette[2].rgb * shade`, alpha `palette[2].a`; normal leaned as the hex lattice's; highlight `tone_specular[0] * k_skin_specular_gain`; no emissive.
  - `cross(v_mail_axis, n)` is the arc direction up to its sign; both patterns are point-symmetric about each cell centre, so the sign does not show. The CPU's `tilt_around` is positive toward increasing `arc`.
  - The shader computes only the draw's selected pattern (a branch on the uniform `view.w`), before testing the vertex's mail bit, so `fwidth` stays in uniform control flow.
- Constants (in `mail_pattern.hpp`, mirrored in `entity.frag`; all engineering, confirmed by the playtest):
  - `k_hex_cell_mm = 48` (across flats; about three cells across the medium's thigh front, as in the MERC draft), `k_hex_half_line_mm = 1.5` (a 3 mm line, as wide as the plate mail's seams), `k_hex_bevel_mm = 6`, `k_hex_bevel_shade = 0.8`, `k_hex_tilt = 0.3`, `k_hex_seam_glow_share = 0.6` (below the plate lips' glow, so the lattice reads as texture, not as lights).
  - `k_skin_cell_mm = 10` (pebbles that read at 1.5 m and are flat by 5 m through the fade), `k_skin_bump_min = 0.4`, `k_skin_tilt = 0.45`, `k_skin_crevice_mm = 1.5`, `k_skin_crevice_shade = 0.35`, `k_skin_specular_gain = 1.6` (glistening: above the plates' highlight).
- Coverage: `skinOnSuit(skin, layout_scale_mail)`; in `buildSuitMeshes` the condition `layout.scale_mail && scaleMailCovers(part.kind)` becomes `skinOnSuit(style.skin, layout.scale_mail) && scaleMailCovers(part.kind)`. The tone and axis rule is unchanged.
- How another mesh takes the skin (for `PLAN-faction-armour-core`): a vertex drawn with the faction's pattern is a mail-tone vertex `mailTone(MeshTone::k_undersuit, axis)`, `axis` the signed mesh axis its rows run along (the limb's rest direction, `k_neg_y` on the torso, as `mailAxis`); armour draws carry the faction's pattern whenever the armour layer is drawn (2a's `SuitMeshDraw::skin` rule), so a muscle vertex toned this way is drawn as CORE's skin, in the undersuit colour.
- Colours: `undersuitToneScale(skin)`: `k_undersuit_tone_scale` for `k_plate_mail`, 1 for `k_hex_lattice` and `k_rough_skin`. `suitBodyPalette(armor, identity, effect, skin)`: `suitMeshPalette` with the undersuit entry `armor` RGB times `undersuitToneScale(skin)` (alpha kept). `addSuitBody`, `addFirstPersonArms`, `addFirstPersonBody` pass `suitBodyPalette(armor_color, body_color, effect_color, factionStyle(meshes.faction).mesh.skin)` for `k_mesh`. `spawnDebris` stores `palette = suitBodyPalette(armor, body, effect, factionStyle(piece faction).mesh.skin)`. DEEP's palette equals today's `suitMeshPalette`.
- Debris: `addDebris` passes `drawPatternOf(factionStyle(piece.faction).mesh.skin)` on a piece's base and armour draws with `model == k_mesh` (debris always draws its armour), `k_none` otherwise.

### Public API sketch

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief The pattern on a suit's undersuit (render/mail_pattern.hpp). `k_plate_mail`: DEEP's
///   staggered rounded plates (`mailPatternAt`), on suits whose layout has `scale_mail`.
///   `k_hex_lattice`: MERC's hexagonal cells with glowing seams in the effect colour
///   (`hexLatticeAt`), every suit. `k_rough_skin`: CORE's glistening pebbled skin (`roughSkinAt`),
///   every suit. Each on the parts `scaleMailCovers` names (`skinOnSuit`).
enum class SkinStyle : std::uint8_t { k_plate_mail, k_hex_lattice, k_rough_skin };

/// \brief (factionStyle, changed) `faction`'s style row: `FactionStyle{}` with `mesh.skin`
///   `k_hex_lattice` for `k_merc`, `k_rough_skin` for `k_core`, `k_plate_mail` for `k_deep`. Pure.
[[nodiscard]] constexpr FactionStyle factionStyle(Faction faction);
```

```cpp
// src/unbound/render/mail_pattern.hpp (changed and added)
/// \brief ... `k_hex_lattice`: `hexLatticeAt`. `k_rough_skin`: `roughSkinAt`.
enum class SkinPattern : std::uint8_t { k_none = 0, k_plate_mail = 1, k_hex_lattice = 2,
                                        k_rough_skin = 3 };

/// \brief (changed) `skin`'s draw pattern: the `SkinPattern` of the same name. Never `k_none`.
[[nodiscard]] constexpr SkinPattern drawPatternOf(SkinStyle skin);

/// \brief Whether a suit whose layout has `layout_scale_mail` wears `skin` at all:
///   `layout_scale_mail` for `k_plate_mail`; true for `k_hex_lattice` and `k_rough_skin`. Pure.
[[nodiscard]] constexpr bool skinOnSuit(SkinStyle skin, bool layout_scale_mail);

/// \brief One sample of a skin pattern: `shade` multiplies the pattern's base colour, `tilt`
///   weights the normal's lean along the rows' axis, `tilt_around` its lean around the part
///   (positive toward increasing arc), `seam` the share of the seam colour (and its glow).
struct MailSample {
    float shade = 1.0f;
    float tilt = 0.0f;
    float tilt_around = 0.0f;
    float seam = 0.0f;
};
// mailPatternAt: unchanged definition; its result has tilt_around == 0 and seam == 0.

/// \brief The hash of pebble cell `(col, row)`: the integer mix in the plan's Design, on
///   wrapping `std::uint32_t` (two's complement for negative inputs), the same bits the shader
///   computes. Pure.
[[nodiscard]] constexpr std::uint32_t skinCellHash(std::int32_t col, std::int32_t row);

/// \brief `hash`'s top 24 bits as a share in `[0, 1]`: `(hash >> 8) / 16777215`. Pure.
[[nodiscard]] constexpr float skinHashUnit(std::uint32_t hash);

/// \brief The MERC hex lattice at model-space point `point_mm` whose rows run along `along`, for
///   a footprint of `footprint` cells per pixel. The written definition of the shader's
///   `k_hex_lattice` term.
/// \pre `footprint >= 0`; `point_mm` finite.
/// \detail `t`, `arc` as `mailPatternAt`'s step 1; `q = (arc, t)`; `H = k_hex_cell_mm`; `g`, `d`,
///   `seam`, `shade`, `tilt`, `tilt_around` and the fade as the plan's Design states them (copy
///   that text into the header). Consequences:
///   - `0 <= seam <= 1`, `k_hex_bevel_shade <= shade <= 1`, `|tilt|, |tilt_around| <= k_hex_tilt`;
///   - a cell centre (`g = 0`) gives `{1, 0, 0, 0}` at full detail; a point on a cell border
///     (`d = 0`) gives `seam = 1` at full detail;
///   - `footprint >= k_mail_fade_end` gives `{1, 0, 0, k_hex_far_seam_share}`;
///     `footprint <= k_mail_fade_start` the full pattern;
///   - translating `q` by a lattice vector (`(H, 0)` or `(H/2, H sqrt(3)/2)`) gives the same
///     sample (away from the branch cut and float rounding at cell borders);
///   - point symmetry about a cell centre: `q = c + g` and `c - g` give the same `shade` and
///     `seam` and opposite `tilt` and `tilt_around`.
///   Pure, deterministic.
[[nodiscard]] MailSample hexLatticeAt(std::array<float, 3> const& point_mm, MeshAxis along,
                                      float footprint);

/// \brief The CORE rough skin at model-space point `point_mm` whose rows run along `along`, for a
///   footprint of `footprint` cells per pixel. The written definition of the shader's
///   `k_rough_skin` term.
/// \pre `footprint >= 0`; `point_mm` finite.
/// \detail The hex lattice of `H = k_skin_cell_mm`; each cell a pebble whose height share `b`
///   comes from `skinCellHash` of its cell indices; `tilt`, `tilt_around`, `shade` and the fade as
///   the plan's Design states them (copy that text into the header). Consequences:
///   - `seam == 0`; `1 - k_skin_crevice_shade <= shade <= 1`; `|tilt|, |tilt_around| <=
///     k_skin_tilt`;
///   - a pebble's centre gives no lean; two points at the same offset from the centres of two
///     pebbles of different hash lean by amounts in the ratio of their `b`;
///   - `footprint >= k_mail_fade_end` gives `{1, 0, 0, 0}`;
///   - deterministic, and the same at every call for the same point (no state).
///   Pure.
[[nodiscard]] MailSample roughSkinAt(std::array<float, 3> const& point_mm, MeshAxis along,
                                     float footprint);
// plus the constants of the Design's "Constants" list, each with a \brief.
```

```cpp
// src/unbound/render/entity_visual_tuning.hpp (added)
/// \brief The share of the armour colour a suit's undersuit tone takes under skin `skin`:
///   `k_undersuit_tone_scale` for `k_plate_mail` (DEEP: a shade darker than the plates), 1 for
///   `k_hex_lattice` and `k_rough_skin` (MERC, CORE: the full team colour). Pure.
[[nodiscard]] constexpr double undersuitToneScale(SkinStyle skin);

/// \brief The four-tone palette of a suit body drawn with skin `skin`: `suitMeshPalette(
///   armor_color, identity_color, effect_color)` with its `k_undersuit` entry `armor_color`'s RGB
///   times `undersuitToneScale(skin)` (alpha kept). Equals `suitMeshPalette` for `k_plate_mail`.
///   Pure.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> suitBodyPalette(SDL_FColor armor_color,
                                                                  SDL_FColor identity_color,
                                                                  SDL_FColor effect_color,
                                                                  SkinStyle skin);
```

```cpp
// src/unbound/render/suit_mesh.hpp (buildSuitMeshes \brief, "Scale mail:" clause, changed)
///   Skin: with `skinOnSuit(style.skin, A.scale_mail) && scaleMailCovers(kind)`, every vertex of
///   the part's anatomy undersuit ... has tone `mailTone(k_undersuit, axis)` (axis rule unchanged).
///   No other vertex has the mail bit, and none on a suit for which `skinOnSuit` is false.
```

```cpp
// src/unbound/render/entity_effects.hpp (addSuitBody, addFirstPersonArms, addFirstPersonBody,
// addDebris docs): `suitMeshPalette(armor_color, body_color, effect_color)` becomes
// `suitBodyPalette(armor_color, body_color, effect_color, factionStyle(meshes.faction).mesh.skin)`
// for k_mesh; addDebris: "each base and armour draw with `drawPatternOf(factionStyle(
// piece.faction).mesh.skin)` for `k_mesh`, `k_none` otherwise".
// src/unbound/render/debris.hpp (spawnDebris \detail): `palette = suitBodyPalette(armor_color,
// body_color, effect_color, factionStyle(factionOfTeam(suit.state.spawn.team_id)).mesh.skin)`.
```

### Blast radius

Static counts from the BUILD files (`bazel query` could not reach the registry in planning):

| Target | Dependents |
|---|---|
| `//src/unbound/render:entity_visual_tuning` | 52 (additive: two constexpr functions and a leaf dep; a step of its own) |
| `//src/unbound/render:mail_pattern` | `entity_renderer`, `entity_effects`, `suit_mesh` and theirs after 2a and this plan |
| `//src/unbound/render:suit_mesh` | 24 |
| `//src/unbound/render:entity_effects` | 18 |
| `//src/unbound/render:debris` | 29 |
| `//src/unbound/render:faction_style` | small |

Size: about 17 files (5 tests, the `.spv`, two doc-only edits), one module, about 100 coder turns.

## Acceptance criteria

- `factionStyle(k_merc).mesh.skin == k_hex_lattice`, `(k_core) == k_rough_skin`, `(k_deep) == k_plate_mail`; every other field of every row unchanged.
- `drawPatternOf` maps each `SkinStyle` to the `SkinPattern` of the same name; `skinPatternSwitch` of the new values is 2 and 3.
- `skinOnSuit` follows its table; `buildSuitMeshes(suit, style)` puts mail tones exactly on the anatomy undersuit of the `scaleMailCovers` parts when `skinOnSuit(style.skin, armorLayout(suit).scale_mail)`: the light with `k_hex_lattice` or `k_rough_skin` has them, the light with `k_plate_mail` has none; medium and heavy have them for every skin.
- `hexLatticeAt`, `roughSkinAt`, `skinCellHash`, `skinHashUnit` follow their `\detail`s; `entity.frag` computes the same terms with the same constants and hash (`tools/shaders/recompile.sh --check` passes).
- `suitBodyPalette` equals `suitMeshPalette` for `k_plate_mail`; for the other two skins its undersuit entry is the armour colour (alpha kept) and the other entries are `suitMeshPalette`'s.
- The three body draw functions use `suitBodyPalette` with the faction's skin in `k_mesh`; `addArm`, `addCarrierArms`, `addThrusters` are unchanged.
- `spawnDebris` stores `suitBodyPalette` of the piece's faction; `addDebris` draws each `k_mesh` piece with its faction's pattern.
- Shots (`faction_a_lineup.sh`, 5 m front and back, 50 m front; 1.5 m crops of each faction's medium): MERC rows bone white with puffy hex cells and glowing crimson lines on every class; CORE rows slate blue, glistening, pebbled; DEEP rows as after 2a; at 50 m each flat in its colour (MERC faintly warm from the lines), no shimmer.
- Build, tests, `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check` pass.

## Test contract

- `factionStyle`: each row's `mesh.skin` as stated; the rest of each row equals `FactionStyle{}`'s.
- `drawPatternOf`, `skinPatternSwitch`: every value; all switches distinct.
- `skinOnSuit`: the 3 x 2 table.
- `skinCellHash`: deterministic; differs for neighbouring cells `(0,0)`, `(1,0)`, `(0,1)`, `(-1,0)` (no collision among them); accepts negative inputs. `skinHashUnit`: 0 for 0, 1 for `0xffffffff`, within `[0, 1]` on samples. Do not pin hash values.
- `hexLatticeAt`: ranges; centre and border samples; far fade value equals `{1, 0, 0, k_hex_far_seam_share}`; full detail at and below the fade start; lattice-vector translation invariance; point symmetry about a centre; seam falls monotonically from the border inward over `k_hex_half_line_mm`; every axis value (the six `MeshAxis`).
- `roughSkinAt`: ranges; `seam == 0` everywhere; centre gives no lean; the lean ratio between two pebbles equals their `b` ratio (compute `b` from the public hash functions and `k_skin_bump_min`); far fade `{1, 0, 0, 0}`; determinism.
- `mailPatternAt`: its existing tests plus `tilt_around == 0 && seam == 0`.
- `undersuitToneScale`, `suitBodyPalette`: per skin, entry by entry against `suitMeshPalette` and the armour colour; alpha kept.
- `buildSuitMeshes` (`suit_mesh_test.cc` ~2661): the tone test parameterised over the three skins and three suits (expected mail iff `skinOnSuit(...) && scaleMailCovers(kind)`); `SuitMeshStyle` with each skin; the other contract tests keep the default style.
- `spawnDebris` (`debris_test.cc`): pieces of a team-0, team-1 and team-2 suit carry `suitBodyPalette` of `k_hex_lattice`, `k_rough_skin`, `k_plate_mail`.
- Smoke: `faction_a_lineup.sh`.
- Do not test: constant values, the shader text, exact hash outputs, pixel colours.

## Playtest steps

The orchestrator updates P-REN-02 ("dark smooth figure", per faction now), P-REN-05's mail sub-step (DEEP only, as 2a wrote it), P-REN-07 ("undersuit matte": now DEEP only) and P-MERC-01 (drop the "Known" grey-light line), and adds:
- P-REN-xx Faction skins (`suit_model = mesh`, `glow_percent` 100; local play with bots on teams 1 and 2, then `game_mode = roam` for MERC; each class at 1.5, 5 and 50 m, front and back, in daylight and against the night sky; then `glow_percent` 0 and `mesh_armor` off).
  - MERC: correct: bone-white undersuit of puffy hexagonal cells, thin crimson lines between them that glow softly, on the light too; at 50 m a white figure with a faint warm cast. Wrong: grey undersuit; lines that do not glow at `glow_percent` 100 or glow at 0; cells sliding over the body; shimmer at 50 m. Over-corrected: the lines bloom into a red haze; the figure reads pink at 50 m; cells so large they read as plates.
  - CORE: correct: slate-blue, wet-looking pebbled skin with small highlights that move as you circle the suit, on every class; at 5 m a glossy smooth figure. Wrong: matte flat skin; visible grid or rows; the pebbles crawling with distance. Over-corrected: noisy speckle at 5 m; skin that reads as metal plates or as glitter.
  - DEEP: unchanged from P-REN-05 (darker shade, plate mail; no mail on the light).
  - `mesh_armor` off: every faction's undersuit in its colour with no pattern.

## Sequencing

1. `faction_style.hpp`: the two `SkinStyle` values (rows unchanged yet) + test. `mail_pattern.hpp`: `SkinPattern` values, `drawPatternOf`, `skinOnSuit`, `MailSample` fields, hash functions, constants + tests. Green: no caller switches on the new values except `drawPatternOf` (exhaustive).
2. `entity_visual_tuning.hpp`: `undersuitToneScale`, `suitBodyPalette` (dep `:faction_style`) + tests. Its own commit (52 dependents rebuild).
3. `hexLatticeAt`, `roughSkinAt` + tests; `entity.frag` terms; `recompile.sh`; commit the `.spv`.
4. `suit_mesh.cpp`: the coverage rule (dep `:mail_pattern`) + `suit_mesh_test.cc`.
5. `entity_effects.cpp`: `suitBodyPalette` in the three body draws; `debris.cpp`: palette and `addDebris` pattern + `debris_test.cc`.
6. `factionStyle` rows: MERC `k_hex_lattice`, CORE `k_rough_skin` (the visible switch, last) + test.
7. Shots (orchestrator), `faction_a_lineup.sh` and 1.5 m crops.

Runs after 2a. Not in parallel with plans 3 to 6 (they edit `suit_mesh.cpp`) or 7 to 9 (`entity_effects.cpp`); steps 1 to 3 may overlap plans 3 and 4 if those have not reached `suit_mesh.cpp` yet (the orchestrator decides).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering choices stated in Design "Constants").
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in (static count); the 52-dependent header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
