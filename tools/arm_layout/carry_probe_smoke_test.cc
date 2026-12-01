/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: `search --carry --suit light` runs the carry probe end to end, exits 0 and opens its
// report with the `carry probe:` header line.

#include <sys/wait.h>

#include <cstdio>
#include <memory>
#include <string>

#include "gtest/gtest.h"
#include "tools/cpp/runfiles/runfiles.h"

namespace {

using bazel::tools::cpp::runfiles::Runfiles;

TEST(CarryProbeSmoke, SearchCarryLightPrintsTheReport) {
    std::string error;
    std::unique_ptr<Runfiles> const runfiles(Runfiles::CreateForTest(&error));
    ASSERT_NE(runfiles, nullptr) << error;
    std::string const binary = runfiles->Rlocation("unbound/tools/arm_layout/search");
    ASSERT_FALSE(binary.empty());

    std::string const command = "'" + binary + "' --carry --suit light";
    FILE* pipe = popen(command.c_str(), "r");
    ASSERT_NE(pipe, nullptr);
    std::string output;
    char buffer[4096];
    while (std::fgets(buffer, sizeof buffer, pipe) != nullptr) output += buffer;
    int const status = pclose(pipe);

    ASSERT_TRUE(WIFEXITED(status)) << output;
    EXPECT_EQ(WEXITSTATUS(status), 0) << output;
    EXPECT_EQ(output.rfind("carry probe:", 0), 0U) << output.substr(0, 200);
}

}  // namespace
