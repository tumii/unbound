/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_model.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

namespace unbound::render {
namespace {

TEST(SuitModelTokenTest, EveryModelRoundTripsThroughItsToken) {
    for (SuitModel const model : {SuitModel::k_body, SuitModel::k_capsule, SuitModel::k_mesh}) {
        EXPECT_EQ(suitModelFromToken(suitModelToken(model)), std::optional<SuitModel>{model});
    }
}

TEST(SuitModelTokenTest, DocumentedWordsMapToTheirModels) {
    EXPECT_EQ(suitModelFromToken("body"), std::optional<SuitModel>{SuitModel::k_body});
    EXPECT_EQ(suitModelFromToken("capsule"), std::optional<SuitModel>{SuitModel::k_capsule});
    EXPECT_EQ(suitModelFromToken("mesh"), std::optional<SuitModel>{SuitModel::k_mesh});
}

TEST(SuitModelTokenTest, AnythingElseIsRejected) {
    for (std::string_view const token :
         {"", "Body", " body", "body ", "capsules", "CAPSULE", "Mesh", "meshes", " mesh"}) {
        EXPECT_EQ(suitModelFromToken(token), std::nullopt) << "'" << token << "'";
    }
}

static_assert(suitModelFromToken(suitModelToken(SuitModel::k_capsule)) == SuitModel::k_capsule,
              "the conversions are constexpr");

}  // namespace
}  // namespace unbound::render
