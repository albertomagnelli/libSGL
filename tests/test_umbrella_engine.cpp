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
