#include "src/fpsz/audio/sound.hpp"

namespace fpsz {

ToneSpec synthesize(SoundEvent event) {
    bool const local = event.origin == SoundOrigin::k_local;
    switch (event.kind) {
        case SoundKind::k_fire:
            // A short blip; the local (predicted) shot is higher/crisper than
            // the remote confirmation.
            return local ? ToneSpec{880.0, 55, 0.25} : ToneSpec{620.0, 55, 0.18};
        case SoundKind::k_explosion:
            // A low, longer thud; local is a touch brighter/louder than remote.
            return local ? ToneSpec{150.0, 260, 0.35} : ToneSpec{110.0, 300, 0.28};
    }
    return ToneSpec{440.0, 50, 0.2};
}

}  // namespace fpsz
