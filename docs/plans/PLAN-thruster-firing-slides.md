# PLAN-thruster-firing-slides: each orb's slid centre once per direction in `thrusterFiring`

Status: ready
Pair: low (one `.cpp` in one module, no header, sim, wire or threading change; the implementation is quoted below and was probed bit-identical)
Backlog source: `docs/plans/PLAN-RUNWAY-perf.md` piece P6 (client pose pipeline, audit plan D in `docs/reports/2026-12-10-performance-audit.md`), first part P6a.
Concept sources: none (presentation only; no concept row governs how the firing rule is computed).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the RX 7700 XT at medium detail the CPU share of the frame is the binding budget (1.91 ms of 2.78 ms), and most of it is `render.agents`, the per-suit draw building. The largest single item in it is the thruster firing rule: it recomputes every other orb's slid centre for each orb it tests, so one direction costs O(pods²) slides. Computing each orb's slid centre once per direction gives the same bits and saves about 176 µs per frame of the judging scene.

## Scope

- In: `thrusterFiring` (`src/unbound/animation/thruster_firing.cpp`) computes each orb's slid centre at most once per tested direction. It reuses the per-member checks its coverage count already made. Results are bit-identical, and `thrusterPodAllows` keeps its behaviour.
- Out (follow-ups, see the end): the per-agent pose bundle (P6b), the hover-fan path in `render::thrusterPodPoses` (one `thrusterPodAllows` per orb, each with its own direction, so there is nothing to share), `darkPodAxis`, and any header or Doxygen change.

## Current state

- `src/unbound/animation/thruster_firing.cpp`:
  - `thrusterPodAllows(suit, clearance, pods, index, v, length)` returns early on `thrusterForbidden` and on the clearance bit. It then builds the slid centre of `index`, and of every `j` with `isThrusterOrbObstacle`, through a local lambda `slid(j)`: `thrusterSlideMm(suit, role_j, side_j, (dot(right_j, v), dot(forward_j, v), dot(up_j, v)))` mapped back by the pod's axes. It does this anew on every call.
  - `thrusterFiring(...)` calls it through `ok(i, v)`:
    - once per orb for `exhaust`;
    - when fewer than `k_thruster_min_firing` orbs pass, once per orb per member for the coverage count;
    - again as `ok(i, members[m].direction)` for each orb not in `E`.
- Caller: `render::thrusterPodPoses` (`src/unbound/render/entity_effects.cpp:391`), once per drawn suit per frame through `drawnThrusterPodPoses`. The suits have 4, 8 and 16 orbs (light, medium, heavy).
- The contract is in `thruster_firing.hpp`, the `\detail` of `thrusterFiring` (rules 1-3 over `ok_i(v) = thrusterPodAllows(...)`). This plan does not change it.
- Measured (probe `agent-pose-profile-1`, `probes/agent-pose-profile-1/`, BASE e7e05a3; perf `cycles:u` over a `--config=profile` scene_viewer on the 7700 XT; sanity passed):
  - In `core16_moving_body`, `addThrusters` costs about 330 µs of `render.agents`' 1285 µs per frame.
  - 94 % of that is in `drawnThrusterPodPoses`, mostly `thrusterSlideMm` (66 % inclusive) under `thrusterFiring`/`thrusterPodAllows` (62 %).
- No issue file covers it. Low-26-09-27-00 (b) is the pose re-solves, which belong to P6b.

## Design

Module `animation`, the file `thruster_firing.cpp` only. No new dependency edge, no header change, no constant.

Replace the body of `thrusterPodAllows` and the definition of `thrusterFiring` with the probed form below. Put the anonymous-namespace block directly before `thrusterPodAllows` (after `flameClearsOrb`, which it calls). Take it verbatim: the arithmetic is the same expression in the same order (the build has `-ffp-contract=off`), which is what makes it bit-identical.

