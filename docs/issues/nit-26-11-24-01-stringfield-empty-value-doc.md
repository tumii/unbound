# StringField has no Doxygen: empty value parsing undocumented

Area: config
Where: `src/unbound/config/game_config_fields.hpp` `StringField`

`StringField` carries no Doxygen, so nothing promises that an empty value (`key =`) parses to the empty string without a warning. `admin_password` relies on that ("admin login is off" when empty), and `game_config_test` pins it from the plan, not from the header.
Done when `StringField` documents free text including the empty value parsing without a warning.
