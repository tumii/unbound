/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Bakes an authored map -- a JSON manifest plus one 16-bit grayscale PNG per
// heightmap layer -- into the binary GameMap the game already loads. This is a
// build-time tool: the game and server never see the manifest or the PNGs.
//
// The pipeline is split so the numeric core is testable without image files:
//   parseManifest(json)                 -- pure, text in, spec out
//   loadHeightmapPng(path)              -- the only file/PNG I/O
//   bakeMap(spec, images)               -- pure: decode + normals + validate
//   compileMap(manifest_path, refine)   -- the three composed with file I/O
namespace unbound {

/// \brief The mirror axis (edge) or mirror point (corner) of the authored
/// image.
/// \detail k_none is the whole authored extent; the other
/// values reflect it. The named edge of the authored image becomes the seam,
/// and in the baked (centred) map every seam lies at world 0: an east/west
/// seam is the line x = 0 (a copy at (-x, y)), a north/south seam the line
/// y = 0 (a copy at (x, -y)); a corner mode has both.
enum class MirrorMode : std::uint8_t {
    k_none = 0,
    k_n,
    k_e,
    k_s,
    k_w,
    k_ne,
    k_nw,
    k_se,
    k_sw,
};

/// \brief A layer's per-layer decode parameters + the file it comes from.
/// \detail The height of a pixel decodes as z_zero_mm + px * z_step_mm (an
/// exact-millimetre affine map) on every layer; no pixel value has a special
/// meaning, and a layer has a surface at every sample. A slab ends at a
/// bounded pair's footprint or at a void region.
struct LayerSource {
    std::string heightmap_path;  // resolved relative to the manifest's directory
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
    /// \brief The manifest's "bounded": this ceiling layer and the layer above it form a slab
    ///   that exists only inside the pair's footprint regions (MapLayer::pair_bounded).
    bool bounded = false;
    LayerStyle style;  // parsed from the layer's optional colour keys; bakeMap copies it verbatim
};

/// \brief One cut of a box structure: a box in the host's yaw-local frame, centred
///   `center_mm` from the host's centre (x, y, z) with half extents `half_mm`; vertical sides,
///   no yaw of its own.
struct BoxCut {
    std::array<double, 3> center_mm{};
    std::array<double, 3> half_mm{};
};

/// \brief One structure record's placement flags, parallel to
/// ManifestSpec::structures.
/// \detail Applied by bakeMap.
struct StructurePlacement {
    bool ground_relative = false;         // center z is an offset from the top surface at (x, y)
    bool mirror = true;                   // false opts this structure out of mirror copying
    std::optional<LayerRgba> fill_color;  // "fill_color": overrides ManifestSpec::structure_style
    std::optional<LayerRgba> grid_color;  // "grid_color"
    std::optional<LayerRgba> outline_color;  // "outline_color"
    bool outline_team = false;     // "outline_color": "team"; then outline_color is absent
    std::vector<BoxCut> cuts;      // "cuts": subtracted at bake (expandBoxCuts)
    bool bowl_start = false;       // arc "bowl_ends" start|both: bowlEndsFor at bake
    bool bowl_end = false;         // arc "bowl_ends" end|both
    bool carve_terrain = false;    // "carve_terrain": the bake emits a carve region (bakeMap)
    double carve_bottom_mm = 0.0;  // "carve_bottom_mm": added to the structure's lowest z
    double carve_inset_mm = 0.0;   // "carve_inset_mm": the carve lies this far inside the footprint
};

/// \brief One region record's placement flags, parallel to
/// ManifestSpec::regions -- kept out of Region so the flat baked record
/// carries no manifest-authoring concern, matching StructurePlacement.
struct RegionPlacement {
    bool mirror = true;  // false opts this region out of mirror copying
};

/// \brief One spawn zone's placement flag, parallel to
/// ManifestSpec::spawn_zones.
/// \detail Mirroring is OPT-IN here (it is opt-out for
/// structures/regions): a team binding is not symmetric, so reflecting a
/// team's zone onto the other half of a mirrored map would put that team
/// on both sides. Usually only an unbound (team 0) zone wants it, but never
/// one linked to a k_flag zone: the bake refuses to mirror that one.
/// \todo ISSUE 26-07-31-04 Map compiler: zone mirroring keeps the team binding
struct ZonePlacement {
    bool mirror = false;
};

/// \brief One objective record's placement flag, parallel to
/// ManifestSpec::objectives.
struct ObjectivePlacement {
    bool ground_relative =
        false;  // z_mm is an offset from the top surface at (x, y), like a structure's
};

/// \brief Default of `skybox.sun.diameter_deg`: the sun's apparent diameter from Earth.
inline constexpr double k_default_sun_diameter_deg = 0.53;

/// \brief The manifest's `skybox.sun` object, in the authored map's frame.
/// \detail `parseManifest` requires `azimuth_deg` (any finite number) and `elevation_deg` in
///   [0, 90]. Optional: `diameter_deg` in [0, 10], default `k_default_sun_diameter_deg`; `color`,
///   an array of exactly three numbers each in [0, 1], default `k_default_sun_color`;
///   `intensity` and `ambient`, each in [0, 4], default 1. A missing required key, a key other
///   than these six, a non-number or a value outside its range throws std::runtime_error whose
///   message names the key: `manifest.skybox.sun.<key>` for a bad number,
///   `manifest.skybox.sun.color: expected [r, g, b] in [0, 1]` for a bad colour,
///   `manifest.skybox.sun: missing required field "<key>"` or
///   `manifest.skybox.sun: unknown field "<key>"`. `serializeManifest` writes `azimuth_deg` and
///   `elevation_deg` always and each optional key only when it differs from its default, so
///   `parseManifest(serializeManifest(spec))` keeps all six.
struct SkySunSource {
    double azimuth_deg = 0.0;
    double elevation_deg = 0.0;
    double diameter_deg = k_default_sun_diameter_deg;
    std::array<double, 3> color = {1.0, 0.96, 0.84};
    double intensity = 1.0;
    double ambient = 1.0;
};

/// \brief The manifest's `skybox` object: the optional equirectangular source image with its bake
///   parameters, the star level and the sun.
/// \detail `equirect_path` is the key `skybox.equirect`; empty means the key is absent and the map
///   bakes no sky faces. `parseManifest` throws `manifest.skybox: "<key>" needs "equirect"` when
///   `face_size` or `yaw_deg` is present without it. `stars` is the key `skybox.stars`: absent
///   means 1; `true` is 1, `false` is 0, a number must lie in [0, 1]; anything else throws
///   `manifest.skybox.stars must be a bool or a number in [0, 1]`. `serializeManifest` writes no
///   `stars` key at 1, `"stars": false` at 0 and the number otherwise; it writes `equirect` and
///   `face_size` only with a non-empty path and `yaw_deg` only when non-zero, so
///   `parseManifest(serializeManifest(spec))` keeps every field. `bakeMap` copies `stars` to
///   `GameMap::skybox.stars`; a spec without a skybox bakes `skybox.stars == 1`. `sun` is the
///   optional key `skybox.sun` (absent = no sun), see `SkySunSource`.
struct SkyboxSource {
    std::string equirect_path;  // resolved relative to the manifest's directory; empty: none
    std::uint32_t face_size = 512;
    double yaw_deg = 0.0;
    double stars = 1.0;
    std::optional<SkySunSource> sun;
};

/// \brief One manifest "features" entry: an unstructured terrain feature as the blocks it bakes
///   to.
/// \detail parseManifest fills it from any of the three forms (blocks, capsule, cliff), the short
///   forms expanded to blocks and feature-level colours copied into the block placements, so a
///   FeatureSource no longer knows which form it was written in. Only `ground_relative`,
///   `fill_color`, `grid_color` and `outline_color` of a block placement are ever set.
struct FeatureSource {
    FeatureLook look = FeatureLook::k_rock;
    std::uint32_t seed = 0;
    bool mirror = true;                      // false opts the feature out of mirror copies
    std::vector<StructurePrimitive> blocks;  // surface ignored; the bake sets it
    std::vector<StructurePlacement> block_placements;  // one per block, same order
};

/// \brief A parsed manifest: geometry and per-layer decode parameters, no
/// pixel data.
struct ManifestSpec {
    std::string name;
    double cell_size_mm = 0.0;  // integer horizontal pitch per pixel
    MirrorMode mirror = MirrorMode::k_none;
    std::vector<LayerSource> layers;
    std::vector<StructurePrimitive> structures;
    // One per structure/region, same order -- bakeMap fails loudly if either
    // is not exactly as long as its sibling vector (parseManifest and
    // exportMap both fill them in lockstep; a hand-built spec must too).
    std::vector<StructurePlacement> placements;  // one per structure, same order
    std::vector<Region> regions;
    std::vector<RegionPlacement> region_placements;  // one per region, same order
    std::vector<MapZone> zones;  // "zones": named capturable areas, never mirror-expanded
    std::vector<SpawnZone> spawn_zones;
    std::vector<ZonePlacement> zone_placements;            // one per spawn zone, same order
    std::vector<MapObjective> objectives;                  // initialFlags reads k_flag_stand ones
    std::vector<ObjectivePlacement> objective_placements;  // one per objective, same order
    MapFlagModes flag_modes;  // "modes": the flag layouts offered, see parseManifest
    std::optional<std::uint32_t> spawn_layer;     ///< "spawn_layer": absent = bakeMap's default
    std::optional<std::uint32_t> overview_layer;  ///< "overview_layer": absent = bakeMap's default
    std::vector<MapSign> signs;  // "signs": text signs in manifest order, never mirror-expanded
    std::vector<TerrainPaint> terrain_paints;  // "terrain_paints": manifest order, never mirrored
    std::vector<MapCallout> callouts;          // "callouts": manifest order, never mirror-expanded
    std::vector<FeatureSource> features;       // "features": manifest order, see parseManifest
    std::vector<RegionPoint> region_points;    // shared pool, polygon footprints index into it
    std::optional<SkyboxSource> skybox;        // absent = no skybox
    bool flip_x = false;           // "flip_x": reflect the whole baked map east<->west (nothing
                                   // duplicated, unlike `mirror`)
    int rotate_quarter_turns = 0;  // "rotate_quarter_turns": 0..3 CCW quarter turns seen from +z,
                                   // after the flip
    std::optional<PlayBoundsMm> play_bounds;  ///< "play_bounds": absent = the map extent
    BoundsStyle bounds_style;                 ///< "play_bounds"'s color/grid_spacing_mm keys
    StructureStyle structure_style;           ///< "structure_fill_color"/"structure_grid_color"/
                                              ///< "structure_outline_color"
    /// "refine": how many times finer than `cell_size_mm` the baked grid is (1 = as authored).
    int refine = 1;
};

/// \brief One decoded heightmap image: raw 16-bit samples, row-major with
/// row 0 at the map's south (-y) edge and column 0 at its west (-x) edge.
struct LayerImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint16_t> samples;  // width * height, row-major
};

