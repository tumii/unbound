/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/own_look_aim.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <numbers>

#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::app {
namespace {

PlayerState bodyAt(double x_mm, double y_mm, double z_mm) {
    PlayerState body;
    body.spawn.suit_type = suit::SuitType::k_medium;
    body.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                               exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                               exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
    body.live.body.prev_position = body.live.body.position;
    return body;
}

TEST(OwnLookAim, LookingStraightDownAimsAtTheGroundBelowTheEye) {
    GameMap const map = wideFlatFloor();
    PlayerState const body = bodyAt(1'000.0, -2'000.0, 0.0);
    double const yaw = 0.3;
    double const pitch = -std::numbers::pi / 2.0;

    Vec3d const aim = ownLookAim(body, yaw, pitch, map);
    Vec3<Length> const eye = eyePointForLook(body, yaw, pitch);

    EXPECT_NEAR(aim.x, eye.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(aim.y, eye.y.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(aim.z, 0.0, 1.0);
}

TEST(OwnLookAim, LookingAboveTheHorizonAimsAtTheFarEndOfTheEyeRay) {
    GameMap const map = wideFlatFloor();
    PlayerState const body = bodyAt(0.0, 0.0, 0.0);
    double const yaw = 1.1;
    double const pitch = 0.4;

    Vec3d const aim = ownLookAim(body, yaw, pitch, map);
    Vec3<Length> const eye = eyePointForLook(body, yaw, pitch);
    Vec3<double> const dir = aimDirFromYawPitch(yaw, pitch);
    double const far = render::k_third_aim_max_distance_mm;

    EXPECT_NEAR(aim.x, eye.x.numerical_value_in(mm) + dir.x * far, 1e-3);
    EXPECT_NEAR(aim.y, eye.y.numerical_value_in(mm) + dir.y * far, 1e-3);
    EXPECT_NEAR(aim.z, eye.z.numerical_value_in(mm) + dir.z * far, 1e-3);
}

}  // namespace
}  // namespace unbound::app
