/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/debris.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>

#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::render {

namespace {

constexpr double k_coincident_mm = 1.0;
constexpr double k_ns_per_second = 1e9;

Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Vec3<Length> fromMm(Vec3<double> const& v) {
    return {milliMetersF64(v.x), milliMetersF64(v.y), milliMetersF64(v.z)};
}

double lengthOf(Vec3<double> const& v) { return std::sqrt(dot(v, v)); }

Vec3<double> unitOrUp(Vec3<double> const& v) {
    double const len = lengthOf(v);
    if (len < k_coincident_mm) return {0.0, 0.0, 1.0};
    return v / len;
}

std::uint64_t mixBits(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

double unitInterval(std::uint64_t bits) {
    return static_cast<double>(bits >> 11U) / static_cast<double>(1ULL << 53U);
}

struct Spin {
    Vec3<double> axis;
    double rate = 0.0;
};

/// \brief The tumble of piece `index` of agent `agent_id`: a unit axis uniform on the sphere and
///   a rate in `[0, k_debris_spin_max]`, from a fixed hash of the two.
Spin debrisSpin(std::uint64_t agent_id, std::size_t index) {
    std::uint64_t const seed = mixBits(agent_id ^ mixBits(static_cast<std::uint64_t>(index) + 1U));
    std::uint64_t const h1 = mixBits(seed);
    std::uint64_t const h2 = mixBits(h1);
    std::uint64_t const h3 = mixBits(h2);
    double const z = 2.0 * unitInterval(h1) - 1.0;
    double const azimuth = 2.0 * std::numbers::pi * unitInterval(h2);
    double const ring = std::sqrt(std::max(0.0, 1.0 - z * z));
    return {Vec3<double>{ring * std::cos(azimuth), ring * std::sin(azimuth), z},
            k_debris_spin_max * unitInterval(h3)};
}

double contactRadiusMm(BodyPartPose const& part) {
    if (part.shape != BodyPartShape::k_box && part.shape != BodyPartShape::k_ellipsoid) {
        return part.radius.numerical_value_in(mm);
    }
    Vec3<double> const half = toMm(part.box.half_extents);
    return std::min({std::fabs(half.x), std::fabs(half.y), std::fabs(half.z)});
}

Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c));
}

void translatePiece(DebrisPiece& piece, Vec3<double> const& delta_mm) {
    BodyPartPose& part = piece.part;
    part.a = fromMm(toMm(part.a) + delta_mm);
    part.b = fromMm(toMm(part.b) + delta_mm);
    part.box.center = fromMm(toMm(part.box.center) + delta_mm);
    part.frame_origin = fromMm(toMm(part.frame_origin) + delta_mm);
    piece.frame_origin = piece.frame_origin + delta_mm;
}

void rotatePiece(DebrisPiece& piece, Vec3<double> const& center_mm, Vec3<double> const& axis,
                 double angle) {
    BodyPartPose& part = piece.part;
    auto const turn = [&](Vec3<Length> const& p) {
        return fromMm(center_mm + rotated(toMm(p) - center_mm, axis, angle));
    };
    part.a = turn(part.a);
    part.b = turn(part.b);
    if (part.shape == BodyPartShape::k_box || part.shape == BodyPartShape::k_ellipsoid) {
        part.box.center = turn(part.box.center);
        part.box.forward = rotated(part.box.forward, axis, angle);
        part.box.right = rotated(part.box.right, axis, angle);
        part.box.up = rotated(part.box.up, axis, angle);
    }
    part.frame_origin = turn(part.frame_origin);
    part.frame_right = rotated(part.frame_right, axis, angle);
    part.frame_forward = rotated(part.frame_forward, axis, angle);
    part.frame_up = rotated(part.frame_up, axis, angle);
    piece.frame_origin = center_mm + rotated(piece.frame_origin - center_mm, axis, angle);
    piece.frame_right = rotated(piece.frame_right, axis, angle);
    piece.frame_forward = rotated(piece.frame_forward, axis, angle);
    piece.frame_up = rotated(piece.frame_up, axis, angle);
}

