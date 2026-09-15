#include "src/unbound/world/map_catalog.hpp"

#include <filesystem>
#include <set>
#include <system_error>

namespace unbound {

std::vector<std::string> discoverMapNames(std::string const& dir) {
    std::set<std::string> names;
    std::string const suffix = ".fpsmap";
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

}  // namespace unbound
