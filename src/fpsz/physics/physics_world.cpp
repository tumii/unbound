#include "src/fpsz/physics/physics_world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "src/fpsz/core/angle.hpp"
#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/entity.hpp"
#include "src/fpsz/physics/movement.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/physics/surface_contact.hpp"
#include "src/fpsz/physics/volume.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

namespace {

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

// Read the stored affine position (mm int64) as a typed length vector for
// the integrator math, and round typed length/speed results back into the
// authoritative mm-int64 stored forms.
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.y.numerical_value_in(mm / s)) * (mm / s),
            roundToMm(v.z.numerical_value_in(mm / s)) * (mm / s)};
}

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm)) * mm, roundToMm(v.y.numerical_value_in(mm)) * mm,
            roundToMm(v.z.numerical_value_in(mm)) * mm};
}

// Snap an attachment normal onto the fixed-point grid it is stored and wired on,
// so a locally-simulated agent and one rebuilt from a snapshot classify support
// identically (same discipline as position/velocity rounding).
Vec3<double> toStoredNormal(Vec3<double> const& n) {
    auto q = [](double v) { return std::round(v * k_attach_normal_scale) / k_attach_normal_scale; };
    return {q(n.x), q(n.y), q(n.z)};
}

// Unwrap typed accel/direction vectors down to raw Vec3d for the
// debug-overlay layer (PlayerDebugInfo), which is render-side display, not
// physics -- kept untyped (mm/s^2 doubles) like the trail layer.
Vec3d toVec3d(Vec3<Acceleration> const& a) {
    return {a.x.numerical_value_in(mm / (s * s)), a.y.numerical_value_in(mm / (s * s)),
            a.z.numerical_value_in(mm / (s * s))};
}
Vec3d toVec3d(Vec3<double> const& v) { return {v.x, v.y, v.z}; }

// Cross product of two plain-direction vectors -- Vec3 exposes no cross operator
// (dot/magnitude cover the physics elsewhere); the only use is building the
// wall-ride tangent frame below.
Vec3<double> cross(Vec3<double> const& a, Vec3<double> const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// World +z projected onto a face's tangent plane (its `outward_normal`),
// normalized: "up the face". Well-defined for any non-horizontal (steep) face,
// which is the only place the wall ride runs.
Vec3<double> faceUpDir(Vec3<double> const& outward_normal) {
    return normalized(Vec3<double>{0.0, 0.0, 1.0} - outward_normal * outward_normal.z);
}

// The face-tangent "forward" for a surface-relative wall ride: the view heading
// dropped onto the face's tangent plane, normalized. Falls back to the current
// tangential-velocity direction when the heading is ~along the normal (looking
// straight into the face), then to up-the-face if even that is degenerate.
Vec3<double> faceForwardDir(Vec3<double> const& heading_dir, Vec3<Speed> const& tangential_velocity,
                            Vec3<double> const& outward_normal) {
    Vec3<double> const on_face = heading_dir - outward_normal * dot(heading_dir, outward_normal);
    if (dot(on_face, on_face) > 1e-9) return normalized(on_face);
    Vec3<double> const vel_dir = normalized(tangential_velocity);
    if (dot(vel_dir, vel_dir) > 1e-9) return vel_dir;
    return faceUpDir(outward_normal);
}

// Runtime SuitType -> collision shape / mass, so an agent's capsule and
// mass can be resolved from the one `suit_type` its PlayerState carries
// (ego + bots are a mix of suits). Local per-call-site dispatch, per this
// project's "dispatch at call sites" convention -- projectile.cpp/
// explosion.cpp keep their own copies for the same reason.
Capsule collisionVolumeForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::collisionVolume();
        case SuitType::k_medium:
            return MediumSuit::collisionVolume();
        case SuitType::k_heavy:
            return HeavySuit::collisionVolume();
    }
    return LightSuit::collisionVolume();
}

KilogramF64 massForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::mass();
        case SuitType::k_medium:
            return MediumSuit::mass();
        case SuitType::k_heavy:
            return HeavySuit::mass();
    }
    return LightSuit::mass();
}

}  // namespace

void projectOntoSlice(Slice const& slice, Vec3<Length>* pos, Vec3<Speed>* vel) {
    // slice.origin/direction are the render layer's raw Vec3d (mm / unit
    // vector); origin gets lifted to typed length, direction is a
    // dimensionless Vec3<double>.
    Vec3<double> const slice_dir{slice.direction.x, slice.direction.y, slice.direction.z};
    Length const origin_x = slice.origin.x * mm;
    Length const origin_y = slice.origin.y * mm;
    Length const along =
        dot(Vec3<Length>{pos->x - origin_x, pos->y - origin_y, 0.0 * mm}, slice_dir);
    pos->x = origin_x + slice_dir.x * along;
    pos->y = origin_y + slice_dir.y * along;

    Speed const v_along = dot(Vec3<Speed>{vel->x, vel->y, 0.0 * mm / s}, slice_dir);
    vel->x = slice_dir.x * v_along;
    vel->y = slice_dir.y * v_along;
}

