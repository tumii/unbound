# PLAN-death-debris: a suit that vanishes falls apart into its body parts

Status: ready (start only after PLAN-body-motion is merged; it reads the posed body, the hands and the per-suit motion)
High pair: no
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "For ragdoll, the added complexity is not worth it. currently the capsule just despawns. For the box-based version, I'd still like a very simple plan: on death, all limbs detach and are subject to the force/speed they currently have (but they do only collide with the static environment, no interaction of any other kind than visual) -> i.e., a small explosioin and slow fade/despawn within 5s."
- "death debris should be able to query the latest explosion events (most likely at the same timestamp as the death) and use it for the initial forces; despawn (k-out) or disconnect can simply use the same effect, just without the additional forces (basically: crumple down)"
- "Animations could be disabled for weaker pcs."
Concept sources: none read or changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

When a suit disappears from the world (killed, knocked out, disconnected), its body parts stay for a moment as loose pieces: they keep the body's velocity, are thrown by an explosion that just went off nearby, fall, come to rest on terrain and structures, fade and are gone within five seconds.
Today the body simply is not there in the next frame, which gives a kill no visible end.
It is purely visual: nothing in the simulation, on the wire or in a replay file knows about it, and a graphics setting turns it off.

## Scope

- In:
  - `src/unbound/render/debris.hpp` / `.cpp` (`:debris`): the pieces, spawning them from a posed suit, stepping them against the static map, their fade, and the per-renderer memory that notices a vanished suit.
  - Both renderers keep a `DebrisField`, feed it the suits they draw, and draw its pieces.
  - `graphics` config key `death_debris` (`on` | `off`), `FrameScene::death_debris`, scene viewer flag `--death-debris`.
- Out (non-goals and follow-ups):
  - No ragdoll, no joints between pieces, no piece-to-piece or piece-to-agent collision, no effect on anything else.
  - Only body parts and the two palms become pieces. Held and stowed guns, robotic arms, thrusters, fingers and the wrist laser vanish as today.
  - No surface normals: a piece that hits something bounces back along its own path and loses speed (see "Design"). No sliding or rolling.
  - No debris for the capsule suit model.
  - No change under `src/unbound/physics/`, `unbound/`, `net/`, `replay/`.
  - A suit that dies and reappears within the same frame gap (so it never leaves the drawn set) spawns nothing.

## Current state

- `render/renderer_api.hpp` `FrameScene`: `pose_ns`, `round_epoch`, `suit_model`, `ego`, `ego_has_body`, `ego_body_color`, `ego_effect_color`, `agents` (`RenderAgent {state, body_color, effect_color, name}`), `explosions` (`std::vector<Explosion>`, kept while they fade).
- `physics/explosion.hpp`: `Explosion {position, source_weapon, spawn_timestamp, damage_percent}`, `explosionRadius(e)`, `explosionPushPercent(e)`.
- `physics/sim_constants.hpp`: `k_gravity`.
- `world/jet_clearance.hpp`: `clearanceAlong(map, start, direction, range, step, probe)`: the distance to the first solid sample (terrain, regions, structures) along a ray.
- `animation/body_pose.hpp`: `posedBodyPartPoses(state, aim, now, motion)` (26 parts as `BodyPartPose`); `animation/hand_pose.hpp`: `humanHandPoses` (`HandPose::parts[k_palm]`); `animation/body_motion_drive.hpp`: `heldBodyMotion`.
- `render/ski_dish.hpp` and the body-motion memory: the pattern for presentation memory owned by a renderer.
- `render/entity_effects.cpp`: `addBodyPart` (file-local) draws one `BodyPartPose` opaque; the entity renderer has translucent spheres, boxes and cylinders. `render/renderer.cpp` draws posed parts in 2D.
- `render/entity_visual_tuning.hpp`: `bodyPartTone(kind, body_color, effect_color)`.
- Config pattern: `GameConfig::suit_model`, `game_config_fields.cpp`, `configs/default.graphics.cfg`, `app/main.cpp`, `tools/scene_viewer/scene_script.cpp`.
- A killed agent leaves `WorldState` (the death prune in `stepWorld`), so it leaves `scene.agents`; a disconnect and a switch to spectator remove it likewise.

## Design

### Pieces

A piece is one `BodyPartPose` in world space plus its motion:

