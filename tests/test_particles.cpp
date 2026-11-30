#include <catch_amalgamated.hpp>

#include <sgl/engine/ParticleSystem.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

namespace {

Entity MakeEmitter(Scene& scene, const ParticleEmitter& emitter) {
    const Entity entity = scene.createEntity("Emitter");
    scene.registry.emplace<ParticleEmitter>(entity, emitter);
    return entity;
}

}  // namespace

TEST_CASE("ParticleSystem emittiert gemaess Rate", "[engine][particles]") {
    Scene scene;
    ParticleEmitter emitter;
    emitter.emissionRate = 10.0f;
    emitter.lifetime = 5.0f;
    emitter.shape = ParticleShape::Point;
    emitter.gravity = vec3(0.0f);
    const Entity entity = MakeEmitter(scene, emitter);

    ParticleSystem system;
    for (i32 i = 0; i < 5; ++i) system.onUpdate(scene, 0.05f);

    REQUIRE(system.aliveCount(entity) == 2);
}

TEST_CASE("ParticleSystem entfernt abgelaufene Partikel", "[engine][particles]") {
    Scene scene;
    ParticleEmitter emitter;
    emitter.emissionRate = 10.0f;
    emitter.lifetime = 1.0f;
    emitter.gravity = vec3(0.0f);
    const Entity entity = MakeEmitter(scene, emitter);

    ParticleSystem system;
    system.onUpdate(scene, 0.5f);
    REQUIRE(system.aliveCount(entity) > 0);

    scene.registry.get<ParticleEmitter>(entity).active = false;
    system.onUpdate(scene, 2.0f);
    REQUIRE(system.aliveCount(entity) == 0);
}

TEST_CASE("ParticleSystem respektiert maxParticles", "[engine][particles]") {
    Scene scene;
    ParticleEmitter emitter;
    emitter.emissionRate = 1000.0f;
    emitter.lifetime = 10.0f;
    emitter.maxParticles = 3;
    emitter.gravity = vec3(0.0f);
    const Entity entity = MakeEmitter(scene, emitter);

    ParticleSystem system;
    system.onUpdate(scene, 1.0f);
    REQUIRE(system.aliveCount(entity) == 3);
}

TEST_CASE("ParticleSystem wendet Gravity an", "[engine][particles]") {
    Scene scene;
    ParticleEmitter emitter;
    emitter.emissionRate = 1.0f;
    emitter.lifetime = 10.0f;
    emitter.gravity = vec3(0.0f, -9.81f, 0.0f);
    const Entity entity = MakeEmitter(scene, emitter);

    ParticleSystem system;
    system.onUpdate(scene, 1.0f);
    REQUIRE(system.aliveCount(entity) == 1);
    REQUIRE(system.getParticles(entity)[0].position.y < 0.0f);
}

TEST_CASE("ParticleSystem interpoliert Farbe und Groesse", "[engine][particles]") {
    Scene scene;
    ParticleEmitter emitter;
    emitter.emissionRate = 100.0f;
    emitter.lifetime = 1.0f;
    emitter.startColor = Color{255, 0, 0, 255};
    emitter.endColor = Color{0, 0, 255, 0};
    emitter.startSize = 1.0f;
    emitter.endSize = 0.0f;
    emitter.gravity = vec3(0.0f);
    const Entity entity = MakeEmitter(scene, emitter);

    ParticleSystem system;
    system.onUpdate(scene, 0.01f);
    REQUIRE(system.aliveCount(entity) == 1);

    scene.registry.get<ParticleEmitter>(entity).active = false;
    system.onUpdate(scene, 0.5f);

    const std::span<const Particle> particles = system.getParticles(entity);
    REQUIRE(particles.size() == 1);
    REQUIRE(particles[0].size == Catch::Approx(0.5f).margin(0.02f));
    REQUIRE(particles[0].color.r > 100);
    REQUIRE(particles[0].color.b > 100);
}

TEST_CASE("ParticleSystem raeumt zerstoerte Emitter auf", "[engine][particles]") {
    Scene scene;
    ParticleEmitter emitter;
    emitter.emissionRate = 10.0f;
    emitter.lifetime = 10.0f;
    const Entity entity = MakeEmitter(scene, emitter);

    ParticleSystem system;
    system.onUpdate(scene, 1.0f);
    REQUIRE(system.aliveCount(entity) > 0);

    scene.destroyEntity(entity);
    system.onUpdate(scene, 0.016f);
    REQUIRE(system.aliveCount(entity) == 0);
}
