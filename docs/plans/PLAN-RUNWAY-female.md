# PLAN-RUNWAY-female: female suit bodies and voices, the series

Status: runway (not implementable; no coder reads this as a task)
Concept rows: none. `guidance/` has no row on gender; `guidance/unbound - gameplay.csv` "voicecommands (vgs)" is the voice-line system the voices extend. `docs/background/suit.md` "Open decisions" 2 ("Female variants: how proportions change under the armour") is the human-owned art question this series answers in code; the developer updates that file.
Source: the developer's request in the planning session of 26-12-17 (no backlog file), quoted:

> Add female models/voices!
> * Add option per player config male/female
> * Add player model for female for all fractions
>   * same height, slightly thinner arms/legs, slightly narrower shoulders, slightly broader hips/larger booty; visibly narrower waist; clearly visible addition of breasts
>   * The overall proportions shall be very similar; the gameplay shall not be affected, but it should be distinguishable which gender the model represent
>   * The "no collision" promises shall largely still hold, though in the first pass I do not want to re-search all animations only due to 1cm of clipping somewhere with an unfinished model.
> * Also add female voices (beat AE/BE+distinct third)

Owner: planner + developer.

## Hand-off to the orchestrator (planner → orchestrator; delete this section once done)

1. Commit this runway and the two plans below (untracked).
2. `PLAN-gender-wire` (FB-1a) is `Status: ready`, Pair normal.
3. `PLAN-gender-setting` (FB-1b) is `Status: ready`, Pair low. It needs FB-1a merged (it reads `Gender` and `AgentIdentity::gender`); do not start it in parallel.
4. Ping the planner when FB-1a merges: FB-2 (voices) and FB-3 (body data) are planned then.

## Goal of the series

A player picks male or female in the player config; every client draws that player's suit with a female or male body and voices their callouts with a female or male voice, in every faction, suit and mesh quality.
Gameplay does not change: no sim rule, hitbox, hold table, muzzle, kernel hash or tuning value reads the gender.

## Decisions that bind (developer, 26-12-17)

- **Same skeleton.** The female body keeps every joint and length of its suit's male row (every `*_up`, `shoulder_half_width`, `hip_half_width`, `upper_arm_length`, `forearm_length`, eye, helmet): `buildSkeleton(female) == buildSkeleton(male)` is static_asserted. Only drawn surfaces change: thinner limb radii, smaller shoulder balls and yoke (the narrower shoulder), narrower waist (abdomen bottom), wider pelvis block, larger glutes (`render/seat_form.hpp`), and new breast forms. Thrusters, pack, stows, tube arms and carrier arms stay derived from the male row.
- **Bots alternate by agent id:** odd id female, even id male (`botGender`, FB-1a). Agent ids are minted sequentially from 1 (`GameServer::m_next_agent_id`), so a batch of bots alternates.
- **Voices:** DEEP `af_heart` (`en-us`), CORE `bf_emma` (`en-gb`), MERC `af_alloy` (`en-us`), Kokoro-82M as the male stand-ins. No accented voices: the developer found that non-English Kokoro voices read English words with their own language's letter rules.
- **Order:** the setting and wire first (FB-1a, FB-1b), then voices (FB-2) and body data (FB-3) in parallel, then the per-faction armour.
- **Clipping tolerance:** a first-pass female body may intersect an attachment, a held gun or an animated arm by up to 10 mm. Each body plan measures and lists these contacts with their depth; above 10 mm the female form is changed, never an animation or a hold search.

## Measured facts (26-12-17, BASE `eafb4574b`)

- Dependents (`bazel query 'rdeps(//..., T)' | wc -l`): `//unbound/state:agent_identity` 453, `//unbound/modelling:suit` 762, `//unbound/game:voice_line` 477, `//src/unbound/render:faction_style` 151, `:anatomy_mesh` 58, `:seat_form` 61, `:core_muscle` 51, `:suit_mesh` 47, `//src/unbound/session:voice_feed` 61. So the female rows must not go into `//unbound/modelling:suit` (`suit_geometry.hpp`): a presentation-only leaf keeps the sim out of the rebuild.
- Sim readers of body proportions: `kinematics/weapon_pose.hpp` (`shoulder_up`) and `kinematics/look_rig.hpp` (eye rest point, proportions), both joint-level; no physics, sync, server or rules file reads `suitBody`, `suitCoreBody` or `bodyLandmarks` (grep over `src/unbound/{physics,sync,server,rules}`, `unbound/{game,state,kinematics}`).
- Drawn suit: `graphics` `suit_model` is `body` (the mannequin, `buildMannequinMeshes(suit)`), `capsule` or `mesh`; `mesh_quality` `high` or `ultra` (`config/game_config_fields.cpp`). The mesh model is `buildSuitMeshes(suit, factionStyle(f).mesh, quality)` (`render/suit_mesh.hpp`): an anatomy undersuit (`render/anatomy_mesh.hpp`, surface nets of `undersuitOutsideMm`, pelvis with the seat form, yoke with the neck form) plus the faction's armour (`ArmourStyle`: MERC `k_faceted_plates`, CORE `k_grown_muscle`, DEEP `k_scale_plates`). `buildSuitMeshUpload` (`render/renderer3d_impl.cpp`) builds every suit × faction style at start-up into one `SuitMeshTable` per faction; a female table per faction doubles that work.
- 2D draws every suit as a capsule: unaffected.
- Identity: `AgentIdentity` (`unbound/state/agent_identity.hpp`) travels in `k_player_info`, `k_roster` (recordings) and `k_roster_batch` (wire); bots have no roster entry.
- Voices: three banks indexed by `render::factionIndex` (`audio/sound_types.hpp` `k_voice_bank_count = 3`); `session/voice_feed.hpp` `voiceLineSound` picks the bank from the speaker's team only; packs and keys `voice_pack_{deep,core,merc}` (`app/voice_samples.hpp`, `sounds/voice/README.md`). Kokoro model, voices file and a venv with kokoro-onnx are local at `generated/kokoro/` (git-ignored); the voices file holds 11 American (`af_*`), 4 British (`bf_*`) and 14 other female voices.