| Field | Meaning |
|---|---|
| `part` | the shape as drawn now (sphere, capsule, cylinder or box; world space) |
| `velocity` | mm/s |
| `spin_axis`, `spin_rate` | unit axis and rad/s of its tumble about its centre |
| `contact_radius` | the sphere it collides as |
| `color` | the tone it had on the body |
| `born_ns` | the pose time it was spawned at |
| `resting` | it has come to rest and is no longer moved |

A piece's centre is a sphere's `a`, the midpoint of a capsule's or cylinder's `a` and `b`, a box's `box.center`. Its `contact_radius` is the part's `radius` for a sphere, capsule or cylinder and the smallest half extent for a box, so it rests visibly on the ground instead of hovering on a bounding sphere.

### Spawning

`spawnDebris(suit, explosions, pose_ns)` makes 28 pieces from a `DebrisSuit` (the suit's state, aim, motion and colours as last drawn): the 26 parts of `posedBodyPartPoses(state, aim, tick, motion)` with the tone `bodyPartTone` gives each, and the palm box of each hand of `humanHandPoses` (as a box part, in the wrist joint's tone).

Each piece's velocity is the sum of:
- the body's velocity (`state.body.velocity`);
- a scatter: `k_debris_scatter_speed` along the unit vector from the body's middle (`feet + (0, 0, height / 2)`) to the piece's centre;
- for every explosion `e` of `explosions` with `|pose_ns - e.spawn_timestamp| <= k_debris_blast_window_ns` and the piece's centre closer to `e.position` than `R = explosionRadius(e)`: `k_debris_blast_speed * (1 - d / R) * explosionPushPercent(e) / 100` along the unit vector from `e.position` to the centre (`d` their distance; world up when `d` is below 1 mm).

So a knock-out or a disconnect (no explosion in the window) crumples: pieces part slightly and fall. A kill by a blast throws them.

Spin: a unit axis and a rate in `[0, k_debris_spin_max]`, both derived from a hash of `agent_id` and the piece's index, so the same death gives the same tumble in every renderer and every scene viewer picture. No random number generator.

### Stepping

`stepDebris(pieces, map, elapsed_ns)` with `dt` the elapsed seconds, for every piece that is not resting:

1. `velocity.z -= k_gravity * dt`.
2. Travel `t = |velocity| * dt` along `u = unit(velocity)`. `hit = clearanceAlong(map, centre, u, t + contact_radius, k_debris_cast_step_mm, 0)`.
3. No hit: move the piece by `velocity * dt` and turn it by `spin_rate * dt` about `spin_axis` through its centre.
4. Hit at distance `h`: move it by `u * max(0, h - contact_radius)`; `velocity = -velocity * k_debris_restitution`; `spin_rate *= k_debris_restitution`. When the new speed is below `k_debris_rest_speed` the piece is resting: velocity and spin rate zero.

A step longer than `k_debris_max_step_ns` is split into steps of at most that length, so a slow frame does not tunnel a piece through a thin floor. `elapsed_ns <= 0` changes nothing.

### Fade and lifetime

`debrisAlpha(age_ns)`: 1 up to `k_debris_hold_ns`, then linear to 0 at `k_debris_life_ns`, 0 after. A piece whose age reaches `k_debris_life_ns` is removed.

### The field

`DebrisField`: the pieces, the suits seen last frame by `agent_id`, the last `pose_ns` and the last `round_epoch`.

`updateDebrisField(field, suits, explosions, map, pose_ns, round_epoch)`, once per frame, with `suits` the body-model suits the renderer draws this frame (the ego when it has a body, and every `scene.agents` entry):

1. Reset: when `round_epoch` differs from the field's, or `pose_ns` is earlier than the field's, or later by more than `k_debris_snap_ns`: drop all pieces and all remembered suits, remember `suits`, store the two values, return. (A map change, a world reset, a replay seek: nobody falls apart because the world was swapped.)
2. For every remembered suit whose `agent_id` is not in `suits`: append `spawnDebris(that suit, explosions, pose_ns)`.
3. `stepDebris` by `pose_ns - last pose_ns`.
4. Remove expired pieces; when more than `k_debris_max_pieces` remain, remove the oldest first.
5. Remember `suits`; store `pose_ns` and `round_epoch`.

