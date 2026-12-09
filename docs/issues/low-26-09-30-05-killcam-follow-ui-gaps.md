# Kill-cam and follow announcement UI gaps

Area: hud/ui
Where: kill-cam; follow announcement

One unit of work: kill-cam and follow announcement UI gaps. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Kill-cam gaps: no 2D killer view, M keeps body, recorded chat, Enter ambiguity**: 2D shows no killer first person (spectator cameras are 3D-only); M (map edit) while held keeps the body and makes the confirm reserve-only; recorded chat replaces live chat for about 2.5 s during a kill-cam; Enter is both SPAWN NOW and the spawn screen's no-click confirm, so while held the remembered spot can be re-confirmed only via a pick on the spawn screen or K. Decided: keep live chat visible during a kill-cam, split Enter's two meanings, and M (map edit) does not drop the body.
- [ ] (b) **Follow announcement draws on the foreground list over modal screens while spectating**: The follow announcement draws on the foreground list over modal screens (settings, loadout) while spectating; the design said no gate. Decided: gate the follow announcement while a modal screen has focus.
