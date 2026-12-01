#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ParticleSystem
//
// CPU-Partikel pro ParticleEmitter-Entity. Kein Compute, keine GPU-Puffer:
// Emission, Alterung und Farb-/Groessenverlauf laufen im Update-Schritt.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstdint>
#include <memory>
#include <random>
#include <span>
#include <unordered_map>
#include <vector>

#include <flecs.h>

#include "sgl/Color.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

enum class ParticleShape : u8 { Point, Sphere, Box };

struct Particle {
    vec3  position{0.0f};
    vec3  velocity{0.0f};
    f32   age{0.0f};
    f32   lifetime{1.0f};
    f32   size{1.0f};
    Color color{WHITE};
};

struct ParticleEmitter {
    vec3  position{0.0f};
    vec3  velocity{0.0f};
    vec3  gravity{0.0f, -9.81f, 0.0f};

    Color startColor{WHITE};
    Color endColor{255, 255, 255, 0};

    f32 lifetime{1.0f};
    f32 startSize{0.1f};
    f32 endSize{0.0f};
    f32 emissionRate{32.0f}; // Partikel pro Sekunde
    f32 speed{0.0f};         // zusaetzliche Zufallsgeschwindigkeit

    u32 maxParticles{256};
    ParticleShape shape{ParticleShape::Point};
    vec3 shapeSize{1.0f};
    bool active{true};
};

class ParticleSystem {
public:
    void onUpdate(scene::Scene& scene, f32 dt);

    [[nodiscard]] std::span<const Particle> getParticles(scene::Entity emitter) const;
    [[nodiscard]] std::size_t aliveCount(scene::Entity emitter) const;

    void setSeed(u32 seed) { m_rng.seed(seed); }
    void clear() noexcept { m_runtimes.clear(); }

private:
    struct Runtime {
        std::vector<Particle> particles;
        f32 accumulator{0.0f};
    };

    static std::uint64_t Key(scene::Entity entity) noexcept { return entity.id(); }

    void spawn(const ParticleEmitter& emitter, Runtime& runtime);
    vec3 sampleOffset(const ParticleEmitter& emitter);
    vec3 sampleDirection();

    std::unordered_map<std::uint64_t, Runtime> m_runtimes;
    std::mt19937 m_rng{1337u};
};

[[nodiscard]] std::shared_ptr<ParticleSystem> RegisterParticleSystem(
    flecs::world& world, scene::Scene& scene, std::shared_ptr<ParticleSystem> system = {});

}  // namespace sgl::engine
