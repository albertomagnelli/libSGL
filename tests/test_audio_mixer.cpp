#include <catch_amalgamated.hpp>

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include <sgl/Audio.hpp>
#include <sgl/AudioMixer.hpp>

using namespace sgl;

namespace {

Sound MakeSilentSound() {
    Wave wave;
    wave.setSamples(std::vector<f32>(480, 0.0f), 48000, 1);
    Sound sound;
    sound.loadFromWave(wave, 1);
    return sound;
}

std::filesystem::path AudioResource(const std::string_view name) {
#ifdef SGL_TEST_AUDIO_RESOURCES
    return std::filesystem::path(SGL_TEST_AUDIO_RESOURCES) / name;
#else
    return std::filesystem::path("resources") / name;
#endif
}

} // namespace

TEST_CASE("AudioMixer rechnet Bus- und Master-Lautstaerken", "[audio][mixer]") {
    AudioMixer& mixer = GetAudioMixer();
    mixer.reset();

    REQUIRE(mixer.getVolume(AudioBus::Master) == Catch::Approx(1.0f));
    mixer.setVolume(AudioBus::Music, 0.5f);
    mixer.setVolume(AudioBus::Sfx, 0.8f);
    mixer.setVolume(AudioBus::Master, 0.5f);

    REQUIRE(mixer.getEffectiveVolume(AudioBus::Music) == Catch::Approx(0.25f));
    REQUIRE(mixer.getEffectiveVolume(AudioBus::Sfx) == Catch::Approx(0.4f));
    REQUIRE(mixer.getEffectiveVolume(AudioBus::Master) == Catch::Approx(0.5f));

    mixer.setVolume(AudioBus::Ui, 10.0f);
    REQUIRE(mixer.getVolume(AudioBus::Ui) == Catch::Approx(4.0f));

    mixer.reset();
    REQUIRE(mixer.getEffectiveVolume(AudioBus::Voice) == Catch::Approx(1.0f));
}

TEST_CASE("AudioMixer speichert und laedt Bus-Lautstaerken", "[audio][mixer]") {
    AudioMixer& mixer = GetAudioMixer();
    mixer.reset();
    mixer.setVolume(AudioBus::Master, 0.9f);
    mixer.setVolume(AudioBus::Music, 0.4f);
    mixer.setVolume(AudioBus::Voice, 0.7f);

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "sgl-audio-mixer.txt";
    std::filesystem::remove(file);

    REQUIRE(mixer.saveToFile(file));
    REQUIRE(std::filesystem::exists(file));

    mixer.reset();
    REQUIRE(mixer.getVolume(AudioBus::Music) == Catch::Approx(1.0f));

    REQUIRE(mixer.loadFromFile(file));
    REQUIRE(mixer.getVolume(AudioBus::Master) == Catch::Approx(0.9f));
    REQUIRE(mixer.getVolume(AudioBus::Music) == Catch::Approx(0.4f));
    REQUIRE(mixer.getVolume(AudioBus::Voice) == Catch::Approx(0.7f));

    std::filesystem::remove(file);
}

TEST_CASE("SpatialMix berechnet Distanz, Pan und Doppler", "[audio][spatial]") {
    AudioListener listener;
    listener.position = vec3(0.0f);
    listener.forward = vec3(0.0f, 0.0f, -1.0f);
    listener.up = vec3(0.0f, 1.0f, 0.0f);

    AudioEmitter front;
    front.position = vec3(0.0f, 0.0f, -5.0f);
    SpatialMix mix = ComputeSpatialMix(listener, front);
    REQUIRE(mix.distance == Catch::Approx(5.0f));
    REQUIRE(mix.pan == Catch::Approx(0.0f).margin(0.01f));
    REQUIRE(mix.pitch == Catch::Approx(1.0f));
    REQUIRE(mix.volume > 0.0f);
    REQUIRE(mix.volume < 1.0f);

    AudioEmitter right;
    right.position = vec3(5.0f, 0.0f, 0.0f);
    mix = ComputeSpatialMix(listener, right);
    REQUIRE(mix.pan == Catch::Approx(1.0f).margin(0.01f));

    AudioEmitter left;
    left.position = vec3(-5.0f, 0.0f, 0.0f);
    mix = ComputeSpatialMix(listener, left);
    REQUIRE(mix.pan == Catch::Approx(-1.0f).margin(0.01f));

    AudioEmitter atListener;
    atListener.position = vec3(0.0f);
    mix = ComputeSpatialMix(listener, atListener);
    REQUIRE(mix.distance == Catch::Approx(0.0f));
    REQUIRE(mix.volume == Catch::Approx(1.0f));
    REQUIRE(mix.pan == Catch::Approx(0.0f));
    REQUIRE(mix.pitch == Catch::Approx(1.0f));

    AudioEmitter far;
    far.position = vec3(0.0f, 0.0f, -60.0f);
    mix = ComputeSpatialMix(listener, far);
    REQUIRE(mix.volume == Catch::Approx(0.0f));

    AudioEmitter away;
    away.position = vec3(0.0f, 0.0f, -10.0f);
    away.velocity = vec3(0.0f, 0.0f, -10.0f);
    const f32 awayPitch = ComputeSpatialMix(listener, away).pitch;
    REQUIRE(awayPitch < 1.0f);

    AudioEmitter towards;
    towards.position = vec3(0.0f, 0.0f, -10.0f);
    towards.velocity = vec3(0.0f, 0.0f, 10.0f);
    const f32 towardsPitch = ComputeSpatialMix(listener, towards).pitch;
    REQUIRE(towardsPitch > 1.0f);
}

