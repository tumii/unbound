/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/gpu_debug.hpp"

#include <gtest/gtest.h>

#include <string_view>

namespace unbound::render3d {
namespace {

static_assert(!gpuDebugRequested(nullptr));
static_assert(!gpuDebugRequested("0"));
static_assert(gpuDebugRequested("1"));
static_assert(!gpuSyncRequested(nullptr));
static_assert(!gpuSyncRequested("0"));
static_assert(gpuSyncRequested("1"));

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

TEST(GpuDebugTest, SyncEnvNameIsUnboundGpuSync) {
    EXPECT_EQ(std::string_view{k_gpu_sync_env}, "UNBOUND_GPU_SYNC");
}

TEST(GpuDebugTest, SyncUnsetEmptyAndZeroAreOff) {
    EXPECT_FALSE(gpuSyncRequested(nullptr));
    EXPECT_FALSE(gpuSyncRequested(""));
    EXPECT_FALSE(gpuSyncRequested("0"));
}

TEST(GpuDebugTest, SyncEveryOtherStringIsOn) {
    for (char const* value : {"1", "yes", "true", "00", " 0", "0 ", "-1"}) {
        EXPECT_TRUE(gpuSyncRequested(value)) << value;
    }
}

TEST(GpuDebugTest, SyncAndDebugSwitchesReadEveryValueAlike) {
    for (char const* value :
         {static_cast<char const*>(nullptr), "", "0", "1", "yes", "true", "00", " 0", "0 ", "-1"}) {
        EXPECT_EQ(gpuSyncRequested(value), gpuDebugRequested(value))
            << (value == nullptr ? "(null)" : value);
    }
}

}  // namespace
}  // namespace unbound::render3d
