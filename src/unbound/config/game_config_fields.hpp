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
};

// One row per GameConfig field, in the order the config file groups them.
std::vector<FieldDescriptor> const& fieldDescriptors();

/// \brief Replaces the named `EnumField`'s `choices` in place -- the one mutable part of the
///   otherwise fixed descriptor table, for a field whose legal values are not known until runtime
///   (the loadouts domain: `config` stays free of a `physics` dependency, so its own enum choices
///   start empty and a caller outside this module -- app/loadout_config.hpp's
///   installLoadoutChoices -- fills them from the game's weapon/suit tables at startup).
/// \detail No-op if `key` names no field, or a field whose spec is not an `EnumField`.
void setEnumFieldChoices(std::string_view key, std::vector<std::string_view> choices);

}  // namespace unbound
