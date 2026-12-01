/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/animation/arm_follow.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"

// The utility arm's continuity on an agent stepped by stepWorld: it winds up a throw, grabs the
// enemy flag mid-windup, and the drawn arm (armPose with the override resolveArmFollow returns)
// turns at most `allowed` per 60 fps frame from the grab on and ends on the authored carry. Lives
// outside //src so no render target depends on the simulation kernel.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

using Dirs = std::array<Vec3<double>, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int64_t k_frame_ns = 16'666'667;  // one 60 fps frame
constexpr std::uint64_t k_agent = 1;

WeaponAim aimOf(PlayerState const& state) {
    Vec3<double> const dir = aimDirFromViewAngles(state);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return WeaponAim{.frame = dir,
                     .target = feet + Vec3<Length>{dir.x * 10'000.0 * mm, dir.y * 10'000.0 * mm,
                                                   dir.z * 10'000.0 * mm}};
}

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

/// \brief One agent of `suit` beside an enemy home flag far off, stepped one tick at a time.
class GrabRun {
   public:
    explicit GrabRun(suit::SuitType suit) {
        m_world.rules.constraint = freeHeading();
        PlayerState agent;
        agent.spawn.agent_id = k_agent;
        agent.spawn.team_id = 2;
        agent.spawn.suit_type = suit;
        agent.spawn.arm_weapon = weapon::k_default_arm_throw;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        agent.live.arm.item = ArmItem::k_grenade;
        agent.live.arm.items_ready =
            static_cast<std::uint8_t>(armCapacity(suit, ArmItem::k_grenade));
        m_world.agents.push_back(agent);
        FlagState flag;
        flag.spawn.team_id = 1;
        flag.spawn.stand = Vec3Point<ExactLength>{exactLengthFromMm(20'000), exactLengthFromMm(0),
                                                  exactLengthFromMm(0)};
        flag.live.phase = FlagPhase::k_home;
        flag.live.position = flag.spawn.stand;
        m_world.flags.push_back(flag);
    }

    void step(bool throw_held) {
        WorldInput input;
        PlayerInputState in;
        in.intents.throw_held = throw_held;
        input.agent_inputs.push_back(in);
        WorldState const before = m_world;
        WorldStepEvents events;
        m_world = stepWorld(m_world, input, m_map, nullptr, &events, nullptr);
        m_folded = foldWorldPresentation(m_folded, before, m_world, events);
    }

    /// \brief Puts the home flag on the agent's feet: the next step grabs it.
    void bringFlag() {
        FlagState& flag = m_world.flags.front();
        flag.spawn.stand = state().live.body.position;
        flag.live.position = flag.spawn.stand;
    }

    PlayerState const& state() const { return m_world.agents.front(); }
    std::int64_t poseNs() const { return toNanos(m_world.tick); }
    TickPoint now() const { return m_world.tick; }
    std::array<FlagPresentation, 1> flagPresentation() const {
        return {flagPresentationOf(m_folded, 0)};
    }
    std::span<FlagState const> flags() const { return m_world.flags; }
    AgentPresentation presentation() const { return presentationOf(m_folded, k_agent); }

    double rate() const {
        std::array<FlagPresentation, 1> const fp = flagPresentation();
        return armAuthoredRate(state(), now(), flags(), fp);
    }

    /// \brief Resolves the hold for this frame and returns the drawn arm (armPose with the
    ///   resolved override) as chest-frame directions.
    Dirs drawnArm(ArmFollowHold& hold) const {
        std::array<FlagPresentation, 1> const fp = flagPresentation();
        WeaponAim const aim = aimOf(state());
        BodyMotion motion;
        AgentPresentation const pres = presentation();
        std::optional<Dirs> const out =
            resolveArmFollow(hold, state(), aim, now(), flags(), motion, pres, fp, poseNs());
        if (out) motion.utility_arm = UtilityArmDirections{*out};
        ArmPose const p = armPose(state(), aim, now(), flags(), motion, pres, fp);
        BoneFrame const q =
            torsoSkeletonPose(state(), aim.frame, BodyMotion{}).bones[toUnderlying(Bone::k_chest)];
        Dirs d{};
        for (std::size_t i = 0; i < 3; ++i) {
            Vec3<double> w = mmOf(p.joint[i + 1] - p.joint[i]);
            w = w / magnitude(w);
            d[i] = {dot(w, q.right), dot(w, q.forward), dot(w, q.up)};
        }
        return d;
    }

   private:
    GameMap m_map = flatFloor();
    WorldState m_world;
    WorldPresentation m_folded;
};

TEST(ArmFollowStepWorldSmokeTest, AFlagGrabbedMidWindupTurnsTheArmIntoTheCarryWithoutAJump) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        GrabRun run(suit);
        ArmFollowHold hold;
        std::int64_t const spinup = toNanos(k_arm_spinup_ns);

        // Wind up to about half the spin-up, drawing every 60 fps frame.
        std::int64_t next_frame = 0;
        auto const frame_due = [&] { return run.poseNs() >= next_frame; };
        while (toNanos(run.state().live.arm.charge_ns) < spinup / 2) {
            run.step(true);
            if (frame_due()) {
                (void)run.drawnArm(hold);
                pruneArmFollowHold(hold);
                next_frame += k_frame_ns;
            }
            ASSERT_LT(run.poseNs(), 5'000'000'000) << "test setup: the windup never charged";
        }
        ASSERT_GT(toNanos(run.state().live.arm.charge_ns), 0);
        Dirs drawn = run.drawnArm(hold);
        pruneArmFollowHold(hold);
        double prev_rate = run.rate();
        std::int64_t prev_ns = run.poseNs();
        next_frame = prev_ns + k_frame_ns;

        // The grab, then a second of carrying, drawn at 60 fps.
        run.bringFlag();
        int checked = 0;
        int off_target = 0;
        std::int64_t const end = prev_ns + 1'000'000'000;
        while (run.poseNs() < end) {
            // The grab tick still holds the windup; then the key is let go, so no flag throw
            // charges.
            run.step(run.state().live.arm.item != ArmItem::k_flag);
            if (!frame_due()) continue;
            next_frame += k_frame_ns;
            bool const off = heldArmFollow(hold, k_agent).has_value();
            Dirs const now = run.drawnArm(hold);
            pruneArmFollowHold(hold);
            double const rate = run.rate();
            double const allowed = static_cast<double>(run.poseNs() - prev_ns) * 1e-9 *
                                   (std::max(prev_rate, rate) + k_arm_follow_floor_rad_s);
            for (std::size_t i = 0; i < 3; ++i) {
                EXPECT_LE(angleBetween(drawn[i], now[i]), allowed + 1e-9)
                    << "segment " << i << " at " << run.poseNs();
            }
            if (heldArmFollow(hold, k_agent).has_value() || off) ++off_target;
            ++checked;
            drawn = now;
            prev_rate = rate;
            prev_ns = run.poseNs();
        }
        ASSERT_EQ(run.state().live.arm.item, ArmItem::k_flag) << "test setup: the flag was grabbed";
        EXPECT_GE(checked, 59);
        EXPECT_GT(off_target, 0) << "the grab must have moved the drawn arm off its authored pose";
        EXPECT_FALSE(heldArmFollow(hold, k_agent).has_value()) << "ends on the authored pose";
        Dirs const carry = armKeyframeDirections(ArmKeyframe::k_flag_carry, suit, 1.0).segment;
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_LT(angleBetween(drawn[i], carry[i]), 1e-6) << "segment " << i;
        }
    }
}

}  // namespace
}  // namespace unbound
