# Event log layout, timing constants and plate polish

Area: hud/ui
Where: ui/event_log, render/hud.cpp; event feed plate, centre announcement, ms/fps readouts

One unit of work: event log layout, timing constants and plate polish. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (b) **Event log: fade tail; wording taste**: The fade tail (alpha < 0.3) is screen noise; the log reads newest-at-top while chat reads newest-at-bottom; a saturated dark player colour fades faster than the tone words; "k.o.'d out" is hard to parse at font 16 and flattens self-splash vs fell-off-map (detail 250/251/self all print it); the two feeds share one band and palette with no hierarchy; scoreboard names stay uncoloured while both feeds colour them. Decided: the event log reads newest at the bottom, like chat; "k.o.'d out" splits into distinct wordings: "blew themselves up" for a self-splash, "fell off the map" for a fall.
- [ ] (d) **Event feed legibility: plate height steps, dark announcement, ms/fps without halo**: The plate's bottom edge steps 22 px whenever a line arrives or expires (unjudged in motion); the oldest centre announcement goes nearly black over bright ground now that its outline stays opaque; pre-existing: the `ms` / `fps` readouts have no halo and wash out to about 1.3:1 over bright terrain. Up to four hues in one feed line is loud for a competitive config, and the tint resolver reads the canonical palettes, so a future local colour override must treat the feed as a consumer.
