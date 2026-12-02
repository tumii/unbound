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

/// \brief A config name in `dir` that no `<name>.player.cfg` occupies yet.
/// \detail `base` itself when `dir`/`<base>.player.cfg` does not exist; otherwise the first free
///   `<base>-<n>` for n = 2..99, `base` truncated (and re-trimmed of trailing '-'/'_') so the
///   suffixed name still fits the grammar's 32 bytes. With all 99 taken it returns `<base>-99`,
///   which the caller will overwrite. Only the player domain's file is probed -- the nine domains
///   are always installed together, so one is a faithful witness for all.
/// \pre `isValidConfigName(base)`.
[[nodiscard]] std::string uniqueConfigName(std::string const& dir, std::string const& base);

/// \brief Writes every domain of `config` to `dir`/<name>.<domain>.cfg and makes `name` the
///   active selection for all nine domains.
/// \detail Creates `dir` if needed, truncates and rewrites each of the nine files from
///   `serializeGameConfigDomain`, then calls `writeActiveSelectionForName(dir, name)`. Returns
///   false -- leaving active.cfg untouched -- when `name` fails `isValidConfigName`, is the
///   protected "default" (nothing is written), or any domain file cannot be opened for writing;
///   files written before a failure are left behind (an unwritable config dir is not recoverable
///   here and never fatal to the session).
[[nodiscard]] bool installPlayerConfig(std::string const& dir, std::string const& name,
                                       GameConfig const& config);

}  // namespace unbound