/// \brief The collision cast's sample spacing for a piece of `contact_radius_mm`:
///   `k_debris_cast_step_mm`, or the contact radius when that is smaller and positive.
double castStepMm(double contact_radius_mm) {
    double const step = k_debris_cast_step_mm.numerical_value_in(mm);
    return contact_radius_mm > 0.0 ? std::min(step, contact_radius_mm) : step;
}

/// \brief Moves `piece`, whose centre is `center`, by `velocity * dt` and turns it by
///   `spin_rate * dt` about `spin_axis` through its moved centre.
void flyPiece(DebrisPiece& piece, Vec3<double> const& center, double dt) {
    translatePiece(piece, piece.velocity * dt);
    if (piece.spin_rate != 0.0) {
        rotatePiece(piece, center + piece.velocity * dt, piece.spin_axis, piece.spin_rate * dt);
    }
}

void stepPiece(DebrisPiece& piece, GameMap const& map, double dt) {
    double const gravity_mm_s2 = k_gravity.numerical_value_in(mm / (s * s));
    piece.velocity.z -= gravity_mm_s2 * dt;
    double const speed = lengthOf(piece.velocity);
    Vec3<double> const center = toMm(debrisCenter(piece.part));
    double const travel = speed * dt;
    double const range = travel + piece.contact_radius_mm;
    double const cast_step = castStepMm(piece.contact_radius_mm);
    ClearanceHit hit{};
    if (speed > 0.0 && range > 0.0) {
        Vec3<double> const direction = piece.velocity / speed;
        hit = clearanceAlong(map, center, direction, range, cast_step, 0.0);
        if (!hit.hit && travel > 0.0) {
            ClearanceHit const at_end = clearanceAlong(map, center + direction * travel, direction,
                                                       cast_step, cast_step, 0.0);
            if (at_end.hit && at_end.distance_mm == 0.0) hit = ClearanceHit{true, travel};
        }
    }
    if (!hit.hit) {
        flyPiece(piece, center, dt);
        return;
    }
    Vec3<double> const u = piece.velocity / speed;
    bool const mostly_down = -piece.velocity.z > std::hypot(piece.velocity.x, piece.velocity.y);
    translatePiece(piece, u * std::max(0.0, hit.distance_mm - piece.contact_radius_mm));
    piece.velocity = piece.velocity * -k_debris_restitution;
    piece.spin_rate *= k_debris_restitution;
    if (mostly_down && lengthOf(piece.velocity) < k_debris_rest_speed.numerical_value_in(mm / s)) {
        piece.velocity = {};
        piece.spin_rate = 0.0;
        piece.resting = true;
    }
}

DebrisPiece makePiece(BodyPartPose const& part, std::int64_t pose_ns) {
    DebrisPiece piece;
    piece.part = part;
    piece.born_ns = pose_ns;
    piece.contact_radius_mm = contactRadiusMm(part);
    piece.frame_origin = toMm(part.frame_origin);
    piece.frame_right = part.frame_right;
    piece.frame_forward = part.frame_forward;
    piece.frame_up = part.frame_up;
    return piece;
}

}  // namespace

Vec3<Length> debrisCenter(BodyPartPose const& part) {
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return part.a;
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box:
            return part.box.center;
        case BodyPartShape::k_capsule:
            break;
    }
    return fromMm((toMm(part.a) + toMm(part.b)) * 0.5);
}