TEST_CASE("ApplySpatialMix setzt Sound-Parameter", "[audio][spatial]") {
    Sound sound = MakeSilentSound();
    REQUIRE(sound.isValid());

    SpatialMix mix;
    mix.volume = 0.35f;
    mix.pan = -0.5f;
    mix.pitch = 0.8f;
    ApplySpatialMix(sound, mix);

    REQUIRE(sound.getVolume() == Catch::Approx(0.35f));
    REQUIRE(sound.getPan() == Catch::Approx(-0.5f));
    REQUIRE(sound.getPitch() == Catch::Approx(0.8f));
}

TEST_CASE("SoundPool verdrängt Stimmen nach Prioritaet", "[audio][pool]") {
    Sound first = MakeSilentSound();
    Sound second = MakeSilentSound();
    REQUIRE(first.isValid());
    REQUIRE(second.isValid());

    SoundPool pool(1);
    REQUIRE(pool.play(first, 1));
    REQUIRE(pool.getActiveCount() == 1);
    REQUIRE(pool.getActivePriority(0) == 1);

    REQUIRE_FALSE(pool.play(second, 0));
    REQUIRE(pool.getActiveCount() == 1);

    REQUIRE(pool.play(second, 3));
    REQUIRE(pool.getActiveCount() == 1);
    REQUIRE(pool.getActivePriority(0) == 3);
    REQUIRE_FALSE(pool.isPlaying(first));
    REQUIRE(pool.isPlaying(second));

    pool.setCapacity(0);
    REQUIRE(pool.getActiveCount() == 0);
    REQUIRE_FALSE(pool.play(first, 10));
}

TEST_CASE("MusicCrossfade ohne Audiogeraet bleibt ein No-Op", "[audio][crossfade]") {
    MusicCrossfade fade;
    REQUIRE_FALSE(fade.isPlaying());
    REQUIRE_FALSE(fade.isFading());
    fade.update(0.1f);
    fade.stop(0.5f);
    fade.update(0.1f);
    REQUIRE(fade.getCurrent() == nullptr);
}

TEST_CASE("MusicCrossfade blendet zwei Musikdateien", "[audio][crossfade]") {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        SKIP("Kein Audiogerät verfügbar.");
    }

    {
        MusicCrossfade fade;
        if (!fade.crossfadeTo(AudioResource("country.mp3"), 0.0f)) {
            SKIP("Musikdatei konnte nicht geladen werden.");
        }
        REQUIRE_FALSE(fade.isFading());
        REQUIRE(fade.getCurrent() != nullptr);

        REQUIRE(fade.crossfadeTo(AudioResource("target.ogg"), 0.5f));
        REQUIRE(fade.isFading());
        for (i32 i = 0; i < 40; ++i) {
            fade.update(0.02f);
        }
        REQUIRE_FALSE(fade.isFading());
        REQUIRE(fade.getProgress() == Catch::Approx(1.0f));
        REQUIRE(fade.getCurrent() != nullptr);

        fade.stop(0.0f);
        REQUIRE(fade.getCurrent() == nullptr);
    }
}
