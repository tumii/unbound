# Decide: Are the chat command name collisions `/mode td` and Tab on `/ma` acceptable?
Area: server/chat, ui
Where: `src/unbound/server/chat_commands.cpp` (`uniqueMatch`, `commandModeNames`); `unbound/game/rule_settings.hpp`; `src/unbound/ui/chat_completion.hpp`

A player typing `/mode td` gets a "matches: tdm, ftdm" listing instead of tdm, and Tab on `/ma` cycles map, match_limit and map_time_limit_s before reaching the map command.
Names match by any part (`uniqueMatch`); several matches answer with a listing. The rule setting words share the command namespace, so `ma` matches the `map` command and the settings `match_limit` and `map_time_limit_s`.
Options: (1) keep as is: the listing names the choices; (2) prefer an exact or prefix match over a substring match (`td` -> tdm); (3) complete command words before setting words on Tab.
