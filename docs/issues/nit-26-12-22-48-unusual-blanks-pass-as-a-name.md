# A name of unusual blank characters passes as visible

Area: world
Where: `src/unbound/world/player_name.cpp`

`cleanPlayerName` drops control and zero-width characters and treats only plain spaces as blank. Other blanks (U+2000 to U+200A, U+202F, U+205F, U+1680, U+2800, U+3164, U+115F, U+1160, U+FFA0) and invisible ones (U+180E, U+FE00 to U+FE0F, U+E0000 to U+E007F) stay, so a name made only of them can look empty; how it looks depends on the font.
`replay/playtest_facts.cpp` `agentName` prints recorded names without the rule.
Done when a name with nothing visible reads "invalid name".
A client also shows chat lines from a hostile server uncleaned; today only the host cleans them.
