# Sound design follow-ups: samples and occlusion

Area: audio
Where: audio; spatialize (audio)

Sound design follow-ups: samples and occlusion. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Sounds are synthesized tones, not samples: Sounds are synthesized tones; swap for asset-based audio when sound design starts.
- [ ] (b) Audio occlusion / reflections not started: Spatialization is distance + pan only. Add one listener->source ray muffle (gain cut + one-pole low-pass) against structures/terrain, then optional reflections; cost-gated, stop-if-hard.
