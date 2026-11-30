#include <catch_amalgamated.hpp>

#include <memory>

#include <glm/gtc/constants.hpp>

#include <sgl/engine/Prefab.hpp>
#include <sgl/engine/RenderComponents.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("Prefab klont einen Teilbaum in eine Ziel-Scene", "[engine][prefab]") {
    Scene source("Source");

    const Entity root = source.createEntity("Turret", "structure");
    source.registry.emplace<Transform>(root).position = vec3(1.0f, 2.0f, 3.0f);
    const auto mesh = std::make_shared<Mesh>();
    source.registry.emplace<MeshRenderer>(root).mesh = mesh;
    source.registry.emplace<Camera>(root).primary = false;

    const Entity child = source.createEntity("Barrel", "part");
    source.registry.emplace<Transform>(child);
    source.registry.get<Transform>(child).position = vec3(0.0f, 1.0f, 0.0f);
    source.registry.get<Transform>(child).parent = root;
    source.registry.get<Transform>(root).children.push_back(child);

    const auto prefab = Prefab::FromScene(source, root);
    REQUIRE(prefab.has_value());

    Scene target("Target");
    const Entity instance = prefab->instantiate(target);
    REQUIRE(instance != kNullEntity);
    REQUIRE(target.registry.get<Name>(instance).value == "Turret");
    REQUIRE(target.registry.get<Tag>(instance).value == "structure");
    REQUIRE(target.registry.get<Transform>(instance).position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(target.registry.get<MeshRenderer>(instance).mesh == mesh);
    REQUIRE(target.registry.has<Camera>(instance));

    const Transform& instanceTransform = target.registry.get<Transform>(instance);
    REQUIRE(instanceTransform.children.size() == 1);
    const Entity childInstance = instanceTransform.children[0];
    REQUIRE(target.registry.get<Name>(childInstance).value == "Barrel");
    REQUIRE(target.registry.get<Transform>(childInstance).parent == instance);

    // Quelle bleibt unberuehrt.
    REQUIRE(source.registry.get<Transform>(root).children.size() == 1);
    REQUIRE(source.registry.get<Transform>(child).parent == root);
}

TEST_CASE("Prefab wendet die Platzierung auf die Wurzel an", "[engine][prefab]") {
    Scene source("Source");
    const Entity root = source.createEntity("Root");
    source.registry.emplace<Transform>(root).position = vec3(1.0f, 0.0f, 0.0f);

    const Entity child = source.createEntity("Child");
    source.registry.emplace<Transform>(child).position = vec3(0.0f, 2.0f, 0.0f);
    source.registry.get<Transform>(child).parent = root;
    source.registry.get<Transform>(root).children.push_back(child);

    const auto prefab = Prefab::FromScene(source, root);
    REQUIRE(prefab.has_value());

    Scene target("Target");
    Transform placement;
    placement.position = vec3(10.0f, 0.0f, 0.0f);
    const Entity instance = prefab->instantiate(target, placement);

    REQUIRE(target.registry.get<Transform>(instance).position == vec3(11.0f, 0.0f, 0.0f));
    const Entity childInstance = target.registry.get<Transform>(instance).children[0];
    REQUIRE(target.registry.get<Transform>(childInstance).position == vec3(0.0f, 2.0f, 0.0f));
}

TEST_CASE("Prefab-Instanzen sind unabhaengig", "[engine][prefab]") {
    Scene source("Source");
    const Entity root = source.createEntity("Root");
    source.registry.emplace<Transform>(root);

    const auto prefab = Prefab::FromScene(source, root);
    REQUIRE(prefab.has_value());

    Scene target("Target");
    const Entity first = prefab->instantiate(target);
    const Entity second = prefab->instantiate(target);
    REQUIRE(first != second);
    REQUIRE(target.registry.aliveCount() == 2);

    target.registry.get<Transform>(first).position = vec3(5.0f, 0.0f, 0.0f);
    REQUIRE(target.registry.get<Transform>(second).position == vec3(0.0f));
}

TEST_CASE("Prefab meldet ungueltige Wurzeln", "[engine][prefab]") {
    Scene source("Source");
    const auto prefab = Prefab::FromScene(source, kNullEntity);
    REQUIRE_FALSE(prefab.has_value());
    REQUIRE_FALSE(prefab.error().empty());

    const Prefab empty;
    REQUIRE_FALSE(empty.isValid());
    Scene target("Target");
    REQUIRE(empty.instantiate(target) == kNullEntity);
}