The renderer calls it with an empty `suits` list and then clears the field when the setting is off or the suit model is the capsule, so nothing spawns when it is switched back on.

### Rendering

After the suits: each piece's `part` is drawn as `addSuitBody` draws a part, opaque while `debrisAlpha` is 1, through the translucent sphere, box and cylinder calls with that alpha below 1. `entity_effects` gains `addDebris(entity_renderer, pieces, pose_ns)`; the 2D backend draws each piece's part through its posed-part routine with the alpha. Time is `pose_ns`, so slow motion slows the fall and a stopped clock freezes it.

### Setting

As `body_motion` in PLAN-body-motion: `GameConfig::death_debris` (`"on"` default, `EnumField {"on", "off"}`, section graphics), a line in `configs/default.graphics.cfg`, `FrameScene::death_debris` (`bool`, default `true`) set in `app/main.cpp`, scene viewer `--death-debris on|off` with the parse error `unknown --death-debris '<v>'`. No key binding.

### Files and dependency direction

- New `render/debris.hpp`, `debris.cpp`, target `//src/unbound/render:debris` (no SDL). New edges in `scripts/dependency_rules.txt`, all of kinds other render targets already have: `render:debris -> core`, `-> common`, `-> physics` (`:types`: `PlayerState`, `Explosion`, `k_gravity`), `-> world` (`GameMap`, `clearanceAlong`), `-> animation` (`:body`, `:hand`, `:body_motion`), `-> render:entity_visual_tuning` (`bodyPartTone`), `-> render:api` (`RenderColor`).
- `render:entity_effects -> render:debris`, `render:backend_2d -> render:debris`, `render:backend_3d -> render:debris`.
- `check_structural_deps.sh` assertion 5 (no render target reaches `physics:sim`) must still pass: `:debris` depends on `physics:types` only.
- The memory lives on the render thread beside the ski dish and body-motion memory. No wire, map or replay change.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_debris_life_ns` | 5 s | `debris.hpp` | developer: "slow fade/despawn within 5s" |
| `k_debris_hold_ns` | 3 s | same | engineering: fully visible, then a 2 s fade |
| `k_debris_scatter_speed` | 1.5 m/s | same | engineering: "a small explosion" |
| `k_debris_blast_speed` | 12 m/s | same | engineering: at the centre of a full-push blast |
| `k_debris_blast_window_ns` | 150 ms | same | developer: "most likely at the same timestamp as the death"; 15 ticks cover the frame the suit vanished in and event delivery on a joined client |
| `k_debris_spin_max` | 6 rad/s | same | engineering |
| `k_debris_restitution` | 0.25 | same | engineering |
| `k_debris_rest_speed` | 0.4 m/s | same | engineering |
| `k_debris_cast_step_mm` | 50 mm | same | engineering: below every piece's size class |
| `k_debris_max_step_ns` | 20 ms | same | engineering: two simulation ticks |
| `k_debris_snap_ns` | 1 s | same | as `k_body_motion_snap_ns` |
| `k_debris_max_pieces` | 448 | same | engineering: sixteen suits |
| gravity | `k_gravity` | `physics/sim_constants.hpp` | the simulation's own value, one source |

First values to be judged in play; tests must not pin them.

### Public API sketch

```cpp
// src/unbound/render/debris.hpp

/// \brief One loose body part: its shape in world space as drawn now, its motion, the sphere it
///   collides as, its colour, the pose time it was spawned at, and whether it has come to rest.
struct DebrisPiece {
    BodyPartPose part{};
    Vec3<double> velocity{};  ///< mm/s
    Vec3<double> spin_axis{0.0, 0.0, 1.0};
    double spin_rate = 0.0;  ///< rad/s
    double contact_radius_mm = 0.0;
    RenderColor color{};
    std::int64_t born_ns = 0;
    bool resting = false;
};

/// \brief A suit as a renderer last drew it: what `spawnDebris` needs.
struct DebrisSuit {
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    RenderColor body_color;
    RenderColor effect_color;
};

/// \brief The centre a piece turns about and collides at: a sphere's `a`, the midpoint of a
///   capsule's or cylinder's `a` and `b`, a box's `box.center`.
[[nodiscard]] Vec3<Length> debrisCenter(BodyPartPose const& part);