/// \brief Parses a manifest JSON document.
/// \detail Pure -- no file I/O, no PNG loading. An optional top-level "signs" array (else
/// `manifest.signs must be an array`) fills `spec.signs` in order. Each entry holds exactly one of
/// "text" (a string: non-empty, printable ASCII and '\n' only), "weapon" (a weapon token,
/// `weapon::weaponFromName`, not "none") or "suit" (`suit::suitFromName`); a weapon or suit entry
/// also needs "show": "name" or "stats" (source k_weapon_name/k_weapon_stats,
/// k_suit_name/k_suit_stats), a text entry takes no "show". A weapon or suit entry with "show":
/// "name" may carry "prefix" (a string, into `SignContent::text`: the sign's first line). Then
/// required "position_mm" [x, y, z] (the block's centre) and "height_mm" (number), optional
/// "yaw_deg" (degrees CCW from +x, stored in `yaw_rad`; absent = faces the camera), "color" ([r, g,
/// b, a] in [0, 1], default opaque white) and "max_distance_mm" (default 0). Failures read
/// `manifest.signs[<i>]: <reason>`: "needs exactly one of text, weapon, suit", "text is empty",
/// "text holds a character outside printable ASCII", "unknown weapon \"<t>\"", "unknown suit
/// \"<t>\"", "show must be name or stats" (missing, or any other value), "unknown field \"<key>\""
/// (including "show" or "prefix" on a text entry), "prefix needs show name" (a prefix on a stats
/// entry), "prefix is empty", "prefix holds a character outside printable ASCII" ('\n' included),
/// "prefix is longer than <k_sign_wrap_columns> characters", or a missing-field / wrong-type
/// message: a missing "position_mm" or "height_mm" fails `manifest.signs[<i>]: missing required
/// field "position_mm"` (likewise "height_mm"); a "position_mm" that is not an array of 3 numbers
/// fails `manifest.signs[<i>].position_mm: expected an array of 3 numbers` (`...: expected a
/// number` for a non-number element); a non-number "height_mm" fails
/// `manifest.signs[<i>].height_mm: expected a number`. The value ranges of height, distance and
/// position are checked by bakeMap. An optional top-level "terrain_paints" array (else
/// `manifest.terrain_paints must be an array`) fills `spec.terrain_paints` in order. Each entry is
/// an object with these keys and no others: "layers" (a non-empty array of distinct integers in [0,
/// k_max_terrain_paint_layer], stored as `layer_mask` bits), "points_mm" (an array of [x, y]),
/// optional "arc_deg" (an array of numbers the same length as points_mm, entry i is vertex i's
/// `sweep_deg`; absent = all 0), and required "fill_color" and "grid_color" ([r, g, b, a] in [0,
/// 1]). Failures read `manifest.terrain_paints[<i>]: <reason>`: "unknown field \"<key>\"", "layers
/// must be a non-empty array of distinct integers in [0, 31]", "arc_deg must have one entry per
/// point", or a missing-field / wrong-type message (a points_mm that is not an array or holds an
/// entry that is not a two-element array fails `manifest.terrain_paints[<i>].points_mm: expected
/// [x, y] pairs`, a non-numeric coordinate `manifest.terrain_paints[<i>].points_mm: expected a
/// number`; a non-object entry `manifest.terrain_paints[<i>]: expected an object`); the outline
/// geometry and the layers' existence are checked by bakeMap. An optional top-level "callouts"
/// array (else `manifest.callouts must be an array`) fills `spec.callouts` in order. Each entry is
/// an object with exactly the keys "name" (a string) and "points_mm" (`[x, y]` pairs) and no
/// others. Failures, `manifest.callouts[<i>]: <reason>`: "expected an object", "unknown field
/// \"<key>\"", "name must be a string"; a missing key fails as requireMember does;
/// `manifest.callouts[<i>].points_mm: expected [x, y] pairs` for a non-array or an entry not a
/// two-element array, `... expected a number` for a non-numeric coordinate. Name and vertex-count
/// rules are bakeMap's. A top-level "skybox" object (optional; absent
/// leaves `spec.skybox` empty) is read as
/// `{ "equirect": <optional path>, "face_size": <int, default 512>,
/// "yaw_deg": <number, default 0>, "stars": <bool or number in [0, 1], default 1>,
/// "sun": <optional object> }`; a "face_size" or "yaw_deg" without "equirect", a "face_size" that
/// is not a power of two in [64, 2048], a "stars" that breaks `SkyboxSource`'s rules, a "sun" that
/// breaks `SkySunSource`'s rules, or an unknown key fails.
/// Each layer object may carry `fill_color`, `grid_color`, `height_line_color`, `fade_color`: an
/// array of exactly four numbers, each in [0, 1] (`layer.<key>: expected [r, g, b, a] in [0, 1]`
/// otherwise); a missing key keeps LayerStyle's default. `fade_color` and `fade_heights_mm` come
/// together: `fade_heights_mm` is `[start, full]`, two finite numbers in world millimetres with
/// start < full (`layer.fade_heights_mm: expected [start, full] with start < full` otherwise),
/// both checked after narrowing to float and stored as LayerStyle::fade_start_mm and fade_full_mm;
/// `fade_color` without it fails with `layer.fade_color: requires fade_heights_mm`,
/// `fade_heights_mm` without it with `layer.fade_heights_mm: requires fade_color`. Export writes
/// both exactly when fade_color differs from the default. The top level may carry `flip_x`
/// (boolean) and `rotate_quarter_turns` (integer in [0, 3]; `manifest.rotate_quarter_turns:
/// expected an integer in [0, 3]` otherwise). The top level may also carry `structure_fill_color`,
/// `structure_grid_color`, `structure_outline_color` (each parsed with the same [r, g, b, a] in
/// [0, 1] rule as a layer colour, `manifest.<key>: expected [r, g, b, a] in [0, 1]` otherwise; a
/// missing key keeps `spec.structure_style` at `StructureStyle{}`). Each structure object may
/// carry `fill_color`, `grid_color`, `outline_color` (same rule, `structure.<key>: expected
/// [r, g, b, a] in [0, 1]` otherwise); a missing key leaves the matching `StructurePlacement`
/// optional absent (inherit the map default at bake). A structure's `outline_color` may also be the
/// string "team", which sets `StructurePlacement::outline_team` and leaves the optional absent; any
/// other value that is not a colour fails `structure.outline_color: expected [r, g, b, a] in [0, 1]
/// or "team"`. The map default's, a region's and a feature's own `outline_color` keep the colour
/// rule, so "team" fails there. Each region object may carry `fill_color`, `grid_color`,
/// `outline_color` (same rule, `region.<key>: expected [r, g, b, a] in [0, 1]` otherwise); any of
/// them present sets `Region::style`, its absent members at `StructureStyle{}`'s defaults (so a
/// missing `outline_color` means no outline); none present leaves `Region::style` nullopt. Mirror
/// copies of a region carry its style.
/// \throws std::runtime_error with a descriptive message on any schema
/// error. An optional top-level "play_bounds" object carries the play-area rectangle and its
/// style: `x_mm`/`y_mm` (each `[min, max]`, two numbers, min < max --
/// `manifest.play_bounds.x_mm: expected [min, max] with min < max` otherwise; given together or
/// not at all -- `manifest.play_bounds: x_mm and y_mm must be given together`), `color`
/// (parseLayerRgba rules, `manifest.play_bounds.color: ...`) and `grid_spacing_mm` (a number
/// > 0, else `manifest.play_bounds.grid_spacing_mm must be > 0`). An absent object leaves
/// `spec.play_bounds` nullopt and `spec.bounds_style` at its default. "play_bounds" may carry
/// "shape": "rectangle" (default when absent) or "circle" (`manifest.play_bounds.shape: unknown
/// value "<v>" (expected rectangle|circle)` otherwise; a non-string fails with
/// `manifest.play_bounds.shape: expected a string`). A circle takes "center_mm" ([x, y], exactly
/// two numbers, `manifest.play_bounds.center_mm: expected [x, y]` otherwise) and "radius_mm" (a
/// number > 0, `manifest.play_bounds.radius_mm must be > 0` otherwise), both required
/// (`manifest.play_bounds: a circle needs center_mm and radius_mm`), and rejects "x_mm"/"y_mm"
/// (`manifest.play_bounds: a circle takes center_mm and radius_mm, not x_mm/y_mm`, checked
/// before the missing-key message); the result is `circleBounds(x, y, radius_mm)`. A rectangle
/// rejects "center_mm"/"radius_mm" (`manifest.play_bounds: center_mm and radius_mm need
/// "shape": "circle"`, checked before the x_mm/y_mm rules). "color" and "grid_spacing_mm" apply
/// to both shapes. A top-level "zones" array
/// (optional; absent leaves `spec.zones` empty) holds objects of the plan-shape keys
/// (`parsePlanShape`'s "shape" vocabulary) plus a required `"kind"` (`"capture"` ->
/// MapZoneKind::k_capture, `"course"` -> k_course or `"flag"` -> k_flag; `zone.kind: missing
/// required field "kind"` when absent, `zone.kind: unknown value "..." (expected
/// capture|course|flag)` when present but wrong), an optional `"z_span_mm"` (`[min, max]`,
/// two numbers -> MapZone::z_span; absent ->
/// nullopt; `zone.z_span_mm: expected [min, max]` when not a two-element array; ordering is NOT
/// checked here, see bakeMap), an optional `"owner"` (a team
/// id in [0, k_max_teams], default 0, `zone.owner: ... is not a team id in [0, N]` otherwise) and
/// a required non-empty `"name"` (`zone.name must not be empty`); any other key fails
/// (`zone: unknown field "..."`, so `"mirror"` is rejected -- zones are never mirror-expanded).
/// Each `spawn_zones[i]` object may also carry an integer `"zone"` (the index of the `"zones"`
/// entry it links to, `>= 0`, `spawn_zone.zone: must be >= 0` otherwise; one above 2147483647
/// fails `spawn_zone.zone: must be <= 2147483647`; absent leaves it unlinked) alongside its
/// existing `"team"`, and an optional `"z_span_mm"` (`[min, max]` -> SpawnZone::z_span, same shape
/// rule, message `spawn_zone.z_span_mm: expected [min, max]`). Each `objectives[i]` object may
/// also carry an integer `"zone"` (the index of the `"zones"` entry it links to ->
/// MapObjective::zone_index; absent leaves it `k_objective_unlinked`): a negative one fails
/// `objective.zone: must be >= 0`, one above 2147483647 `objective.zone: must be <= 2147483647`, a
/// non-integer (1.5, a string) fails `objective.zone: expected an integer`. Whether the index
/// exists and the zone is a flag zone is checked by bakeMap.
/// A structure of kind "frustum" requires "bottom_radius_mm" (> 0, `structure.bottom_radius_mm
/// must be > 0`), "top_radius_mm" (>= 0, `structure.top_radius_mm must be >= 0`) and
/// "half_height_mm" (> 0, `structure.half_height_mm must be > 0`), mapped to radius_mm,
/// top_radius_mm, half_z_mm; kind "sphere" requires "radius_mm" (> 0, `structure.radius_mm must
/// be > 0`). A missing required key fails with the existing requireMember message
/// (`structure: missing required field "<key>"`); a present key that is not a number fails with
/// readNumber's message (`structure.<key>: expected a number`, e.g. `structure.bottom_radius_mm:
/// expected a number`), as does a non-number play-area radius (`manifest.play_bounds.radius_mm:
/// expected a number`). An unknown kind fails with
/// `structure.kind: unknown value "<v>" (expected box|wedge|arc|frustum|sphere|bend)`. Sphere and
/// frustum
/// accept ground_relative, mirror, the three colour keys and yaw_deg (stored, ignored by the
/// shape) like every kind.
/// Every kind may carry "grid_offset_mm": [x, y, z] (numbers, default 0; anything else fails
/// `structure.grid_offset_mm: expected an array of 3 numbers`), stored in grid_offset_x/y/z_mm
/// (render only: the structure's grid phase; a cut adds each piece's offset from its host to it
/// and the join pass may replace a pipe's y).
/// A structure may carry "carve_terrain" (bool, default false), "carve_bottom_mm" (number,
/// default 0) and "carve_inset_mm" (number >= 0, default 0), stored in StructurePlacement.
/// "carve_bottom_mm" or "carve_inset_mm" on a structure without `"carve_terrain": true` fails
/// `structure.carve_bottom_mm needs carve_terrain` / `structure.carve_inset_mm needs
/// carve_terrain`; a negative inset fails `structure.carve_inset_mm must be >= 0`;
/// "carve_terrain": true on an arc or bend fails `structure.carve_terrain: not supported for an
/// arc or bend`. A non-bool "carve_terrain" fails `structure.carve_terrain: expected a boolean`;
/// a non-number bottom or inset fails `structure.carve_bottom_mm: expected a number` (likewise
/// inset). The checks run in this order: carve_terrain's type, bottom without carve, inset
/// without carve, the two number types, negative inset, arc or bend.
/// A box may carry either `"top_inset_mm": [neg_x, pos_x, neg_y, pos_y]` (mapped to the four
/// top_inset_* fields; not an array of 4 -> `structure.top_inset_mm must be an array of 4
/// numbers`) or `"top_scale": s` (`0 < s`, else `structure.top_scale must be > 0`), which sets
/// each axis's two insets to `(1 - s) * half` of that axis (s > 1 gives negative insets, an
/// overhanging top). Both keys fail `structure.top_inset_mm and structure.top_scale are
/// exclusive`; either key on a non-box fails `structure.top_inset_mm and structure.top_scale
/// apply only to a box`; a box with a half extent <= 0 fails `structure.half_mm must be > 0 on
/// a box`; a box whose top extents are not positive (boxShapeValid false with positive halves)
/// fails `structure top face has no area`. A box may carry `"cuts": [{"center_mm": [x, y, z],
/// "half_mm": [hx, hy, hz]}, ...]` (host-local mm, into StructurePlacement::cuts in order); "cuts"
/// on any other kind fails `structure.cuts: only a box can be cut`, a non-array fails
/// `structure.cuts must be an array`, and a cut half extent <= 0 fails `structure.cuts.half_mm
/// must be > 0`.
/// A box or wedge may carry "pitch_deg" and "roll_deg" (numbers in degrees, default 0, stored as
/// pitch_rad and roll_rad = degrees * pi / 180; the rotation is StructurePrimitive::pitch_rad's).
/// These checks run after every other check of the structure, in this order: either key on any
/// other kind, whatever its value, fails `structure.pitch_deg and structure.roll_deg apply only to
/// a box or wedge`; a non-number fails `structure.pitch_deg: expected a number` (then likewise
/// roll); pitch outside [-90, 90] fails `structure.pitch_deg must be in [-90, 90]`, then roll
/// outside [-180, 180] `structure.roll_deg must be in [-180, 180]` (both bounds included). A
/// tilted structure -- pitch or roll non-zero, -0 counting as 0 -- with "carve_terrain": true
/// fails `structure.carve_terrain: not supported on a tilted box or wedge`, then one with at least
/// one cut `structure.cuts: not supported on a tilted box` (an empty "cuts" array is no cut), then
/// a tilted wedge with a half extent <= 0 `structure.half_mm must be > 0 on a tilted wedge` (an
/// untilted wedge's half extents stay unchecked).
/// An arc may carry `"slope": s` (a number, default 0, into StructurePrimitive::slope) and
/// `"bowl_ends": "none" | "start" | "end" | "both"` (default none, into
/// StructurePlacement::bowl_start / bowl_end; any other string fails `structure.bowl_ends:
/// unknown value "<v>" (expected none|start|end|both)`). Bowl ends other than none need slope ==
/// 0 (`structure.bowl_ends needs a level pipe`), sweep_start_rad == -sweep_rad / 2 within 1e-9
/// (`structure.bowl_ends needs a sweep centred below the axis`) and sweep_rad <= pi + 1e-9
/// (`structure.bowl_ends needs a sweep of at most 180 degrees`), checked in that order. "slope"
/// on any other kind fails `structure.slope: only an arc can slope` and "bowl_ends"
/// `structure.bowl_ends: only an arc has bowl ends`. Kind "bend" (StructureKind::k_bend) reads
/// the arc's cross-section keys -- required "radius_mm" and "sweep_deg", optional
/// "sweep_start_deg" (0), "concave" (true), "thickness_mm" (300), "edge" (straight) -- plus
/// required "bend_radius_mm" and "bend_deg" (degrees, into bend_rad), and fails, in this order,
/// `structure.radius_mm must be > 0`, `structure.thickness_mm must be >= 0 on a bend`,
/// `structure.sweep_deg must be > 0 on a bend`, `structure.bend_deg must be in (0, 360]`,
/// `structure.bend_radius_mm must be >= 0`; a corner (bend_radius_mm > 0) with bend_radius_mm <
/// radius_mm + (concave ? thickness_mm : 0) fails `structure.bend_radius_mm must be >= radius_mm
/// (+ thickness_mm when concave): the tube may not cross its own axis`; a bowl (bend_radius_mm
/// 0) whose sweep [sweep_start, sweep_start + sweep] lies neither within [0, 180] nor within
/// [-180, 0] degrees (1e-9 rad slack) fails `structure: a bowl (bend_radius_mm 0) needs its
/// cross-section on one side of its axis (sweep_start_deg to sweep_start_deg + sweep_deg within
/// [0, 180] or [-180, 0])`. A bend accepts the common keys like every kind.
/// A layer entry may carry `"bounded"` (boolean, default false; a non-boolean value fails like
/// every other boolean key). It is accepted only on an odd layer index, else
/// `layer.bounded: only a ceiling layer (odd index) can be bounded`.
/// A layer entry with a member `kind_mask` (whatever its value) fails
/// `layer.kind_mask: not supported; a slab ends at a bounded pair's footprint or a void region`.
/// An optional top-level `refine` must be an integer in [1, `k_max_refine`], else
/// `manifest.refine must be an integer in [1, 16]`; absent means 1.
/// A structure of kind "capsule" requires "radius_mm" (> 0, `structure.radius_mm must be > 0`)
/// and takes "half_length_mm" (default 0, >= 0, `structure.half_length_mm must be >= 0`, into
/// half_z_mm), "tilt_deg" (default 0, in [0, 90] inclusive, `structure.tilt_deg must be in [0,
/// 90]`, into pitch_rad) and "tilt_toward_deg" (default 0, any number, into yaw_rad): the axis
/// leans tilt_deg from vertical, its top end toward tilt_toward_deg counter-clockwise from +x.
/// "yaw_deg" on a capsule fails `structure.yaw_deg: a capsule takes tilt_toward_deg`;
/// "tilt_deg" or "tilt_toward_deg" on another kind fails `structure.tilt_deg and
/// structure.tilt_toward_deg apply only to a capsule`; "pitch_deg"/"roll_deg" on a capsule fail
/// the box-and-wedge tilt rule; `"carve_terrain": true` on a capsule fails
/// `structure.carve_terrain: not supported for a capsule`. These checks run in the order listed,
/// after the checks every kind shares. The tilt-key check on another kind runs after that kind's
/// own checks (its required keys and value rules), so a frustum with a bad radius and a
/// "tilt_deg" fails on the radius. The unknown-kind message reads `structure.kind: unknown
/// value "<v>" (expected box|wedge|arc|frustum|sphere|bend|capsule)`.
/// An optional top-level "features" array (else `manifest.features must be an array`) fills
/// `spec.features` in order. Each entry is an object with "look" ("rock", "cliff" or "crystal"),
/// optional "seed" (an integer in [0, 4294967295]; absent: the entry's index), optional
/// "mirror" (bool, default true), optional "fill_color"/"grid_color"/"outline_color" (the layer
/// colour rule; each is copied into every block placement that lacks it), and one shape form:
/// "blocks", a non-empty array of structure objects parsed as top-level structures, except that
/// kind arc or bend fails `kind <kind> cannot be a feature block` and "mirror", "carve_terrain",
/// "carve_bottom_mm", "carve_inset_mm", "cuts", "slope" or "bowl_ends" fails `"<key>" is not
/// supported in a feature block` and an `outline_color` that is a string fails
/// `<block>: "outline_color" must be a colour in a feature block`; or, without "blocks", for a
/// rock or crystal the capsule keys "center_mm", "radius_mm", "half_length_mm", "tilt_deg",
/// "tilt_toward_deg" and "ground_relative" on the entry itself, parsed as one capsule block; or,
/// without "blocks", for a cliff "points_mm" (2 to 64 [x, y] points, no two consecutive equal),
/// "half_width_mm" (> 0) and "z_mm" ([bottom, top], bottom < top, absolute z), expanded into 2n - 1
/// blocks: for each point a frustum at (x, y, (bottom + top) / 2) with radius_mm = top_radius_mm =
/// half_width_mm and half_z_mm = (top - bottom) / 2, and between consecutive points P, Q a box at
/// ((P + Q) / 2, (bottom + top) / 2) with yaw atan2(Q.y - P.y, Q.x - P.x) and half extents
/// (|Q - P| / 2, half_width_mm, (top - bottom) / 2), in the order point 0, segment 0, point 1,
/// ..., point n - 1. Failures read `manifest.features[<i>]: <reason>` with the first that
/// applies: "expected an object"; "look must be rock, cliff or crystal"; "unknown field
/// \"<key>\"" (a key outside the form's set: every form allows look, seed, mirror and the three
/// colour keys; the blocks form adds blocks; the capsule form the six capsule keys; the cliff
/// form points_mm, half_width_mm and z_mm); "seed must be an integer in [0, 4294967295]";
/// "blocks must be a non-empty array"; "cliff needs 2 to 64 points" (also when "points_mm" is
/// missing or not an array of [x, y] number pairs); "half_width_mm must be > 0" (also when it is
/// missing or not a number); "z_mm must be [bottom, top] with bottom < top" (also when it is
/// missing or not two numbers); "cliff points <k> and <k+1> coincide". A block's failure reads
/// `manifest.features[<i>].blocks[<j>]: <reason>` (the three block reasons above or the
/// structure's own message); the capsule form's reads `manifest.features[<i>]: <the structure's
/// own message>`. A bad feature colour, "team" included, reads `manifest.features[<i>]:
/// structure.<key>: expected [r, g, b, a] in [0, 1]`, and a bad "mirror" value reads
/// `manifest.features[<i>]: <the structure's own message for that key>`.
/// Optional top-level "modes": an array of distinct strings, each "one_flag" or "two_flag",
/// setting the matching `flag_modes` member; absent or [] gives no modes. Failures:
/// `manifest.modes must be an array` (not an array); `manifest.modes: unknown mode "<text>"` (an
/// element that is not one of the two strings; a non-string element prints as its JSON dump);
/// `manifest.modes: duplicate "<text>"` (a repeat).
/// Optional top-level "spawn_layer" and "overview_layer": each a JSON integer in
/// [0, 4294967295], setting the matching ManifestSpec member; absent leaves it unset. Failures:
/// `manifest.spawn_layer must be an integer in [0, 4294967295]` (not an integer, negative, too
/// large, or a non-integral number); the same text with overview_layer.
ManifestSpec parseManifest(std::string const& json_text);

