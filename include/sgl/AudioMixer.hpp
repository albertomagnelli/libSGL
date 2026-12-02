#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · AudioMixer
//
// Bus-Lautstärken, Musik-Crossfade, Voice-Limits und räumliche Mischung.
//
//   sgl::GetAudioMixer().setVolume(sgl::AudioBus::Sfx, 0.8f);
//
//   sgl::MusicCrossfade music;
//   music.crossfadeTo("level2.ogg", 2.0f);
//   music.update(deltaSeconds);
//
//   sgl::SpatialMix mix = sgl::ComputeSpatialMix(listener, emitter);
//   sgl::ApplySpatialMix(sound, mix);
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <filesystem>
#include <memory>
#include <vector>

#include "Audio.hpp"
#include "Types.hpp"

namespace sgl {

enum class AudioBus : u8 {
    Master,
    Music,
    Sfx,
    Voice,
    Ui,
};

inline constexpr u32 kAudioBusCount = 5;

[[nodiscard]] const char* ToString(AudioBus bus) noexcept;

class AudioMixer {
public:
    void setVolume(AudioBus bus, f32 volume);
    [[nodiscard]] f32 getVolume(AudioBus bus) const noexcept;
    // Bus-Lautstärke multipliziert mit Master.
    [[nodiscard]] f32 getEffectiveVolume(AudioBus bus) const noexcept;

    // Setzt die absolute Lautstärke aus baseVolume * effektiver Bus-Lautstärke.
    void apply(const Sound& sound, AudioBus bus, f32 baseVolume = 1.0f) const;
    void apply(const Music& music, AudioBus bus, f32 baseVolume = 1.0f) const;

    void reset() noexcept;

    // Einfaches Key-Value-Format, eine Zeile pro Bus.
    [[nodiscard]] bool saveToFile(const std::filesystem::path& file) const;
    [[nodiscard]] bool loadFromFile(const std::filesystem::path& file);

private:
    std::array<f32, kAudioBusCount> m_volumes{1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
};

[[nodiscard]] AudioMixer& GetAudioMixer();

// ─── Musik-Crossfade ────────────────────────────────────────────────────────

class MusicCrossfade {
public:
    MusicCrossfade() = default;
    ~MusicCrossfade() = default;

    MusicCrossfade(const MusicCrossfade&) = delete;
    MusicCrossfade& operator=(const MusicCrossfade&) = delete;
    MusicCrossfade(MusicCrossfade&&) noexcept = default;
    MusicCrossfade& operator=(MusicCrossfade&&) noexcept = default;

    // Blendet vom aktuellen Track auf eine neue Datei. seconds = 0 schaltet
    // sofort um.
    [[nodiscard]] bool crossfadeTo(const std::filesystem::path& file, f32 seconds = 1.0f,
                                   AudioBus bus = AudioBus::Music);
    [[nodiscard]] bool play(const std::filesystem::path& file, f32 fadeSeconds = 0.0f,
                            AudioBus bus = AudioBus::Music);

    void update(f32 deltaSeconds);
    void stop(f32 fadeSeconds = 0.0f);

    void setBaseVolume(f32 volume) noexcept;
    [[nodiscard]] f32 getBaseVolume() const noexcept { return m_baseVolume; }

    [[nodiscard]] bool isFading() const noexcept;
    [[nodiscard]] bool isPlaying() const noexcept;
    [[nodiscard]] f32 getProgress() const noexcept;
    [[nodiscard]] Music* getCurrent() noexcept;
    [[nodiscard]] const Music* getCurrent() const noexcept;

private:
    std::array<std::unique_ptr<Music>, 2> m_tracks{};
    i32 m_current{-1};
    i32 m_incoming{-1};
    f32 m_fadeSeconds{0.0f};
    f32 m_duration{0.0f};
    f32 m_baseVolume{1.0f};
    bool m_stopping{false};
    AudioBus m_bus{AudioBus::Music};
};

// ─── Voice-Pool ─────────────────────────────────────────────────────────────

class SoundPool {
public:
    explicit SoundPool(u32 capacity = 16);

    void setCapacity(u32 capacity);
    [[nodiscard]] u32 getCapacity() const noexcept { return m_capacity; }
    [[nodiscard]] u32 getActiveCount() const noexcept { return static_cast<u32>(m_voices.size()); }

    // Startet sound, sofern ein Slot frei ist oder eine Stimme mit niedrigerer
    // Priorität verdrängt werden kann.
    [[nodiscard]] bool play(Sound& sound, u32 priority = 0);
    void update();
    void stopAll();

    [[nodiscard]] bool isPlaying(const Sound& sound) const;
    [[nodiscard]] u32 getActivePriority(u32 index) const;

private:
    struct Voice {
        Sound* sound{nullptr};
        u32 priority{0};
        u64 sequence{0};
    };

    std::vector<Voice> m_voices;
    u32 m_capacity{16};
    u64 m_sequence{0};
};

// ─── Räumliches Audio ────────────────────────────────────────────────────────

struct AudioListener {
    vec3 position{0.0f};
    vec3 forward{0.0f, 0.0f, -1.0f};
    vec3 up{0.0f, 1.0f, 0.0f};
    vec3 velocity{0.0f};
};

struct AudioEmitter {
    vec3 position{0.0f};
    vec3 velocity{0.0f};
};

struct SpatialAudioSettings {
    f32 minDistance{1.0f};
    f32 maxDistance{40.0f};
    f32 rolloff{1.0f};
    f32 dopplerFactor{1.0f};
    f32 speedOfSound{343.0f};
    f32 maxPan{1.0f};
};

struct SpatialMix {
    f32 volume{1.0f};
    f32 pan{0.0f};
    f32 pitch{1.0f};
    f32 distance{0.0f};
};

[[nodiscard]] SpatialMix ComputeSpatialMix(const AudioListener& listener,
                                           const AudioEmitter& emitter,
                                           const SpatialAudioSettings& settings = {});
void ApplySpatialMix(const Sound& sound, const SpatialMix& mix);

} // namespace sgl