/// \brief The pieces `suit` falls into at pose time `pose_ns`.
/// \pre as `posedBodyPartPoses` for `suit.state`, `suit.aim`.
/// \detail `k_body_part_max + 2` pieces: every part of `posedBodyPartPoses(suit.state, suit.aim,
///   tickFromNanos(pose_ns), suit.motion)` in order, coloured `bodyPartTone(kind, body_color,
///   effect_color)`, then the left and the right palm box of `humanHandPoses` as box parts in the
///   `k_wrist_joint` tone. For each: `born_ns = pose_ns`, `resting = false`, `contact_radius_mm`
///   the part's radius (sphere, capsule, cylinder) or its smallest half extent (box).
///   Velocity = the body's velocity + `k_debris_scatter_speed` along the unit vector from the
///   body's middle (`feet + (0, 0, describe(suit).height / 2)`) to the piece's centre (world up
///   when they coincide within 1 mm) + for every `e` of `explosions` with `|pose_ns -
///   toNanos(e.spawn_timestamp)| <= k_debris_blast_window_ns` and `d = |centre - e.position| <
///   R = explosionRadius(e)`: `k_debris_blast_speed * (1 - d / R) * explosionPushPercent(e) / 100`
///   along the unit vector from `e.position` to the centre (world up when `d < 1 mm`).
///   `spin_axis` is unit and `0 <= spin_rate <= k_debris_spin_max`; both depend only on
///   `suit.state.agent_id` and the piece's index. Two calls with equal arguments give identical
///   pieces. Pure.
[[nodiscard]] std::vector<DebrisPiece> spawnDebris(DebrisSuit const& suit,
                                                   std::span<Explosion const> explosions,
                                                   std::int64_t pose_ns);

/// \brief Moves every piece of `pieces` that is not resting by `elapsed_ns` of pose time against
///   the static solids of `map`.
/// \detail `elapsed_ns <= 0` changes nothing. An elapsed time above `k_debris_max_step_ns` is
///   applied as consecutive steps of at most that length. Per step of `dt` seconds and piece:
///   `velocity.z -= k_gravity * dt`; with `u = unit(velocity)`, `t = |velocity| * dt` and `hit =
///   clearanceAlong(map, centre, u, t + contact_radius, k_debris_cast_step_mm, 0)`: without a hit
///   the piece moves by `velocity * dt` and turns by `spin_rate * dt` about `spin_axis` through
///   its centre; with a hit at distance `h` it moves by `u * max(0, h - contact_radius)`,
///   `velocity` becomes `-velocity * k_debris_restitution` and `spin_rate` is multiplied by
///   `k_debris_restitution`; when the speed after a hit is below `k_debris_rest_speed` the piece
///   is `resting` with zero velocity and spin rate. A resting piece is never changed. A piece
///   moves rigidly: its radius, half extents, segment length and the orthonormality of a box's
///   axes are preserved. Pieces do not affect each other. Pure in its arguments.
void stepDebris(std::vector<DebrisPiece>& pieces, GameMap const& map, std::int64_t elapsed_ns);

/// \brief A piece's opacity `age_ns` after it was spawned: 1 for `age_ns <= k_debris_hold_ns`
///   (negative ages included), linear down to 0 at `k_debris_life_ns`, 0 from there on.
[[nodiscard]] float debrisAlpha(std::int64_t age_ns);

/// \brief A renderer's debris memory: the live pieces, the suits it drew last frame by agent id,
///   and the pose time and round epoch of that frame. Lives in a renderer, never in the
///   simulation.
struct DebrisField {
    std::vector<DebrisPiece> pieces;
    std::unordered_map<std::uint64_t, DebrisSuit> seen;
    std::int64_t last_pose_ns = 0;
    std::uint64_t round_epoch = 0;
    bool primed = false;
};

