#include <sgl/AudioMixer.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <string>

#include <glm/glm.hpp>

namespace sgl {

namespace {

constexpr std::array<const char*, kAudioBusCount> kBusNames = {
    "master", "music", "sfx", "voice", "ui",
};

std::size_t BusIndex(const AudioBus bus) noexcept {
    return static_cast<std::size_t>(bus);
}

} // namespace

const char* ToString(const AudioBus bus) noexcept {
    const std::size_t index = BusIndex(bus);
    return index < kBusNames.size() ? kBusNames[index] : "unknown";
}

void AudioMixer::setVolume(const AudioBus bus, const f32 volume) {
    const std::size_t index = BusIndex(bus);
    if (index >= m_volumes.size()) {
        return;
    }
    m_volumes[index] = std::clamp(volume, 0.0f, 4.0f);
}

f32 AudioMixer::getVolume(const AudioBus bus) const noexcept {
    const std::size_t index = BusIndex(bus);
    return index < m_volumes.size() ? m_volumes[index] : 1.0f;
}

f32 AudioMixer::getEffectiveVolume(const AudioBus bus) const noexcept {
    const f32 master = getVolume(AudioBus::Master);
    if (bus == AudioBus::Master) {
        return master;
    }
    return master * getVolume(bus);
}

void AudioMixer::apply(Sound& sound, const AudioBus bus, const f32 baseVolume) const {
    sound.setVolume(std::clamp(baseVolume * getEffectiveVolume(bus), 0.0f, 1.0f));
}

void AudioMixer::apply(Music& music, const AudioBus bus, const f32 baseVolume) const {
    music.setVolume(std::clamp(baseVolume * getEffectiveVolume(bus), 0.0f, 1.0f));
}

void AudioMixer::reset() noexcept {
    m_volumes = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
}

bool AudioMixer::saveToFile(const std::filesystem::path& file) const {
    std::ofstream stream(file);
    if (!stream) {
        return false;
    }
    for (std::size_t i = 0; i < m_volumes.size(); ++i) {
        stream << kBusNames[i] << '=' << m_volumes[i] << '\n';
    }
    return static_cast<bool>(stream);
}

bool AudioMixer::loadFromFile(const std::filesystem::path& file) {
    std::ifstream stream(file);
    if (!stream) {
        return false;
    }

    std::array<f32, kAudioBusCount> loaded = m_volumes;
    std::string line;
    while (std::getline(stream, line)) {
        const std::size_t separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        std::string key = line.substr(0, separator);
        std::transform(key.begin(), key.end(), key.begin(),
                       [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::string value = line.substr(separator + 1);
        f32 parsed = 1.0f;
        try {
            parsed = std::stof(value);
        } catch (...) {
            continue;
        }
        for (std::size_t i = 0; i < kBusNames.size(); ++i) {
            if (key == kBusNames[i]) {
                loaded[i] = std::clamp(parsed, 0.0f, 4.0f);
                break;
            }
        }
    }
    m_volumes = loaded;
    return true;
}

AudioMixer& GetAudioMixer() {
    static AudioMixer mixer;
    return mixer;
}

// ─── MusicCrossfade ─────────────────────────────────────────────────────────

bool MusicCrossfade::crossfadeTo(const std::filesystem::path& file, const f32 seconds,
                                 const AudioBus bus) {
    const i32 slot = m_current == 0 ? 1 : 0;
    auto track = std::make_unique<Music>();
    if (!track->loadFromFile(file.string())) {
        return false;
    }

    m_bus = bus;
    const f32 effective = GetAudioMixer().getEffectiveVolume(bus) * m_baseVolume;
    const bool fade = m_current >= 0 && seconds > 0.0f;
    track->setLooping(true);
    track->setVolume(fade ? 0.0f : effective);
    track->play();
    m_tracks[static_cast<std::size_t>(slot)] = std::move(track);

    if (m_current < 0) {
        m_current = slot;
        m_incoming = -1;
        m_fadeSeconds = 0.0f;
        m_duration = 0.0f;
        m_stopping = false;
        return true;
    }

    if (seconds <= 0.0f) {
        if (m_incoming >= 0 && m_tracks[static_cast<std::size_t>(m_incoming)]) {
            m_tracks[static_cast<std::size_t>(m_incoming)]->stop();
            m_tracks[static_cast<std::size_t>(m_incoming)].reset();
        }
        if (m_tracks[static_cast<std::size_t>(m_current)]) {
            m_tracks[static_cast<std::size_t>(m_current)]->stop();
            m_tracks[static_cast<std::size_t>(m_current)].reset();
        }
        m_current = slot;
        m_incoming = -1;
        m_stopping = false;
        m_fadeSeconds = 0.0f;
        m_duration = 0.0f;
        return true;
    }

    m_incoming = slot;
    m_fadeSeconds = 0.0f;
    m_duration = seconds;
    m_stopping = false;
    return true;
}

bool MusicCrossfade::play(const std::filesystem::path& file, const f32 fadeSeconds,
                          const AudioBus bus) {
    return crossfadeTo(file, fadeSeconds, bus);
}

void MusicCrossfade::update(const f32 deltaSeconds) {
    const f32 effective = GetAudioMixer().getEffectiveVolume(m_bus) * m_baseVolume;

    if (m_incoming >= 0 && m_current >= 0) {
        m_fadeSeconds += std::max(deltaSeconds, 0.0f);
        f32 t = m_duration > 0.0f ? std::clamp(m_fadeSeconds / m_duration, 0.0f, 1.0f) : 1.0f;
        t = t * t * (3.0f - 2.0f * t);

        if (m_tracks[static_cast<std::size_t>(m_current)]) {
            m_tracks[static_cast<std::size_t>(m_current)]->setVolume((1.0f - t) * effective);
        }
        if (m_tracks[static_cast<std::size_t>(m_incoming)]) {
            m_tracks[static_cast<std::size_t>(m_incoming)]->setVolume(t * effective);
        }

        if (t >= 1.0f) {
            if (m_tracks[static_cast<std::size_t>(m_current)]) {
                m_tracks[static_cast<std::size_t>(m_current)]->stop();
                m_tracks[static_cast<std::size_t>(m_current)].reset();
            }
            m_current = m_incoming;
            m_incoming = -1;
            m_fadeSeconds = 0.0f;
            m_duration = 0.0f;
        }
        return;
    }

    if (m_current < 0) {
        return;
    }

    if (m_stopping) {
        m_fadeSeconds += std::max(deltaSeconds, 0.0f);
        const f32 t = m_duration > 0.0f ? std::clamp(m_fadeSeconds / m_duration, 0.0f, 1.0f) : 1.0f;
        if (m_tracks[static_cast<std::size_t>(m_current)]) {
            m_tracks[static_cast<std::size_t>(m_current)]->setVolume((1.0f - t) * effective);
        }
        if (t >= 1.0f) {
            if (m_tracks[static_cast<std::size_t>(m_current)]) {
                m_tracks[static_cast<std::size_t>(m_current)]->stop();
                m_tracks[static_cast<std::size_t>(m_current)].reset();
            }
            m_current = -1;
            m_stopping = false;
            m_fadeSeconds = 0.0f;
            m_duration = 0.0f;
        }
        return;
    }

    if (m_tracks[static_cast<std::size_t>(m_current)]) {
        m_tracks[static_cast<std::size_t>(m_current)]->setVolume(effective);
    }
}

void MusicCrossfade::stop(const f32 fadeSeconds) {
    if (m_incoming >= 0) {
        if (m_tracks[static_cast<std::size_t>(m_incoming)]) {
            m_tracks[static_cast<std::size_t>(m_incoming)]->stop();
            m_tracks[static_cast<std::size_t>(m_incoming)].reset();
        }
        m_incoming = -1;
    }
    if (m_current < 0) {
        return;
    }
    if (fadeSeconds <= 0.0f) {
        if (m_tracks[static_cast<std::size_t>(m_current)]) {
            m_tracks[static_cast<std::size_t>(m_current)]->stop();
            m_tracks[static_cast<std::size_t>(m_current)].reset();
        }
        m_current = -1;
        m_stopping = false;
        m_fadeSeconds = 0.0f;
        m_duration = 0.0f;
        return;
    }
    m_stopping = true;
    m_fadeSeconds = 0.0f;
    m_duration = fadeSeconds;
}

bool MusicCrossfade::isFading() const noexcept {
    return m_incoming >= 0 || (m_stopping && m_current >= 0);
}

void MusicCrossfade::setBaseVolume(const f32 volume) noexcept {
    m_baseVolume = std::clamp(volume, 0.0f, 1.0f);
}

bool MusicCrossfade::isPlaying() const noexcept {
    return m_current >= 0 && m_tracks[static_cast<std::size_t>(m_current)] != nullptr &&
           m_tracks[static_cast<std::size_t>(m_current)]->isPlaying();
}

f32 MusicCrossfade::getProgress() const noexcept {
    if (m_duration <= 0.0f) {
        return isFading() ? 0.0f : 1.0f;
    }
    return std::clamp(m_fadeSeconds / m_duration, 0.0f, 1.0f);
}

Music* MusicCrossfade::getCurrent() noexcept {
    return m_current >= 0 ? m_tracks[static_cast<std::size_t>(m_current)].get() : nullptr;
}

const Music* MusicCrossfade::getCurrent() const noexcept {
    return m_current >= 0 ? m_tracks[static_cast<std::size_t>(m_current)].get() : nullptr;
}

// ─── SoundPool ──────────────────────────────────────────────────────────────

SoundPool::SoundPool(const u32 capacity) : m_capacity(capacity) {}

void SoundPool::setCapacity(const u32 capacity) {
    m_capacity = capacity;
    while (m_voices.size() > m_capacity) {
        if (m_voices.back().sound != nullptr) {
            m_voices.back().sound->stop();
        }
        m_voices.pop_back();
    }
}

bool SoundPool::play(Sound& sound, const u32 priority) {
    for (Voice& voice : m_voices) {
        if (voice.sound == &sound) {
            voice.priority = priority;
            voice.sequence = ++m_sequence;
            sound.play();
            return true;
        }
    }

    if (m_capacity == 0) {
        return false;
    }

    Voice voice{&sound, priority, ++m_sequence};
    if (m_voices.size() < m_capacity) {
        m_voices.push_back(voice);
        sound.play();
        return true;
    }

    std::size_t victim = 0;
    for (std::size_t i = 1; i < m_voices.size(); ++i) {
        const Voice& candidate = m_voices[i];
        const Voice& current = m_voices[victim];
        if (candidate.priority < current.priority ||
            (candidate.priority == current.priority && candidate.sequence < current.sequence)) {
            victim = i;
        }
    }

    if (priority < m_voices[victim].priority) {
        return false;
    }

    if (m_voices[victim].sound != nullptr) {
        m_voices[victim].sound->stop();
    }
    m_voices[victim] = voice;
    sound.play();
    return true;
}

void SoundPool::update() {
    m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(),
                                  [](const Voice& voice) {
                                      return voice.sound == nullptr || !voice.sound->isPlaying();
                                  }),
                   m_voices.end());
}

void SoundPool::stopAll() {
    for (Voice& voice : m_voices) {
        if (voice.sound != nullptr) {
            voice.sound->stop();
        }
    }
    m_voices.clear();
}

bool SoundPool::isPlaying(const Sound& sound) const {
    for (const Voice& voice : m_voices) {
        if (voice.sound == &sound) {
            return true;
        }
    }
    return false;
}

u32 SoundPool::getActivePriority(const u32 index) const {
    return index < m_voices.size() ? m_voices[index].priority : 0;
}

// ─── Räumliches Audio ───────────────────────────────────────────────────────

SpatialMix ComputeSpatialMix(const AudioListener& listener, const AudioEmitter& emitter,
                             const SpatialAudioSettings& settings) {
    SpatialMix mix;
    const vec3 delta = emitter.position - listener.position;
    const f32 distance = glm::length(delta);
    mix.distance = distance;

    const f32 minDistance = std::max(settings.minDistance, 0.001f);
    const f32 maxDistance = std::max(settings.maxDistance, minDistance + 0.001f);
    if (distance >= maxDistance) {
        mix.volume = 0.0f;
    } else {
        const f32 t =
            std::clamp((distance - minDistance) / (maxDistance - minDistance), 0.0f, 1.0f);
        mix.volume = std::pow(1.0f - t, std::max(settings.rolloff, 0.0f));
    }

    if (distance > 1e-5f) {
        vec3 forward = listener.forward;
        if (glm::length(forward) < 1e-5f) {
            forward = vec3(0.0f, 0.0f, -1.0f);
        }
        forward = glm::normalize(forward);
        vec3 up = listener.up;
        if (glm::length(up) < 1e-5f) {
            up = vec3(0.0f, 1.0f, 0.0f);
        }
        up = glm::normalize(up);
        const vec3 right = glm::normalize(glm::cross(forward, up));
        mix.pan = std::clamp(glm::dot(delta / distance, right), -1.0f, 1.0f) *
                  std::clamp(settings.maxPan, 0.0f, 1.0f);
    }

    if (distance > 1e-4f && settings.speedOfSound > 0.0f) {
        const vec3 direction = delta / distance;
        const f32 relativeVelocity = glm::dot(emitter.velocity - listener.velocity, direction);
        mix.pitch = std::clamp(settings.speedOfSound / (settings.speedOfSound +
                                                        settings.dopplerFactor * relativeVelocity),
                               0.5f, 2.0f);
    }

    return mix;
}

void ApplySpatialMix(Sound& sound, const SpatialMix& mix) {
    sound.setVolume(std::clamp(mix.volume, 0.0f, 1.0f));
    sound.setPan(std::clamp(mix.pan, -1.0f, 1.0f));
    sound.setPitch(std::clamp(mix.pitch, 0.5f, 2.0f));
}

} // namespace sgl
