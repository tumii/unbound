#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// The mesh-mode pack shell of a suit at rest in the body frame `(right, forward, up)`, mm, origin
// at the feet: a spine on the back, cowls over the chest mains, a boss under each exposed arm
// socket (together the pack body, a flame obstacle of `buildThrusterClearance`,
// animation/thruster_firing.hpp), and the brackets that carry the shoulder orbs (never obstacles).
// Every solid rides the chest bone. Pure; presentation only.
//
// Notation of the solids below, for a suit `s`: `P = suitGeometry(s).body_proportions`, `L =
// bodyLandmarks(P)`, `pods = suitThrusters(s)`; orb `i` has centre `c_i` (mm), ball radius `R_i`
// (mm) and side sign `σ_i` (+1 right, -1 left). Chest orbs are the orbs with `thrusterBone ==
// Bone::k_chest`; chest mains the chest orbs of role `k_main_lower`, `k_main_upper`,
// `k_main_lower_outer` or `k_main_rear`. The allowed jets of orb `i` are the `k <
// k_jet_direction_count` whose bit is clear in `thrusterForbiddenMask(s, role_i)`, with direction
// `d_ik = normalized(σ_i out, forward, up)` of `k_jet_directions[k]` (`thrusterJetDirection(k,
// side_i)`). Ray `(i, k)` is the half line from `o_ik = c_i + d_ik k_pod_outlet_depth_share R_i`
// along `d_ik`. `smin_k(a, b) = min(a, b) - max(k - |a - b|, 0)^2 / (4 k)`, folded left to right
// over more terms. `rbox(lo, hi, ρ)` is the exact signed distance to the axis-aligned box `[lo,
// hi]` with its edges rounded by `ρ` (the box shrunk by `ρ`, then grown by `ρ`); `capsule(a, b,
// r)` the distance to segment `ab` minus `r`.
namespace unbound {

/// \brief The pack spine of `suit`: `integratedPackPart(suit)` with its bottom face moved to `u_b =
///   min over the chest mains of c_i.up` (`L.backpack_bottom` without a chest main): with `Δ =
///   L.backpack_bottom - u_b` (negative when the pack reaches below its mains), plus 1 when odd,
///   `a.up -= Δ / 2` and `half_extents.up += Δ / 2`; every other field equal to
///   `integratedPackPart(suit)`'s. So its top face, depth, rear face (`L.backpack_rear`), front
///   face, top half width (`half_extents.right`) and bottom half width (`taper_bottom_half_right`)
///   are the integrated pack's, and its bottom face lies at or below every chest main's centre,
///   less than 2 mm below the lowest: lowered where the mains hang below the pack (light, heavy),
///   raised where the pack reaches below them (medium: a spine ending at the lowest main leaves the
///   swinging thighs room). Pure.
/// \pre `suit` valid.
[[nodiscard]] BodyPart packSpinePart(suit::SuitType suit);

/// \brief The bracket that carries shoulder orb `pod`: a level arm from `orb` (the orb centre) to
///   `elbow`, a drop from `elbow` to `knee` in the vertical plane `right = elbow.right` that comes
///   down and forward to the foot's depth (none when `knee == elbow`), then a post from `knee` to
///   `foot`, all tubes of radius `radius_mm` (body frame, mm, `(right, forward, up)`). `web`: the
///   triangle `(orb, elbow, knee)` when `knee != elbow`, else `(orb, elbow, foot)`; the wing's
///   gusset (animation/pack_wings.hpp).
struct PackBracket {
    std::size_t pod = 0;
    std::array<double, 3> orb{};
    std::array<double, 3> elbow{};
    std::array<double, 3> knee{};
    std::array<double, 3> foot{};
    double radius_mm = 0.0;
    std::array<std::array<double, 3>, 3> web{};
};

/// \brief The half thickness (mm) of a wing's web, the slab about `PackBracket::web`
///   (engineering: a 16 mm web, thinner than the tubes so the wing reads as a gusseted bracket,
///   and wider than two and a half pack mesh cells so surface nets resolve it without holes).
inline constexpr double k_wing_web_half_mm = 8.0;

/// \brief One bracket per `k_shoulder` orb of `suitThrusters(suit)`, in that order. With `c` the
///   orb centre, `σ` the sign of `c.right`, `R` its radius, `r_s = k_thruster_stalk_radius_share *
///   R`: `pod` the orb's index, `orb = c`, `radius_mm = r_s`, `elbow = (σ x_e, c.forward, c.up)`
///   with `x_e = max(|c.right| - (R + r_s + k_pack_clear_mm), x_arm)`, where `x_arm` is the
///   largest `|root.right| + a + r_s + k_pack_clear_mm` over the `armSockets(suit)` entries with
///   `σ root.right > 0` (`a` that arm's segment radius in mm: `suitGeometry(suit).arm.
///   segment_radius` for the first entry, `carriers.large_arm.segment_radius` for the second), 0
///   when there is none; `foot = (σ (P.backpack_top_half_right - r_s), L.backpack_rear + 2 r_s,
///   L.backpack_top - r_s)`; `knee = elbow` where no arm root lies on that side, else `knee = (σ
///   x_e, foot.forward, min(c.up, u_arm))` with `u_arm` the smallest `root.up - (a + r_s +
///   k_pack_clear_mm)` over those roots. So the level arm leaves the orb straight inward at its
///   height (a forbidden direction of the `k_shoulder` field), the elbow stays `k_pack_clear_mm`
///   beyond the orb's silhouette where no arm root lies on that side (light, medium: `|c.right| -
///   |elbow.right| = R + r_s + k_pack_clear_mm`, a straight post to the foot) and `a + r_s +
///   k_pack_clear_mm` outboard of the arm root on that side where that is further out (heavy).
///   There the drop stays in the vertical plane `right = σ x_e`, outboard of every arm that lies
///   in the vertical plane through its root (the resting and hanging arms) by `k_pack_clear_mm`
///   beyond both radii, and comes forward to the foot's depth (in front of the stows that lie
///   behind the spine) below the root by `a + r_s + k_pack_clear_mm`, so the post from the knee
///   to the foot passes under that arm's level first segment. The foot lies inside
///   `packSpinePart(suit)`. `web` as `PackBracket`'s brief. Mirror pairs give mirrored brackets
///   (`right` negated, the rest equal), so mirrored webs. Pure.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-03 Light utility arm's ready path passes through its shoulder bracket
/// \todo ISSUE 26-10-20-05 Ready paths graze the shoulder brackets on medium and heavy
[[nodiscard]] std::vector<PackBracket> packBrackets(suit::SuitType suit);

/// \brief Signed value of the pack body of `suit` at body-frame point `(r, f, u)` (mm): negative
///   inside, positive outside, zero on the surface; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail Evaluated at `(|r|, f, u)` (so `value(r) == value(-r)` exactly), with `t =
///   k_pack_shell_mm`, `g = k_pack_orb_gap_mm`, `ρc_i = k_pod_outlet_radius_share R_i +
///   k_thruster_exhaust_margin + k_pack_carve_extra_mm` (the exhaust column one millimetre
///   wider), `p` the point: `max(smax_{2t}(U, X), -t)` (so never below `-t`), where `smax_k(a, b)
///   = -smin_k(-a, -b)` (every cut has a rounded rim, so no knife edge or fin thinner than a mesh
///   cell is left), `X = max(-2t, H, max over the cut rays of (ρc_i - dist(p, ray)))`, `H = max_i
///   (R_i + g - |p - c_i|)` over the chest orbs (the cavities). The cut rays are, for every chest
///   orb `i` (both sides), the rays `(i, k)` of its allowed jets, and, for every orb `i` of
///   `suitThrusters(suit)` (any bone), the ray from `c_i + e k_pod_outlet_depth_share R_i` along
///   `e` for every grid cell `c` with `thrusterCellOpen(suit, role_i, side_i, c)`
///   (animation/thruster_exhaust.hpp) whose representative `e =
///   thrusterClearanceCellRepresentative(c)` is not already a jet of `i`, along which the orb
///   clears the body (`!flameObstaclePart(suitBody(suit), c_i, R_i, e, k_thruster_flame_length)`)
///   and the body built from the jets alone does not (`exhaustClearsSolid` over `packShellBounds`).
///   `U` is the left fold `smin_t` of
///   - the spine with its lower front relieved: `smax_t(bodyPartOutsideMm(packSpinePart(suit), p),
///     -Q(p))`, `Q` the exact signed distance to the quarter space `{forward >= L.waist_back, up
///     <= P.abdomen_joint_up}` (below the abdomen joint the spine's front stays at the pack's
///     landmark front, behind the drawn back, so a thigh swinging back clears it; above it the
///     integrated front stays buried in the chest);
///   - the cowls, as one term: the plain `min` over the chest mains (both sides; omitted without
///     a cowl) of the cowl `rbox` (rounding `t / 2`; neighbouring cowls whose tops share the stow
///     floor join without a bulge above it) of right
///     `[σ min(|c.r| - (R + g + t), w_b - t), σ (|c.r| + (R + g + t))]` (ends in either order;
///     `w_b` the spine's bottom half width, `taper_bottom_half_right` or `half_extents.right`
///     when that is 0: the cowl reaches at least `t` into the spine, so no slit is left between
///     an outer orb's cowl and the spine), forward `[c.f + 2t, packSpinePart(suit).a.forward]`, up
///     `[c.u + 2t, min(c.u + R + g + t, suitGeometry(suit).stow_floor_up)]` (its rear and bottom
///     faces stand `2t` off the orb's centre planes, clear of the outlets); none when that up
///     interval is shorter than `t`;
///   - per `armSockets(suit)` entry whose cup bottom `root + (0, k_socket_sink_mm,
///     -k_socket_depth_share[0] j)` (`j` its joint radius) lies neither strictly inside the drawn
///     `k_yoke` of `suitBody(suit)` nor strictly inside `integratedPackPart(suit)` (the light's
///     and medium's single root; the heavy's roots get none), its boss `rbox` (rounding `t / 2`)
///     of right `[root.r - w, root.r + w]` (`w = k_socket_radius_share[2] j +
///     k_socket_radius_extra_mm[2] + t`), forward `[root.f + k_socket_sink_mm -
///     k_socket_radius_share[0] j - t, Y + t]` (`Y = P.yoke_forward - P.yoke_half.forward -
///     drawnInflation(k_yoke, P.inflation)`, the drawn yoke's back plane), up `[L.backpack_top - t,
///     root.up - k_socket_depth_share[1] j]` (sunk `t` into the spine's top), in socket order.
///
///   Consequences: every point at least `t` inside the drawn `k_backpack` part of `suitBody(suit)`,
///   at least `t` above the bottom face of `packSpinePart(suit)` and at least `R_i + g + 2t` from
///   every chest orb's centre is inside (an orb that sinks into
///   the drawn pack keeps its cavity there); every point closer than `R_i + g` to a chest orb's
///   centre is outside; on every cut ray (the outlet included) the value is at least `ρc_i`, so
///   the exhaust of orb `i` along every cut ray clears this body (`exhaustClearsPack`,
///   animation/thruster_firing.hpp); every cowl lies at or below
///   `suitGeometry(suit).stow_floor_up`; the cup
///   bottom of every socket lies inside the drawn `k_yoke`, `integratedPackPart(suit)` or this
///   body; no point outside `packShellBounds(suit)` is inside. Pure, deterministic.
/// \todo ISSUE 26-10-20-04 Heavy guns 18/21 ready path passes through the pack body
/// \todo ISSUE 26-10-20-07 Pack shell look: no C-lip, shading streaks, dark on dark
[[nodiscard]] double packBodyOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief Signed value of the union of `packBrackets(suit)` at body-frame point `(r, f, u)` (mm):
///   negative inside, positive outside; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail Evaluated at `(|r|, f, u)`. Per bracket `b` its tubes `T_b`: `smin_{b.radius_mm / 2}` of
///   `capsule(b.orb, b.elbow, b.radius_mm)` and `capsule(b.knee, b.foot, b.radius_mm)`, with
///   `capsule(b.elbow, b.knee, b.radius_mm)` folded in between when `b.knee != b.elbow`;
///   `max(T_b, max_{i,k} (ρf_i -
///   cyl(p, ray_ik)))` over every chest orb `i` (both sides) and its allowed jets `k`, with `ρf_i =
///   k_pod_outlet_radius_share R_i + k_pack_carve_extra_mm` (one millimetre wider than the drawn
///   flame's outlet) and `cyl(p, ray)` the distance from `p` to the ray's line where `p` lies at
///   or past the plane through the outlet `o_ik` normal to `d_ik`, `+infinity` behind it (the
///   flame cut starts flat at the outlet, so it does not hollow the level arm inside the orb's
///   own ball); the value is the minimum over the brackets (`+infinity` without brackets).
///   So no drawn flame along an allowed jet of a chest orb enters a bracket: on every such ray
///   the value is at least `ρf_i`. The elbow, the knee and the foot of every bracket are inside.
///   Pure, deterministic.
[[nodiscard]] double packBracketsOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The drawn pack shell at body-frame point `(r, f, u)` (mm): the pack body and the brackets
///   joined with a fillet, then cut by every allowed jet's flame. Negative inside; a bound, not an
///   exact distance. Pure, deterministic.
/// \pre `suit` valid.
/// \detail With `B = packBodyOutsideMm`, `K` the brackets before their flame cuts (the minimum over
///   `packBrackets(suit)` of their tubes `T_b`) and the flame cuts of
///   `packBracketsOutsideMm`: `max(smin_t(B, K), max_{i,k} (ρf_i - cyl(p, ray_ik)))`, `t =
///   k_pack_shell_mm` (a post entering the spine near its rounded corner leaves no sliver). So
///   `min(B, packBracketsOutsideMm) - t / 4 <= value <= min(B, packBracketsOutsideMm)`, equal
///   wherever `|B - K| >= t`; the value is `B` wherever the brackets are far (`K >= B + t`); on
///   every ray of an allowed jet of a chest orb it is at least `ρf_i` (no drawn flame enters the
///   shell; the heavy's straight-down shoulder flame runs through the drop's groove). No point
///   within `k_stow_gap - 1 mm` (Euclidean) of a stow solid of `armLayoutStows(suit)`
///   (animation/arm_layout.hpp) is inside.
[[nodiscard]] double packShellOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief Whether orb `pod` of `suitThrusters(suit)` is a chest main with a cowl in
///   `packBodyOutsideMm`: true iff it rides `Bone::k_chest` (`thrusterBone`), its role is
///   `k_main_lower`, `k_main_upper`, `k_main_lower_outer` or `k_main_rear` and its cowl's up
///   interval `[c.u + 2t, min(c.u + R + g + t, suitGeometry(suit).stow_floor_up)]` is at least `t`
///   long (`t = k_pack_shell_mm`, `g = k_pack_orb_gap_mm`, `c` and `R` the orb's centre and
///   radius). False for every other orb (`k_shoulder`, `k_waist`, the foot roles). Pure.
/// \pre `suit` valid; `pod < suitThrusters(suit).size()`.
[[nodiscard]] bool packHasCowl(suit::SuitType suit, std::size_t pod);

/// \brief An axis-aligned box in the body frame (mm): `low` <= `high` componentwise.
struct PackBounds {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief Bounds of the shell of `suit`: the box around the uncut ingredients (the spine's box,
///   every cowl and boss, each grown by `(n - 1) k_pack_shell_mm / 4` with `n` the number of
///   terms of the pack body's smooth fold `U`, which is how far that fold can reach past its
///   terms; every bracket's tubes with their radius, its `web` triangle grown by
///   `k_wing_web_half_mm` and its shoulder orb's cup ball of radius `R + k_pack_orb_gap_mm +
///   k_pack_shell_mm` about the orb's centre, each grown by `radius_mm / 2`, the reach of the
///   wing's at most four folds `smin_{radius_mm / 2}`), grown by `k_pack_shell_mm / 4` on every
///   side for the fillet between body and wings, made mirror symmetric (`low[0] == -high[0]`). No
///   point outside it is inside `packShellOutsideMm`, `packBodyOutsideMm`,
///   `packBracketsOutsideMm` or `packWingsOutsideMm` (animation/pack_wings.hpp). Pure.
/// \pre `suit` valid.
[[nodiscard]] PackBounds packShellBounds(suit::SuitType suit);

}  // namespace unbound
