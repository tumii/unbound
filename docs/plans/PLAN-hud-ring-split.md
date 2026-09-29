# PLAN-hud-ring-split: hurt ring outward, overcharge ring inward, a stronger bearing arc

Status: ready
High pair: no
Backlog source: docs/backlog/side-fixes.md:
> * overcharge ring and hurt ring shall not overlap, use current same radius times 110% as border, hurt radius radiates only out, overcharge only in. overcharge opacity 10% less than currently, directional part in hurt ring shall be more prominent than currently; you may increase the radius of that (i.e., it shall radiate out further than the rest of the hurt ring)

Developer decision 2026-09-29: the border is 110 % of the current ring's middle radius.
Concept sources: `csvs/unbound - hud.csv` (damage direction, overcharge indicators).
Owner of the plan: planner + developer.

Scheduling: independent (render HUD only); parallel with everything.

## Goal

Today the damage flash and the overcharge state share one annulus and one colour, so a hit during an overcharge cannot be read (ISSUES "HUD-overcharge-ring leftovers" (a)). After this plan they are two rings on either side of one border: the overcharge glow inside it, the hurt flash outside, with the bearing arc reaching further out.

## Scope

- In: `render/hurt_ring.hpp` geometry and alpha rules; the draw in `render/hud.cpp` (`drawHurtRing`, ~438-490) drawing two meshes in their own colours.
- Out: timings, colours' hues, the damage bearing rule, 2D/3D differences (the HUD is shared), any other HUD element.

## Current state

- `hurt_ring.hpp`: `hurtRingRadii(h)` = (h/6, h/4); `hurtRingRadialFactor(t) = sin(pi t)`; `hurtRingAlpha` (peak 0.45, 400 ms ease-out); `hurtArcWeight` (1 within 30°, feather 15°, floor `k_hurt_ring_base_alpha_scale` 0.35); `k_overcharge_ring_alpha` 0.6; `hurtRingVertexAlpha` = max of both × radial; `hurtRingUsesOverchargeColor` makes the whole ring the overcharge colour while overcharged.
- `hud.cpp` draws one vertex-coloured annulus mesh.

## Design

With `h` the viewport height:
- Border `b = 1.1 * (1/6 + 1/4) / 2 * h = 1.1 * 5/24 * h` (≈ 0.229 h). Width `w = (1/4 - 1/6) h = h/12` (today's ring width).
- **Overcharge ring:** from `b - w` to `b`, radial factor `sin(pi/2 * t)` with `t` from 0 at `b - w` to 1 at `b`: brightest at the border, fading inward, nothing beyond `b`. Alpha `k_overcharge_ring_alpha = 0.54` (developer "10 % less" than 0.6), uniform around the circle, overcharge colour.
- **Hurt ring:** from `b` outward, radial factor `cos(pi/2 * t)` with `t` from 0 at `b` to 1 at its outer edge: brightest at the border, fading outward. The outer edge depends on the angle: `b + w * (1 + k_hurt_arc_extra_width * arc_weight_norm)`, with `arc_weight_norm = (hurtArcWeight - base) / (1 - base)` (0 off the arc, 1 on it) and `k_hurt_arc_extra_width = 1.0` (the arc reaches twice as far out; draft "may increase the radius"). Alpha `hurtRingAlpha * hurtArcWeight`, always the damage colour, even while overcharged.
- Arc prominence: `k_hurt_ring_base_alpha_scale` 0.35 → 0.2 (the rest of the ring dimmer), `k_hurt_ring_peak_alpha` 0.45 → 0.6. Engineering: the arc stands out by contrast and by reach.
- `hurtRingVertexAlpha` and `hurtRingUsesOverchargeColor` are replaced by the two rings' own functions; `hurtRingRadii` is replaced by `ringLayout`.

### Public API sketch

```cpp
/// \brief The two rings' radii for a viewport `height_px` tall: `border = 1.1 * 5/24 * height`,
///   `width = height / 12`; the overcharge ring spans [border - width, border], the hurt ring
///   [border, border + width * (1 + k_hurt_arc_extra_width * arc)] per angle.
/// \pre `height_px > 0`.
struct RingLayout { float border_px; float width_px; };
[[nodiscard]] constexpr RingLayout ringLayout(float height_px);

/// \brief The overcharge ring's alpha at `t` in [0, 1] from its inner edge to the border:
///   `overchargeRingAlpha(state) * sin(pi/2 * t)`; 0 outside [0, 1].
[[nodiscard]] float overchargeRingVertexAlpha(unbound::PlayerState const& state, float t);

/// \brief The hurt ring's outer radius at screen angle `angle_rad` for arc centre
///   `arc_center_rad`: `border + width * (1 + k_hurt_arc_extra_width * n)`, `n` the normalised arc
///   weight (0 off the arc, 1 within its half width, linear through the feather).
[[nodiscard]] float hurtRingOuterPx(RingLayout layout, double angle_rad, double arc_center_rad);

/// \brief The hurt ring's alpha at `t` in [0, 1] from the border to its outer radius at that
///   angle: `damage_alpha * arc_weight * cos(pi/2 * t)`, clamped to [0, 1]; 0 outside [0, 1].
/// \pre arguments >= 0.
[[nodiscard]] float hurtRingVertexAlpha(float damage_alpha, float arc_weight, float t);
```

## Acceptance criteria

1. The two rings never overlap: the overcharge ring draws nothing beyond `b`, the hurt ring nothing inside `b`, at 720p and 1080p.
2. The overcharge alpha is 0.54 at the border; the hurt ring keeps the damage colour while overcharged.
3. The arc's outer radius is twice the ring width at its centre and the plain width off the arc; the arc-to-rest contrast is `1 : 0.2`.
4. `bazel test //...` green.

## Test contract

`ringLayout`: the formulas at two heights; `border - width > 0`. `overchargeRingVertexAlpha`: 0 at `t = 0`, peak at `t = 1`, 0 outside, 0 when not overcharged or when armor is 0. `hurtRingOuterPx`: on the arc, off the arc, mid-feather (linear). `hurtRingVertexAlpha`: peak at `t = 0`, 0 at `t = 1`, monotone, clamp. Existing `hurtRingAlpha`, `hurtArcWeight` and `hurtArcScreenAngle` tests stay (update only literals the plan changed: the floor 0.2 and the peak 0.6 as documented constants).

Smoke: HUD screenshots from `scene_viewer` for the art critic: an overcharged agent hit from the left, at 720p and 1080p.

## Playtest steps

`./play`, local, 3D, bots on. Dash (double-tap jet with a direction) to overcharge yourself, then take a hit from a bot or from your own grenade. Correct: a steady glow in the overcharge colour just inside a circle around the crosshair, and a red flash just outside it, much stronger and reaching further out on the side the hit came from. Wrong: the two colours mix in one band. Over-corrected: the red arc covers the crosshair region.

## Sequencing

1. The new functions and constants + tests (old ones kept).
2. `hud.cpp` draws two meshes; remove the old functions and their tests.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` present.
- [x] Every number has a source (developer border rule, "10 % less", engineering contrast and reach).
- [x] No new edge.
- [x] No sim change.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