/// \brief Loads a 16-bit grayscale PNG. Rejects 8-bit (or otherwise
/// non-16-bit) input.
/// \throws std::runtime_error on any read/format error.
LayerImage loadHeightmapPng(std::string const& path);

/// \brief One decoded equirectangular sky image: 8-bit RGBA, row 0 at the
/// image's top (its native row order -- unlike LayerImage, no south-edge
/// flip: an equirectangular map's top row is the zenith by convention).
struct SkyboxImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;  // width * height * 4 bytes
};

/// \brief Loads an 8-bit JPG/PNG as RGBA8 (stb_image), any source channel
/// count widened to RGBA.
/// \throws std::runtime_error on any read error.
SkyboxImage loadSkyboxImage(std::string const& path);

/// \brief Resamples an equirectangular image into six cube faces (Skybox
/// face order +X,-X,+Y,-Y,+Z,-Z, z-up world).
/// \pre `image.width * image.height > 0`; `face_size` is a power of two in
/// [64, 2048].
/// \detail Each face has its own (normal, right, up) unit basis: +X
/// {(1,0,0),(0,1,0),(0,0,1)}, -X {(-1,0,0),(0,-1,0),(0,0,1)}, +Y
/// {(0,1,0),(-1,0,0),(0,0,1)}, -Y {(0,-1,0),(1,0,0),(0,0,1)}, +Z
/// {(0,0,1),(1,0,0),(0,1,0)}, -Z {(0,0,-1),(1,0,0),(0,-1,0)} -- the four
/// side faces (+-X, +-Y) share world +Z as their "up", the two pole faces
/// (+-Z) use world +Y ("north") as theirs. For texel (row, col) of a
/// face_size square face let sc = 2*(col + 0.5)/face_size - 1 and
/// tc = 1 - 2*(row + 0.5)/face_size (row 0/top -> tc = +1); the outward
/// direction is d = normalize(normal + sc*right + tc*up). That direction
/// maps to the equirect source as lon = atan2(d.y, d.x) - yaw_deg (in
/// radians), lat = asin(clamp(d.z, -1, 1)); u = 0.5 - lon/(2*pi) wraps to
/// [0, 1), v = 0.5 - lat/pi clamps to [0, 1] (v = 0 is the image's top row,
/// matching SkyboxImage's row-0-is-zenith convention); bilinear sample,
/// wrapping u and clamping v at the image edge. Pure. A single-colour image
/// yields six single-colour faces; an image whose top half (row <
/// image.height/2) is white and bottom half black yields a +Z face that is
/// entirely white and a -Z face that is entirely black (every direction on
/// those two faces keeps |d.z| >= 1/sqrt(3), so it never crosses the
/// equator), and each of the four side faces is white for texel rows <
/// face_size/2 (tc > 0) and black for rows >= face_size/2 (tc <= 0, the
/// exact equator row aside) since d.z's sign there follows tc's sign
/// exactly. Rotating yaw_deg by +90 shifts every face's sampled longitude
/// by -90 degrees, so the +X face (whose un-rotated centre direction has
/// lon = 0) samples what the +Y face originally sampled (lon = 90 degrees)
/// and vice versa -- a left/right-split image swaps which of those two
/// faces reads which half.
[[nodiscard]] Skybox bakeSkybox(SkyboxImage const& image, std::uint32_t face_size, double yaw_deg);