Vec3<Speed> resolveImpactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                  double bounce_fraction) {
    Speed const v_normal = dot(velocity, normal);
    if (v_normal >= 0.0 * (m / s)) return velocity;

    Speed const speed = magnitude(velocity);
    Speed const inward_speed = -v_normal;
    // sin(impact angle), clamped to [0,1]: floating-point rounding in the
    // division can otherwise push this a hair past 1.0 for a near-exact
    // head-on hit, which would make (1-s) go slightly negative below.
    // Named impact_sin, not `s`, to avoid shadowing the `s` second-unit
    // symbol used in the `m / s` unit expressions below.
    double const impact_sin =
        speed > 1e-9 * (m / s)
            ? std::min(1.0, (inward_speed / speed).numerical_value_in(mp_units::one))
            : 1.0;

    Vec3<Speed> const tangential_velocity = velocity - normal * v_normal;
    Speed const tangential_speed = magnitude(tangential_velocity);
    Vec3<double> const tangential_dir = normalized(tangential_velocity);

    // Redistribute *energy* (v^2), not raw speed: bounce_speed is a
    // direct velocity (a restitution-coefficient-style "5% of impact
    // speed bounces back"), but the leftover budget for transfer vs.
    // dissipation must be tracked in energy terms. Summing speed deltas
    // directly across what were orthogonal components can produce a
    // resultant speed *larger* than the incoming speed -- see the unit
    // tests in physics_world_test.cc.
    Speed const bounce_speed = bounce_fraction * impact_sin * inward_speed;
    auto const inward_energy = inward_speed * inward_speed;
    auto const remaining_energy =
        std::max(0.0 * (m / s) * (m / s), inward_energy - bounce_speed * bounce_speed);
    auto const transfer_energy = remaining_energy * (1.0 - impact_sin);

    // Guard against sqrt of a tiny negative due to floating-point noise
    // (most visible right at a head-on hit, where tangential_speed is
    // itself ~0).
    Speed const new_tangential_speed = mp_units::sqrt(
        std::max(0.0 * (m / s) * (m / s), tangential_speed * tangential_speed + transfer_energy));

    return tangential_dir * new_tangential_speed + normal * bounce_speed;
}

Vec3<Speed> resolveWallImpact(Vec3<Speed> const& velocity, Vec3<double> const& wall_normal,
                              double bounce_fraction) {
    Vec3<Speed> const horizontal_velocity{velocity.x, velocity.y, 0.0 * mm / s};
    Vec3<Speed> const resolved =
        resolveImpactVelocity(horizontal_velocity, wall_normal, bounce_fraction);
    return Vec3<Speed>{resolved.x, resolved.y, velocity.z};
}

double shieldRegenRateHpPerSecond(double seconds_since_gate_opened) {
    return std::exp(1.0 + 1.5 * seconds_since_gate_opened);
}

std::int32_t applyDamage(PlayerState& state, std::int32_t damage, TickPoint now) {
    if (damage <= 0) return 0;
    std::int32_t const shield_absorbed = std::min(state.shield, damage);
    state.shield -= shield_absorbed;
    std::int32_t const overflow = damage - shield_absorbed;
    std::int32_t const armor_before = state.armor;
    state.armor = std::max(0, state.armor - overflow);
    state.last_damage = now;
    return shield_absorbed + (armor_before - state.armor);
}

void resolveAgentCollisions(std::vector<PlayerState>* agents) {
    std::size_t const n = agents->size();
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            PlayerState& a = (*agents)[i];
            PlayerState& b = (*agents)[j];
            Capsule const volume_a = collisionVolumeForSuitType(a.suit_type);
            Capsule const volume_b = collisionVolumeForSuitType(b.suit_type);
            // position is at the feet; the capsule center is half a body up.
            Vec3<Length> const center_a =
                toLengthVec(a.position) +
                Vec3<Length>{0.0 * mm, 0.0 * mm, volume_a.heightMm() * 0.5};
            Vec3<Length> const center_b =
                toLengthVec(b.position) +
                Vec3<Length>{0.0 * mm, 0.0 * mm, volume_b.heightMm() * 0.5};
            Vec3<Length> bottom_a{};
            Vec3<Length> top_a{};
            Vec3<Length> bottom_b{};
            Vec3<Length> top_b{};
            capsuleAxisEndpoints(center_a, volume_a, bottom_a, top_a);
            capsuleAxisEndpoints(center_b, volume_b, bottom_b, top_b);

            Vec3<double> normal{};
            Length penetration{};
            if (!capsuleCapsuleOverlap(bottom_a, top_a, volume_a.radiusMm(), bottom_b, top_b,
                                       volume_b.radiusMm(), &normal, &penetration)) {
                continue;
            }

            // Split the push-apart by inverse mass (lighter body yields more),
            // so neither stays embedded and a heavy suit shoves a light one
            // rather than the reverse. normal points from b toward a.
            KilogramF64 const mass_a = massForSuitType(a.suit_type);
            KilogramF64 const mass_b = massForSuitType(b.suit_type);
            double const inv_a = 1.0 / mass_a.numerical_value_in(kg);
            double const inv_b = 1.0 / mass_b.numerical_value_in(kg);
            double const frac_a = inv_a / (inv_a + inv_b);
            a.position =
                toExactLengthPoint(toLengthVec(a.position) + normal * penetration * frac_a);
            b.position =
                toExactLengthPoint(toLengthVec(b.position) - normal * penetration * (1.0 - frac_a));

            // Exchange the normal-direction velocities (near-inelastic, same
            // low bounce fraction as terrain contacts -- agents shouldn't
            // ping off each other springily).
            Vec3<Speed> velocity_a{a.velocity};
            Vec3<Speed> velocity_b{b.velocity};
            resolveBodyCollision(&velocity_a, mass_a, &velocity_b, mass_b, normal,
                                 k_impact_bounce_fraction);
            a.velocity = toExactSpeedVec(velocity_a);
            b.velocity = toExactSpeedVec(velocity_b);
        }
    }
}

