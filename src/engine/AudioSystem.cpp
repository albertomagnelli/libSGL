#include <sgl/engine/AudioSystem.hpp>

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

#include <sgl/engine/RenderComponents.hpp>
#include <sgl/scene/Components.hpp>

namespace sgl::engine {

void AudioSystem::resolveListener(scene::Scene& scene) {
    m_listener = AudioListener{};

    const AudioListenerComponent* chosen = nullptr;
    scene.world.each(
        [&](flecs::entity entity, AudioListenerComponent& component) {
            (void)entity;
            if (chosen == nullptr || (component.primary && !chosen->primary)) {
                chosen = &component;
            }
        });

    if (chosen != nullptr) {
        m_listener = chosen->listener;
        return;
    }

    // Fallback: erste 3D-Kamera.
    const Camera* firstCamera = nullptr;
    scene.world.each([&](flecs::entity entity, Camera& camera) {
        (void)entity;
        if (firstCamera == nullptr && camera.is3d) firstCamera = &camera;
    });
    if (firstCamera != nullptr) {
        m_listener.position = firstCamera->camera3d.position;
        const vec3 direction = firstCamera->camera3d.target - firstCamera->camera3d.position;
        if (glm::length(direction) > 1e-5f) m_listener.forward = glm::normalize(direction);
        m_listener.up = firstCamera->camera3d.up;
    }
}

void AudioSystem::onUpdate(scene::Scene& scene, const f32 dt) {
    (void)dt;
    resolveListener(scene);

    scene.world.each([&](flecs::entity entity, AudioSource& source) {
        if (!source.sound.isValid()) return;

        if (source.playOnStart && !source.playing) {
            source.sound->setLooping(source.loop);
            source.sound->play();
            source.playing = true;
        }

        if (source.spatial) {
            vec3 position = source.position;
            if (const scene::Transform* transform = entity.try_get<scene::Transform>()) {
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
    });
}

std::shared_ptr<AudioSystem> RegisterAudioSystem(flecs::world& world, scene::Scene& scene,
                                                 std::shared_ptr<AudioSystem> system) {
    if (!system) system = std::make_shared<AudioSystem>();
    world.system("AudioSystem")
        .kind(flecs::PostUpdate)
        .run([system, &scene](flecs::iter& it) {
            system->onUpdate(scene, static_cast<f32>(it.delta_time()));
        });
    return system;
}

}  // namespace sgl::engine