/// \brief Rotates a plan point about the origin by `quarter_turns` counter-clockwise quarter turns
///   seen from +z: one turn maps (x, y) -> (-y, x); 0 is the identity.
/// \pre `quarter_turns` in [0, 3]; otherwise throws std::invalid_argument.
[[nodiscard]] RegionPoint rotatePointQuarterTurns(RegionPoint p, int quarter_turns);

/// \brief The whole baked map reflected east<->west ((x, y) -> (-x, y)) when `flip_x`, then turned
///   `quarter_turns` times as rotatePointQuarterTurns turns a point: every layer's grid, heights,
///   normals and pair_bounded, width_m/depth_m (swapped on an odd turn count), structures (centre +
///   yaw, yaw wrapped with std::remainder(yaw, 2*pi) into [-pi, pi]; a quarter turn keeps pitch_rad
///   and roll_rad; a flip goes through reflectStructureX, which also negates roll_rad, so a box
///   also swaps its top_inset_neg_y_mm and top_inset_pos_y_mm and a tilted or tapered box's
///   containment mirrors with it), regions, spawn zones and zones (footprints; polygon points
///   rewritten in place, a flip reversing each polygon's own vertex order), objectives (x, y),
///   signs (x, y like an objective; a set yaw_rad becomes pi - yaw under the flip, then gains pi/2
///   per quarter turn, wrapped with std::remainder(yaw, 2*pi) into [-pi, pi]), terrain paints
///   (vertices like points; a flip negates every sweep_deg, order kept), callouts (vertices like
///   points, order kept), play_bounds (when set: a rectangle's two corners (min, min) and (max,
///   max) transformed the same way and re-normalised per axis with std::minmax; a circle's centre
///   transformed like a point, its radius kept). Skybox, cell_size_m, bounds_style and every
///   z/height field are untouched; the region index is rebuilt. `structure_grid` is left as it was
///   while the structures move, so a map that carries a grid must be gridded again
///   (buildStructureGrid) before it is queried. The order of structures and spawn zones is kept, so
///   `StructureStyle::outline_spawn_zone` stays valid.
/// \detail Grid rule for one turn on a w x h layer: the result is h wide, w high and
///   new[iy'][ix'] = old[h-1-ix'][iy'], normal (nx, ny) -> (-ny, nx); a flip is
///   new[iy][ix] = old[iy][w-1-ix], nx -> -nx. Rigid: sampleGround(result, T(p)) equals
///   sampleGround(map, p) in height with the transformed normal for every p inside the extent, and
///   structureContainsPoint agrees likewise. `flip_x == false && quarter_turns == 0` returns the
///   map unchanged (index rebuilt). Pure, no I/O.
/// \pre `quarter_turns` in [0, 3] (std::invalid_argument otherwise); every layer's grid matches
///   layer 0's dimensions (bakeMap guarantees it; violated -> std::invalid_argument).
[[nodiscard]] GameMap transformMapOrientation(GameMap map, bool flip_x, int quarter_turns);

/// \brief The azimuth of a horizontal direction after the map's bake-time orientation.
/// \pre `quarter_turns` in [0, 3]; `azimuth_rad` finite.
/// \detail The flip comes first and mirrors x (azimuth a becomes pi - a), then each quarter turn
///   adds pi / 2 (counter-clockwise seen from +z). The result is wrapped into [-pi, pi]. With no
///   flip and no turn it returns the input wrapped. A sign's yaw and a sun's azimuth both go
///   through this function.
[[nodiscard]] double orientedAzimuthRad(double azimuth_rad, bool flip_x, int quarter_turns);

/// \brief Height in millimetres by which a carve region's top lies above the map's highest
///   layer sample.
inline constexpr double k_carve_sky_margin_mm = 1000.0;

/// \brief How far above a void k_z_span region's bottom a layer must lie, in mm, before the
///   region counts as removing it for the bake's normals (the lateral-wall step tolerance of
///   world/volume_sample; engineering).
inline constexpr double k_span_cut_slack_mm = 2.0;

/// \brief The most zones a map may declare: what the match state and a match event can name.
inline constexpr std::size_t k_max_map_zones = 255;

/// \brief The longest zone name a map may declare, in bytes: as a callout's name.
inline constexpr std::size_t k_max_zone_name_bytes = 32;

