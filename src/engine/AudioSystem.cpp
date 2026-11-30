#include <sgl/engine/AudioSystem.hpp>

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

#include <sgl/engine/RenderComponents.hpp>
#include <sgl/ecs/Components.hpp>

namespace sgl::engine {

void AudioSystem::resolveListener(scene::Scene& scene) {
    m_listener = AudioListener{};

    const AudioListenerComponent* chosen = nullptr;
    for (const ecs::Entity entity : scene.registry.entities()) {
        const AudioListenerComponent* component =
            scene.registry.tryGet<AudioListenerComponent>(entity);
        if (component == nullptr) continue;
        if (chosen == nullptr || (component->primary && !chosen->primary)) {
            chosen = component;
            if (component->primary) break;
        }
    }

    if (chosen != nullptr) {
        m_listener = chosen->listener;
        return;
    }

    // Fallback: erste 3D-Kamera.
    for (const ecs::Entity entity : scene.registry.entities()) {
        const Camera* camera = scene.registry.tryGet<Camera>(entity);
        if (camera == nullptr || !camera->is3d) continue;

        m_listener.position = camera->camera3d.position;
        const vec3 direction = camera->camera3d.target - camera->camera3d.position;
        if (glm::length(direction) > 1e-5f) m_listener.forward = glm::normalize(direction);
        m_listener.up = camera->camera3d.up;
        return;
    }
}

void AudioSystem::onUpdate(scene::Scene& scene, const f32 dt) {
    (void)dt;
    resolveListener(scene);

    for (auto [entity, source] : scene.registry.view<AudioSource>()) {
        if (!source.sound.isValid()) continue;

        if (source.playOnStart && !source.playing) {
            source.sound->setLooping(source.loop);
            source.sound->play();
            source.playing = true;
        }

        if (source.spatial) {
            vec3 position = source.position;
            if (const ecs::Transform* transform = scene.registry.tryGet<ecs::Transform>(entity)) {
                position = vec3(transform->world[3]);
            }

            const AudioEmitter emitter{position, vec3(0.0f)};
            const SpatialMix mix = ComputeSpatialMix(m_listener, emitter, m_settings);
            source.sound->setVolume(std::clamp(mix.volume * source.volume, 0.0f, 1.0f));
            source.sound->setPan(mix.pan);
            source.sound->setPitch(mix.pitch);
        } else {
            source.sound->setVolume(std::clamp(source.volume, 0.0f, 1.0f));
            source.sound->setPan(0.0f);
            source.sound->setPitch(1.0f);
        }
    }
}

}  // namespace sgl::engine