std::vector<DebrisPiece> spawnDebris(DebrisSuit const& suit, std::span<Explosion const> explosions,
                                     std::int64_t pose_ns) {
    TickPoint const now = tickFromNanos(pose_ns);
    SDL_FColor const body{suit.body_color.r, suit.body_color.g, suit.body_color.b,
                          suit.body_color.a};
    SDL_FColor const effect{suit.effect_color.r, suit.effect_color.g, suit.effect_color.b,
                            suit.effect_color.a};
    BodyPartPoses const poses =
        posedBodyPartPoses(suit.state, suit.aim, now, suit.motion, suit.presentation);
    std::vector<DebrisPiece> pieces;
    pieces.reserve(poses.count);
    SDL_FColor const armor{suit.armor_color.r, suit.armor_color.g, suit.armor_color.b,
                           suit.armor_color.a};
    std::array<SDL_FColor, 4> const mid_palette = mannequinPalette(armor, body);
    for (std::size_t i = 0; i < poses.count; ++i) {
        pieces.push_back(makePiece(poses.parts[i], pose_ns));
        pieces.back().part_index = i;
    }
    Faction const faction = factionOfTeam(suit.state.spawn.team_id);
    std::array<SDL_FColor, 4> const mesh_palette =
        suitBodyPalette(armor, body, effect, factionStyle(faction).mesh.skin);
    std::array<RenderColor, 4> palette{};
    std::array<RenderColor, 4> body_palette{};
    for (std::size_t tone = 0; tone < palette.size(); ++tone) {
        palette[tone] = RenderColor{mesh_palette[tone].r, mesh_palette[tone].g,
                                    mesh_palette[tone].b, mesh_palette[tone].a};
        body_palette[tone] = RenderColor{mid_palette[tone].r, mid_palette[tone].g,
                                         mid_palette[tone].b, mid_palette[tone].a};
    }
    for (DebrisPiece& piece : pieces) {
        piece.suit_type = suit.state.spawn.suit_type;
        piece.faction = faction;
        piece.gender = suit.gender;
        piece.palette = palette;
        piece.body_palette = body_palette;
    }

    Vec3<double> const body_velocity{
        static_cast<double>(suit.state.live.body.velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(suit.state.live.body.velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(suit.state.live.body.velocity.z.numerical_value_in(mm / s))};
    double const height_mm = static_cast<double>(
        suit::describe(suit.state.spawn.suit_type).height.numerical_value_in(mm));
    Vec3<double> const middle{
        static_cast<double>(suit.state.live.body.position.x.numerical_value_in(mm)),
        static_cast<double>(suit.state.live.body.position.y.numerical_value_in(mm)),
        static_cast<double>(suit.state.live.body.position.z.numerical_value_in(mm)) +
            height_mm / 2.0};
    double const scatter = k_debris_scatter_speed.numerical_value_in(mm / s);
    double const blast = k_debris_blast_speed.numerical_value_in(mm / s);

    for (std::size_t index = 0; index < pieces.size(); ++index) {
        DebrisPiece& piece = pieces[index];
        Vec3<double> const center = toMm(debrisCenter(piece.part));
        Vec3<double> velocity = body_velocity + unitOrUp(center - middle) * scatter;
        for (Explosion const& e : explosions) {
            if (std::llabs(pose_ns - toNanos(e.spawn_timestamp)) > k_debris_blast_window_ns) {
                continue;
            }
            Vec3<double> const origin{static_cast<double>(e.position.x.numerical_value_in(mm)),
                                      static_cast<double>(e.position.y.numerical_value_in(mm)),
                                      static_cast<double>(e.position.z.numerical_value_in(mm))};
            double const falloff = explosionFalloff(e, Vec3d{center.x, center.y, center.z});
            if (falloff <= 0.0) continue;
            velocity = velocity + unitOrUp(center - origin) * (blast * falloff);
        }
        piece.velocity = velocity;
        Spin const spin = debrisSpin(suit.state.spawn.agent_id, index);
        piece.spin_axis = spin.axis;
        piece.spin_rate = spin.rate;
    }
    return pieces;
}

void stepDebris(std::vector<DebrisPiece>& pieces, GameMap const& map, std::int64_t elapsed_ns) {
    std::int64_t remaining = elapsed_ns;
    while (remaining > 0) {
        std::int64_t const step_ns = std::min(remaining, k_debris_max_step_ns);
        double const dt = static_cast<double>(step_ns) / k_ns_per_second;
        for (DebrisPiece& piece : pieces) {
            if (!piece.resting) stepPiece(piece, map, dt);
        }
        remaining -= step_ns;
    }
}

DebrisPiece debrisAt(DebrisPiece const& piece, std::int64_t elapsed_ns) {
    DebrisPiece result = piece;
    if (result.resting) return result;
    double const gravity_mm_s2 = k_gravity.numerical_value_in(mm / (s * s));
    std::int64_t remaining = std::clamp<std::int64_t>(elapsed_ns, 0, k_debris_extrapolate_max_ns);
    while (remaining > 0) {
        std::int64_t const step_ns = std::min(remaining, k_debris_max_step_ns);
        double const dt = static_cast<double>(step_ns) / k_ns_per_second;
        result.velocity.z -= gravity_mm_s2 * dt;
        flyPiece(result, toMm(debrisCenter(result.part)), dt);
        remaining -= step_ns;
    }
    return result;
}

float debrisAlpha(std::int64_t age_ns) {
    if (age_ns <= k_debris_hold_ns) return 1.0f;
    if (age_ns >= k_debris_life_ns) return 0.0f;
    double const fade = static_cast<double>(age_ns - k_debris_hold_ns) /
                        static_cast<double>(k_debris_life_ns - k_debris_hold_ns);
    return static_cast<float>(1.0 - fade);
}

bool debrisFieldResets(bool primed, std::uint64_t last_epoch, std::int64_t last_pose_ns,
                       std::uint64_t epoch, std::int64_t pose_ns) {
    return !primed || epoch != last_epoch ||
           pose_ns < last_pose_ns - k_debris_rewind_tolerance_ns ||
           pose_ns - last_pose_ns > k_debris_snap_ns;
}

void updateDebrisField(DebrisField& field, std::span<DebrisSuit const> suits,
                       std::span<Explosion const> explosions, GameMap const& map,
                       std::int64_t pose_ns, std::uint64_t round_epoch) {
    auto const remember = [&](std::int64_t stored_pose_ns) {
        field.seen.clear();
        for (DebrisSuit const& suit : suits)
            field.seen.insert_or_assign(suit.state.spawn.agent_id, suit);
        field.last_pose_ns = stored_pose_ns;
        field.round_epoch = round_epoch;
    };
    if (debrisFieldResets(field.primed, field.round_epoch, field.last_pose_ns, round_epoch,
                          pose_ns)) {
        field.pieces.clear();
        remember(pose_ns);
        field.primed = true;
        return;
    }
    pose_ns = std::max(pose_ns, field.last_pose_ns);
    for (auto const& [agent_id, suit] : field.seen) {
        bool const still_drawn = std::ranges::any_of(
            suits, [id = agent_id](DebrisSuit const& s) { return s.state.spawn.agent_id == id; });
        if (still_drawn) continue;
        std::vector<DebrisPiece> spawned = spawnDebris(suit, explosions, pose_ns);
        field.pieces.insert(field.pieces.end(), spawned.begin(), spawned.end());
    }
    stepDebris(field.pieces, map, pose_ns - field.last_pose_ns);
    std::erase_if(field.pieces, [pose_ns](DebrisPiece const& piece) {
        return pose_ns - piece.born_ns >= k_debris_life_ns;
    });
    if (field.pieces.size() > k_debris_max_pieces) {
        std::stable_sort(field.pieces.begin(), field.pieces.end(),
                         [](DebrisPiece const& lhs, DebrisPiece const& rhs) {
                             return lhs.born_ns < rhs.born_ns;
                         });
        auto const excess = static_cast<std::ptrdiff_t>(field.pieces.size() - k_debris_max_pieces);
        field.pieces.erase(field.pieces.begin(), field.pieces.begin() + excess);
    }
    remember(pose_ns);
}

void forgetDebrisSuits(DebrisField& field, std::span<std::uint64_t const> agent_ids) {
    for (std::uint64_t const agent_id : agent_ids) field.seen.erase(agent_id);
}

void clearDebrisField(DebrisField& field) {
    field.pieces.clear();
    field.seen.clear();
    field.primed = false;
}

}  // namespace unbound::render
