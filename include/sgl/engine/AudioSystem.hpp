#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · AudioSystem
//
// AudioSource-Components werden pro Frame an die Hörerposition angepasst.
// Nicht-räumliche Quellen behalten ihre Lautstärke; räumliche nutzen
// ComputeSpatialMix (Distanz, Pan, Doppler).
// ─────────────────────────────────────────────────────────────────────────────

#include <memory>

#include <flecs.h>

#include "sgl/AudioMixer.hpp"
#include "sgl/Resources.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

struct AudioSource {
    ResourceHandle<Sound> sound;
    bool loop{false};
    bool playOnStart{false};
    bool playing{false};
    f32  volume{1.0f};
    bool spatial{true};
    vec3 position{0.0f}; // Fallback ohne Transform
    std::string soundPath; // optional, fuer Serialisierung
};

struct AudioListenerComponent {
    AudioListener listener{};
    bool primary{true};
};

class AudioSystem {
public:
    void onUpdate(scene::Scene& scene, f32 dt);

    void setSettings(const SpatialAudioSettings& settings) noexcept { m_settings = settings; }
    [[nodiscard]] const SpatialAudioSettings& getSettings() const noexcept { return m_settings; }

    // Zuletzt aufgelöster Hörer (fuer Debug/Tests).
    [[nodiscard]] const AudioListener& getListener() const noexcept { return m_listener; }

private:
    void resolveListener(scene::Scene& scene);

    SpatialAudioSettings m_settings{};
    AudioListener        m_listener{};
};

[[nodiscard]] std::shared_ptr<AudioSystem> RegisterAudioSystem(
    flecs::world& world, scene::Scene& scene, std::shared_ptr<AudioSystem> system = {});

}  // namespace sgl::engine
