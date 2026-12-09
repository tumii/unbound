/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>
#include <string_view>

#include "src/unbound/config/game_config.hpp"

namespace unbound {

/// \brief A player's display name rendered into the saved-config name grammar.
/// \detail ASCII 'A'-'Z' are lowered; every byte that is not [a-z0-9_-] becomes '-'; runs of
///   '-' collapse to one; leading bytes that are not [a-z0-9] are dropped and trailing '-' and
///   '_' trimmed; the remainder is truncated to 32 bytes and re-trimmed. An empty result --
///   including an entirely non-ASCII name -- becomes "player". The return value always satisfies
///   config/game_config.hpp's isValidConfigName. Pure.
[[nodiscard]] std::string configNameFromPlayerName(std::string_view player_name);

/// \brief A config name in `dir` that no saved set occupies yet.
/// \detail A name is taken when any of its nine domain files `<name>.<domain>.cfg`
///   (allConfigSections()) exists in `dir` -- so the shipped tutorial.loadouts.cfg,
///   rabbit.server.cfg and the HUD presets count, not only player files -- and a name with any
///   read-only domain (isReadOnlyConfigFile: "default", "tutorial") is always taken, files or
///   not. `base` itself when it is
///   not taken; otherwise the first free `<base>-<n>` for n = 2..99, `base` truncated (and
///   re-trimmed of trailing '-'/'_') so the suffixed name still fits the grammar's 32 bytes. With
///   all 99 taken it returns `<base>-99`, which the caller will overwrite. A missing `dir` takes
///   nothing.
/// \pre `isValidConfigName(base)`.
[[nodiscard]] std::string uniqueConfigName(std::string const& dir, std::string const& base);

/// \brief `config` with its loadouts domain replaced by the saved set `set_name`'s in `dir`.
/// \detail Every loadouts-domain field takes the value loadGameConfigNamedSet(dir, set_name)
///   holds: the line of the set's loadouts text (readConfigDomainFile) naming it, the schema
///   default otherwise (no text: the schema defaults for the whole domain; a missing
///   tutorial.loadouts.cfg reads as the shipped newcomer loadouts). Every field of the other eight
///   domains keeps `config`'s value. Reads at most one file, writes nothing.
/// \post !domainDiffers(ConfigSection::k_loadouts, result, loadGameConfigNamedSet(dir, set_name))
///   and !domainDiffers(d, result, config) for every other domain d.
/// \pre isValidConfigName(set_name).
[[nodiscard]] GameConfig withLoadoutsOf(GameConfig config, std::string const& dir,
                                        std::string const& set_name);

/// \brief The config a fresh player set starts from: the shipped "default" set with the
///   newcomer loadouts.
/// \detail withLoadoutsOf(loadGameConfigNamedSet(dir, "default"), dir,
///   k_tutorial_loadouts_name), so a newcomer gets the shipped newcomer loadouts even in a dir
///   without tutorial.loadouts.cfg. player_name, the colours and player_uid are default's; the
///   caller replaces them. Writes nothing.
[[nodiscard]] GameConfig freshPlayerConfig(std::string const& dir);

/// \brief Writes every domain of `config` to `dir`/<name>.<domain>.cfg and makes `name` the
///   active selection for all nine domains.
/// \detail Creates `dir` if needed, truncates and rewrites each of the nine files from
///   `serializeGameConfigDomain`, then calls `writeActiveSelectionForName(dir, name)`. Returns
///   false -- leaving active.cfg untouched -- when `name` fails `isValidConfigName`, is the
///   protected "default" or has any read-only domain such as "tutorial" (isReadOnlyConfigFile;
///   nothing is written), or any domain file cannot be opened for writing;
///   files written before a failure are left behind (an unwritable config dir is not recoverable
///   here and never fatal to the session).
[[nodiscard]] bool installPlayerConfig(std::string const& dir, std::string const& name,
                                       GameConfig const& config);

}  // namespace unbound
