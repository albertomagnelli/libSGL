#include <catch_amalgamated.hpp>

#include <glm/gtc/constants.hpp>

#include <sgl/ecs/Components.hpp>
#include <sgl/ecs/TransformSystem.hpp>

using namespace sgl;
using namespace sgl::ecs;

TEST_CASE("TransformSystem berechnet Eltern-Kind-Weltmatrizen", "[ecs][transform]") {
    Registry registry;
    const Entity parent = registry.create();
    const Entity child = registry.create();

    // Beide Komponenten zuerst anlegen: Referenzen aus emplace werden durch
    // weitere emplace-Aufrufe ungueltig (Vektor-Reallokation).
    registry.emplace<Transform>(parent);
    registry.emplace<Transform>(child);

    Transform& parentTransform = registry.get<Transform>(parent);
    parentTransform.position = vec3(2.0f, 0.0f, 0.0f);

    Transform& childTransform = registry.get<Transform>(child);
    childTransform.position = vec3(0.0f, 3.0f, 0.0f);
    childTransform.parent = parent;
    parentTransform.children.push_back(child);

    TransformSystem::update(registry);

    const Transform& updatedParent = registry.get<Transform>(parent);
    const Transform& updatedChild = registry.get<Transform>(child);
    REQUIRE(glm::vec3(updatedParent.world[3]) == vec3(2.0f, 0.0f, 0.0f));
    REQUIRE(glm::vec3(updatedChild.world[3]) == vec3(2.0f, 3.0f, 0.0f));
}

TEST_CASE("TransformSystem beruecksichtigt Rotation und Skalierung", "[ecs][transform]") {
    Registry registry;
    const Entity parent = registry.create();
    const Entity child = registry.create();

    registry.emplace<Transform>(parent);
    registry.emplace<Transform>(child);

    Transform& parentTransform = registry.get<Transform>(parent);
    parentTransform.position = vec3(1.0f, 0.0f, 0.0f);
    parentTransform.scale = vec3(2.0f);

    Transform& childTransform = registry.get<Transform>(child);
    childTransform.position = vec3(1.0f, 0.0f, 0.0f);
    childTransform.parent = parent;
    parentTransform.children.push_back(child);

    TransformSystem::update(registry);

    const Transform& updatedChild = registry.get<Transform>(child);
    REQUIRE(glm::vec3(updatedChild.world[3]) == vec3(3.0f, 0.0f, 0.0f));
}

TEST_CASE("TransformSystem erkennt Zyklen", "[ecs][transform]") {
    Registry registry;
    const Entity a = registry.create();
    const Entity b = registry.create();

    registry.emplace<Transform>(a);
    registry.emplace<Transform>(b);

    Transform& ta = registry.get<Transform>(a);
    Transform& tb = registry.get<Transform>(b);
    ta.parent = b;
    tb.parent = a;
    ta.children.push_back(b);
    tb.children.push_back(a);

    REQUIRE_THROWS_AS(TransformSystem::update(registry), EcsError);
}

TEST_CASE("Name und Tag sind einfache Komponenten", "[ecs][transform]") {
    Registry registry;
    const Entity entity = registry.create();

    registry.emplace<Name>(entity, Name{"Player"});
    registry.emplace<Tag>(entity, Tag{"enemy"});

    REQUIRE(registry.get<Name>(entity).value == "Player");
    REQUIRE(registry.get<Tag>(entity).value == "enemy");
    REQUIRE_FALSE(registry.has<Transform>(entity));
}
