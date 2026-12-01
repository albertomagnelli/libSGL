#include <catch_amalgamated.hpp>

#include <string>

#include <sgl/engine.hpp>

using namespace sgl;

TEST_CASE("engine.hpp stellt Scene und flecs bereit", "[umbrella][engine]") {
    scene::Scene scene("Level");
    const Entity entity = scene.createEntity("Player");
    REQUIRE(entity.is_alive());
    REQUIRE(scene.findByName("Player") == entity);
    REQUIRE(scene.aliveCount() == 1);
}

TEST_CASE("engine.hpp bietet Kurzaliase fuer Scene und Transform", "[umbrella][engine][aliases]") {
    Scene scene("Alias");
    const Entity entity = scene.world.entity("Hero").set<Transform>(Transform{});
    REQUIRE(entity.is_alive());
    REQUIRE(entity.has<Transform>());
    REQUIRE(std::string(entity.name().c_str()) == "Hero");
}