```cpp
namespace {

/// \brief Pod `j`'s centre slid for world direction `v`, as `thrusterPodAllows` places it.
Vec3<double> slidPodCenter(suit::SuitType suit, std::span<ThrusterGeometry const> specs,
                           std::span<ThrusterPodInput const> pods, std::size_t j,
                           Vec3<double> const& v) {
    ThrusterPodInput const& p = pods[j];
    Vec3<double> const s =
        thrusterSlideMm(suit, specs[j].role, specs[j].side,
                        Vec3<double>{dot(p.right, v), dot(p.forward, v), dot(p.up, v)});
    return p.center_mm + (p.right * s.x) + (p.forward * s.y) + (p.up * s.z);
}

/// \brief The slid centres of one direction, each computed on first use.
struct SlidCenters {
    std::array<std::optional<Vec3<double>>, k_max_thrusters> at{};
};

/// \brief `thrusterPodAllows` with the slid centres of `v` read from and stored in `slid`.
bool podAllows(suit::SuitType suit, ThrusterClearance const& clearance,
               std::span<ThrusterPodInput const> pods, std::size_t index, Vec3<double> const& v,
               MilliMeterF64 length, SlidCenters& slid) {
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    ThrusterPodInput const& pod = pods[index];
    Vec3<double> const b{dot(pod.right, v), dot(pod.forward, v), dot(pod.up, v)};
    if (thrusterForbidden(suit, specs[index].role, specs[index].side, b)) return false;
    if (!clearance.clear[index].test(thrusterClearanceCell(b))) return false;
    auto const centre = [&](std::size_t j) -> Vec3<double> const& {
        if (!slid.at[j].has_value()) slid.at[j] = slidPodCenter(suit, specs, pods, j, v);
        return *slid.at[j];
    };
    Vec3<double> const center = centre(index);
    for (std::size_t j = 0; j < pods.size(); ++j) {
        if (j == index) continue;
        if (!isThrusterOrbObstacle(specs[index].role, specs[j].role, b)) continue;
        if (!flameClearsOrb(center, specs[index].radius, v, length, centre(j), specs[j].radius)) {
            return false;
        }
    }
    return true;
}

}  // namespace
```

`thrusterPodAllows`'s body becomes `SlidCenters slid; return podAllows(suit, clearance, pods, index, v, length, slid);`.

`thrusterFiring` keeps its signature, its `!lit` branch, its axes and its member order. The changes:
- One `SlidCenters exhaust_slid` serves the `exact[i]` loop (`podAllows(..., i, exhaust, length, exhaust_slid)`).
- `Member` gains `std::array<bool, k_max_thrusters> allows` (initialised `{}`). Each member's coverage loop uses its own `SlidCenters member_slid` and stores `member.allows[j] = podAllows(..., j, member.direction, length, member_slid)` before counting.
- The best-member loop tests `members[m].allows[i]` instead of calling `ok(i, members[m].direction)` again.
- The `ok` lambda goes. The full probed function is in `probes/agent-pose-profile-2/probe.patch`. Leave out its `thrusterFiringReference` and the probe test; they are probe scaffolding.

Probe `agent-pose-profile-2` (`probes/agent-pose-profile-2/`, BASE e7e05a3; S1-S3 sanity passed):
- **Equivalence.** 300,000 random poses per suit: body yaw and tilt, bone tilts up to 0.35 rad, half the exhausts biased down, 10 % unlit. The patched and reference forms agree bit for bit on every orb's `axis` and `firing`: 0 mismatches. The member path ran in 26,692, 9,879 and 755 cases (light, medium, heavy).
- **Cost per call.** 2505 → 1090 ns (light), 7226 → 1988 ns (medium), 24685 → 4196 ns (heavy).
- **Bench.** On the 7700 XT, median of 3 interleaved runs:

  | Scene | `render.agents` before → after | `frame_us` before → after |
  |---|---|---|
  | `core16_moving_body` | 1308 → 1132 µs (−176) | 2844 → 2681 µs |
  | `core16_moving` | 1817 → 1628 µs (−189) | 4379 → 4182 µs |

  The relative saving, not the absolute numbers, is what carries over to other machines.

### Public API sketch

No public declaration changes. `thrusterPodAllows` and `thrusterFiring` keep their declarations and Doxygen in `src/unbound/animation/thruster_firing.hpp` unchanged. The contract the tester works from is the existing `\detail` of `thrusterFiring` (rules 1-3 over `ok_i(v) = thrusterPodAllows(suit, clearance, pods, i, v, length)`), quoted here:

