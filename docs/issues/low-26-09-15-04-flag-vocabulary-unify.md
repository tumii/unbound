# Unify flag vocabulary across score bar, banner and feed

Area: hud/ui
Where: render/hud.cpp score bar; score bar, banner, event feed

One unit of work: unify flag vocabulary across score bar, banner and feed. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Score bar says the colour word for a flag holder**: The score bar says 'has the blue flag', a colour word that a local colour override would falsify; announce lines use your/enemy. Developer's call whether to switch the score bar to your/enemy.
- [ ] (b) **Three flag vocabularies on screen at once**: Score bar says 'has the blue flag', the banner 'enemy flag was taken', the feed 'grabbed the flag'. Unify the vocabulary.
