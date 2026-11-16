# Scale mail reads as ribs at 5 m and shows on the chest plate's top face

Area: render-3d
Where: `src/unbound/render/mail_pattern.hpp` (`k_mail_fade_start`, `k_mail_fade_end`, seam and lip shading), the entity frag shader's mail path; chest plate top edge vs the yoke (`suit_mesh.hpp`); shots in `generated/sv/armor-2-mail/`

- [ ] (a) [medium, heavy, front and side, 5 m] Halfway through the distance fade the side seams vanish before the row lips, so thighs, shins and abdomen read as stacked horizontal ribs, close to the over-corrected "body reads striped". A corrected picture shows the scales as an even texture under the plates at 5 m.
