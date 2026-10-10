# Mine tone and unrequested audio API nits

Area: audio
Where: k_mine_armed, 2D mine colour; SvfFilter, toSoundVelocity, OneShotVoice::stopping()

Mine tone and unrequested audio API nits. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Mine nits: alert tone equals TestBall tone, red colour, 2D unphotographed: `k_mine_armed`'s 880 Hz equals TestBall's fire tone. The alert red is the colour a "paint every enemy thing red" override would use. The 2D backend's mine colour is unphotographed.
- [ ] (b) Unrequested public sound API kept: `SvfFilter`, `toSoundVelocity` and `OneShotVoice::stopping()` are public API nobody requested. Remove or make private if unused; also the `ui -> audio` rule comment still calls the edge a deviation although it is now data-only.
