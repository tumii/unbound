# Browser loadout panel: a deployable the suit cannot carry

Area: config/front-end
Where: src/unbound/serve/config_page/config_page.html (renderLoadoutCard, loadoutDeployableSelectable); config browser loadout panel

Make the browser loadout panel (`serve/config_page/config_page.html`) agree with the native panel and the C++ rules; done when each item below is resolved.

- [ ] (f) A file pairing a deployable with a suit that cannot carry it (the protector below the heavy) shows the disabled option selected until a suit change, and saves it unchanged, while the game's `sanitizeLoadout` reads that arm as the default grenade. Show and save it as the game reads it.
