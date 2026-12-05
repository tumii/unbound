#include "src/unbound/render/first_person_subject.hpp"

#include <gtest/gtest.h>

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"

namespace unbound::render {
namespace {

FrameScene egoFirstPersonScene() {
    FrameScene scene{};
    scene.view_mode = ViewMode::k_first;
    scene.ego_has_body = true;
    return scene;
}

TEST(FirstPersonSubject, MapSelectHidesTheEgoFirstPersonSelf) {
    EXPECT_EQ(firstPersonSubject(egoFirstPersonScene(), true), FirstPersonSubject::k_none);
}

TEST(FirstPersonSubject, CameraOverrideHidesTheEgoFirstPersonSelf) {
    FrameScene scene = egoFirstPersonScene();
    scene.camera_override = CameraPose{};
    EXPECT_EQ(firstPersonSubject(scene, false), FirstPersonSubject::k_none);
}

TEST(FirstPersonSubject, FollowInFirstPersonIsTheFollowedAgent) {
    FrameScene scene{};
    scene.follow_active = true;
    scene.follow_first_person = true;
    EXPECT_EQ(firstPersonSubject(scene, false), FirstPersonSubject::k_followed);
}

TEST(FirstPersonSubject, FollowInFirstPersonWinsOverEgoFirstPersonView) {
    FrameScene scene = egoFirstPersonScene();
    scene.follow_active = true;
    scene.follow_first_person = true;
    EXPECT_EQ(firstPersonSubject(scene, false), FirstPersonSubject::k_followed);
}

TEST(FirstPersonSubject, FollowNotInFirstPersonHasNoSubjectEvenWithEgoFirstPerson) {
    FrameScene scene = egoFirstPersonScene();
    scene.follow_active = true;
    scene.follow_first_person = false;
    EXPECT_EQ(firstPersonSubject(scene, false), FirstPersonSubject::k_none);
}

TEST(FirstPersonSubject, EgoFirstPersonWithBodyIsTheEgo) {
    EXPECT_EQ(firstPersonSubject(egoFirstPersonScene(), false), FirstPersonSubject::k_ego);
}

TEST(FirstPersonSubject, EgoFirstPersonWithoutBodyHasNoSubject) {
    FrameScene scene = egoFirstPersonScene();
    scene.ego_has_body = false;
    EXPECT_EQ(firstPersonSubject(scene, false), FirstPersonSubject::k_none);
}

TEST(FirstPersonSubject, ThirdAndSideViewsWithBodyHaveNoSubject) {
    for (ViewMode const mode : {ViewMode::k_third, ViewMode::k_side}) {
        FrameScene scene = egoFirstPersonScene();
        scene.view_mode = mode;
        EXPECT_EQ(firstPersonSubject(scene, false), FirstPersonSubject::k_none);
    }
}

}  // namespace
}  // namespace unbound::render
