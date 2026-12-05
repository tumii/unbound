/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>

namespace unbound::app {

/// \brief The first 8 characters of the commit the binary was built from, lowercase hex, or
///   "unknown" when the build had no git commit.
/// \detail Read at build time from Bazel's stable status key `STABLE_GIT_COMMIT`
///   (tools/workspace_status.sh / .bat, `--workspace_status_command`). A value shorter than 8
///   characters or with a non-hex character among its first 8 gives "unknown". Constant for the
///   life of the process.
[[nodiscard]] std::string_view buildCommit();

/// \brief The build note: the value of `--//src/unbound/app:build_note` at build time, byte for
///   byte (quotes, backslashes and UTF-8 included); "" when the flag is not given.
[[nodiscard]] std::string_view buildNote();

/// \brief The platform tag of the build: "win" when compiled for Windows (`_WIN32`), else "lnx".
[[nodiscard]] constexpr std::string_view buildOsTag() {
#ifdef _WIN32
    return "win";
#else
    return "lnx";
#endif
}

}  // namespace unbound::app