template <SuitEntityType Suit>
PlayerState step(PlayerState const& prev, PlayerInputState const& input, GameMap const& map,
                 Suit const& suit, MovementConstraint const& constraint) {
    // Unwrapped once here, used throughout: velocity/position/energy
    // aren't quantity-typed yet, so the rest of this function stays in
    // plain double space.
    double const dt_seconds = k_physics_tick.numerical_value_in(s);
    GroundSample const ground0 = sampleGround(map, prev.position.x, prev.position.y);
    Vec3<double> normal0{ground0.normal_x, ground0.normal_y, ground0.normal_z};

    bool const jetting = input.jet_modifier_held && prev.energy > 0;
    bool grounded = static_cast<double>(prev.position.z.numerical_value_in(mm)) <=
                    ground0.height_mm.numerical_value_in(mm) + k_ground_epsilon_mm;

    Vec3<Speed> const prev_v{prev.velocity};

    // Capsule geometry, reused by the structure support classification and the
    // push-out sweep below. position is at the feet; the axis centre is half a
    // body up.
    Capsule const volume = suit.collisionVolume();
    Length const cap_radius = volume.radiusMm();
    Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};

    // Phase 2 skiable support: a structure face under/behind the capsule (a roof
    // to stand on, a pipe wall to carve) can be the stand/ski surface, not just a
    // push-out obstacle. When it wins the nearest-below competition against
    // terrain -- the higher support surface bears the body; a structure breaks
    // ties -- it drives this tick's ground mode (normal, gravity-cancel, walk/ski
    // accel) in place of ground0. No structures => terrain path byte-unchanged.
    bool structure_support_active = false;
    if (!map.structures.empty()) {
        Vec3<Length> bottom0{};
        Vec3<Length> top0{};
        capsuleAxisEndpoints(toLengthVec(prev.position) + center_offset, volume, bottom0, top0);
        StructureSupport const support = classifyStructureSupport(
            map.structures, bottom0, top0, cap_radius, prev_v, input.ski_key_held,
            prev.structure_supported, prev.attach_normal);
        if (support.supported &&
            (!grounded || support.height_mm >= ground0.height_mm.numerical_value_in(mm))) {
            normal0 = support.normal;
            grounded = true;
            structure_support_active = true;
        }
    }
    // A steep structure face (a wall/pipe, not a walkable terrain slope or roof)
    // is where the wall-run rules apply: gravity along the face is filtered onto
    // the held ski line and a drag bleeds the grind. normal0 is the structure's
    // only when structure_support_active, so terrain slopes never trip this.
    bool const steep_structure_support = structure_support_active && normal0.z < k_walk_support_cos;

    // Shared direction-key resolution: left/right + up/down (jump/ski
    // keys, while jetting or dashing) -- used for thrust vectoring,
    // walking/skiing, jump's directional boost, and picking the dash
    // direction.
    double dir_x = 0.0;
    if (input.move_left && !input.move_right) dir_x = -1.0;
    if (input.move_right && !input.move_left) dir_x = 1.0;
    double dir_z = 0.0;
    if (input.jump_key_held && !input.ski_key_held) dir_z = 1.0;
    if (input.ski_key_held && !input.jump_key_held) dir_z = -1.0;

    // The horizontal accel direction ("walk direction") depends on the session
    // movement constraint (see MovementConstraint).
    //
    //  * CLAMPED: "left/right" runs along slice.direction (not always world x),
    //    so the playable slice can be reoriented; move_forward/move_back and
    //    view_yaw are ignored -- the heading IS the slice direction.
    //
    //  * UNCLAMPED (free heading): the horizontal heading comes from the input's
    //    quantized view_yaw. Forward/back (W/S) accelerate along (cos h, sin h);
    //    strafe (A/D) is that heading rotated to ego's left/right. view_pitch is
    //    NOT consumed -- pitch is aim/camera only, it never tilts thrust (jets
    //    are the vertical channel). Momentum is left world-space: only this
    //    accel direction follows the heading, the velocity is never rotated.
    // `slice_dir` (clamped only) is also reused by the directional ski branch.
    Vec3<double> slice_dir{};
    Vec3<double> walk_direction{};
    if (constraint.clamped()) {
        Slice const& slice = constraint.slice();
        // slice.direction is the render-layer's legacy Vec3d direction; lift it
        // into a typed dimensionless Vec3<double> for the typed accel math.
        slice_dir = Vec3<double>{slice.direction.x, slice.direction.y, slice.direction.z};
        walk_direction = slice_dir * dir_x;
    } else {
        double dir_f = 0.0;
        if (input.move_forward && !input.move_back) dir_f = 1.0;
        if (input.move_back && !input.move_forward) dir_f = -1.0;
        double const heading = yawFromQuantum(input.view_yaw);
        double const cos_h = std::cos(heading);
        double const sin_h = std::sin(heading);
        Vec3<double> const forward_dir{cos_h, sin_h, 0.0};  // (cos h, sin h)
        Vec3<double> const right_dir{sin_h, -cos_h, 0.0};   // heading rotated -90deg = ego's right
        // dir_x is +1 for move_right, -1 for move_left, so right_dir*dir_x sends
        // move_left to ego's left; dir_f is +1/-1 for forward/back.
        walk_direction = forward_dir * dir_f + right_dir * dir_x;
    }

    // Dash: hold a direction and double-tap jet within the window for an
    // instant impulse in that direction -- dashing with the jets, since
    // it spends jet energy anyway. Rising-edge + last-press-timestamp
    // tracking lives in PlayerState so step() stays a pure function of
    // (prev, input, map).
    bool const jet_rising = input.jet_modifier_held && !prev.prev_jet_held;
    std::optional<TickPoint> new_last_jet_press = prev.last_jet_press;
    bool dash_double_tap = false;
    if (jet_rising) {
        if (prev.last_jet_press &&
            prev.timestamp - *prev.last_jet_press <= input.dash_double_tap_window) {
            dash_double_tap = true;
        }
        new_last_jet_press = prev.timestamp;
    }
    bool const dash_triggered =
        dash_double_tap && (dir_x != 0.0 || dir_z != 0.0) && prev.energy >= suit.dashEnergyCost();

    Vec3<Acceleration> const gravity_accel{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), -k_gravity};
    // While actually resting on the ground (not jetting -- thrust is
    // doing its own thing there, even if technically within ground
    // epsilon), the ground's reaction force exactly cancels gravity's
    // into-the-surface component, the same way a ball resting on a slope
    // doesn't accelerate down through it -- only the tangential
    // component continues to accelerate the player. This is what makes
    // uphill harder and downhill easier than flat ground (where it's
    // exactly zero: gravity is entirely normal there), without relying
    // on the ground-impact resolution further down (which still exists,
    // but now only matters for *actual* impacts, e.g. landing a jump
    // with real inward velocity to dissipate, not every resting tick).
    bool const resting_on_ground = grounded && !jetting;
    Vec3<Acceleration> const gravity_accel_for_mode =
        resting_on_ground ? gravity_accel - normal0 * dot(gravity_accel, normal0) : gravity_accel;
    Vec3<Acceleration> thrust_accel{};
    Vec3<Acceleration> movement_accel{};
    bool jump_rising_edge = false;

    Vec3<Acceleration> accel = gravity_accel_for_mode;

    // Central mode dispatch: pick exactly one of jetting/ski/ground/
    // airborne, then delegate that mode's acceleration to its own
    // contained, independently-tested function (movement.hpp). Jump and
    // dash are layered on afterward, as impulses additive to whichever
    // mode produced the base velocity -- see step()'s own doc comment.
    bool effective_skiing = false;
    // Unclamped carve: set when skiing with a movement key held, so the
    // speed-preserving steering term is applied after integration below.
    bool steering_ski = false;
    Vec3<double> steer_axis{};
    if (jetting) {
        if (dir_x == 0.0 && dir_z == 0.0) {
            // Only-jet, no direction held: cancel gravity exactly (hover).
            thrust_accel =
                Vec3<Acceleration>{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), k_gravity};
            accel = accel + thrust_accel;
        } else if (structure_support_active) {
            // Attached + jetting: thrust and "down" are re-expressed in the
            // face's frame, not world space. Forward is walk_direction projected
            // onto the tangent plane (the same projection as the non-jetting
            // wall-ride's axis_on_face); the ski key (dir_z < 0) becomes "into
            // the face" (-normal0) and the jump key (dir_z > 0) "off the face"
            // (+normal0), each replacing world -z/+z -- this is the user's
            // "rotating down" onto the surface. Straight forward+ski on a flat
            // wall falls out to the 1/sqrt(2) forward / 1/sqrt(2) into-face
            // split (unit tangent + unit normal, normalized). Gravity is fully
            // cancelled here, not just its off-line part: the thrust now governs
            // the into/off-face channel directly and the push-out holds the
            // normal constraint, so any residual gravity would only fight the
            // thrust and drift the body off or through the face.
            Vec3<double> const tangent = walk_direction - normal0 * dot(walk_direction, normal0);
            Vec3<double> const forward =
                dot(tangent, tangent) > 1e-9 ? normalized(tangent) : Vec3<double>{};
            Vec3<double> const surface_dir = normalized(forward + normal0 * dir_z);
            thrust_accel = surface_dir * suit.thrustAccel();
            accel = thrust_accel;
        } else {
            // Thrust vectoring: direction keys (left/right + up/down,
            // while jetting) set the thrust direction directly.
            Vec3<double> const dir =
                normalized(Vec3<double>{walk_direction.x, walk_direction.y, dir_z});
            thrust_accel = dir * suit.thrustAccel();
            accel = accel + thrust_accel;
        }
    } else if (grounded) {
        jump_rising_edge = input.jump_key_held && !prev.prev_jump_held;

        // The skiMinSpeed() gate exists only to stop a
        // leg-drive exploit: holding ski+direction from a dead stop
        // would otherwise get near-zero friction *and* full drive at
        // once, trivializing the "build up momentum first" point of
        // skiing. With no direction held, there's no drive to exploit,
        // so omnidirectional skiing (sliding down/up a slope on gravity
        // alone, e.g. through a half-pipe) always gets near-zero
        // friction, at any speed -- otherwise it'd fight full ground
        // friction the entire time below the threshold, which is way
        // more dissipative than skiing is supposed to be and starves it
        // of the speed gravity should be giving it.
        Vec3<Speed> const v_tangential = prev_v - normal0 * dot(prev_v, normal0);
        Speed const tangential_speed = magnitude(v_tangential);
        bool const walking = dot(walk_direction, walk_direction) > 1e-9;
        // A steep structure face the body has already attached to (unclamped
        // only): the fresh grab enforced the min-speed + angle gate at attach
        // time (classifyStructureSupport), so from here it stays a ride --
        // steering surface-relative even slowly and with no direction key --
        // until the ski key is released or speed bleeds past the detach band.
        // Terrain keeps its leg-drive speed gate; only a held structure face
        // bypasses it.
        bool const attached_face = steep_structure_support && !constraint.clamped();
        effective_skiing = input.ski_key_held &&
                           (!walking || tangential_speed >= suit.skiMinSpeed() || attached_face);

        if (effective_skiing) {
            // Clamped (the 2D test view) skis along the fixed slice. Attached to
            // a structure face: surface-relative steering. Otherwise unclamped --
            // steering (any movement key) skis directionally along the held
            // heading axis, with no key held it free-slides wherever the slope's
            // tangent carries it (movement.hpp).
            if (constraint.clamped()) {
                movement_accel = skiDirectionalAccel(suit, prev_v, normal0, slice_dir);
            } else if (attached_face) {
                // Surface-relative wall ride. Build the face's tangent frame from
                // its outward normal: `forward` is the view heading dropped onto
                // the face, up/down-the-face is world +z on the face. A left/right
                // key rotates `forward` k_wall_steer off the tangent toward up
                // (left) / down (right) the face to pick the ski line; with no
                // left/right key the line IS `forward`. skiDirectionalAccel gives
                // the near-frictionless ride along it, the gravity filter below
                // supplies the along-line accel/decel.
                double const heading = yawFromQuantum(input.view_yaw);
                Vec3<double> const heading_dir{std::cos(heading), std::sin(heading), 0.0};
                Vec3<double> const forward = faceForwardDir(heading_dir, v_tangential, normal0);
                Vec3<double> line = forward;
                if (dir_x != 0.0) {
                    // In-plane vector perpendicular to forward, oriented up the
                    // face; rotate forward toward it (left) or away (right).
                    Vec3<double> up_perp = cross(normal0, forward);
                    if (dot(up_perp, faceUpDir(normal0)) < 0.0) up_perp = -up_perp;
                    double const toward_up = dir_x < 0.0 ? 1.0 : -1.0;  // left up, right down
                    line = normalized(forward * k_wall_steer_cos +
                                      up_perp * (toward_up * k_wall_steer_sin));
                }
                steer_axis = line;
                steering_ski = true;
                movement_accel = skiDirectionalAccel(suit, prev_v, normal0, line);
            } else if (walking) {
                steer_axis = normalized(walk_direction);
                steering_ski = true;
                movement_accel = skiDirectionalAccel(suit, prev_v, normal0, steer_axis);
            } else {
                movement_accel = skiOmnidirectionalAccel(suit, prev_v, normal0);
            }
            if (attached_face) {
                // Along-face gravity drives the ride. With a left/right line keep
                // ONLY its along-line part -- a down-angled line accelerates, an
                // up-angled one decelerates ("up and down have accel/decel by
                // gravity"). With no left/right key cancel the WHOLE along-face
                // component for a steady, gravity-cancelled glide straight ahead.
                // The speed-preserving carve rescale below never undoes this: it
                // compares speed only across the steer term, after gravity is
                // already integrated.
                Vec3<Acceleration> off_line = gravity_accel_for_mode;
                if (dir_x != 0.0) {
                    off_line = gravity_accel_for_mode -
                               steer_axis * dot(gravity_accel_for_mode, steer_axis);
                }
                movement_accel = movement_accel - off_line;
            }
        } else {
            movement_accel =
                groundModeAccel(suit, prev_v, normal0, walk_direction, input.ski_key_held);
        }
        // Leg drive is independent of which friction mode is active above, so
        // crossing the ski-engage threshold doesn't yank it away as a hard cliff
        // (see walkDriveAccel) -- but a steep structure grind has no ground to
        // push off, so drive is suppressed there and the ride only ever bleeds.
        if (!steep_structure_support) {
            movement_accel = movement_accel + walkDriveAccel(suit, prev_v, normal0, walk_direction);
        }
        accel = accel + movement_accel;
    }

    // Aerodynamic drag always applies (even grounded), independent of
    // ground friction: quadratic in speed, suit-dependent coefficient.
    Vec3<Acceleration> const air_drag_accel = airDragAccel(suit, prev_v);
    accel = accel + air_drag_accel;

    // Euler integration, now dimensionally checked: Speed + Acceleration *
    // Duration is a Speed (the compiler rejects any unit slip here).
    Vec3<Speed> new_v = prev_v + accel * k_physics_tick;

    // Carve steering: rotate the ski line toward the held axis without adding
    // speed. Perpendicular to velocity by construction (skiSteerAccel), so the
    // rescale below only trims the second-order speed residue -- it never
    // slows a carve, only prevents it from gaining speed across the tick.
    if (steering_ski) {
        Vec3<Acceleration> const steer_accel = skiSteerAccel(suit, prev_v, normal0, steer_axis);
        Speed const speed_before = magnitude(new_v);
        new_v = new_v + steer_accel * k_physics_tick;
        Speed const speed_after = magnitude(new_v);
        if (speed_after > speed_before && speed_after > k_zero_velocity_threshold) {
            new_v = new_v * (speed_before / speed_after).numerical_value_in(mp_units::one);
        }
    }

    if (jump_rising_edge) {
        new_v = new_v + jumpImpulse(suit, normal0, walk_direction);
    }
    if (dash_triggered) {
        Vec3<double> const world_dir =
            normalized(Vec3<double>{walk_direction.x, walk_direction.y, dir_z});
        Vec3<double> const dash_dir =
            grounded ? normalized(world_dir - normal0 * dot(world_dir, normal0)) : world_dir;
        new_v = new_v + dash_dir * suit.dashImpulse();
    }

    Vec3<Length> new_pos = toLengthVec(prev.position) + new_v * k_physics_tick;

    // Map edges are solid walls: clamp position and resolve the impact,
    // but never let it touch vertical (falling) motion -- see
    // resolveWallImpact.
    Length const half_width = map.width_m * 1000.0 / 2.0 * mm;
    Length const half_depth = map.depth_m * 1000.0 / 2.0 * mm;
    if (new_pos.x < -half_width) {
        new_pos.x = -half_width;
        new_v = resolveWallImpact(new_v, Vec3<double>{1.0, 0.0, 0.0});
    } else if (new_pos.x > half_width) {
        new_pos.x = half_width;
        new_v = resolveWallImpact(new_v, Vec3<double>{-1.0, 0.0, 0.0});
    }
    if (new_pos.y < -half_depth) {
        new_pos.y = -half_depth;
        new_v = resolveWallImpact(new_v, Vec3<double>{0.0, 1.0, 0.0});
    } else if (new_pos.y > half_depth) {
        new_pos.y = half_depth;
        new_v = resolveWallImpact(new_v, Vec3<double>{0.0, -1.0, 0.0});
    }

    // Solid structures (boxes/wedges/pipes the heightfield can't express) are
    // push-out obstacles this phase: sweep the capsule from its pre-step feet
    // to new_pos, stop at the first structure it touches, and resolve out of
    // each contacted face (map order, deterministic). Swept, not a single
    // end-of-tick overlap, so a ski-speed body can't tunnel a thin wall. No
    // structures => the sweep never runs and terrain behavior is unchanged.
    if (!map.structures.empty()) {
        Vec3<Length> const start_feet = toLengthVec(prev.position);
        Vec3<Length> bottom_start{};
        Vec3<Length> top_start{};
        Vec3<Length> bottom_end{};
        Vec3<Length> top_end{};
        capsuleAxisEndpoints(start_feet + center_offset, volume, bottom_start, top_start);
        capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_end, top_end);

        // A contacted face only decelerates motion heading INTO it (both
        // helpers no-op when the velocity is along or away from the normal), so
        // a resting body keeps whatever jet/slide/blast velocity carries it off.
        auto const resolve_against_face = [&](Vec3<double> const& n) {
            if (std::abs(n.z) < k_structure_wall_max_normal_z) {
                new_v = resolveWallImpact(new_v, n);
            } else {
                new_v = resolveImpactVelocity(new_v, n);
            }
        };

        double hit_t = 0.0;
        std::vector<SurfaceContact> const contacts = sweptStructureContacts(
            map.structures, bottom_start, top_start, bottom_end, top_end, cap_radius, &hit_t);
        if (!contacts.empty() && hit_t > 0.0) {
            // Genuine mid-sweep hit: the body was clear at tick start and ran
            // into a face. Stop at first contact (no tunnelling), push out of
            // each contacted face, and cancel the into-face velocity.
            new_pos = start_feet + (new_pos - start_feet) * hit_t;
            for (SurfaceContact const& c : contacts) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        } else if (!contacts.empty()) {
            // Already overlapping at tick start (resting on a top, wedged on an
            // edge): snapping back to the start pose would trap the body every
            // tick. Let the tick's motion proceed, then de-penetrate at the END
            // pose and cancel only into-face velocity -- jets, explosions, and
            // tangential motion all carry it off. One-tick approximation: a face
            // first entered later this same tick is caught on the next.
            Vec3<Length> bottom_now{};
            Vec3<Length> top_now{};
            capsuleAxisEndpoints(new_pos + center_offset, volume, bottom_now, top_now);
            for (SurfaceContact const& c :
                 queryStructureContacts(map.structures, bottom_now, top_now, cap_radius)) {
                new_pos = new_pos + c.normal * c.penetration;
                resolve_against_face(c.normal);
            }
        }
    }

    // sampleGround now takes/returns typed lengths (map_data interface); the
    // m<->mm file-format seam lives inside it, so positions and the sampled
    // height flow through here without an unwrap.
    GroundSample const ground1 = sampleGround(map, new_pos.x, new_pos.y);
    if (new_pos.z < ground1.height_mm) {
        new_pos.z = ground1.height_mm;
        Vec3<double> const normal1{ground1.normal_x, ground1.normal_y, ground1.normal_z};
        new_v = resolveImpactVelocity(new_v, normal1);
    }

    // The wall/ground impact resolution above operates on the real 3D
    // normal, which generally isn't aligned with the slice -- so it (and
    // the slope/gravity interaction further up) can nudge the player
    // slightly off the line. Project back onto it once, here, rather
    // than after every individual step: the drift from a single tick is
    // far too small (sub-mm) to matter for sampling a terrain that only
    // varies over meters, so it's not worth re-sampling ground1 against
    // a "corrected" position just for this tick. Skipped entirely when
    // unclamped -- free heading has no line to hold the player to.
    if (constraint.clamped()) projectOntoSlice(constraint.slice(), &new_pos, &new_v);

    // Hard-zero near-stationary velocity so floating-point residue can't
    // linger indefinitely.
    if (dot(new_v, new_v) < k_zero_velocity_threshold * k_zero_velocity_threshold) {
        new_v = Vec3<Speed>{};
    }

    // End-of-tick support: classify against the settled pose so out.grounded and
    // the attachment latch reflect where the body ended up (and feed next tick's
    // hysteresis). Terrain-only => structure_supported stays false and
    // out.grounded is the pure terrain check, byte-unchanged.
    bool structure_supported_out = false;
    Vec3<double> attach_normal_out{};
    if (!map.structures.empty()) {
        Vec3<Length> bottom1{};
        Vec3<Length> top1{};
        capsuleAxisEndpoints(new_pos + center_offset, volume, bottom1, top1);
        StructureSupport const support1 = classifyStructureSupport(
            map.structures, bottom1, top1, cap_radius, new_v, input.ski_key_held,
            prev.structure_supported, prev.attach_normal);
        structure_supported_out = support1.supported;
        if (support1.supported) attach_normal_out = toStoredNormal(support1.normal);
    }

    std::int32_t new_energy = prev.energy;
    if (dash_triggered) new_energy -= suit.dashEnergyCost();
    if (jetting) {
        new_energy -= static_cast<std::int32_t>(suit.energyDrainPerSecond() * dt_seconds);
    } else {
        new_energy += static_cast<std::int32_t>(suit.energyRegenPerSecond() * dt_seconds);
    }
    new_energy = std::clamp(new_energy, 0, suit.energyMax());

    // Shield regen: gated by a hard no-damage window, then an exponential
    // hp/s rate -- see shieldRegenRateHpPerSecond's comment. Clamp in
    // `double` before narrowing to int32_t: the rate genuinely reaches
    // astronomically large values a few seconds into the curve, which
    // would be UB to truncate directly.
    // No recorded damage yet means "infinitely long ago", i.e. the gate
    // is open; otherwise gate on the elapsed time since the last hit.
    double new_shield_hp = static_cast<double>(prev.shield);
    NanosecondI64 const time_since_damage =
        prev.last_damage ? prev.timestamp - *prev.last_damage : k_shield_regen_delay;
    if (time_since_damage >= k_shield_regen_delay) {
        // value_cast to a double rep before asking for seconds: a direct
        // ns->s read on the int64 rep would be a lossy (truncating) unit
        // conversion mp-units rejects at compile time.
        double const seconds_since_gate_opened =
            mp_units::value_cast<double>(time_since_damage - k_shield_regen_delay)
                .numerical_value_in(s);
        new_shield_hp += shieldRegenRateHpPerSecond(seconds_since_gate_opened) * dt_seconds;
    }
    new_shield_hp = std::clamp(new_shield_hp, 0.0, static_cast<double>(k_shield_max_hitpoints));
    std::int32_t const new_shield = static_cast<std::int32_t>(new_shield_hp);

    // Weapon switching: instant, validated against the equipped suit's
    // slots (see weapon.hpp's weaponAvailableForSuit) -- there's no
    // "next respawn" commit point the way suit changes have, since
    // swapping weapons mid-air is fine.
    WeaponType new_current_weapon = prev.current_weapon;
    if (input.desired_weapon != prev.current_weapon &&
        weaponAvailableForSuit<Suit>(input.desired_weapon)) {
        new_current_weapon = input.desired_weapon;
    }

    // Passive reload: every weapon's cooldown decays this tick -- the
    // equipped one at full speed, every other at half speed -- regardless
    // of whether anything fires. Tick-driven (dt_seconds, not
    // wall-clock), so recovery is identical at any render frame rate;
    // harmless to keep decaying a slot the current suit can't even reach.
    std::array<NanosecondI64, k_weapon_type_count> new_cooldowns = prev.weapon_cooldown_remaining;
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        double const reload_rate = static_cast<WeaponType>(i) == new_current_weapon ? 1.0 : 0.5;
        NanosecondI64 const recovered =
            static_cast<std::int64_t>(dt_seconds * 1e9 * reload_rate) * ns;
        new_cooldowns[i] = std::max<NanosecondI64>(0 * ns, new_cooldowns[i] - recovered);
    }

    // Fire decision: the chaingun is full-auto (fires every tick
    // fire_held is true, cooldown permitting); every other weapon is
    // semi-auto and only fires on fire_held's rising edge (mirroring the
    // jump/jet rising-edge pattern above) -- holding the mouse down on a
    // single-shot weapon doesn't auto-repeat. Resets that weapon's own
    // cooldown entry immediately so the next tick's decay starts from a
    // full cooldown, not zero.
    bool const fire_rising_edge = input.fire_held && !prev.prev_fire_held;
    bool const is_automatic_weapon = new_current_weapon == WeaponType::k_chaingun;
    std::size_t const firing_weapon_index = static_cast<std::size_t>(new_current_weapon);
    bool const fire_requested = (is_automatic_weapon ? input.fire_held : fire_rising_edge) &&
                                new_cooldowns[firing_weapon_index] <= 0 * ns;
    if (fire_requested) {
        new_cooldowns[firing_weapon_index] =
            firingPropertiesForWeapon(new_current_weapon).fire_cooldown;
    }

    PlayerState out;
    out.timestamp = prev.timestamp + static_cast<std::int64_t>(dt_seconds * 1e9) * ns;
    // Identity/bookkeeping the physics never touches but that must survive
    // every tick -- step() rebuilds `out` from scratch, so anything not copied
    // here silently resets (see PlayerState).
    out.agent_id = prev.agent_id;
    out.projectiles_spawned = prev.projectiles_spawned;
    out.position = toExactLengthPoint(new_pos);
    // The other end of this tick's swept capsule path (where the agent was
    // before this step), so resolveProjectileCollisions can sweep it.
    out.prev_position = prev.position;
    out.velocity = toExactSpeedVec(new_v);
    out.energy = new_energy;
    out.armor = prev.armor;  // step() never deals damage itself -- see applyDamage
                             // (resolveProjectileCollisions/applyExplosionForce own that)
    out.shield = new_shield;
    out.last_damage = prev.last_damage;  // only applyDamage() ever moves this forward
    out.suit_type = Suit::suitType();
    out.grounded = new_pos.z.numerical_value_in(mm) <=
                       ground1.height_mm.numerical_value_in(mm) + k_ground_epsilon_mm ||
                   structure_supported_out;
    out.structure_supported = structure_supported_out;
    out.attach_normal = attach_normal_out;
    out.jetting = jetting;
    out.skiing = effective_skiing;
    out.prev_jump_held = input.jump_key_held;
    out.prev_jet_held = input.jet_modifier_held;
    out.last_jet_press = new_last_jet_press;
    out.current_weapon = new_current_weapon;
    out.weapon_cooldown_remaining = new_cooldowns;
    out.prev_fire_held = input.fire_held;
    out.fire_requested_this_tick = fire_requested;
    out.fired_weapon = new_current_weapon;
    out.debug.gravity_accel = toVec3d(gravity_accel_for_mode);
    out.debug.movement_accel = toVec3d(movement_accel);
    out.debug.air_drag_accel = toVec3d(air_drag_accel);
    out.debug.thrust_accel = toVec3d(thrust_accel);
    out.debug.net_accel = toVec3d(accel);
    out.debug.ground_normal = toVec3d(normal0);
    out.debug.ground_height_mm = ground1.height_mm.numerical_value_in(mm);
    return out;
}

template PlayerState step<LightSuit>(PlayerState const&, PlayerInputState const&, GameMap const&,
                                     LightSuit const&, MovementConstraint const&);
template PlayerState step<MediumSuit>(PlayerState const&, PlayerInputState const&, GameMap const&,
                                      MediumSuit const&, MovementConstraint const&);
template PlayerState step<HeavySuit>(PlayerState const&, PlayerInputState const&, GameMap const&,
                                     HeavySuit const&, MovementConstraint const&);

}  // namespace fpsz
