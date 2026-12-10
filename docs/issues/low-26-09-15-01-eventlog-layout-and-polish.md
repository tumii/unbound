# Event log layout, timing constants and plate polish

Area: hud/ui
Where: ui/event_log, render/hud.cpp; event feed plate, centre announcement, ms/fps readouts

One unit of work: event log layout, timing constants and plate polish. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (d) **Event feed legibility: plate height steps, dark announcement, ms/fps without halo**: The plate's bottom edge steps 22 px whenever a line arrives or expires (unjudged in motion); the oldest centre announcement goes nearly black over bright ground now that its outline stays opaque; pre-existing: the `ms` / `fps` readouts have no halo and wash out to about 1.3:1 over bright terrain. Up to four hues in one feed line is loud for a competitive config, and the tint resolver reads the canonical palettes, so a future local colour override must treat the feed as a consumer.
