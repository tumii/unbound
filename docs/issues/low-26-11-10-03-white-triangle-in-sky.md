# Unexplained white triangle floating in the sky on some maps

Area: render-3d
Where: not located yet (probably a world marker or mesh drawn by existing code; no code link until it is found)

Two art critics found a solid white triangle of about 12 px floating in the sky in scene viewer shots: `generated/sv/sky-stars/after/katabatic_t2/100.png` at about (595, 380), `generated/sv/sky-sun/extra/katabatic_t2/500.png` at about (597, 383) and `generated/sv/sky-sun/extra/drydock_ta/500.png` at about (622, 407). It is not a star and not the sun (it shows on a map without a sun, and not in `katabatic_ta` from the same camera). Camera: `--camera free --camera-frame world --camera-at 0,0,200000 --look-at 900000,100000,700000 --at 500`. Done when its source is identified and it is either intended (and documented) or removed.