/// \brief Bakes a parsed manifest + its decoded layer images into a
/// GameMap: decodes heights (finite at every sample of every layer), bakes normals, validates
/// layer dimensions and order, and copies the flat structure list (absolute z).
/// \detail `images[i]` pairs with `spec.layers[i]`. The layer count must be odd: layer 0, then
/// ceiling/ground pairs (else `bake: layers past 0 must come in ceiling/ground pairs (odd total
/// layer count)`). Sample (ix, iy) of a `w x h` grid sits in plan at x = ix * cell - (w - 1) *
/// cell / 2, y = iy * cell - (h - 1) * cell / 2 (cell the baked `cell_size_m`), so the grid is
/// centred on the origin and `width_m = (w - 1) * cell`, `depth_m = (h - 1) * cell`. Every vertical
/// face is a region's boundary (world/region.hpp). A box whose placement has `cuts` is first
/// replaced by expandBoxCuts(host, cuts, authored index) -- after its style and ground_relative z
/// (see ground_relative below) are resolved -- and each piece is then emitted followed by its own
/// mirror copies; cuts on a non-box placement fail `structure.cuts: only a box can be cut`. An arc
/// whose placement has bowl_start / bowl_end is followed, after its own z is resolved, by
/// bowlEndsFor(arc, bowl_start, bowl_end), each bowl then emitted with its own mirror copies like a
/// cut piece. After mirror expansion, markJoinedPipeEnds runs over the whole structure list (before
/// transformMapOrientation, whose reflectStructureX keeps the joined flags and grid offsets
/// consistent through flipLocalY). Each piece's grid_offset_* is the host's own grid_offset_* plus
/// the piece's local offset from the host centre; an uncut structure keeps its grid_offset_*
/// unchanged. The seam warning stays one per authored structure. Structures are mirrored per the
/// active seams through reflectStructureX/reflectStructureY (structure_reflect.hpp): each copy's
/// centre and yaw reflect, its roll_rad negates (pitch_rad kept) and a box swaps its local-y top
/// insets (top_inset_neg_y_mm <-> top_inset_pos_y_mm), so for every point p
/// structureContainsPoint(copy, reflected p) equals structureContainsPoint(original, p), tapered
/// and tilted boxes and wedges included. Places spec.regions (mirrored per
/// the active seams, like structures) onto the map, validates them, and builds the region index
/// against the final (mirrored) extent. Two void k_layer_gap regions with the same base_layer whose
/// closed footprints overlap or come within 1 mm of each other fail `bake: regions <i> and <j> are
/// layer_gap voids over base_layer <n> whose footprints touch; author them as one region` (i < j,
/// the first such pair in map order; carves are k_z_span and never take part): a body near their
/// shared edge would meet the one void's wall while the other void stands open beyond it.
/// `skybox_image` must be set exactly when `spec.skybox` is set with a non-empty `equirect_path`
/// (else "bake: manifest skybox image and skybox equirect must both be present or both absent"); it
/// is baked via `bakeSkybox` into `GameMap::skybox`'s faces. Without `spec.skybox` the map's
/// `skybox` stays at its default (`face_size` 0, `stars` 1, no sun). With it, with or without an
/// image, `skybox.stars` is `spec.skybox->stars` and, with `spec.skybox->sun`, `skybox.sun` holds
/// `orientedAzimuthRad(azimuth, spec.flip_x, spec.rotate_quarter_turns)`, the elevation and the
/// diameter in radians, and the sun's colour, intensity and ambient unchanged; `skybox.yaw_deg`
/// does not move the sun; without a sun `skybox.sun` is empty. After validateSpawnZones the map
/// passes through transformMapOrientation(spec.flip_x, spec.rotate_quarter_turns); the faces are
/// then baked with `spec.skybox->yaw_deg + 90 * spec.rotate_quarter_turns` so the sky turns with
/// the world (a flip leaves the sky as authored). Layer styles are copied from
/// spec.layers[i].style. `map.zones = spec.zones` (copied verbatim -- never mirror-expanded, unlike
/// spawn zones), then validated (`validateZones`): first at most k_max_map_zones zones (else
/// "bake: the map declares K zones, more than 255"), then per zone, in map order: `owner` in [0,
/// k_max_teams] (else "bake: zone N names team M, outside [0, k_max_teams]"), a well-formed
/// footprint reaching the map (validatePlanShape), its anchor inside or on its own footprint
/// (`pointInOrOnPlanShape`, boundary included; the same rule holds for a spawn zone's anchor) (else
/// "bake: zone N has its anchor outside its own footprint"), a non-empty name of at most
/// k_max_zone_name_bytes bytes (else "bake: zone N has a name longer than 32 bytes"), a set z_span
/// with min < max (else "bake: zone N z_span_mm needs min < max"; spawn zones likewise, "bake:
/// spawn_zone N z_span_mm needs min < max", checked in validateSpawnZones; a mirrored spawn-zone
/// copy keeps its span) and a name unique among `spec.zones` (else "bake: zone N duplicates the
/// name \"...\""). Each spawn zone's
/// `zone_index` is then checked against `map.zones.size()` (unlinked
/// (`k_spawn_zone_unlinked`) always passes; else "bake: spawn_zone N links zone M, but the map
/// declares K zones" when out of range) alongside its existing team/footprint/anchor checks. The N
/// of a spawn-zone message indexes the baked list `map.spawn_zones`: each authored spawn zone in
/// manifest order, followed directly by its reflected copies when its placement has `mirror` set
/// (across x = 0, then across y = 0, then across both, each only when the map mirrors that way).
/// A copy has a reflected footprint and keeps its original's team, z_span and `zone_index`. So N is
/// the manifest index as long as no earlier spawn zone was copied. Each objective's team is checked
/// next, in order (above k_max_teams fails "bake: objective J names team T, outside [0, 4]", the 4
/// being k_max_teams). That objective's `zone_index` is then checked like a spawn zone's, before
/// its extent check (`k_objective_unlinked` always passes; else "bake: objective J links zone M,
/// but the map declares K zones").
/// `spec.play_bounds`/`spec.bounds_style` are copied onto the map (bounds_style verbatim); when
/// play_bounds is set its boundsAabb must lie within the mirror-expanded extent, inclusive (else
/// "bake: play_bounds lies outside the map extent"), and every spawn-zone anchor, zone anchor
/// (planShapeAnchorMm) and objective must lie inside it, inclusive (else "bake: spawn_zone N has
/// its anchor outside the play bounds" / "bake: zone N has its anchor outside the play bounds" /
/// "bake: objective N stands outside the play bounds") -- checked before transformMapOrientation,
/// in the authored (pre-flip/rotate) frame. `map.flag_modes = spec.flag_modes`, validated after
/// the objective play-bounds check against the objectives: one_flag set and no
/// k_flag_stand with team 0 that links no zone fails `bake: modes one_flag needs a team-0 flag
/// stand` (a stand linked to a zone does not count); two_flag set
/// and no team-1 or no team-2 k_flag_stand fails `bake: modes two_flag needs a team-1 and a team-2
/// flag stand`. Flag stands without a declared mode are allowed. Directly after the flag-mode check
/// the flag zones are validated; the first failure in this order is reported:
/// 1. objectives in order, each: linked to a zone that is not k_flag -> `bake: objective J links
///    zone M, which is not of kind flag`; linked with team != 0 -> `bake: objective J links a zone,
///    so its team must be 0`.
/// 2. spawn zones in baked order (copies included, I as N above): linked to a k_flag zone with
///    team != 0 -> `bake: spawn_zone I links the flag zone M, so its team must be 0`.
/// 3. k_flag zones in order, each: owner != 0 -> `bake: zone M of kind flag must have owner 0`;
///    flag_modes.two_flag not set -> `bake: zone M of kind flag needs modes two_flag`; linked flag
///    stands != 1 -> `bake: zone M of kind flag needs exactly one linked flag stand, has K`; no
///    linked spawn zone -> `bake: zone M of kind flag has no linked spawn zone`.
/// 4. authored spawn zones in manifest order, whether or not the map mirrors: `mirror` set and
///    linked to a k_flag zone -> `bake: spawn_zone I links the flag zone M, so it must not be
///    mirrored` (I the manifest index).
/// 5. only on a map with a k_flag zone, for team 1 and then 2: no spawn zone serves the team under
///    the authored owners (zoneTeamServes over effectiveSpawnZoneTeam) -> `bake: a map with a flag
///    zone needs a spawn zone for team T outside it`.
/// `map.signs = spec.signs` (never
/// mirror-expanded), each validated before transformMapOrientation, failing `manifest.signs[<i>]:
/// <reason>` with the first that applies: a k_text sign's text empty ("text is empty") or holding a
/// byte outside printable ASCII other than '\n' ("text holds a character outside printable ASCII");
/// a name sign's non-empty text failing parseManifest's prefix rules (the same "prefix ..."
/// reasons); a stats sign with non-empty text ("stats sign carries text"); a weapon source with
/// weapon k_none or out of range ("unknown weapon \"<byte>\""); a suit source with a suit out of
/// range ("unknown suit \"<byte>\""); height_mm not > 0 ("height_mm must be > 0"); max_distance_mm
/// not >= 0 ("max_distance_mm must be >= 0"); |x_mm| or |y_mm| beyond the mirror-expanded map's
/// half extent ("position outside the map"). `map.terrain_paints = spec.terrain_paints` (never
/// mirror-expanded, no extent check: a paint may reach beyond the map), validated in map order
/// before transformMapOrientation, failing `bake: terrain_paints[<i>] <reason>` with the first that
/// applies. Per paint the outline is checked first (paintOutlineError's message); then, for each
/// bit k set in layer_mask in ascending order, layer existence, the paint cap and the edge cap, in
/// that order, with that paint counted in: "layer <k> does not exist" (k >= map.layers.size());
/// "layer <k> has more than 8 paints" (more than k_max_terrain_paints_per_layer paints hold layer
/// k; <i> is the first paint over the cap); "layer <k> has more than 96 paint edges" (the outline
/// sizes of the paints holding layer k sum past k_max_terrain_paint_edges_per_layer; <i> is the
/// first paint to cross it). The cap numbers are spelled from the constants. `map.callouts =
/// spec.callouts` (never mirror-expanded, no extent check), each validated in map order before
/// transformMapOrientation, failing `manifest.callouts[<i>]: <reason>` with the first that applies:
/// "name is empty"; "name holds a character outside printable ASCII"; "name is longer than 32
/// bytes"; "needs at least 3 points"; "has more than 64 points"; "duplicate name \"<name>\""
/// (byte-equal to an earlier entry's name). The numbers are spelled from the constants.
/// `map.structure_style` is copied from `spec.structure_style`; every emitted structure (including
/// mirror copies) gets `style` = `spec.structure_style` with each present placement optional
/// (`fill_color`, `grid_color`, `outline_color`) overlaid on top. Directly after validateSpawnZones
/// each structure from a placement with `outline_team` (cut pieces, bowl ends and mirror copies
/// included) gets `style.outline_spawn_zone` = the index in `map.spawn_zones` whose
/// planShapeAnchorMm is nearest in plan to that structure's own centre, the lowest index on a tie;
/// the centre need not lie in that zone. Every other structure keeps k_no_outline_spawn_zone. A map
/// without spawn zones fails `bake: structure N has outline_color "team", but the map declares no
/// spawn zones` (N the authored index of the first such structure). Non-fatal authoring warnings
/// ("map_compile: warning: ..." lines: a structure or circle region on a mirror seam, a void region
/// entirely inside another of the same interval) are written to `warnings`, which defaults to
/// std::cerr. No file I/O. Each layer's `pair_bounded` is its LayerSource::bounded. A bounded layer
/// N must be a ceiling layer with a layer above (`bake: layer N is bounded but is not a ceiling
/// layer with a ground layer above it`) and at least one region with sign k_solid, extent
/// k_layer_gap and base_layer N must exist after mirror expansion (`bake: layer N is bounded but no
/// solid layer_gap region has base_layer N`).
///
/// Layer order. At every grid sample the layers present
/// are compared bottom to top, each with the next present one; the upper may lie at most 1e-4 m
/// under the lower, else `bake: layer U dips below layer L at pixel (x, y): ...` with U and L the
/// two compared. Every layer is present at every sample, except the two layers of a bounded pair at
/// a sample farther than two grid cells (in x or in y) from every footprint region of that pair,
/// which are left out there; a sample within one cell of a footprint always counts, one between one
/// and two cells away may or may not. Every sample of a cell a footprint touches counts, so
/// inverted pair samples under a footprint fail the bake. So a bounded pair's samples are
/// unconstrained far from its footprints, and the layers above and below it must be ordered against
/// each other there. The check runs after regions are placed and validated, so a region error is
/// reported before a layer-order error.
///
/// Normals. A surface sample's normal is `normalize(-sx, -sy,
/// 1)`, where the slope `sx` along x is `(h(x+1) - h(x-1)) / (2 * cell)` over the layer's own
/// heights, `(h(x+1) - h(x)) / cell` or
/// `(h(x) - h(x-1)) / cell` when one neighbour is absent, and 0 when both are; `sy` likewise
/// along y. A neighbour is absent off the grid.
/// On a map with at least one bounded pair two more rules apply, in the map's final frame before
/// flip and rotation:
/// - A layer of a bounded pair: a neighbour the pair does not use (`pairSampleInUse`) is absent.
///   A sample the pair does not use takes neither rule of this paragraph (the span-cut rule
///   below still applies to it).
/// - Along each axis, take the two plan points half a cell from the sample towards its two
///   neighbours. A point counts as inside when it lies in or on the plan shape of a footprint
///   region (`pointInOrOnPlanShape`): for a layer of a bounded pair the footprints of that pair,
///   for every other layer the footprints of all bounded pairs. When exactly one of the two
///   points is inside, the neighbour on one side is absent: for a layer of the pair the outside
///   one, for any other layer the inside one.
/// So no slope is taken across a footprint's border: a pair's layers take their border normals
/// from inside the footprint and every other layer takes them from outside.
/// Span cuts. On a map with at least one void `k_z_span` region (authored, or baked from a
/// `carve_terrain` structure) one more rule applies to every layer, in the same frame: along
/// each axis, for each of the sample's two neighbours, take the plan point half a cell from the
/// sample towards that neighbour and the height `(h(sample) + h(neighbour)) / 2`. When that
/// point lies in or on the plan shape of such a region (`pointInOrOnPlanShape`) and
/// `z_min_mm + k_span_cut_slack_mm < height < z_max_mm` for it, the neighbour is absent.
/// A neighbour is absent when any rule of this section makes it absent. A sample a bounded
/// pair does not use takes only this rule, over its layer's own heights with every on-grid
/// neighbour present before it, so with no span cut near it it keeps its first-paragraph
/// normal.
/// So no slope is taken through terrain a span cut removes: a sample beside a cut takes its
/// normal from the side that is still there, a flat floor beside a cut-away rise has normal
/// (0, 0, 1), and a map with neither a bounded pair nor a void `k_z_span` region bakes exactly
/// the first paragraph.
/// ground_relative. A structure's or objective's ground_relative z is its authored z plus
/// `topSurfaceHeight` at its (x, y): for a structure on the map with its authored regions and
/// without any carve region, for an objective on the finished map (carve regions included). In a
/// column with one layer and no region this is layer 0's height, bit for bit.
/// Carve regions. For every structure whose placement has `carve_terrain`, in authored order,
/// one region is appended to `map.regions` after all authored regions and their mirror copies,
/// followed by its own mirror copies when the structure's `mirror` is true (the same copies, in
/// the same order, as an authored region gets). The region is k_void, k_z_span, base_layer 0,
/// unstyled, with
/// - footprint: plain box: the k_polygon of the four corners (+hx, +hy), (-hx, +hy), (-hx, -hy),
///   (+hx, -hy) of the yaw-local frame rotated by yaw about the centre (world = centre + (lx cos
///   yaw - ly sin yaw, lx sin yaw + ly cos yaw)), hx = half_x_mm - carve_inset_mm, hy = half_y_mm -
///   carve_inset_mm (a cut box: its host's rectangle).
///   Frustum, tapered box (boxIsTapered), wedge and sphere: the footprint lies inside the
///   structure's horizontal cross-section at every terrain height under it. Let [lo, hi] be the
///   lowest and highest finite sample height (MapLayer::heights_m times 1000, every layer) over the
///   samples of every grid cell that the axis-aligned bounding rectangle of the bottom outline
///   touches (sample x = -width_m * 500 + ix * cell_size_m * 1000, likewise y; the index range is
///   the floor of the rectangle's low edge to the ceiling of its high edge, clamped to the grid),
///   the bottom outline being a box's or wedge's yaw-rotated bottom rectangle, a frustum's bottom
///   circle and a sphere's circle of radius radius_mm; lo and hi are then clamped to the
///   structure's own z range (a sphere's centre z -+ radius_mm). When no layer has a finite sample
///   under the outline, lo = hi = the structure's lowest z, so a frustum, a tapered box and a wedge
///   carve their bottom outline and a sphere's cross-section vanishes. Frustum: the k_circle about
///   the centre of radius min(r(lo), r(hi)) - carve_inset_mm, r the radius interpolated linearly
///   from radius_mm at the bottom to top_radius_mm at the top. Sphere: likewise with r(z) =
///   sqrt(radius_mm^2 - (z - centre z)^2). Tapered box: the yaw-rotated k_polygon, corners in the
///   same order, with local sides at x = +(half_x_mm - n(top_inset_pos_x_mm) - carve_inset_mm), x =
///   -(half_x_mm - n(top_inset_neg_x_mm) - carve_inset_mm), likewise y, where n(inset) = max(t(lo)
///   * inset, t(hi) * inset) and t(z) = (z - bottom z) / (2 half_z_mm). Wedge (its top rising from
///   the bottom at local -x to the top at local +x): the tapered-box polygon with inset 2 half_x_mm
///   on the -x side and none elsewhere, so only the -x side moves in, to where the top meets the
///   highest terrain under it, and the wedge stands in no moat. Frustum and sphere ignore yaw;
/// - z_min_mm: the structure's lowest z (centre z - half_z_mm, a sphere's centre z - radius_mm,
///   after ground_relative) + carve_bottom_mm;
/// - z_max_mm: the highest finite height of any layer sample of the map (MapLayer::heights_m
///   times 1000), + k_carve_sky_margin_mm.
/// A reduced radius <= 0, or a polygon whose width along a local axis is <= 0, fails
/// `structure.carve_inset_mm leaves no footprint`. This check runs first, so it also fires with
/// carve_inset_mm 0 when the cross-section itself vanishes (a sphere resting on flat terrain or
/// buried under it, a cone whose tip the terrain reaches, a wedge whose top edge the highest
/// terrain under its bottom rectangle reaches, as on a slope that rises over the wedge); then
/// z_min_mm >= z_max_mm fails `bake: structure <i> carves nothing: its carve bottom lies above
/// the terrain` (<i> the authored index); a carving arc or bend fails `structure.carve_terrain:
/// not supported for an arc or bend`. Carve regions pass the same validation as authored ones
/// (validateRegions runs again when any was added; its warnings may repeat), and the region index
/// covers them. A cut box emits one carve for the host, none per piece. A ground_relative
/// structure is placed before any carve exists, so it stands on the uncut surface. Like every
/// region, carves go through transformMapOrientation. exportMap writes a carve as a plain region.
/// Refine. With `N = spec.refine > 1`: `spec.cell_size_mm` must be a multiple of `N`, else
/// `bake: cell_size_mm must be a multiple of refine`. After mirror expansion each layer's `W x H`
/// heights are replaced by `refineHeights(heights, W, H, N)`, run on the millimetre heights as
/// doubles before they are cast to float metres. With more than one layer every layer is refined,
/// then `restoreLayerOrder` runs for each pair of neighbouring layers bottom up (layer `i + 1`
/// against the corrected layer `i`), all before any normal is baked. So layers that touch over a
/// whole authored cell touch over that whole cell after refinement, and layers ordered at an
/// authored cell's four corners do not cross inside it. The baked map has `cell_size_m =
/// spec.cell_size_mm / N / 1000`, grid `refinedGridSize(W, N) x refinedGridSize(H, N)` and the
/// unrefined `width_m` and `depth_m`. Every later step of this function (normals, regions and their
/// index, validation, `ground_relative`, carve regions, orientation) runs on the refined grid. So
/// every authored sample keeps its height at its place; a layer-0 height (the only layer of a
/// single-layer map) lies inside the corner range of the authored cell it is in, and a height of a
/// layer above 0 inside that range grown by `k_layer_contact_mm` on each side. These hold on the
/// millimetre doubles; the cast to float metres moves each height by at most half a float ulp of
/// its metre value. That cast is deterministic and monotone, so samples equal as doubles (touching
/// cells) are equal baked floats, and samples ordered as doubles are not reversed by it. With `N ==
/// 1` the bake is what it was.
/// Features. After the structures and their mirror copies (and before markJoinedPipeEnds and
/// the carve regions), each spec.features entry in order appends its blocks to map.structures as
/// one run: each block's style is spec.structure_style overlaid with its placement's colours, a
/// ground_relative block's z is raised like a structure's, and every block's surface is
/// StructureSurface::k_unstructured; map.features gains {look, index of the run's first
/// structure, block count, seed}. A feature with mirror true is followed by one more run per
/// active mirror copy, in the order X, Y, X then Y, each holding every block reflected by
/// reflectStructureX, reflectStructureY or both (in block order) and its own MapFeature with the
/// same look and seed. Features get no seam warning. So every run lies after every structure
/// that belongs to no run, runs are contiguous and in map.features order, and
/// mapFeaturesError(map) is empty; transformMapOrientation keeps the structure order.
/// Capsules. A capsule in spec.structures or in a feature's blocks with radius_mm not > 0 or
/// half_z_mm not >= 0 (parseManifest never produces one) fails `bake: structure <i>: a capsule
/// needs radius_mm > 0 and half_z_mm >= 0` or `bake: features[<i>].blocks[<j>]: a capsule needs
/// radius_mm > 0 and half_z_mm >= 0`, so every baked capsule has a non-negative half length.
/// A feature whose block_placements is not as long as its blocks fails `bake: features[<i>]:
/// needs one block placement per block`.
/// After the layer-count check, with n = the layer count: map.spawn_layer =
/// spec.spawn_layer.value_or(n - 1) and map.overview_layer =
/// spec.overview_layer, else foldedGroundLayer(map, map.spawn_layer) on the baked layers, so a
/// baked map always has both; a missing spawn_layer means the upmost ground layer and a missing
/// overview_layer the spawn layer, or the first open ground layer above it when the spawn layer
/// is closed (isClosedGroundLayer). Each
/// resolved value g, missing key or not, is validated:
/// - g odd or g >= n: `bake: spawn_layer <g> is not a ground layer (an even index below <n>)`,
///   and the same text with overview_layer;
/// - spawn layer g > 0 with layers[g - 1] pair_bounded: `bake: spawn_layer <g> tops a bounded
/// pair`;
/// - overview layer g with g + 1 < n and layers[g + 1] pair_bounded: `bake: overview_layer <g>
///   lies under a bounded pair` when the manifest names it, `bake: overview_layer <g> (the spawn
///   layer) lies under a bounded pair; name an overview_layer` when it is the folded spawn
///   fallback (checked once the layers are built, after every other check named here).
/// The spawn layer is checked before the overview layer. Mirror, flip and rotate leave both
/// indices as they are.
/// \pre `1 <= spec.refine <= k_max_refine` (parseManifest guarantees it).
/// \throws std::runtime_error on any validation failure.
GameMap bakeMap(ManifestSpec const& spec, std::vector<LayerImage> const& images,
                std::optional<SkyboxImage> const& skybox_image = std::nullopt,
                std::ostream& warnings = std::cerr);

