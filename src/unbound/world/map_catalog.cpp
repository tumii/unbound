/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/map_catalog.hpp"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>
#include <utility>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/file_kinds.hpp"

namespace unbound {

std::vector<std::string> discoverMapNames(std::string const& dir) {
    std::set<std::string> names;
    std::string_view const suffix = k_map_file_suffix;
    std::error_code ec;
    if (std::filesystem::exists(dir, ec) && !ec) {
        for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec || !entry.is_regular_file()) continue;
            std::string const filename = entry.path().filename().string();
            if (filename.size() <= suffix.size()) continue;
            if (filename.compare(filename.size() - suffix.size(), suffix.size(), suffix) != 0) {
                continue;
            }
            names.insert(filename.substr(0, filename.size() - suffix.size()));
        }
    }
    return std::vector<std::string>(names.begin(), names.end());
}

std::vector<std::string> parseInternalMapList(std::string_view text) {
    std::vector<std::string> stems;
    constexpr std::string_view k_whitespace = " \t\r\v\f";
    while (!text.empty()) {
        std::size_t const line_end = text.find('\n');
        std::string_view line = text.substr(0, line_end);
        text = line_end == std::string_view::npos ? std::string_view{} : text.substr(line_end + 1);
        line = line.substr(0, line.find('#'));
        std::size_t const first = line.find_first_not_of(k_whitespace);
        if (first == std::string_view::npos) continue;
        line = line.substr(first, line.find_last_not_of(k_whitespace) - first + 1);
        if (std::find(stems.begin(), stems.end(), line) == stems.end()) stems.emplace_back(line);
    }
    return stems;
}

MapCatalog makeMapCatalog(std::vector<std::string> all_names,
                          std::span<std::string const> internal) {
    std::sort(all_names.begin(), all_names.end());
    all_names.erase(std::unique(all_names.begin(), all_names.end()), all_names.end());
    MapCatalog catalog;
    for (std::string const& name : all_names) {
        if (std::find(internal.begin(), internal.end(), name) == internal.end()) {
            catalog.listed.push_back(name);
        }
    }
    catalog.all = std::move(all_names);
    return catalog;
}

MapCatalog discoverMapCatalog(std::string const& dir) {
    std::filesystem::path const manifest =
        std::filesystem::path(dir) / std::string(k_internal_maps_file_name);
    std::string text;
    std::error_code ec;
    if (std::filesystem::is_regular_file(manifest, ec) && !ec) {
        std::ifstream in(manifest, std::ios::binary);
        if (in) text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::vector<std::string> const internal = parseInternalMapList(text);
    MapCatalog catalog = makeMapCatalog(discoverMapNames(dir), internal);
    for (std::string const& stem : catalog.all) {
        std::filesystem::path const file =
            std::filesystem::path(dir) / (stem + std::string(k_map_file_suffix));
        try {
            catalog.flag_modes.emplace(stem, loadMapFlagModes(file.string()));
        } catch (std::exception const&) {
            continue;
        }
    }
    return catalog;
}

}  // namespace unbound
