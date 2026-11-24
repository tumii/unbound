# parseHudElement's Doxygen omits the fill= key and lists no type words

Area: render (HUD layout grammar)
Where: `src/unbound/render/hud_layout.hpp` `parseHudElement` Doxygen (the generic token list)

The generic token list names `color`, `bg`, `border` and the others but not `fill=`, which the parser accepts; `fill` is named only by the `HudElement::fill` member comment and the serializer's clause. The type words `typeToString` produces (`player_list`, `debug_vectors`, `speed_dial`, ...) are not listed in one place either, so a test written from the header has to infer them from the enumerators and scattered prose (as `serve/hud_dictionary_test.cc` does).
Done when the Doxygen lists `fill=` among the generic tokens and names every type word.
