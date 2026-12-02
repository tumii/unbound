/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/windows_command_line.hpp"

namespace unbound::platform {

namespace {

// Appends `argument`, unconditionally double-quoted, to `out` using the
// CommandLineToArgvW/MSVCRT escaping rule: a run of N backslashes immediately
// before a double quote (embedded or closing) becomes 2N backslashes, a
// literal double quote becomes \", and any other character (including a
// non-adjacent backslash) is copied verbatim.
void appendQuoted(std::string& out, std::string const& argument) {
    out.push_back('"');
    for (std::size_t i = 0;; ++i) {
        std::size_t backslashes = 0;
        while (i < argument.size() && argument[i] == '\\') {
            ++backslashes;
            ++i;
        }
        if (i == argument.size()) {
            out.append(backslashes * 2, '\\');
            break;
        }
        if (argument[i] == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
        } else {
            out.append(backslashes, '\\');
            out.push_back(argument[i]);
        }
    }
    out.push_back('"');
}

}  // namespace

std::string windowsCommandLine(std::string const& exe_path, std::vector<std::string> const& args) {
    if (exe_path.empty()) return {};

    std::string out;
    appendQuoted(out, exe_path);
    for (std::string const& arg : args) {
        out.push_back(' ');
        appendQuoted(out, arg);
    }
    return out;
}

}  // namespace unbound::platform
