/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/explosion.hpp"

// Death debris: a suit that leaves the drawn set falls into its body parts, which keep the body's
// velocity, are thrown by a nearby explosion, fall against the static map, fade and are gone.
// Presentation only: no simulation, wire or replay code reads it. No SDL runtime; the palettes come
// from `suitBodyPalette` and `mannequinPalette`, which speak `SDL_FColor`.
namespace unbound::render {

/// \todo ISSUE 26-12-14-16 A target killed by a direct hit stays standing about 5 frames before it
/// breaks apart
/// \brief How long a piece lives: it is removed when its age reaches this.
inline constexpr std::int64_t k_debris_life_ns = 5'000'000'000;
/// \brief How long a piece stays fully opaque before it fades.
inline constexpr std::int64_t k_debris_hold_ns = 3'000'000'000;
/// \brief The speed every piece gains away from the body's middle.
inline constexpr Speed k_debris_scatter_speed = 1.5 * m / s;
/// \brief The speed a piece gains at the centre of a full-push blast.
inline constexpr Speed k_debris_blast_speed = 12.0 * m / s;
/// \brief How far an explosion's spawn time may lie from the spawn pose time (either side) to
///   throw the pieces.
inline constexpr std::int64_t k_debris_blast_window_ns = 150'000'000;
/// \brief The largest tumble rate, rad/s.
inline constexpr double k_debris_spin_max = 6.0;
/// \brief The share of speed and spin a piece keeps when it hits something.
inline constexpr double k_debris_restitution = 0.25;
/// \brief Below this speed after a hit a piece rests.
inline constexpr Speed k_debris_rest_speed = 0.4 * m / s;
/// \brief The sample spacing of the collision cast.
inline constexpr MilliMeterF64 k_debris_cast_step_mm = 50.0 * mm;
/// \brief The longest single integration step.
inline constexpr std::int64_t k_debris_max_step_ns = 20'000'000;
/// \brief A pose-time jump above this resets a `DebrisField`.
inline constexpr std::int64_t k_debris_snap_ns = 1'000'000'000;
/// \brief The largest backward pose step a debris field treats as jitter rather than a rewind.
inline constexpr std::int64_t k_debris_rewind_tolerance_ns = 20'000'000;
/// \brief The most pieces a `DebrisField` keeps.
inline constexpr std::size_t k_debris_max_pieces = 448;
/// \brief The most pose time `debrisAt` carries a piece forward.
inline constexpr std::int64_t k_debris_extrapolate_max_ns = 50'000'000;

/// \brief One loose body part: its shape in world space as drawn now, its motion, the sphere it
///   collides as, the pose time it was spawned at, whether it has come to rest, and
///   the frame its generated mesh is drawn in (the part's bone frame, carried rigidly with the
///   part).
struct DebrisPiece {
    BodyPartPose part{};
    Vec3<double> velocity{};  ///< mm/s
    Vec3<double> spin_axis{0.0, 0.0, 1.0};
    double spin_rate = 0.0;  ///< rad/s
    double contact_radius_mm = 0.0;
    std::int64_t born_ns = 0;
    bool resting = false;
    Vec3<double> frame_origin{};  ///< mm
    Vec3<double> frame_right{};
    Vec3<double> frame_forward{};
    Vec3<double> frame_up{};
    /// The suit the piece came from and the part's index in `suitBody(suit_type)`: which mesh
    /// draws it.
    suit::SuitType suit_type = suit::SuitType::k_light;
    std::size_t part_index = 0;
    /// The faction the suit was drawn as: whose body meshes draw the piece.
    Faction faction = Faction::k_merc;
    /// The body the suit was drawn with (`DebrisSuit::gender`).
    Gender gender = Gender::k_male;
    /// The suit's mesh palette (`suitBodyPalette`, in `MeshTone` order).
    std::array<RenderColor, 4> palette{};
    /// The suit's mid-detail mannequin palette (`mannequinPalette`, in `MeshTone` order).
    std::array<RenderColor, 4> body_palette{};
};

/// \brief A suit as a renderer last drew it: what `spawnDebris` needs.
struct DebrisSuit {
    PlayerState state;
    /// `state`'s presentation (the swap pose of the arms the pieces start from).
    AgentPresentation presentation;
    WeaponAim aim;
    BodyMotion motion;
    RenderColor body_color;
    RenderColor armor_color;
    RenderColor effect_color;
    /// The body the suit was drawn with: which gender's meshes draw its pieces.
    Gender gender = Gender::k_male;
};

/// \brief The centre a piece turns about and collides at: a sphere's `a`, the midpoint of a
///   capsule's `a` and `b`, a box's or ellipsoid's `box.center`.
[[nodiscard]] Vec3<Length> debrisCenter(BodyPartPose const& part);

/// \brief The pieces `suit` falls into at pose time `pose_ns`.
/// \pre as `posedBodyPartPoses` for `suit.state`, `suit.aim` (`aim.frame` unit, valid suit type,
///   every field of `suit.motion` finite); every explosion of `explosions` has an explosive
///   source weapon (as `explosionRadius`).
/// \detail `k_body_part_max` pieces: every part of `posedBodyPartPoses(suit.state, suit.aim,
///   tickFromNanos(pose_ns), suit.motion, suit.presentation)` in order (the hands are its `k_hand`
///   parts). For each: `born_ns = pose_ns`, `resting = false`, `contact_radius_mm` the part's
///   radius (sphere; a capsule's `radius` at `a`) or its smallest half extent (box, ellipsoid); the
///   frame is the part's `frame_*` (`frame_origin` in mm); `suit_type =
///   suit.state.spawn.suit_type`; `part_index` the piece's index (the part's index in `suitBody`);
///   `faction = factionOfTeam(suit.state.spawn.team_id)`; `gender = suit.gender`; `palette =
///   suitBodyPalette(armor_color, body_color, effect_color, factionStyle(faction).mesh.skin)`;
///   `body_palette = mannequinPalette(armor_color, body_color)`. Velocity (mm/s) = the body's
///   velocity + `k_debris_scatter_speed` along the unit vector from the body's middle
///   (`body.position + (0, 0, suit::describe(suit_type).height / 2)`) to the piece's centre (world
///   up when they coincide within 1 mm) + for every `e` of `explosions` with
///   `|pose_ns - toNanos(e.spawn_timestamp)| <= k_debris_blast_window_ns` and `d = |centre -
///   e.position| < R = explosionRadius(e)`: `k_debris_blast_speed * f` with `f =
///   explosionFalloff(e, centre)` (kinematics/explosion.hpp: 1 for `d <= R / 2`, then linear to 0
///   at `R`; the same for every payload) along the unit vector from `e.position` to the centre
///   (world up when `d < 1 mm`); contributions of several explosions add. An explosion outside the
///   window or at `d >= R` adds nothing. `spin_axis` is unit and `0 <= spin_rate <=
///   k_debris_spin_max`; both depend only on `suit.state.agent_id` and the piece's index (a fixed
///   integer hash, no random number generator), and differ between indices of one agent. Two calls
///   with equal arguments give identical pieces. Pure.
/// \todo ISSUE 26-10-01-00 Fix death debris colour and resting art
[[nodiscard]] std::vector<DebrisPiece> spawnDebris(DebrisSuit const& suit,
                                                   std::span<Explosion const> explosions,
                                                   std::int64_t pose_ns);

/// \brief Moves every piece of `pieces` that is not resting by `elapsed_ns` of pose time against
///   the static solids of `map` (terrain, regions, structures, as `clearanceAlong` sees them).
/// \detail `elapsed_ns <= 0` changes nothing. The elapsed time is applied as consecutive steps of
///   `k_debris_max_step_ns` followed by one step of the remainder (when non-zero), so one call
///   equals the sequence of calls with those step lengths. Per step of `dt` seconds and piece:
///   `velocity.z -= k_gravity * dt`; with `u = unit(velocity)`, `t = |velocity| * dt`, the cast
///   step `c = min(k_debris_cast_step_mm, contact_radius)` (`k_debris_cast_step_mm` for a zero
///   contact radius) and `hit = clearanceAlong(map, centre, u, t + contact_radius, c, 0)`; when
///   that finds nothing but the move's end point `centre + u * t` is itself solid
///   (`clearanceAlong(map, centre + u * t, u, c, c, 0)` hits at distance 0), the hit is at `h =
///   t`. So for every contact radius > 0 a piece never ends a step with its centre inside a
///   solid it moved into. Without a hit (or with a zero velocity) the piece moves by `velocity *
///   dt` and turns by `spin_rate * dt` about `spin_axis` through its centre (every point `a`, `b`,
///   `box.center` and the box axes rotate); with a hit at distance `h` it moves by `u * max(0, h -
///   contact_radius)` without turning, `velocity` becomes `-velocity * k_debris_restitution` and
///   `spin_rate` is multiplied by `k_debris_restitution`. A piece comes to rest only after a hit
///   that was mostly downward -- just before the hit (after gravity) its downward speed exceeds
///   its horizontal speed, `-velocity.z > |(velocity.x, velocity.y)|`, a hit within 45 degrees of
///   straight down -- and whose speed after the hit is below `k_debris_rest_speed`: it is then
///   `resting` with zero velocity and spin rate, and later steps skip it. After any other hit
///   (level or slanted sideways into a wall, upward into a ceiling, or fast) it keeps its reversed,
///   damped velocity and falls on. A resting piece is never changed. A piece moves rigidly: its
///   radius, half extents, segment length and the orthonormality of a box's axes are preserved
///   (within rounding). The frame's origin moves and its axes turn with the part (the piece's
///   `frame_*` and its `part.frame_*` alike, by the same translation and rotation as the part's
///   points), so the part's centre expressed in the frame stays constant and the axes stay
///   orthonormal (within rounding). Pieces do not affect each other. Pure in its arguments.
void stepDebris(std::vector<DebrisPiece>& pieces, GameMap const& map, std::int64_t elapsed_ns);

/// \brief `piece` carried `elapsed_ns` of pose time forward in free flight, for drawing between
///   steps.
/// \detail Exactly what `stepDebris` does to a copy of `piece` over `e = clamp(elapsed_ns, 0,
///   k_debris_extrapolate_max_ns)` on a map with no solid anywhere near its path: the same
///   sub-steps of `k_debris_max_step_ns` and a remainder, each applying gravity, then moving by
///   `velocity * dt` and turning by `spin_rate * dt` about `spin_axis` through the centre. No
///   collision is checked, so the result may lie inside a solid. A resting piece, or `e == 0`
///   (every `elapsed_ns <= 0`), is returned unchanged. Rigidity and frame rules as `stepDebris`.
///   Pure; reads no map.
[[nodiscard]] DebrisPiece debrisAt(DebrisPiece const& piece, std::int64_t elapsed_ns);

/// \brief A piece's opacity `age_ns` after it was spawned: 1 for `age_ns <= k_debris_hold_ns`
///   (negative ages included), linear down to 0 at `k_debris_life_ns`, 0 from there on.
///   Monotone non-increasing in `age_ns`.
[[nodiscard]] float debrisAlpha(std::int64_t age_ns);

/// \brief A renderer's debris memory: the live pieces, the suits it drew last frame by agent id
///   (less those `forgetDebrisSuits` dropped since), and the pose time and round epoch of that
///   frame. Lives in a renderer, never in the simulation.
struct DebrisField {
    std::vector<DebrisPiece> pieces;
    std::unordered_map<std::uint64_t, DebrisSuit> seen;
    std::int64_t last_pose_ns = 0;
    std::uint64_t round_epoch = 0;
    bool primed = false;
};

/// \brief Whether a debris field primed at (`last_epoch`, `last_pose_ns`) drops all its pieces
///   when asked for (`epoch`, `pose_ns`).
/// \detail True when `!primed`, or `epoch != last_epoch`, or `pose_ns < last_pose_ns -
///   k_debris_rewind_tolerance_ns` (a rewind), or `pose_ns - last_pose_ns > k_debris_snap_ns` (a
///   jump ahead). A backward step of at most `k_debris_rewind_tolerance_ns` is jitter, not a
///   rewind: false. Pure.
[[nodiscard]] bool debrisFieldResets(bool primed, std::uint64_t last_epoch,
                                     std::int64_t last_pose_ns, std::uint64_t epoch,
                                     std::int64_t pose_ns);

/// \brief Advances `field` to this frame: suits that were drawn last frame and are not in `suits`
///   fall into pieces, every piece is stepped, expired pieces are dropped.
/// \pre as `spawnDebris` for every remembered suit and `explosions`.
/// \detail In order:
///   1. When `debrisFieldResets(field.primed, field.round_epoch, field.last_pose_ns,
///      round_epoch, pose_ns)`: every piece and every remembered suit is dropped, `suits` are
///      remembered, `pose_ns` and `round_epoch` stored, `primed` set, and nothing else happens
///      this call.
///   Otherwise let `t = max(pose_ns, field.last_pose_ns)`: a tolerated backward step (`pose_ns`
///   at most `k_debris_rewind_tolerance_ns` before `field.last_pose_ns`) is handled as a call at
///   `field.last_pose_ns`, so the field never moves back in time.
///   2. For every remembered suit whose `agent_id` is in no entry of `suits`:
///      `spawnDebris(it, explosions, t)` is appended (in no specified order across suits).
///   3. `stepDebris(field.pieces, map, t - field.last_pose_ns)` (zero on a tolerated backward
///      step); the pieces spawned in step 2 are stepped too (by that elapsed time).
///   4. Every piece with `t - born_ns >= k_debris_life_ns` is removed; then, while more than
///      `k_debris_max_pieces` remain, the piece with the smallest `born_ns` is removed.
///   5. `suits` are remembered (replacing the previous ones; of several entries with one
///      `agent_id` the last is kept); `t` stored as `last_pose_ns`, `round_epoch` stored.
///   A suit present in both frames spawns nothing however far it moved. An empty `suits` makes
///   every remembered suit fall apart (unless step 1 applies).
void updateDebrisField(DebrisField& field, std::span<DebrisSuit const> suits,
                       std::span<Explosion const> explosions, GameMap const& map,
                       std::int64_t pose_ns, std::uint64_t round_epoch);

/// \brief Drops the remembered suits of `agent_ids`, so the next `updateDebrisField` spawns nothing
///   for them when they are missing from its `suits`.
/// \detail Pieces, `primed`, the pose time and the epoch are unchanged; an id with no remembered
///   suit is ignored.
void forgetDebrisSuits(DebrisField& field, std::span<std::uint64_t const> agent_ids);

/// \brief Empties `field` (pieces and remembered suits) and marks it not primed, so the next
///   `updateDebrisField` only remembers its suits. Called while debris is switched off or the
///   capsule model is drawn.
void clearDebrisField(DebrisField& field);

}  // namespace unbound::render