/// \brief Advances `field` to this frame: suits that were drawn last frame and are not in `suits`
///   fall into pieces, every piece is stepped, expired pieces are dropped.
/// \detail In order:
///   1. When the field is not `primed`, or `round_epoch` differs from the field's, or `pose_ns <
///      field.last_pose_ns`, or `pose_ns - field.last_pose_ns > k_debris_snap_ns`: every piece
///      and every remembered suit is dropped, `suits` are remembered, the two values stored,
///      `primed` set, and nothing else happens this call.
///   2. For every remembered suit whose `agent_id` is in no entry of `suits`:
///      `spawnDebris(it, explosions, pose_ns)` is appended.
///   3. `stepDebris(field.pieces, map, pose_ns - field.last_pose_ns)`.
///   4. Every piece with `pose_ns - born_ns >= k_debris_life_ns` is removed; then, while more
///      than `k_debris_max_pieces` remain, the piece with the smallest `born_ns` is removed.
///   5. `suits` are remembered (replacing the previous ones); `pose_ns` and `round_epoch` stored.
///   A suit present in both frames spawns nothing however far it moved. An empty `suits` makes
///   every remembered suit fall apart (unless step 1 applies).
void updateDebrisField(DebrisField& field, std::span<DebrisSuit const> suits,
                       std::span<Explosion const> explosions, GameMap const& map,
                       std::int64_t pose_ns, std::uint64_t round_epoch);

/// \brief Empties `field` and marks it not primed, so the next `updateDebrisField` only remembers
///   its suits. Called while debris is switched off or the capsule model is drawn.
void clearDebrisField(DebrisField& field);
```

```cpp
// src/unbound/render/renderer_api.hpp  (FrameScene, added field)

    /// Whether a vanished suit falls into loose body parts this frame (`graphics` config
    /// `death_debris`, applied live). When false no debris is spawned or drawn.
    bool death_debris = true;
```

Scene script: `bool death_debris = true;` with the Doxygen "`--death-debris on|off`: `FrameScene::death_debris`; any other value is the parse error `"unknown --death-debris '<v>'"`. Defaults to on."

## Acceptance criteria

Each holds for a light, a medium and a heavy suit.

1. A suit drawn in one frame and absent from the next leaves 28 pieces, each exactly where that body part was drawn, in its tone.
2. With no explosion in the window the pieces start with the body's velocity plus the scatter; with one, the pieces inside its radius also move away from its centre, faster the closer they were.
3. Pieces fall, stop on terrain and on structures, never pass through either at the speeds a death produces, and never move once resting.
4. Every piece is fully opaque for `k_debris_hold_ns`, fades, and is gone at `k_debris_life_ns`.
5. A round reset, a map change and a replay seek spawn nothing and clear what was there.
6. `death_debris = off` and the capsule suit model draw no debris, and switching back on does not make standing suits fall apart.
7. The same death gives the same pieces and the same tumble in both renderers and in repeated scene viewer runs.
8. Nothing under `src/unbound/physics/`, `unbound/`, `src/unbound/net/` or `src/unbound/replay/` is modified; `replay_test` passes; no `render` target reaches `physics:sim` (`check_structural_deps.sh` assertion 5).
9. `bazel build //...`, `tools/run_tests.sh` and `scripts/dependency-graph.sh --check` pass; `scripts/dependency_rules.txt` gains exactly the edges listed under "Files and dependency direction".
10. Pictures at 1280x720 and 1920x1080 of a two-agent scene where one suit is killed by a blast: the frame of the death, then 200 ms, 1 s, 3 s, 4 s and 5 s later. Pieces are recognisably the suit's parts, fly away from the blast, lie on the ground at 1 s and 3 s, are faint at 4 s and gone at 5 s.

## Test contract

Relations only; no constant as a literal.

- `debrisCenter`: one case per shape.
- `spawnDebris` (`//src/unbound/render:debris_test`), per suit:
  - count and order; each piece's `part` equals the posed part; colours follow `bodyPartTone`; contact radius per shape;
  - no explosion: every velocity is the body's plus a vector of the scatter speed pointing from the body's middle to the piece;
  - explosion classes: inside the time window and the radius (adds a component away from its centre, larger for a nearer piece, scaled by the push percent), outside the radius (adds nothing), outside the window on either side (adds nothing), two explosions (their contributions add), at both window boundaries;
  - a moving body: the body's velocity is in every piece;
  - spin axis unit, rate within bounds, equal for equal `agent_id` and index, different across indices;
  - determinism: two calls give identical pieces.