/// \brief `host` minus `cuts`, as boxes that tile exactly the remaining solid.
/// \detail All coordinates are host-local: x, y in the host's yaw frame and z, each relative to
///   the host's centre. Cuts are applied in order; each cut splits every current piece it
///   overlaps (positive volume overlap; touching is not overlap) and keeps the others whole, in
///   place in the piece list. Splitting piece P by cut C:
///   1. The split planes are C's six faces (x = cx0, cx1; y = cy0, cy1; z = cz0, cz1 in the
///      host-local frame), each used only if it passes strictly inside P's extent on its axis
///      (P's max over its height range for x/y).
///   2. P's z range is cut at the used z planes into bands. In each band the used x planes and
///      then the used y planes split it into a grid of cells. Every cell's x and y bounds are
///      either a cut plane (a vertical face) or P's own side (keeping P's lean, rescaled to the
///      band). A used plane that lies on or outside P's side at both band ends does not split
///      that band.
///   3. A cell inside C is dropped; every other cell becomes a piece.
///   A cut plane x = c may not cross P's own sloped x side within a band: either c lies strictly
///   inside that side at both band ends, or on or outside it at both, or the bake fails with
///   "structure <i> cut <k>: plane x = <c> mm crosses the host's sloped side between z = <a> and
///   <b> mm" (a, b the band's host-local z bounds; same for y; touching the side at exactly one
///   band end while inside at the other counts as crossing). A cut that overlaps no piece fails
///   "structure <i> cut <k> misses its host". A host that loses all its volume fails "structure
///   <i> is cut away entirely". <i> is `structure_index`, <k> the 0-based index into `cuts`;
///   every message carries the bake's "map_compile: " prefix.
///   Every piece is a k_box with the host's yaw, style and kind-independent fields, its centre
///   and half extents the cell's bottom rectangle and z range (mapped back to world), its four
///   insets such that `boxSectionAt(piece, z)` equals the cell's section at every z, and
///   `grid_offset = piece local centre - host local centre (+ host's own grid offset)`.
///   No cuts -> {host} unchanged. Pieces come in a fixed order: by band bottom-up, then x, then y
///   (a later cut replaces each piece it splits with its sub-pieces at that piece's position).
///   Pure.
/// \pre `host.kind == StructureKind::k_box`, `boxShapeValid(host)`, every cut half extent > 0.
/// \throws std::runtime_error with the messages above (the bake's fail()).
[[nodiscard]] std::vector<StructurePrimitive> expandBoxCuts(StructurePrimitive const& host,
                                                            std::vector<BoxCut> const& cuts,
                                                            std::size_t structure_index);

