/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/gpu_debug.hpp"

#include <gtest/gtest.h>

#include <string_view>

namespace unbound::render3d {
namespace {

static_assert(!gpuDebugRequested(nullptr));
static_assert(!gpuDebugRequested("0"));
static_assert(gpuDebugRequested("1"));

TEST(GpuDebugTest, EnvNameIsUnboundGpuDebug) {
    EXPECT_EQ(std::string_view{k_gpu_debug_env}, "UNBOUND_GPU_DEBUG");
}

TEST(GpuDebugTest, UnsetEmptyAndZeroAreOff) {
    EXPECT_FALSE(gpuDebugRequested(nullptr));
    EXPECT_FALSE(gpuDebugRequested(""));
    EXPECT_FALSE(gpuDebugRequested("0"));
}

TEST(GpuDebugTest, EveryOtherStringIsOn) {
    for (char const* value : {"1", "yes", "true", "00", " 0", "0 ", "-1"}) {
        EXPECT_TRUE(gpuDebugRequested(value)) << value;
    }
}

}  // namespace
}  // namespace unbound::render3d