- `stepDebris`, on maps from `testing/map_fixtures.hpp`:
  - free fall over open space: the velocity gains gravity times the time, the position follows, the part moved rigidly (radius, half extents, segment length, orthonormal axes unchanged);
  - a piece above flat ground comes to rest with its centre within one cast step plus its contact radius of the surface and above it, and stays there under further steps;
  - the same on top of a structure;
  - a piece thrown at a wall ends on the near side;
  - a hit reverses and scales the velocity; below the rest speed it rests;
  - `elapsed_ns <= 0` changes nothing; one long step equals the sequence of short steps it is split into;
  - resting pieces are untouched; pieces do not affect each other (stepping two together equals stepping each alone).
- `debrisAlpha`: negative, zero, at the hold boundary, mid fade, at and beyond the life; monotone non-increasing.
- `updateDebrisField`:
  - the first call only remembers;
  - a suit missing in the next call spawns its pieces once and not again in later calls;
  - a suit present in both spawns nothing, also after a large move;
  - each reset condition (epoch change, time going back, a gap beyond the snap time) clears and spawns nothing;
  - expiry at the life time; the piece cap drops the oldest;
  - an empty `suits` after a populated frame makes every suit fall apart;
  - `clearDebrisField` then a populated call spawns nothing.
- Config and scene script: as for `body_motion` (parse both words, reject another, default, round trip, the default file, the flag's error text).
- Smoke scenario (a new test target in `tests/render_sim/`, the package for render helpers checked against a real `stepWorld`; a test under `src/unbound/render` may not reach `physics:sim`): a world from `testing/map_fixtures.hpp` with two agents stepped through `stepWorld`; one fires an explosive round that kills the other. A `DebrisField` is updated every tick with the suits present in the world and the world's explosions. The tick the victim leaves the world the field gains `k_body_part_max + 2` pieces; at least one piece has a velocity component away from the explosion larger than the scatter alone gives; after `k_debris_life_ns` the field is empty; the survivor never spawns pieces.
- Must not be tested: the constants' values, the hash's actual numbers, how many bounces a piece makes, picture content, renderer wiring (criteria 6, 7 and 10 cover it by pictures).

## Playtest steps

1. `./play`, local game with bots. Kill a bot with a disc at its feet.
   - Correct: the body bursts into its parts away from the blast; they drop, lie still, fade and are gone within five seconds.
   - Wrong: pieces sinking through the ground or a roof, pieces hanging in the air, a second burst from the same death, pieces appearing at a respawn.
   - Over-corrected: parts flying tens of metres, or a fade so long the field fills with parts in a busy fight.
2. Kill a bot with a chaingun (no blast): it crumples in place with its momentum.
3. Kill a fast-flying bot: the pieces carry on along its flight path.
4. `/kick` a bot and switch yourself to spectator (`/spec`): the body crumples without being thrown.
5. `/restart` and a map change with suits standing: nobody falls apart.
6. Slow time (numpad minus) during a death: the pieces fall in slow motion; stopped time freezes them.
7. `death_debris` off in the graphics settings: no pieces; on again: standing suits stay whole.
8. Watch a death in the kill cam and in a replay: the debris appears there too; seeking the replay clears it.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `render:debris` with every function, the rules-file edges, tests.
2. Config key, `FrameScene::death_debris`, `main.cpp`, the default config file, the scene viewer flag.
3. `addDebris` in `entity_effects`; the 3D backend's field (build the suit list where it resolves the body motions, update after the suits are drawn, draw, clear when off or capsule); then the 2D backend.
4. Gates; pictures.

Steps 1 and 2 are independent. Not parallel with any plan that edits the two renderer files or `render/entity_effects.*`.
The art critic judges criterion 10's pictures after the reviewer.

Orchestrator write-back: MAP.md (`render`: `:debris`), STATUS.md, PLAYTEST.md (the eight steps), `scripts/dependency_rules.txt` is the coder's.

## Out of scope / follow-ups

- Guns, robotic arms and fingers as pieces; a dropped weapon that stays.
- Surface normals for sliding and rolling (the world queries return only a distance today).
- The killing hit's direction for non-explosive kills (`DeathEvent` carries no direction and is not in the networked game events).
- A suit that dies and respawns without leaving the drawn set for a frame.
- With the suit meshes, a piece draws its part's mesh; the piece data does not change.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (the new edges are listed; `:debris` depends on `physics:types`, never `:sim`).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes; the hash replaces a random number generator; time is presentation time on the render thread).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
