/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>

#include "gtest/gtest.h"
#include "src/unbound/render/basic_frag.spv.h"
#include "src/unbound/render/basic_vert.spv.h"

namespace {

// SPIR-V magic number 0x07230203, little-endian in the byte stream.
constexpr unsigned char k_spirv_magic[4] = {0x03, 0x02, 0x23, 0x07};

void expectValidSpirv(unsigned char const* data, size_t len) {
    ASSERT_GT(len, 0u);
    EXPECT_EQ(len % 4, 0u);
    ASSERT_GE(len, 4u);
    EXPECT_EQ(data[0], k_spirv_magic[0]);
    EXPECT_EQ(data[1], k_spirv_magic[1]);
    EXPECT_EQ(data[2], k_spirv_magic[2]);
    EXPECT_EQ(data[3], k_spirv_magic[3]);
}

}  // namespace

TEST(ShaderEmbedTest, VertexShaderIsValidSpirv) {
    expectValidSpirv(k_basic_vert_spv, k_basic_vert_spv_len);
}

TEST(ShaderEmbedTest, FragmentShaderIsValidSpirv) {
    expectValidSpirv(k_basic_frag_spv, k_basic_frag_spv_len);
}
