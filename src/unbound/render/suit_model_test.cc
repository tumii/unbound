#include "src/unbound/render/suit_model.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

namespace unbound::render {
namespace {

TEST(SuitModelTokenTest, BothModelsRoundTripThroughTheirTokens) {
    for (SuitModel const model : {SuitModel::k_body, SuitModel::k_capsule}) {
        EXPECT_EQ(suitModelFromToken(suitModelToken(model)), std::optional<SuitModel>{model});
    }
}

TEST(SuitModelTokenTest, DocumentedWordsMapToTheirModels) {
    EXPECT_EQ(suitModelFromToken("body"), std::optional<SuitModel>{SuitModel::k_body});
    EXPECT_EQ(suitModelFromToken("capsule"), std::optional<SuitModel>{SuitModel::k_capsule});
}

TEST(SuitModelTokenTest, AnythingElseIsRejected) {
    for (std::string_view const token : {"", "Body", " body", "body ", "capsules", "CAPSULE"}) {
        EXPECT_EQ(suitModelFromToken(token), std::nullopt) << "'" << token << "'";
    }
}

static_assert(suitModelFromToken(suitModelToken(SuitModel::k_capsule)) == SuitModel::k_capsule,
              "the conversions are constexpr");

}  // namespace
}  // namespace unbound::render
