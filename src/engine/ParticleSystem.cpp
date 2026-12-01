#include <sgl/engine/ParticleSystem.hpp>

#include <algorithm>
#include <cmath>

namespace sgl::engine {
namespace {

f32 RandomFloat(std::mt19937& rng) {
    return std::uniform_real_distribution<f32>(0.0f, 1.0f)(rng);
}

Color LerpColor(const Color& a, const Color& b, const f32 t) {
    const f32 blend = std::clamp(t, 0.0f, 1.0f);
    const auto mix = [blend](const u8 from, const u8 to) {
        return static_cast<u8>(std::lround(static_cast<f32>(from) +
                                           (static_cast<f32>(to) - static_cast<f32>(from)) *
                                               blend));
    };
    return Color{mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)};
}

}  // namespace

vec3 ParticleSystem::sampleDirection() {
    const f32 z = RandomFloat(m_rng) * 2.0f - 1.0f;
    const f32 angle = RandomFloat(m_rng) * 6.28318530718f;
    const f32 radius = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return vec3(radius * std::cos(angle), radius * std::sin(angle), z);
}

vec3 ParticleSystem::sampleOffset(const ParticleEmitter& emitter) {
    switch (emitter.shape) {
    case ParticleShape::Point:
        return vec3(0.0f);
    case ParticleShape::Sphere: {
        const f32 radius = emitter.shapeSize.x;
        return sampleDirection() * (radius * std::cbrt(RandomFloat(m_rng)));
    }
    case ParticleShape::Box:
        return vec3((RandomFloat(m_rng) - 0.5f) * emitter.shapeSize.x,
                    (RandomFloat(m_rng) - 0.5f) * emitter.shapeSize.y,
                    (RandomFloat(m_rng) - 0.5f) * emitter.shapeSize.z);
    }
    return vec3(0.0f);
}

void ParticleSystem::spawn(const ParticleEmitter& emitter, Runtime& runtime) {
    if (emitter.maxParticles == 0 || runtime.particles.size() >= emitter.maxParticles) return;

    Particle particle;
    particle.position = emitter.position + sampleOffset(emitter);
    particle.velocity = emitter.velocity;
    if (emitter.speed > 0.0f) {
        particle.velocity += sampleDirection() * (emitter.speed * RandomFloat(m_rng));
    }
    particle.lifetime = std::max(emitter.lifetime, 0.001f);
    particle.size = emitter.startSize;
    particle.color = emitter.startColor;
    runtime.particles.push_back(particle);
}

void ParticleSystem::onUpdate(scene::Scene& scene, const f32 dt) {
    const f32 delta = std::max(dt, 0.0f);

    scene.world.each(
        [&](flecs::entity entity, ParticleEmitter& emitter) {
            Runtime& runtime = m_runtimes[Key(entity)];

            if (emitter.active && emitter.emissionRate > 0.0f) {
                runtime.accumulator += emitter.emissionRate * delta;
                while (runtime.accumulator >= 1.0f &&
                       runtime.particles.size() < emitter.maxParticles) {
                    spawn(emitter, runtime);
                    runtime.accumulator -= 1.0f;
                }
            }

            for (Particle& particle : runtime.particles) {
                particle.age += delta;
                particle.velocity += emitter.gravity * delta;
                particle.position += particle.velocity * delta;

                const f32 t = particle.lifetime > 0.0f ? particle.age / particle.lifetime : 1.0f;
                particle.size = emitter.startSize + (emitter.endSize - emitter.startSize) *
                                                        std::clamp(t, 0.0f, 1.0f);
                particle.color = LerpColor(emitter.startColor, emitter.endColor, t);
            }

            runtime.particles.erase(
                std::remove_if(runtime.particles.begin(), runtime.particles.end(),
                               [](const Particle& particle) {
                                   return particle.age >= particle.lifetime;
                               }),
                runtime.particles.end());
        });

    // Runtimes zerstoerter Entities aufraeumen.
    for (auto it = m_runtimes.begin(); it != m_runtimes.end();) {
        if (!scene.world.entity(it->first).is_alive()) {
            it = m_runtimes.erase(it);
        } else {
            ++it;
        }
    }
}

std::span<const Particle> ParticleSystem::getParticles(const scene::Entity emitter) const {
    const auto found = m_runtimes.find(Key(emitter));
    if (found == m_runtimes.end()) return {};
    return found->second.particles;
}

std::size_t ParticleSystem::aliveCount(const scene::Entity emitter) const {
    return getParticles(emitter).size();
}

std::shared_ptr<ParticleSystem> RegisterParticleSystem(
    flecs::world& world, scene::Scene& scene, std::shared_ptr<ParticleSystem> system) {
    if (!system) system = std::make_shared<ParticleSystem>();
    world.system("ParticleSystem")
        .kind(flecs::PostUpdate)
        .run([system, &scene](flecs::iter& it) {
            system->onUpdate(scene, static_cast<f32>(it.delta_time()));
        });
    return system;
}

}  // namespace sgl::engine