/// \brief The bowl bends `bowl_ends` adds to level arc `arc` (0, 1 or 2, start first).
/// \detail Each bowl is a copy of `arc` (style, radius, thickness, concave, edge, yaw and centre z
///   kept) made a k_bend with bend_radius_mm 0, bend_rad = pi, sweep_rad = arc.sweep_rad / 2,
///   length_mm and slope 0, grid offsets 0 and joined flags false, centred on the arc's axis at
///   that end (centre + (-sin yaw, cos yaw) * (+-length_mm / 2)). The end bowl (local y =
///   +length/2) has sweep_start_rad 0: its cross-section lies on the u side, u(0) = the arc's
///   local +x, and its counter-clockwise half-turn sweeps through the arc's +y beyond the end.
///   The start bowl (local y = -length/2) has sweep_start_rad = -sweep_rad: its cross-section lies
///   on the -u side, again with u(0) = the arc's local +x, so its half-turn's material sweeps
///   through the arc's -y beyond the start. Either way the bowl's phi = 0 and phi = pi
///   half-planes together carry exactly the arc's end cross-section, its two halves
///   (markJoinedPipeEnds then joins them). Pure.
/// \pre `arc.kind == StructureKind::k_arc`, `arc.slope == 0`, `arc.sweep_start_rad ==
///   -arc.sweep_rad / 2`, `arc.sweep_rad <= pi` (the bake checks them at parse).
[[nodiscard]] std::vector<StructurePrimitive> bowlEndsFor(StructurePrimitive const& arc,
                                                          bool at_start, bool at_end);

/// \brief Marks joined ends in `structures` (arcs and bends) in place, and carries the
///   along-grid across joins. Pure apart from the in-place write.
/// \detail Ends considered: each level arc's two ends (local y = -/+length_mm / 2; a sloped arc
///   never joins), each bend's two ends (phi = 0 and bend_rad), and for a bowl (bend_radius_mm 0)
///   with |bend_rad - pi| <= 1e-6 whose cross-section reaches its axis (sweep_start_rad 0 on the
///   u side, sweep_start_rad + sweep_rad 0 on the -u side, within 1e-6) also both its ends
///   together as one. Each end has a centre (arc: its axis point there; bend: centre +
///   bend_radius_mm * u(phi), at center_z), an outward direction (arc: -/+ local y; bend: -side *
///   tangent(0) at its start and +side * tangent(bend_rad) at its end, tangent(phi) = u(phi)
///   turned +90 degrees, side = bendSectionSide), a local +x (arc: its local x; bend: u(phi); the
///   combined bowl end: u(0)) and its section's angle range in that frame ([sweep_start,
///   sweep_start + sweep]; the combined bowl end: [-reach, reach], reach the bowl's sweep_rad).
///   Two ends join when their centres lie within 1 mm, their outward directions sum to a vector
///   of length <= 1e-6 (opposite), radius_mm and thickness_mm agree within 1e-6 and arc_concave
///   is equal, and the one's angle range mapped onto the other's local x (unchanged when the
///   two local x agree, [-hi, -lo] when they are opposite) matches it within 1e-6 rad (start
///   modulo 2*pi, and width; two closed rings, sweep_rad >= 2*pi, always match, a closed and an
///   open one never). Both ends then get their joined flag(s) set (start_joined / end_joined; the
///   combined bowl end sets both); flags are only ever set, never cleared.
///   Along-grid: an end's grid value is the structure's along coordinate there -- arc: -/+
///   length_mm / 2 + grid_offset_y_mm, growing out of its +y end; corner: grid_offset_y_mm at
///   phi = 0 and bend_radius_mm * bend_rad + grid_offset_y_mm at bend_rad, growing out of its
///   end; half-turn bowl: grid_offset_y_mm at both, growing out of it when its section is on the
///   -u side, into it on the u side (other bowls carry no grid). Structures are visited arcs
///   first, then corners, then bowls, each in list order; an unvisited one keeps its own
///   grid_offset_y_mm and its joins are followed outward: across a join where one end's grid
///   grows outward and the other's inward, the not yet visited partner's grid_offset_y_mm is set
///   so that its grid value at that end equals the visited one's, and it is visited in turn. So a
///   bend joined at its start to an arc's end gets grid_offset_y_mm = that arc's length_mm / 2 +
///   grid_offset_y_mm, an arc joined at its start to a corner's end continues the corner's
///   grid, and a bowl from bowlEndsFor continues its arc's; joins of two ends whose grids grow
///   the same way carry no grid.
void markJoinedPipeEnds(std::vector<StructurePrimitive>* structures);