```cpp
/// \brief Every orb's axis and firing for the wanted world exhaust `exhaust`.
/// \pre `suit` valid; `clearance` is `buildThrusterClearance(suit, length)` or
///   `buildThrusterClearance(suit, step, length)` for some `step < k_thruster_tuck_steps`;
///   `pods.size() == suitThrusters(suit).size()`; each pod's axes orthonormal; `heading_forward`
///   unit with zero z; `exhaust` unit; `length >= 0`. Entries at or past `pods.size()` are
///   value-initialised.
/// \detail With `ok_i(v) = thrusterPodAllows(suit, clearance, pods, i, v, length)`:
///   1. `!lit`: every orb `{F_i(k_thruster_idle_axis), false}` ...
///   2. `E = {i : ok_i(exhaust)}`; `|E| >= k_thruster_min_firing`: `i ∈ E` `{exhaust, true}`,
///      every other `{exhaust, false}` (dark orbs follow).
///   3. Otherwise: ... members `m_a = sign(c_a) h_a` ...; `cov(m) = |{j : ok_j(m)}|`. Orb `i ∈ E`:
///      `{exhaust, true}`. Other orb `i`: candidates `{m_a : ok_i(m_a)}`; none: `{exhaust,
///      false}`; else `{m*, true}` with `m*` the candidate of least `cov`, then largest `|c_a|`,
///      then first of right, forward, up.
[[nodiscard]] std::array<ThrusterFire, k_max_thrusters> thrusterFiring(...);
```

### Blast radius

- `src/unbound/animation/thruster_firing.cpp` only; no header changes. `//src/unbound/animation:thruster_firing` has 83 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/animation:thruster_firing)' | wc -l`). They relink but do not recompile.
- Size: 1 source file, plus the tester's test file `src/unbound/animation/thruster_firing_test.cc`. 1 module, about 15 coder turns.

### Derived data

None, checked:
- `animation` is presentation; physics never depends on it, so no kernel hash and no golden.
- No wire or snapshot change.
- `buildThrusterClearance` and its tables are untouched.
- The render baselines (`dev-dgpu`, `dev-igpu`) judge `render.gpu_wait` and the CPU share. Both can only fall, so nothing needs re-recording for the gate to pass. Re-recording is the orchestrator's call after the P6 series.

## Acceptance criteria

- The coder's diff touches `src/unbound/animation/thruster_firing.cpp` and no other non-test file. `thruster_firing.hpp` is byte-identical to `main`.
- `thrusterFiring` no longer calls `thrusterPodAllows`. Each direction's slid centres come from one `SlidCenters`, and the best-member loop reads the stored `allows`.
- `bazel test //src/unbound/animation:thruster_firing_test` passes, including the tester's equivalence test (below).
- The orchestrator runs on `main`, after merge, on the 7700 XT: `core16_moving_body` `render.agents` per-frame mean, 3 runs, median. It is at least 100 µs below the same median on the merge base, measured in the same session (probe: −176 µs).

## Test contract

`thrusterFiring` (existing tests in `thruster_firing_test.cc` stay; add one test):
- **Rule equivalence over posed inputs.** For each suit (light, medium, heavy), take at least 20,000 seeded random inputs:
  - pods posed by one body rotation (any yaw, tilt up to about 0.6 rad) plus a per-pod bone tilt up to about 0.35 rad, centres at the rotated rest centres (`suitThrusters(suit)[i].center`) plus a random offset;
  - axes orthonormal; `heading_forward` unit with zero z;
  - `exhaust` unit, half of them biased downward;
  - `lit` false in about 10 %;
  - `clearance = buildThrusterClearance(suit, k_thruster_flame_length)`, `length = k_thruster_flame_length`.

  Rebuild the expected result in the test from `thrusterPodAllows` by the header's rules 1-3. Assert that every entry's `firing` is equal and every `axis` component is bitwise equal (`std::memcmp` or `std::bit_cast`), including the value-initialised entries past `pods.size()`.
- Assert that the member path (rule 3) is reached at least once per suit, counted in the test from the expected result: some firing axis differs from `exhaust`. Otherwise the case set does not test the member path.
- Boundaries already covered by the existing tests: `!lit`; exactly `k_thruster_min_firing` orbs allowing `exhaust`; no orb allowing anything.
- Must not be tested: timings, call counts, `SlidCenters` (internal), exact tuning constants.
- Smoke: the existing render path. `bazel test //src/unbound/render/...` stays green; no new smoke is needed for a bit-identical change.

## Playtest steps

None: the change is bit-identical (equivalence test), so nothing changes on screen. No `P-*` steps are superseded.

## Sequencing

1. Coder: replace `thrusterPodAllows`'s body and `thrusterFiring` in `thruster_firing.cpp` as in Design. Run `bazel test //src/unbound/animation:thruster_firing_test` and `bazel build //...`. One commit.
2. Tester: the equivalence test in `thruster_firing_test.cc`.

Step 1 builds on its own. The plan touches no file of `PLAN-bounds-grid-reach.md` or other open render plans, so it can run in parallel with them.

## Open questions

None.

## Out of scope / follow-ups

- **P6b, per-agent pose bundle** (next plan of the runway). After this plan, the measured remainder of `render.agents` in `core16_moving_body` (`agent-pose-profile-1`) is:
  - `addCarrierArms` about 630 µs: tube arms 52 %, re-solved `torsoSkeletonPose` 24 % and `humanArmPoses` 22 %, `weaponBoxPoses` and `largeGripperPose` 21 % each;
  - `addWeaponBoxes` about 170 µs (`weaponBoxPoses` 81 %, mostly re-solved torso and arms);
  - `addSuitBody` about 110 µs.

  At least 16 animation `.cpp` files re-solve the torso skeleton or the human arms internally. A bundle passes one solved torso and arm set per suit through overloads; that is a multi-module plan of its own.
- The hover-fan branch of `render::thrusterPodPoses` and `darkPodAxis` (about 10 % of `addThrusters`).
