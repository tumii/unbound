/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <vector>

// The one piece of the Windows port with real logic: CreateProcessW argument
// quoting. Compiled on every platform (pure text manipulation, no Windows
// header) so it can be unit tested on the Linux dev box.
namespace unbound::platform {

/// \brief Builds the single command-line string CreateProcessW takes, from an
/// executable path and its arguments.
/// \pre exe_path is not empty; an empty exe_path yields an empty result, which
/// CreateProcessW would reject.
/// \detail Windows passes one string, and the child splits it again with the
/// CommandLineToArgvW/MSVCRT rules -- so an argument holding a space, a quote
/// or a trailing backslash corrupts the split unless it is escaped here.
/// Every element (the executable included) is unconditionally wrapped in
/// double quotes; inside the quotes a run of N backslashes immediately before
/// a double quote, or immediately before the closing quote, is emitted as 2N
/// backslashes, a literal double quote is emitted as \" and any other
/// character is copied verbatim. Elements are joined with a single space, the
/// executable first, and the result carries no trailing separator. An empty
/// argument therefore becomes "" and survives the round trip.
[[nodiscard]] std::string windowsCommandLine(std::string const& exe_path,
                                             std::vector<std::string> const& args);

}  // namespace unbound::platform