/// \brief Full pipeline: read the manifest file, parse it, load each
/// layer's PNG (resolved relative to the manifest's directory), load the
/// skybox's equirect image when the manifest names one, and bake.
/// \param refine_override When set, used in place of the manifest's `refine` (absent counts as 1).
/// \detail With `refine_override` unset the result is what the manifest alone describes. With it
///   set to `k`, the bake is exactly the one the manifest would give with `"refine": k`: the
///   baked `cell_size_m` is the manifest's cell divided by `k`, each layer axis has
///   `(authored - 1) * k + 1` samples, `width_m`/`depth_m` stay as authored, and every authored
///   sample keeps its height. `k == 1` bakes at the authored cell even if the manifest refines.
/// \throws std::runtime_error on any failure. Also throws when `refine_override` is outside
///   [1, 16] ("refine override must be an integer in [1, 16]"), and with the messages the
///   manifest key gives when the manifest with `"refine": k` would not bake (for `k > 1`, a
///   `cell_size_mm` that is not a multiple of `k`; an even layer count fails for every `k`).
GameMap compileMap(std::string const& manifest_path,
                   std::optional<int> refine_override = std::nullopt);

/// \brief A layer image plus the integer-mm affine parameters that decode
/// it.
struct QuantizedLayer {
    LayerImage image;
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
};

/// \brief Quantize a baked layer's heights into 16-bit samples plus the
/// affine parameters that decode them, spanning the layer's height range
/// (the full [0, 65535] pixel range -- no reserved sentinel value).
/// \pre Every height of `layer` is finite.
/// \detail A layer without samples gives z_zero_mm 0, z_step_mm 1 and no samples. Pure.
QuantizedLayer quantizeLayer(MapLayer const& layer);

/// \brief Serialize a manifest to JSON text -- the inverse of
/// parseManifest (angles in degrees, lengths in millimetres).
/// \detail Pure. "play_bounds" is emitted only when `spec.play_bounds` is set or
///   `spec.bounds_style != BoundsStyle{}`, and inside it only the keys (`x_mm`/`y_mm`, `color`,
///   `grid_spacing_mm`) that differ from the defaults. A circle play area is written as
///   `"shape": "circle"`, `"center_mm"` and `"radius_mm"` (all three always); a rectangle is
///   written with no "shape" key. A circle survives parseManifest(serializeManifest(spec)) with
///   equal fields. A frustum structure writes "kind": "frustum", "center_mm",
///   "bottom_radius_mm", "top_radius_mm" and "half_height_mm"; a sphere writes "kind":
///   "sphere", "center_mm" and "radius_mm" (all of them always; "yaw_deg" only when non-zero, as
///   for every kind); both survive parseManifest(serializeManifest(spec)) with equal fields. A
///   tapered box (boxIsTapered) also writes "top_inset_mm" as [neg_x, pos_x, neg_y, pos_y] (never
///   "top_scale"); a plain box omits it; both re-parse to equal fields. A structure whose
///   placement has `cuts` writes them as "cuts" (omitted when empty) and re-parses to equal cuts.
///   An arc writes "slope" when non-zero and "bowl_ends" ("start", "end" or "both") when its
///   placement asks for bowls; a bend writes "kind": "bend", "center_mm", "radius_mm",
///   "sweep_deg", "bend_radius_mm" and "bend_deg" always and "sweep_start_deg", "concave",
///   "thickness_mm", "edge" when not the default (as an arc); all re-parse to equal fields (angles
///   up to the degree round trip). A placement with `carve_terrain` writes `"carve_terrain":
///   true`, and `carve_bottom_mm` / `carve_inset_mm` when not 0; all three re-parse to equal
///   values.
///   Every structure writes `"grid_offset_mm"` [x, y, z] when any of grid_offset_x/y/z_mm is not
///   0; it re-parses to equal values.
///   The
///   top-level `structure_fill_color`/
///   `structure_grid_color`/`structure_outline_color` keys are emitted only for the components of
///   `spec.structure_style` that differ from `StructureStyle{}`; each structure's `fill_color`/
///   `grid_color`/`outline_color` key is emitted only when its `StructurePlacement` optional is
///   present, and a placement with `outline_team` emits `"outline_color": "team"`. A region with
///   a `style` emits `grid_color`/`outline_color` only where they differ from `StructureStyle{}`'s
///   and `fill_color` where it differs or where neither of the other two is emitted (so an
///   all-default style still re-parses as styled); an unstyled region emits none of the three. Each
///   `spec.zones[i]` emits its footprint keys, `"kind"`, `"name"`, and
///   `"owner"` only when non-zero, `"kind"` as `"capture"`, `"course"` or `"flag"`, and
///   `"z_span_mm"` `[min, max]` only when set; each linked spawn zone emits `"zone"` (its
///   `zone_index`) alongside its `"team"`, and every spawn zone emits `"z_span_mm"` only when set;
///   each objective emits `"zone"` (its `zone_index`) only when linked. Both links and every zone
///   kind re-parse equal. A layer whose
///   LayerSource::bounded is set writes `"bounded": true` (after `"z_step_mm"`); an unbounded
///   layer writes nothing for it. A non-empty `spec.terrain_paints` writes `"terrain_paints"`:
///   per paint `"layers"` ascending, `"points_mm"`, `"arc_deg"` only when some sweep is nonzero,
///   `"fill_color"` and `"grid_color"`; the sweeps are written in degrees as stored, so the paints
///   survive parseManifest(serializeManifest(spec)) equal. A non-empty `spec.callouts` writes
///   `"callouts"`: per callout `"name"` and `"points_mm"`, so
///   `parseManifest(serializeManifest(spec))` keeps them equal. Writes `refine` when it is not 1,
///   so `parseManifest(serializeManifest(spec))` keeps it.
///   A box or wedge writes `"pitch_deg"` and `"roll_deg"` (pitch_rad and roll_rad in degrees) each
///   only when non-zero; no other kind writes either. parseManifest(serializeManifest(spec)) keeps
///   both to within 1e-12 rad.
///   A capsule writes "kind": "capsule", "center_mm", "radius_mm" and "half_length_mm" always,
///   "tilt_deg" and "tilt_toward_deg" (pitch_rad and yaw_rad in degrees) each only when non-zero,
///   and never "yaw_deg"; it re-parses to equal fields (angles up to the degree round trip). A
///   non-empty spec.features writes "features": per feature "look", "seed", "mirror": false only
///   when mirror is false, and "blocks" (each block as a structure with its block placement),
///   never a short form or a feature-level colour; parseManifest(serializeManifest(spec)) keeps
///   the features equal (angles up to the degree round trip).
///   Writes "modes" only when a mode is set, one_flag before two_flag;
///   `parseManifest(serializeManifest(spec)).flag_modes == spec.flag_modes`.
///   Writes "spawn_layer" and "overview_layer" when the spec member is set, and nothing when it is
///   unset; `parseManifest(serializeManifest(spec))` keeps both members equal.
///   A layer's `"z_zero_mm"` and `"z_step_mm"` are written as integers when whole and as
///   decimals otherwise; `parseManifest(serializeManifest(spec))` keeps both exactly.
/// \pre Every `spec.features[i].block_placements` is exactly as long as its `blocks`
///   (parseManifest and exportMap fill them in lockstep; bakeMap rejects a spec that breaks it).
std::string serializeManifest(ManifestSpec const& spec);

/// \brief Write a 16-bit grayscale PNG from a layer image -- the inverse
/// of loadHeightmapPng.
/// \throws std::runtime_error on write failure.
void writeHeightmapPng(std::string const& path, LayerImage const& image);

/// \brief Export a baked GameMap to authorable source: one 16-bit PNG per
/// layer plus a JSON manifest, into out_dir as "<name>.json" +
/// "<name>_layerN.png", and no other file per layer.
/// \detail The structure and region lists export 1:1 (absolute z/mm,
/// mirror none): a cut host exports as its baked pieces, with no "cuts" key; an arc's bowls export
/// as the bends they baked to, never as "bowl_ends", and a sloped arc writes its "slope"; a tilted
/// box or wedge writes its "pitch_deg" and "roll_deg" (a mirror copy with its roll negated). Joined
/// flags are not exported (the bake recomputes them). Each structure's grid_offset_* exports as
/// its "grid_offset_mm", so re-baking an exported cut map keeps every piece's grid phase.
/// `map.play_bounds`/`map.bounds_style` round-trip through the manifest's "play_bounds" (see
/// serializeManifest). `spec.structure_style = map.structure_style`; a structure's placement
/// optional (`fill_color`/`grid_color`/`outline_color`) is set only where that component of
/// `map.structures[i].style` differs from `map.structure_style`'s. A structure with
/// `outline_spawn_zone >= 0` exports as `"outline_color": "team"`, so baking the export gives the
/// same index. Each region's `style` exports with it (serializeManifest's region colour rule).
/// Zones, spawn zones and objectives also export 1:1 in map order: each zone with its footprint,
/// kind ("capture"/"course"/"flag"), owner, name and z_span; each spawn zone with its footprint,
/// team, zone link and z_span, unmirrored (default placement, no "mirror" key); each objective
/// verbatim, its zone link included.
/// Signs export 1:1 in map order as "signs" entries (serializeManifest writes the content key,
/// "show" for a weapon or suit, "prefix" for a weapon or suit name sign with non-empty text,
/// "position_mm", "height_mm", "yaw_deg" when set (yaw_rad in
/// degrees), "color" and "max_distance_mm"); re-baking the export gives back the same signs, the
/// yaw within floating-point rounding of the degree conversion. Terrain paints export 1:1 in map
/// order as `terrain_paints` entries (serializeManifest's rule); re-baking the export gives back
/// equal paints. Callouts export 1:1 in map order (serializeManifest's rule); re-baking the export
/// gives back equal callouts. Each layer's `pair_bounded`
/// becomes its entry's `bounded`. The exported spec has `refine` 1 and the baked grid's cell: a
/// refined map exports as its fine grid.
/// Features export as "features" entries, one per map.features entry in order: its look and
/// seed, mirror false, and as blocks the structures of its run with surface reset to
/// k_structured and colour placements set where a component differs from map.structure_style
/// (the structures' rule); "structures" holds, in map order, only the structures outside every
/// run. Re-baking the export of a baked map gives back equal structures in the same order and
/// equal features. The written manifest's "modes" equals `map.flag_modes`. The exported spec's
/// `spawn_layer` and `overview_layer` are the map's fields, so re-baking the export of a baked
/// map gives back equal fields.
/// \throws std::runtime_error on failure.
void exportMap(GameMap const& map, std::string const& out_dir, std::string const& name);

}  // namespace unbound
