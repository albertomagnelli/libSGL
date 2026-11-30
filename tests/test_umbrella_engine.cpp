#include <catch_amalgamated.hpp>

#include <sgl/engine.hpp>

using namespace sgl;

TEST_CASE("engine.hpp stellt ECS, Scene und Systeme bereit", "[umbrella][engine]") {
    ecs::Registry registry;
    const ecs::Entity entity = registry.create();
    registry.emplace<ecs::Name>(entity, ecs::Name{"Hero"});
    REQUIRE(registry.get<ecs::Name>(entity).value == "Hero");

    scene::Scene scene("Level");
    REQUIRE(scene.createEntity("Player") != ecs::kNullEntity);

    engine::SystemScheduler scheduler;
    REQUIRE(scheduler.isEmpty());
}

TEST_CASE("engine.hpp bietet Kurzaliase fuer ECS und Scene", "[umbrella][engine][aliases]") {
    Scene scene("Alias");
    const Entity entity = scene.entity("Hero").add<Transform>().get();
    REQUIRE(scene.registry.alive(entity));
    REQUIRE(scene.registry.has<Transform>(entity));
}
