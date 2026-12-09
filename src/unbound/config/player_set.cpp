/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/player_set.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace unbound {

namespace {

bool isNameByte(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

void trimTrailingSeparators(std::string* name) {
    while (!name->empty() && (name->back() == '-' || name->back() == '_')) name->pop_back();
}

}  // namespace

std::string configNameFromPlayerName(std::string_view player_name) {
    std::string mapped;
    mapped.reserve(player_name.size());
    for (unsigned char c : player_name) {
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
        bool const allowed = isNameByte(c) || c == '_' || c == '-';
        mapped.push_back(allowed ? static_cast<char>(c) : '-');
    }

    std::string collapsed;
    collapsed.reserve(mapped.size());
    for (char c : mapped) {
        if (c == '-' && !collapsed.empty() && collapsed.back() == '-') continue;
        collapsed.push_back(c);
    }

    std::size_t begin = 0;
    while (begin < collapsed.size() && !isNameByte(static_cast<unsigned char>(collapsed[begin]))) {
        ++begin;
    }
    std::string name = collapsed.substr(begin);
    trimTrailingSeparators(&name);

    if (name.size() > 32) name.resize(32);
    trimTrailingSeparators(&name);

    if (name.empty()) return "player";
    return name;
}

std::string uniqueConfigName(std::string const& dir, std::string const& base) {
    auto const taken = [&](std::string const& name) {
        for (ConfigSection const domain : allConfigSections()) {
            if (isReadOnlyConfigFile(name, domain)) return true;
            if (std::filesystem::exists(dir + "/" + domainFileName(name, domain))) return true;
        }
        return false;
    };
    if (!taken(base)) return base;

    std::string candidate;
    for (int n = 2; n <= 99; ++n) {
        std::string const suffix = "-" + std::to_string(n);
        std::size_t const max_base_len = suffix.size() >= 32 ? 0 : 32 - suffix.size();
        std::string truncated_base = base;
        if (truncated_base.size() > max_base_len) truncated_base.resize(max_base_len);
        trimTrailingSeparators(&truncated_base);
        candidate = truncated_base + suffix;
        if (!taken(candidate)) return candidate;
    }
    return candidate;
}

GameConfig withLoadoutsOf(GameConfig config, std::string const& dir, std::string const& set_name) {
    std::string const text =
        readConfigDomainFile(dir, set_name, ConfigSection::k_loadouts).value_or(std::string());
    GameConfig const set = parseGameConfigDomain(ConfigSection::k_loadouts, text).config;
    return parseGameConfigDomain(ConfigSection::k_loadouts,
                                 serializeGameConfigDomain(ConfigSection::k_loadouts, set), config)
        .config;
}

GameConfig freshPlayerConfig(std::string const& dir) {
    return withLoadoutsOf(loadGameConfigNamedSet(dir, "default"), dir,
                          std::string(k_tutorial_loadouts_name));
}

bool installPlayerConfig(std::string const& dir, std::string const& name,
                         GameConfig const& config) {
    if (!isValidConfigName(name)) return false;
    for (ConfigSection const domain : allConfigSections()) {
        if (isReadOnlyConfigFile(name, domain)) return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    for (ConfigSection const domain : allConfigSections()) {
        std::string const path = dir + "/" + domainFileName(name, domain);
        std::ofstream file(path, std::ios::trunc);
        if (!file) return false;
        file << serializeGameConfigDomain(domain, config);
    }
    return writeActiveSelectionForName(dir, name);
}

}  // namespace unbound
