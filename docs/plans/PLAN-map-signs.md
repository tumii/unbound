# PLAN-map-signs: text signs in the 3D world, authored by maps, worded from the game's tables

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27): "have large letters A,b, c,.. over the pillars ... the target zone may get a glow to be better visible, same for the active letter"; "All weapons get a name tag on the wall behind them in large (readable from afar) and have a small block with their descriptions/stats (readable when standing directly before it)". This plan is the engine capability; PLAN-tutorial-signs authors the tutorial's signs and the glow.
Concept sources: docs/GUIDELINES.md "Data, one source of truth. Values shown in UI/tools (suit stats, etc.) must read from the game's own tables, never be duplicated"; docs/TARGET.md "custom 3D renderer on SDL_GPU"; the 2D view stays low fidelity ("no advanced modelling"), so signs are 3D only. No CSV row; no deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map can place text in the world: a literal ("A"), a weapon's or suit's name, or its stats. The 3D view draws it as solid, depth-tested stroke text that can glow. Names and numbers come from the weapon and suit tables at draw time, so a map never copies a number. This is the foundation for the tutorial's pillar letters and its booth name tags and stat blocks; any later map can use it for signage.

## Scope

- In:
  - Data leaf `SignContent`; `MapSign` in `GameMap::signs`.
  - Manifest key `signs`: parse and validate (`bakeMap`), `.fpsmap` round trip, `map_export` inverse, `transformMapOrientation`, maps/tools/README.md.
  - Wording from tables (`signLines`, //unbound/game).
  - A 16-segment stroke font and a stroke layout (pure).
  - 3D drawing with distance and back-face culling, plus a per-frame set of lit (glowing) signs (`FrameScene::lit_signs`).
  - One demo sign on the testbed map.
- Out: 2D drawing; the map editor's UI for signs; tutorial authoring and the glow source (PLAN-tutorial-signs); localisation; lowercase glyphs (lowercase draws as uppercase); occlusion beyond the depth test.

## Current state

- `src/unbound/world/map_data.hpp` `GameMap` (layers, structures, regions, spawn_zones, zones, objectives ...), `saveMap`/`loadMap` (`map_data.cpp`, unversioned `.fpsmap`, magic `UNBNDMAP`); `world/map_compile_lib.cpp` parses the manifest (`parseObjective` ~2009, validation ~1503); `world/map_export.cpp` inverts; `map_compile_lib.hpp` `transformMapOrientation` (flip_x, rotate_quarter_turns) moves objectives and zones.
- Tables: `unbound/common/weapon/weapons.hpp` (`displayName`, `weaponFromName`, `describe`), `unbound/common/suit/suits.hpp` (`suitFromName`, `displayName`), `unbound/game/loadout_stats.hpp` (`weaponStats`, `meleeStatLines`, `loadoutStats`).
- 3D entity drawing: `render/entity_renderer` `addOrientedBox(center, half_extents, forward, right, up, color, glow)` per frame; glow via `render::glowForAlpha(GlowLevel, alpha)` (`render/glow_tuning.hpp`). FrameScene in `render/renderer_api.hpp`; the 3D frame in `render/renderer3d_impl.cpp` (course glows ~1462 as a model).
- No text exists in the 3D world (nameplates are ImGui overlays).

## Design

### Data and dependencies

- `unbound/common/sign_content.hpp` (header-only leaf in `//unbound/common`, new target `:sign_content`, deps `:weapon_type`/`:suit_type` or their existing targets): `SignSource`, `SignContent`.
- `src/unbound/world/map_sign.hpp` (in `//src/unbound/world`): `MapSign`; `GameMap` gains `std::vector<MapSign> signs`.
- `unbound/game/sign_text.hpp/.cpp` (`//unbound/game:sign_text`, deps common + `:loadout_stats`): `signLines`.
- `src/unbound/render/segment_font.hpp/.cpp` and `render/sign_mesh.hpp/.cpp` (new targets `render:segment_font`, `render:sign_mesh`, pure, no SDL); `render:backend_3d` draws.
- Rules lines to add (render is checked per target): `render:sign_mesh -> render:segment_font`, `render:backend_3d -> render:sign_mesh`. backend_3d already reaches game and world.

### Manifest (`signs`, optional array)

Each entry has exactly one content key:
- `"text": "<string>"`: printable ASCII and `\n` only, non-empty;
- `"weapon": "<weapon token>"` (`weaponFromName`, not `none`) with `"show": "name" | "stats"`;
- `"suit": "light" | "medium" | "heavy"` (`suitFromName`) with `"show"` likewise.

Then `"position_mm": [x, y, z]` (the text block's centre; x/y inside the map extent), `"height_mm": h` (cap height, > 0), optional `"yaw_deg"` (the direction the readable face looks toward, degrees CCW from +x; absent = the sign turns about z to face the camera), optional `"color": [r, g, b, a]` in [0, 1] (default opaque white), optional `"max_distance_mm"` (>= 0, default 0 = always drawn).

`bakeMap` fails loudly with `manifest.signs[<i>]: <reason>`, where reason is one of:
- "needs exactly one of text, weapon, suit"
- "text is empty"
- "text holds a character outside printable ASCII"
- "unknown weapon \"<t>\""
- "unknown suit \"<t>\""
- "show must be name or stats"
- "height_mm must be > 0"
- "max_distance_mm must be >= 0"
- "position outside the map"

The orientation transform maps the position like an objective's and turns `yaw` with the map (a flip mirrors it: yaw -> pi - yaw; each quarter turn adds pi/2). `.fpsmap` writes the signs after the objectives; `loadMap` reads them back bit-exact; `map_export` writes the manifest keys back (yaw in degrees, the same key set).

### Wording (`signLines`)

- `k_text`: the text split at `\n`.
- `k_weapon_name` / `k_suit_name`: the display name, word-wrapped greedily at spaces to at most `k_sign_wrap_columns` (14) characters per line (a longer word gets its own line).
- `k_weapon_stats`: a melee weapon -> `meleeStatLines(t)`. Any other weapon with `describe(t).firing.pellets > 0` -> from `weaponStats(t)`, in this order, each only when its value is > 0: "DPS <round(dps)>", "PER HIT <round(shot_damage)>", "SHOTS/S <one decimal>", "SPEED <round(muzzle_speed_kph)> KM/H", "SPLASH <one decimal> M", "MAGAZINE <n>, RELOAD <one decimal> S" (both together, when `magazine > 0`). Otherwise no lines.
- `k_suit_stats`: from `loadoutStats(defaultLoadout(suit))`: "ARMOR <armor_max>", "SHIELD <shield_max>", "ENERGY <energy_max>", "REGEN <energy_regen_per_s>/S", "MASS <round(mass_kg)> KG", "WEAPONS <weapon_slot_count>".
- Every output line is printable ASCII: each non-ASCII UTF-8 sequence of a table string (e.g. the middle dot in "N·s") becomes one space.

### Font and layout

- `segment_font`: a glyph = a bit mask over 17 segments of a 2 x 2 cell display: a1 a2 (top halves), b c (right upper/lower), d1 d2 (bottom halves), e f (left lower/upper), g1 g2 (middle halves), h i j (upper diagonal-left, upper centre vertical, upper diagonal-right), k l m (lower diagonal-left, lower centre, lower diagonal-right), dp (a dot at the baseline right).
  - Every printable ASCII character has a mask (the conventional 16-segment display forms, `.` `,` `:` `;` built with dp and the centre verticals). Lowercase uses the uppercase masks; space is empty.
  - `glyphStrokes(char)` returns its segments as line segments in a unit cell (x 0..1, y 0..1, baseline y = 0).
- `sign_mesh`: `signStrokes(lines, height_mm)` lays the lines out in the sign's plane (u right, v up, block centred on (0, 0)).
  - Cell width = `k_sign_glyph_aspect` (0.6) * h, advance = 0.8 h, line pitch = 1.5 h; each line is centred in u.
  - Each stroke is a segment with width `k_sign_stroke_ratio` (0.12) * h.
  - Engineering choices: the conventional 16-segment proportions, legible at about 25 px cap height.
- Drawing (backend_3d, every frame, after the course glows):
  - A sign is skipped when `max_distance_mm > 0` and the camera is farther than that from its centre, or when it has a yaw and the camera lies behind its face (`dot(camera - centre, facing) <= 0`).
  - Otherwise each stroke becomes one `addOrientedBox`: length along the stroke + its width, its width across, depth `k_sign_depth_mm` 20, colour the sign's, centred on the face (yaw) or turned to the camera about z (no yaw).
  - Glow: `glowForAlpha(GlowLevel::k_bright, 1)` when the sign's index is in `FrameScene::lit_signs`, else none.
  - The lines come from `signLines` once per sign at renderer construction (the content is static map data).
- No sim, wire, snapshot or config change. `.fpsmap` layout changes, so every map rebakes (the build does it).

### Public API sketch

```cpp
// unbound/common/sign_content.hpp
namespace unbound {
/// \brief Where a sign's words come from.
enum class SignSource : std::uint8_t { k_text, k_weapon_name, k_weapon_stats, k_suit_name,
                                       k_suit_stats };
/// \brief A sign's content: literal text, or a weapon's or suit's name or stats.
/// \detail `text` is read for k_text only (printable ASCII and '\n'); `weapon` for the two
///   weapon sources (never k_none); `suit` for the two suit sources.
struct SignContent {
    SignSource source = SignSource::k_text;
    std::string text;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    suit::SuitType suit = suit::SuitType::k_light;
};
}  // namespace unbound

// src/unbound/world/map_sign.hpp
/// \brief A text sign placed in the world by a map (3D only, never solid, never in the sim).
/// \detail Millimetres, world frame: `x_mm`/`y_mm`/`z_mm` is the text block's centre,
///   `height_mm` one line's cap height (> 0). `yaw_rad`, when set, is the world yaw (CCW from +x)
///   the readable face looks toward; unset, the sign turns about z to face the camera.
///   `max_distance_mm` 0 = drawn at any distance. `color` straight RGBA in [0, 1].
struct MapSign {
    SignContent content;
    double x_mm = 0.0, y_mm = 0.0, z_mm = 0.0;
    double height_mm = 0.0;
    std::optional<double> yaw_rad;
    LayerRgba color{1.0F, 1.0F, 1.0F, 1.0F};
    double max_distance_mm = 0.0;
};
// GameMap: std::vector<MapSign> signs;  // in manifest order; round-trips through saveMap/loadMap

// unbound/game/sign_text.hpp
/// \brief Most characters per line of a wrapped weapon or suit name.
inline constexpr std::size_t k_sign_wrap_columns = 14;
/// \brief The lines a sign shows, top to bottom, every line printable ASCII.
/// \detail See the wording rules: k_text splits at '\n'; names are the table's display name
///   wrapped at spaces to k_sign_wrap_columns (a longer word alone on its line); weapon stats are
///   meleeStatLines for melee weapons, else the labelled positive values of weaponStats in the
///   fixed order DPS, PER HIT, SHOTS/S, SPEED, SPLASH, MAGAZINE+RELOAD, else nothing; suit stats
///   are ARMOR, SHIELD, ENERGY, REGEN, MASS, WEAPONS from loadoutStats(defaultLoadout(suit)).
///   Each non-ASCII UTF-8 sequence becomes one space. Pure.
/// \pre content.source == k_text implies non-empty text; the weapon sources imply weapon !=
///   k_none.
[[nodiscard]] std::vector<std::string> signLines(SignContent const& content);

// render/segment_font.hpp
/// \brief One glyph stroke: a segment in the unit cell (x 0..1 right, y 0..1 up, baseline 0).
struct GlyphStroke { double x0, y0, x1, y1; };
/// \brief The 17-segment bit mask of `c`: every printable ASCII character (0x20..0x7E) has one,
///   space empty and every other printable character non-empty; lowercase letters share their
///   uppercase mask; any other byte is empty. Pure.
[[nodiscard]] std::uint32_t glyphMask(char c);
/// \brief The strokes of glyphMask(c), one per set segment, in segment order. Pure.
[[nodiscard]] std::vector<GlyphStroke> glyphStrokes(char c);

// render/sign_mesh.hpp
/// \brief One stroke of a laid-out sign, in the sign's plane (u right, v up), mm.
struct SignStroke { double u0, v0, u1, v1, width; };
/// \brief `lines` laid out as stroke text with cap height `height_mm`, the block centred on
///   (0, 0).
/// \detail Glyph cell k_sign_glyph_aspect * h wide, h tall; advance 0.8 h; line pitch 1.5 h, the
///   first line on top; each line centred in u; the block's vertical extent centred in v. Each
///   glyphStrokes segment scales into its cell; width = k_sign_stroke_ratio * h. An empty line
///   takes its pitch and adds no stroke. Pure.
/// \pre height_mm > 0.
[[nodiscard]] std::vector<SignStroke> signStrokes(std::span<std::string const> lines,
                                                  double height_mm);

// render/renderer_api.hpp, FrameScene
/// Indices into the map's `signs` that glow this frame (GlowLevel::k_bright); empty = none.
std::vector<std::size_t> lit_signs;
```

## Acceptance criteria

1. A map with `signs` bakes; each invalid entry fails with its stated message; save/load and export round-trip every field; flips and quarter turns move positions and yaws with the map.
2. In 3D, a text sign, a weapon name and a weapon stats sign draw as stroke text at their place, depth-tested against the world. Signs with a yaw are readable from the front only; signs without a yaw face the camera from every side.
3. Stats and names come from the tables. Changing a weapon row's value changes the sign with no map edit.
4. A sign listed in `FrameScene::lit_signs` blooms with `glow_percent > 0`.
5. The testbed map shows a demo sign "TESTBED" above its centre, 2 m tall, no yaw.
6. The 2D view and the sim are unaffected (`kernel_identity_test` hash unchanged).

## Test contract

- `signLines`: k_text with and without '\n'; a weapon name longer than 14 characters wraps at spaces ("Shuriken Launcher S" -> two lines, each <= 14); a single long word stays whole; weapon stats for a magazine weapon contain the MAGAZINE line, a non-magazine weapon not; zero-valued fields are omitted (e.g. splash on a bullet weapon). A melee weapon gives exactly meleeStatLines' count. Suit stats give six lines whose numbers equal loadoutStats' fields (compare by formatting the table values, never literals). Non-ASCII in a table string becomes a space; every output byte is 0x20..0x7E.
- `glyphMask`: every printable ASCII has a mask; space empty; 'a' == 'A'; the 26 letters and 10 digits are pairwise distinct; 0x7F and 0x00 empty.
- `signStrokes`: one line "A" is centred on (0, 0) (stroke bounding box symmetric in u and v within 1e-9 h). Two lines put the second below the first by 1.5 h. Every width is 0.12 h. Doubling h doubles every coordinate. An empty line adds none.
- Bake (`world/map_compile_test.cc`): each failure message above, one test per message. A valid text, weapon and suit sign; transform under flip_x and each quarter turn (position as an objective's, yaw rule).
- Round trip (`world/map_data_test.cc`): saveMap/loadMap preserves all fields, `yaw_rad` absent and present. Export (`map_export`): a re-baked export equals the original signs.
- Renderer: not unit-tested (GPU); scene-viewer shot of the testbed sign for the art critic.
- Must not be tested: the font's exact stroke coordinates, colours, the wrap width's value beyond "<= 14", glow constants.
- Smoke: bake the testbed map (the build does) and load it: `signs.size() == 1`, content k_text "TESTBED".

## Playtest steps

`./play` on testbed, 3D, 720p and 1080p:
1. Look at the map centre: "TESTBED" in 2 m stroke letters, turning to face you as you walk around. Wrong: missing, mirrored, or drawn through hills (no depth test).
2. Walk far away: it stays (no max distance on the demo).

## Sequencing

1. common `sign_content.hpp`; game `sign_text`; tests. Builds alone.
2. world `MapSign`, `GameMap::signs`, manifest parse + validation, `.fpsmap` I/O, export, orientation; tests; maps/tools/README.md "signs" entry. Every map rebakes in the build.
3. render `segment_font`, `sign_mesh`; tests; rules lines.
4. render `FrameScene::lit_signs`; backend_3d drawing.
5. testbed demo sign (`maps/testbed_source/gen_testbed.py`, regenerate).
Not in parallel with PLAN-spawn-zone-readability (both edit `renderer3d_impl.cpp`). Must land before PLAN-tutorial-signs.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering choices named).
- [x] No new dependency edge violates MAP.md (common leaf; game -> common; world -> common; render -> game/world; rules lines listed).
- [x] Simulation invariants hold (render-only data; map format unversioned in dev).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
