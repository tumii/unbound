# PLAN-arx-flag-bridge-bevel: bevel the front of Arx's flag bridge

Status: ready
Pair: low
Backlog source: none (developer request in the planning session: "the front of the arx_novena_ta flag bridge lacks its bevel, there should be one line in the back. Yes it does not connect to the side terraces, but it has the same bevel.")
Concept sources: none (map art; no guidance row covers Arx's base deck)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On `arx_novena_ta` each base's deck is bevelled 45° on every rim, except one stretch: the front face of the flag bridge (the deck strip between the two inner buildings that carries the flag, behind the front notch) drops vertically into the notch.
Give that face the same 45° bevel as the notch sides, so the bridge's front reads as one crease line at the back of the notch, like every other rim of the deck.
The bridge stays disconnected from the side terraces (the deck's front-left and front-right strips); only its front edge changes.

## Scope

- In: both bases (team 1 and its point image, team 2): the deck's back piece is split into three boxes so the middle one, x -176.6..-161.3 m (team-1 manifest metres), gets a 4.59 m 45° bevel on its front (-y) side; the one test sample that pins the old vertical face moves.
- Out: the notch sides, the side terraces, the main building's walls and the notch cut (unchanged); connecting the bridge to the terraces; the plaza step and mini-bridge slot (ISSUE 26-12-11-45, a separate decision); any other map.

## Current state

All coordinates: `maps/arx_novena_ta_source/arx_novena_ta.json`, manifest mm; tests use team-1 manifest metres (`src/unbound/world/arx_novena_ta_test.cc` header comment: team 2's piece is team 1's under P(x, y) = (19.766 - x, 101.172 - y) mm, placed with `yaw_deg: 180` and the same `top_inset_mm` array).

- Main building box (file line ~2092): centre (-168950, 307200, 40205), half (51200, 23000, 4205): x -220150..-117750, y 284200..330200, z 36000..44410. Its second cut (offset (0, -16700, 0), half (7650, 6500, 4300)) is the front notch: x -176600..-161300, y 284000..297000, through the whole box height.
- Deck bevel pieces, z 44410..49000 (centre z 46705, half z 2295), `top_inset_mm` order `[neg_x, pos_x, neg_y, pos_y]` (`src/unbound/world/box_section.hpp` line 19; `world/structure_reflect.hpp` names the fields):
  - Back piece, team 1 (file line ~11637): centre (-168950, 313600), half (51200, 16600), insets `[4570, 4640, 0, 4590]`, no `yaw_deg`. Team 2 (line ~11697): centre (168969.766, -313498.828), same half and insets, `"yaw_deg": 180`.
  - Front-left (-198375, 290600) and front-right (-139525, 290600), half (21775, 6400), insets `[4570, 4590, 4590, 0]` and `[4590, 4640, 4590, 0]`: their +x / -x sides are the bevelled notch sides; their +y side (y 297000) has inset 0 where they meet the back piece.
  - So the back piece's -y side has inset 0 along its whole width, which is right where the front pieces abut it and wrong over the notch, x -176600..-161300: there the deck front is a vertical face from 44.41 to 49 m.
- Inner buildings stand on the deck, z from 49000: centres x -189400 and -148500, half x 12800, y 297000..325100 (half y 14050 at 311050). Their facing side walls are at x -176600 and -161300, flush with the notch sides; their front walls at y 297000, flush with the notch back face.
- Flag stand team 1 at (-168957.246, 311091.133, 49000); team 2 at (168977.012, -310989.961, 49000).
- Outlines are screen-space (`docs/status/presentation.md`: a pixel draws where a neighbour steps off its plane or turns its normal by more than 15°), so coplanar faces of abutting boxes draw no seam; the front pieces already meet the back piece at y 297000 without a line.
- Tests that sample this area today (`arx_novena_ta_test.cc`): `MainBuildingDeckIsFlat` samples `{-165, 297.1}` at z 48.9 solid / 49.1 empty (this sample lies on the new bevel and fails after the change); `DeckRimIsBevelledAtFortyFiveDegrees` (bands of 4.57/4.64/4.59 m falling 4.59 m); `DeckNotchIsOpenDownToThePlate` (y up to 296.9, z to 49.5, open); `MainBuildingWallsArePlanes` notch back at z 40 and 43. No other test pins coordinates in the notch (`grep` of `top_surface_test`, `overview_surface_test`, `refined_maps_test`, `classic_maps_test`).
- `docs/status/maps.md` describes the deck as "notched at the front between the inner buildings down to the plate (bevelled notch sides, so the deck's front strips do not connect)".

## Design

Data-only change in one file plus one moved test sample. No code, no format change.

Replace each back piece (team 1 and team 2) by three boxes with the same y and z extent (half y 16600, centre z 46705, half z 2295), split at the notch's x edges. Team-1 values:

| piece | centre x, y (mm) | half x (mm) | `top_inset_mm` |
|---|---|---|---|
| back-left | (-198375, 313600) | 21775 | `[4570, 0, 0, 4590]` |
| bridge | (-168950, 313600) | 7650 | `[0, 0, 4590, 4590]` |
| back-right | (-139525, 313600) | 21775 | `[0, 4640, 0, 4590]` |

Check: -198375 ± 21775 = -220150..-176600; -168950 ± 7650 = -176600..-161300; -139525 ± 21775 = -161300..-117750; together the old piece's x -220150..-117750.

Team 2: same halves and insets, `"yaw_deg": 180`, centres under P: (198394.766, -313498.828), (168969.766, -313498.828), (139544.766, -313498.828) (each x' = 19.766 - x, y' = 101.172 - 313600 = -313498.828; matches how the existing team-2 front pieces map, e.g. -198375 to 198394.766).
Keep `"ground_relative": false` on all six; team-1 pieces carry no `yaw_deg`, as the piece they replace. Put the three entries where the old one stood, in the order left, bridge, right.

Resulting shape (team-1 metres): over x -176.6..-161.3 the deck top falls 45° from the flat edge y 301.59 (297.0 + 4.59), z 49.0, to the notch back wall's top edge y 297.0, z 44.41, where the main building's vertical notch face continues down. Surface height at y in [297.0, 301.59]: z = 44.41 + (y - 297.0). The bevel's two ends are vertical triangles at x -176.6 and -161.3, coplanar with the inner buildings' facing walls above them, so they draw no extra line. The bridge's back (+y) bevel is unchanged (4.59 m, same as before). The flat deck in front of the flag runs y 301.59..325.61; the flag stand at y 311.09 is 9.5 m behind the new crease.

### Public API sketch

None (map source data only).

### Blast radius

- Changed: `maps/arx_novena_ta_source/arx_novena_ta.json` (target `//maps:arx_novena_ta`, 62 rdeps, all data consumers: both binaries, `//maps:all`, map-loading tests) and `src/unbound/world/arx_novena_ta_test.cc` (one sample).
- No header changes. 2 files, 1 module plus map data, about 15 coder turns.

### Derived data

- `bazel-bin/maps/arx_novena_ta.map.ubd` rebakes through the genrule; the `maps/*.map.ubd` copies for `./play` are untracked (`git ls-files` empty) and refreshed by the playtester (`cp -f bazel-bin/maps/*.map.ubd maps/`).
- No nav, hold table, snapshot version or kernel hash involved. Structure count of `arx_novena_ta` grows by 4; no test pins it.
- `docs/status/maps.md`: the orchestrator changes "(bevelled notch sides, so the deck's front strips do not connect)" to "(bevelled notch sides and back, so the deck's front strips do not connect)".

## Acceptance criteria

1. `arx_novena_ta.json` has no structure with centre (-168950, 313600, 46705) and half x 51200, nor its team-2 twin at (168969.766, -313498.828); it has the six boxes of the Design table with exactly those centres, halves and insets.
2. For both teams, at x -169.0 (and at -175.6 and -162.3) team-1 metres, sampling y = 301.59 - e for e in {0.25, 0.5, 0.75} × 4.59: solid at z = 49 - e - 0.1, empty at z = 49 - e + 0.1.
3. For both teams the deck is flat at (-165, 301.69): solid at z 48.9, empty at 49.1; `MainBuildingDeckIsFlat` samples this point instead of `{-165, 297.1}`.
4. Every other existing `arx_novena_ta_test.cc` case passes unchanged, in particular `DeckNotchIsOpenDownToThePlate`, `MainBuildingWallsArePlanes`, `DeckRimIsBevelledAtFortyFiveDegrees` (its old bands now fall on the split pieces), `BackTowersAndTurretsStandOnTheDeck`, `CorridorRunsOpenThroughBothInnerBuildings`.
5. `tools/run_tests.sh` green.

## Test contract

Tester extends `src/unbound/world/arx_novena_ta_test.cc` only (same `solid(team, x, y, z)` helper, both teams):

- `DeckRimIsBevelledAtFortyFiveDegrees`: add bands `{x, 301.59, 0, -1, 4.59}` for x in {-175.6, -169.0, -162.3} (1 m inside each notch side, and the middle). Same assertion as the existing bands: surface at 49 - 4.59 e / w, solid 0.1 below, empty 0.1 above.
- Bridge end faces: at y 299.0, z 46.5 (on the bevel line z = 44.41 + 2.0 = 46.41 there, so 0.09 above it): empty at x -176.5 and -161.4 (just inside the notch width), solid at x -176.7 and -161.2 (under the inner buildings, where the deck stays full to 49).
- Smoke: the existing `PassageUnderTheFlagIsOpenThroughTheBuilding` and `DeckNotchIsOpenDownToThePlate` stay green (the new bevel sits above the notch wall top and does not reach the passage).
- Do not test: the inset numbers in the JSON, piece counts or order in the file, the exact y of the crease beyond the bands above.

## Playtest steps

- P-MAP-126 Arx flag bridge bevel: `bazel build //maps:all && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, `/force map arx_novena_ta`, CTF, `bots 0`, 3D, 1280x720, default graphics. Fly to the front of your base and hover about 10 m in front of the notch between the two inner buildings, at deck height, looking into the notch at the flag. Correct: the notch's back face rises vertically from the plate, then slopes away 45° up to the flag deck, exactly like the notch's two side faces; its outlines match the side faces': one straight black line where the vertical face turns into the slope and one along the slope's top edge, each running unbroken from inner building to inner building. Wrong: the back face is one vertical wall up to the deck, or the slope stops short of either inner building, or a line crosses the flat deck behind the crease, or the flat deck shows a line where the side terraces' back edges are. Supersedes none.

## Sequencing

1. Edit `maps/arx_novena_ta_source/arx_novena_ta.json`: replace the team-1 back piece (line ~11637) and the team-2 back piece (line ~11697) by the three boxes each from the Design table. In the same commit move the `MainBuildingDeckIsFlat` sample `{-165, 297.1}` to `{-165, 301.69}` in `src/unbound/world/arx_novena_ta_test.cc` (that sample now lies on the bevel; without the move the tree is red). Run `bazel test //src/unbound/world:arx_novena_ta_test` and `tools/run_tests.sh`.

Single step; disjoint from every open plan (no other plan touches `arx_novena_ta_source/` or `arx_novena_ta_test.cc`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` (no API).
- [x] Every number has a source (the JSON pieces it replaces, the notch cut, the existing 4.59 m bevel width), recomputed: splits sum to the old extent; crease at 297.0 + 4.59 = 301.59; moved flat sample 0.1 inside it.
- [x] Current state cited from the JSON, `box_section.hpp`, the test file and `status/presentation.md`.
- [x] No geometric premise beyond box arithmetic checked against the existing bevel tests; no probe needed (the shape is a `top_inset_mm` box already used for every other deck rim).
- [x] Playtest step in absolute terms; P-MAP-126 is free (last is P-MAP-125).
- [x] No dependency edge.
- [x] Blast radius filled; 2 files.
- [x] No simulation change.
- [x] Acceptance and test contract cover the In line.
- [x] Open questions empty.
