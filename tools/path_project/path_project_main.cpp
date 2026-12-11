/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <charconv>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "tools/path_project/path_project.hpp"

namespace {

/// \brief The usage line printed on a bad command line.
constexpr char const* k_usage = "usage: path_project --trace FILE --track FILE --size WxH";

/// \brief The largest capture side accepted by --size.
constexpr int k_max_side = 8192;

/// \brief `text` as a whole decimal int in 1..k_max_side; nullopt otherwise.
std::optional<int> parseSide(std::string_view text) {
    int value = 0;
    auto const [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || ec != std::errc{} || ptr != text.data() + text.size() || value < 1 ||
        value > k_max_side) {
        return std::nullopt;
    }
    return value;
}

/// \brief The whole contents of `path`; nullopt when it cannot be opened.
std::optional<std::string> readFile(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

}  // namespace

/// \brief CLI: path_project --trace FILE --track FILE --size WxH; prints the point format.
/// \detail Flags in any order, the last occurrence wins. Exit 2 with the usage line for an unknown
///   flag, a missing value or a missing flag; "path_project: invalid --size '<v>'" unless W and H
///   are decimal integers in 1..8192; "path_project: cannot read <path>"; "path_project:
///   <message>" for a trace or track error. Exit 0 writes formatPoints to stdout.
int main(int argc, char** argv) {
    std::optional<std::string> trace_path;
    std::optional<std::string> track_path;
    std::optional<std::string> size_text;
    for (int i = 1; i < argc; ++i) {
        std::string_view const flag = argv[i];
        if (i + 1 >= argc) {
            std::cerr << k_usage << "\n";
            return 2;
        }
        std::string const value = argv[++i];
        if (flag == "--trace") {
            trace_path = value;
        } else if (flag == "--track") {
            track_path = value;
        } else if (flag == "--size") {
            size_text = value;
        } else {
            std::cerr << k_usage << "\n";
            return 2;
        }
    }
    if (!trace_path || !track_path || !size_text) {
        std::cerr << k_usage << "\n";
        return 2;
    }
    std::string_view const size_view = *size_text;
    std::size_t const cross = size_view.find('x');
    std::optional<int> const width =
        cross == std::string_view::npos ? std::nullopt : parseSide(size_view.substr(0, cross));
    std::optional<int> const height =
        cross == std::string_view::npos ? std::nullopt : parseSide(size_view.substr(cross + 1));
    if (!width || !height) {
        std::cerr << "path_project: invalid --size '" << *size_text << "'\n";
        return 2;
    }
    std::optional<std::string> const trace_text = readFile(*trace_path);
    if (!trace_text) {
        std::cerr << "path_project: cannot read " << *trace_path << "\n";
        return 2;
    }
    std::optional<std::string> const track_text = readFile(*track_path);
    if (!track_text) {
        std::cerr << "path_project: cannot read " << *track_path << "\n";
        return 2;
    }
    auto const samples = unbound::path_project::parseTraceFeet(*trace_text);
    if (std::string const* error = std::get_if<std::string>(&samples)) {
        std::cerr << "path_project: " << *error << "\n";
        return 2;
    }
    auto const camera = unbound::path_project::pathShotCamera(*track_text, *width, *height);
    if (std::string const* error = std::get_if<std::string>(&camera)) {
        std::cerr << "path_project: " << *error << "\n";
        return 2;
    }
    std::cout << unbound::path_project::formatPoints(
        std::get<std::vector<unbound::path_project::FeetSample>>(samples),
        std::get<unbound::render3d::Camera3D>(camera), *width, *height);
    return 0;
}