## Pieces

### FB-1a Gender on the wire (`PLAN-gender-wire`, ready, Pair normal)

`Gender` in `//unbound/common:gender` with `botGender`; `AgentIdentity::gender` and `agentGender(roster, id)`; one byte in `k_player_info`, `k_roster`, `k_roster_batch`; snapshot format 87, kernel hashes re-pinned.

### FB-1b The `player_gender` setting (`PLAN-gender-setting`, ready, Pair low)

`player_gender = male | female` in the player domain (both editors, live), `PlayerIdentity::gender`, `toAgentIdentity` copies it, `main.cpp` re-announces on edit.

### FB-2 Female voices (after FB-1a; plan then)

- Three packs `sounds/voice/standin_{deep,core,merc}_female/` (48 clips each, the male packs' line set and shaping), `generate_standin.py --gender female` with the voices above; README table.
- `k_voice_bank_count` 3 → 6, bank = `factionIndex + 3 × toUnderlying(gender)`; sound keys `voice_pack_{deep,core,merc}_female` (restart-only, as the male keys); a female pack falls back to its own stand-in.
- `voiceLineSound` and `playbackVoiceSounds` pick the bank with `agentGender(roster, speaker)`; the roster reaches the voice feed on the live and replay paths.
- Pair low or normal depending on the feed plumbing; a playtest step to hear the three voices.

### FB-3 Female body data and the body model (after FB-1a; plan then; Pair art-ultra)

- Female `BodyProportions` per suit in a new presentation-only leaf (not `:suit`), same skeleton static_asserted; breast form and female seat-form shares in a render leaf beside `seat_form`.
- The mannequin (`suit_model = body`) per gender; the renderer picks the table with `agentGender`; the scene viewer's script grammar gets a gender for an agent so the art critic can judge it.
- Probes before ready: (1) the female forms against the hold table's held guns, the arm and hand poses, the stows, pack and orbs, at rest and over the hold pitches, deepest contact per pair (developer's 10 mm rule); (2) the start-up mesh build time and GPU mesh memory with the female tables (decide eager versus on first female agent).

### FB-4 Female anatomy undersuit in the mesh model (after FB-3; Pair art-ultra)

`buildUndersuitPartMesh` and the seat form over the female host parts; the female `SuitMeshTable` per faction style; the undersuit triangle budget (`k_undersuit_suit_triangle_max` 60000) holds for the female body. Armour still from the male body until FB-5 … FB-7, so this piece shows the light suit (mostly undersuit) first.

### FB-5 MERC faceted plates over the female body; FB-6 DEEP scale plates and the heavy's chest shell; FB-7 CORE grown muscle (after FB-4; one plan each, Pair art-ultra)

Each fits its faction's chest and pelvis armour over the breast and hip forms so the breasts read clearly on every suit, the heavy included, and keeps that faction's envelope and clearance clauses in `buildSuitMeshes`' contract (or lists the measured exceptions within 10 mm).

### FB-8 Front-end picks (follow-up, not planned)

The first-start wizard (`serve/first_start`) and the tutorial name dialog (`app/tutorial_front.cpp`) set name and colours today; a gender pick there is a small follow-up. The tutorial's scripted agents (`tutorial/director.cpp` `rosterIdentities`) stay male.

## Open decisions for the developer

- How strong each female form is per suit (breast size and projection, hip and glute widening, waist): FB-3 proposes numbers with scene-viewer shots for the developer's look before the faction pieces start.

## For the orchestrator

Run nothing from this file as a task. Implement the plans marked `Status: ready` and ping the planner on each merge.
