// ─────────────────────────────────────────────────────────────────────────────
// audio_mixer – Busse, Musik-Crossfade, Voice-Pool und räumliches Audio
//
//   ./sgl_example_audio_mixer [--seconds 4]
// ─────────────────────────────────────────────────────────────────────────────

#include "AudioExampleCommon.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <sgl/AudioMixer.hpp>
#include <sgl/Time.hpp>

using namespace sgl;

int main(int argc, char** argv) {
    f32 duration = 4.0f;
    for (i32 i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--seconds") == 0) {
            duration = std::max(0.5f, static_cast<f32>(std::atof(argv[++i])));
        }
    }

    audiodemo::InitAudio();

    AudioMixer& mixer = GetAudioMixer();
    mixer.reset();
    mixer.setVolume(AudioBus::Master, 0.9f);
    mixer.setVolume(AudioBus::Music, 0.7f);
    mixer.setVolume(AudioBus::Sfx, 0.85f);

    SLOGI << "Busse: Master " << mixer.getVolume(AudioBus::Master) << ", Musik "
          << mixer.getVolume(AudioBus::Music) << ", SFX " << mixer.getVolume(AudioBus::Sfx);

    MusicCrossfade music;
    music.setBaseVolume(0.8f);
    if (!music.crossfadeTo(audiodemo::Resource("country.mp3"), 0.0f)) {
        SLOGW << "country.mp3 konnte nicht geladen werden";
    }

    Sound spatial;
    if (!spatial.loadFromFile(audiodemo::Resource("sound.wav").string(), 4)) {
        SLOGW << "sound.wav konnte nicht geladen werden";
    } else {
        spatial.setLooping(true);
        mixer.apply(spatial, AudioBus::Sfx);
        spatial.play();
    }

    SoundPool pool(2);
    Sound coin;
    if (coin.loadFromFile(audiodemo::Resource("coin.wav").string(), 2)) {
        mixer.apply(coin, AudioBus::Sfx);
        (void)pool.play(coin, 2);
    }

    AudioListener listener;
    listener.position = vec3(0.0f);
    listener.forward = vec3(0.0f, 0.0f, -1.0f);
    listener.up = vec3(0.0f, 1.0f, 0.0f);

    AudioEmitter emitter;
    emitter.position = vec3(5.0f, 0.5f, 0.0f);

    const f64 start = GetTime();
    f32 nextPrint = 0.0f;
    f32 nextCrossfade = 1.5f;
    bool switched = false;

    while (GetTime() - start < duration) {
        const f32 elapsed = static_cast<f32>(GetTime() - start);
        const f32 angle = elapsed * 1.5f;
        emitter.position = vec3(std::sin(angle) * 6.0f, 0.5f, -std::cos(angle) * 6.0f);
        emitter.velocity = vec3(std::cos(angle) * 9.0f, 0.0f, std::sin(angle) * 9.0f);

        const SpatialMix mix = ComputeSpatialMix(listener, emitter);
        if (spatial.isValid()) {
            ApplySpatialMix(spatial, mix);
        }

        music.update(0.016f);
        pool.update();

        if (!switched && elapsed >= nextCrossfade) {
            switched = true;
            if (!music.crossfadeTo(audiodemo::Resource("target.ogg"), 1.5f)) {
                SLOGW << "target.ogg konnte nicht geladen werden";
            }
        }

        if (elapsed >= nextPrint) {
            nextPrint += 0.5f;
            std::printf("t=%.2f  Distanz %.2f  Vol %.2f  Pan %+.2f  Pitch %.2f  "
                        "Crossfade %.0f%%  Pool %u\n",
                        static_cast<double>(elapsed), static_cast<double>(mix.distance),
                        static_cast<double>(mix.volume), static_cast<double>(mix.pan),
                        static_cast<double>(mix.pitch),
                        static_cast<double>(music.getProgress() * 100.0f), pool.getActiveCount());
        }

        audiodemo::SleepSeconds(0.016f);
    }

    music.stop(0.5f);
    audiodemo::SleepSeconds(0.6f);
    spatial.stop();
    pool.stopAll();

    audiodemo::CloseAudio();
    return 0;
}
