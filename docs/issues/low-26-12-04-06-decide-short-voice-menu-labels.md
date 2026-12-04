# Decide: short menu labels for the seven cut voice cells

Area: hud/ui (voice menu)
Where: `app/shell_panels.cpp` (`voiceCutLine`, `drawVoiceMenu`), `unbound/game/voice_line.hpp` (`k_voice_lines`), `ui/voice_menu.cpp` (row labels are `voiceCallText`)

A grid cell holds two lines of 14 characters at the default size, so seven labels lose their last words and end in "...": Taunt A "Awww, / that's too...", Taunt B "Is that / the best...", capper R "I will / capture the...", capper F "Clear the / enemy flag...", offense F "What is / the flag-...", offense C "Enemy / stand is...", defense and on flag F "Spot the / enemy flag...". Three of them change or lose the meaning (offense C and F, the F "Spot the enemy flag" request). The labels are the spoken line texts, so a fix needs a decision: a separate short menu label per line (for example "Too bad!", "Best you got?", "I'll cap!", "Clear stand!", "Grab time?", "Stand clear", "Spot capper!") or a different cell rule.

Done when the developer has chosen, and either the catalogue carries short menu labels that the grid draws whole, or the cut is accepted and this file is deleted.
