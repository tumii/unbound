#pragma once

#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/config_section.hpp"
#include "src/unbound/config/game_config.hpp"

namespace unbound {

// The config schema, as data: what parseGameConfig, serializeGameConfig and
// configSchemaJson all derive from, so a field is declared in exactly one
// place. Member pointers wire each descriptor straight to the GameConfig slot
// it reads/writes -- no name-string lookup at the call site.

struct IntField {
    int GameConfig::* member;
    int min;
    int max;
};
struct BoolField {
    bool GameConfig::* member;
};
struct DoubleField {
    double GameConfig::* member;
    double min;
    double max;
};
// Free text, unconstrained.
struct StringField {
    std::string GameConfig::* member;
};
struct EnumField {
    std::string GameConfig::* member;
    std::vector<std::string_view> choices;
};
// "#RRGGBB", backed by three separate 0-255 int members.
struct ColorField {
    int GameConfig::* r;
    int GameConfig::* g;
    int GameConfig::* b;
};
struct BindingField {
    GameConfig::Binding GameConfig::* member;
};

using FieldSpec = std::variant<IntField, BoolField, DoubleField, StringField, EnumField, ColorField,
                               BindingField>;

struct FieldDescriptor {
    std::string_view key;
    ConfigSection section;
    FieldSpec spec;
    // True for a field the EDITORS must not show. Parsing, serialization and the config files are
    // unaffected -- a hidden field still round-trips through every save -- but the in-game
    // settings menu and the browser panel skip its row and configSchemaJson marks it
    // "hidden":true. Today only player_uid: identity stays reachable in the file, but not one
    // click away from being edited into a collision.
    bool hidden = false;
};

/// \brief One row per `GameConfig` field, in the order the config file groups them.
std::vector<FieldDescriptor> const& fieldDescriptors();

/// \brief Replaces the named `EnumField`'s `choices` in place -- the one mutable part of the
///   otherwise fixed descriptor table, for a field whose legal values are not known until runtime
///   (the loadouts domain: `config` stays free of a `physics` dependency, so its own enum choices
///   start empty and a caller outside this module -- app/loadout_config.hpp's
///   installLoadoutChoices -- fills them from the game's weapon/suit tables at startup).
/// \pre The FIRST call to this function (for any key) is called before `fieldDescriptors()` is
///   ever read (the first parse, serialize, `/schema` request, or config-dir seeding) and before
///   any other thread can observe the table -- this mutates shared static storage with no lock of
///   its own, so an UNINITIALIZED read racing or preceding that first install is a data race /
///   TOCTOU, not just a stale value. A LATER call (installLoadoutChoices' own documented
///   idempotent re-install) is fine even after reads have happened, since it single-threadedly
///   republishes the same values. Debug builds assert the first-call half of this:
///   `fieldDescriptors()` latches an "already read" flag on its first call, and this function
///   asserts that flag is still unset UNLESS a choices install has already landed at least once.
/// \detail No-op (beyond the precondition check) if `key` names no field, or a field whose spec is
///   not an `EnumField`.
void setEnumFieldChoices(std::string_view key, std::vector<std::string_view> choices);

}  // namespace unbound
